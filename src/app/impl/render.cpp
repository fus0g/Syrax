// SPDX-License-Identifier: MIT
// syrax.app / render - drawing a frame: the islands, the title bar, the status bar.
module syrax.app;
import std;
import syrax.analysis;
import syrax.compiler;
import syrax.tex;
import darksister.process;
import darksister.codeview;
import darksister.controls;
import darksister.draw;
import darksister.geometry;
import darksister.icons;
import darksister.panels;
import darksister.splits;
import darksister.syntax;
import darksister.textdocument;
import darksister.util;
import darksister.widgets;

using namespace darksister;
namespace fs = std::filesystem;

namespace syrax {

namespace mdi2 {   // more Material Design Icons code points
inline constexpr char32_t Plus = 0xF0415, Minus = 0xF0374, Magnify = 0xF0349, Save = 0xF0193, Pdf = 0xF0226, FileTex = 0xF09EE, Bib = 0xF0C3E, Undo = 0xF054C,
    FolderPlus = 0xF0257, FilePlus = 0xF0752, Refresh = 0xF0450, Check = 0xF012C, AlertCircle = 0xF0028, CloseCircle = 0xF0159, ZoomIn = 0xF06ED,
    ZoomOut = 0xF06EC, Fit = 0xF0EF6, Sync = 0xF01A4, Eye = 0xF0208, Lightning = 0xF140B, Play = 0xF040A, Stop = 0xF04DB, PanelBottom = 0xF10A9, Palette = 0xF03D8,
    Image = 0xF0976, Arrow = 0xF005D, ArrowDown = 0xF0045, TextBox = 0xF021A, Home = 0xF02DC, Menu = 0xF035C, Book = 0xF00BA;
}

// ------------------------------------------------------------------------------------------------ small helpers

void App::carve(const Rect& r, float radius) {
    const Color f = theme::frame;
    const float a = static_cast<float>(f.a) / 255.0f;
    const Color pre{static_cast<std::uint8_t>(f.r * a + 0.5f), static_cast<std::uint8_t>(f.g * a + 0.5f), static_cast<std::uint8_t>(f.b * a + 0.5f), 255};
    dl_.erase(true);
    dl_.rect(font_, r.x, r.y, r.w, r.h, pre, radius);
    dl_.erase(false);
}

float App::label(float x, const Rect& row, std::string_view t, Color c, float maxX) {
    auto p = painter();
    return p.label(x, row.y, row.h, t, c, maxX);
}

float App::labelRight(float xRight, const Rect& row, std::string_view t, Color c) {
    auto p = painter();
    return p.labelRight(xRight, row.y, row.h, t, c);
}

void App::icon(float x, float y, int size, char32_t glyph, Color c) { Icons::glyph(dl_, font_, std::round(x), std::round(y), size, glyph, c); }

void App::iconIn(const Rect& r, int size, char32_t glyph, Color c) {
    icon(r.x + (r.w - static_cast<float>(size)) / 2, r.y + (r.h - static_cast<float>(size)) / 2, size, glyph, c);
}

void App::pillBox(const Rect& r, bool hot, Color fillHot) {
    const float hair = std::max(1.0f, std::round(0.8f * S()));
    const float rad = std::min(r.w, r.h) / 2;
    fill(r, theme::pillEdge, rad);
    fill(r.x + hair, r.y + hair, r.w - 2 * hair, r.h - 2 * hair, hot ? fillHot : theme::pillFill, rad - hair);
}

Color App::diagColor(tex::Severity s) const {
    return s == tex::Severity::Error ? theme::danger : s == tex::Severity::Warning ? theme::warning : theme::dim;
}

char32_t App::fileGlyph(const std::string& name, bool dir) const {
    if (dir) return mdi::Folder;
    std::string e = fs::path(name).extension().string();
    std::ranges::transform(e, e.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    if (e == ".tex" || e == ".sty" || e == ".cls" || e == ".ltx") return mdi2::FileTex;
    if (e == ".bib") return mdi2::Book;
    if (e == ".pdf") return mdi2::Pdf;
    if (e == ".png" || e == ".jpg" || e == ".jpeg" || e == ".svg" || e == ".gif" || e == ".bmp") return mdi::Image;
    if (e == ".log" || e == ".aux" || e == ".out" || e == ".toc") return mdi::Script;
    return mdi::File;
}

void App::drawFileIcon(float x, float y, const std::string& name, float alpha) {
    std::string e = fs::path(name).extension().string();
    Color c = theme::dim;
    if (e == ".tex") c = Color::rgb(0x56a8f5);
    else if (e == ".bib") c = Color::rgb(0xcf8e6d);
    else if (e == ".pdf") c = Color::rgb(0xe5484d);
    else if (e == ".png" || e == ".jpg" || e == ".jpeg" || e == ".svg") c = Color::rgb(0x6aab73);
    else if (e == ".sty" || e == ".cls") c = Color::rgb(0xc586c0);
    c.a = static_cast<std::uint8_t>(255 * std::clamp(alpha, 0.0f, 1.0f));
    icon(x, y, static_cast<int>(std::round(uiH() * 0.95f)), fileGlyph(name, false), c);
}

// ------------------------------------------------------------------------------------------------ the frame

void App::draw() {
    layout();
    dl_.clear();
    hits_.clear();
    pics_.beginFrame();
    const float W = static_cast<float>(physical(wLog_, scale_)), H = static_cast<float>(physical(hLog_, scale_));
    const float m = L_.margin;

    drawEditorIsland();
    // what the editor drew past its island (partial lines, long lines) is cleared: the strips around the island go back to the frame
    carve({0, 0, W, L_.island.y});
    carve({0, L_.island.y, L_.island.x, H - L_.island.y});
    carve({L_.island.right(), L_.island.y, W - L_.island.right(), H - L_.island.y});
    carve({L_.island.x, L_.island.bottom(), L_.island.w, H - L_.island.bottom()});
    if (L_.side.w > 0) drawSidebar();
    if (L_.pdf.w > 0) drawPdfIsland();
    if (L_.panel.h > 0) drawPanel();
    for (const Rect& r : {L_.island, L_.side, L_.pdf, L_.panel})
        if (r.w > 1 && r.h > 1) carve(r, -L_.radius);   // the four corners of every island
    const float t = std::max(1.0f, std::round(S() * 0.8f));
    for (const Rect& r : {L_.island, L_.side, L_.pdf, L_.panel})
        if (r.w > 8 && r.h > 8) dl_.ring(font_, r.x, r.y, r.w, r.h, theme::pillEdge, L_.radius, t);
    (void)m;
    drawTitleBar();
    drawStatus();
    drawCompletion();
    drawMenu();
    drawDialog();
    if (L_.csd && !win_.maximized() && !win_.fullscreen()) {   // a hairline around the window
        const float h = std::max(1.0f, std::round(S() * 0.5f));
        fill(0, 0, W, h, theme::border); fill(0, H - h, W, h, theme::border);
        fill(0, 0, h, H, theme::border); fill(W - h, 0, h, H, theme::border);
    }
}

// ------------------------------------------------------------------------------------------------ title bar

void App::drawTitleBar() {
    const Rect& t = L_.title;
    const float s = S();
    carve(t);
    auto p = painter();
    const float d = std::round(t.h - 8 * s);
    const float y = t.y + std::round((t.h - d) / 2);
    float x = std::round(8 * s);
    // logo
    const Rect logo{x, y, d, d};
    hits_.add(logo, BLogo);
    pillBox(logo, hits_.hot(BLogo), Color::rgb(0x23252b));
    {
        const float k = std::round(d * 0.5f);
        fill(logo.x + (d - k) / 2, logo.y + (d - k) / 2, k, k, theme::accent, k * 0.3f);
        const float lw = p.width("S");
        p.label(logo.x + (d - lw) / 2, logo.y + (d - k) / 2, k, "S", theme::onAccent);
    }
    x += d + std::round(10 * s);
    // File / View text buttons
    auto textButton = [&](std::string_view name, int id) {
        const float w = uiW(name) + std::round(22 * s);
        const Rect r{x, y, w, d};
        hits_.add(r, id);
        const bool open = menu_.open && menuKind_ == id;
        if (hits_.hot(id) || open) fill(r, Color::rgb(0xffffff, open ? 26 : 16), d / 2);
        p.labelCenter(r.x + w / 2, r.y, r.h, name, hits_.hot(id) || open ? theme::text : theme::dim);
        x += w + std::round(2 * s);
    };
    textButton("File", BMenuFile);
    textButton("View", BMenuView);
    textButton("Insert", BMenuInsert);
    textButton("Tools", BMenuTools);

    // window controls (client-side decorations) and the compile cluster on the right
    float rx = t.right() - std::round(8 * s);
    if (L_.csd) {
        const int isz = std::max(12, static_cast<int>(std::round(uiH() * 0.9f)));
        auto winBtn = [&](int id, char32_t glyph, bool danger) {
            const Rect r{rx - d, y, d, d};
            hits_.add(r, id);
            const bool hot = hits_.hot(id);
            pillBox(r, hot, danger ? theme::danger : Color::rgb(0x23252b));
            iconIn(r, isz, glyph, hot && danger ? Color::rgb(0xffffff) : theme::text);
            rx -= d + std::round(6 * s);
        };
        winBtn(BWinClose, mdi::Close, true);
        winBtn(BWinMax, win_.maximized() ? mdi::Minimize : mdi::Maximize, false);
        winBtn(BWinMin, mdi2::Minus, false);
        rx -= std::round(6 * s);
    }
    // Compile: the accent pill
    {
        const std::string text = compiling_ ? "Compiling" : "Compile";
        const int isz = std::max(12, static_cast<int>(std::round(uiH() * 0.95f)));
        const float w = uiW(text) + isz + std::round(36 * s);
        const Rect r{rx - w, y, w, d};
        hits_.add(r, BCompile);
        const bool hot = hits_.hot(BCompile);
        const Color base = compiling_ ? theme::accentDeep : theme::accent;
        fill(r, hot ? base.mix(Color::rgb(0xffffff), 0.2f) : base, d / 2);
        icon(r.x + std::round(14 * s), r.y + (d - static_cast<float>(isz)) / 2, isz, compiling_ ? mdi::Refresh : mdi::Play, theme::onAccent);
        p.label(r.x + std::round(14 * s) + static_cast<float>(isz) + std::round(8 * s), r.y, r.h, text, theme::onAccent);
        rx = r.x - std::round(8 * s);
    }
    // Auto toggle
    {
        const float w = uiW("Auto") + std::round(40 * s);
        const Rect r{rx - w, y, w, d};
        hits_.add(r, BAuto);
        pillBox(r, hits_.hot(BAuto), Color::rgb(0x23252b));
        const float dd = std::round(8 * s);
        fill(r.x + std::round(13 * s), r.y + (d - dd) / 2, dd, dd, autoCompile_ ? theme::accent : theme::lineNum, dd / 2);
        p.label(r.x + std::round(13 * s) + dd + std::round(8 * s), r.y, r.h, "Auto", autoCompile_ ? theme::text : theme::dim);
        rx = r.x - std::round(10 * s);
    }
    // title in the middle
    std::string title = "Syrax";
    if (Tab* tab = cur(); tab) title = tab->name + (tab->modified() ? " \xE2\x80\xA2" : "");
    if (!root_.empty()) title += "  \xE2\x80\x94  " + fs::path(root_).filename().string();
    const float avail = rx - x - std::round(20 * s);
    const float tw = std::min(uiW(title), avail);
    if (avail > 60 * s) {
        const float tx = std::max(x + std::round(10 * s), (t.w - tw) / 2);
        p.label(tx, t.y, t.h, title, theme::dim, tx + avail);
    }
}

// ------------------------------------------------------------------------------------------------ sidebar

void App::drawSidebar() {
    const Rect& r = L_.side;
    const float s = S();
    auto p = painter();
    fill(r, theme::sideBg);
    const Rect head = L_.sideHead;
    fill(head, theme::sideBg);
    const std::string title = tree_.isOpen() ? tree_.rootName() : "PROJECT";
    float x = head.x + std::round(14 * s);
    x = p.label(x, head.y, head.h, title, theme::text, head.right() - std::round(110 * s));
    // icon buttons on the right
    const int isz = std::max(12, static_cast<int>(std::round(uiH() * 0.95f)));
    const float bs = std::round(head.h - 10 * s);
    float bx = head.right() - std::round(8 * s) - bs;
    if (tree_.isOpen() && sideTab_ == 0) {
        for (const auto& [id, glyph] : {std::pair<int, char32_t>{BSideRefresh, mdi2::Refresh}, {BSideNewFolder, mdi2::FolderPlus}, {BSideNewFile, mdi2::FilePlus}}) {
            const Rect b{bx, head.y + (head.h - bs) / 2, bs, bs};
            hits_.add(b, id);
            ui::iconAction(p, b, glyph, hits_.hot(id), theme::dim);
            bx -= bs + std::round(2 * s);
        }
    }
    {   // Files | Outline | Symbols
        const auto rects = ui::pillTabs(p, head.x + std::round(10 * s), L_.sideTabs.y, L_.sideTabs.h, {"Files", "Outline", "Symbols"}, sideTab_, 14, mx_, my_, theme::text, theme::dim);
        for (std::size_t i = 0; i < rects.size(); ++i) hits_.add(rects[i], BSideTabFiles + static_cast<int>(i));
    }
    fill(L_.sideTabs.x, L_.sideTabs.bottom() - 1, L_.sideTabs.w, 1, Color::rgb(0xffffff, 12));
    if (sideTab_ == 1) { drawOutline(); return; }
    if (sideTab_ == 2) { drawSymbols(); return; }
    if (!tree_.isOpen()) {
        const float bw = std::min(r.w - 2 * std::round(16 * s), std::round(200 * s)), bh = std::round(uiH() + 14 * s);
        const float bx0 = r.x + (r.w - bw) / 2;
        float y = L_.sideList.y + std::round(24 * s);
        p.labelCenter(r.x + r.w / 2, y, uiH(), "No folder open", theme::dim);
        y += uiH() + std::round(16 * s);
        ui::button(p, hits_, dstyle_, {bx0, y, bw, bh}, "Open Folder", BOpenFolder, true, mdi::FolderOpen);
        y += bh + std::round(10 * s);
        ui::button(p, hits_, dstyle_, {bx0, y, bw, bh}, "New from Template", BTemplates, false);
        return;
    }
    // the tree
    ui::TreeView tv;
    tv.rowH = treeRowH();
    tv.chevronSize = static_cast<int>(std::round(9 * s));
    tv.focused = true;
    const auto& rows = tree_.rows();
    const float maxS = std::max(0.0f, static_cast<float>(rows.size()) * tv.rowH + 8 * s - L_.sideList.h);
    treeScroll_ = std::clamp(treeScroll_, 0.0f, maxS);
    Tab* t = cur();
    const std::string curPath = t ? t->path : std::string();
    const std::string sel = tree_.selected();
    tv.draw(p, r, L_.sideList, treeScroll_, static_cast<int>(rows.size()),
            [&](int i) {
                const auto& row = rows[static_cast<std::size_t>(i)];
                ui::TreeRow info;
                info.depth = row.depth; info.branch = row.node->dir; info.expanded = row.node->expanded;
                info.selected = row.node->path.string() == sel;
                info.active = !row.node->dir && row.node->path.string() == curPath;
                info.hover = i == treeHover_;
                return info;
            },
            [&](int i, const ui::TreeRow& info, float y, float xIcon) {
                const auto& row = rows[static_cast<std::size_t>(i)];
                const std::string name = row.node->name;
                const int fs2 = static_cast<int>(std::round(uiH() * 0.95f));
                if (row.node->dir) icon(xIcon, y + (tv.rowH - static_cast<float>(fs2)) / 2, fs2, row.node->expanded ? mdi::FolderOpen : mdi::Folder, Color::rgb(0xc9a56a));
                else drawFileIcon(xIcon, y + (tv.rowH - static_cast<float>(fs2)) / 2, name, 1);
                const Color c = info.active || info.selected ? theme::text : theme::text.mix(theme::dim, 0.35f);
                p.label(xIcon + static_cast<float>(fs2) + std::round(7 * s), y, tv.rowH, name, c, r.right() - std::round(8 * s));
            });
}

void App::drawOutline() {
    const Rect& r = L_.sideList;
    const float s = S();
    auto p = painter();
    TextDocument* d = doc();
    if (outline_.empty()) {
        p.labelCenter(r.x + r.w / 2, r.y, std::min(r.h, 90 * s), d ? "No sections yet" : "Open a LaTeX file", theme::dim);
        if (d) p.labelCenter(r.x + r.w / 2, r.y + std::round(26 * s), std::min(r.h, 90 * s), "Use \\section{...} to add one", theme::lineNum);
        return;
    }
    const float rowH = treeRowH();
    const float maxS = std::max(0.0f, static_cast<float>(outline_.size()) * rowH + 8 * s - r.h);
    outlineScroll_ = std::clamp(outlineScroll_, 0.0f, maxS);
    int active = -1;   // the last entry at or above the cursor
    if (d) for (std::size_t i = 0; i < outline_.size(); ++i) if (outline_[i].line <= d->cursor.line) active = static_cast<int>(i);
    const int isz = static_cast<int>(std::round(uiH() * 0.9f));
    for (std::size_t i = 0; i < outline_.size(); ++i) {
        const float y = r.y + 4 * s + static_cast<float>(i) * rowH - outlineScroll_;
        if (y + rowH < r.y || y > r.bottom()) continue;
        const auto& it = outline_[i];
        const Rect row{r.x + std::round(6 * s), y, r.w - std::round(12 * s), rowH};
        const bool vis = y >= r.y && y + rowH <= r.bottom();
        const int id = BOutlineRow0 + static_cast<int>(i);
        if (vis) hits_.add(row, id);
        const bool figure = it.kind == analysis::OutlineItem::Kind::Figure || it.kind == analysis::OutlineItem::Kind::Table;
        if (static_cast<int>(i) == active) fill(row, theme::sideSel, 6 * s);
        else if (vis && hits_.hot(id)) fill(row, theme::sideHover, 6 * s);
        const float x = row.x + std::round(8 * s) + static_cast<float>(it.level) * std::round(12 * s);
        icon(x, y + (rowH - static_cast<float>(isz)) / 2, isz, figure ? (it.kind == analysis::OutlineItem::Kind::Figure ? mdi::Image : mdi::Doc) : (it.level <= 1 ? mdi::Folder : mdi::Code),
             figure ? Color::rgb(0x6aab73) : (it.level <= 1 ? Color::rgb(0xc9a56a) : theme::dim));
        p.label(x + static_cast<float>(isz) + std::round(6 * s), y, rowH, it.title, static_cast<int>(i) == active ? theme::text : (figure ? theme::dim : theme::text.mix(theme::dim, 0.3f)), row.right() - 6 * s);
    }
    if (maxS > 0) p.scrollbar(ui::scrollThumb(r.right() - 8 * s, 5 * s, r.y, r.h, static_cast<float>(outline_.size()) * rowH, outlineScroll_, maxS, 24 * s));
}

void App::drawSymbols() {
    const Rect& r = L_.sideList;
    const float s = S();
    auto p = painter();
    const auto& groups = analysis::symbolGroups();
    symGroup_ = std::clamp(symGroup_, 0, static_cast<int>(groups.size()) - 1);
    // group chips, wrapping
    float x = r.x + std::round(8 * s), y = r.y + std::round(8 * s);
    const float chipH = std::round(uiH() + 8 * s);
    for (std::size_t i = 0; i < groups.size(); ++i) {
        const float w = uiW(groups[i].name) + std::round(18 * s);
        if (x + w > r.right() - 8 * s && x > r.x + 9 * s) { x = r.x + std::round(8 * s); y += chipH + std::round(4 * s); }
        const Rect c{x, y, w, chipH};
        const int id = BSymGroup0 + static_cast<int>(i);
        hits_.add(c, id);
        const bool on = static_cast<int>(i) == symGroup_;
        if (on) fill(c, theme::accent.alpha(50), chipH / 2);
        else pillBox(c, hits_.hot(id), Color::rgb(0x23252b));
        p.labelCenter(c.x + c.w / 2, c.y, c.h, groups[i].name, on ? theme::accent : theme::dim);
        x += w + std::round(5 * s);
    }
    y += chipH + std::round(10 * s);
    const Rect grid{r.x, y, r.w, r.bottom() - y - std::round(uiH() + 14 * s)};
    const float cell = std::round(40 * s);
    const int cols = std::max(1, static_cast<int>((grid.w - 12 * s) / cell));
    const float gx = r.x + std::round((r.w - static_cast<float>(cols) * cell) / 2);
    const auto& syms = groups[static_cast<std::size_t>(symGroup_)].symbols;
    const int rowsN = (static_cast<int>(syms.size()) + cols - 1) / cols;
    const float maxS = std::max(0.0f, static_cast<float>(rowsN) * cell - grid.h);
    symScroll_ = std::clamp(symScroll_, 0.0f, maxS);
    std::string hint = "Click a symbol to insert it";
    for (std::size_t i = 0; i < syms.size(); ++i) {
        const float cx = gx + static_cast<float>(static_cast<int>(i) % cols) * cell;
        const float cy = grid.y + static_cast<float>(static_cast<int>(i) / cols) * cell - symScroll_;
        if (cy + cell < grid.y || cy > grid.bottom()) continue;
        const Rect c{cx + 2 * s, cy + 2 * s, cell - 4 * s, cell - 4 * s};
        const bool vis = cy >= grid.y && cy + cell <= grid.bottom();
        const int id = BSymbol0 + static_cast<int>(i);
        if (vis) hits_.add(c, id);
        const bool hot = vis && hits_.hot(id);
        pillBox(c, hot, Color::rgb(0x23252b));
        const std::string& g = syms[i].glyph;
        const float gw = uiW(g);
        p.label(c.x + (c.w - gw) / 2, c.y, c.h, g, hot ? theme::text : theme::text.mix(theme::dim, 0.2f));
        if (hot) hint = syms[i].command + (syms[i].note.empty() ? "" : "   (" + syms[i].note + ")");
    }
    fill(r.x, grid.bottom(), r.w, r.bottom() - grid.bottom(), theme::sideBg);
    fill(r.x + 8 * s, grid.bottom(), r.w - 16 * s, 1, Color::rgb(0xffffff, 12));
    p.label(r.x + std::round(12 * s), grid.bottom(), r.bottom() - grid.bottom(), hint, theme::dim, r.right() - 8 * s);
}

// ------------------------------------------------------------------------------------------------ editor island

void App::drawEditorIsland() {
    const Rect& isl = L_.island;
    fill(isl, theme::editorBg);
    Tab* t = cur();
    if (!t) {
        drawTabStrip();
        drawWelcome();
        return;
    }
    if (t->kind == TabKind::Text) drawEditor(*t->doc);
    else drawImageTab(*t);
    drawTabStrip();
    if (promptKind_ != PromptKind::None) drawPrompt();
}

void App::drawTabStrip() {
    const float s = S();
    fill(L_.tabs, theme::stripBg);
    std::vector<ui::Tab> tabs;
    tabs.reserve(bar_.placed.size());
    Tab* c = cur();
    for (ui::Tab t : bar_.placed) {
        const auto* tab = static_cast<const Tab*>(t.key);
        t.active = t.live && tab == c;
        t.hover = t.live && t.index == hoverTab_;
        t.overClose = t.live && hoverClose_ == t.index;
        t.modified = t.live && tab && tab->modified();
        tabs.push_back(std::move(t));
    }
    ui::TabStyle style{.stripBg = theme::stripBg, .activeBg = theme::editorBg};
    style.iconSize = std::round(uiH() * 0.95f);
    style.closeSize = std::max(8, static_cast<int>(std::round(uiH() * 0.62f)));
    auto p = painter();
    ui::drawTabs(p, L_.tabs, tabs, true, style, [this](float x, float y, const std::string& name, float alpha) { drawFileIcon(x, y, name, alpha); },
                 [this](float x, float y, int size, Color col) { icon(x, y, size, mdi::Close, col); });
    (void)s;
}

void App::drawWelcome() {
    const Rect e{L_.island.x, L_.island.y + L_.tabs.h, L_.island.w, L_.island.h - L_.tabs.h};
    const float s = S();
    auto p = painter();
    const float cx = e.x + e.w / 2;
    float y = e.y + std::max(40 * s, e.h * 0.2f);
    const float big = std::round(64 * s);
    fill(cx - big / 2, y, big, big, theme::accent, big * 0.28f);
    const std::string S2 = "S";
    const float tw = dl_.titleText(font_, 0, -1000, S2, theme::onAccent);
    (void)tw;
    dl_.titleText(font_, std::round(cx - font_.titleWidth(S2) / 2), std::round(y + (big - font_.titleLineHeight()) / 2), S2, theme::onAccent);
    y += big + std::round(18 * s);
    dl_.titleText(font_, std::round(cx - font_.titleWidth("Syrax") / 2), y, "Syrax", theme::text);
    y += font_.titleLineHeight() + std::round(4 * s);
    p.labelCenter(cx, y, uiH(), "A LaTeX editor with the Tectonic engine built in", theme::dim);
    y += uiH() + std::round(26 * s);
    const float bw = std::round(220 * s), bh = std::round(uiH() + 16 * s);
    ui::button(p, hits_, dstyle_, {cx - bw / 2, y, bw, bh}, "Open Folder", BOpenFolder, true, mdi::FolderOpen);
    y += bh + std::round(10 * s);
    ui::button(p, hits_, dstyle_, {cx - bw / 2, y, bw, bh}, "New from Template", BTemplates, false);
    y += bh + std::round(10 * s);
    ui::button(p, hits_, dstyle_, {cx - bw / 2, y, bw, bh}, "Open File", BOpenFile, false);
    y += bh + std::round(26 * s);
    static constexpr std::array<std::pair<std::string_view, std::string_view>, 5> keys = {{
        {"Ctrl+Enter", "compile"}, {"Ctrl+S", "save"}, {"Ctrl+B", "show / hide the project"}, {"Ctrl+Alt+J", "jump to the PDF"}, {"F1", "all shortcuts"}}};
    for (const auto& [k, what] : keys) {
        const float kw = uiW(k), ww = uiW(what);
        const float total = kw + std::round(14 * s) + ww;
        float x = cx - total / 2;
        x = p.label(x, y, uiH() + 6 * s, k, theme::accent.mix(theme::text, 0.3f)) + std::round(14 * s);
        p.label(x, y, uiH() + 6 * s, what, theme::dim);
        y += std::round(uiH() + 6 * s);
    }
}

void App::drawImageTab(Tab& t) {
    const Rect e = L_.editor;
    fill(e, theme::editorBg);
    auto p = painter();
    if (!t.pic) { p.labelCenter(e.x + e.w / 2, e.y, e.h, t.error.empty() ? "Cannot show this picture" : t.error, theme::dim); return; }
    const float margin = std::round(24 * S());
    const float aw = e.w - 2 * margin, ah = e.h - 2 * margin;
    float w = static_cast<float>(t.picW), h = static_cast<float>(t.picH);
    const float f = std::min(1.0f, std::min(aw / w, ah / h));
    w = std::round(w * f); h = std::round(h * f);
    if (const auto reg = pics_.region(t.pic)) {
        const float x = std::round(e.x + (e.w - w) / 2), y = std::round(e.y + (e.h - h) / 2);
        fill(x - 1, y - 1, w + 2, h + 2, Color::rgb(0xffffff, 30), 2);
        dl_.image(x, y, w, h, reg->u0, reg->v0, reg->u1, reg->v1);
        p.labelCenter(e.x + e.w / 2, e.bottom() - std::round(30 * S()), uiH(), std::format("{} x {}", t.picW, t.picH), theme::dim);
    }
}

void App::drawEditor(TextDocument& d) {
    const Rect& e = L_.editor;
    if (e.h <= 0) return;
    const float line = lh(), cell = cw(), s = S();
    clampScroll(d);
    const float sy = std::round(d.scrollY), sx = std::round(d.scrollX);
    const bool finding = (promptKind_ == PromptKind::Find || promptKind_ == PromptKind::Replace) && !prompt_.empty() && !prompt_[0].text.empty();
    const std::string needle = finding ? prompt_[0].text : std::string();
    // diagnostics that belong to this file
    const std::string base = fs::path(d.path).filename().string();
    std::vector<const tex::Diagnostic*> mine;
    if (!d.path.empty())
        for (const auto& dg : diags_)
            if (dg.line > 0 && fs::path(dg.file).filename().string() == base) mine.push_back(&dg);

    ui::CodeView view;
    view.area = e;
    view.gutterW = L_.gutterW;
    view.textX = L_.textX;
    view.cell = cell;
    view.lineH = line;
    view.active = focused_ && promptKind_ == PromptKind::None && dialog_ == DialogKind::None;
    if (caretOn_ && view.active) view.caret = caret_.caret(d);
    view.lineBackground = [&](int ln, float y) {
        if (!finding) return;
        const std::string& str = d.buf.line(ln);
        for (const int c : findAll(str, needle, matchCase_)) {
            const float x0 = L_.textX - sx + static_cast<float>(displayCol(str, c, d.tabWidth)) * cell;
            const float x1 = L_.textX - sx + static_cast<float>(displayCol(str, c + static_cast<int>(needle.size()), d.tabWidth)) * cell;
            fill(x0, y + 1, x1 - x0, line - 2, theme::match, 3 * s);
        }
    };
    const bool spellHere = spellOn_ && spell_.available() && (d.lang == nullptr || d.lang->latex);
    view.afterText = [&](int first, int last, float baseX) {   // squiggles under the lines the engine complained about
        if (spellHere)
            for (int ln = std::max(first, 0); ln <= std::min(last, d.buf.lineCount() - 1); ++ln) {
                const std::string& str = d.buf.line(ln);
                if (str.size() > 2000) continue;
                const std::size_t comment = [&] { for (std::size_t i = 0; i < str.size(); ++i) { if (str[i] == '\\') { ++i; continue; } if (str[i] == '%') return i; } return std::string::npos; }();
                for (const auto& m : spell_.check(str)) {
                    if (comment != std::string::npos && static_cast<std::size_t>(m.col) >= comment) continue;
                    const float x0 = baseX + static_cast<float>(displayCol(str, m.col, d.tabWidth)) * cell;
                    const float x1 = baseX + static_cast<float>(displayCol(str, m.col + m.len, d.tabWidth)) * cell;
                    const float y = e.y + static_cast<float>(ln + 1) * line - sy - std::round(3.5f * s);
                    const float step = std::max(2.0f, std::round(2.0f * s)), th = std::max(1.0f, std::round(1.2f * s));
                    int k = 0;
                    for (float x = x0; x < x1; x += step, ++k) fill(x, y + ((k & 1) ? std::round(1.5f * s) : 0.0f), std::min(step, x1 - x), th, Color::rgb(0x6ab0f3));
                }
            }
        for (const auto* dg : mine) {
            const int ln = dg->line - 1;
            if (ln < first || ln > last) continue;
            const std::string& str = d.buf.line(ln);
            const int c0 = static_cast<int>(std::min(str.find_first_not_of(" \t"), str.size()));
            const float x0 = baseX + static_cast<float>(displayCol(str, c0, d.tabWidth)) * cell;
            const float x1 = std::max(x0 + cell, baseX + static_cast<float>(displayCol(str, static_cast<int>(str.size()), d.tabWidth)) * cell);
            const float y = e.y + static_cast<float>(ln + 1) * line - sy - std::round(3.5f * s);
            const float step = std::max(2.0f, std::round(2.0f * s)), th = std::max(1.0f, std::round(1.2f * s));
            int k = 0;
            for (float x = x0; x < x1; x += step, ++k) fill(x, y + ((k & 1) ? std::round(1.5f * s) : 0.0f), std::min(step, x1 - x), th, diagColor(dg->severity));
        }
    };
    view.gutterLine = [&](int ln, float y) {
        for (const auto* dg : mine)
            if (dg->line - 1 == ln) { fill(e.x + std::round(3 * s), y + std::round(3 * s), std::max(2.0f, std::round(3 * s)), line - std::round(6 * s), diagColor(dg->severity), 1.5f * s); break; }
    };
    {
        auto p = painter();
        view.draw(p, d, theme::codeStyle());
        if (L_.minimap.w > 0) mini_.draw(p, d, L_.minimap, line, e.h, maxScroll(d), drag_ == Drag::Minimap, theme::codeStyle());
        const float maxS = maxScroll(d);
        if (maxS > 0) {
            const float w = (drag_ == Drag::Scrollbar ? 10.0f : 7.0f) * s;
            p.scrollbar(ui::scrollThumb(e.right() - w - 4 * s, w, e.y, e.h, maxS + e.h, sy, maxS, 24 * s));
        }
    }
    // the file type of a document the engine cannot compile: say so quietly
    if (d.lang == nullptr && d.buf.lineCount() == 1 && d.buf.line(0).empty() && !d.path.empty()) {
        auto p = painter();
        p.labelCenter(e.x + e.w / 2, e.y, e.h * 0.6f, "Empty file", theme::lineNum);
    }
}

// ------------------------------------------------------------------------------------------------ PDF island

void App::drawPdfIsland() {
    const Rect& r = L_.pdf;
    const float s = S();
    auto p = painter();
    fill(r, theme::pdfBg);
    // header band
    fill(L_.pdfHead, theme::panelHead);
    float x = L_.pdfHead.x + std::round(14 * s);
    const std::string name = pdfPath_.empty() ? std::string("PDF preview") : fs::path(pdfPath_).filename().string();
    const int isz = std::max(12, static_cast<int>(std::round(uiH() * 0.95f)));
    icon(x, L_.pdfHead.y + (L_.pdfHead.h - static_cast<float>(isz)) / 2, isz, mdi2::Pdf, pdfPath_.empty() ? theme::lineNum : Color::rgb(0xe5484d));
    x += static_cast<float>(isz) + std::round(8 * s);
    const float bs = std::round(L_.pdfHead.h - 10 * s);
    float bx = L_.pdfHead.right() - std::round(8 * s) - bs;
    for (const auto& [id, glyph] : {std::pair<int, char32_t>{BPdfHide, mdi::Close}, {BPdfFind, mdi2::Magnify}, {BPdfFit, mdi2::Fit}, {BPdfZoomIn, mdi2::ZoomIn}, {BPdfZoomOut, mdi2::ZoomOut}, {BPdfSync, mdi2::Sync}}) {
        const Rect b{bx, L_.pdfHead.y + (L_.pdfHead.h - bs) / 2, bs, bs};
        hits_.add(b, id);
        ui::iconAction(p, b, glyph, hits_.hot(id), theme::dim);
        bx -= bs + std::round(2 * s);
    }
    std::string pageText;
    if (pages_.isOpen()) pageText = std::format("{} / {}", view_.currentPage() + 1, pages_.count());
    const float pw = pageText.empty() ? 0.0f : uiW(pageText) + std::round(14 * s);
    p.label(x, L_.pdfHead.y, L_.pdfHead.h, name, theme::text, bx - pw - std::round(10 * s));
    if (!pageText.empty()) p.labelRight(bx + bs, L_.pdfHead.y, L_.pdfHead.h, pageText, theme::dim);
    fill(L_.pdfHead.x, L_.pdfHead.bottom() - 1, L_.pdfHead.w, 1, Color::rgb(0xffffff, 12));
    // body
    if (!pages_.isOpen()) {
        fill(L_.pdfBody, theme::pdfBg);
        const float cy = L_.pdfBody.y + L_.pdfBody.h / 2 - uiH();
        const char* line1 = compiling_ ? "Compiling..." : (pdfToolsAvailable() ? "No PDF yet" : "PDF preview needs poppler-utils");
        p.labelCenter(L_.pdfBody.x + L_.pdfBody.w / 2, cy, uiH() + 4 * s, line1, theme::dim);
        if (!compiling_ && pdfToolsAvailable()) p.labelCenter(L_.pdfBody.x + L_.pdfBody.w / 2, cy + uiH() + 6 * s, uiH(), "Press Ctrl+Enter to compile", theme::lineNum);
        return;
    }
    std::vector<PdfView::Mark> all = marks_;
    for (std::size_t i = 0; i < pdfFindHits_.size(); ++i) {
        const auto& h = pdfFindHits_[i];
        all.push_back({h.page, h.x, h.y, h.w, h.h, pdfFindGroup_[i] == pdfFindCur_ ? theme::accent.alpha(150) : theme::accent.alpha(70)});
    }
    view_.draw(p, pages_, pics_, theme::pdfBg, all);
}

// ------------------------------------------------------------------------------------------------ problems and log

void App::drawPanel() {
    const Rect& r = L_.panel;
    const float s = S();
    auto p = painter();
    fill(r, theme::panelBg);
    fill(L_.panelHead, theme::panelHead);
    const int errs = static_cast<int>(std::ranges::count_if(diags_, [](const auto& d) { return d.severity == tex::Severity::Error; }));
    const int warns = static_cast<int>(diags_.size()) - errs;
    std::vector<std::string> labels = {"Problems", "Log", "Search"};
    if (!diags_.empty()) labels[0] = std::format("Problems {}", diags_.size());
    if (!search_.hits.empty()) labels[2] = std::format("Search {}", search_.hits.size());
    const auto rects = ui::pillTabs(p, L_.panelHead.x + std::round(10 * s), L_.panelHead.y, L_.panelHead.h, labels, panelTab_, 22, mx_, my_, theme::text, theme::dim);
    for (std::size_t i = 0; i < rects.size(); ++i) hits_.add(rects[i], i == 0 ? BTabProblems : i == 1 ? BTabLog : BTabSearch);
    const float bs = std::round(L_.panelHead.h - 10 * s);
    const Rect closeB{L_.panelHead.right() - std::round(8 * s) - bs, L_.panelHead.y + (L_.panelHead.h - bs) / 2, bs, bs};
    hits_.add(closeB, BPanelHide);
    ui::iconAction(p, closeB, mdi::Close, hits_.hot(BPanelHide), theme::dim);
    if (!diags_.empty()) {
        float x = rects.empty() ? L_.panelHead.x : rects.back().right() + std::round(14 * s);
        if (x + 260 * s < closeB.x) {
        if (errs) { fill(x, L_.panelHead.y + (L_.panelHead.h - 8 * s) / 2, 8 * s, 8 * s, theme::danger, 4 * s); x = label(x + 14 * s, L_.panelHead, std::format("{} error{}", errs, errs == 1 ? "" : "s"), theme::dim) + std::round(14 * s); }
        if (warns) { fill(x, L_.panelHead.y + (L_.panelHead.h - 8 * s) / 2, 8 * s, 8 * s, theme::warning, 4 * s); label(x + 14 * s, L_.panelHead, std::format("{} warning{}", warns, warns == 1 ? "" : "s"), theme::dim); }
        }
    }
    fill(L_.panelHead.x, L_.panelHead.bottom() - 1, L_.panelHead.w, 1, Color::rgb(0xffffff, 12));
    const Rect body = L_.panelBody;
    if (panelTab_ == 0) {
        const float rowH = std::round(2 * uiH() + 14 * s);
        if (diags_.empty()) {
            p.labelCenter(body.x + body.w / 2, body.y, std::min(body.h, 80 * s), everCompiled_ ? (lastOk_ ? "No problems" : "Nothing to show: see the Log") : "Compile to see problems", theme::dim);
            return;
        }
        const float maxS = std::max(0.0f, static_cast<float>(diags_.size()) * rowH - body.h);
        panelScroll_ = std::clamp(panelScroll_, 0.0f, maxS);
        const int dot = static_cast<int>(std::round(8 * s));
        for (std::size_t i = 0; i < diags_.size(); ++i) {
            const float y = body.y + static_cast<float>(i) * rowH - panelScroll_;
            if (y + rowH < body.y || y > body.bottom()) continue;
            const auto& dg = diags_[i];
            const Rect row{body.x + std::round(6 * s), y + 1, body.w - std::round(12 * s), rowH - 2};
            const bool vis = y >= body.y && y + rowH <= body.bottom();
            if (vis) hits_.add(row, BProblemRow0 + static_cast<int>(i));
            if (vis && (hits_.hot(BProblemRow0 + static_cast<int>(i)) || problemHover_ == static_cast<int>(i))) fill(row, theme::sideHover, 6 * s);
            const float ty = y + std::round(5 * s);
            fill(row.x + std::round(10 * s), ty + (uiH() - static_cast<float>(dot)) / 2, static_cast<float>(dot), static_cast<float>(dot), diagColor(dg.severity), static_cast<float>(dot) / 2);
            const float tx = row.x + std::round(28 * s);
            p.label(tx, ty, uiH(), dg.message, theme::text, row.right() - std::round(10 * s));
            std::string sub = fs::path(dg.file).filename().string();
            if (dg.line > 0) sub += std::format(":{}", dg.line);
            if (!dg.snippet.empty()) sub += "   " + dg.snippet;
            else if (!dg.suggestion.empty()) sub += "   " + dg.suggestion;
            p.label(tx, ty + uiH() + std::round(2 * s), uiH(), sub, theme::dim, row.right() - std::round(10 * s));
        }
        if (maxS > 0) p.scrollbar(ui::scrollThumb(body.right() - 9 * s, 5 * s, body.y, body.h, static_cast<float>(diags_.size()) * rowH, panelScroll_, maxS, 24 * s));
    } else if (panelTab_ == 2) {
        if (search_.hits.empty()) { p.labelCenter(body.x + body.w / 2, body.y, std::min(body.h, 80 * s), searchNeedle_.empty() ? "Search the project with Ctrl+Shift+F" : "No results", theme::dim); return; }
        const float rowH = std::round(uiH() + 10 * s);
        const float maxS = std::max(0.0f, static_cast<float>(search_.hits.size()) * rowH - body.h);
        searchScroll_ = std::clamp(searchScroll_, 0.0f, maxS);
        std::string lastPath;
        for (std::size_t i = 0; i < search_.hits.size(); ++i) {
            const float y = body.y + static_cast<float>(i) * rowH - searchScroll_;
            if (y + rowH < body.y || y > body.bottom()) continue;
            const auto& h = search_.hits[i];
            const Rect row{body.x + std::round(6 * s), y, body.w - std::round(12 * s), rowH};
            const bool vis = y >= body.y && y + rowH <= body.bottom();
            const int id = BSearchRow0 + static_cast<int>(i);
            if (vis) hits_.add(row, id);
            if (vis && hits_.hot(id)) fill(row, theme::sideHover, 6 * s);
            const std::string loc = std::format("{}:{}", h.path, h.line + 1);
            const float w = std::min(uiW(loc), row.w * 0.4f);
            p.label(row.x + std::round(8 * s), y, rowH, loc, theme::accent.mix(theme::text, 0.3f), row.x + std::round(8 * s) + w);
            p.label(row.x + std::round(8 * s) + w + std::round(14 * s), y, rowH, h.text, theme::text.mix(theme::dim, 0.2f), row.right() - 8 * s);
        }
        if (maxS > 0) p.scrollbar(ui::scrollThumb(body.right() - 9 * s, 5 * s, body.y, body.h, static_cast<float>(search_.hits.size()) * rowH, searchScroll_, maxS, 24 * s));
    } else {
        const std::string& src = compiling_ ? compiler_.liveLog() : lastLog_;
        if (logLinesFrom_ != src.size()) {
            logLines_.clear();
            std::size_t pos = 0;
            while (pos < src.size()) {
                std::size_t nl = src.find('\n', pos);
                if (nl == std::string::npos) nl = src.size();
                std::string l = src.substr(pos, nl - pos);
                if (!l.empty() && l.back() == '\r') l.pop_back();
                logLines_.push_back(std::move(l));
                pos = nl + 1;
            }
            logLinesFrom_ = src.size();
        }
        logView_.follow = compiling_;
        logView_.update(static_cast<int>(logLines_.size()), lh(), body.h);
        ui::LogStyle ls{.hover = theme::sideHover, .selection = Color::rgb(0x3a3f4d), .hint = theme::lineNum};
        logView_.draw(p, body, lh(), cw(), static_cast<int>(logLines_.size()),
                      [&](int i) {
                          const std::string& l = logLines_[static_cast<std::size_t>(i)];
                          ui::LogLine ll;
                          ll.text = l;
                          ll.color = l.starts_with("!") || l.starts_with("error") ? theme::danger : (l.find("Warning") != std::string::npos || l.starts_with("warning")) ? theme::warning : theme::dim;
                          return ll;
                      },
                      -1, logSel_.active ? &logSel_ : nullptr, "No output yet", ls);
        const float maxS = ui::LogView::maxScroll(static_cast<int>(logLines_.size()), lh(), body.h);
        if (maxS > 0) p.scrollbar(ui::scrollThumb(body.right() - 9 * s, 5 * s, body.y, body.h, static_cast<float>(logLines_.size()) * lh(), logView_.scroll, maxS, 24 * s));
    }
}

// ------------------------------------------------------------------------------------------------ status bar

void App::drawStatus() {
    const Rect& r = L_.status;
    const float s = S();
    carve(r);
    auto p = painter();
    ui::StatusRow row(p, r, r.w - std::round(16 * s), std::round(18 * s));
    float leftEnd = r.x + std::round(16 * s);
    Tab* t = cur();
    if (t && t->doc) {
        TextDocument& d = *t->doc;
        row.text(d.lang ? d.lang->name : "Plain Text", theme::text.mix(theme::dim, 0.3f));
        row.text(d.buf.crlf() ? "CRLF" : "LF", theme::dim);
        std::string pos = std::format("Ln {}, Col {}", d.cursor.line + 1, displayCol(d.buf.line(d.cursor.line), d.cursor.col, d.tabWidth) + 1);
        if (d.hasSelection()) pos += std::format(" ({} selected)", utf8Length(d.selectedText()));
        row.text(pos, theme::dim);
    } else if (t) {
        row.text(std::format("{} x {}", t->picW, t->picH), theme::dim);
    }
    // the compiler
    const int errs = static_cast<int>(std::ranges::count_if(diags_, [](const auto& d) { return d.severity == tex::Severity::Error; }));
    const int warns = static_cast<int>(diags_.size()) - errs;
    const float dotD = std::round(7 * s);
    if (compiling_) {
        row.textTight("Compiling", theme::accent);
        row.light(dotD, theme::accent, 6 * s, row.gap);
    } else if (everCompiled_) {
        if (warns) { row.textTight(std::to_string(warns), theme::warning); row.light(dotD, theme::warning, 5 * s, 12 * s); }
        if (errs) { row.textTight(std::to_string(errs), theme::danger); row.light(dotD, theme::danger, 5 * s, 12 * s); }
        if (!errs) {
            row.textTight(std::format("Compiled {:.1f}s", static_cast<double>(lastMs_) / 1000.0), theme::dim);
            row.light(dotD, lastOk_ ? theme::ok : theme::warning, 6 * s, row.gap);
        }
    }
    if (autoCompile_) row.text("Auto", theme::accent);
    const float maxX = row.x - std::round(12 * s);
    if (!message_.empty()) label(leftEnd, r, message_, messageError_ ? theme::warning : theme::text, maxX);
    else if (t && !t->path.empty()) label(leftEnd, r, t->path, theme::dim, maxX);
    else label(leftEnd, r, std::format("Syrax {}", SYRAX_VERSION), theme::dim, maxX);
}

// ------------------------------------------------------------------------------------------------ prompt bar

void App::drawPrompt() {
    auto p = painter();
    const float s = S();
    ui::PromptStyle ps{.bg = theme::panelBg, .border = theme::border, .text = theme::text, .dim = theme::dim, .accent = theme::accent, .caret = theme::caret};
    fill(L_.prompt, theme::panelBg);
    fill(L_.prompt.x, L_.prompt.y, L_.prompt.w, 1, Color::rgb(0xffffff, 14));
    const int isz = std::max(12, static_cast<int>(std::round(uiH() * 0.9f)));
    const std::function<float(int)> rightPad = [&](int i) {
        if (promptKind_ == PromptKind::Find || promptKind_ == PromptKind::Replace)
            return i == 0 ? std::round(150 * s) + (uiW("00 matches") * 0) : (promptKind_ == PromptKind::Replace ? std::round(150 * s) : 0.0f);
        return std::round(40 * s) + (promptError_.empty() ? 0.0f : uiW(promptError_) + 12 * s);
    };
    const std::function<void(int, const Rect&)> trailing = [&](int i, const Rect& row) {
        const float bs = std::round(row.h - 10 * s);
        float x = row.right() - std::round(8 * s) - bs;
        auto btn = [&](int id, char32_t glyph, bool on = false) {
            const Rect b{x, row.y + (row.h - bs) / 2, bs, bs};
            hits_.add(b, id);
            ui::iconAction(p, b, glyph, hits_.hot(id) || on, on ? theme::accent : theme::dim);
            x -= bs + std::round(2 * s);
        };
        if (i == 0) btn(BPromptClose, mdi::Close);
        if (promptKind_ == PromptKind::Find || promptKind_ == PromptKind::Replace) {
            if (i == 0) {
                btn(BFindNext, mdi2::ArrowDown);
                btn(BFindPrev, mdi2::Arrow);
                const Rect cb{x, row.y + (row.h - bs) / 2, bs, bs};
                hits_.add(cb, BFindCase);
                if (matchCase_) fill(cb, Color::rgb(0xffc799, 40), 5 * s);
                else if (hits_.hot(BFindCase)) fill(cb, Color::rgb(0xffffff, 18), 5 * s);
                p.labelCenter(cb.x + cb.w / 2, cb.y, cb.h, "Aa", matchCase_ ? theme::accent : theme::dim);
                x -= bs + std::round(2 * s);
                // how many matches
                int n = 0;
                if (TextDocument* d = doc(); d && !prompt_[0].text.empty())
                    for (int l = 0; l < d->buf.lineCount() && n < 9999; ++l) n += static_cast<int>(findAll(d->buf.line(l), prompt_[0].text, matchCase_).size());
                const std::string txt = prompt_[0].text.empty() ? std::string() : (n == 0 ? "No results" : std::format("{} found", n));
                p.labelRight(x, row.y, row.h, txt, n == 0 && !prompt_[0].text.empty() ? theme::warning : theme::dim);
            } else {
                const float w = uiW("Replace All") + std::round(24 * s);
                Rect b{row.right() - std::round(8 * s) - w, row.y + (row.h - bs) / 2, w, bs};
                hits_.add(b, BReplaceAll);
                if (hits_.hot(BReplaceAll)) fill(b, Color::rgb(0xffffff, 18), 5 * s);
                p.labelCenter(b.x + b.w / 2, b.y, b.h, "Replace All", theme::dim);
                const float w2 = uiW("Replace") + std::round(24 * s);
                b = {b.x - w2 - std::round(2 * s), b.y, w2, b.h};
                hits_.add(b, BReplaceOne);
                if (hits_.hot(BReplaceOne)) fill(b, Color::rgb(0xffffff, 18), 5 * s);
                p.labelCenter(b.x + b.w / 2, b.y, b.h, "Replace", theme::dim);
            }
        } else if (i == 0 && !promptError_.empty()) {
            p.labelRight(x, row.y, row.h, promptError_, theme::warning);
        }
    };
    const auto boxes = ui::drawPromptBar(p, L_.prompt, L_.rowH, prompt_, promptActive_, caretOn_, ps, rightPad, trailing);
    (void)boxes;
    (void)isz;
}

}  // namespace syrax
