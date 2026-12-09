// SPDX-License-Identifier: MIT
// analysis - implementation of module syrax.analysis.
module syrax.analysis;
import std;

namespace syrax::analysis {

namespace {

// The text with comments (and the content of verbatim-like environments) blanked, line structure kept.
std::vector<std::string> codeLines(std::string_view text) {
    std::vector<std::string> out;
    bool verbatim = false;
    std::string endTag;
    std::size_t pos = 0;
    while (pos <= text.size()) {
        std::size_t nl = text.find('\n', pos);
        if (nl == std::string_view::npos) nl = text.size();
        std::string l(text.substr(pos, nl - pos));
        if (!l.empty() && l.back() == '\r') l.pop_back();
        pos = nl + 1;
        if (verbatim) {
            if (l.find(endTag) != std::string::npos) verbatim = false;
            out.emplace_back();
            continue;
        }
        for (std::size_t i = 0; i < l.size(); ++i) {   // strip a % comment
            if (l[i] == '\\') { ++i; continue; }
            if (l[i] == '%') { l.resize(i); break; }
        }
        for (const std::string_view env : {"verbatim", "lstlisting", "minted", "comment", "Verbatim"}) {
            const std::string b = "\\begin{" + std::string(env) + "}";
            if (const auto p = l.find(b); p != std::string::npos && l.find("\\end{" + std::string(env) + "}", p) == std::string::npos) {
                verbatim = true;
                endTag = "\\end{" + std::string(env) + "}";
                l.resize(p + b.size());
            }
        }
        out.push_back(std::move(l));
        if (pos > text.size()) break;
    }
    return out;
}

std::string trimmed(std::string_view s) {
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.front())) != 0) s.remove_prefix(1);
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back())) != 0) s.remove_suffix(1);
    return std::string(s);
}

// The contents of the {...} group starting at `open` (which must be '{'); npos-safe. Returns the text and sets `after`.
std::string group(std::string_view s, std::size_t open, std::size_t& after) {
    int depth = 0;
    for (std::size_t i = open; i < s.size(); ++i) {
        if (s[i] == '\\') { ++i; continue; }
        if (s[i] == '{') ++depth;
        else if (s[i] == '}' && --depth == 0) { after = i + 1; return std::string(s.substr(open + 1, i - open - 1)); }
    }
    after = s.size();
    return std::string(s.substr(open + 1));
}

// The name of the command starting at s[i] == '\\' (letters, or one symbol), and where it ends.
std::string commandAt(std::string_view s, std::size_t i, std::size_t& end) {
    std::size_t j = i + 1;
    if (j < s.size() && std::isalpha(static_cast<unsigned char>(s[j])) != 0) {
        while (j < s.size() && std::isalpha(static_cast<unsigned char>(s[j])) != 0) ++j;
        end = j;
        return std::string(s.substr(i + 1, j - i - 1));
    }
    end = std::min(s.size(), j + 1);
    return std::string(s.substr(std::min(s.size(), j), end - j));
}

int wordsIn(std::string_view s, int* chars = nullptr) {
    int n = 0;
    bool in = false;
    for (std::size_t i = 0; i < s.size(); ++i) {
        const unsigned char c = static_cast<unsigned char>(s[i]);
        const bool w = std::isalnum(c) != 0 || c >= 0x80 || ((c == '\'' || c == '-') && in && i + 1 < s.size() && std::isalnum(static_cast<unsigned char>(s[i + 1])) != 0);
        if (w && !in) ++n;
        if (w && chars && (std::isalnum(c) != 0 || c >= 0x80)) ++*chars;
        in = w;
    }
    return n;
}

}  // namespace

// ------------------------------------------------------------------------------------------------ outline

std::vector<OutlineItem> scanOutline(std::string_view text) {
    using K = OutlineItem::Kind;
    static const std::array<std::pair<std::string_view, K>, 6> sections = {{
        {"part", K::Part}, {"chapter", K::Chapter}, {"section", K::Section}, {"subsection", K::Subsection}, {"subsubsection", K::Subsubsection}, {"paragraph", K::Paragraph}}};
    std::vector<OutlineItem> out;
    const auto lines = codeLines(text);
    std::string floatKind;
    int floatLine = 0;
    int sectionLevel = 0;
    for (std::size_t ln = 0; ln < lines.size(); ++ln) {
        const std::string& l = lines[ln];
        for (std::size_t i = l.find('\\'); i != std::string::npos; i = l.find('\\', i + 1)) {
            std::size_t end = 0;
            const std::string cmd = commandAt(l, i, end);
            if (cmd.empty()) { i = end - 1; continue; }
            bool star = end < l.size() && l[end] == '*';
            std::size_t p = end + (star ? 1 : 0);
            for (const auto& [name, kind] : sections) {
                if (cmd != name) continue;
                while (p < l.size() && l[p] == ' ') ++p;
                if (p < l.size() && l[p] == '[') { const auto close = l.find(']', p); if (close != std::string::npos) p = close + 1; }
                if (p < l.size() && l[p] == '{') {
                    std::size_t after = 0;
                    OutlineItem it{kind, static_cast<int>(kind), trimmed(group(l, p, after)), static_cast<int>(ln)};
                    if (it.title.empty()) it.title = "(untitled)";
                    sectionLevel = it.level;
                    out.push_back(std::move(it));
                }
            }
            if (cmd == "begin" && p < l.size() && l[p] == '{') {
                std::size_t after = 0;
                const std::string env = group(l, p, after);
                if (env == "figure" || env == "figure*" || env == "table" || env == "table*") { floatKind = env.substr(0, 5); floatLine = static_cast<int>(ln); }
            } else if (cmd == "caption" && !floatKind.empty()) {
                while (p < l.size() && l[p] == ' ') ++p;
                if (p < l.size() && l[p] == '[') { const auto close = l.find(']', p); if (close != std::string::npos) p = close + 1; }
                if (p < l.size() && l[p] == '{') {
                    std::size_t after = 0;
                    out.push_back({floatKind == "figure" ? K::Figure : K::Table, std::min(5, sectionLevel + 1), trimmed(group(l, p, after)), floatLine});
                    floatKind.clear();
                }
            } else if (cmd == "end" && p < l.size() && l[p] == '{') {
                std::size_t after = 0;
                const std::string env = group(l, p, after);
                if (env.starts_with("figure") || env.starts_with("table")) floatKind.clear();
            }
        }
    }
    return out;
}

// ------------------------------------------------------------------------------------------------ lint

std::vector<tex::Diagnostic> lint(std::string_view text, const LintContext& ctx) {
    using tex::Diagnostic;
    using tex::Severity;
    std::vector<Diagnostic> out;
    auto add = [&](Severity sev, int line, std::string msg, std::string hint = {}) {
        Diagnostic d;
        d.severity = sev;
        d.message = std::move(msg);
        d.file = ctx.file;
        d.line = line + 1;
        d.suggestion = std::move(hint);
        out.push_back(std::move(d));
    };
    const auto lines = codeLines(text);
    const std::unordered_set<std::string> labelSet(ctx.labels ? ctx.labels->begin() : std::vector<std::string>::const_iterator{}, ctx.labels ? ctx.labels->end() : std::vector<std::string>::const_iterator{});
    const std::unordered_set<std::string> bibSet(ctx.bibKeys ? ctx.bibKeys->begin() : std::vector<std::string>::const_iterator{}, ctx.bibKeys ? ctx.bibKeys->end() : std::vector<std::string>::const_iterator{});
    static const std::unordered_set<std::string> refCmds = {"ref", "eqref", "autoref", "cref", "Cref", "pageref", "vref", "nameref"};
    static const std::unordered_set<std::string> citeCmds = {"cite", "citep", "citet", "citeauthor", "citeyear", "parencite", "textcite", "footcite", "autocite"};

    struct Open { std::string name; int line; };
    std::vector<Open> envs;
    std::vector<std::pair<int, int>> braces;   // line, column
    std::unordered_map<std::string, int> definedHere;
    bool inMath = false;      // inside $...$ on this paragraph
    int mathLine = 0;
    bool anyBibliography = false;
    for (const auto& l : lines) if (l.find("\\bibliography") != std::string::npos || l.find("\\addbibresource") != std::string::npos || l.find("thebibliography") != std::string::npos) anyBibliography = true;

    for (std::size_t ln = 0; ln < lines.size(); ++ln) {
        const std::string& l = lines[ln];
        const int line = static_cast<int>(ln);
        if (trimmed(l).empty() && inMath) {   // a blank line ends the paragraph: the $ was never closed
            add(Severity::Warning, mathLine, "Math mode opened with $ is not closed in this paragraph", "Add the closing $, or remove the stray one.");
            inMath = false;
        }
        for (std::size_t i = 0; i < l.size(); ++i) {
            const char c = l[i];
            if (c == '\\') {
                std::size_t end = 0;
                const std::string cmd = commandAt(l, i, end);
                std::size_t p = end;
                if (cmd == "begin" || cmd == "end") {
                    if (p < l.size() && l[p] == '{') {
                        std::size_t after = 0;
                        const std::string env = trimmed(group(l, p, after));
                        if (cmd == "begin") envs.push_back({env, line});
                        else if (envs.empty()) add(Severity::Error, line, "\\end{" + env + "} has no matching \\begin", "Remove it, or add \\begin{" + env + "} before it.");
                        else if (envs.back().name != env) {
                            add(Severity::Error, line, "\\end{" + env + "} does not match \\begin{" + envs.back().name + "} on line " + std::to_string(envs.back().line + 1), "Close \\begin{" + envs.back().name + "} first.");
                            const auto it = std::ranges::find_if(envs.rbegin(), envs.rend(), [&](const Open& o) { return o.name == env; });
                            if (it != envs.rend()) envs.erase(std::next(it).base(), envs.end());   // resynchronise on the one that does match
                            else envs.pop_back();
                        } else envs.pop_back();
                        i = after - 1;
                        continue;
                    }
                } else if (refCmds.contains(cmd) || citeCmds.contains(cmd) || cmd == "label") {
                    if (p < l.size() && l[p] == '*') ++p;
                    while (p < l.size() && l[p] == '[') { const auto close = l.find(']', p); if (close == std::string::npos) break; p = close + 1; }
                    if (p < l.size() && l[p] == '{') {
                        std::size_t after = 0;
                        const std::string args = group(l, p, after);
                        if (cmd == "label") {
                            const std::string key = trimmed(args);
                            if (definedHere.contains(key)) add(Severity::Warning, line, "Label `" + key + "` is defined twice (also on line " + std::to_string(definedHere[key] + 1) + ")");
                            else definedHere[key] = line;
                        } else if (ctx.checkRefs) {
                            std::size_t s = 0;
                            while (s <= args.size()) {
                                std::size_t comma = args.find(',', s);
                                if (comma == std::string::npos) comma = args.size();
                                const std::string key = trimmed(std::string_view(args).substr(s, comma - s));
                                s = comma + 1;
                                if (key.empty() || key == "*") continue;
                                if (refCmds.contains(cmd)) { if (!labelSet.contains(key)) add(Severity::Warning, line, "Undefined reference `" + key + "`", "Define it with \\label{" + key + "}, or fix the name."); }
                                else if (!bibSet.contains(key)) add(Severity::Warning, line, "Undefined citation `" + key + "`", anyBibliography ? "No entry with this key in the bibliography files." : "Add a bibliography: \\bibliography{...} or \\addbibresource{...}.");
                            }
                        }
                        // the braces were handled here: skip the group without counting them below
                        i = after - 1;
                        continue;
                    }
                }
                i = std::max(i, end - 1);
                if (cmd.size() == 1 && (cmd[0] == '$' || cmd[0] == '{' || cmd[0] == '}' || cmd[0] == '%' || cmd[0] == '&' || cmd[0] == '_' || cmd[0] == '#' || cmd[0] == '\\')) i = end - 1;
                continue;
            }
            if (c == '{') braces.emplace_back(line, static_cast<int>(i));
            else if (c == '}') {
                if (braces.empty()) add(Severity::Error, line, "Unmatched }", "Remove it, or add the { it should close.");
                else braces.pop_back();
            } else if (c == '$') {
                if (i + 1 < l.size() && l[i + 1] == '$') { ++i; continue; }   // $$ ... $$ is a display, not tracked
                if (inMath) inMath = false; else { inMath = true; mathLine = line; }
            }
        }
    }
    if (inMath) add(Severity::Warning, mathLine, "Math mode opened with $ is not closed", "Add the closing $, or remove the stray one.");
    for (const auto& e : envs) add(Severity::Error, e.line, "\\begin{" + e.name + "} is never closed", "Add \\end{" + e.name + "}.");
    for (const auto& [ln, col] : braces) { (void)col; add(Severity::Error, ln, "Unmatched {", "Add the } that closes it."); }
    std::ranges::stable_sort(out, [](const Diagnostic& a, const Diagnostic& b) { return a.line < b.line; });
    return out;
}

// ------------------------------------------------------------------------------------------------ word count

WordStats countWords(std::string_view text) {
    WordStats st;
    const auto lines = codeLines(text);
    std::string body;
    for (const auto& l : lines) { body += l; body += '\n'; }
    std::string_view b = body;
    if (const auto p = b.find("\\begin{document}"); p != std::string_view::npos) b = b.substr(p + 16);
    if (const auto p = b.find("\\end{document}"); p != std::string_view::npos) b = b.substr(0, p);
    static const std::unordered_set<std::string> skipArg = {"cite", "citep", "citet", "citeauthor", "citeyear", "parencite", "textcite", "footcite", "autocite", "ref", "eqref", "autoref", "cref", "Cref", "pageref", "vref", "label",
        "usepackage", "documentclass", "includegraphics", "input", "include", "bibliography", "bibliographystyle", "addbibresource", "url", "newcommand", "renewcommand", "setlength", "hspace", "vspace", "begin", "end",
        "pagestyle", "thispagestyle", "geometry", "definecolor", "color", "textcolor", "newenvironment", "graphicspath", "hypersetup", "bibitem"};
    static const std::unordered_set<std::string> heading = {"part", "chapter", "section", "subsection", "subsubsection", "paragraph", "subparagraph", "title"};
    static const std::unordered_set<std::string> mathEnvs = {"equation", "equation*", "align", "align*", "gather", "gather*", "multline", "multline*", "eqnarray", "eqnarray*", "displaymath", "math", "split"};
    std::string plain, headingText, captionText;
    for (std::size_t i = 0; i < b.size();) {
        const char c = b[i];
        if (c == '\\') {
            std::size_t end = 0;
            const std::string cmd = commandAt(b, i, end);
            std::size_t p = end;
            if (cmd == "[") {   // \[ ... \]
                const auto close = b.find("\\]", end);
                ++st.displayMath;
                i = close == std::string_view::npos ? b.size() : close + 2;
                continue;
            }
            if (cmd == "begin" && p < b.size() && b[p] == '{') {
                std::size_t after = 0;
                const std::string env = group(b, p, after);
                if (mathEnvs.contains(env)) {
                    const auto close = b.find("\\end{" + env + "}", after);
                    ++st.displayMath;
                    i = close == std::string_view::npos ? b.size() : close + env.size() + 6;
                    continue;
                }
                if (env == "figure" || env == "figure*") ++st.figures;
                if (env == "table" || env == "table*") ++st.tables;
            }
            if (cmd == "caption" || heading.contains(cmd) || skipArg.contains(cmd)) {
                if (p < b.size() && b[p] == '*') ++p;
                while (p < b.size() && b[p] == '[') { const auto close = b.find(']', p); if (close == std::string_view::npos) break; p = close + 1; }
                if (p < b.size() && b[p] == '{') {
                    std::size_t after = 0;
                    const std::string arg = group(b, p, after);
                    if (cmd == "caption") { captionText += arg; captionText += '\n'; }
                    else if (heading.contains(cmd)) { headingText += arg; headingText += '\n'; }
                    i = after;
                    continue;
                }
            }
            i = end;
            continue;
        }
        if (c == '$') {
            if (i + 1 < b.size() && b[i + 1] == '$') {
                const auto close = b.find("$$", i + 2);
                ++st.displayMath;
                i = close == std::string_view::npos ? b.size() : close + 2;
            } else {
                auto close = b.find('$', i + 1);
                const auto para = b.find("\n\n", i + 1);
                if (close == std::string_view::npos || (para != std::string_view::npos && para < close)) { ++i; plain += ' '; continue; }   // never closed: just a dollar sign
                ++st.inlineMath;
                i = close + 1;
            }
            plain += ' ';
            continue;
        }
        if (c == '{' || c == '}' || c == '~' || c == '&') plain += ' ';
        else plain += c;
        ++i;
    }
    st.words = wordsIn(plain, &st.characters);
    st.headingWords = wordsIn(headingText);
    st.captionWords = wordsIn(captionText);
    return st;
}

// ------------------------------------------------------------------------------------------------ symbols

const std::vector<SymbolGroup>& symbolGroups() {
    static const std::vector<SymbolGroup> g = {
        {"Greek", {{"\\alpha", "α", ""}, {"\\beta", "β", ""}, {"\\gamma", "γ", ""}, {"\\delta", "δ", ""}, {"\\epsilon", "ϵ", ""}, {"\\varepsilon", "ε", ""}, {"\\zeta", "ζ", ""}, {"\\eta", "η", ""},
                   {"\\theta", "θ", ""}, {"\\vartheta", "ϑ", ""}, {"\\iota", "ι", ""}, {"\\kappa", "κ", ""}, {"\\lambda", "λ", ""}, {"\\mu", "μ", ""}, {"\\nu", "ν", ""}, {"\\xi", "ξ", ""},
                   {"\\pi", "π", ""}, {"\\rho", "ρ", ""}, {"\\sigma", "σ", ""}, {"\\tau", "τ", ""}, {"\\upsilon", "υ", ""}, {"\\phi", "ϕ", ""}, {"\\varphi", "φ", ""}, {"\\chi", "χ", ""},
                   {"\\psi", "ψ", ""}, {"\\omega", "ω", ""}, {"\\Gamma", "Γ", ""}, {"\\Delta", "Δ", ""}, {"\\Theta", "Θ", ""}, {"\\Lambda", "Λ", ""}, {"\\Xi", "Ξ", ""}, {"\\Pi", "Π", ""},
                   {"\\Sigma", "Σ", ""}, {"\\Phi", "Φ", ""}, {"\\Psi", "Ψ", ""}, {"\\Omega", "Ω", ""}}},
        {"Operators", {{"\\pm", "±", ""}, {"\\mp", "∓", ""}, {"\\times", "×", ""}, {"\\div", "÷", ""}, {"\\cdot", "·", ""}, {"\\ast", "∗", ""}, {"\\star", "⋆", ""}, {"\\circ", "∘", ""},
                       {"\\oplus", "⊕", ""}, {"\\otimes", "⊗", ""}, {"\\cup", "∪", ""}, {"\\cap", "∩", ""}, {"\\setminus", "∖", ""}, {"\\wedge", "∧", ""}, {"\\vee", "∨", ""}, {"\\neg", "¬", ""},
                       {"\\sum", "∑", ""}, {"\\prod", "∏", ""}, {"\\int", "∫", ""}, {"\\oint", "∮", ""}, {"\\partial", "∂", ""}, {"\\nabla", "∇", ""}, {"\\sqrt{}", "√", ""}, {"\\infty", "∞", ""}}},
        {"Relations", {{"\\leq", "≤", ""}, {"\\geq", "≥", ""}, {"\\neq", "≠", ""}, {"\\approx", "≈", ""}, {"\\equiv", "≡", ""}, {"\\sim", "∼", ""}, {"\\simeq", "≃", ""}, {"\\cong", "≅", ""},
                       {"\\propto", "∝", ""}, {"\\ll", "≪", ""}, {"\\gg", "≫", ""}, {"\\in", "∈", ""}, {"\\notin", "∉", ""}, {"\\ni", "∋", ""}, {"\\subset", "⊂", ""}, {"\\supset", "⊃", ""},
                       {"\\subseteq", "⊆", ""}, {"\\supseteq", "⊇", ""}, {"\\perp", "⊥", ""}, {"\\parallel", "∥", ""}, {"\\mid", "∣", ""}, {"\\vdash", "⊢", ""}, {"\\models", "⊨", ""}}},
        {"Arrows", {{"\\leftarrow", "←", ""}, {"\\rightarrow", "→", ""}, {"\\leftrightarrow", "↔", ""}, {"\\uparrow", "↑", ""}, {"\\downarrow", "↓", ""}, {"\\Leftarrow", "⇐", ""}, {"\\Rightarrow", "⇒", ""},
                    {"\\Leftrightarrow", "⇔", ""}, {"\\mapsto", "↦", ""}, {"\\to", "→", ""}, {"\\implies", "⟹", "amsmath"}, {"\\iff", "⟺", "amsmath"}, {"\\hookrightarrow", "↪", ""}, {"\\rightsquigarrow", "⇝", "amssymb"}}},
        {"Sets and logic", {{"\\forall", "∀", ""}, {"\\exists", "∃", ""}, {"\\nexists", "∄", "amssymb"}, {"\\emptyset", "∅", ""}, {"\\varnothing", "∅", "amssymb"}, {"\\mathbb{R}", "ℝ", "amssymb"}, {"\\mathbb{N}", "ℕ", "amssymb"},
                            {"\\mathbb{Z}", "ℤ", "amssymb"}, {"\\mathbb{Q}", "ℚ", "amssymb"}, {"\\mathbb{C}", "ℂ", "amssymb"}, {"\\therefore", "∴", "amssymb"}, {"\\because", "∵", "amssymb"}, {"\\top", "⊤", ""}, {"\\bot", "⊥", ""}}},
        {"Structures", {{"\\frac{}{}", "a/b", ""}, {"\\sqrt{}", "√", ""}, {"\\sqrt[n]{}", "ⁿ√", ""}, {"x^{}", "xⁿ", ""}, {"x_{}", "xₙ", ""}, {"\\sum_{i=1}^{n}", "∑", ""}, {"\\int_{a}^{b}", "∫", ""},
                        {"\\lim_{x \\to 0}", "lim", ""}, {"\\binom{}{}", "(n k)", "amsmath"}, {"\\overline{}", "x̄", ""}, {"\\hat{}", "x̂", ""}, {"\\vec{}", "x⃗", ""}, {"\\dot{}", "ẋ", ""}, {"\\left( \\right)", "( )", ""},
                        {"\\left[ \\right]", "[ ]", ""}, {"\\left\\{ \\right\\}", "{ }", ""}, {"\\langle \\rangle", "⟨ ⟩", ""}, {"\\lfloor \\rfloor", "⌊ ⌋", ""}}},
        {"Misc", {{"\\ldots", "…", ""}, {"\\cdots", "⋯", ""}, {"\\vdots", "⋮", ""}, {"\\ddots", "⋱", ""}, {"\\degree", "°", "gensymb"}, {"\\prime", "′", ""}, {"\\angle", "∠", ""}, {"\\triangle", "△", ""},
                  {"\\hbar", "ℏ", ""}, {"\\ell", "ℓ", ""}, {"\\Re", "ℜ", ""}, {"\\Im", "ℑ", ""}, {"\\aleph", "ℵ", ""}, {"\\dagger", "†", ""}, {"\\S", "§", ""}, {"\\P", "¶", ""}, {"\\copyright", "©", ""}, {"\\textbackslash", "\\", ""}}}};
    return g;
}

// ------------------------------------------------------------------------------------------------ wizards

std::string makeTable(const TableSpec& t) {
    const int cols = std::clamp(t.cols, 1, 20), rows = std::clamp(t.rows, 1, 200);
    std::string spec;
    if (t.borders) spec += '|';
    for (int c = 0; c < cols; ++c) { spec += 'c'; if (t.borders) spec += '|'; }
    std::string body;
    const std::string pad = t.floating ? "    " : "  ";
    auto row = [&](bool head) {
        std::string r = pad;
        for (int c = 0; c < cols; ++c) { if (c) r += " & "; r += head ? "Header " + std::to_string(c + 1) : " "; }
        r += " \\\\";
        return r;
    };
    if (t.borders) body += pad + "\\hline\n";
    for (int r = 0; r < rows; ++r) {
        body += row(t.header && r == 0) + "\n";
        if (t.borders || (t.header && r == 0)) body += pad + "\\hline\n";
    }
    std::string out;
    if (t.floating) {
        out += "\\begin{table}[htbp]\n";
        if (t.centered) out += "  \\centering\n";
        if (!t.caption.empty()) out += "  \\caption{" + t.caption + "}\n";
        if (!t.label.empty()) out += "  \\label{" + t.label + "}\n";
        out += "  \\begin{tabular}{" + spec + "}\n" + body + "  \\end{tabular}\n\\end{table}\n";
    } else {
        if (t.centered) out += "\\begin{center}\n";
        out += "\\begin{tabular}{" + spec + "}\n" + body + "\\end{tabular}\n";
        if (t.centered) out += "\\end{center}\n";
    }
    return out;
}

std::string makeFigure(const FigureSpec& f) {
    std::string out = "\\begin{figure}[htbp]\n  \\centering\n";
    out += "  \\includegraphics[width=" + std::format("{:.2f}", static_cast<double>(std::clamp(f.widthPercent, 5, 100)) / 100.0) + "\\textwidth]{" + f.file + "}\n";
    if (!f.caption.empty()) out += "  \\caption{" + f.caption + "}\n";
    if (!f.label.empty()) out += "  \\label{" + f.label + "}\n";
    out += "\\end{figure}\n";
    return out;
}

}  // namespace syrax::analysis
