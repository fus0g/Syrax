// SPDX-License-Identifier: MIT
// syrax.app / grammar - grammar, punctuation and style checking by LanguageTool, run on this computer by ltex-ls-plus (a language
// server that reads LaTeX itself). Nothing of the document is sent anywhere. The server gets the current file after a pause in
// typing; what it finds is underlined in green, and the right-click menu offers its fixes.
module syrax.app;
import std;
import darksister.geometry;
import darksister.json;
import darksister.lsp;
import darksister.process;
import darksister.syntax;
import darksister.textdocument;
import darksister.util;
import darksister.widgets;

using namespace darksister;
namespace fs = std::filesystem;

namespace syrax {
namespace {

bool checkable(const TextDocument& d) { return (d.lang && d.lang->latex) || d.path.ends_with(".md"); }

std::string keyOf(const TextDocument& d) { return d.path.empty() ? "/untitled/" + d.name : d.path; }

// hunspell's "en_US" as LanguageTool wants it.
std::string languageCode(const std::string& spell) {
    if (spell.size() < 2) return "en-US";
    const std::string two = spell.substr(0, 2);
    const std::string full = spell.size() >= 5 ? two + "-" + spell.substr(3, 2) : two;
    // languages with variants: the one asked for when LanguageTool has it, else the usual one
    static constexpr std::array<std::string_view, 13> variants = {"en-US", "en-GB", "en-AU", "en-CA", "en-NZ", "en-ZA", "de-DE", "de-AT", "de-CH", "pt-PT", "pt-BR", "pt-AO", "pt-MZ"};
    if (std::ranges::contains(variants, full)) return full;
    if (two == "en") return spell.size() >= 5 ? "en-GB" : "en-US";
    if (two == "de") return "de-DE";
    if (two == "pt") return "pt-PT";
    // and those it only knows with their country
    static constexpr std::array<std::string_view, 11> withCountry = {"ca-ES", "da-DK", "el-GR", "gl-ES", "pl-PL", "ro-RO", "ru-RU", "sk-SK", "sl-SI", "uk-UA", "ga-IE"};
    for (const auto code : withCountry)
        if (code.starts_with(two)) return std::string(code);
    return two;
}

// The rules LanguageTool reports unknown words with.
bool spellingRule(std::string_view id) {
    return id.starts_with("MORFOLOGIK_") || id.starts_with("HUNSPELL_") || id.ends_with("_SPELLER_RULE") || id.ends_with("_SPELLING_RULE");
}

std::string shortened(const std::string& s, std::size_t max) {
    if (s.size() <= max) return s;
    std::size_t at = max;
    while (at > 0 && (static_cast<unsigned char>(s[at]) & 0xC0) == 0x80) --at;
    return s.substr(0, at) + "...";
}

}  // namespace

std::string App::grammarProgram() const {
    if (const char* p = std::getenv("SYRAX_GRAMMAR_SERVER"); p && *p) return p;   // test hook, or a server installed elsewhere
    return findExecutable("ltex-ls-plus").value_or("");
}

// grammar.txt: what the server asked to remember (words, switched-off rules, sentences that are fine), one per line.
void App::grammarLoadLearnt() {
    grammarLearnt_.clear();
    std::istringstream in(readFile(configDir() + "/grammar.txt").value_or(""));
    for (std::string line; std::getline(in, line);) if (!line.empty()) grammarLearnt_.push_back(line);
}

json::Value App::grammarSettings() const {
    auto s = json::object();
    s.set("language", languageCode(spellLang_)).set("checkFrequency", "edit");
    for (const std::string_view name : {"dictionary", "disabledRules", "hiddenFalsePositives"}) {
        std::map<std::string, json::Value> byLanguage;
        for (const auto& line : grammarLearnt_) {
            const auto a = line.find('\t'), b = a == std::string::npos ? a : line.find('\t', a + 1);
            if (b == std::string::npos || std::string_view(line).substr(0, a) != name) continue;
            auto [it, fresh] = byLanguage.try_emplace(line.substr(a + 1, b - a - 1), json::array());
            it->second.push(line.substr(b + 1));
        }
        auto o = json::object();
        for (auto& [language, values] : byLanguage) o.set(language, std::move(values));
        s.set(std::string(name), std::move(o));
    }
    return s;
}

void App::grammarStop() {
    grammar_.stop();
    grammarDocs_.clear();
    grammarFixes_.clear();
    dirty_ = true;
}

// An answer is due, or an edit is waiting for the pause in typing to be sent.
bool App::grammarBusy() const {
    if (std::ranges::any_of(grammarDocs_, [](const auto& e) { return e.second.waiting; })) return true;
    if (cur_ < 0 || cur_ >= static_cast<int>(tabs_.size()) || !tabs_[static_cast<std::size_t>(cur_)]->doc) return false;
    const TextDocument& d = *tabs_[static_cast<std::size_t>(cur_)]->doc;
    const auto it = grammarDocs_.find(keyOf(d));
    return grammar_.running() && it != grammarDocs_.end() && it->second.sent != d.buf.version();
}

void App::grammarTick(Clock::time_point now) {
    if (!grammarOn_) return;
    grammar_.pump();
    if (grammar_.failed()) {
        if (!grammarFailed_) {
            grammarFailed_ = true;
            grammarDocs_.clear();
            setMessage("The grammar checker stopped (Tools > Grammar Check starts it again)", true, 8);
        }
        return;
    }
    std::erase_if(grammarDocs_, [&](const auto& e) {   // closed tabs are forgotten: reopened, a file is checked afresh
        if (std::ranges::any_of(tabs_, [&](const auto& t) { return t->doc && keyOf(*t->doc) == e.first; })) return false;
        grammar_.didClose(e.first);
        return true;
    });
    TextDocument* d = doc();
    if (!d || !checkable(*d)) return;
    if (!grammar_.running()) {
        if (now < grammarLookAgain_) return;
        grammarLookAgain_ = now + std::chrono::seconds(3);   // not installed: look again now and then, not on every frame
        const std::string program = grammarProgram();
        if (program.empty()) return;
        grammarLoadLearnt();
        grammar_.onRequest = [this](const std::string& method, const json::Value& params) {
            if (method != "workspace/configuration") return json::Value();
            auto answer = json::array();
            for (std::size_t i = 0; i < params["items"].size(); ++i) answer.push(grammarSettings());
            return answer;
        };
        grammar_.onDiagnostics = [this](const std::string& path, std::vector<lsp::Diagnostic> found) { grammarFound(path, std::move(found)); };
        const std::string root = root_.empty() ? fs::path(keyOf(*d)).parent_path().string() : root_;
        std::error_code ec;
        if (auto r = grammar_.start({program}, fs::is_directory(root, ec) ? root : "/", "Syrax"); !r) {
            grammarFailed_ = true;
            setMessage("Cannot start the grammar checker: " + r.error(), true, 8);
            return;
        }
        grammarDocs_.clear();
    }
    const std::string key = keyOf(*d);
    GrammarDoc& g = grammarDocs_[key];
    const std::uint64_t version = d->buf.version();
    if (g.version != 0 && (g.sent == version || now - lastEdit_ < std::chrono::milliseconds(700))) return;
    g.text = d->buf.text();
    g.sent = version;
    g.waiting = true;
    if (++g.version == 1) grammar_.didOpen(key, d->path.ends_with(".md") ? "markdown" : "latex", g.version, g.text);
    else grammar_.didChange(key, g.version, g.text);
}

void App::grammarFound(const std::string& path, std::vector<lsp::Diagnostic> found) {
    const auto it = grammarDocs_.find(path);
    if (it == grammarDocs_.end()) return;
    GrammarDoc& g = it->second;
    g.waiting = false;
    g.marks.clear();
    std::vector<std::string_view> lines;
    for (std::size_t from = 0;;) {
        const auto nl = g.text.find('\n', from);
        std::string_view l = std::string_view(g.text).substr(from, nl == std::string::npos ? std::string::npos : nl - from);
        if (l.ends_with('\r')) l.remove_suffix(1);
        lines.push_back(l);
        if (nl == std::string::npos) break;
        from = nl + 1;
    }
    const bool hunspell = spellOn_ && spell_.available();
    for (auto& x : found) {
        // hunspell underlines spelling already, with the user's own dictionary: one underline per word
        if (hunspell && spellingRule(x.code)) continue;
        if (x.line < 0 || x.line >= static_cast<int>(lines.size())) continue;
        const std::string_view text = lines[static_cast<std::size_t>(x.line)];
        GrammarMark m;
        m.line = x.line;
        m.col = lsp::byteColumn(text, x.col);
        m.end = x.endLine == x.line ? lsp::byteColumn(text, x.endCol) : static_cast<int>(text.size());
        m.text = std::string(text);
        m.found = std::move(x);
        g.marks.push_back(std::move(m));
    }
    dirty_ = true;
}

// The finding under the cursor; only while its line still reads as it did when it was checked.
const App::GrammarMark* App::grammarAt(const TextDocument& d) const {
    const auto it = grammarDocs_.find(keyOf(d));
    if (!grammarOn_ || it == grammarDocs_.end()) return nullptr;
    for (const auto& m : it->second.marks)
        if (m.line == d.cursor.line && d.cursor.col >= m.col && d.cursor.col <= m.end && d.buf.line(m.line) == m.text) return &m;
    return nullptr;
}

const std::vector<App::GrammarMark>* App::grammarMarks(const TextDocument& d) const {
    const auto it = grammarDocs_.find(keyOf(d));
    return grammarOn_ && it != grammarDocs_.end() ? &it->second.marks : nullptr;
}

// The top of the right-click menu: the message, then the server's fixes. They arrive a moment later; the menu is then rebuilt.
void App::grammarMenu(float x, float y) {
    const TextDocument* d = doc();
    const GrammarMark* m = d ? grammarAt(*d) : nullptr;
    if (!m) return;
    const std::string id = std::format("{}:{}:{}:{}:{}", keyOf(*d), m->line, m->col, m->end, m->found.code);
    menu_.items.push_back(item(shortened(m->found.message, 70), 0, "", false));
    if (id != grammarFixesFor_) {
        grammarFixesFor_ = id;
        grammarFixes_.clear();
        grammarFixesReady_ = false;
        grammar_.quickFixes(keyOf(*d), m->found, [this, id, x, y](std::vector<lsp::Action> actions) {
            if (grammarFixesFor_ != id) return;
            grammarFixes_ = std::move(actions);
            grammarFixesReady_ = true;
            if (menu_.open && menuKind_ == -3) openEditorMenu(x, y);
            dirty_ = true;
        });
    }
    if (!grammarFixesReady_) menu_.items.push_back(item("Looking for fixes...", 0, "", false));
    else if (grammarFixes_.empty()) menu_.items.push_back(item("No suggestions", 0, "", false));
    else
        for (std::size_t i = 0; i < grammarFixes_.size() && i < 12; ++i)
            menu_.items.push_back(item(shortened(grammarFixes_[i].title, 60), MGrammarFix0 + static_cast<int>(i)));
    menu_.items.push_back(sep());
}

void App::grammarApply(std::size_t i) {
    TextDocument* d = doc();
    if (!d || i >= grammarFixes_.size() || !grammarFixesFor_.starts_with(keyOf(*d) + ":")) return;
    const lsp::Action a = grammarFixes_[i];
    grammarFixesFor_.clear();
    if (!a.edits.empty()) {
        std::vector<lsp::Edit> edits = a.edits;   // from the end of the file, so that earlier positions stay right
        std::ranges::sort(edits, [](const auto& l, const auto& r) { return std::pair(l.line, l.col) > std::pair(r.line, r.col); });
        d->buf.breakGroup();
        for (const auto& e : edits) {
            if (e.line >= d->buf.lineCount() || e.endLine >= d->buf.lineCount()) continue;
            d->select({e.line, lsp::byteColumn(d->buf.line(e.line), e.col)}, {e.endLine, lsp::byteColumn(d->buf.line(e.endLine), e.endCol)});
            d->replaceSelection(e.text);
        }
        d->buf.breakGroup();
        lastEdit_ = Clock::now();
        ensureCursorVisible(*d);
    }
    // "add to dictionary", "disable rule", "hide false positive": the server leaves these to the program
    const std::pair<std::string_view, std::pair<std::string_view, std::string_view>> commands[] = {
        {"_ltex.addToDictionary", {"words", "dictionary"}}, {"_ltex.disableRules", {"ruleIds", "disabledRules"}},
        {"_ltex.hideFalsePositives", {"falsePositives", "hiddenFalsePositives"}}};
    for (const auto& [command, fields] : commands) {
        if (a.command != command) continue;
        if (const auto* byLanguage = a.arguments[std::size_t{0}][fields.first].object()) {
            std::string added;
            for (const auto& [language, values] : *byLanguage)
                if (const auto* list = values.array())
                    for (const auto& v : *list) {
                        std::string value = v.str();
                        std::ranges::replace(value, '\n', ' ');
                        const std::string line = std::format("{}\t{}\t{}", fields.second, language, value);
                        if (std::ranges::contains(grammarLearnt_, line)) continue;
                        grammarLearnt_.push_back(line);
                        added += line + "\n";
                    }
            const std::string file = configDir() + "/grammar.txt";
            std::error_code ec;
            fs::create_directories(configDir(), ec);
            writeFile(file, readFile(file).value_or("") + added);
            grammar_.configurationChanged();
            for (auto& [path, g] : grammarDocs_) { g.sent = 0; }   // check again with the new settings
        }
    }
    dirty_ = true;
}

void App::grammarToggle() {
    if (grammarOn_ && grammarFailed_) { grammarFailed_ = false; grammar_.stop(); grammarLookAgain_ = {}; setMessage("Starting the grammar checker again", false, 3); return; }
    grammarOn_ = !grammarOn_;
    if (!grammarOn_) { grammarStop(); setMessage("Grammar check off", false, 3); }
    else {
        grammarFailed_ = false;
        grammarLookAgain_ = {};
        if (grammarProgram().empty()) { toolsCheck(false); openDialog(DialogKind::Tools); setMessage("Grammar checking needs LanguageTool: download it here", false, 6); }
        else setMessage("Grammar check on", false, 3);
    }
    saveSettings();
}

}  // namespace syrax
