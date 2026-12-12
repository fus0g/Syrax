// SPDX-License-Identifier: MIT
// syrax.app / overlays - menus, the find / go to / name prompts, dialogs and the completion popup.
module syrax.app;
import std;
import syrax.analysis;
import syrax.compiler;
import syrax.tex;
import darksister.process;
import darksister.codeview;
import darksister.controls;
import darksister.dialog;
import darksister.geometry;
import darksister.icons;
import darksister.input;
import darksister.syntax;
import darksister.textdocument;
import darksister.util;
import darksister.widgets;

using namespace darksister;
namespace fs = std::filesystem;

namespace syrax {

// ------------------------------------------------------------------------------------------------ menus

namespace {

enum MenuId : int {
    MNewFile = 1, MNewDoc, MTemplates, MOpenFolder, MOpenFile, MSave, MSaveAs, MSaveAll, MCloseTab, MCloseAll, MCloseProject, MQuit,
    MSidebar, MPdf, MProblems, MLog, MFind, MReplace, MGoto, MZoomIn, MZoomOut, MZoomReset, MSetMain, MShortcuts, MCompile, MSync,
    MUndo, MRedo, MFindMenu, MReplaceMenu, MGotoMenu, MComment, MProjects, MAutosave, MAutosaveEvery, MAbout, MBold, MItalic, MUnderline, MEmph, MMono, MMathInline, MMathDisplay, MItemize, MEnumerate, MTable, MFigure, MSymbols, MOutline, MUpdates,
    MTools, MWordCount, MCheck, MZip, MClean, MSpell, MSpellLang, MFindFiles, MPdfFind, MCut, MCopy, MPaste, MSelectAll, MAddDict, MIgnore, MSuggest0 = 500,   // 500-519 are spelling suggestions
    MTreeNewFile = 600, MTreeNewFolder, MTreeRename, MTreeDelete, MTreeMain, MTreeRefresh, MTreeOpen,
};

ui::MenuItem item(std::string label, int id, std::string hint = {}, bool enabled = true) { return {std::move(label), std::move(hint), id, enabled, false, false}; }
ui::MenuItem sep() { ui::MenuItem m; m.separator = true; return m; }

}  // namespace

void App::openMenu(int which, const Rect& anchor) {
    menu_ = {};
    menuKind_ = which;
    Tab* t = cur();
    const bool hasText = t && t->doc;
    if (which == BMenuFile) {
        menu_.items = {item("New File...", MNewFile, "Ctrl+N"), item("New from Template...", MTemplates, "Ctrl+Shift+N"), item("New Untitled Document", MNewDoc), sep(),
                       item("Open Project...", MProjects, "Ctrl+Shift+P"), item("Open Folder...", MOpenFolder, "Ctrl+O"), item("Open File...", MOpenFile, "Ctrl+Shift+O"), sep(),
                       item("Save", MSave, "Ctrl+S", hasText), item("Save As...", MSaveAs, "", hasText), item("Save All", MSaveAll, "Ctrl+Shift+S"), sep(),
                       item("Close Tab", MCloseTab, "Ctrl+W", t != nullptr), item("Close Project", MCloseProject, "", tree_.isOpen()), sep(), item("Quit", MQuit, "Ctrl+Q")};
    } else if (which == BMenuView) {
        menu_.items = {item(compiling_ ? "Compiling..." : "Compile", MCompile, "Ctrl+Enter"), item("Jump to PDF", MSync, "Ctrl+Alt+J", hasText), sep(),
                       item(sidebar_ ? "Hide Project" : "Show Project", MSidebar, "Ctrl+B"), item(pdfShown_ ? "Hide PDF Preview" : "Show PDF Preview", MPdf, "Ctrl+Alt+P"),
                       item(panelShown_ ? "Hide Problems and Log" : "Show Problems and Log", MProblems, "Ctrl+J"), sep(),
                       item("Find...", MFind, "Ctrl+F", hasText), item("Replace...", MReplace, "Ctrl+H", hasText), item("Go to Line...", MGoto, "Ctrl+G", hasText), sep(),
                       item("Zoom In", MZoomIn, "Ctrl+="), item("Zoom Out", MZoomOut, "Ctrl+-"), item("Reset Zoom", MZoomReset, "Ctrl+0"), sep(),
                       item("Find in PDF...", MPdfFind, "", pages_.isOpen()), item("Compile This File Instead", MSetMain, "Ctrl+Alt+M", t && !t->path.empty()), item("Keyboard Shortcuts", MShortcuts, "F1")};
    } else if (which == BMenuEdit) {
        menu_.items = {item("Undo", MUndo, "Ctrl+Z", hasText), item("Redo", MRedo, "Ctrl+Y", hasText), sep(),
                       item("Cut", MCut, "Ctrl+X", hasText), item("Copy", MCopy, "Ctrl+C", hasText), item("Paste", MPaste, "Ctrl+V", hasText), item("Select All", MSelectAll, "Ctrl+A", hasText), sep(),
                       item("Find...", MFindMenu, "Ctrl+F", hasText), item("Replace...", MReplaceMenu, "Ctrl+H", hasText), item("Find in Files...", MFindFiles, "Ctrl+Shift+F"), item("Go to Line...", MGotoMenu, "Ctrl+G", hasText), sep(),
                       item("Toggle Comment", MComment, "Ctrl+/", hasText)};
    } else if (which == BMenuHelp) {
        menu_.items = {item("Keyboard Shortcuts", MShortcuts, "F1"), sep(), item("Check for Updates...", MUpdates), item("About Syrax", MAbout)};
    } else if (which == BMenuInsert) {
        menu_.items = {item("Bold", MBold, "Ctrl+B", hasText), item("Italic", MItalic, "Ctrl+I", hasText), item("Underline", MUnderline, "Ctrl+U", hasText), item("Emphasis", MEmph, "Ctrl+E", hasText), item("Monospace", MMono, "", hasText), sep(),
                       item("Inline Math  $...$", MMathInline, "Ctrl+M", hasText), item("Display Math  \\[...\\]", MMathDisplay, "Ctrl+Shift+M", hasText), sep(),
                       item("Bulleted List", MItemize, "", hasText), item("Numbered List", MEnumerate, "", hasText), sep(),
                       item("Table...", MTable, "", hasText), item("Figure...", MFigure, "", hasText), item("Math Symbols", MSymbols), item("Document Outline", MOutline)};
    } else if (which == BMenuTools) {
        menu_.items = {item("Check Document", MCheck, "", hasText), item("Word Count...", MWordCount, "", hasText), sep(),
                       item(spellOn_ ? "Spell Check: on" : "Spell Check: off", MSpell), item(autosave_ ? "Autosave: on" : "Autosave: off", MAutosave), item(std::format("Autosave Every: {}", autosaveSec_ >= 60 ? std::to_string(autosaveSec_ / 60) + " min" : std::to_string(autosaveSec_) + " s"), MAutosaveEvery), item("Spell Language: " + (spellLang_.empty() ? std::string("default") : spellLang_), MSpellLang), item("Find in Files...", MFindFiles, "Ctrl+Shift+F"), sep(),
                       item("Export Project as ZIP", MZip, "", tree_.isOpen()), item("Remove Auxiliary Files", MClean, "", tree_.isOpen()), sep(), item("Check Tools...", MTools)};
    } else if (which == -2) {   // a tab
        menu_.items = {item("Close", MCloseTab, "Ctrl+W"), item("Close All", MCloseAll, "Ctrl+Shift+W"), sep(), item("Compile This File Instead", MSetMain, "Ctrl+Alt+M", t && !t->path.empty())};
    }
    auto p = painter();
    const float W = static_cast<float>(physical(wLog_, scale_)), H = static_cast<float>(physical(hLog_, scale_));
    menu_.place(p, anchor.x, anchor.bottom() + (anchor.h > 0 ? std::round(4 * S()) : 0), W, H);
    menu_.open = true;
    menu_.hover = -1;
}

void App::openEditorMenu(float x, float y) {
    TextDocument* d = doc();
    if (!d) return;
    menu_ = {};
    menuKind_ = -3;
    spellWord_.clear();
    const std::string& line = d->buf.line(d->cursor.line);
    if (spellOn_ && spell_.available() && (d->lang == nullptr || d->lang->latex)) {
        for (const auto& m : spell_.check(line)) {
            if (d->cursor.col < m.col || d->cursor.col > m.col + m.len) continue;
            spellWord_ = line.substr(static_cast<std::size_t>(m.col), static_cast<std::size_t>(m.len));
            spellAt_ = {d->cursor.line, m.col};
            spellLen_ = m.len;
            const auto sug = spell_.suggest(spellWord_, 6);
            for (std::size_t i = 0; i < sug.size(); ++i) menu_.items.push_back(item(sug[i], MSuggest0 + static_cast<int>(i)));
            if (sug.empty()) menu_.items.push_back(item("No suggestions", 0, "", false));
            menu_.items.push_back(item("Add \"" + spellWord_ + "\" to Dictionary", MAddDict));
            menu_.items.push_back(item("Ignore", MIgnore));
            menu_.items.push_back(sep());
            menuSuggestions_ = sug;
            break;
        }
    }
    menu_.items.push_back(item("Cut", MCut, "Ctrl+X", d->hasSelection()));
    menu_.items.push_back(item("Copy", MCopy, "Ctrl+C", d->hasSelection()));
    menu_.items.push_back(item("Paste", MPaste, "Ctrl+V"));
    menu_.items.push_back(item("Select All", MSelectAll, "Ctrl+A"));
    auto p = painter();
    menu_.place(p, x, y, static_cast<float>(physical(wLog_, scale_)), static_cast<float>(physical(hLog_, scale_)));
    menu_.open = true;
    menu_.hover = -1;
}

void App::openMainMenu(const Rect& anchor) {
    menu_ = {};
    menuKind_ = BToolMain;
    mainChoices_.clear();
    if (!root_.empty()) {   // the .tex files of the project that start a document
        std::error_code ec;
        int seen = 0;
        for (auto it = fs::recursive_directory_iterator(root_, fs::directory_options::skip_permission_denied, ec); it != fs::recursive_directory_iterator() && mainChoices_.size() < 30; it.increment(ec)) {
            if (ec || ++seen > 4000) break;
            const std::string name = it->path().filename().string();
            if (it->is_directory(ec) && (name.starts_with(".") || name == "build" || name == "node_modules")) { it.disable_recursion_pending(); continue; }
            if (!it->is_regular_file(ec) || it->path().extension() != ".tex") continue;
            std::ifstream in(it->path());
            std::string head(4096, '\0');
            in.read(head.data(), 4096);
            head.resize(static_cast<std::size_t>(in.gcount()));
            if (head.find("\\documentclass") != std::string::npos) mainChoices_.push_back(it->path().string());
        }
        std::ranges::sort(mainChoices_);
    }
    for (std::size_t i = 0; i < mainChoices_.size(); ++i) {
        std::error_code rec;
        ui::MenuItem m = item(fs::relative(mainChoices_[i], root_, rec).generic_string(), 800 + static_cast<int>(i));
        menu_.items.push_back(m);
    }
    if (mainChoices_.empty()) menu_.items.push_back(item(root_.empty() ? "Open a project first" : "No document with \\documentclass", 0, "", false));
    auto p = painter();
    menu_.place(p, anchor.x, anchor.bottom() + std::round(4 * S()), static_cast<float>(physical(wLog_, scale_)), static_cast<float>(physical(hLog_, scale_)));
    menu_.open = true;
    menu_.hover = -1;
}

void App::openTreeMenu(float x, float y) {
    menu_ = {};
    menuKind_ = 0;
    menuTarget_ = tree_.selected();
    std::error_code ec;
    const bool isDir = !menuTarget_.empty() && fs::is_directory(menuTarget_, ec);
    const bool hasTarget = !menuTarget_.empty();
    menu_.items = {item("New File...", MTreeNewFile), item("New Folder...", MTreeNewFolder), sep()};
    if (hasTarget && !isDir) menu_.items.push_back(item("Open", MTreeOpen));
    if (hasTarget && menuTarget_.ends_with(".tex")) menu_.items.push_back(item("Compile This File", MTreeMain));
    if (hasTarget) { menu_.items.push_back(item("Rename...", MTreeRename)); ui::MenuItem del = item("Delete", MTreeDelete); del.danger = true; menu_.items.push_back(del); }
    menu_.items.push_back(sep());
    menu_.items.push_back(item("Refresh", MTreeRefresh));
    auto p = painter();
    menu_.place(p, x, y, static_cast<float>(physical(wLog_, scale_)), static_cast<float>(physical(hLog_, scale_)));
    menu_.open = true;
    menu_.hover = -1;
}

void App::menuCommand(int id) {
    if (id >= 800 && id < 830) {
        const std::size_t i = static_cast<std::size_t>(id - 800);
        if (i < mainChoices_.size()) { mainFile_ = mainChoices_[i]; setMessage("Compiling " + fs::path(mainFile_).filename().string() + " from now on"); }
        dirty_ = true;
        return;
    }
    if (id >= MSuggest0 && id < MSuggest0 + 20) {
        const std::size_t i = static_cast<std::size_t>(id - MSuggest0);
        if (TextDocument* d = doc(); d && i < menuSuggestions_.size() && !spellWord_.empty()) {
            d->buf.breakGroup();
            d->select(spellAt_, {spellAt_.line, spellAt_.col + spellLen_});
            d->replaceSelection(menuSuggestions_[i]);
            d->buf.breakGroup();
            lastEdit_ = Clock::now();
        }
        dirty_ = true;
        return;
    }
    switch (id) {
        case MBold: command("bold"); break;
        case MItalic: command("italic"); break;
        case MUnderline: command("underline"); break;
        case MEmph: command("emph"); break;
        case MMono: command("mono"); break;
        case MMathInline: command("math-inline"); break;
        case MMathDisplay: command("math-display"); break;
        case MItemize: command("itemize"); break;
        case MEnumerate: command("enumerate"); break;
        case MTable: command("insert-table"); break;
        case MFigure: command("insert-figure"); break;
        case MSymbols: command("side-symbols"); break;
        case MOutline: command("side-outline"); break;
        case MWordCount: command("wordcount"); break;
        case MTools: command("tools"); break;
        case MUpdates: command("updates"); break;
        case MCheck: command("check"); break;
        case MZip: command("export-zip"); break;
        case MClean: command("clean-aux"); break;
        case MUndo: if (TextDocument* d = doc()) d->undo(); break;
        case MRedo: if (TextDocument* d = doc()) d->redo(); break;
        case MFindMenu: command("find"); break;
        case MReplaceMenu: command("replace"); break;
        case MGotoMenu: command("goto"); break;
        case MComment: if (TextDocument* d = doc()) d->toggleComment(); break;
        case MProjects: command("projects"); break;
        case MAutosave: command("autosave"); break;
        case MAutosaveEvery: command("autosave-every"); break;
        case MAbout: setMessage(std::format("Syrax {}: a LaTeX editor on darksister, MIT licence", SYRAX_VERSION_FULL), false, 6); break;
        case MSpell: command("spell"); break;
        case MSpellLang: command("spell-language"); break;
        case MFindFiles: command("find-in-files"); break;
        case MPdfFind: command("pdf-find"); break;
        case MCut: case MCopy: if (TextDocument* d = doc()) { if (d->hasSelection()) { win_.setClipboard(d->selectedText()); if (id == MCut) { d->buf.breakGroup(); d->deleteSelection(); } } } break;
        case MPaste: if (TextDocument* d = doc()) { const std::string t = win_.clipboard(); if (!t.empty()) d->insertText(t); } break;
        case MSelectAll: if (TextDocument* d = doc()) d->selectAll(); break;
        case MAddDict: spell_.add(spellWord_); break;
        case MIgnore: spell_.ignore(spellWord_); break;
        case MNewFile: command("new-file"); break;
        case MNewDoc: command("new-untitled"); break;
        case MTemplates: command("templates"); break;
        case MOpenFolder: command("open-folder"); break;
        case MOpenFile: command("open-file"); break;
        case MSave: command("save"); break;
        case MSaveAs: command("save-as"); break;
        case MSaveAll: command("save-all"); break;
        case MCloseTab: command("close-tab"); break;
        case MCloseAll: command("close-all"); break;
        case MCloseProject: command("close-project"); break;
        case MQuit: command("quit"); break;
        case MSidebar: command("toggle-sidebar"); break;
        case MPdf: command("toggle-pdf"); break;
        case MProblems: command("toggle-panel"); break;
        case MLog: command("log"); break;
        case MFind: command("find"); break;
        case MReplace: command("replace"); break;
        case MGoto: command("goto"); break;
        case MZoomIn: command("font-bigger"); break;
        case MZoomOut: command("font-smaller"); break;
        case MZoomReset: command("font-reset"); break;
        case MSetMain: command("set-main"); break;
        case MShortcuts: command("shortcuts"); break;
        case MCompile: command("compile"); break;
        case MSync: command("sync"); break;
        case MTreeNewFile: command("new-file"); break;
        case MTreeNewFolder: command("new-folder"); break;
        case MTreeRename: if (!menuTarget_.empty()) { promptTarget_ = menuTarget_; openPrompt(PromptKind::Rename, fs::path(menuTarget_).filename().string()); } break;
        case MTreeDelete:
            if (!menuTarget_.empty()) confirm({PendingAction::Kind::Delete, -1, menuTarget_}, "Delete " + fs::path(menuTarget_).filename().string() + "? This cannot be undone.");
            break;
        case MTreeMain: mainFile_ = menuTarget_; setMessage("Compiling " + fs::path(menuTarget_).filename().string() + " from now on"); break;
        case MTreeRefresh: tree_.refresh(); refreshBib(); break;
        case MTreeOpen: openPath(menuTarget_); break;
        default: break;
    }
    dirty_ = true;
}

void App::drawMenu() {
    if (!menu_.open) return;
    auto p = painter();
    menu_.draw(p);
}

// ------------------------------------------------------------------------------------------------ prompts

void App::openPrompt(PromptKind k, const std::string& initial) {
    closeCompletion();
    promptKind_ = k;
    promptError_.clear();
    prompt_.clear();
    auto field = [&](const char* label, const std::string& text) {
        ui::PromptField f;
        f.label = label;
        f.set(text);
        prompt_.push_back(std::move(f));
    };
    std::string seed = initial;
    if (TextDocument* d = doc(); d && (k == PromptKind::Find || k == PromptKind::Replace) && d->hasSelection()) {
        const std::string s = d->selectedText();
        if (s.find('\n') == std::string::npos && s.size() < 80) seed = s;
    }
    switch (k) {
        case PromptKind::Find: field("Find", seed); break;
        case PromptKind::Replace: field("Find", seed); field("Replace", ""); break;
        case PromptKind::GotoLine: field("Go to line", ""); break;
        case PromptKind::PdfFind: field("Find in PDF", ""); break;
        case PromptKind::NewFile: field("New file", initial); break;
        case PromptKind::NewFolder: field("New folder", initial); break;
        case PromptKind::Rename: field("Rename", initial); break;
        default: break;
    }
    promptActive_ = 0;
    if (!prompt_.empty()) {
        if (k == PromptKind::NewFile || k == PromptKind::Rename) {   // select the name, not the extension
            const auto dot = prompt_[0].text.rfind('.');
            prompt_[0].select(0, dot == std::string::npos || dot == 0 ? prompt_[0].text.size() : dot);
        } else prompt_[0].selectAll();
    }
    layout();
}

void App::closePrompt() {
    if (promptKind_ == PromptKind::PdfFind) { pdfFindHits_.clear(); pdfFindGroup_.clear(); pdfFindCur_ = -1; }
    promptKind_ = PromptKind::None;
    prompt_.clear();
    promptError_.clear();
    dirty_ = true;
}

void App::findStep(bool forward) {
    TextDocument* d = doc();
    if (!d || prompt_.empty() || prompt_[0].text.empty()) return;
    if (!d->find(prompt_[0].text, forward, matchCase_, false)) { promptError_ = "No results"; return; }
    promptError_.clear();
    ensureCursorVisible(*d);
    caret_.doc = nullptr;
}

void App::replaceOne() {
    TextDocument* d = doc();
    if (!d || prompt_.size() < 2 || prompt_[0].text.empty()) return;
    d->replaceCurrent(prompt_[0].text, prompt_[1].text, matchCase_);
    ensureCursorVisible(*d);
    lastEdit_ = Clock::now();
}

void App::replaceAll() {
    TextDocument* d = doc();
    if (!d || prompt_.size() < 2 || prompt_[0].text.empty()) return;
    const int n = d->replaceAll(prompt_[0].text, prompt_[1].text, matchCase_);
    setMessage(n ? std::format("Replaced {} occurrence{}", n, n == 1 ? "" : "s") : "No results", n == 0);
    lastEdit_ = Clock::now();
}

bool App::promptKey(const KeyEvent& k) {
    if (prompt_.empty()) return false;
    if (k.key == Key::Escape) { closePrompt(); return true; }
    if (k.alt && !k.ctrl && k.key == Key::Char && k.ch == 'c' && (promptKind_ == PromptKind::Find || promptKind_ == PromptKind::Replace)) { matchCase_ = !matchCase_; return true; }
    if (k.key == Key::Tab && prompt_.size() > 1) { promptActive_ = (promptActive_ + (k.shift ? static_cast<int>(prompt_.size()) - 1 : 1)) % static_cast<int>(prompt_.size()); return true; }
    LineEdit& f = prompt_[static_cast<std::size_t>(promptActive_)];
    TextDocument* d = doc();
    if (k.key == Key::Enter) {
        const std::string text = prompt_[0].text;
        switch (promptKind_) {
            case PromptKind::Find: findStep(!k.shift); break;
            case PromptKind::PdfFind: pdfFindStep(!k.shift); break;
            case PromptKind::Replace: if (promptActive_ == 1) replaceOne(); else findStep(!k.shift); break;
            case PromptKind::GotoLine:
                if (d) {
                    const int line = std::atoi(text.c_str());
                    if (line >= 1 && line <= d->buf.lineCount()) { d->gotoLine(line - 1); ensureCursorVisible(*d); caret_.doc = nullptr; closePrompt(); }
                    else promptError_ = std::format("1 - {}", d->buf.lineCount());
                } else closePrompt();
                break;
            case PromptKind::NewFile: if (!text.empty()) { createFile(text, false); if (message_.find("already") == std::string::npos && message_.find("valid") == std::string::npos) closePrompt(); else promptError_ = message_; } break;
            case PromptKind::NewFolder: if (!text.empty()) { createFile(text, true); closePrompt(); } break;
            case PromptKind::Rename: renameEntry(promptTarget_, text); closePrompt(); break;
            default: break;
        }
        return true;
    }
    if ((k.key == Key::Up || k.key == Key::Down) && (promptKind_ == PromptKind::Find || promptKind_ == PromptKind::Replace)) { findStep(k.key == Key::Down); return true; }
    const std::string before = f.text;
    if (f.key(k, [this] { return win_.clipboard(); }, [this](const std::string& t) { win_.setClipboard(t); })) {
        promptError_.clear();
        if (promptKind_ == PromptKind::PdfFind && f.text != before) pdfFindUpdate();
        if (promptActive_ == 0 && f.text != before && d && (promptKind_ == PromptKind::Find || promptKind_ == PromptKind::Replace) && !f.text.empty()) {
            if (d->find(f.text, true, matchCase_, true)) { ensureCursorVisible(*d); caret_.doc = nullptr; } else promptError_ = "No results";
        }
        return true;
    }
    // other keys (a plain character the field does not take, arrows in the editor) do not leak through to the text behind the bar
    return !k.ctrl && !k.alt && k.key != Key::F1 && k.key != Key::F5;
}

// ------------------------------------------------------------------------------------------------ dialogs

void App::openWizard(DialogKind k) {
    if (!doc()) { setMessage("Open a document first", true); return; }
    dlgF_.assign(4, LineEdit{});
    dlgFocus_ = 0;
    dlgChk_ = {true, true, true, true};
    if (k == DialogKind::Table) { dlgF_[0].set("3"); dlgF_[1].set("3"); }
    if (k == DialogKind::Figure) {
        dlgF_[3].set("80");
        dlgImages_.clear();
        if (!root_.empty()) {
            std::error_code ec;
            static const std::unordered_set<std::string> exts = {".png", ".jpg", ".jpeg", ".pdf", ".svg", ".eps"};
            for (auto it = fs::recursive_directory_iterator(root_, fs::directory_options::skip_permission_denied, ec); it != fs::recursive_directory_iterator() && dlgImages_.size() < 200; it.increment(ec)) {
                if (ec) break;
                const std::string name = it->path().filename().string();
                if (it->is_directory(ec) && (name.starts_with(".") || name == "build")) { it.disable_recursion_pending(); continue; }
                std::string e = it->path().extension().string();
                std::ranges::transform(e, e.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
                if (it->is_regular_file(ec) && exts.contains(e) && it->path().stem().string() != fs::path(pdfPath_).stem().string())
                    dlgImages_.push_back(fs::relative(it->path(), root_, ec).generic_string());
            }
            std::ranges::sort(dlgImages_);
        }
    }
    openDialog(k);
}

void App::applyWizard() {
    const DialogKind k = dialog_;
    if (k == DialogKind::Table) {
        analysis::TableSpec t;
        t.rows = std::atoi(dlgF_[0].text.c_str());
        t.cols = std::atoi(dlgF_[1].text.c_str());
        t.caption = dlgF_[2].text;
        t.label = dlgF_[3].text;
        t.header = dlgChk_[0]; t.borders = dlgChk_[1]; t.centered = dlgChk_[2]; t.floating = dlgChk_[3];
        if (t.rows < 1 || t.cols < 1) { setMessage("Rows and columns must be at least 1", true); return; }
        closeDialog();
        insertSnippet(analysis::makeTable(t));
    } else if (k == DialogKind::Figure) {
        analysis::FigureSpec f;
        f.file = dlgF_[0].text;
        f.caption = dlgF_[1].text;
        f.label = dlgF_[2].text;
        f.widthPercent = std::atoi(dlgF_[3].text.c_str());
        if (f.file.empty()) { setMessage("Choose an image file", true); return; }
        closeDialog();
        insertSnippet(analysis::makeFigure(f));
    } else closeDialog();
}

void App::openDialog(DialogKind k) {
    closeCompletion();
    dialog_ = k;
    dialogOpened_ = Clock::now();
    if (k == DialogKind::Templates) { dlgSel_ = 0; dlgName_.set(root_.empty() ? "" : (fs::exists(fs::path(root_) / "main.tex") ? "chapter.tex" : "main.tex")); }
}

void App::addRecentProject(const std::string& dir) {
    std::erase(recentProjects_, dir);
    recentProjects_.insert(recentProjects_.begin(), dir);
    if (recentProjects_.size() > 20) recentProjects_.resize(20);
    saveSettings();
}

void App::addRecentFile(const std::string& path) {
    std::erase(recentFiles_, path);
    recentFiles_.insert(recentFiles_.begin(), path);
    if (recentFiles_.size() > 30) recentFiles_.resize(30);
}

void App::closeDialog() {
    dialog_ = DialogKind::None;
    pending_ = {};
    dirty_ = true;
}

void App::message(std::string title, std::string text) {
    dlgTitle_ = std::move(title);
    dlgText_ = std::move(text);
    openDialog(DialogKind::Message);
}

void App::confirm(PendingAction a, std::string text) {
    pending_ = std::move(a);
    dlgText_ = std::move(text);
    dlgTitle_ = pending_.kind == PendingAction::Kind::Delete ? "Delete" : "Unsaved changes";
    openDialog(DialogKind::Confirm);
}

void App::runPending(bool save) {
    const PendingAction a = pending_;
    closeDialog();
    switch (a.kind) {
        case PendingAction::Kind::CloseTab:
            if (a.tab < 0 || a.tab >= static_cast<int>(tabs_.size())) return;
            if (save) {
                Tab& t = *tabs_[static_cast<std::size_t>(a.tab)];
                if (t.path.empty()) { cur_ = a.tab; saveCurrentAs(); return; }   // the file chooser decides; the tab stays open
                if (!saveTab(a.tab)) return;
            }
            closeTab(a.tab);
            break;
        case PendingAction::Kind::Quit:
            if (save) saveAll();
            running_ = false;
            break;
        case PendingAction::Kind::CloseProject:
            if (save) saveAll();
            for (auto& t : tabs_) if (t->doc) t->doc->buf.markSaved();
            closeProject();
            break;
        case PendingAction::Kind::Delete:
            if (save) deleteEntry(a.path);
            break;
        default: break;
    }
}

bool App::dialogKey(const KeyEvent& k) {
    if (dialog_ == DialogKind::Templates) {
        const int n = static_cast<int>(tex::templates().size());
        if (k.key == Key::Escape) { closeDialog(); return true; }
        if (k.key == Key::Up) { dlgSel_ = (dlgSel_ + n - 1) % n; return true; }
        if (k.key == Key::Down) { dlgSel_ = (dlgSel_ + 1) % n; return true; }
        if (k.key == Key::Enter) { const std::string name = dlgName_.text; const int sel = dlgSel_; closeDialog(); applyTemplate(sel, name); return true; }
        dlgName_.key(k, [this] { return win_.clipboard(); }, [this](const std::string& t) { win_.setClipboard(t); });
        return true;
    }
    if (dialog_ == DialogKind::Projects) {
        if (k.key == Key::Escape) closeDialog();
        else if (k.key == Key::Tab) { projTab_ = 1 - projTab_; recentScroll_ = 0; }
        else if (k.key == Key::Enter && !recentShown_.empty()) dialogClick(BDlgRecent0, false);
        return true;
    }
    if (dialog_ == DialogKind::Table || dialog_ == DialogKind::Figure) {
        if (k.key == Key::Escape) { closeDialog(); return true; }
        if (k.key == Key::Enter) { applyWizard(); return true; }
        if (k.key == Key::Tab) { dlgFocus_ = (dlgFocus_ + (k.shift ? 3 : 1)) % 4; return true; }
        if (dlgFocus_ >= 0 && dlgFocus_ < static_cast<int>(dlgF_.size())) dlgF_[static_cast<std::size_t>(dlgFocus_)].key(k, [this] { return win_.clipboard(); }, [this](const std::string& t) { win_.setClipboard(t); });
        return true;
    }
    if (dialog_ == DialogKind::Confirm) {
        if (k.key == Key::Escape) { closeDialog(); return true; }
        if (k.key == Key::Enter) { runPending(true); return true; }
        if (k.key == Key::Char && !k.ctrl && !k.alt && k.ch == 'd' && pending_.kind != PendingAction::Kind::Delete) { runPending(false); return true; }
        return true;
    }
    if (k.key == Key::Escape || k.key == Key::Enter) closeDialog();
    return true;
}

void App::dialogClick(int id, bool dbl) {
    switch (dialog_) {
        case DialogKind::Templates:
            if (id >= BDlgRow0 && id < BDlgRow0 + static_cast<int>(tex::templates().size())) {
                dlgSel_ = id - BDlgRow0;
                if (dbl) { const std::string name = dlgName_.text; const int sel = dlgSel_; closeDialog(); applyTemplate(sel, name); }
            } else if (id == BDlgOk) { const std::string name = dlgName_.text; const int sel = dlgSel_; closeDialog(); applyTemplate(sel, name); }
            else if (id == BDlgCancel || id == -1) closeDialog();
            break;
        case DialogKind::Projects:
            if (id >= BDlgProjTab0 && id < BDlgProjTab0 + 2) { projTab_ = id - BDlgProjTab0; recentScroll_ = 0; }
            else if (id >= BDlgRecentDel0 && id < BDlgRecentDel0 + 200) {
                const std::size_t i = static_cast<std::size_t>(id - BDlgRecentDel0);
                if (i < recentShown_.size()) { std::erase(projTab_ == 0 ? recentProjects_ : recentFiles_, recentShown_[i]); saveSettings(); }
            } else if (id >= BDlgRecent0 && id < BDlgRecent0 + 200) {
                const std::size_t i = static_cast<std::size_t>(id - BDlgRecent0);
                if (i < recentShown_.size()) { const std::string path = recentShown_[i]; const bool proj = projTab_ == 0; closeDialog(); if (proj) openProject(path); else openPath(path); }
            }
            else if (id == BOpenFolder) { closeDialog(); command("open-folder"); }
            else if (id == BOpenFile) { closeDialog(); command("open-file"); }
            else if (id == BTemplates) { closeDialog(); command("templates"); }
            else if (id == BNewDoc) { closeDialog(); command("new-untitled"); }
            else if (id == -1) closeDialog();
            break;
        case DialogKind::Table: case DialogKind::Figure:
            if (id >= BDlgF0 && id < BDlgF0 + 4) dlgFocus_ = id - BDlgF0;
            else if (id >= BDlgChk0 && id < BDlgChk0 + 4) dlgChk_[static_cast<std::size_t>(id - BDlgChk0)] = !dlgChk_[static_cast<std::size_t>(id - BDlgChk0)];
            else if (id >= BImgRow0 && id < BImgRow0 + 1000) { const std::size_t i = static_cast<std::size_t>(id - BImgRow0); if (i < dlgImages_.size()) dlgF_[0].set(dlgImages_[i]); }
            else if (id == BDlgOk) applyWizard();
            else if (id == BDlgCancel || id == -1) closeDialog();
            break;
        case DialogKind::Tools: toolsClick(id); break;
        case DialogKind::Update: updatesClick(id); break;
        case DialogKind::Confirm:
            if (id == BDlgOk) runPending(true);
            else if (id == BDlgDiscard) runPending(false);
            else if (id == BDlgCancel) closeDialog();
            break;
        default:
            if (id == BDlgOk || id == -1) closeDialog();
            break;
    }
}

void App::drawDialog() {
    if (dialog_ == DialogKind::None) return;
    const float s = S();
    const float W = static_cast<float>(physical(wLog_, scale_)), H = static_cast<float>(physical(hLog_, scale_));
    auto p = painter();
    const Rect area{0, 0, W, H};
    ui::dimBackdrop(p, dstyle_, area);
    const float bh = std::round(uiH() + 16 * s);
    if (dialog_ == DialogKind::Templates) {
        const Rect r = ui::modalPanel(hits_, area, s, 800, 520);
        ui::splitPanel(p, dstyle_, r, std::round(260 * s));
        const float side = std::round(260 * s), gap = std::round(6 * s);
        const Rect sideR{r.x, r.y, side, r.h}, mainR{r.x + side + gap, r.y, r.w - side - gap, r.h};
        float y = r.y + std::round(18 * s);
        p.label(sideR.x + std::round(18 * s), y, uiH(), "Templates", theme::text);
        y += uiH() + std::round(14 * s);
        const auto& all = tex::templates();
        for (std::size_t i = 0; i < all.size(); ++i) {
            const Rect row{sideR.x + std::round(8 * s), y, sideR.w - std::round(16 * s), std::round(uiH() * 2 + 14 * s)};
            ui::sectionRow(p, hits_, dstyle_, row, "", BDlgRow0 + static_cast<int>(i), static_cast<int>(i) == dlgSel_);
            p.label(row.x + std::round(14 * s), row.y + std::round(6 * s), uiH(), all[i].name, static_cast<int>(i) == dlgSel_ ? theme::text : theme::dim, row.right() - 8 * s);
            p.label(row.x + std::round(14 * s), row.y + std::round(8 * s) + uiH(), uiH(), all[i].category, theme::lineNum);
            y += row.h + std::round(4 * s);
        }
        // preview on the right
        const auto& t = all[static_cast<std::size_t>(std::clamp(dlgSel_, 0, static_cast<int>(all.size()) - 1))];
        float py = mainR.y + std::round(18 * s);
        p.label(mainR.x + std::round(20 * s), py, uiH(), t.name, theme::text);
        py += uiH() + std::round(4 * s);
        p.label(mainR.x + std::round(20 * s), py, uiH(), t.description, theme::dim, mainR.right() - std::round(20 * s));
        py += uiH() + std::round(14 * s);
        const Rect code{mainR.x + std::round(16 * s), py, mainR.w - std::round(32 * s), mainR.bottom() - py - bh - std::round(34 * s)};
        fill(code, Color::rgb(0x07080a), 8 * s);
        std::istringstream in(t.body);
        std::string line;
        float ly = code.y + std::round(8 * s);
        TextDocument tmp;
        tmp.lang = langForPath("x.tex");
        tmp.hl.setLang(tmp.lang);
        tmp.buf.setText(t.body);
        std::vector<Tok> toks;
        int ln = 0;
        while (std::getline(in, line) && ly + lh() < code.bottom() - 4 * s) {
            tmp.hl.highlight(tmp.buf, ln, toks);
            float x = code.x + std::round(12 * s);
            std::size_t i = 0;
            while (i < line.size() && x < code.right() - 6 * s) {
                std::size_t j = i;
                const Tok tk = i < toks.size() ? toks[i] : Tok::Normal;
                while (j < line.size() && (j < toks.size() ? toks[j] : Tok::Normal) == tk) j = utf8Next(line, j);
                x = dl_.text(font_, x, ly, std::string_view(line).substr(i, j - i), theme::syntax(tk), code.right() - 6 * s);
                i = j;
            }
            ly += lh();
            ++ln;
        }
        // file name and buttons
        const float by = mainR.bottom() - bh - std::round(16 * s);
        const float nameW = std::round(190 * s);
        p.label(mainR.x + std::round(20 * s), by, bh, "File name", theme::dim);
        ui::textField(p, hits_, dstyle_, {mainR.x + std::round(20 * s) + uiW("File name") + std::round(12 * s), by, nameW, bh}, dlgName_, true, BDlgField, root_.empty() ? "(opens as a new document)" : "main.tex", caretOn_);
        const float bw = std::round(110 * s);
        ui::button(p, hits_, dstyle_, {mainR.right() - std::round(16 * s) - bw, by, bw, bh}, "Use", BDlgOk, true);
        ui::button(p, hits_, dstyle_, {mainR.right() - std::round(16 * s) - 2 * bw - std::round(8 * s), by, bw, bh}, "Cancel", BDlgCancel, false);
        return;
    }
    if (dialog_ == DialogKind::Confirm || dialog_ == DialogKind::Message) {
        const Rect r = ui::modalPanel(hits_, area, s, 460, 172);
        p.fill(r, dstyle_.mainBg, std::round(14 * s));
        p.fill(r.x, r.y, r.w, 1, Color::rgb(0xffffff, 0), 0);
        dl_.ring(font_, r.x, r.y, r.w, r.h, theme::pillEdge, std::round(14 * s), std::max(1.0f, std::round(0.8f * s)));
        p.label(r.x + std::round(24 * s), r.y + std::round(20 * s), uiH(), dlgTitle_, theme::text);
        // wrap the text on spaces
        std::string line, word;
        float y = r.y + std::round(20 * s) + uiH() + std::round(12 * s);
        std::istringstream words(dlgText_);
        const float maxW = r.w - std::round(48 * s);
        while (words >> word) {
            const std::string next = line.empty() ? word : line + " " + word;
            if (uiW(next) > maxW && !line.empty()) { p.label(r.x + std::round(24 * s), y, uiH(), line, theme::dim); y += uiH() + std::round(3 * s); line = word; }
            else line = next;
        }
        if (!line.empty()) p.label(r.x + std::round(24 * s), y, uiH(), line, theme::dim);
        const float by = r.bottom() - bh - std::round(18 * s);
        float bx = r.right() - std::round(20 * s);
        if (dialog_ == DialogKind::Message) {
            const float bw = std::round(100 * s);
            ui::button(p, hits_, dstyle_, {bx - bw, by, bw, bh}, "OK", BDlgOk, true);
        } else {
            const bool del = pending_.kind == PendingAction::Kind::Delete;
            const float w1 = std::round(del ? 100 * s : 90 * s), w2 = std::round(120 * s), w3 = std::round(90 * s);
            ui::button(p, hits_, dstyle_, {bx - w1, by, w1, bh}, del ? "Delete" : "Save", BDlgOk, true);
            bx -= w1 + std::round(8 * s);
            if (!del) { ui::button(p, hits_, dstyle_, {bx - w2, by, w2, bh}, "Don't Save", BDlgDiscard, false); bx -= w2 + std::round(8 * s); }
            ui::button(p, hits_, dstyle_, {bx - w3, by, w3, bh}, "Cancel", BDlgCancel, false);
        }
        return;
    }
    if (dialog_ == DialogKind::Tools) { drawToolsDialog(area); return; }
    if (dialog_ == DialogKind::Update) { drawUpdateDialog(area); return; }
    if (dialog_ == DialogKind::Projects) { drawProjects(ui::modalPanel(hits_, area, s, 840, 500)); return; }
    if (dialog_ == DialogKind::Table || dialog_ == DialogKind::Figure || dialog_ == DialogKind::WordCount) {
        const bool table = dialog_ == DialogKind::Table, figure = dialog_ == DialogKind::Figure;
        const Rect r = ui::modalPanel(hits_, area, s, 520, table ? 470 : figure ? 520 : 400);
        p.fill(r, dstyle_.mainBg, std::round(14 * s));
        dl_.ring(font_, r.x, r.y, r.w, r.h, theme::pillEdge, std::round(14 * s), std::max(1.0f, std::round(0.8f * s)));
        p.label(r.x + std::round(24 * s), r.y + std::round(20 * s), uiH(), table ? "Insert table" : figure ? "Insert figure" : "Word count", theme::text);
        float y = r.y + std::round(20 * s) + uiH() + std::round(18 * s);
        const float lx = r.x + std::round(24 * s), fx = r.x + std::round(150 * s), fw = r.right() - fx - std::round(24 * s);
        auto field = [&](int i, const char* name, const char* hint) {
            p.label(lx, y, bh, name, theme::dim);
            ui::textField(p, hits_, dstyle_, {fx, y, fw, bh}, dlgF_[static_cast<std::size_t>(i)], dlgFocus_ == i, BDlgF0 + i, hint, caretOn_);
            y += bh + std::round(10 * s);
        };
        auto check = [&](int i, const char* name) {
            ui::checkbox(p, hits_, dstyle_, {fx, y, fw, bh}, dlgChk_[static_cast<std::size_t>(i)], name, BDlgChk0 + i);
            y += bh + std::round(4 * s);
        };
        if (table) {
            field(0, "Rows", "3"); field(1, "Columns", "3"); field(2, "Caption", "optional"); field(3, "Label", "tab:results");
            y += std::round(4 * s);
            check(0, "First row is a header"); check(1, "Lines between cells"); check(2, "Centered"); check(3, "Floating table with caption");
        } else if (figure) {
            field(0, "Image file", "figures/plot.png");
            const float listH = std::round(uiH() * 5 + 24 * s);
            fill(fx, y, fw, listH, Color::rgb(0x07080a), 8 * s);
            if (dlgImages_.empty()) p.labelCenter(fx + fw / 2, y, listH, root_.empty() ? "Open a project to pick from its images" : "No images in this project", theme::lineNum);
            for (std::size_t i = 0; i < dlgImages_.size() && static_cast<float>(i) < 5; ++i) {
                const Rect row{fx + 4 * s, y + 4 * s + static_cast<float>(i) * (uiH() + 4 * s), fw - 8 * s, uiH() + 4 * s};
                hits_.add(row, BImgRow0 + static_cast<int>(i));
                if (hits_.hot(BImgRow0 + static_cast<int>(i)) || dlgF_[0].text == dlgImages_[i]) fill(row, theme::sideSel, 5 * s);
                p.label(row.x + 8 * s, row.y, row.h, dlgImages_[i], theme::text.mix(theme::dim, 0.3f), row.right() - 8 * s);
            }
            y += listH + std::round(12 * s);
            field(1, "Caption", "optional"); field(2, "Label", "fig:plot"); field(3, "Width (% of text)", "80");
        } else if (TextDocument* d = doc()) {
            const analysis::WordStats st = analysis::countWords(d->buf.text());
            const std::array<std::pair<std::string, int>, 9> rows = {{{"Words in text", st.words}, {"Words in headings", st.headingWords}, {"Words in captions", st.captionWords}, {"Total words", st.total()},
                {"Letters and digits", st.characters}, {"Inline formulas", st.inlineMath}, {"Display formulas", st.displayMath}, {"Figures", st.figures}, {"Tables", st.tables}}};
            for (std::size_t i = 0; i < rows.size(); ++i) {
                const bool total = i == 3;
                if (total) fill(lx, y + 1, r.w - std::round(48 * s), 1, Color::rgb(0xffffff, 14));
                p.label(lx, y, uiH() + 6 * s, rows[i].first, total ? theme::text : theme::dim);
                p.labelRight(r.right() - std::round(24 * s), y, uiH() + 6 * s, std::to_string(rows[i].second), total ? theme::accent : theme::text);
                y += std::round(uiH() + 6 * s);
            }
        }
        const float by = r.bottom() - bh - std::round(18 * s);
        const float bw = std::round(110 * s);
        if (dialog_ == DialogKind::WordCount) ui::button(p, hits_, dstyle_, {r.right() - std::round(24 * s) - bw, by, bw, bh}, "Close", BDlgOk, true);
        else {
            ui::button(p, hits_, dstyle_, {r.right() - std::round(24 * s) - bw, by, bw, bh}, "Insert", BDlgOk, true);
            ui::button(p, hits_, dstyle_, {r.right() - std::round(24 * s) - 2 * bw - std::round(8 * s), by, bw, bh}, "Cancel", BDlgCancel, false);
        }
        return;
    }
    if (dialog_ == DialogKind::Shortcuts) {
        const Rect r = ui::modalPanel(hits_, area, s, 640, 480);
        p.fill(r, dstyle_.mainBg, std::round(14 * s));
        dl_.ring(font_, r.x, r.y, r.w, r.h, theme::pillEdge, std::round(14 * s), std::max(1.0f, std::round(0.8f * s)));
        p.label(r.x + std::round(24 * s), r.y + std::round(18 * s), uiH(), "Keyboard shortcuts", theme::text);
        static constexpr std::array<std::pair<std::string_view, std::string_view>, 32> keys = {{
            {"Ctrl+Enter / F5", "Compile"}, {"Ctrl+Alt+J", "Jump from the source to the PDF"}, {"Double-click in the PDF", "Jump from the PDF to the source"},
            {"Ctrl+S", "Save"}, {"Ctrl+Shift+S", "Save all"}, {"Ctrl+O", "Open folder"}, {"Ctrl+Alt+O", "Open file"},
            {"Ctrl+N", "New file"}, {"Ctrl+Shift+N", "New from template"}, {"Ctrl+W", "Close tab"}, {"Ctrl+Tab", "Next tab"},
            {"Ctrl+Alt+P", "Show or hide the PDF"}, {"Ctrl+J", "Problems and log"},
            {"Ctrl+F / Ctrl+H", "Find / replace"}, {"Ctrl+G", "Go to line"}, {"Ctrl+Space", "Completion"},
            {"Ctrl+/", "Comment lines"}, {"Ctrl+D", "Duplicate lines"}, {"Alt+Up / Down", "Move lines"},
            {"Ctrl+] / Ctrl+[", "Indent / outdent"}, {"Ctrl+Z / Ctrl+Y", "Undo / redo"}, {"Ctrl+= / Ctrl+-", "Zoom the editor"},
            {"Ctrl+Alt+M", "Compile this file instead"}, {"Ctrl+B / I / U", "Bold / italic / underline"}, {"Ctrl+M", "Inline math  (Ctrl+Shift+M: display)"},
            {"Ctrl+Shift+F", "Find in files"}, {"Ctrl+Shift+B", "Show or hide the sidebar"}, {"Right-click", "Spelling suggestions, cut / copy / paste"}, {"Ctrl+Q", "Quit"}, {"F1", "This list"}}};
        const float colW = (r.w - std::round(48 * s)) / 2;
        float y0 = r.y + std::round(18 * s) + uiH() + std::round(16 * s);
        const float rowH = std::round(uiH() + 7 * s);
        for (std::size_t i = 0; i < keys.size(); ++i) {
            const float x = r.x + std::round(24 * s) + (i % 2 ? colW : 0);
            const float y = y0 + static_cast<float>(i / 2) * rowH;
            p.label(x, y, rowH, keys[i].first, theme::accent.mix(theme::text, 0.3f), x + colW * 0.46f);
            p.label(x + colW * 0.46f, y, rowH, keys[i].second, theme::dim, x + colW - std::round(8 * s));
        }
        const float bw = std::round(100 * s);
        ui::button(p, hits_, dstyle_, {r.right() - std::round(24 * s) - bw, r.bottom() - bh - std::round(16 * s), bw, bh}, "Close", BDlgOk, true);
    }
}

// ------------------------------------------------------------------------------------------------ completion

void App::updateCompletion(bool force) {
    TextDocument* d = doc();
    if (!d || d->hasSelection() || !(d->path.empty() || d->path.ends_with(".tex") || d->path.ends_with(".sty") || d->path.ends_with(".cls"))) { closeCompletion(); return; }
    const std::string& line = d->buf.line(d->cursor.line);
    const int col = std::min<int>(d->cursor.col, static_cast<int>(line.size()));
    comp_.clear();
    auto lower = [](std::string s) { std::ranges::transform(s, s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); }); return s; };
    // 1. a command being typed: \sec
    int s = col;
    while (s > 0 && std::isalpha(static_cast<unsigned char>(line[static_cast<std::size_t>(s - 1)])) != 0) --s;
    const bool command = s > 0 && line[static_cast<std::size_t>(s - 1)] == '\\';
    if (command) {
        const std::string prefix = line.substr(static_cast<std::size_t>(s - 1), static_cast<std::size_t>(col - (s - 1)));
        if (prefix.size() >= 2 || force) {
            const std::string lp = lower(prefix);
            for (const auto& sn : tex::snippets())
                if (lower(sn.label).starts_with(lp) && sn.label != prefix) comp_.push_back({sn.label, sn.insert, sn.detail});
            compStart_ = {d->cursor.line, s - 1};
            compPrefix_ = prefix;
        }
    } else {
        // 2. a key inside \cite{...} / \ref{...}
        const auto open = line.rfind('{', static_cast<std::size_t>(col > 0 ? col - 1 : 0));
        if (open != std::string::npos && static_cast<int>(open) < col && line.find('}', open) >= static_cast<std::size_t>(col)) {
            int cmdEnd = static_cast<int>(open);
            int cs = cmdEnd;
            while (cs > 0 && (std::isalpha(static_cast<unsigned char>(line[static_cast<std::size_t>(cs - 1)])) != 0 || line[static_cast<std::size_t>(cs - 1)] == '*')) --cs;
            const std::string cmd = cs > 0 && line[static_cast<std::size_t>(cs - 1)] == '\\' ? line.substr(static_cast<std::size_t>(cs), static_cast<std::size_t>(cmdEnd - cs)) : std::string();
            static const std::unordered_set<std::string> cites = {"cite", "citep", "citet", "citeauthor", "citeyear", "nocite", "parencite", "textcite", "footcite"};
            static const std::unordered_set<std::string> refs = {"ref", "eqref", "autoref", "cref", "Cref", "pageref", "vref", "nameref"};
            const bool isCite = cites.contains(cmd), isRef = refs.contains(cmd);
            if (isCite || isRef) {
                std::size_t ks = open + 1;
                if (const auto comma = line.rfind(',', static_cast<std::size_t>(col > 0 ? col - 1 : 0)); comma != std::string::npos && comma > open && static_cast<int>(comma) < col) ks = comma + 1;
                while (ks < static_cast<std::size_t>(col) && line[ks] == ' ') ++ks;
                const std::string prefix = line.substr(ks, static_cast<std::size_t>(col) - ks);
                const std::string lp = lower(prefix);
                for (const auto& k : isCite ? bibKeys_ : labels_)
                    if (lower(k).find(lp) != std::string::npos && k != prefix) comp_.push_back({k, k, isCite ? "citation" : "label"});
                std::ranges::stable_sort(comp_, [&](const Candidate& a, const Candidate& b) { return lower(a.label).starts_with(lp) > lower(b.label).starts_with(lp); });
                compStart_ = {d->cursor.line, static_cast<int>(ks)};
                compPrefix_ = prefix;
            }
        }
    }
    if (comp_.size() > 80) comp_.resize(80);
    compOpen_ = !comp_.empty();
    compSel_ = 0;
    dirty_ = true;
}

bool App::completionKey(const KeyEvent& k) {
    if (!compOpen_) return false;
    if (k.ctrl || k.alt) return false;
    switch (k.key) {
        case Key::Up: compSel_ = (compSel_ + static_cast<int>(comp_.size()) - 1) % static_cast<int>(comp_.size()); return true;
        case Key::Down: compSel_ = (compSel_ + 1) % static_cast<int>(comp_.size()); return true;
        case Key::Tab: case Key::Enter: acceptCompletion(); return true;
        case Key::Escape: closeCompletion(); return true;
        default: return false;
    }
}

void App::acceptCompletion() {
    TextDocument* d = doc();
    if (!d || !compOpen_ || compSel_ < 0 || compSel_ >= static_cast<int>(comp_.size())) { closeCompletion(); return; }
    const Candidate c = comp_[static_cast<std::size_t>(compSel_)];
    closeCompletion();
    const std::string& line = d->buf.line(d->cursor.line);
    const std::size_t fi = line.find_first_not_of(" \t");
    const std::string indent = line.substr(0, fi == std::string::npos ? line.size() : fi);
    const std::string unit = d->indentUnit();
    std::string text = c.insert;
    const bool begin = text.starts_with("\\begin{");
    std::string env;
    if (begin) {
        env = text.substr(7, text.find('}') - 7);
        const bool isItem = env == "itemize" || env == "enumerate" || env == "description";
        const std::string inner = env == "document" ? std::string() : unit;
        text += "\n" + indent + inner + (isItem ? "\\item " : "") + "\n" + indent + "\\end{" + env + "}";
    }
    d->buf.breakGroup();
    d->select(compStart_, d->cursor);
    d->replaceSelection(text);
    if (begin) {
        const bool isItem = env == "itemize" || env == "enumerate" || env == "description";
        const std::string inner = env == "document" ? std::string() : unit;
        d->setCursor({compStart_.line + 1, static_cast<int>(indent.size() + inner.size()) + (isItem ? 6 : 0)});
    } else {
        std::size_t pos = std::string::npos;
        for (const std::string_view pair : {"{}", "[]"}) {
            const auto p = c.insert.find(pair);
            if (p != std::string::npos && (pos == std::string::npos || p < pos)) pos = p;
        }
        if (pos != std::string::npos) d->setCursor({compStart_.line, compStart_.col + static_cast<int>(pos) + 1});
    }
    ensureCursorVisible(*d);
    lastEdit_ = Clock::now();
    caret_.doc = nullptr;
    // a command that opens a key list (\cite{}) leads straight into the next completion
    updateCompletion();
}

void App::drawCompletion() {
    TextDocument* d = doc();
    if (!compOpen_ || !d || comp_.empty()) return;
    const float line = lh(), s = S();
    constexpr int kRows = 9;
    ui::PopupContent pc;
    pc.total = static_cast<int>(comp_.size());
    pc.first = std::clamp(compSel_ - kRows / 2, 0, std::max(0, pc.total - kRows));
    const int last = std::min(pc.total, pc.first + kRows);
    for (int i = pc.first; i < last; ++i) {
        const auto& c = comp_[static_cast<std::size_t>(i)];
        ui::PopupItem it;
        it.label = c.label;
        it.detail = c.detail;
        it.glyph = c.detail == "environment" ? mdi::Cube : c.detail == "citation" ? 0xF00BA : c.detail == "label" ? 0xF0337 : mdi::Code;
        it.glyphColor = c.detail == "environment" ? theme::syntax(Tok::Type) : c.detail == "math" || c.detail == "greek" ? theme::syntax(Tok::Constant) : c.detail == "structure" ? theme::syntax(Tok::Keyword) : theme::syntax(Tok::Function);
        pc.rows.push_back(std::move(it));
    }
    pc.sel = compSel_ - pc.first;
    pc.cell = cw();
    pc.lineH = line;
    pc.maxWidth = L_.editor.w * 0.8f;
    auto p = painter();
    const ui::PopupMetrics m = ui::popupMetrics(p, pc);
    const float x = L_.textX - std::round(d->scrollX) + static_cast<float>(displayCol(d->buf.line(compStart_.line), compStart_.col, d->tabWidth)) * cw();
    const float lineTop = L_.editor.y + static_cast<float>(compStart_.line) * line - std::round(d->scrollY);
    const float y = ui::popupY(lineTop, line, m.h, static_cast<float>(physical(hLog_, scale_)) - L_.status.h, s);
    const float W = static_cast<float>(physical(wLog_, scale_));
    compRect_ = {std::clamp(x - std::round(6 * s), 4.0f, std::max(4.0f, W - m.w - 4)), y, m.w, m.h};
    ui::drawPopup(p, compRect_, pc, m, theme::popup());
}

}  // namespace syrax

// ------------------------------------------------------------------------------------------------ the project list (as in Daemon's welcome dialog)

namespace syrax {

void App::drawProjects(const Rect& r) {
    const float s = S(), sideW = std::round(300 * s);
    auto p = painter();
    ui::splitPanel(p, dstyle_, r, sideW);
    const float lx = r.x + 36 * s, cw0 = sideW - 56 * s;
    const float lg = std::round(44 * s);
    fill(lx, r.y + 44 * s, lg, lg, theme::accent, lg * 0.28f);
    dl_.titleText(font_, std::round(lx + (lg - font_.titleWidth("S")) / 2), std::round(r.y + 44 * s + (lg - font_.titleLineHeight()) / 2), "S", theme::onAccent);
    const float ty = r.y + 44 * s + lg + 18 * s;
    dl_.titleText(font_, lx, ty, "Syrax", theme::text);
    const float sub = ty + font_.titleLineHeight() + 2 * s;
    p.label(lx, sub, uiH() + 6 * s, "LaTeX editor", theme::dim);
    p.label(lx, r.bottom() - 40 * s, uiH() + 6 * s, std::string("Version ") + SYRAX_VERSION, theme::lineNum);
    const float rowH = std::round(44 * s);
    float by = sub + uiH() + 40 * s;
    for (const auto& [label, keys, id, glyph, primary] : {std::tuple<const char*, const char*, int, char32_t, bool>{"Open Folder", "Ctrl+O", BOpenFolder, mdi::FolderOpen, true},
                                                         {"Open File", "Ctrl+Shift+O", BOpenFile, mdi::File, false},
                                                         {"From Template", "Ctrl+Shift+N", BTemplates, mdi::Doc, false},
                                                         {"New Document", "", BNewDoc, mdi::File, false}}) {
        ui::actionRow(p, hits_, dstyle_, {lx, by, cw0, rowH}, label, keys, id, glyph, primary);
        by += rowH + 10 * s;
    }
    // the lists: projects and files
    const float rx = r.x + sideW + 40 * s, rw = r.right() - rx - 30 * s;
    const auto rects = ui::pillTabs(p, rx - 8 * s, r.y + 24 * s, std::round(uiH() + 22 * s), {"Recent Projects", "Recent Files"}, projTab_, 16, mx_, my_, theme::text, theme::dim);
    for (std::size_t i = 0; i < rects.size(); ++i) hits_.add(rects[i], BDlgProjTab0 + static_cast<int>(i));
    std::vector<std::string> list;
    std::error_code ec;
    for (const auto& path : projTab_ == 0 ? recentProjects_ : recentFiles_)
        if (projTab_ == 0 ? fs::is_directory(path, ec) : fs::is_regular_file(path, ec)) list.push_back(path);
    recentShown_ = list;
    if (!list.empty()) p.labelRight(rx + rw, r.y + 24 * s, std::round(uiH() + 22 * s), std::to_string(list.size()), theme::lineNum);
    const float top = r.y + 84 * s, rowH2 = std::round(54 * s), listH = r.bottom() - top - 24 * s;
    if (list.empty()) {
        const float cy = r.y + r.h / 2 - 20 * s, cx = rx + rw / 2;
        p.labelCenter(cx, cy + 8 * s, uiH() + 10 * s, projTab_ == 0 ? "No recent projects" : "No recent files", theme::dim);
        p.labelCenter(cx, cy + 8 * s + uiH() + 10 * s, uiH() + 10 * s, "Open a folder to get started", theme::lineNum);
        return;
    }
    recentMax_ = static_cast<float>(list.size()) * rowH2 - listH;
    recentScroll_ = std::clamp(recentScroll_, 0.0f, std::max(0.0f, recentMax_));
    std::string home;
    if (const char* h = std::getenv("HOME")) home = h;
    const int ip = static_cast<int>(std::round(uiH() * 1.4f));
    for (std::size_t i = 0; i < list.size() && i < 199; ++i) {
        const float y = top + static_cast<float>(i) * rowH2 - recentScroll_;
        if (y + rowH2 < top || y > top + listH) continue;
        const Rect row{rx - 12 * s, y, rw + 24 * s, rowH2 - 4 * s};
        const bool inside = y >= top - 1 && y + rowH2 <= top + listH + 1;   // rows cut by the list edge get no hit area
        const int id = BDlgRecent0 + static_cast<int>(i), del = BDlgRecentDel0 + static_cast<int>(i);
        if (inside) hits_.add(row, id);
        const bool hot = hits_.hot(id) || hits_.hot(del);
        if (hot) fill(row, theme::sideHover, 8 * s);
        const fs::path path(list[i]);
        if (projTab_ == 0) icon(rx, y + (rowH2 - 4 * s - static_cast<float>(ip)) / 2, ip, mdi::Folder, Color::rgb(0xc9a56a));
        else drawFileIcon(rx, y + (rowH2 - 4 * s - static_cast<float>(ip)) / 2, path.filename().string(), 1);
        const float tx = rx + static_cast<float>(ip) + 14 * s;
        std::string where = path.parent_path().string();
        if (!home.empty() && where.starts_with(home)) where = "~" + where.substr(home.size());
        p.label(tx, y + 6 * s, uiH() + 8 * s, path.filename().string(), theme::text, rx + rw - 40 * s);
        p.label(tx, y + 6 * s + uiH() + 6 * s, uiH() + 6 * s, where, theme::dim, rx + rw - 40 * s);
        if (hot && inside) {   // forget this entry
            const float bs = std::round(24 * s);
            const Rect x{rx + rw - bs, y + (rowH2 - 4 * s - bs) / 2, bs, bs};
            hits_.add(x, del);
            ui::iconAction(p, x, mdi::Close, hits_.hot(del), theme::dim);
        }
    }
}

}  // namespace syrax
