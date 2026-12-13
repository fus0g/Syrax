// SPDX-License-Identifier: MIT
// tex - implementation of module syrax.tex.
module syrax.tex;
import std;

namespace syrax::tex {

namespace {

std::string trim(std::string_view s) {
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.front())) != 0) s.remove_prefix(1);
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back())) != 0) s.remove_suffix(1);
    return std::string(s);
}

bool has(std::string_view s, std::string_view needle) { return s.find(needle) != std::string_view::npos; }

// The file name right after a "(" in a log line: TeX prints "(./main.tex" when it opens a file.
std::optional<std::string> openedFile(std::string_view line) {
    for (std::size_t i = 0; i < line.size(); ++i) {
        if (line[i] != '(') continue;
        std::size_t j = i + 1;
        while (j < line.size() && line[j] != '(' && line[j] != ')' && std::isspace(static_cast<unsigned char>(line[j])) == 0) ++j;
        const std::string_view name = line.substr(i + 1, j - i - 1);
        for (const std::string_view ext : {".tex", ".sty", ".cls", ".bib"})
            if (name.ends_with(ext)) return std::string(name.starts_with("./") ? name.substr(2) : name);
    }
    return std::nullopt;
}

std::vector<std::string> allMatches(std::string_view text, std::string_view open, char close) {
    std::vector<std::string> out;
    for (std::size_t p = text.find(open); p != std::string_view::npos; p = text.find(open, p + 1)) {
        const std::size_t a = p + open.size(), e = text.find(close, a);
        if (e == std::string_view::npos) break;
        std::string k = trim(text.substr(a, e - a));
        if (!k.empty() && k.find('\n') == std::string::npos && !std::ranges::contains(out, k)) out.push_back(std::move(k));
    }
    return out;
}

}  // namespace

std::vector<Diagnostic> parseLog(std::string_view log) {
    std::vector<Diagnostic> out;
    std::vector<std::string_view> lines;
    for (std::size_t pos = 0; pos <= log.size();) {
        std::size_t nl = log.find('\n', pos);
        if (nl == std::string_view::npos) nl = log.size();
        std::string_view l = log.substr(pos, nl - pos);
        if (!l.empty() && l.back() == '\r') l.remove_suffix(1);
        lines.push_back(l);
        pos = nl + 1;
    }
    std::string file = "main.tex";
    for (std::size_t i = 0; i < lines.size(); ++i) {
        const std::string_view line = lines[i];
        if (auto f = openedFile(line)) file = *f;
        if (line.starts_with("!")) {   // a TeX error: "! Undefined control sequence." then the context, then "l.12 \foo"
            Diagnostic d;
            d.severity = Severity::Error;
            d.message = trim(line.substr(1));
            d.file = file;
            for (std::size_t j = i + 1; j < std::min(i + 7, lines.size()); ++j) {
                const std::string_view l = lines[j];
                if (l.starts_with("l.")) {
                    d.line = std::atoi(std::string(l.substr(2)).c_str());
                    const auto sp = l.find(' ');
                    if (sp != std::string_view::npos) d.snippet = trim(l.substr(sp));
                    break;
                }
            }
            if (has(d.message, "Undefined control sequence")) d.suggestion = "Check for a typo, or load the package that defines it with \\usepackage{...}.";
            else if (has(d.message, "Missing $ inserted")) d.suggestion = "Superscripts (^), subscripts (_) and Greek letters belong in math mode: $ ... $ or an equation environment.";
            else if (has(d.message, "File") && has(d.message, "not found")) d.suggestion = "Check that the file is in the project folder and that the name matches, upper and lower case included.";
            else if (has(d.message, "Undefined color")) d.suggestion = "Add \\usepackage{xcolor} to the preamble.";
            else if (has(d.message, "Environment") && has(d.message, "undefined")) d.suggestion = "Load the package that defines the environment, or check \\begin{...} for a typo.";
            out.push_back(std::move(d));
        } else if (has(line, "LaTeX Warning:") || (has(line, "Package") && has(line, "Warning:"))) {
            Diagnostic d;
            d.severity = Severity::Warning;
            d.message = trim(line);
            d.file = file;
            if (const auto p = line.find("line "); p != std::string_view::npos) d.line = std::atoi(std::string(line.substr(p + 5)).c_str());
            if (has(d.message, "Citation") && has(d.message, "undefined")) d.suggestion = "Check that the .bib file has this key and that the bibliography is part of the document.";
            else if (has(d.message, "Reference") && has(d.message, "undefined")) d.suggestion = "Check that a matching \\label{...} exists.";
            out.push_back(std::move(d));
        }
    }
    return out;
}

const std::vector<Snippet>& snippets() {
    static const std::vector<Snippet> v = [] {
        std::vector<Snippet> s;
        auto add = [&](std::string_view detail, std::initializer_list<std::string_view> items) {
            for (const auto it : items) s.push_back({std::string(it), std::string(it), std::string(detail)});
        };
        add("environment", {"\\begin{document}", "\\begin{abstract}", "\\begin{equation}", "\\begin{equation*}", "\\begin{align}", "\\begin{align*}", "\\begin{gather}",
                            "\\begin{figure}[htbp]", "\\begin{table}[htbp]", "\\begin{tabular}{}", "\\begin{itemize}", "\\begin{enumerate}", "\\begin{description}",
                            "\\begin{verbatim}", "\\begin{center}", "\\begin{minipage}{}", "\\begin{theorem}", "\\begin{lemma}", "\\begin{proof}", "\\begin{definition}",
                            "\\begin{tikzpicture}", "\\begin{lstlisting}", "\\begin{bmatrix}", "\\begin{pmatrix}", "\\begin{cases}", "\\begin{frame}{}",
                            "\\begin{thebibliography}{}"});
        add("structure", {"\\documentclass{}", "\\usepackage{}", "\\title{}", "\\author{}", "\\date{}", "\\maketitle", "\\tableofcontents", "\\chapter{}", "\\part{}",
                          "\\section{}", "\\subsection{}", "\\subsubsection{}", "\\paragraph{}", "\\input{}", "\\include{}", "\\bibliography{}", "\\bibliographystyle{}",
                          "\\appendix", "\\newpage", "\\clearpage", "\\item", "\\footnote{}", "\\caption{}", "\\centering", "\\includegraphics[width=\\linewidth]{}",
                          "\\hline", "\\toprule", "\\midrule", "\\bottomrule", "\\multicolumn{}{}{}"});
        add("text", {"\\textbf{}", "\\textit{}", "\\emph{}", "\\underline{}", "\\texttt{}", "\\textsc{}", "\\textrm{}", "\\textsf{}", "\\href{}{}", "\\url{}", "\\hspace{}",
                     "\\vspace{}", "\\newcommand{}{}", "\\renewcommand{}{}", "\\newtheorem{}{}", "\\setlength{}{}", "\\tiny", "\\small", "\\large", "\\Large", "\\LARGE",
                     "\\huge", "\\noindent"});
        add("reference", {"\\cite{}", "\\citep{}", "\\citet{}", "\\nocite{}", "\\ref{}", "\\eqref{}", "\\pageref{}", "\\label{}", "\\autoref{}", "\\cref{}"});
        add("math", {"\\frac{}{}", "\\dfrac{}{}", "\\sqrt{}", "\\sqrt[]{}", "\\int_{}^{}", "\\sum_{}^{}", "\\prod_{}^{}", "\\lim_{}", "\\partial", "\\nabla", "\\infty",
                     "\\cdot", "\\cdots", "\\ldots", "\\times", "\\leq", "\\geq", "\\neq", "\\approx", "\\equiv", "\\in", "\\subset", "\\subseteq", "\\cup", "\\cap",
                     "\\forall", "\\exists", "\\rightarrow", "\\Rightarrow", "\\leftrightarrow", "\\mathbb{}", "\\mathcal{}", "\\mathbf{}", "\\mathrm{}", "\\text{}",
                     "\\left(", "\\right)", "\\hat{}", "\\bar{}", "\\vec{}", "\\overline{}"});
        add("greek", {"\\alpha", "\\beta", "\\gamma", "\\delta", "\\epsilon", "\\varepsilon", "\\theta", "\\lambda", "\\mu", "\\pi", "\\sigma", "\\phi", "\\omega",
                      "\\Delta", "\\Gamma", "\\Omega", "\\Sigma"});
        return s;
    }();
    return v;
}

std::vector<std::string> scanLabels(std::string_view text) { return allMatches(text, "\\label{", '}'); }

std::vector<std::string> scanBibKeys(std::string_view bib) {
    std::vector<std::string> out;
    for (std::size_t p = bib.find('@'); p != std::string_view::npos; p = bib.find('@', p + 1)) {
        std::size_t i = p + 1;
        while (i < bib.size() && std::isalpha(static_cast<unsigned char>(bib[i])) != 0) ++i;
        while (i < bib.size() && std::isspace(static_cast<unsigned char>(bib[i])) != 0) ++i;
        if (i >= bib.size() || bib[i] != '{') continue;
        const std::size_t e = bib.find(',', i);
        if (e == std::string_view::npos) break;
        std::string k = trim(bib.substr(i + 1, e - i - 1));
        if (!k.empty() && k.find('\n') == std::string::npos && !std::ranges::contains(out, k)) out.push_back(std::move(k));
    }
    return out;
}

std::vector<std::string> scanBibFiles(std::string_view text) {
    std::vector<std::string> out;
    for (const std::string_view cmd : {"\\bibliography{", "\\addbibresource{"}) {
        for (const auto& list : allMatches(text, cmd, '}')) {
            for (std::size_t a = 0; a <= list.size();) {
                std::size_t c = list.find(',', a);
                if (c == std::string::npos) c = list.size();
                std::string name = trim(std::string_view(list).substr(a, c - a));
                if (!name.empty()) out.push_back(name.ends_with(".bib") ? name : name + ".bib");
                a = c + 1;
            }
        }
    }
    return out;
}

std::vector<Template> loadTemplates(const std::string& dir) {
    namespace fs = std::filesystem;
    std::vector<Template> out;
    std::error_code ec;
    for (const auto& e : fs::directory_iterator(dir, ec)) {
        std::ifstream in(e.path() / "template.txt");
        if (!in || !fs::is_regular_file(e.path() / "main.tex", ec)) continue;
        Template t{e.path().filename().string(), "", "Other", "", e.path().string()};
        for (std::string line; std::getline(in, line);) {
            const auto eq = line.find('=');
            if (eq == std::string::npos) continue;
            const std::string k = line.substr(0, eq), v = trim(std::string_view(line).substr(eq + 1));
            if (k == "name") t.name = v;
            else if (k == "category") t.category = v;
            else if (k == "description") t.description = v;
            else if (k == "order") std::from_chars(v.data(), v.data() + v.size(), t.order);
        }
        if (!t.name.empty()) out.push_back(std::move(t));
    }
    std::ranges::sort(out, [](const Template& a, const Template& b) { return std::tie(a.order, a.name) < std::tie(b.order, b.name); });
    return out;
}

std::vector<std::string> templateFiles(const Template& t) {
    namespace fs = std::filesystem;
    std::vector<std::string> out;
    std::error_code ec;
    for (const auto& e : fs::recursive_directory_iterator(t.dir, ec)) {
        if (!e.is_regular_file(ec)) continue;
        const std::string rel = e.path().lexically_relative(t.dir).generic_string();
        if (rel != "template.txt" && rel != "preview.png") out.push_back(rel);
    }
    std::ranges::sort(out);
    return out;
}

std::string createProject(const Template& t, const std::string& dest) {
    namespace fs = std::filesystem;
    std::error_code ec;
    if (fs::exists(dest, ec) && (!fs::is_directory(dest, ec) || !fs::is_empty(dest, ec))) return "That folder already exists and is not empty";
    const auto files = templateFiles(t);
    if (files.empty()) return "The template has no files";
    for (const auto& rel : files) {
        const fs::path to = fs::path(dest) / rel;
        fs::create_directories(to.parent_path(), ec);
        if (!ec) fs::copy_file(fs::path(t.dir) / rel, to, ec);
        if (ec) return "Cannot create " + to.string() + ": " + ec.message();
        fs::permissions(to, fs::perms::owner_write, fs::perm_options::add, ec);   // installed templates can be read-only
    }
    return {};
}

std::string newDocument(std::string_view title) {
    return std::format("\\documentclass[11pt,a4paper]{{article}}\n\\usepackage[utf8]{{inputenc}}\n\\usepackage{{amsmath}}\n\n\\title{{{}}}\n\\author{{}}\n\\date{{\\today}}\n\n\\begin{{document}}\n\\maketitle\n\n\\section{{Introduction}}\n\n\n\\end{{document}}\n", title);
}

}  // namespace syrax::tex
