// SPDX-License-Identifier: MIT
// syrax.app / core - the event loop, timers, compile and preview, settings.
module;
#include <unistd.h>
module syrax.app;
import std;
import syrax.analysis;
import syrax.compiler;
import syrax.tex;
import darksister.process;
import darksister.codeview;
import darksister.draw;
import darksister.geometry;
import darksister.input;
import darksister.update;
import darksister.toolchain;
import darksister.util;

using namespace darksister;
namespace fs = std::filesystem;

namespace syrax {

App::App() = default;
App::~App() = default;

namespace {

std::string settingsPath() {
    const char* xdg = std::getenv("XDG_CONFIG_HOME");
    const char* home = std::getenv("HOME");
    fs::path base = xdg && *xdg ? fs::path(xdg) : (home ? fs::path(home) / ".config" : fs::path("."));
    return (base / "syrax" / "settings.txt").string();
}

}  // namespace

void App::loadSettings() {
    auto text = readFile(settingsPath());
    if (!text) return;
    std::istringstream in(*text);
    std::string line;
    while (std::getline(in, line)) {
        const auto eq = line.find('=');
        if (eq == std::string::npos) continue;
        const std::string k = line.substr(0, eq), v = line.substr(eq + 1);
        if (k == "auto") autoCompile_ = v == "1";
        else if (k == "sidebar") sidebar_ = v != "0";
        else if (k == "pdf") pdfShown_ = v != "0";
        else if (k == "sideW") sideW_ = std::clamp(static_cast<float>(std::atof(v.c_str())), 150.0f, 600.0f);
        else if (k == "pdfW") pdfW_ = std::clamp(static_cast<float>(std::atof(v.c_str())), 0.0f, 1600.0f);
        else if (k == "panelH") panelH_ = std::clamp(static_cast<float>(std::atof(v.c_str())), 90.0f, 800.0f);
        else if (k == "folder") { root_ = v; lastRoot_ = v; }
        else if (k == "tab") sessionTabs_.push_back(v);
        else if (k == "curTab") sessionCur_ = std::atoi(v.c_str());
        else if (k == "recent") { if (recentProjects_.size() < 20) recentProjects_.push_back(v); }
        else if (k == "recentFile") { if (recentFiles_.size() < 30) recentFiles_.push_back(v); }
        else if (k == "toolReminders") toolReminders_ = v != "0";
        else if (k == "autosave") autosave_ = v != "0";
        else if (k == "autosaveSec") autosaveSec_ = std::clamp(std::atoi(v.c_str()), 3, 3600);
        else if (k == "spell") spellOn_ = v != "0";
        else if (k == "grammar") grammarOn_ = v != "0";
        else if (k == "spellLang") spellLang_ = v;
        else if (k == "updates") checkUpdates_ = v != "0";
        else if (k == "updSkip") upSkipped_ = v;
        else if (k == "projectsDir") projectsDir_ = v;
        else if (k == "updLatest") updLatest_ = v;
        else if (k == "updToasted") updToasted_ = v;
        else if (k == "updNotice") updNotice_ = v != "0";
    }
}

void App::saveSettings() const {
    const std::string p = settingsPath();
    std::error_code ec;
    fs::create_directories(fs::path(p).parent_path(), ec);
    // Several windows share this file: what another one added to the recent lists is kept.
    std::vector<std::string> projects = recentProjects_, files = recentFiles_, onDiskTabs;
    std::string onDiskFolder, onDiskCur = "0";
    {
        std::istringstream in(readFile(p).value_or(""));
        for (std::string line; std::getline(in, line);) {
            const auto eq = line.find('=');
            if (eq == std::string::npos) continue;
            const std::string k = line.substr(0, eq), v = line.substr(eq + 1);
            auto merge = [&](std::vector<std::string>& into, std::size_t cap) { if (into.size() < cap && !forgotten_.contains(v) && !std::ranges::contains(into, v)) into.push_back(v); };
            if (k == "recent") merge(projects, 20);
            else if (k == "recentFile") merge(files, 30);
            else if (k == "folder") onDiskFolder = v;
            else if (k == "tab") onDiskTabs.push_back(v);
            else if (k == "curTab") onDiskCur = v;
        }
    }
    std::string recents;
    for (const auto& r : projects) recents += "recent=" + r + "\n";
    for (const auto& r : files) recents += "recentFile=" + r + "\n";
    // A new window that nothing was opened in leaves the session to restore as it is.
    const bool untouched = opt_.newWindow && root_.empty() && std::ranges::none_of(tabs_, [](const auto& t) { return !t->path.empty(); });
    const std::string folder = untouched ? onDiskFolder : lastRoot_;
    if (untouched) {
        for (const auto& t : onDiskTabs) recents += "tab=" + t + "\n";
        recents += "curTab=" + onDiskCur + "\n";
    } else {
        for (const auto& t : tabs_) if (!t->path.empty()) recents += "tab=" + t->path + "\n";
        recents += std::format("curTab={}\n", std::max(0, static_cast<int>(std::ranges::count_if(tabs_ | std::views::take(std::max(0, cur_)), [](const auto& t) { return !t->path.empty(); }))));
    }
    writeFile(p, recents + std::format("projectsDir={}\n", projectsDir_) + std::format("toolReminders={}\nupdates={}\nupdSkip={}\nupdLatest={}\nupdToasted={}\nupdNotice={}\n", toolReminders_ ? 1 : 0, checkUpdates_ ? 1 : 0, upSkipped_, updLatest_, updToasted_, updNotice_ ? 1 : 0) + std::format("grammar={}\n", grammarOn_ ? 1 : 0) + std::format("autosave={}\nautosaveSec={}\n", autosave_ ? 1 : 0, autosaveSec_) + std::format("auto={}\nsidebar={}\npdf={}\nsideW={:.0f}\npdfW={:.0f}\npanelH={:.0f}\nfolder={}\nspell={}\nspellLang={}\n", autoCompile_ ? 1 : 0, sidebar_ ? 1 : 0, pdfShown_ ? 1 : 0, sideW_,
                             pdfW_, panelH_, folder, spellOn_ ? 1 : 0, spellLang_));
}

std::string App::configDir() const { return fs::path(settingsPath()).parent_path().string(); }

void App::startSpell() {
    spell_.stop();
    if (!spellOn_ || !SpellChecker::installed()) return;
    if (spellLang_.empty()) spellLang_ = SpellChecker::defaultLanguage();
    spell_.start(spellLang_, true, (fs::path(settingsPath()).parent_path() / "personal.dic").string());
}

void App::setup(const Options& opt) {
    updateInit();
    const std::string remembered = root_;
    root_.clear();
    bool any = false;
    for (const auto& a : opt.paths) {
        std::error_code ec;
        if (fs::is_directory(a, ec)) { openProject(fs::absolute(a).lexically_normal().string()); any = true; }
        else { openPath(fs::absolute(a).lexically_normal().string()); any = true; }
    }
    if (!any && !opt.newWindow && !remembered.empty() && fs::is_directory(remembered)) {
        openProject(remembered);
        std::vector<std::string> files;
        for (const auto& f : sessionTabs_) { std::error_code ec; if (fs::is_regular_file(f, ec)) files.push_back(f); }
        if (!files.empty()) {   // the files that were open last time, in their order, with the same one in front
            closeAllTabs();
            for (const auto& f : files) openPath(f);
            if (!tabs_.empty()) cur_ = std::clamp(sessionCur_, 0, static_cast<int>(tabs_.size()) - 1);
            caret_.doc = nullptr;
        }
    }
    sessionTabs_.clear();
    startSpell();
    if (opt.screenshot.empty()) toolsCheck(true);
    if (opt.screenshot.empty() && !opt.newWindow && !any && tabs_.empty() && root_.empty() && (!recentProjects_.empty() || !recentFiles_.empty())) openDialog(DialogKind::Projects);
}

void App::setMessage(std::string m, bool error, float seconds) {
    message_ = std::move(m);
    messageError_ = error;
    msgUntil_ = Clock::now() + std::chrono::milliseconds(static_cast<int>(seconds * 1000));
    dirty_ = true;
}

void App::onResize(int w, int h, float s) {
    wLog_ = w; hLog_ = h;
    if (s != scale_ || font_.cellW() <= 0) { scale_ = s; font_.setSizes(codePx_ * s, 13.0f * s); }
    dirty_ = true;
}

// ------------------------------------------------------------------------------------------------ the loop

int App::run(const Options& opt) {
    opt_ = opt;
    FontSources fonts;   // Daemon's fonts: JetBrains Mono Nerd Font for code, the Nerd symbols behind it
    {
        std::error_code ec;
        const fs::path exe = fs::read_symlink("/proc/self/exe", ec);
        for (const fs::path& dir : {ec ? fs::path() : exe.parent_path().parent_path() / "share/syrax/fonts", fs::path(SYRAX_SOURCE_DIR) / "third_party/fonts"})
            if (!dir.empty() && fs::is_regular_file(dir / "SymbolsNerdFontMono-Regular.ttf", ec)) {
                fonts.code = dir / "JetBrainsMonoNerdFontMono-Regular.ttf";
                fonts.symbols = dir / "SymbolsNerdFontMono-Regular.ttf";
                break;
            }
    }
    if (const char* f = std::getenv("SYRAX_UI_FONT"); f && *f) fonts.ui = f;
    if (auto r = font_.load(fonts); !r) { std::println(std::cerr, "syrax: {}", r.error()); return 1; }
    loadSettings();
    configureTools();
    configureUpdates();
    toolchain::init();   // Syrax's tools folder first on PATH: a downloaded Tectonic is found by the compiler
    if (!opt.screenshot.empty()) { screenshot(opt); return 0; }

    win_.onResize = [this](int w, int h, float s) { onResize(w, h, s); };
    win_.onKey = [this](const KeyEvent& k) { onKey(k); dirty_ = true; };
    win_.onPointerMove = [this](float x, float y) { onMove(x * scale_, y * scale_); };
    win_.onPointerButton = [this](Button b, bool pressed, float x, float y) { mx_ = x * scale_; my_ = y * scale_; onButton(b, pressed); dirty_ = true; };
    win_.onScroll = [this](float dx, float dy, int sx, int sy) { onScroll(dx, dy, sx, sy); dirty_ = true; };
    win_.onScrollStop = [this] { onScrollStop(); };
    win_.onPinch = [this](float factor, float dx, float dy) { onPinch(factor, dx, dy); };
    win_.onFocus = [this](bool f) { focused_ = f; caretOn_ = true; dirty_ = true; };
    win_.onClose = [this] { requestQuit(); dirty_ = true; };
    win_.onExpose = [this] { ren_.invalidate(); dirty_ = true; };
    win_.onDropFiles = [this](const std::vector<std::string>& files) { for (const auto& f : files) openPath(f); dirty_ = true; };
    if (auto r = win_.create("Syrax", 1360, 820, {.appId = "syrax", .iconName = "syrax"}); !r) { std::println(std::cerr, "syrax: {}", r.error()); return 1; }
    win_.setMaximized();   // always start maximized
    scale_ = win_.scale();
    win_.setIcon(appIconPixels(256), 256);   // compositors with xdg-toplevel-icon
    installDesktopEntry();                   // the others match the app id to a .desktop file
    wLog_ = win_.width(); hLog_ = win_.height();
    font_.setSizes(14.0f * scale_, 13.0f * scale_);
    ren_.configure({.appName = "Syrax"});
    ren_.setSoftwarePresenter([this](std::span<const std::uint8_t> px, int w, int h, std::span<const IRect> damage) { return win_.presentPixels(px, w, h, damage); }, win_.supportsAlpha());
    ren_.setPictures(&pics_.atlas);
    if (auto r = win_.usingX11() ? ren_.initX11(win_.x11WindowId()) : ren_.init(win_.display(), win_.surface()); !r) {
        std::println(std::cerr, "syrax: {}", r.error());
        return 1;
    }
    setup(opt);

    auto last = Clock::now();
    while (running_ && win_.pump(dirty_ ? 0 : (compiling_ || pages_.busy() || grammarBusy() || fileDialog_.active() || !jobs_.empty() || sPending_ || spellWait_ || upd_.job || upd_.stage == UpdateStage::Checking || (upd_.toastOpen && Clock::now() - upd_.toastAt < std::chrono::milliseconds(400)) ? 30 : 250))) {
        const auto now = Clock::now();
        const float dt = std::chrono::duration<float>(now - last).count();
        last = now;
        const bool animating = update(now, dt);
        if ((!dirty_ && !animating) || !win_.configured()) continue;
        draw();
        ren_.setExtent(static_cast<std::uint32_t>(physical(wLog_, scale_)), static_cast<std::uint32_t>(physical(hLog_, scale_)));
        ren_.render(dl_, font_, theme::frame);
        if (pics_.endFrame()) dirty_ = true; else dirty_ = false;
        ++frames_;
    }
    saveSettings();
    restartIfAsked();
    return 0;
}

// "Project - Syrax" in the overview and the task switcher; just "Syrax" without a project.
void App::updateTitle() {
    fs::path root = fs::path(root_).lexically_normal();
    if (!root.has_filename()) root = root.parent_path();
    const std::string name = root_.empty() ? std::string() : root.filename().string();
    std::string title = name.empty() ? std::string("Syrax") : name + " - Syrax";
    if (title == title_) return;
    title_ = std::move(title);
    win_.setTitle(title_);
}

bool App::update(Clock::time_point now, float dt) {
    bool animating = false;
    updateTitle();
    updateTick(now);
    if (const auto g = spell_.generation(); g != spellGen_) { spellGen_ = g; dirty_ = true; }
    if (focused_ && now - blinkAt_ > std::chrono::milliseconds(530)) { caretOn_ = !caretOn_; blinkAt_ = now; dirty_ = true; }
    if (!message_.empty() && now > msgUntil_) { message_.clear(); dirty_ = true; }
    if (!marks_.empty() && now > markUntil_) { marks_.clear(); dirty_ = true; }
    if (TextDocument* d = doc()) {
        if (d != outlineDoc_ || d->buf.version() != outlineVersion_) { rebuildOutline(); dirty_ = true; }
        if ((d != lintDoc_ || d->buf.version() != lintVersion_) && now - lastEdit_ > std::chrono::milliseconds(600)) runLint();
    } else if (lintDoc_ || outlineDoc_) { lintDoc_ = outlineDoc_ = nullptr; lintDiags_.clear(); outline_.clear(); rebuildDiags(); }
    if (compiling_) {
        if (auto r = compiler_.poll()) finishCompile(std::move(*r));
        dirty_ = true;
    }
    if (pages_.isOpen() && (pages_.busy() || true)) {
        if (pages_.poll(pics_)) dirty_ = true;
        if (pages_.busy()) animating = true;
    }
    gitTick(now);
    grammarTick(now);
    if (!jobs_.empty() || sPending_) animating = true;
    if (fileDialog_.active()) {
        std::string path;
        if (fileDialog_.poll(path)) {
            const Chooser c = std::exchange(chooser_, Chooser::None);
            if (!path.empty()) {
                if (c == Chooser::Folder) openProject(path);
                else if (c == Chooser::FolderNewWindow) openNewWindow(path);
                else if (c == Chooser::ProjectDir) { projDir_.set(path); tplError_.clear(); }
                else if (c == Chooser::File) openPath(path);
                else if (c == Chooser::SaveAs) {
                    if (Tab* t = cur(); t && t->doc) {
                        t->path = path;
                        t->doc->setPath(path);
                        t->name = t->doc->name;
                        saveTab(cur_);
                    }
                }
            }
            dirty_ = true;
        }
    }
    // auto compile: whenever a file is saved (Ctrl+S or autosave), compile as soon as the engine is free
    if (compileOnSave_ && !compiling_) { compileOnSave_ = false; startCompile(true); }
    if (now - diskCheck_ > std::chrono::seconds(2)) { diskCheck_ = now; reloadChangedFiles(); }
    // the title bar: the menu bar slides out and back, a tooltip appears after the pointer rests on a toolbar button
    {
        const float target = mbar_.shown ? 1.0f : 0.0f;
        if (std::abs(target - mbar_.anim) < 0.002f) { if (mbar_.anim != target) { mbar_.anim = target; dirty_ = true; } }
        else { mbar_.anim += (target - mbar_.anim) * (1.0f - std::exp(-dt * 12.0f)); animating = true; }
        mbarTick(now);
        if (!menu_.open) mbar_.active = -1;
        if (toolHover_ >= 0 && !toolTipShown_ && now - toolHoverAt_ > std::chrono::milliseconds(380)) { toolTipShown_ = true; dirty_ = true; }
    }
    autosave(now);
    // animations
    syncTabs();
    if (bar_.step(dt, false)) animating = true;
    if (TextDocument* d = doc()) {
        const float tx = static_cast<float>(displayCol(d->buf.line(d->cursor.line), d->cursor.col, d->tabWidth)) * cw();
        if (caret_.step(*d, tx, cw(), lh(), scale_, L_.textW, L_.editor.h, dt, false)) animating = true;
        const float m = maxScroll(*d);
        d->targetY = std::clamp(d->targetY, 0.0f, m);
        if (std::abs(d->targetY - d->scrollY) > 0.5f) {
            d->scrollY += (d->targetY - d->scrollY) * (1.0f - std::exp(-dt * 20.0f));
            if (std::abs(d->targetY - d->scrollY) < 0.5f) d->scrollY = d->targetY;
            animating = true;
        } else d->scrollY = d->targetY;
    }
    if (glideStep(dt)) animating = true;
    if (animating) dirty_ = true;
    return animating;
}

// ------------------------------------------------------------------------------------------------ project knowledge

std::string App::findMainFile() const {
    if (root_.empty()) return {};
    std::error_code ec;
    const fs::path m = fs::path(root_) / "main.tex";
    if (fs::is_regular_file(m, ec)) return m.string();
    std::vector<fs::path> texFiles;
    for (const auto& e : fs::directory_iterator(root_, ec))
        if (e.is_regular_file() && e.path().extension() == ".tex") texFiles.push_back(e.path());
    std::ranges::sort(texFiles);
    for (const auto& f : texFiles) {
        auto text = readFile(f);
        if (text && text->substr(0, 4096).find("\\documentclass") != std::string::npos) return f.string();
    }
    return {};
}

void App::refreshLabels() {
    labels_ = diskLabels_;
    for (const auto& t : tabs_) {
        if (!t->doc || !t->path.ends_with(".tex")) continue;
        for (auto& l : tex::scanLabels(t->doc->buf.text())) if (!std::ranges::contains(labels_, l)) labels_.push_back(std::move(l));
    }
}

void App::rebuildDiags() {
    diags_ = compileDiags_;
    for (const auto& d : lintDiags_) {   // what the engine already reported for the same line is not repeated
        const bool dup = std::ranges::any_of(compileDiags_, [&](const tex::Diagnostic& c) { return c.line == d.line && fs::path(c.file).filename() == fs::path(d.file).filename() && c.severity == tex::Severity::Error; });
        if (!dup) diags_.push_back(d);
    }
    dirty_ = true;
}

void App::runLint() {
    lintDiags_.clear();
    TextDocument* d = doc();
    lintDoc_ = d;
    if (!d) { rebuildDiags(); return; }
    lintVersion_ = d->buf.version();
    const bool isTex = d->path.empty() || d->path.ends_with(".tex");
    if (isTex) {
        refreshLabels();
        analysis::LintContext ctx;
        ctx.file = d->path;
        ctx.labels = &labels_;
        ctx.bibKeys = &bibKeys_;
        lintDiags_ = analysis::lint(d->buf.text(), ctx);
    }
    rebuildDiags();
}

void App::rebuildOutline() {
    TextDocument* d = doc();
    outlineDoc_ = d;
    outline_.clear();
    if (!d) return;
    outlineVersion_ = d->buf.version();
    if (d->path.empty() || d->path.ends_with(".tex") || d->path.ends_with(".sty") || d->path.ends_with(".cls")) outline_ = analysis::scanOutline(d->buf.text());
}

void App::refreshBib() {
    bibKeys_.clear();
    diskLabels_.clear();
    if (root_.empty()) return;
    std::error_code ec;
    int seen = 0;
    for (auto it = fs::recursive_directory_iterator(root_, fs::directory_options::skip_permission_denied, ec); it != fs::recursive_directory_iterator(); it.increment(ec)) {
        if (ec) break;
        if (it.depth() > 3 || ++seen > 5000) break;
        const std::string name = it->path().filename().string();
        if (it->is_directory(ec) && (name.starts_with(".") || name == "build" || name == "node_modules")) { it.disable_recursion_pending(); continue; }
        if (it->is_regular_file(ec) && it->path().extension() == ".tex") {
            std::error_code e2;
            if (fs::file_size(it->path(), e2) < (4u << 20))
                if (auto text = readFile(it->path()))
                    for (auto& l : tex::scanLabels(*text)) if (!std::ranges::contains(diskLabels_, l)) diskLabels_.push_back(std::move(l));
        }
        if (it->is_regular_file(ec) && it->path().extension() == ".bib") {
            if (auto text = readFile(it->path()))
                for (auto& k : tex::scanBibKeys(*text)) if (!std::ranges::contains(bibKeys_, k)) bibKeys_.push_back(std::move(k));
        }
    }
}

// ------------------------------------------------------------------------------------------------ compile and preview

// The PDF of a document in the open project carries the project's name; a single file keeps its own.
std::string App::outputName(const std::string& texFile) const {
    const fs::path tex = texFile;
    const std::string stem = tex.stem().string();
    if (root_.empty()) return stem;
    const fs::path root = fs::path(root_).lexically_normal();
    const fs::path rel = tex.lexically_relative(root);
    if (rel.empty() || *rel.begin() == "..") return stem;
    const fs::path dir = root.has_filename() ? root : root.parent_path();
    const std::string name = dir.filename().string();
    if (name.empty()) return stem;
    // a document that includes a picture or PDF of that name must not have it overwritten
    if (const auto text = readFile(tex))
        for (std::size_t at = text->find("\\include"); at != std::string::npos; at = text->find("\\include", at + 1)) {
            const std::string_view line = std::string_view(*text).substr(at, text->find('\n', at) - at);
            if (line.find("{" + name + "}") != std::string_view::npos || line.find("{" + name + ".pdf}") != std::string_view::npos) return stem;
        }
    return name;
}

void App::startCompile(bool silent) {
    std::string file = mainFile_;
    Tab* t = cur();
    if (file.empty() && t && t->doc && t->path.ends_with(".tex") && t->doc->buf.text().find("\\documentclass") != std::string::npos) file = t->path;
    if (file.empty()) file = findMainFile();
    if (file.empty() && t && t->doc && t->path.ends_with(".tex")) file = t->path;
    if (file.empty()) { if (!silent) setMessage("Nothing to compile: open a .tex file", true); return; }
    // a saved file is what the engine reads
    inCompileSave_ = true;
    for (std::size_t i = 0; i < tabs_.size(); ++i)
        if (tabs_[i]->doc && tabs_[i]->modified() && !tabs_[i]->path.empty()) saveTab(static_cast<int>(i));
    inCompileSave_ = false;
    if (!fs::exists(file)) { setMessage("Save the document first", true); return; }
    compileSilent_ = silent;
    pdfMainTex_ = file;
    if (!compiler_.start(file, outputName(file))) {
        if (auto r = compiler_.poll()) finishCompile(std::move(*r));
        return;
    }
    compiling_ = true;
    dirty_ = true;
}

void App::finishCompile(CompileResult r) {
    compiling_ = false;
    everCompiled_ = true;
    lastOk_ = false;
    if (r.error.find("TeX engine was not found") != std::string::npos && !compileSilent_ && dialog_ == DialogKind::None) { toolsCheck(false); openDialog(DialogKind::Tools); }
    if (!r.error.empty()) { setMessage(r.error, true, 8); panelShown_ = true; panelTab_ = 1; lastLog_ = r.error; compileDiags_.clear(); rebuildDiags(); return; }
    lastLog_ = std::move(r.log);
    lastMs_ = r.ms;
    compileDiags_ = tex::parseLog(lastLog_);
    if (r.fontsLostAt > 0)
        compileDiags_.insert(compileDiags_.begin(), {tex::Severity::Warning, "Bold and italic are lost: this document was written for pdfLaTeX",
                                                     pdfMainTex_, r.fontsLostAt, {}, "Add \\usepackage[T1]{fontenc} on the line after \\documentclass."});
    rebuildDiags();
    const bool errors = std::ranges::any_of(diags_, [](const tex::Diagnostic& d) { return d.severity == tex::Severity::Error; });
    lastOk_ = r.success && !errors;
    if (!r.pdf.empty()) loadPdf(r.pdf);
    if (!r.synctex.empty()) sync_.load(r.synctex);
    if (errors) {
        if (!compileSilent_ || !panelShown_) { panelShown_ = true; panelTab_ = 0; }
        setMessage(std::format("{} error{}", std::ranges::count_if(diags_, [](const auto& d) { return d.severity == tex::Severity::Error; }),
                               std::ranges::count_if(diags_, [](const auto& d) { return d.severity == tex::Severity::Error; }) == 1 ? "" : "s"), true);
    } else if (!r.success && r.pdf.empty()) {
        panelShown_ = true; panelTab_ = 1;
        setMessage("Compilation failed: see the log", true);
    } else {
        setMessage(std::format("Compiled in {:.1f}s", static_cast<double>(lastMs_) / 1000.0));
    }
    logView_.scroll = 0;
    logView_.follow = false;
    dirty_ = true;
}

void App::loadPdf(const std::string& path) {
    stopGlide();
    if (auto r = pages_.open(path); !r) { setMessage(r.error(), true, 7); return; }
    if (pdfPath_ != path) { view_.fit(); view_.scroll = 0; }
    pdfPath_ = path;
    pdfShown_ = true;
    pdfDocumentLoaded(path);
    dirty_ = true;
}

void App::forwardSearch() {
    TextDocument* d = doc();
    Tab* t = cur();
    if (!d || !t || t->path.empty()) return;
    if (!pages_.isOpen() || sync_.empty()) { setMessage("Compile first to jump to the PDF", true); return; }
    if (auto place = sync_.forward(t->path, d->cursor.line + 1)) {
        pdfShown_ = true;
        layout();
        view_.scrollToPoint(place->page - 1, place->y);
        marks_.assign(1, PdfView::Mark{place->page - 1, place->x - 2, place->y - 2, place->w, place->h + 4, Color::rgb(0xffc799, 90)});
        markUntil_ = Clock::now() + std::chrono::milliseconds(2500);
        dirty_ = true;
    } else setMessage("No matching place in the PDF", true);
}

void App::backwardSearch(float px, float py) {
    const auto pp = view_.pointAt(pages_, px, py);
    if (pp.page < 0 || sync_.empty()) return;
    const auto src = sync_.backward(pp.page + 1, pp.x, pp.y);
    if (!src) return;
    fs::path f = src->file;
    std::error_code ec;
    if (f.is_relative()) f = fs::path(pdfMainTex_).parent_path() / f;
    if (!fs::exists(f, ec) && !root_.empty()) {   // the engine may have recorded a path from another machine or folder: find the file by name
        for (auto it = fs::recursive_directory_iterator(root_, fs::directory_options::skip_permission_denied, ec); it != fs::recursive_directory_iterator(); it.increment(ec)) {
            if (ec || it.depth() > 4) break;
            if (it->is_regular_file(ec) && it->path().filename() == f.filename()) { f = it->path(); break; }
        }
    }
    if (fs::exists(f, ec) && openPath(f.lexically_normal().string(), src->line - 1)) setFocus(Focus::Editor);   // now one types in the source
}

// ------------------------------------------------------------------------------------------------ commands

void App::command(std::string_view c) {
    if (c == "save") { if (cur_ >= 0) { if (cur() && cur()->path.empty()) saveCurrentAs(); else saveTab(cur_); } }
    else if (c == "save-all") saveAll();
    else if (c == "save-as") saveCurrentAs();
    else if (c == "open-folder") { if (fileDialog_.start(FileDialogKind::OpenFolder, "Open project folder", root_)) chooser_ = Chooser::Folder; else setMessage("Install zenity or kdialog to browse for folders, or start Syrax with a folder", true); }
    else if (c == "new-window") openNewWindow();
    else if (c == "folder-new-window") { if (fileDialog_.start(FileDialogKind::OpenFolder, "Open folder in a new window", root_)) chooser_ = Chooser::FolderNewWindow; else setMessage("Install zenity or kdialog to browse for folders", true); }
    else if (c == "open-file") { if (fileDialog_.start(FileDialogKind::OpenFile, "Open file", root_.empty() ? std::string() : root_ + "/")) chooser_ = Chooser::File; else setMessage("Install zenity or kdialog to browse for files", true); }
    else if (c == "new-file") openPrompt(PromptKind::NewFile, "untitled.tex");
    else if (c == "new-folder") openPrompt(PromptKind::NewFolder, "folder");
    else if (c == "new-untitled") newUntitled();
    else if (c == "templates" || c == "new-project") openNewProject();
    else if (c.starts_with("newproject:")) {   // test hook: newproject:<template id>:<parent folder>
        openNewProject();
        const std::string rest(c.substr(11));
        const auto colon = rest.find(':');
        for (std::size_t i = 0; i < tplShown_.size(); ++i) if (tpls_[static_cast<std::size_t>(tplShown_[i])].id == rest.substr(0, colon)) tplSel_ = static_cast<int>(i);
        if (colon != std::string::npos) projDir_.set(rest.substr(colon + 1));
        createFromTemplate();
    }
    else if (c == "compile") startCompile(false);
    else if (c == "auto") { autoCompile_ = !autoCompile_; setMessage(autoCompile_ ? "Auto compile on: compiles whenever a file is saved (Ctrl+S or autosave)" : "Auto compile off"); }
    else if (c == "find") openPrompt(PromptKind::Find);
    else if (c == "replace") openPrompt(PromptKind::Replace);
    else if (c == "goto") openPrompt(PromptKind::GotoLine);
    else if (c == "close-tab") { if (cur_ >= 0) requestClose(cur_); }
    else if (c == "close-all") closeAllTabs();
    else if (c == "close-project") closeProject();
    else if (c == "quit") requestQuit();
    else if (c == "toggle-sidebar") sidebar_ = !sidebar_;
    else if (c == "toggle-pdf") pdfShown_ = !pdfShown_;
    else if (c == "toggle-editor") toggleEditor();
    else if (c == "toggle-panel") panelShown_ = !panelShown_;
    else if (c == "problems") { panelShown_ = true; panelTab_ = 0; }
    else if (c == "log") { panelShown_ = true; panelTab_ = 1; }
    else if (c == "sync") forwardSearch();
    else if (c == "pdf-zoom-in") view_.zoomBy(1.2f, L_.pdfBody.x + L_.pdfBody.w / 2, L_.pdfBody.y + L_.pdfBody.h / 2);
    else if (c == "pdf-zoom-out") view_.zoomBy(1 / 1.2f, L_.pdfBody.x + L_.pdfBody.w / 2, L_.pdfBody.y + L_.pdfBody.h / 2);
    else if (c == "pdf-fit") view_.fit();
    else if (c == "set-main") { if (Tab* t = cur(); t && !t->path.empty()) { mainFile_ = t->path; setMessage("Compiling " + t->name + " from now on"); } }
    else if (c == "next-tab") { showEditor(); if (!tabs_.empty()) { cur_ = (cur_ + 1) % static_cast<int>(tabs_.size()); closeCompletion(); } }
    else if (c == "prev-tab") { showEditor(); if (!tabs_.empty()) { cur_ = (cur_ + static_cast<int>(tabs_.size()) - 1) % static_cast<int>(tabs_.size()); closeCompletion(); } }
    else if (c == "shortcuts") openDialog(DialogKind::Shortcuts);
    else if (c == "reveal") revealCurrent();
    else if (c == "projects") openDialog(DialogKind::Projects);
    else if (c == "bar") mbarToggle();
    else if (c.starts_with("bar-open:")) { mbar_.shown = true; mbar_.anim = 1; layout(); mbarLayout(); mbarOpen(std::atoi(std::string(c.substr(9)).c_str())); }
    else if (c == "autosave") { autosave_ = !autosave_; setMessage(autosave_ ? "Autosave on" : "Autosave off"); saveSettings(); }
    else if (c == "autosave-every") {
        static constexpr std::array<int, 5> steps = {5, 10, 30, 60, 300};
        const auto it = std::ranges::find(steps, autosaveSec_);
        autosaveSec_ = steps[it == steps.end() ? 0 : static_cast<std::size_t>(it - steps.begin() + 1) % steps.size()];
        autosave_ = true;
        setMessage(autosaveSec_ >= 60 ? std::format("Autosave every {} min", autosaveSec_ / 60) : std::format("Autosave every {} s", autosaveSec_));
        saveSettings();
    }
    else if (c == "spell") { spellOn_ = !spellOn_; startSpell(); setMessage(!spellOn_ ? "Spell checking off" : spell_.available() ? "Spell checking: " + spell_.language() : "Spell checking needs hunspell (and a dictionary) installed", spellOn_ && !spell_.available()); }
    else if (c == "grammar") grammarToggle();
    else if (c == "spell-language") {
        const auto langs = SpellChecker::languages();
        if (langs.empty()) setMessage("No hunspell dictionaries installed", true);
        else {
            const auto it = std::ranges::find(langs, spellLang_);
            spellLang_ = langs[it == langs.end() ? 0 : static_cast<std::size_t>(it - langs.begin() + 1) % langs.size()];
            spellOn_ = true;
            startSpell();
            grammarStop();   // it starts again with the new language
            setMessage("Spell checking language: " + spellLang_);
        }
    }
    else if (c == "find-in-files") openSearch(false);
    else if (c == "replace-in-files") openSearch(true);
    else if (c == "side-files") { sidebar_ = true; sideView_ = 0; }
    else if (c == "side-search") openSearch(false);
    else if (c == "side-git") { sidebar_ = true; sideView_ = 2; gitNextPoll_ = {}; if (!gitRoot_) gitDetect(); }
    else if (c == "git-history") { sidebar_ = true; sideView_ = 2; gitSub_ = 1; if (!gitRoot_) gitDetect(); }
    else if (c == "git-branches") { sidebar_ = true; sideView_ = 2; gitSub_ = 2; if (!gitRoot_) gitDetect(); }
    else if (c == "pdf-find") { if (!pages_.isOpen()) setMessage("Compile first to search the PDF", true); else { pdfShown_ = true; openPrompt(PromptKind::PdfFind); } }
    else if (c == "bold") format("\\textbf{", "}");
    else if (c == "italic") format("\\textit{", "}");
    else if (c == "underline") format("\\underline{", "}");
    else if (c == "emph") format("\\emph{", "}");
    else if (c == "mono") format("\\texttt{", "}");
    else if (c == "math-inline") format("$", "$");
    else if (c == "math-display") format("\\[\n  ", "\n\\]");
    else if (c == "itemize") insertSnippet("\\begin{itemize}\n  \\item \x01\n\\end{itemize}\n");
    else if (c == "enumerate") insertSnippet("\\begin{enumerate}\n  \\item \x01\n\\end{enumerate}\n");
    else if (c == "insert-table") openWizard(DialogKind::Table);
    else if (c == "insert-figure") openWizard(DialogKind::Figure);
    else if (c.starts_with("tool-install:")) toolsDownload(std::string(c.substr(13)));   // test hook: the Download button of the Tools dialog
    else if (c.starts_with("icon:")) {   // test hook: write the application icon as a PNG
        const auto argb = appIconPixels(256);
        std::vector<std::uint8_t> rgba(argb.size() * 4);
        for (std::size_t i = 0; i < argb.size(); ++i) {
            const std::uint32_t v = argb[i], a = v >> 24;
            const auto un = [&](std::uint32_t k) { return static_cast<std::uint8_t>(a ? std::min<std::uint32_t>(255, k * 255 / a) : 0); };
            rgba[i * 4] = un((v >> 16) & 255); rgba[i * 4 + 1] = un((v >> 8) & 255); rgba[i * 4 + 2] = un(v & 255); rgba[i * 4 + 3] = static_cast<std::uint8_t>(a);
        }
        writePng(std::string(c.substr(5)), 256, 256, rgba);
    }
    else if (c == "bench") {   // test hook: scroll through the document and report the time per frame
        TextDocument* d = doc();
        if (!d) return;
        double tu = 0, td = 0, worst = 0;
        const int n = 120;
        for (int i = 0; i < n; ++i) {
            d->targetY = d->scrollY = static_cast<float>(i) * 400 * lh();
            const auto t0 = Clock::now();
            update(t0, 0.016f);
            layout();
            const auto t1 = Clock::now();
            draw(); pics_.endFrame();
            const auto t2 = Clock::now();
            tu += std::chrono::duration<double, std::milli>(t1 - t0).count();
            const double dd = std::chrono::duration<double, std::milli>(t2 - t1).count();
            td += dd; worst = std::max(worst, dd);
        }
        std::println(std::cerr, "bench: update {:.2f} ms, draw {:.2f} ms avg, worst draw {:.2f} ms", tu / n, td / n, worst);
    }
    else if (c.starts_with("click:") || c.starts_with("rclick:")) {   // test hook: a real press and release at x:y
        const Button b = c.starts_with("rclick:") ? Button::Right : Button::Left;
        int x = 0, y = 0;
        std::sscanf(std::string(c.substr(c.find(':') + 1)).c_str(), "%d:%d", &x, &y);
        draw(); pics_.endFrame();
        onMove(static_cast<float>(x), static_cast<float>(y));
        onButton(b, true);
        onButton(b, false);
    }
    else if (c.starts_with("drag:")) {   // test hook: press at x0:y0, move to x1:y1, release
        int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
        std::sscanf(std::string(c.substr(5)).c_str(), "%d:%d:%d:%d", &x0, &y0, &x1, &y1);
        draw(); pics_.endFrame();
        onMove(static_cast<float>(x0), static_cast<float>(y0));
        onButton(Button::Left, true);
        onMove(static_cast<float>((x0 + x1) / 2), static_cast<float>((y0 + y1) / 2));
        onMove(static_cast<float>(x1), static_cast<float>(y1));
        onButton(Button::Left, false);
    }
    else if (c.starts_with("pinch:")) {   // test hook: pinch:x:y:factor, as ten steps of the fingers
        float x = 0, y = 0, factor = 1;
        std::sscanf(std::string(c.substr(6)).c_str(), "%f:%f:%f", &x, &y, &factor);
        draw(); pics_.endFrame();
        onMove(x, y);
        for (int i = 0; i < 10; ++i) onPinch(std::pow(factor, 0.1f), 0, 0);
    }
    else if (c.starts_with("swipe:")) {   // test hook: swipe:x:y:dy - fingers scroll dy pixels a step, then lift
        float x = 0, y = 0, dy = 0;
        std::sscanf(std::string(c.substr(6)).c_str(), "%f:%f:%f", &x, &y, &dy);
        draw(); pics_.endFrame();
        onMove(x, y);
        for (int i = 0; i < 6; ++i) { onScroll(0, dy, 0, 0); std::this_thread::sleep_for(std::chrono::milliseconds(12)); }
        std::println("swiped: scroll {:.0f}", view_.scroll);
        onScrollStop();
    }
    else if (c == "view") std::println("view: zoom {:.3f} scroll {:.0f} scrollX {:.0f}", view_.zoom, view_.scroll, view_.scrollX);   // test hook
    else if (c == "pdf-dump") {   // test hook: the selection and the markings
        std::println("sel: [{}]", selA_ >= 0 ? pdfText_.rangeText(selA_, selB_) : std::string());
        for (const auto& m : ann_.all()) std::println("mark kind={} page={} orphan={} y={:.1f} quote=[{}] note=[{}]", static_cast<int>(m.kind), m.page, m.orphan, m.rects.front().y, m.quote, m.note);
        std::println("pdfTools {} {} {} {}; body y={}", L_.pdfTools.x, L_.pdfTools.y, L_.pdfTools.w, L_.pdfTools.h, L_.pdfBody.y);
    }
    else if (c.starts_with("bar:")) {   // test hook: grab a scrollbar at x,y0 and drag it to y1
        float x = 0, y0 = 0, y1 = 0;
        if (std::sscanf(std::string(c.substr(4)).c_str(), "%f:%f:%f", &x, &y0, &y1) == 3) { draw(); pics_.endFrame(); onMove(x, y0); onButton(Button::Left, true); onMove(x, (y0 + y1) / 2); onMove(x, y1); onButton(Button::Left, false); }
    }
    else if (c.starts_with("tool-pkg:")) toolsInstallPackages(std::string(c.substr(9)));   // test hook: the Install button
    else if (c == "title") std::println("title: [{}]", title_);   // test hook: the window title
    else if (c == "updates") updateCheck(true);
    else if (c == "updates-auto") { checkUpdates_ = !checkUpdates_; saveSettings(); setMessage(checkUpdates_ ? "Syrax checks for updates when it starts" : "Update checks on start are off (Help > Check for Updates still works)", false, 5); }
    else if (c == "tools") { toolsCheck(false); openDialog(DialogKind::Tools); }
    else if (c == "wordcount") openWizard(DialogKind::WordCount);
    else if (c == "check") { runLint(); panelShown_ = true; panelTab_ = 0; setMessage(lintDiags_.empty() ? "No problems found in this file" : std::format("{} problem{} found", lintDiags_.size(), lintDiags_.size() == 1 ? "" : "s"), !lintDiags_.empty()); }
    else if (c == "export-zip") exportZip();
    else if (c == "clean-aux") cleanAux();
    else if (c == "side-files") { sidebar_ = true; sideView_ = 0; }
    else if (c == "side-outline") { sidebar_ = true; sideView_ = 0; outlineOpen_ = true; }
    else if (c == "side-symbols") { sidebar_ = true; sideView_ = 3; refTab_ = 1; }
    else if (c == "side-help") { sidebar_ = true; sideView_ = 3; refTab_ = 0; setFocus(Focus::Help); }
    else if (c.starts_with("help:")) { sidebar_ = true; sideView_ = 3; refTab_ = 0; helpQuery_.text = std::string(c.substr(5)); helpQuery_.cur = helpQuery_.text.size(); }
    else if (c == "font-bigger" || c == "font-smaller" || c == "font-reset") {
        codePx_ = c == "font-reset" ? 14.0f : std::clamp(codePx_ + (c == "font-bigger" ? 1.0f : -1.0f), 9.0f, 32.0f);
        font_.setSizes(codePx_ * scale_, 13.0f * scale_);
        caret_.doc = nullptr;
    }
    dirty_ = true;
}

// ------------------------------------------------------------------------------------------------ headless screenshot

void App::screenshot(const Options& opt) {
    wLog_ = opt.shotW; hLog_ = opt.shotH;
    scale_ = 1;
    font_.setSizes(14.0f, 13.0f);
    setup(opt);
    focused_ = true;
    caretOn_ = true;
    auto settle = [&] {   // let background work finish: the compiler, the page renderer
        for (int i = 0; i < 4000; ++i) {
            update(Clock::now(), 0.016f);
            if (!jobs_.empty() || sPending_) { std::this_thread::sleep_for(std::chrono::milliseconds(15)); continue; }
            if (gliding()) { std::this_thread::sleep_for(std::chrono::milliseconds(15)); continue; }
            if (grammarBusy()) { std::this_thread::sleep_for(std::chrono::milliseconds(15)); continue; }   // the server answers in its own time
            if (spellWait_) { std::this_thread::sleep_for(std::chrono::milliseconds(15)); draw(); pics_.endFrame(); continue; }   // spelling answers arrive from a worker
            if (compiling_ || pages_.busy()) { std::this_thread::sleep_for(std::chrono::milliseconds(15)); if (pages_.busy() || compiling_) { if (pages_.isOpen() && !compiling_) { draw(); pics_.endFrame(); } continue; } }
            break;
        }
    };
    for (const std::string& cmd : [&] {
             std::vector<std::string> v;
             std::istringstream in(opt.script);
             std::string t;
             while (std::getline(in, t, ',')) if (!t.empty()) v.push_back(t);
             return v;
         }()) {
        if (cmd.starts_with("key:")) {
            KeyEvent k;
            std::string spec = cmd.substr(4);
            if (spec.starts_with("ctrl+")) { k.ctrl = true; spec.erase(0, 5); }
            if (spec.size() == 1) { k.key = Key::Char; k.ch = static_cast<char32_t>(spec[0]); k.text = spec; }
            else if (spec == "enter") k.key = Key::Enter;
            else if (spec == "backslash") { k.key = Key::Char; k.ch = '\\'; k.text = "\\"; }
            else if (spec == "up") k.key = Key::Up;
            else if (spec == "down") k.key = Key::Down;
            else if (spec == "right") k.key = Key::Right;
            else if (spec == "tab") k.key = Key::Tab;
            else if (spec == "escape") k.key = Key::Escape;
            onKey(k);
        } else if (cmd.starts_with("type:")) {
            for (const char ch : cmd.substr(5)) { KeyEvent k; k.key = Key::Char; k.ch = static_cast<char32_t>(ch); k.text = std::string(1, ch); onKey(k); }
        } else if (cmd == "wait") settle();
        else command(cmd);
        update(Clock::now(), 0.016f);
        layout();
    }
    settle();
    layout();
    draw(); pics_.endFrame();   // drawing starts the loads of the history and branch lists
    settle();
    layout();
    caret_.doc = nullptr;
    if (TextDocument* d = doc()) { update(Clock::now(), 0); caret_.step(*d, static_cast<float>(displayCol(d->buf.line(d->cursor.line), d->cursor.col, d->tabWidth)) * cw(), cw(), lh(), 1, L_.textW, L_.editor.h, 0, true); }
    if (pages_.isOpen())   // give the page renderer time to deliver every visible page
        for (int i = 0; i < 80; ++i) { draw(); pics_.endFrame(); std::this_thread::sleep_for(std::chrono::milliseconds(25)); update(Clock::now(), 0.016f); }
    mbar_.anim = mbar_.shown ? 1.0f : 0.0f;
    frames_ = 0;   // tabs snap to their final width
    draw();
    pics_.endFrame();
    draw();   // the second pass sees the pictures the first one packed
    SoftRenderer sr;
    std::vector<std::uint8_t> px;
    ren_.setPictures(&pics_.atlas);
    sr.setPictures(&pics_.atlas);
    sr.render(dl_, font_, theme::frame, false, opt.shotW, opt.shotH, px);
    if (!writePng(opt.screenshot, static_cast<std::uint32_t>(opt.shotW), static_cast<std::uint32_t>(opt.shotH), px)) std::println(std::cerr, "syrax: cannot write {}", opt.screenshot);
}

}  // namespace syrax

namespace syrax {

int run(int argc, char** argv) {
    Options opt;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--screenshot" && i + 1 < argc) opt.screenshot = argv[++i];
        else if (a == "--size" && i + 1 < argc) { int w = 0, h = 0; if (std::sscanf(argv[++i], "%dx%d", &w, &h) == 2) { opt.shotW = w; opt.shotH = h; } }
        else if (a == "--script" && i + 1 < argc) opt.script = argv[++i];
        else if (a == "--new-window") opt.newWindow = true;
        else if (a == "--version") { std::println("Syrax {}", SYRAX_VERSION_FULL); return 0; }
        else if (a == "--check-update") return updateCli(false, false);
        else if (a == "--update") { bool yes = false; for (int j = i + 1; j < argc; ++j) if (std::string(argv[j]) == "--yes" || std::string(argv[j]) == "-y") yes = true; return updateCli(true, yes); }
        else if (a == "--help" || a == "-h") { std::println("usage: syrax [--new-window] [folder-or-file ...]\n       syrax --version | --check-update | --update [--yes]\n       syrax --screenshot out.png [--size WxH] [--script cmds] [folder-or-file ...]"); return 0; }
        else opt.paths.push_back(a);
    }
    App app;
    return app.run(opt);
}

}  // namespace syrax

// ------------------------------------------------------------------------------------------------ editing helpers and project tools

namespace syrax {

void App::format(std::string_view open, std::string_view close) {
    TextDocument* d = doc();
    if (!d) return;
    showEditor();
    d->buf.breakGroup();
    if (d->hasSelection()) {
        const Pos a = d->selBegin();
        const std::string sel = d->selectedText();
        d->replaceSelection(std::string(open) + sel + std::string(close));
        (void)a;
    } else {
        const Pos at = d->cursor;
        d->replaceSelection(std::string(open) + std::string(close));
        // the cursor goes between the two halves; `open` may span lines
        int line = at.line, col = at.col;
        for (const char ch : open) { if (ch == '\n') { ++line; col = 0; } else ++col; }
        d->setCursor({line, col});
    }
    d->buf.breakGroup();
    ensureCursorVisible(*d);
    lastEdit_ = Clock::now();
}

void App::showEditor() {
    if (editorShown_) return;
    editorShown_ = true;
    layout();   // whoever asked scrolls the cursor into view next
    setFocus(Focus::Editor);
}

void App::toggleEditor() {
    if (!editorShown_) { showEditor(); return; }
    closeCompletion();
    if (promptKind_ != PromptKind::None && promptKind_ != PromptKind::PdfFind) closePrompt();
    pdfShown_ = true;
    editorShown_ = false;
    setFocus(Focus::Pdf);
    layout();
}

void App::insertSnippet(std::string_view text) {
    TextDocument* d = doc();
    if (!d) return;
    showEditor();
    setFocus(Focus::Editor);   // whatever asked for the text (a menu, a symbol, a help entry), one types on in the source
    const std::string& cl = d->buf.line(d->selBegin().line);
    const std::size_t fi = cl.find_first_not_of(" \t");
    const std::string indent = cl.substr(0, fi == std::string::npos ? cl.size() : fi);
    std::string out;
    int line = 0, col = 0, markLine = -1, markCol = 0;
    for (const char ch : text) {
        if (ch == '\x01') { markLine = line; markCol = col; continue; }
        out += ch;
        if (ch == '\n') { out += indent; ++line; col = static_cast<int>(indent.size()); } else ++col;
    }
    const Pos at = d->selBegin();
    d->buf.breakGroup();
    d->replaceSelection(out);
    if (markLine >= 0) d->setCursor({at.line + markLine, markLine == 0 ? at.col + markCol : markCol});
    d->buf.breakGroup();
    ensureCursorVisible(*d);
    lastEdit_ = Clock::now();
    caret_.doc = nullptr;
}

void App::exportZip() {
    if (root_.empty()) { setMessage("Open a project folder first", true); return; }
    const fs::path root = root_;
    const std::string name = root.filename().string() + ".zip";
    ProcessOptions o;
    o.argv = {"zip", "-r", "-q", name, ".", "-x", "*.aux", "*.log", "*.out", "*.toc", "*.synctex.gz", "*.zip", ".git/*", "build/*", "*.fls", "*.fdb_latexmk", "*.bbl", "*.blg"};
    o.cwd = root.string();
    const auto r = Process::runCapture(o, 60000);
    if (!r.error.empty() || r.exitCode != 0) { setMessage(r.error.empty() ? "zip failed: " + r.output : r.error, true, 8); return; }
    tree_.refresh();
    setMessage("Saved " + (root / name).string());
}

void App::cleanAux() {
    if (root_.empty()) { setMessage("Open a project folder first", true); return; }
    static const std::unordered_set<std::string> exts = {".aux", ".log", ".out", ".toc", ".bbl", ".blg", ".fls", ".fdb_latexmk", ".lof", ".lot", ".nav", ".snm", ".vrb", ".xdv", ".run.xml", ".bcf", ".idx", ".ilg", ".ind"};
    std::error_code ec;
    int n = 0;
    for (auto it = fs::recursive_directory_iterator(root_, fs::directory_options::skip_permission_denied, ec); it != fs::recursive_directory_iterator(); it.increment(ec)) {
        if (ec) break;
        const std::string name = it->path().filename().string();
        if (it->is_directory(ec) && (name.starts_with(".") || name == "build" || name == "node_modules")) { it.disable_recursion_pending(); continue; }
        if (!it->is_regular_file(ec)) continue;
        if (exts.contains(it->path().extension().string()) || name.ends_with(".synctex.gz") || name.ends_with(".synctex")) { if (fs::remove(it->path(), ec)) ++n; }
    }
    tree_.refresh();
    setMessage(n ? std::format("Removed {} auxiliary file{}", n, n == 1 ? "" : "s") : "Nothing to clean");
}

}  // namespace syrax

// ------------------------------------------------------------------------------------------------ find in files, find in the PDF

namespace syrax {

void App::pdfFindUpdate() {
    pdfFindHits_.clear();
    pdfFindGroup_.clear();
    pdfFindCur_ = -1;
    if (prompt_.empty() || prompt_[0].text.empty() || !pages_.isOpen()) return;
    if (pdfTextFor_ != pdfPath_ || !pdfText_.loaded()) {
        if (!pdfText_.load(pdfPath_)) { promptError_ = "pdftotext is not installed"; return; }
        pdfTextFor_ = pdfPath_;
    }
    pdfFindHits_ = pdfText_.search(prompt_[0].text, matchCase_, &pdfFindGroup_);
    if (pdfFindHits_.empty()) { promptError_ = "No results"; return; }
    promptError_.clear();
    pdfFindCur_ = -1;
    pdfFindStep(true);
}

void App::pdfFindStep(bool forward) {
    if (pdfFindGroup_.empty()) return;
    const int n = pdfFindGroup_.back() + 1;
    pdfFindCur_ = (pdfFindCur_ + (forward ? 1 : n - 1) + (pdfFindCur_ < 0 ? 0 : 0)) % n;
    if (pdfFindCur_ < 0) pdfFindCur_ = 0;
    for (std::size_t i = 0; i < pdfFindHits_.size(); ++i)
        if (pdfFindGroup_[i] == pdfFindCur_) { view_.scrollToPoint(pdfFindHits_[i].page, pdfFindHits_[i].y); break; }
    setMessage(std::format("{} of {} in the PDF", pdfFindCur_ + 1, n), false, 2);
}

}  // namespace syrax

// ------------------------------------------------------------------------------------------------ autosave

namespace syrax {

// Every `autosaveSec_` seconds the modified documents that have a file are written. Untitled documents are left alone: they
// would need a name, and asking in the middle of typing is worse than not saving.
void App::autosave(Clock::time_point now) {
    if (!autosave_ || now - lastAutosave_ < std::chrono::seconds(autosaveSec_)) return;
    lastAutosave_ = now;
    int n = 0;
    for (auto& t : tabs_) {
        if (!t->doc || t->path.empty() || !t->doc->modified()) continue;
        if (auto r = t->doc->save(); !r) { setMessage("Autosave failed: " + r.error(), true, 7); continue; }
        t->name = t->doc->name;
        if (t->path.ends_with(".bib")) refreshBib();
        savedForCompile(t->path);
        ++n;
    }
    if (n) { refreshLabels(); setMessage(n == 1 ? "Autosaved" : std::format("Autosaved {} files", n), false, 2); dirty_ = true; }
}

}  // namespace syrax
