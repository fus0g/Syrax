// SPDX-License-Identifier: MIT
// syrax.app / core - the event loop, timers, compile and preview, settings.
module;
#include <unistd.h>
module syrax.app;
import std;
import darksister.codeview;
import darksister.draw;
import darksister.geometry;
import darksister.input;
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
        else if (k == "folder") root_ = v;
    }
}

void App::saveSettings() const {
    const std::string p = settingsPath();
    std::error_code ec;
    fs::create_directories(fs::path(p).parent_path(), ec);
    writeFile(p, std::format("auto={}\nsidebar={}\npdf={}\nsideW={:.0f}\npdfW={:.0f}\npanelH={:.0f}\nfolder={}\n", autoCompile_ ? 1 : 0, sidebar_ ? 1 : 0, pdfShown_ ? 1 : 0, sideW_,
                             pdfW_, panelH_, root_));
}

void App::setup(const Options& opt) {
    const std::string remembered = root_;
    root_.clear();
    bool any = false;
    for (const auto& a : opt.paths) {
        std::error_code ec;
        if (fs::is_directory(a, ec)) { openProject(fs::absolute(a).lexically_normal().string()); any = true; }
        else { openPath(fs::absolute(a).lexically_normal().string()); any = true; }
    }
    if (!any && !remembered.empty() && fs::is_directory(remembered)) openProject(remembered);
}

void App::setMessage(std::string m, bool error, float seconds) {
    message_ = std::move(m);
    messageError_ = error;
    msgUntil_ = Clock::now() + std::chrono::milliseconds(static_cast<int>(seconds * 1000));
    dirty_ = true;
}

void App::onResize(int w, int h, float s) {
    wLog_ = w; hLog_ = h;
    if (s != scale_ || font_.cellW() <= 0) { scale_ = s; font_.setSizes(codePx_ * s, 14.0f * s); }
    dirty_ = true;
}

// ------------------------------------------------------------------------------------------------ the loop

int App::run(const Options& opt) {
    opt_ = opt;
    if (auto r = font_.load(); !r) { std::println(std::cerr, "syrax: {}", r.error()); return 1; }
    loadSettings();
    if (!opt.screenshot.empty()) { screenshot(opt); return 0; }

    win_.onResize = [this](int w, int h, float s) { onResize(w, h, s); };
    win_.onKey = [this](const KeyEvent& k) { onKey(k); dirty_ = true; };
    win_.onPointerMove = [this](float x, float y) { onMove(x * scale_, y * scale_); };
    win_.onPointerButton = [this](Button b, bool pressed, float x, float y) { mx_ = x * scale_; my_ = y * scale_; onButton(b, pressed); dirty_ = true; };
    win_.onScroll = [this](float dx, float dy, int sx, int sy) { onScroll(dx, dy, sx, sy); dirty_ = true; };
    win_.onFocus = [this](bool f) { focused_ = f; caretOn_ = true; dirty_ = true; };
    win_.onClose = [this] { requestQuit(); dirty_ = true; };
    win_.onExpose = [this] { ren_.invalidate(); dirty_ = true; };
    win_.onDropFiles = [this](const std::vector<std::string>& files) { for (const auto& f : files) openPath(f); dirty_ = true; };
    if (auto r = win_.create("Syrax", 1360, 820, {.appId = "syrax"}); !r) { std::println(std::cerr, "syrax: {}", r.error()); return 1; }
    scale_ = win_.scale();
    wLog_ = win_.width(); hLog_ = win_.height();
    font_.setSizes(15.0f * scale_, 14.0f * scale_);
    ren_.configure({.appName = "Syrax"});
    ren_.setSoftwarePresenter([this](std::span<const std::uint8_t> px, int w, int h, std::span<const IRect> damage) { return win_.presentPixels(px, w, h, damage); }, win_.supportsAlpha());
    ren_.setPictures(&pics_.atlas);
    if (auto r = win_.usingX11() ? ren_.initX11(win_.x11WindowId()) : ren_.init(win_.display(), win_.surface()); !r) {
        std::println(std::cerr, "syrax: {}", r.error());
        return 1;
    }
    setup(opt);

    auto last = Clock::now();
    while (running_ && win_.pump(dirty_ ? 0 : (compiling_ || pages_.busy() || fileDialog_.active() ? 30 : 250))) {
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
    return 0;
}

bool App::update(Clock::time_point now, float dt) {
    bool animating = false;
    if (focused_ && now - blinkAt_ > std::chrono::milliseconds(530)) { caretOn_ = !caretOn_; blinkAt_ = now; dirty_ = true; }
    if (!message_.empty() && now > msgUntil_) { message_.clear(); dirty_ = true; }
    if (!marks_.empty() && now > markUntil_) { marks_.clear(); dirty_ = true; }
    if (compiling_) {
        if (auto r = compiler_.poll()) finishCompile(std::move(*r));
        dirty_ = true;
    }
    if (pages_.isOpen() && (pages_.busy() || true)) {
        if (pages_.poll(pics_)) dirty_ = true;
        if (pages_.busy()) animating = true;
    }
    if (fileDialog_.active()) {
        std::string path;
        if (fileDialog_.poll(path)) {
            const Chooser c = std::exchange(chooser_, Chooser::None);
            if (!path.empty()) {
                if (c == Chooser::Folder) openProject(path);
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
    // auto compile: a moment after the last change, save and compile
    if (autoCompile_ && !compiling_ && lastEdit_ > caretReset_ - std::chrono::hours(1)) {
        if (Tab* t = cur(); t && t->doc && t->modified() && !t->path.empty() && now - lastEdit_ > std::chrono::milliseconds(1400) && t->path.ends_with(".tex")) {
            lastEdit_ = now + std::chrono::hours(24);
            startCompile(true);
        }
    }
    if (now - diskCheck_ > std::chrono::seconds(2)) { diskCheck_ = now; reloadChangedFiles(); }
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
    labels_.clear();
    for (const auto& t : tabs_) {
        if (!t->doc || !t->path.ends_with(".tex")) continue;
        for (auto& l : tex::scanLabels(t->doc->buf.text())) if (!std::ranges::contains(labels_, l)) labels_.push_back(std::move(l));
    }
}

void App::refreshBib() {
    bibKeys_.clear();
    if (root_.empty()) return;
    std::error_code ec;
    int seen = 0;
    for (auto it = fs::recursive_directory_iterator(root_, fs::directory_options::skip_permission_denied, ec); it != fs::recursive_directory_iterator(); it.increment(ec)) {
        if (ec) break;
        if (it.depth() > 3 || ++seen > 5000) break;
        const std::string name = it->path().filename().string();
        if (it->is_directory(ec) && (name.starts_with(".") || name == "build" || name == "node_modules")) { it.disable_recursion_pending(); continue; }
        if (it->is_regular_file(ec) && it->path().extension() == ".bib") {
            if (auto text = readFile(it->path()))
                for (auto& k : tex::scanBibKeys(*text)) if (!std::ranges::contains(bibKeys_, k)) bibKeys_.push_back(std::move(k));
        }
    }
}

// ------------------------------------------------------------------------------------------------ compile and preview

void App::startCompile(bool silent) {
    std::string file = mainFile_;
    Tab* t = cur();
    if (file.empty() && t && t->doc && t->path.ends_with(".tex") && t->doc->buf.text().find("\\documentclass") != std::string::npos) file = t->path;
    if (file.empty()) file = findMainFile();
    if (file.empty() && t && t->doc && t->path.ends_with(".tex")) file = t->path;
    if (file.empty()) { if (!silent) setMessage("Nothing to compile: open a .tex file", true); return; }
    // a saved file is what the engine reads
    for (std::size_t i = 0; i < tabs_.size(); ++i)
        if (tabs_[i]->doc && tabs_[i]->modified() && !tabs_[i]->path.empty()) saveTab(static_cast<int>(i));
    if (!fs::exists(file)) { setMessage("Save the document first", true); return; }
    compileSilent_ = silent;
    pdfMainTex_ = file;
    if (!compiler_.start(file)) {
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
    if (!r.error.empty()) { setMessage(r.error, true, 8); panelShown_ = true; panelTab_ = 1; lastLog_ = r.error; diags_.clear(); return; }
    lastLog_ = std::move(r.log);
    lastMs_ = r.ms;
    diags_ = tex::parseLog(lastLog_);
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
    if (auto r = pages_.open(path); !r) { setMessage(r.error(), true, 7); return; }
    if (pdfPath_ != path) { view_.fit(); view_.scroll = 0; }
    pdfPath_ = path;
    pdfShown_ = true;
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
    if (fs::exists(f, ec)) openPath(f.lexically_normal().string(), src->line - 1);
}

// ------------------------------------------------------------------------------------------------ commands

void App::command(std::string_view c) {
    if (c == "save") { if (cur_ >= 0) { if (cur() && cur()->path.empty()) saveCurrentAs(); else saveTab(cur_); } }
    else if (c == "save-all") saveAll();
    else if (c == "save-as") saveCurrentAs();
    else if (c == "open-folder") { if (fileDialog_.start(FileDialogKind::OpenFolder, "Open project folder", root_)) chooser_ = Chooser::Folder; else setMessage("Install zenity or kdialog to browse for folders, or start Syrax with a folder", true); }
    else if (c == "open-file") { if (fileDialog_.start(FileDialogKind::OpenFile, "Open file", root_.empty() ? std::string() : root_ + "/")) chooser_ = Chooser::File; else setMessage("Install zenity or kdialog to browse for files", true); }
    else if (c == "new-file") openPrompt(PromptKind::NewFile, "untitled.tex");
    else if (c == "new-folder") openPrompt(PromptKind::NewFolder, "folder");
    else if (c == "new-untitled") newUntitled();
    else if (c == "templates") openDialog(DialogKind::Templates);
    else if (c == "compile") startCompile(false);
    else if (c == "auto") { autoCompile_ = !autoCompile_; setMessage(autoCompile_ ? "Auto compile on: saves and compiles after you stop typing" : "Auto compile off"); }
    else if (c == "find") openPrompt(PromptKind::Find);
    else if (c == "replace") openPrompt(PromptKind::Replace);
    else if (c == "goto") openPrompt(PromptKind::GotoLine);
    else if (c == "close-tab") { if (cur_ >= 0) requestClose(cur_); }
    else if (c == "close-all") closeAllTabs();
    else if (c == "close-project") closeProject();
    else if (c == "quit") requestQuit();
    else if (c == "toggle-sidebar") sidebar_ = !sidebar_;
    else if (c == "toggle-pdf") pdfShown_ = !pdfShown_;
    else if (c == "toggle-panel") panelShown_ = !panelShown_;
    else if (c == "problems") { panelShown_ = true; panelTab_ = 0; }
    else if (c == "log") { panelShown_ = true; panelTab_ = 1; }
    else if (c == "sync") forwardSearch();
    else if (c == "pdf-zoom-in") view_.zoomBy(1.2f, L_.pdfBody.x + L_.pdfBody.w / 2, L_.pdfBody.y + L_.pdfBody.h / 2);
    else if (c == "pdf-zoom-out") view_.zoomBy(1 / 1.2f, L_.pdfBody.x + L_.pdfBody.w / 2, L_.pdfBody.y + L_.pdfBody.h / 2);
    else if (c == "pdf-fit") view_.fit();
    else if (c == "set-main") { if (Tab* t = cur(); t && !t->path.empty()) { mainFile_ = t->path; setMessage("Compiling " + t->name + " from now on"); } }
    else if (c == "next-tab") { if (!tabs_.empty()) { cur_ = (cur_ + 1) % static_cast<int>(tabs_.size()); closeCompletion(); } }
    else if (c == "prev-tab") { if (!tabs_.empty()) { cur_ = (cur_ + static_cast<int>(tabs_.size()) - 1) % static_cast<int>(tabs_.size()); closeCompletion(); } }
    else if (c == "shortcuts") openDialog(DialogKind::Shortcuts);
    else if (c == "reveal") revealCurrent();
    else if (c == "font-bigger" || c == "font-smaller" || c == "font-reset") {
        codePx_ = c == "font-reset" ? 15.0f : std::clamp(codePx_ + (c == "font-bigger" ? 1.0f : -1.0f), 9.0f, 32.0f);
        font_.setSizes(codePx_ * scale_, 14.0f * scale_);
        caret_.doc = nullptr;
    }
    dirty_ = true;
}

// ------------------------------------------------------------------------------------------------ headless screenshot

void App::screenshot(const Options& opt) {
    wLog_ = opt.shotW; hLog_ = opt.shotH;
    scale_ = 1;
    font_.setSizes(15.0f, 14.0f);
    setup(opt);
    focused_ = true;
    caretOn_ = true;
    auto settle = [&] {   // let background work finish: the compiler, the page renderer
        for (int i = 0; i < 4000; ++i) {
            update(Clock::now(), 0.016f);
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
            const std::string spec = cmd.substr(4);
            if (spec.size() == 1) { k.key = Key::Char; k.ch = static_cast<char32_t>(spec[0]); k.text = spec; }
            else if (spec == "enter") k.key = Key::Enter;
            else if (spec == "backslash") { k.key = Key::Char; k.ch = '\\'; k.text = "\\"; }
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
    caret_.doc = nullptr;
    if (TextDocument* d = doc()) { update(Clock::now(), 0); caret_.step(*d, static_cast<float>(displayCol(d->buf.line(d->cursor.line), d->cursor.col, d->tabWidth)) * cw(), cw(), lh(), 1, L_.textW, L_.editor.h, 0, true); }
    if (pages_.isOpen())   // give the page renderer time to deliver every visible page
        for (int i = 0; i < 80; ++i) { draw(); pics_.endFrame(); std::this_thread::sleep_for(std::chrono::milliseconds(25)); update(Clock::now(), 0.016f); }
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
        else if (a == "--version") { std::println("Syrax {}", SYRAX_VERSION); return 0; }
        else if (a == "--help" || a == "-h") { std::println("usage: syrax [--screenshot out.png [--size WxH] [--script cmds]] [folder-or-file ...]"); return 0; }
        else opt.paths.push_back(a);
    }
    App app;
    return app.run(opt);
}

}  // namespace syrax
