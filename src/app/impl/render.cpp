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
    mbarLayout();
    dl_.clear();
    hits_.clear();
    bars_.clear();
    spellWait_ = false;
    pics_.beginFrame();
    const float W = static_cast<float>(physical(wLog_, scale_)), H = static_cast<float>(physical(hLog_, scale_));
    const float m = L_.margin;

    if (L_.island.w > 0) drawEditorIsland();
    // what the editor drew past its island (partial lines, long lines) is cleared: the strips around the island go back to the frame
    if (L_.island.w > 0) {
        carve({0, 0, W, L_.island.y});
        carve({0, L_.island.y, L_.island.x, H - L_.island.y});
        carve({L_.island.right(), L_.island.y, W - L_.island.right(), H - L_.island.y});
        carve({L_.island.x, L_.island.bottom(), L_.island.w, H - L_.island.bottom()});
    }
    if (L_.side.w > 0) drawSidebar();
    if (L_.pdf.w > 0) drawPdfIsland();
    if (!editorShown_ && promptKind_ != PromptKind::None) drawPrompt();
    if (L_.panel.h > 0) drawPanel();
    drawActivityBar();
    for (const Rect& r : {L_.island, L_.side, L_.pdf, L_.panel})
        if (r.w > 1 && r.h > 1) carve(r, -L_.radius);   // the four corners of every island
    const float t = std::max(1.0f, std::round(S() * 0.8f));
    for (const Rect& r : {L_.island, L_.side, L_.pdf, L_.panel})
        if (r.w > 8 && r.h > 8) dl_.ring(font_, r.x, r.y, r.w, r.h, theme::pillEdge, L_.radius, t);
    (void)m;
    drawTitleBar();
    drawStatus();
    drawToolbarTip();
    drawCompletion();
    drawUpdateToast();
    drawUpdatePanel();
    drawMenu();
    drawDialog();
    if (L_.csd && !win_.maximized() && !win_.fullscreen()) {   // a hairline around the window
        const float h = std::max(1.0f, std::round(S() * 0.5f));
        fill(0, 0, W, h, theme::border); fill(0, H - h, W, h, theme::border);
        fill(0, 0, h, H, theme::border); fill(W - h, 0, h, H, theme::border);
    }
}

// ------------------------------------------------------------------------------------------------ title bar
// Laid out as in Daemon: the logo pill at the left slides the menu bar out (and pushes the toolbar along, the title steps aside),
// the toolbar is one outlined cluster of round buttons, the compile status sits at the right next to the close pill.

namespace {

float ease(float t) { t = std::clamp(t, 0.0f, 1.0f); return t * t * (3 - 2 * t); }

struct Top { const char* name; int id; };
constexpr std::array<Top, 6> kTops = {{{"File", BMenuFile}, {"Edit", BMenuEdit}, {"View", BMenuView}, {"Insert", BMenuInsert}, {"Tools", BMenuTools}, {"Help", BMenuHelp}}};

}  // namespace

Rect App::closePill() const {
    const float s = S(), d = std::round(L_.title.h - 8 * s);
    return {L_.title.right() - std::round(8 * s) - d, L_.title.y + std::round((L_.title.h - d) / 2), d, d};
}

Rect App::logoPill() const {
    const float s = S(), d = std::round(L_.title.h - 8 * s);
    return {std::round(8 * s), L_.title.y + std::round((L_.title.h - d) / 2), d, d};
}

float App::barShift() const { return ease(mbar_.anim) * (mbar_.w + std::round(6 * S())); }

int App::mbarIndex(int id) const {
    for (std::size_t i = 0; i < kTops.size(); ++i) if (kTops[i].id == id) return static_cast<int>(i);
    return -1;
}

void App::mbarLayout() {
    mbar_.rects.clear();
    const float s = S();
    mbar_.x = std::round(46 * s);
    float x = mbar_.x;
    const float h = std::round(L_.title.h - 8 * s), y = L_.title.y + std::round((L_.title.h - h) / 2);
    for (const auto& t : kTops) {
        const float w = uiW(t.name) + 2 * std::round(12 * s);
        mbar_.rects.push_back({x, y, w, h});
        x += w;
    }
    mbar_.w = x - mbar_.x;
}

void App::mbarToggle() {
    if (mbar_.shown) mbarHide();
    else { mbar_.shown = true; mbar_.lastUse = Clock::now(); }
    dirty_ = true;
}

void App::mbarHide() {
    if (menu_.open && mbar_.active >= 0) menu_.open = false;
    mbar_.shown = false;
    mbar_.active = -1;
    dirty_ = true;
}

void App::mbarOpen(int i) {
    if (i < 0 || i >= static_cast<int>(kTops.size()) || static_cast<std::size_t>(i) >= mbar_.rects.size()) return;
    openMenu(kTops[static_cast<std::size_t>(i)].id, mbar_.rects[static_cast<std::size_t>(i)]);
    mbar_.active = i;
    mbar_.lastUse = Clock::now();
}

// The bar goes away by itself 2.2 s after the pointer leaves it (never while a dropdown is open).
void App::mbarTick(Clock::time_point now) {
    if (!mbar_.shown) return;
    const Rect lg = logoPill();
    const Rect zone{lg.x, L_.title.y, mbar_.x + mbar_.w - lg.x + std::round(6 * S()), L_.title.h};
    if (menu_.open || zone.contains(mx_, my_)) { mbar_.lastUse = now; return; }
    if (now - mbar_.lastUse > std::chrono::milliseconds(2200)) mbarHide();
}

void App::drawMenuBar() {
    if (mbar_.anim < 0.01f) return;
    const float s = S(), a = ease(mbar_.anim);
    const float clipX = mbar_.x + (mbar_.w + 6 * s) * a;   // the text is revealed as the toolbar slides away
    auto p = painter();
    for (std::size_t i = 0; i < mbar_.rects.size(); ++i) {
        const Rect& r = mbar_.rects[i];
        const int id = kTops[i].id;
        if (mbar_.anim > 0.95f) hits_.add(r, id);
        const bool hot = hits_.hot(id), open = menu_.open && mbar_.active == static_cast<int>(i);
        if ((hot || open) && r.right() <= clipX) fill(r, open ? theme::selection : Color::rgb(0xffffff, 24), r.h / 2);
        p.label(r.x + std::round(12 * s), r.y, r.h, kTops[i].name, theme::text.alpha(static_cast<std::uint8_t>(255 * a)), clipX);
    }
}

void App::drawTitleBar() {
    const Rect& t = L_.title;
    const float s = S(), hair = std::max(1.0f, std::round(0.8f * s));
    carve(t);
    auto p = painter();
    auto pill = [&](const Rect& r, bool hot, Color hotFill) {   // the look of Daemon's activity-bar pills
        fill(r, Color::rgb(0xffffff, 34), r.w / 2);
        fill(r.x + hair, r.y + hair, r.w - 2 * hair, r.h - 2 * hair, hot ? hotFill : Color::rgb(0x0d0e11), r.w / 2 - hair);
    };
    // close: a circular pill at the right (the only window button: no minimise / maximise)
    const Rect c = closePill();
    float rightEdge = t.right() - std::round(14 * s);
    if (L_.csd) {
        hits_.add(c, BWinClose);
        const bool hot = hits_.hot(BWinClose);
        pill(c, hot, theme::danger);
        const int ip = std::max(12, static_cast<int>(std::round(uiH() * 0.9f)));
        iconIn(c, ip, mdi::Close, hot ? Color::rgb(0xffffff) : theme::text);
        rightEdge = c.x - std::round(14 * s);
    }
    // logo: a bare accent mark in a round pill; opens the menu bar
    const Rect lg = logoPill();
    hits_.add(lg, BLogo);
    constexpr darksister::PictureCache::Key kLogoKey = 0xD2A60000D2A6ull;
    if (!pics_.has(kLogoKey)) {   // the application icon, drawn once
        const auto argb = appIconPixels(128);
        Image img{128, 128, std::vector<std::uint8_t>(argb.size() * 4)};
        for (std::size_t i = 0; i < argb.size(); ++i) {
            img.rgba[i * 4] = static_cast<std::uint8_t>((argb[i] >> 16) & 255); img.rgba[i * 4 + 1] = static_cast<std::uint8_t>((argb[i] >> 8) & 255);
            img.rgba[i * 4 + 2] = static_cast<std::uint8_t>(argb[i] & 255); img.rgba[i * 4 + 3] = static_cast<std::uint8_t>(argb[i] >> 24);
        }
        pics_.put(kLogoKey, std::move(img));
    }
    if (hits_.hot(BLogo) || mbar_.shown) fill(lg.x - 2 * s, lg.y - 2 * s, lg.w + 4 * s, lg.h + 4 * s, theme::accent.alpha(70), 9 * s);
    if (const auto reg = pics_.region(kLogoKey)) dl_.image(lg.x, lg.y, lg.w, lg.h, reg->u0, reg->v0, reg->u1, reg->v1);
    else pill(lg, false, Color::rgb(0x23252b));

    // the toolbar: the file that is compiled (a dropdown chip), then one cluster of plain icon buttons; both are pushed right while the menu bar is out
    const float ch = std::round(t.h - 8 * s), cy = t.y + std::round((t.h - ch) / 2);
    float x = std::round(46 * s) + barShift();
    {
        std::string name = "No file";
        if (!mainFile_.empty()) name = fs::path(mainFile_).filename().string();
        else if (Tab* tab = cur(); tab && !tab->path.empty()) name = tab->name;
        const float w = std::min(std::round(220 * s), uiW(name) + std::round(56 * s));
        const Rect chip{x, cy, w, ch};
        hits_.add(chip, BToolMain);
        const bool hot = hits_.hot(BToolMain) || (menu_.open && menuKind_ == BToolMain);
        fill(chip, Color::rgb(0xffffff, hot ? 56 : 34), chip.h / 2);
        fill(chip.x + hair, chip.y + hair, chip.w - 2 * hair, chip.h - 2 * hair, hot ? Color::rgb(0x1a1c21) : Color::rgb(0x0d0e11), chip.h / 2 - hair);
        p.label(chip.x + std::round(16 * s), chip.y, chip.h, name, theme::text, chip.right() - std::round(30 * s));
        const int cs = std::max(8, static_cast<int>(std::round(uiH() * 0.6f)));
        icon(chip.right() - static_cast<float>(cs) - std::round(12 * s), chip.y + (chip.h - static_cast<float>(cs)) / 2, cs, mdi::ChevronDown, theme::dim);
        x += w + std::round(14 * s);
    }
    const float bw = std::round(ch * 1.08f), div = std::round(9 * s), pad = std::round(2 * s);
    const Rect cl{x, cy, pad * 2 + bw * 4 + div * 2, ch};
    pill(cl, false, Color::rgb(0x0d0e11));
    struct Btn { int id; char32_t glyph; bool enabled; bool on; const char* tip; const char* keys; };
    const Btn btns[] = {
        {BToolCompile, mdi::Play, !compiling_, false, compiling_ ? "Compiling..." : "Compile", "Ctrl+Enter"},
        {BToolStop, mdi::Stop, compiling_, false, "Stop", ""},
        {BToolSync, 0xF01A4, pages_.isOpen() && doc() != nullptr, false, "Jump to the PDF", "Ctrl+Alt+J"},
        {BToolAuto, 0xF140B, true, autoCompile_, autoCompile_ ? "Auto compile: on" : "Auto compile: off", ""},
    };
    float bx = cl.x + pad;
    const int ip = std::max(14, static_cast<int>(std::round(cl.h * 0.6f)));
    int tipIdx = -1;
    for (std::size_t i = 0; i < std::size(btns); ++i) {
        const Btn& b = btns[i];
        const Rect r{bx, cy, bw, ch};
        hits_.add(r, b.id);
        const bool hot = hits_.hot(b.id) && b.enabled;
        const float d = std::round(r.h - 6 * s);
        if (hot) fill(r.x + (r.w - d) / 2, r.y + 3 * s, d, d, Color::rgb(0xffffff, 30), d / 2);
        else if (b.on) fill(r.x + (r.w - d) / 2, r.y + 3 * s, d, d, theme::accent.alpha(40), d / 2);
        Color glyph = b.enabled ? Color::rgb(0xffffff) : Color::rgb(0xffffff, 80);
        if (b.id == BToolStop && compiling_) glyph = theme::danger;
        if (b.id == BToolCompile && compiling_) glyph = theme::accent;
        if (b.id == BToolAuto) glyph = b.on ? theme::accent : Color::rgb(0xffffff, 190);
        iconIn(r, ip, b.glyph, glyph);
        if (hits_.hot(b.id)) tipIdx = static_cast<int>(i);
        bx += bw;
        if (i == 1 || i == 2) { fill(bx + std::round(4 * s), cl.y + std::round(8 * s), hair, cl.h - std::round(16 * s), Color::rgb(0xffffff, 30)); bx += div; }
    }
    if (tipIdx >= 0 && toolTipShown_ && !menu_.open && dialog_ == DialogKind::None) tip_ = std::string(btns[tipIdx].tip) + "\n" + btns[tipIdx].keys;
    else tip_.clear();
    const float toolEnd = cl.right();

    // the compile status at the right: text and, while it runs, a slim moving bar
    float statusLeft = rightEdge;
    {
        std::string text;
        Color col = theme::dim;
        const int errs = static_cast<int>(std::ranges::count_if(diags_, [](const auto& d) { return d.severity == tex::Severity::Error; }));
        if (compiling_) { text = "Compiling"; col = theme::text; }
        else if (everCompiled_) {
            if (errs) { text = std::format("{} error{}", errs, errs == 1 ? "" : "s"); col = theme::danger; }
            else if (!lastOk_) { text = "Compile failed"; col = theme::danger; }
            else text = std::format("Compiled in {:.1f}s", static_cast<double>(lastMs_) / 1000.0);
        }
        if (!text.empty()) {
            statusLeft = p.labelRight(rightEdge, t.y, t.h, text, col) - std::round(12 * s);
            if (compiling_) {
                const float bw2 = std::round(96 * s), bh = std::max(3.0f, std::round(4 * s)), by = t.y + (t.h - bh) / 2;
                fill(statusLeft - bw2, by, bw2, bh, theme::border, bh / 2);
                const double tt = std::chrono::duration<double>(Clock::now().time_since_epoch()).count();
                const float seg = bw2 * 0.35f, pos = static_cast<float>(std::fmod(tt * 0.9, 1.0)) * (bw2 + seg) - seg;
                const float x0 = std::max(0.0f, pos), x1 = std::min(bw2, pos + seg);
                if (x1 > x0) fill(statusLeft - bw2 + x0, by, x1 - x0, bh, theme::accent, bh / 2);
                statusLeft -= bw2 + std::round(12 * s);
            }
        }
    }
    drawMenuBar();
    // the title, only while the menu bar is away
    std::string title = "Syrax";
    if (Tab* tab = cur(); tab) title = tab->name + (tab->modified() ? " \xE2\x80\xA2" : "");
    if (!root_.empty()) title += "  \xE2\x80\x94  " + fs::path(root_).filename().string();
    const float maxX = statusLeft - std::round(12 * s);
    const float tw = std::min(uiW(title), maxX - toolEnd - std::round(24 * s));
    if (mbar_.anim < 0.01f && tw > 40 * s) p.label(std::max(toolEnd + std::round(12 * s), (t.w - tw) / 2), t.y, t.h, title, theme::dim, maxX);
}

void App::drawToolbarTip() {
    if (tip_.empty()) return;
    const auto nl = tip_.find('\n');
    auto p = painter();
    const std::string name = tip_.substr(0, nl), keys = nl == std::string::npos ? std::string() : tip_.substr(nl + 1);
    const Rect r = hits_.rect(toolHover_ >= 0 ? toolHover_ : BToolCompile);
    ui::tooltip(p, r.x, r.bottom() + 8 * S(), static_cast<float>(physical(wLog_, scale_)), name, keys);
}

// ------------------------------------------------------------------------------------------------ sidebar

// The activity bar at the right edge, as in Daemon: round icon buttons in outlined pills, the active view tinted with the accent.
void App::drawActivityBar() {
    const Rect& a = L_.activity;
    if (a.w <= 0) return;
    const float s = S();
    const float cell = std::round(a.w - 20 * s), pad = std::round(3.5f * s), gap = std::round(2 * s);
    const int ip = std::max(15, static_cast<int>(std::round(cell * 0.64f)));
    auto p = painter();
    struct Item { int id; char32_t glyph; bool active; };
    const bool sideOn = sidebar_;
    const std::array<std::vector<Item>, 2> groups = {{
        {{BActFiles, 0xF13D2, sideOn && sideView_ == 0}, {BActSearch, 0xF0349, sideOn && sideView_ == 1}, {BActGit, 0xF062C, sideOn && sideView_ == 2}, {BActRef, 0xF02D7, sideOn && sideView_ == 3}},
        {{BActBuild, 0xF1728, panelShown_ && panelTab_ == 1}, {BActProblems, 0xF002A, panelShown_ && panelTab_ == 0}, {BActPdf, 0xF0226, pdfShown_}, {BActEditor, 0xF0174, editorShown_}},
    }};
    float y = a.y + std::round(6 * s);
    const float w = cell + 2 * pad, x = a.x + (a.w - w) / 2;
    const bool hasErr = !compileDiags_.empty() || !lintDiags_.empty();
    for (const auto& g : groups) {
        const float h = static_cast<float>(g.size()) * cell + static_cast<float>(g.size() - 1) * gap + 2 * pad + 2 * std::round(7 * s);
        ui::pill(p, {x, y, w, h});
        float iy = y + pad + std::round(7 * s);
        for (const Item& it : g) {
            const Rect r{x + pad, iy, cell, cell};
            const bool hot = r.contains(mx_, my_);
            if (hot && !it.active) fill(r, Color::rgb(0xffffff, 26), r.w / 2);
            const Color col = it.active ? theme::accent.mix(Color::rgb(0xffffff), 0.14f) : Color::rgb(0xffffff);
            ui::centeredGlyph(p, r, ip, it.glyph, col);
            if (it.id == BActProblems && hasErr) ui::dot(p, r.x + r.w * 0.66f, r.y + r.h * 0.2f, std::round(7 * s), theme::danger);
            hits_.add(r, it.id);
            iy += cell + gap;
        }
        y += h + std::round(10 * s);
    }
}

void App::drawSidebar() {
    const Rect& r = L_.side;
    const float s = S();
    auto p = painter();
    fill(r, theme::sideBg);
    const Rect head = L_.sideHead;
    fill(head, theme::sideBg);
    if (sideView_ == 3) {   // Reference: LaTeX help and symbols
        p.label(head.x + std::round(14 * s), head.y, head.h, "REFERENCE", theme::dim, head.right() - std::round(40 * s));
        fill(head.x, head.bottom() - 1, head.w, 1, Color::rgb(0xffffff, 12));
        const auto rects = ui::pillTabs(p, head.x + std::round(10 * s), L_.sideTabs.y, L_.sideTabs.h, {"LaTeX Help", "Symbols"}, refTab_, 14, mx_, my_, theme::text, theme::dim);
        for (std::size_t i = 0; i < rects.size(); ++i) hits_.add(rects[i], BRefTabHelp + static_cast<int>(i));
        fill(L_.sideTabs.x, L_.sideTabs.bottom() - 1, L_.sideTabs.w, 1, Color::rgb(0xffffff, 12));
        if (refTab_ == 0) drawHelp(); else drawSymbols();
        return;
    }
    if (sideView_ == 1 || sideView_ == 2) {   // Search / Git: the header names the view; no pill row
        fill(head, theme::sideBg);
        p.label(head.x + std::round(14 * s), head.y, head.h, sideView_ == 1 ? "SEARCH" : "SOURCE CONTROL", theme::dim, head.right() - std::round(40 * s));
        if (sideView_ == 2 && !gitBranch_.empty()) {
            float cx = head.right() - std::round(12 * s) - uiW(gitBranch_) - std::round(24 * s);
            ui::tintChip(p, cx, head.y, head.h, gitBranch_, Color::rgb(0x73c990));
        }
        fill(head.x, head.bottom() - 1, head.w, 1, Color::rgb(0xffffff, 12));
        if (sideView_ == 1) drawSearchView(); else drawGitView();
        return;
    }
    const std::string title = tree_.isOpen() ? tree_.rootName() : "PROJECT";
    float x = head.x + std::round(14 * s);
    x = p.label(x, head.y, head.h, title, theme::text, head.right() - std::round(110 * s));
    // icon buttons on the right
    const int isz = std::max(12, static_cast<int>(std::round(uiH() * 0.95f)));
    const float bs = std::round(head.h - 10 * s);
    float bx = head.right() - std::round(8 * s) - bs;
    if (tree_.isOpen()) {
        for (const auto& [id, glyph] : {std::pair<int, char32_t>{BSideRefresh, mdi2::Refresh}, {BSideNewFolder, mdi2::FolderPlus}, {BSideNewFile, mdi2::FilePlus}}) {
            const Rect b{bx, head.y + (head.h - bs) / 2, bs, bs};
            hits_.add(b, id);
            ui::iconAction(p, b, glyph, hits_.hot(id), theme::dim);
            bx -= bs + std::round(2 * s);
        }
    }
    if (L_.outline.h > 0) drawOutline();
    if (!tree_.isOpen()) {
        const float bw = std::min(r.w - 2 * std::round(16 * s), std::round(200 * s)), bh = std::round(uiH() + 14 * s);
        const float bx0 = r.x + (r.w - bw) / 2;
        float y = L_.sideList.y + std::round(24 * s);
        p.labelCenter(r.x + r.w / 2, y, uiH(), "No project open", theme::dim);
        y += uiH() + std::round(16 * s);
        ui::button(p, hits_, dstyle_, {bx0, y, bw, bh}, "Open Project", BOpenFolder, true, mdi::FolderOpen);
        y += bh + std::round(10 * s);
        ui::button(p, hits_, dstyle_, {bx0, y, bw, bh}, "New Project", BTemplates, false);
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
    {
        const float contentH = static_cast<float>(rows.size()) * tv.rowH, listH = L_.sideList.h;
        if (contentH > listH) regBar(r.right() - 9 * s, 5 * s, L_.sideList.y, listH, contentH + listH * 0.5f, std::max(1.0f, contentH - listH * 0.5f), &treeScroll_, 24 * s);
    }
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
                Color c = info.active || info.selected ? theme::text : theme::text.mix(theme::dim, 0.35f);
                if (gitRoot_) {   // as in Daemon: names take the colour of their git status, folders with changes are tinted
                    const std::string abs = row.node->path.string();
                    if (const auto g = gitFiles_.find(abs); g != gitFiles_.end()) {
                        const git::Entry& ge = g->second;
                        c = gitLetterColor(ge.x == '?' ? 'U' : ge.conflicted() ? '!' : (ge.y != ' ' ? ge.y : ge.x)).mix(theme::text, 0.45f);
                    } else if (row.node->dir && gitDirs_.contains(abs)) c = Color::rgb(0xe5c07b).mix(theme::text, 0.55f);
                }
                p.label(xIcon + static_cast<float>(fs2) + std::round(7 * s), y, tv.rowH, name, c, r.right() - std::round(8 * s));
            });
}

void App::drawOutline() {
    const Rect& o = L_.outline;
    const float s = S();
    auto p = painter();
    fill(o, theme::sideBg);
    fill(o.x + 10 * s, o.y, o.w - 20 * s, std::max(1.0f, std::round(0.8f * s)), theme::border);
    const Rect& hd = L_.outlineHead;
    hits_.add(hd, BOutlineHead);
    const int cs = std::max(8, static_cast<int>(std::round(uiH() * 0.6f)));
    icon(hd.x + 14 * s, hd.y + (hd.h - static_cast<float>(cs)) / 2, cs, outlineOpen_ ? mdi::ChevronDown : mdi::ChevronRight, theme::dim);
    p.label(hd.x + 14 * s + static_cast<float>(cs) + 8 * s, hd.y, hd.h, "OUTLINE", theme::dim, hd.right() - 12 * s);
    p.labelRight(hd.right() - 14 * s, hd.y, hd.h, std::to_string(outline_.size()), theme::lineNum);
    if (!outlineOpen_ || L_.outlineList.h <= 0) return;
    const Rect& r = L_.outlineList;
    TextDocument* d = doc();
    if (outline_.empty()) {
        p.label(r.x + std::round(20 * s), r.y + 6 * s, uiH() + 6 * s, d ? "No sections yet - use \\section{...}" : "Open a LaTeX file", theme::lineNum, r.right() - 8 * s);
        return;
    }
    const float rowH = std::round(uiH() + 9 * s);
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
    regBar(r.right() - 8 * s, 5 * s, r.y, r.h, static_cast<float>(outline_.size()) * rowH, maxS, &outlineScroll_, 24 * s);
}

// The LaTeX reference: a search field over the grouped entries; a click inserts the code at the cursor.
void App::drawHelp() {
    const Rect& r = L_.sideList;
    const float s = S();
    auto p = painter();
    const auto& all = help::entries();
    if (helpFor_ != helpQuery_.text) { helpFor_ = helpQuery_.text; helpResults_ = help::search(helpQuery_.text); helpScroll_ = 0; }
    const float fh = std::round(uiH() + 12 * s), top = std::round(6 * s) + fh + std::round(8 * s);
    const float footH = std::round(uiH() + 14 * s);
    const Rect list{r.x, r.y + top, r.w, std::max(0.0f, r.h - top - footH)};
    const float rowH = std::round(uiH() * 2 + 14 * s), headH = std::round(uiH() + 12 * s);
    struct Row { int entry; std::string header; };
    std::vector<Row> rows;
    const bool grouped = helpQuery_.text.empty();
    std::string cat;
    for (const int i : helpResults_) {
        const auto& e = all[static_cast<std::size_t>(i)];
        if (grouped && e.category != cat) { cat = e.category; rows.push_back({-1, cat}); }
        rows.push_back({i, {}});
    }
    float total = 0;
    for (const auto& rw : rows) total += rw.entry < 0 ? headH : rowH;
    helpMax_ = std::max(0.0f, total - list.h + 6 * s);
    helpScroll_ = std::clamp(helpScroll_, 0.0f, helpMax_);
    std::string hint = rows.empty() ? "No matches - try another word" : "Click an entry to insert it at the cursor";
    float y = list.y - std::round(helpScroll_);
    for (const auto& rw : rows) {
        const float h = rw.entry < 0 ? headH : rowH;
        if (y + h >= list.y && y <= list.bottom()) {
            if (rw.entry < 0) {
                if (y >= list.y - 1) p.label(r.x + std::round(14 * s), y, h, rw.header, theme::lineNum);
            } else {
                const auto& e = all[static_cast<std::size_t>(rw.entry)];
                const Rect row{r.x + std::round(6 * s), y, r.w - std::round(12 * s), h - std::round(2 * s)};
                const bool vis = y >= list.y && y + h <= list.bottom() + 1;
                const int id = BHelpRow0 + rw.entry;
                if (vis) hits_.add(row, id);
                const bool hot = vis && hits_.hot(id);
                if (hot) { fill(row, theme::sideHover, 7 * s); std::string c = e.code; hint = e.code; }
                if (vis) {
                p.label(row.x + std::round(10 * s), y + std::round(5 * s), uiH(), e.title, hot ? theme::text : theme::text.mix(theme::dim, 0.2f), row.right() - 8 * s);
                p.label(row.x + std::round(10 * s), y + std::round(7 * s) + uiH(), uiH(), e.description, theme::lineNum, row.right() - 8 * s);
                if (!grouped) p.labelRight(row.right() - 8 * s, y + std::round(5 * s), uiH(), e.category, theme::lineNum);
                }
            }
        }
        y += h;
    }
    if (helpMax_ > 0) p.scrollbar(ui::scrollThumb(r.right() - 9 * s, 5 * s, list.y, list.h, total, helpScroll_, helpMax_, 24 * s));
    regBar(r.right() - 9 * s, 5 * s, list.y, list.h, total, helpMax_, &helpScroll_, 24 * s);
    // the search field and the code of the entry under the pointer cover what scrolls beneath them
    fill(r.x, r.y, r.w, top, theme::sideBg);
    const Rect field{r.x + 10 * s, r.y + std::round(6 * s), r.w - 20 * s, fh};
    hits_.add(field, BHelpField);
    drawField(field, helpQuery_, keyFocus() == Focus::Help, "Search LaTeX: bold, table, figure, \\frac ...", 10 * s);
    fill(r.x, list.bottom(), r.w, footH, theme::sideBg);
    fill(r.x + 8 * s, list.bottom(), r.w - 16 * s, 1, Color::rgb(0xffffff, 12));
    for (std::size_t k = 0; (k = hint.find("\xC2\xB6", k)) != std::string::npos;) hint.replace(k, 2, " \xE2\x8F\x8E ");   // ¶ shown as a return mark
    for (std::size_t k = 0; (k = hint.find("\xE2\x80\xB8", k)) != std::string::npos;) hint.replace(k, 3, "");
    p.label(r.x + std::round(12 * s), list.bottom(), footH, hint, theme::dim, r.right() - 8 * s);
}

bool App::helpKey(const KeyEvent& k) {
    if (k.key == Key::Escape) { setFocus(Focus::Editor); return true; }
    if (k.key == Key::Enter) { if (!helpResults_.empty()) insertHelp(helpResults_.front()); return true; }
    if (k.key >= Key::F1) return false;
    if (k.ctrl && !LineEdit::wants(k)) return false;
    return helpQuery_.key(k, [this] { return win_.clipboard(); }, [this](const std::string& c) { win_.setClipboard(c); });
}

void App::insertHelp(int entry) {
    const auto& all = help::entries();
    if (entry < 0 || entry >= static_cast<int>(all.size()) || !doc()) { setMessage("Open a LaTeX file to insert code", false, 2); return; }
    insertSnippet(help::insertion(all[static_cast<std::size_t>(entry)]));
    setFocus(Focus::Editor);   // the cursor is in the new code: typing fills it in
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
        if (promptKind_ != PromptKind::None) drawPrompt();   // New File / Rename work with no tab open too
        return;
    }
    if (t->kind == TabKind::Text) drawEditor(*t->doc);
    else drawImageTab(*t);
    drawTabStrip();
    if (promptKind_ != PromptKind::None) drawPrompt();
}

void App::drawTabStrip() {
    const float s = S();
    fill({L_.tabs.x, L_.tabs.y, L_.tabs.w + L_.tabsEnd.w, L_.tabs.h}, theme::stripBg);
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
    // at the end of the strip, as on the PDF: close the editor and give the PDF its room
    fill(L_.tabsEnd, theme::stripBg);
    if (pdfShown_) {
        const float bs = std::round(L_.tabsEnd.h - 16 * s);
        const Rect b{L_.tabsEnd.x + (L_.tabsEnd.w - bs) / 2, L_.tabsEnd.y + (L_.tabsEnd.h - bs) / 2, bs, bs};
        hits_.add(b, BEditorHide);
        ui::iconAction(p, b, mdi::Close, hits_.hot(BEditorHide), theme::dim);
    }
}

void App::drawWelcome() {
    const Rect e{L_.island.x, L_.island.y + L_.tabs.h, L_.island.w, L_.island.h - L_.tabs.h};
    const float s = S();
    auto p = painter();
    const float cx = e.x + e.w / 2;
    // with no project open, the ones used before are listed here
    welcomeShown_.clear();
    if (root_.empty()) {
        std::error_code ec;
        for (const auto& path : recentProjects_)
            if (fs::is_directory(path, ec)) welcomeShown_.push_back(path);
    }
    const bool recents = !welcomeShown_.empty();
    float y = e.y + (recents ? std::max(20 * s, e.h * 0.06f) : std::max(40 * s, e.h * 0.2f));
    const float big = std::round(64 * s);
    fill(cx - big / 2, y, big, big, theme::accent, big * 0.28f);
    const std::string S2 = "S";
    dl_.titleText(font_, std::round(cx - font_.titleWidth(S2) / 2), std::round(y + (big - font_.titleLineHeight()) / 2), S2, theme::onAccent);
    y += big + std::round(18 * s);
    dl_.titleText(font_, std::round(cx - font_.titleWidth("Syrax") / 2), y, "Syrax", theme::text);
    y += font_.titleLineHeight() + std::round(4 * s);
    p.labelCenter(cx, y, uiH(), "A LaTeX editor with the Tectonic engine built in", theme::dim);
    y += uiH() + std::round(26 * s);
    // one column of buttons, or two when the list needs the height
    const float gap = std::round(10 * s), bh = std::round(uiH() + 16 * s);
    const float bw = std::min(std::round(recents ? 200 * s : 220 * s), std::floor((e.w - 3 * gap) / (recents ? 2 : 1)));
    const std::array<std::pair<const char*, int>, 4> buttons = {{{"Open Project", BOpenFolder}, {"New Project", BTemplates}, {"Open File", BOpenFile}, {"New Window", BNewWindow}}};
    for (std::size_t i = 0; i < buttons.size(); ++i) {
        const float bx = !recents ? cx - bw / 2 : i % 2 == 0 ? cx - gap / 2 - bw : cx + gap / 2;
        ui::button(p, hits_, dstyle_, {bx, y, bw, bh}, buttons[i].first, buttons[i].second, i == 0, i == 0 ? mdi::FolderOpen : 0);
        if (!recents || i % 2 == 1) y += bh + gap;
    }
    y += std::round(16 * s);
    const float hintH = std::round(uiH() + 6 * s);
    if (recents) {
        const float lw = std::min(std::round(420 * s), e.w - 24 * s), lx = std::round(cx - lw / 2);
        const float headH = std::round(uiH() + 12 * s), rowH = std::round(54 * s);
        p.label(lx + 12 * s, y, headH, "Recent Projects", theme::dim);
        const std::string all = "Show all";
        const Rect link{lx + lw - uiW(all) - 24 * s, y, uiW(all) + 24 * s, headH};
        hits_.add(link, BAllProjects);
        p.label(link.x + 12 * s, y, headH, all, hits_.hot(BAllProjects) ? theme::accent : theme::accent.mix(theme::text, 0.3f));
        y += headH + std::round(4 * s);
        // as many as fit, five at most; the dialog behind "Show all" has the rest
        const auto room = static_cast<std::size_t>(std::max(0.0f, std::floor((e.bottom() - y - hintH - 16 * s) / rowH)));
        welcomeShown_.resize(std::min({welcomeShown_.size(), room, std::size_t{5}}));
        for (std::size_t i = 0; i < welcomeShown_.size(); ++i, y += rowH)
            drawRecentRow({lx, y, lw, rowH - 4 * s}, welcomeShown_[i], true, BWelcomeRecent0 + static_cast<int>(i), BWelcomeRecentDel0 + static_cast<int>(i), true);
        y += std::round(8 * s);
    }
    static constexpr std::array<std::pair<std::string_view, std::string_view>, 5> keys = {{
        {"Ctrl+Enter", "compile"}, {"Ctrl+S", "save"}, {"Ctrl+Shift+B", "show / hide the project"}, {"Ctrl+Alt+J", "jump to the PDF"}, {"F1", "all shortcuts"}}};
    for (const auto& [k, what] : std::span(keys).subspan(recents ? keys.size() - 1 : 0)) {
        const float kw = uiW(k), ww = uiW(what);
        const float total = kw + std::round(14 * s) + ww;
        float x = cx - total / 2;
        x = p.label(x, y, hintH, k, theme::accent.mix(theme::text, 0.3f)) + std::round(14 * s);
        p.label(x, y, hintH, what, theme::dim);
        y += hintH;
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
    view.active = focused_ && keyFocus() == Focus::Editor && dialog_ == DialogKind::None;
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
                std::vector<SpellChecker::Miss> misses;
                if (!spell_.lookup(str, misses)) spellWait_ = true;   // never waits: a line that is not checked yet is drawn plain and redrawn when the answer arrives
                for (const auto& m : misses) {
                    if (comment != std::string::npos && static_cast<std::size_t>(m.col) >= comment) continue;
                    const float x0 = baseX + static_cast<float>(displayCol(str, m.col, d.tabWidth)) * cell;
                    const float x1 = baseX + static_cast<float>(displayCol(str, m.col + m.len, d.tabWidth)) * cell;
                    const float y = e.y + static_cast<float>(ln + 1) * line - sy - std::round(3.5f * s);
                    const float step = std::max(2.0f, std::round(2.0f * s)), th = std::max(1.0f, std::round(1.2f * s));
                    int k = 0;
                    for (float x = x0; x < x1; x += step, ++k) fill(x, y + ((k & 1) ? std::round(1.5f * s) : 0.0f), std::min(step, x1 - x), th, Color::rgb(0x6ab0f3));
                }
            }
        if (const auto* marks = grammarMarks(d))   // grammar and style: green, and only while the line is still as it was checked
            for (const auto& m : *marks) {
                if (m.line < first || m.line > last || m.line >= d.buf.lineCount() || d.buf.line(m.line) != m.text) continue;
                const float x0 = baseX + static_cast<float>(displayCol(m.text, m.col, d.tabWidth)) * cell;
                const float x1 = std::max(x0 + cell, baseX + static_cast<float>(displayCol(m.text, m.end, d.tabWidth)) * cell);
                const float y = e.y + static_cast<float>(m.line + 1) * line - sy - std::round(3.5f * s);
                const float step = std::max(2.0f, std::round(2.0f * s)), th = std::max(1.0f, std::round(1.2f * s));
                int k = 0;
                for (float x = x0; x < x1; x += step, ++k) fill(x, y + ((k & 1) ? std::round(1.5f * s) : 0.0f), std::min(step, x1 - x), th, theme::ok);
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
    const GitDoc* gd = nullptr;
    if (auto it = gitDocs_.find(&d); it != gitDocs_.end() && it->second.headKnown) gd = &it->second;
    view.gutterLine = [&](int ln, float y) {
        if (gd) {   // changed lines against HEAD: a green bar for added, amber for modified, a red tick where lines were removed
            const float bx = L_.textX - std::round(7 * s), bw = std::max(2.0f, std::round(2.5f * s));
            if (ln >= 0 && ln < static_cast<int>(gd->kinds.size()) && gd->kinds[static_cast<std::size_t>(ln)])
                fill(bx, y, bw, line, gd->kinds[static_cast<std::size_t>(ln)] == 1 ? Color::rgb(0x73c990) : Color::rgb(0xe5c07b));
            if (std::ranges::find(gd->deletedAt, ln) != gd->deletedAt.end()) fill(bx - std::round(1 * s), y - std::round(1 * s), bw + std::round(3 * s), std::max(2.0f, std::round(2 * s)), Color::rgb(0xe06c75));
        }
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
        if (const float maxX = maxScrollX(d); maxX > 0) {   // long lines: a bar under the text
            const float x0 = L_.textX, len = (L_.minimap.w > 0 ? L_.minimap.x - 4 * s : e.right() - 16 * s) - x0, h = 7 * s, y = e.bottom() - h - 3 * s;
            p.scrollbar(ui::scrollThumbH(y, h, x0, len, maxX + L_.textW, d.scrollX, maxX, 24 * s));
            regBarH(y, h, x0, len, maxX + L_.textW, maxX, &d.scrollX, 24 * s);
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
    for (const auto& [id, glyph] : {std::pair<int, char32_t>{BPdfHide, mdi::Close}, {BPdfWide, editorShown_ ? char32_t{0xF084E} : char32_t{0xF084C}}, {BPdfFind, mdi2::Magnify}, {BPdfFit, mdi2::Fit}, {BPdfZoomIn, mdi2::ZoomIn}, {BPdfZoomOut, mdi2::ZoomOut}, {BPdfSync, mdi2::Sync}}) {
        const Rect b{bx, L_.pdfHead.y + (L_.pdfHead.h - bs) / 2, bs, bs};
        hits_.add(b, id);
        ui::iconAction(p, b, glyph, hits_.hot(id), theme::dim);
        bx -= bs + std::round(2 * s);
    }
    std::string pageText;
    if (pages_.isOpen()) pageText = std::format("{} / {}", view_.currentPage() + 1, pages_.count());
    const float pw = pageText.empty() ? 0.0f : uiW(pageText) + std::round(14 * s);
    p.label(x, L_.pdfHead.y, L_.pdfHead.h, name, theme::text, bx - pw - std::round(10 * s));
    if (!pageText.empty()) {
        p.labelRight(bx + bs, L_.pdfHead.y, L_.pdfHead.h, pageText, theme::dim);
        hits_.add({bx + bs - pw, L_.pdfHead.y, pw, L_.pdfHead.h}, BPdfPage);
    }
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
    pdfDrawToolbar();
    view_.draw(p, pages_, pics_, theme::pdfBg, all);
    pdfDrawMarks();
    regBar(view_.area.right() - 9 * s, 5 * s, view_.area.y, view_.area.h, view_.contentHeight(), view_.maxScroll(), &view_.scroll, 24 * s);
    {   // zoomed past the width of the pane (PdfView draws the thumb; this makes it grabbable)
        const Rect t = view_.trackX();
        regBarH(t.y, t.h, t.x, t.w, view_.area.w + view_.maxScrollX(), view_.maxScrollX(), &view_.scrollX, 24 * s);
    }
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
    std::vector<std::string> labels = {"Problems", "Log"};
    if (!diags_.empty()) labels[0] = std::format("Problems {}", diags_.size());
    const auto rects = ui::pillTabs(p, L_.panelHead.x + std::round(10 * s), L_.panelHead.y, L_.panelHead.h, labels, panelTab_, 22, mx_, my_, theme::text, theme::dim);
    for (std::size_t i = 0; i < rects.size(); ++i) hits_.add(rects[i], i == 0 ? BTabProblems : BTabLog);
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
        regBar(body.right() - 9 * s, 5 * s, body.y, body.h, static_cast<float>(diags_.size()) * rowH, maxS, &panelScroll_, 24 * s);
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
        regBar(body.right() - 9 * s, 5 * s, body.y, body.h, static_cast<float>(logLines_.size()) * lh(), maxS, &logView_.scroll, 24 * s);
    }
}

// ------------------------------------------------------------------------------------------------ status bar

void App::drawStatus() {
    const Rect& r = L_.status;
    const float s = S();
    carve(r);
    auto p = painter();
    const float chipW = drawUpdateChip(r);
    ui::StatusRow row(p, r, r.w - std::round(16 * s) - chipW, std::round(18 * s));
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
    if (!gitBranch_.empty()) row.text(gitBranch_ + (gitAhead_ ? std::format(" \xE2\x86\x91{}", gitAhead_) : std::string()) + (gitBehind_ ? std::format(" \xE2\x86\x93{}", gitBehind_) : std::string()), theme::dim);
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
    // without the keyboard the bar shows no caret and no highlighted row
    promptBoxes_ = ui::drawPromptBar(p, L_.prompt, L_.rowH, prompt_, keyFocus() == Focus::Prompt ? promptActive_ : -1, caretOn_ && focused_, ps, rightPad, trailing);
}

}  // namespace syrax
