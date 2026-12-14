// SPDX-License-Identifier: MIT
// syrax.app / files - tabs and documents, the project folder, creating, renaming and deleting files.
module syrax.app;
import std;
import darksister.update;
import syrax.analysis;
import syrax.compiler;
import syrax.tex;
import darksister.process;
import darksister.draw;
import darksister.geometry;
import darksister.image;
import darksister.syntax;
import darksister.util;

using namespace darksister;
namespace fs = std::filesystem;

namespace syrax {

namespace {

std::string lowerExt(const std::string& path) {
    std::string e = fs::path(path).extension().string();
    std::ranges::transform(e, e.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return e;
}

bool isImageExt(const std::string& e) { return e == ".png" || e == ".jpg" || e == ".jpeg" || e == ".gif" || e == ".bmp" || e == ".svg"; }

std::uint64_t nextPictureKey() {
    static std::uint64_t n = 0;
    return (std::uint64_t{1} << 62) | ++n;
}

}  // namespace

int App::tabIndex(const std::string& path) const {
    for (std::size_t i = 0; i < tabs_.size(); ++i)
        if (!path.empty() && tabs_[i]->path == path) return static_cast<int>(i);
    return -1;
}

bool App::openPath(const std::string& pathIn, int line) {
    std::error_code ec;
    const std::string path = fs::absolute(pathIn, ec).lexically_normal().string();
    if (fs::is_directory(path, ec)) { openProject(path); return true; }
    if (!fs::exists(path, ec)) { setMessage("No such file: " + path, true); return false; }
    const std::string ext = lowerExt(path);
    if (ext == ".pdf") { loadPdf(path); return true; }
    if (const int i = tabIndex(path); i >= 0) {
        cur_ = i;
    } else if (isImageExt(ext) ? !openImage(path) : !openText(path)) {
        return false;
    }
    showEditor();
    if (line >= 0)
        if (TextDocument* d = doc()) { d->gotoLine(line); ensureCursorVisible(*d); caret_.doc = nullptr; }
    closeCompletion();
    setFocus(Focus::Editor);   // whatever opened the file, one now types into it
    if (tree_.isOpen()) tree_.select(path);
    dirty_ = true;
    return true;
}

// Every window is a process of its own, as in Daemon: a long compile or a crash in one leaves the others alone.
void App::openNewWindow(const std::string& folder) {
    std::error_code ec;
    std::string program = update::restartProgram(upd_.inst);   // an AppImage starts its file, not the mount that goes with this window
    if (program.empty() || !fs::exists(program, ec)) program = fs::read_symlink("/proc/self/exe", ec).string();
    if (program.empty() || !fs::exists(program, ec)) program = findExecutable("syrax").value_or("");   // replaced by an update
    std::vector<std::string> argv = {program, "--new-window"};
    if (!folder.empty()) argv.push_back(folder);
    saveSettings();   // the new window reads them as they are now
    if (!opt_.screenshot.empty()) { for (const auto& a : argv) std::print("[{}] ", a); std::println(""); }   // test hook: what would be started
    else if (program.empty() || !spawnDetached(argv)) { setMessage("Could not start a new window", true, 4); return; }
    setMessage(folder.empty() ? std::string("New window opened") : "Opening " + fs::path(folder).filename().string() + " in a new window", false, 2.5f);
}

bool App::openText(const std::string& path) {
    auto t = std::make_unique<Tab>();
    t->doc = std::make_unique<TextDocument>();
    if (auto r = t->doc->load(path); !r) { setMessage(r.error(), true); return false; }
    t->path = path;
    t->name = t->doc->name;
    tabs_.push_back(std::move(t));
    cur_ = static_cast<int>(tabs_.size()) - 1;
    addRecentFile(path);
    saveSettings();
    refreshLabels();
    return true;
}

bool App::openImage(const std::string& path) {
    auto bytes = readFile(path);
    if (!bytes) { setMessage("cannot read " + path, true); return false; }
    std::string err;
    auto img = decodeImage({reinterpret_cast<const std::uint8_t*>(bytes->data()), bytes->size()}, 4096, err);
    auto t = std::make_unique<Tab>();
    t->kind = TabKind::Image;
    t->path = path;
    t->name = fs::path(path).filename().string();
    if (!img || img->levels.empty()) t->error = err.empty() ? "cannot decode this picture" : err;
    else {
        t->picW = img->naturalW; t->picH = img->naturalH;
        t->pic = nextPictureKey();
        pics_.put(t->pic, std::move(img->levels.front()));
    }
    tabs_.push_back(std::move(t));
    cur_ = static_cast<int>(tabs_.size()) - 1;
    return true;
}

void App::newUntitled() {
    auto t = std::make_unique<Tab>();
    t->doc = std::make_unique<TextDocument>();
    t->doc->lang = langForPath("x.tex");
    t->doc->hl.setLang(t->doc->lang);
    t->doc->name = t->name = std::format("untitled-{}.tex", ++untitled_);
    t->doc->buf.setText(tex::newDocument("Untitled"));
    showEditor();
    tabs_.push_back(std::move(t));
    cur_ = static_cast<int>(tabs_.size()) - 1;
    if (TextDocument* d = doc()) d->gotoLine(15);
    dirty_ = true;
}

bool App::saveTab(int i) {
    if (i < 0 || i >= static_cast<int>(tabs_.size())) return false;
    Tab& t = *tabs_[static_cast<std::size_t>(i)];
    if (!t.doc) return true;
    if (t.path.empty()) {
        const int keep = cur_;
        cur_ = i;
        saveCurrentAs();
        cur_ = keep;
        return false;
    }
    if (auto r = t.doc->save(); !r) { setMessage(r.error(), true, 7); return false; }
    t.name = t.doc->name;
    if (t.path.ends_with(".bib")) refreshBib();
    refreshLabels();
    savedForCompile(t.path);
    setMessage("Saved " + t.name);
    return true;
}

bool App::saveCurrentAs() {
    Tab* t = cur();
    if (!t || !t->doc) return false;
    const std::string start = (root_.empty() ? fs::current_path().string() : root_) + "/" + (t->path.empty() ? t->name : fs::path(t->path).filename().string());
    if (fileDialog_.start(FileDialogKind::SaveFile, "Save as", start)) { chooser_ = Chooser::SaveAs; return true; }
    // no chooser installed: save into the project folder under the current name
    if (!root_.empty()) {
        t->path = (fs::path(root_) / t->name).string();
        t->doc->setPath(t->path);
        return saveTab(cur_);
    }
    setMessage("Install zenity or kdialog to choose a file name", true);
    return false;
}

void App::saveAll() {
    int n = 0;
    for (std::size_t i = 0; i < tabs_.size(); ++i)
        if (tabs_[i]->doc && tabs_[i]->modified() && !tabs_[i]->path.empty() && saveTab(static_cast<int>(i))) ++n;
    if (n) setMessage(std::format("Saved {} file{}", n, n == 1 ? "" : "s"));
}

void App::closeTab(int i, bool) {
    if (i < 0 || i >= static_cast<int>(tabs_.size())) return;
    if (tabs_[static_cast<std::size_t>(i)]->pic) pics_.erase(tabs_[static_cast<std::size_t>(i)]->pic);
    tabs_.erase(tabs_.begin() + i);
    lintDoc_ = outlineDoc_ = nullptr;
    if (cur_ > i || cur_ >= static_cast<int>(tabs_.size())) cur_ = std::max(-1, cur_ - 1);
    if (cur_ < 0 && !tabs_.empty()) cur_ = 0;
    closeCompletion();
    caret_.doc = nullptr;
    refreshLabels();
    dirty_ = true;
    saveSettings();
}

void App::closeAllTabs() {
    while (!tabs_.empty()) closeTab(0, true);
    cur_ = -1;
}

void App::requestClose(int i) {
    if (i < 0 || i >= static_cast<int>(tabs_.size())) return;
    if (tabs_[static_cast<std::size_t>(i)]->modified()) confirm({PendingAction::Kind::CloseTab, i, {}}, std::format("Save changes to {} before closing?", tabs_[static_cast<std::size_t>(i)]->name));
    else closeTab(i);
}

void App::requestQuit() {
    const auto n = std::ranges::count_if(tabs_, [](const auto& t) { return t->modified(); });
    if (n == 0) { running_ = false; return; }
    confirm({PendingAction::Kind::Quit, -1, {}}, n == 1 ? "One file has unsaved changes. Save it before quitting?" : std::format("{} files have unsaved changes. Save them before quitting?", n));
}

void App::openProject(const std::string& dir) {
    std::string err;
    if (!tree_.open(dir, err)) { setMessage(err.empty() ? "cannot open " + dir : err, true); return; }
    root_ = dir;
    lastRoot_ = dir;
    addRecentProject(dir);
    mainFile_ = findMainFile();
    treeScroll_ = 0;
    sidebar_ = true;
    gitReset();
    refreshBib();
    // a document compiled earlier: show its PDF straight away
    if (!mainFile_.empty()) {
        std::error_code ec;
        fs::path base = fs::path(mainFile_).parent_path() / outputName(mainFile_);
        if (!fs::exists(base.string() + ".pdf", ec)) base = fs::path(mainFile_).parent_path() / fs::path(mainFile_).stem();   // compiled before PDFs took the project's name
        if (fs::exists(base.string() + ".pdf", ec)) {
            pdfMainTex_ = mainFile_;
            loadPdf(base.string() + ".pdf");
            for (const auto& sfx : {".synctex.gz", ".synctex"}) if (fs::exists(base.string() + sfx, ec)) { sync_.load(base.string() + sfx); break; }
        }
        if (tabs_.empty()) openPath(mainFile_);
    }
    setMessage("Opened " + fs::path(dir).filename().string());
}

void App::closeProject() {
    const auto n = std::ranges::count_if(tabs_, [](const auto& t) { return t->modified(); });
    if (n) { confirm({PendingAction::Kind::CloseProject, -1, {}}, "Some files have unsaved changes. Save them before closing the project?"); return; }
    closeAllTabs();
    tree_ = FileTree{};
    root_.clear();
    lastRoot_.clear();
    mainFile_.clear();
    pages_.close();
    pdfPath_.clear();
    ann_.clear();
    annFile_.clear();
    pdfText_.clear();
    pdfTextFor_.clear();
    selA_ = selB_ = -1;
    sync_.clear();
    diags_.clear();
    compileDiags_.clear();
    lintDiags_.clear();
    outline_.clear();
    diskLabels_.clear();
    pics_.clear();
    dirty_ = true;
}

void App::reloadChangedFiles() {
    for (auto& t : tabs_) {
        if (!t->doc || t->path.empty()) continue;
        std::error_code ec;
        const auto mt = fs::last_write_time(t->path, ec);
        if (ec) { t->doc->diskGone = true; continue; }
        if (mt == t->doc->diskTime) continue;
        if (t->modified()) { t->doc->diskTime = mt; setMessage(t->name + " changed on disk", true); continue; }
        const Pos c = t->doc->cursor;
        const float sy = t->doc->scrollY;
        if (t->doc->load(t->path)) { t->doc->setCursor(c); t->doc->scrollY = t->doc->targetY = sy; dirty_ = true; }
    }
    if (tree_.isOpen()) tree_.refresh();
}

std::string App::dirForNew() const {
    if (!tree_.isOpen()) return root_;
    const std::string sel = tree_.selected();
    std::error_code ec;
    if (!sel.empty() && fs::is_directory(sel, ec)) return sel;
    if (!sel.empty() && fs::exists(sel, ec)) return fs::path(sel).parent_path().string();
    return root_;
}

void App::createFile(const std::string& nameIn, bool folder, const std::string& body) {
    std::string name = nameIn;
    while (!name.empty() && name.front() == '/') name.erase(0, 1);
    if (name.empty() || name.find("..") != std::string::npos) { setMessage("Not a valid name", true); return; }
    const std::string dir = dirForNew();
    if (dir.empty()) { setMessage("Open a project folder first", true); return; }
    fs::path target = fs::path(dir) / name;
    std::error_code ec;
    if (fs::exists(target, ec)) { setMessage(name + " already exists", true); return; }
    if (folder) {
        fs::create_directories(target, ec);
    } else {
        if (target.extension().empty()) target += ".tex";
        fs::create_directories(target.parent_path(), ec);
        const std::string content = body.empty() && target.extension() == ".tex" ? tex::newDocument(target.stem().string()) : body;
        if (!writeFile(target, content)) { setMessage("cannot create " + target.string(), true); return; }
    }
    if (ec) { setMessage("cannot create " + target.string() + ": " + ec.message(), true); return; }
    tree_.refresh();
    if (tree_.isOpen()) tree_.reveal(target);
    if (!folder) {
        openPath(target.string());
        if (mainFile_.empty() && target.extension() == ".tex") mainFile_ = findMainFile();
    }
}

void App::renameEntry(const std::string& from, const std::string& newName) {
    if (newName.empty() || newName.find('/') != std::string::npos) { setMessage("Not a valid name", true); return; }
    const fs::path to = fs::path(from).parent_path() / newName;
    std::error_code ec;
    if (fs::exists(to, ec)) { setMessage(newName + " already exists", true); return; }
    fs::rename(from, to, ec);
    if (ec) { setMessage("cannot rename: " + ec.message(), true); return; }
    for (auto& t : tabs_) {
        if (t->path == from) { t->path = to.string(); t->name = newName; if (t->doc) { t->doc->setPath(t->path); t->name = t->doc->name; } }
        else if (t->path.starts_with(from + "/")) { t->path = to.string() + t->path.substr(from.size()); if (t->doc) t->doc->setPath(t->path); }
    }
    if (mainFile_ == from) mainFile_ = to.string();
    tree_.refresh();
}

void App::deleteEntry(const std::string& path) {
    std::error_code ec;
    for (int i = static_cast<int>(tabs_.size()) - 1; i >= 0; --i)
        if (tabs_[static_cast<std::size_t>(i)]->path == path || tabs_[static_cast<std::size_t>(i)]->path.starts_with(path + "/")) closeTab(i, true);
    fs::remove_all(path, ec);
    if (ec) setMessage("cannot delete: " + ec.message(), true);
    else setMessage("Deleted " + fs::path(path).filename().string());
    tree_.refresh();
}

void App::revealCurrent() {
    Tab* t = cur();
    if (!t || t->path.empty() || !tree_.isOpen()) return;
    sidebar_ = true;
    tree_.reveal(t->path);
    tree_.select(t->path);
    const int i = tree_.indexOfSelected();
    if (i >= 0) treeScroll_ = std::max(0.0f, static_cast<float>(i) * L_.rowH - L_.sideList.h / 2);
}

}  // namespace syrax
