// SPDX-License-Identifier: MIT
// syrax.app / projects - File > New Project: templates in categories, a card with a picture of each, a large preview of the
// chosen one, and where to put the new project. The templates are folders (templates/<id>/) installed to share/syrax/templates.
module;
#include <cstdint>
module syrax.app;
import std;
import darksister.draw;
import darksister.filedialog;
import darksister.geometry;
import darksister.image;
import darksister.input;
import darksister.util;
import darksister.widgets;

using namespace darksister;
namespace fs = std::filesystem;

namespace syrax {
namespace {

std::string templatesDir() {
    std::error_code ec;
    const fs::path exe = fs::read_symlink("/proc/self/exe", ec);
    if (!ec) {
        const fs::path installed = exe.parent_path().parent_path() / "share/syrax/templates";
        if (fs::is_directory(installed, ec)) return installed.string();
    }
    return (fs::path(SYRAX_SOURCE_DIR) / "templates").string();
}

std::string defaultProjectsDir() {
    const char* h = std::getenv("HOME");
    if (!h || !*h) return ".";
    std::error_code ec;
    const fs::path docs = fs::path(h) / "Documents";
    return fs::is_directory(docs, ec) ? docs.string() : std::string(h);
}

std::string expandHome(std::string p) {
    if (const char* h = std::getenv("HOME"); h && (p == "~" || p.starts_with("~/"))) p.replace(0, 1, h);
    return p;
}

}  // namespace

void App::openNewProject() {
    tpls_ = tex::loadTemplates(templatesDir());
    if (tpls_.empty()) { message("New Project", "No project templates were found in " + templatesDir()); return; }
    tplCats_ = {"All"};
    for (const auto& t : tpls_)
        if (!std::ranges::contains(tplCats_, t.category)) tplCats_.push_back(t.category);
    tplCat_ = 0;
    tplSel_ = tplRow_ = 0;
    dlgName_.set("");
    projDir_.set(projectsDir_.empty() ? defaultProjectsDir() : projectsDir_);
    dlgFocus_ = 0;
    tplError_.clear();
    openDialog(DialogKind::NewProject);
    filterTemplates();
}

// The decoded previews are large and only wanted while the gallery is open.
void App::dropTemplatePictures() {
    for (std::size_t i = 0; i < tpls_.size(); ++i)
        for (std::size_t level = 0; level < 32; ++level) pics_.erase(0x7E00000000000000ull + i * 32 + level);
    tplPics_.clear();
}

void App::filterTemplates() {
    tplShown_.clear();
    for (std::size_t i = 0; i < tpls_.size(); ++i)
        if (tplCat_ == 0 || tpls_[i].category == tplCats_[static_cast<std::size_t>(tplCat_)]) tplShown_.push_back(static_cast<int>(i));
    tplSel_ = std::clamp(tplSel_, 0, std::max(0, static_cast<int>(tplShown_.size()) - 1));
}

// The name the project gets when none is typed: the template's, numbered when that folder is taken.
std::string App::projectName(const tex::Template& t) const {
    if (!dlgName_.text.empty()) return dlgName_.text;
    std::string base = t.name;
    std::ranges::replace(base, '/', '-');
    std::error_code ec;
    std::string name = base;
    for (int i = 2; fs::exists(fs::path(expandHome(projDir_.text)) / name, ec) && i < 100; ++i) name = std::format("{} {}", base, i);
    return name;
}

void App::createFromTemplate() {
    if (tplShown_.empty()) return;
    const tex::Template t = tpls_[static_cast<std::size_t>(tplShown_[static_cast<std::size_t>(tplSel_)])];
    const std::string name = projectName(t), parent = expandHome(projDir_.text);
    if (name.contains('/') || name == "." || name == "..") { tplError_ = "A project name cannot contain '/'"; return; }
    if (parent.empty() || !fs::path(parent).is_absolute()) { tplError_ = "Give the location as a full path, such as /home/you/Documents"; return; }
    if (std::ranges::any_of(tabs_, [](const auto& tab) { return tab->modified(); })) { tplError_ = "Save your open files first (Cancel, then Ctrl+Shift+S)"; return; }
    const std::string dest = (fs::path(parent) / name).lexically_normal().string();
    if (std::string err = tex::createProject(t, dest); !err.empty()) { tplError_ = std::move(err); return; }
    projectsDir_ = parent;
    closeDialog();
    closeProject();   // nothing is unsaved: the new project starts with a clean window, without the old one's PDF
    openProject(dest);
    openPath((fs::path(dest) / "main.tex").string());
    saveSettings();
    command("compile");
}

// Into the open project: the template's main file under a name of its own, and what it reads (chapters, the bibliography)
// where it expects them. Files the project already has are left alone.
void App::addTemplateAsFile() {
    if (tplShown_.empty() || root_.empty()) return;
    const tex::Template& t = tpls_[static_cast<std::size_t>(tplShown_[static_cast<std::size_t>(tplSel_)])];
    std::string name = dlgName_.text.empty() ? t.id : dlgName_.text;
    if (!name.ends_with(".tex")) name += ".tex";
    std::error_code ec;
    if (name.contains('/') || fs::exists(fs::path(root_) / name, ec)) { tplError_ = name + " already exists, or is not a file name: type another name"; return; }
    const auto body = readFile((fs::path(t.dir) / "main.tex").string());
    if (!body) { tplError_ = "Cannot read the template"; return; }
    std::string kept;
    for (const auto& rel : tex::templateFiles(t)) {
        if (rel == "main.tex") continue;
        const fs::path to = fs::path(root_) / rel;
        if (fs::exists(to, ec)) { kept += (kept.empty() ? "" : ", ") + rel; continue; }
        fs::create_directories(to.parent_path(), ec);
        if (!ec) fs::copy_file(fs::path(t.dir) / rel, to, ec);
        if (ec) { tplError_ = "Cannot create " + rel + ": " + ec.message(); return; }
        fs::permissions(to, fs::perms::owner_write, fs::perm_options::add, ec);
    }
    closeDialog();
    createFile(name, false, *body);
    tree_.refresh();
    refreshBib();
    if (!kept.empty()) setMessage("Added " + name + "; kept the project's own " + kept, false, 8);
}

void App::newProjectClick(int id, bool dbl) {
    tplError_.clear();
    if (id >= BTplCard0 && id < BTplCard0 + static_cast<int>(tplShown_.size())) {
        tplSel_ = id - BTplCard0;
        dlgFocus_ = 0;
        if (dbl) createFromTemplate();
    } else if (id >= BTplCat0 && id < BTplCat0 + static_cast<int>(tplCats_.size())) {
        tplCat_ = id - BTplCat0;
        tplSel_ = tplRow_ = 0;
        dlgFocus_ = 0;
        filterTemplates();
    } else if (id == BTplName) dlgFocus_ = 1;
    else if (id == BTplDir) dlgFocus_ = 2;
    else if (id == BTplBrowse) {
        if (fileDialog_.start(FileDialogKind::OpenFolder, "Where to put the project", expandHome(projDir_.text))) chooser_ = Chooser::ProjectDir;
        else tplError_ = "Install zenity or kdialog to browse, or type the folder";
    } else if (id == BDlgOk) createFromTemplate();
    else if (id == BTplAsFile) addTemplateAsFile();
    else if (id == BDlgCancel || id == -1) closeDialog();
}

void App::newProjectKey(const KeyEvent& k) {
    if (k.key == Key::Escape) { closeDialog(); return; }
    if (k.key == Key::Enter) { createFromTemplate(); return; }
    if (k.key == Key::Tab) { dlgFocus_ = (dlgFocus_ + (k.shift ? 2 : 1)) % 3; return; }
    const bool arrows = k.key == Key::Up || k.key == Key::Down || k.key == Key::PageUp || k.key == Key::PageDown ||
                        (dlgFocus_ == 0 && (k.key == Key::Left || k.key == Key::Right || k.key == Key::Home || k.key == Key::End));
    if (arrows) {
        tplSel_ = tplGrid_.move(tplSel_, static_cast<int>(tplShown_.size()), k.key);
        tplRow_ = tplGrid_.reveal(tplSel_, tplRow_);
        tplError_.clear();
        return;
    }
    if (dlgFocus_ == 0) {   // typing goes to the name
        if (k.key != Key::Char || k.ctrl || k.alt) return;
        dlgFocus_ = 1;
    }
    (dlgFocus_ == 2 ? projDir_ : dlgName_).key(k, [this] { return win_.clipboard(); }, [this](const std::string& s) { win_.setClipboard(s); });
    tplError_.clear();
}

void App::newProjectScroll(float dy) {
    if (dy == 0) return;
    tplRow_ = std::clamp(tplRow_ + (dy > 0 ? 1 : -1), 0, tplGrid_.maxFirst(static_cast<int>(tplShown_.size())));
}

// The template's first page inside `box`, keeping its shape.
void App::drawTemplatePicture(const tex::Template& t, const Rect& box) {
    auto it = tplPics_.find(t.id);
    if (it == tplPics_.end()) {
        ImageLevels levels;
        std::string err;
        if (const auto bytes = readFile(t.dir + "/preview.png"))
            if (auto d = decodeImage(std::span(reinterpret_cast<const std::uint8_t*>(bytes->data()), bytes->size()), 900, err)) levels = std::move(*d);
        it = tplPics_.emplace(t.id, std::move(levels)).first;
    }
    const ImageLevels& pic = it->second;
    if (pic.levels.empty()) { painter().labelCenter(box.x + box.w / 2, box.y, box.h, "No preview", theme::dim); return; }
    const Image& full = pic.levels.front();
    const float f = std::min(box.w / static_cast<float>(full.w), box.h / static_cast<float>(full.h));
    const float w = std::floor(static_cast<float>(full.w) * f), h = std::floor(static_cast<float>(full.h) * f);
    std::size_t level = 0;   // the smallest copy that is still at least as wide as it is shown
    while (level + 1 < pic.levels.size() && static_cast<float>(pic.levels[level + 1].w) >= w) ++level;
    const PictureCache::Key key = 0x7E00000000000000ull + static_cast<std::uint64_t>(&t - tpls_.data()) * 32 + level;
    if (!pics_.has(key)) pics_.put(key, pic.levels[level]);
    const float x = std::round(box.x + (box.w - w) / 2), y = std::round(box.y + (box.h - h) / 2);
    fill({x - 1, y - 1, w + 2, h + 2}, Color::rgb(0xffffff, 40), 2);
    if (const auto reg = pics_.region(key)) dl_.image(x, y, w, h, reg->u0, reg->v0, reg->u1, reg->v1);
}

void App::drawNewProject(const Rect& area) {
    const float s = S();
    auto p = painter();
    auto px = [s](float v) { return std::round(v * s); };
    const float bh = std::round(uiH() + 16 * s);
    const Rect r = ui::modalPanel(hits_, area, s, std::min(1180.0f, area.w / s - 32), std::min(720.0f, area.h / s - 32));
    p.fill(r, dstyle_.mainBg, px(14));
    dl_.ring(font_, r.x, r.y, r.w, r.h, theme::pillEdge, px(14), std::max(1.0f, px(0.8f)));
    p.label(r.x + px(22), r.y + px(14), uiH(), "New Project", theme::text);

    const float top = r.y + px(14) + uiH() + px(14);
    const float footer = bh * 2 + px(34);
    const float body = r.bottom() - footer - top;
    // categories
    const float catW = px(176);
    float cy = top;
    for (std::size_t i = 0; i < tplCats_.size(); ++i) {
        const Rect row{r.x + px(10), cy, catW - px(14), std::round(uiH() + 12 * s)};
        const bool on = static_cast<int>(i) == tplCat_;
        ui::sectionRow(p, hits_, dstyle_, row, "", BTplCat0 + static_cast<int>(i), on);
        p.label(row.x + px(12), row.y, row.h, tplCats_[i], on ? theme::text : theme::dim, row.right() - px(8));
        cy += row.h + px(2);
    }
    // cards
    const float sideW = std::min(px(360), std::round(r.w * 0.33f));
    const Rect gridArea{r.x + catW + px(8), top, r.w - catW - sideW - px(34), body};
    tplGrid_ = ui::CardGrid::fit(gridArea, px(142), 0.98f, uiH() + px(10), px(10));
    const int n = static_cast<int>(tplShown_.size());
    tplRow_ = std::clamp(tplRow_, 0, tplGrid_.maxFirst(n));
    for (int i = 0; i < n; ++i) {
        const Rect c = tplGrid_.cell(i, tplRow_);
        if (c.w <= 0) continue;
        const tex::Template& t = tpls_[static_cast<std::size_t>(tplShown_[static_cast<std::size_t>(i)])];
        const bool on = i == tplSel_;
        hits_.add(c, BTplCard0 + i);
        p.fill(c, on ? theme::sideSel : hits_.hover == BTplCard0 + i ? theme::sideHover : Color::rgb(0x07080a), px(9));
        if (on) dl_.ring(font_, c.x, c.y, c.w, c.h, theme::accent, px(9), std::max(1.0f, px(1.4f)));
        drawTemplatePicture(t, {c.x + px(8), c.y + px(8), c.w - px(16), c.h - uiH() - px(20)});
        const std::string label = p.fit(t.name, c.w - px(12));
        p.labelCenter(c.x + c.w / 2, c.bottom() - uiH() - px(7), uiH(), label, on ? theme::text : theme::dim);
    }
    if (const int max = tplGrid_.maxFirst(n); max > 0) {
        const float th = gridArea.h * static_cast<float>(tplGrid_.rows) / static_cast<float>(tplGrid_.rows + max);
        p.fill({gridArea.right() + px(4), gridArea.y + (gridArea.h - th) * static_cast<float>(tplRow_) / static_cast<float>(max), px(4), th}, theme::scrollbar, px(2));
    }
    // the chosen one
    const Rect side{r.right() - sideW - px(10), top, sideW, body};
    p.fill(side, Color::rgb(0x07080a), px(10));
    if (n > 0) {
        const tex::Template& t = tpls_[static_cast<std::size_t>(tplShown_[static_cast<std::size_t>(tplSel_)])];
        const float tw = side.w - px(28);
        auto lines = p.wrap(t.description, tw);
        if (lines.size() > 3) lines.resize(3);
        std::string files;
        for (const auto& f : tex::templateFiles(t)) files += (files.empty() ? "" : ", ") + f;
        const float textH = uiH() * static_cast<float>(lines.size() + 2) + px(14);
        drawTemplatePicture(t, {side.x + px(14), side.y + px(14), tw, side.h - textH - px(30)});
        float ty = side.bottom() - textH - px(8);
        p.label(side.x + px(14), ty, uiH(), t.name, theme::text, side.right() - px(12));
        ty += uiH() + px(4);
        for (const auto& line : lines) { p.label(side.x + px(14), ty, uiH(), line, theme::dim, side.right() - px(12)); ty += uiH(); }
        ty += px(4);
        p.label(side.x + px(14), ty, uiH(), p.fit("Files: " + files, tw), theme::lineNum);
    }
    // name, location, buttons
    const float labelW = std::max(uiW("Name"), uiW("Location")) + px(14);
    const float fx = r.x + px(22) + labelW, fw = std::min(px(520), r.w * 0.52f);
    float fy = r.bottom() - footer + px(12);
    const std::string suggested = n > 0 ? projectName(tpls_[static_cast<std::size_t>(tplShown_[static_cast<std::size_t>(tplSel_)])]) : std::string();
    p.label(r.x + px(22), fy, bh, "Name", theme::dim);
    ui::textField(p, hits_, dstyle_, {fx, fy, fw, bh}, dlgName_, dlgFocus_ == 1, BTplName, suggested, caretOn_);
    if (!tplError_.empty()) p.label(fx + fw + px(14), fy, bh, p.fit(tplError_, r.right() - fx - fw - px(30)), theme::danger);
    fy += bh + px(8);
    p.label(r.x + px(22), fy, bh, "Location", theme::dim);
    ui::textField(p, hits_, dstyle_, {fx, fy, fw, bh}, projDir_, dlgFocus_ == 2, BTplDir, "/path/to/folder", caretOn_);
    const float bw = px(108);
    ui::button(p, hits_, dstyle_, {fx + fw + px(10), fy, bw, bh}, "Browse...", BTplBrowse, false);
    const float right = r.right() - px(16);
    ui::button(p, hits_, dstyle_, {right - bw, fy, bw, bh}, "Create", BDlgOk, true);
    ui::button(p, hits_, dstyle_, {right - 2 * bw - px(8), fy, bw, bh}, "Cancel", BDlgCancel, false);
    if (!root_.empty()) {
        const float aw = uiW("Add as File") + px(32);
        if (right - 2 * bw - px(16) - aw > fx + fw + bw + px(16)) ui::button(p, hits_, dstyle_, {right - 2 * bw - px(16) - aw, fy, aw, bh}, "Add as File", BTplAsFile, false);
    }
}

}  // namespace syrax
