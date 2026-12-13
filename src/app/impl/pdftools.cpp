// SPDX-License-Identifier: MIT
// syrax.app / pdftools - working in the PDF view: selecting and copying text, highlighting, underlining, striking through, boxes and
// notes (darksister.pdfmarks keeps them in .syrax/<name>.pdf.marks beside the PDF, so they survive a recompile), and writing a copy
// of the PDF with them as real annotations.
module;
#include <unistd.h>
module syrax.app;
import std;
import syrax.compiler;
import darksister.process;
import darksister.draw;
import darksister.geometry;
import darksister.input;
import darksister.util;
import darksister.widgets;
import darksister.controls;

using namespace darksister;
namespace fs = std::filesystem;

namespace syrax {

namespace {

constexpr std::array<std::uint32_t, 4> kColors = {0xffd54a, 0x7ee787, 0x79c0ff, 0xff7eb6};
constexpr std::array<const char*, 4> kColorNames = {"Yellow", "Green", "Blue", "Pink"};
constexpr char32_t IcPointer = 0xF01BF, IcHighlight = 0xF0652, IcUnderline = 0xF0287, IcStrike = 0xF0281, IcBox = 0xF0E5F, IcNote = 0xF039B, IcList = 0xF0279, IcExport = 0xF102E;

const char* kindName(PdfMark::Kind k) {
    switch (k) {
        case PdfMark::Kind::Highlight: return "Highlight";
        case PdfMark::Kind::Underline: return "Underline";
        case PdfMark::Kind::Strike: return "Strike out";
        case PdfMark::Kind::Box: return "Box";
        default: return "Note";
    }
}

std::string shorten(std::string s, std::size_t n) {
    for (char& c : s) if (c == '\n') c = ' ';
    if (s.size() <= n) return s;
    while (n > 0 && (static_cast<unsigned char>(s[n]) & 0xC0) == 0x80) --n;
    return s.substr(0, n) + "...";
}

// A PDF text string: UTF-16BE with a byte order mark, in hex.
std::string pdfString(std::string_view utf8) {
    std::string o = "<FEFF";
    for (std::size_t i = 0; i < utf8.size();) {
        const auto c = static_cast<unsigned char>(utf8[i]);
        const int n = c < 0x80 ? 1 : (c >> 5) == 6 ? 2 : (c >> 4) == 14 ? 3 : 4;
        char32_t cp = n == 1 ? c : c & (0x7F >> n);
        for (int k = 1; k < n && i + static_cast<std::size_t>(k) < utf8.size(); ++k) cp = (cp << 6) | (static_cast<unsigned char>(utf8[i + static_cast<std::size_t>(k)]) & 0x3F);
        i += static_cast<std::size_t>(n);
        if (cp >= 0x10000) { cp -= 0x10000; o += std::format("{:04X}{:04X}", 0xD800 + (cp >> 10), 0xDC00 + (cp & 0x3FF)); }
        else o += std::format("{:04X}", static_cast<unsigned>(cp));
    }
    return o + ">";
}

}  // namespace

// ------------------------------------------------------------------------------------------------ loading and saving

// Called by loadPdf: the markings of this file, and its words (read in the background; they may be needed to re-attach markings).
void App::pdfDocumentLoaded(const std::string& path) {
    const fs::path p = path;
    const std::string file = (p.parent_path() / ".syrax" / (p.filename().string() + ".marks")).string();
    if (file != annFile_) {
        annFile_ = file;
        if (!ann_.load(file)) setMessage("cannot read the markings in " + file, true, 8);
        selMark_ = 0;
    }
    selA_ = selB_ = -1;
    pdfText_.clear();
    pdfTextFor_.clear();
    const std::uint64_t gen = ++pdfTextGen_;
    spawn([this, path, gen] {
        auto t = std::make_shared<PdfText>();
        const bool ok = t->load(path);
        return std::function<void()>([this, path, gen, t, ok] {
            if (gen != pdfTextGen_ || !ok) return;
            pdfText_ = std::move(*t);
            pdfTextFor_ = path;
            selA_ = selB_ = -1;
            if (ann_.reanchor(pdfText_)) pdfSaveMarks();
            dirty_ = true;
        });
    });
}

void App::pdfSaveMarks() {
    if (!annFile_.empty() && !ann_.save(annFile_)) setMessage("cannot save the markings to " + annFile_, true, 8);
    dirty_ = true;
}

// ------------------------------------------------------------------------------------------------ geometry

// The page point under a screen position; outside the sheets, the nearest visible page (so a drag can leave the text).
PdfView::PagePoint App::pdfPoint(float x, float y, int onlyPage) const {
    PdfView::PagePoint best;
    float bestD = 1e30f;
    for (const auto& pb : view_.visible()) {
        if (onlyPage >= 0 && pb.page != onlyPage) continue;
        const float d = std::max({pb.r.y - y, 0.0f, y - pb.r.bottom()});
        if (d >= bestD) continue;
        bestD = d;
        const auto [w, h] = pages_.sizePt(pb.page);
        best = {pb.page, std::clamp((x - pb.r.x) / pb.r.w, 0.0f, 1.0f) * w, std::clamp((y - pb.r.y) / pb.r.h, 0.0f, 1.0f) * h};
    }
    return best;
}

int App::pdfWordUnder(float x, float y) const {
    if (!pdfText_.loaded()) return -1;
    const auto pp = view_.pointAt(pages_, x, y);
    return pp.page < 0 ? -1 : pdfText_.wordAt(pp.page, pp.x, pp.y);
}

// ------------------------------------------------------------------------------------------------ pointer

void App::pdfPress() {
    const auto pp = view_.pointAt(pages_, mx_, my_);
    auto pan = [&] { drag_ = Drag::PdfPan; pdfDragX_ = mx_; pdfDragY_ = my_; };
    if (pp.page < 0) { selA_ = selB_ = -1; selMark_ = 0; pan(); return; }
    if (win_.ctrlDown()) { backwardSearch(mx_, my_); return; }   // jump to the source
    const int clicks = clicks_.press(mx_, my_, S());   // the page is not a hit region, so the clicks are counted here
    pdfPressX_ = mx_; pdfPressY_ = my_; pdfDragged_ = false; pdfKeepSel_ = false;
    // twice selects the word, three times the paragraph
    if (clicks >= 2 && pdfTool_ != PdfTool::Box && pdfTool_ != PdfTool::Note && pdfText_.loaded())
        if (const int w = pdfText_.wordAt(pp.page, pp.x, pp.y); w >= 0) {
            std::tie(selA_, selB_) = clicks == 2 ? std::pair{w, w} : pdfText_.paragraphRange(w);
            pdfKeepSel_ = true;
            selMark_ = 0;
            drag_ = Drag::PdfSelect;
            dirty_ = true;
            return;
        }
    if (win_.shiftDown() && selA_ >= 0 && pdfText_.loaded())   // shift extends the selection to here
        if (const int w = pdfText_.wordAt(pp.page, pp.x, pp.y, true); w >= 0) {
            selB_ = w;
            pdfKeepSel_ = true;
            drag_ = Drag::PdfSelect;
            dirty_ = true;
            return;
        }
    pdfBox_ = {pp.page, pp.x, pp.y, 0, 0};
    if (pdfTool_ == PdfTool::Note) {
        noteEdit_ = 0;
        noteAt_ = pdfBox_;
        openPrompt(PromptKind::PdfNote, "");
        return;
    }
    if (pdfTool_ == PdfTool::Box) { selA_ = selB_ = -1; selMark_ = 0; drag_ = Drag::PdfBox; return; }
    selMark_ = ann_.hit(pp.page, pp.x, pp.y);
    const int w = pdfText_.loaded() ? pdfText_.wordAt(pp.page, pp.x, pp.y, pdfTool_ != PdfTool::Pointer) : -1;
    selA_ = selB_ = w;
    if (w >= 0) drag_ = Drag::PdfSelect;
    else pan();
    dirty_ = true;
}

void App::pdfDragMove(float x, float y) {
    pdfDragged_ = pdfDragged_ || std::abs(x - pdfPressX_) + std::abs(y - pdfPressY_) > 4 * S();
    if (drag_ == Drag::PdfSelect) {
        if (y < view_.area.y) view_.wheel(y - view_.area.y);   // dragging past an edge scrolls
        if (y > view_.area.bottom()) view_.wheel(y - view_.area.bottom());
        const auto pp = pdfPoint(x, y, -1);
        if (pp.page >= 0) if (const int w = pdfText_.wordAt(pp.page, pp.x, pp.y, true); w >= 0) selB_ = w;
        if (pdfDragged_) selMark_ = 0;
    } else if (drag_ == Drag::PdfBox) {
        const auto [w, h] = pages_.sizePt(pdfBox_.page);
        const auto pp = pdfPoint(x, y, pdfBox_.page);
        if (pp.page == pdfBox_.page) { pdfBox_.w = std::clamp(pp.x, 0.0f, w) - pdfBox_.x; pdfBox_.h = std::clamp(pp.y, 0.0f, h) - pdfBox_.y; }
    }
    dirty_ = true;
}

void App::pdfRelease() {
    if (drag_ == Drag::PdfSelect) {
        if (!pdfDragged_ && !pdfKeepSel_) selA_ = selB_ = -1;
        else if (pdfDragged_ && (pdfTool_ == PdfTool::Highlight || pdfTool_ == PdfTool::Underline || pdfTool_ == PdfTool::Strike)) pdfMarkSelection(pdfTool_);   // clicks only select
    } else if (drag_ == Drag::PdfBox) {
        PdfText::Hit b = pdfBox_;
        if (b.w < 0) { b.x += b.w; b.w = -b.w; }
        if (b.h < 0) { b.y += b.h; b.h = -b.h; }
        if (b.w > 3 && b.h > 3) { selMark_ = ann_.addBox(kColors[static_cast<std::size_t>(pdfColor_)], b.page, b.x, b.y, b.w, b.h); pdfSaveMarks(); }
        pdfBox_ = {};
    }
    dirty_ = true;
}

void App::pdfMarkSelection(PdfTool tool) {
    if (selA_ < 0 || !pdfText_.loaded()) return;
    const auto kind = tool == PdfTool::Underline ? PdfMark::Kind::Underline : tool == PdfTool::Strike ? PdfMark::Kind::Strike : PdfMark::Kind::Highlight;
    ann_.addRange(kind, kColors[static_cast<std::size_t>(pdfColor_)], pdfText_, selA_, selB_);
    selA_ = selB_ = -1;
    selMark_ = 0;
    pdfSaveMarks();
}

void App::pdfCopy() {
    std::string text;
    if (selA_ >= 0 && pdfText_.loaded()) {
        text = pdfText_.rangeText(selA_, selB_);
        if (selA_ == selB_) {   // one word: without the punctuation around it
            constexpr std::string_view kPunct = ".,;:!?()[]{}\"'";
            const auto a = text.find_first_not_of(kPunct), b = text.find_last_not_of(kPunct);
            if (a != std::string::npos) text = text.substr(a, b - a + 1);
        }
    }
    else if (PdfMark* m = ann_.find(selMark_)) text = m->note.empty() ? m->quote : m->note;
    if (text.empty()) return;
    win_.setClipboard(text);
    setMessage("Copied " + shorten(text, 40), false, 3);
}

// ------------------------------------------------------------------------------------------------ keys

bool App::pdfKey(const KeyEvent& k) {
    if (k.ctrl && !k.alt && k.key == Key::Char) {
        switch (k.ch) {
            case 'c': pdfCopy(); return true;
            case 'z': if (ann_.undo()) { selMark_ = 0; pdfSaveMarks(); } return true;
            case 'f': if (k.shift) return false; command("pdf-find"); return true;   // Ctrl+Shift+F searches the project
            case 'g': openPrompt(PromptKind::PdfGoto, ""); return true;
            case 'a': {
                const int page = view_.currentPage();
                selA_ = selB_ = -1;
                for (int i = 0; i < pdfText_.wordCount(); ++i)
                    if (pdfText_.word(i).page == page) { if (selA_ < 0) selA_ = i; selB_ = i; }
                return true;
            }
            default: return false;
        }
    }
    if (k.ctrl || k.alt) return false;
    const float line = 3 * lh(), screen = view_.area.h * 0.9f;
    switch (k.key) {
        case Key::Escape: selA_ = selB_ = -1; selMark_ = 0; pdfTool_ = PdfTool::Pointer; break;
        case Key::Delete: case Key::Backspace: if (selMark_) { ann_.remove(selMark_); selMark_ = 0; pdfSaveMarks(); } break;
        case Key::Up: view_.wheel(-line); break;
        case Key::Down: view_.wheel(line); break;
        case Key::PageUp: view_.wheel(-screen); break;
        case Key::PageDown: view_.wheel(screen); break;
        case Key::Home: view_.wheel(-view_.contentHeight()); break;
        case Key::End: view_.wheel(view_.contentHeight()); break;
        default: return false;
    }
    dirty_ = true;
    return true;
}

// ------------------------------------------------------------------------------------------------ toolbar, menus

void App::pdfToolClick(int id) {
    if (id >= BPdfColor0 && id < BPdfColor0 + 4) {
        pdfColor_ = id - BPdfColor0;
        if (selMark_) { ann_.setColor(selMark_, kColors[static_cast<std::size_t>(pdfColor_)]); pdfSaveMarks(); }
    } else if (id >= BPdfTool0 && id < BPdfTool0 + 6) {
        const auto t = static_cast<PdfTool>(id - BPdfTool0);
        // with text already selected, a marker button marks it
        if (selA_ >= 0 && (t == PdfTool::Highlight || t == PdfTool::Underline || t == PdfTool::Strike)) pdfMarkSelection(t);
        else pdfTool_ = pdfTool_ == t ? PdfTool::Pointer : t;
    } else if (id == BPdfList) openPdfList(hits_.rect(BPdfList));
    else if (id == BPdfExport) pdfExport();
    else if (id == BPdfPage) openPrompt(PromptKind::PdfGoto, "");
    dirty_ = true;
}

void App::openPdfMenu(float x, float y) {
    menu_ = {};
    menuKind_ = -4;
    const auto pp = view_.pointAt(pages_, x, y);
    pdfMenuAt_ = {pp.page, pp.x, pp.y, 0, 0};
    pdfMenuX_ = x; pdfMenuY_ = y;
    const int under = pp.page < 0 ? 0 : ann_.hit(pp.page, pp.x, pp.y);
    if (under) selMark_ = under;
    const bool sel = selA_ >= 0;
    auto& it = menu_.items;
    if (sel) it = {item("Copy", MPdfCopy, "Ctrl+C"), item("Highlight", MPdfHighlight), item("Underline", MPdfUnderline), item("Strike Out", MPdfStrike), sep()};
    if (under) {
        const PdfMark* m = ann_.find(under);
        if (m->kind == PdfMark::Kind::Note || !m->note.empty()) it.push_back(item("Edit Note...", MPdfEditNote)); else it.push_back(item("Add a Comment...", MPdfEditNote));
        if (!sel) it.push_back(item("Copy Text", MPdfCopy));
        for (int i = 0; i < 4; ++i) it.push_back(item(std::string("Colour: ") + kColorNames[static_cast<std::size_t>(i)], MPdfColor0 + i));
        ui::MenuItem del = item("Remove", MPdfRemove, "Del"); del.danger = true; it.push_back(del);
        it.push_back(sep());
    }
    if (pp.page >= 0) { it.push_back(item("Add Note Here...", MPdfNoteHere)); it.push_back(item("Jump to Source", MPdfSource, "Ctrl+Click")); }
    it.push_back(item("Select All on This Page", MPdfSelectPage, "Ctrl+A", pdfText_.loaded()));
    it.push_back(item("Undo Marking", MPdfUndo, "Ctrl+Z"));
    it.push_back(sep());
    it.push_back(item("Go to Page...", MPdfGotoPage, "Ctrl+G"));
    it.push_back(item("Fit Width", MPdfFitWidth));
    it.push_back(item("Fit Page", MPdfFitPage));
    it.push_back(item("Open in PDF Viewer", MPdfOpenExternal));
    it.push_back(item("Export Annotated PDF", MPdfExportItem, "", !ann_.empty()));
    ui::MenuItem clear = item("Remove All Markings", MPdfClear, "", !ann_.empty()); clear.danger = true; it.push_back(clear);
    auto p = painter();
    menu_.place(p, x, y, static_cast<float>(physical(wLog_, scale_)), static_cast<float>(physical(hLog_, scale_)));
    menu_.open = true;
    menu_.hover = -1;
}

void App::openPdfList(const Rect& anchor) {
    menu_ = {};
    menuKind_ = -5;
    pdfListIds_.clear();
    std::vector<const PdfMark*> order;
    for (const auto& m : ann_.all()) order.push_back(&m);
    std::ranges::sort(order, [](const PdfMark* a, const PdfMark* b) { return std::tuple(a->page, a->rects.front().y) < std::tuple(b->page, b->rects.front().y); });
    for (const PdfMark* m : order) {
        if (pdfListIds_.size() >= 30) break;
        const std::string what = !m->note.empty() ? m->note : m->quote;
        std::string label = std::format("{}{}{}", kindName(m->kind), what.empty() ? "" : ": ", shorten(what, 36));
        if (m->orphan) label += " (text gone)";
        menu_.items.push_back(item(label, MPdfJump0 + static_cast<int>(pdfListIds_.size()), std::format("p. {}", m->page + 1)));
        pdfListIds_.push_back(m->id);
    }
    if (menu_.items.empty()) menu_.items.push_back(item("No markings yet", 0, "", false));
    auto p = painter();
    menu_.place(p, anchor.x, anchor.bottom() + 4 * S(), static_cast<float>(physical(wLog_, scale_)), static_cast<float>(physical(hLog_, scale_)));
    menu_.open = true;
    menu_.hover = -1;
}

void App::pdfMenuCommand(int id) {
    if (id >= MPdfJump0) {
        const std::size_t i = static_cast<std::size_t>(id - MPdfJump0);
        if (i < pdfListIds_.size()) if (PdfMark* m = ann_.find(pdfListIds_[i])) {
            selMark_ = m->id;
            setFocus(Focus::Pdf);
            view_.scrollToPoint(m->page, m->rects.front().y);
            if (m->orphan) setMessage("The marked text is no longer in the document: " + shorten(m->quote, 60), true, 6);
        }
    } else if (id >= MPdfColor0 && id < MPdfColor0 + 4) pdfToolClick(BPdfColor0 + id - MPdfColor0);
    else switch (id) {
        case MPdfCopy: pdfCopy(); break;
        case MPdfHighlight: pdfMarkSelection(PdfTool::Highlight); break;
        case MPdfUnderline: pdfMarkSelection(PdfTool::Underline); break;
        case MPdfStrike: pdfMarkSelection(PdfTool::Strike); break;
        case MPdfEditNote: if (PdfMark* m = ann_.find(selMark_)) { noteEdit_ = m->id; openPrompt(PromptKind::PdfNote, m->note); } break;
        case MPdfRemove: ann_.remove(selMark_); selMark_ = 0; pdfSaveMarks(); break;
        case MPdfNoteHere: noteEdit_ = 0; noteAt_ = pdfMenuAt_; openPrompt(PromptKind::PdfNote, ""); break;
        case MPdfSource: backwardSearch(pdfMenuX_, pdfMenuY_); break;
        case MPdfSelectPage: { KeyEvent k; k.key = Key::Char; k.ch = 'a'; k.ctrl = true; pdfKey(k); break; }
        case MPdfUndo: if (ann_.undo()) { selMark_ = 0; pdfSaveMarks(); } break;
        case MPdfGotoPage: openPrompt(PromptKind::PdfGoto, ""); break;
        case MPdfFitWidth: view_.fit(); view_.clamp(); break;
        case MPdfFitPage: {
            const int page = view_.currentPage();
            const auto [w, h] = pages_.sizePt(page);
            const float pageH = (view_.area.w - 32 * S()) * h / w;
            view_.zoom = std::clamp((view_.area.h - 32 * S()) / std::max(1.0f, pageH), 0.25f, 1.0f);   // the whole page: never wider than the pane
            view_.scrollX = 0;
            layout();
            view_.scrollToPoint(page, h / 3);
            break;
        }
        case MPdfOpenExternal: { ProcessOptions o; o.argv = {"setsid", "-f", "xdg-open", pdfPath_}; Process::runCapture(o, 5000); break; }
        case MPdfExportItem: pdfExport(); break;
        case MPdfClear: ann_.removeAll(); selMark_ = 0; pdfSaveMarks(); setMessage("Markings removed (Ctrl+Z in the PDF brings them back)", false, 5); break;
        default: break;
    }
    dirty_ = true;
}

void App::pdfNoteEntered(const std::string& text) {
    if (noteEdit_) { ann_.setNote(noteEdit_, text); selMark_ = noteEdit_; }
    else if (!text.empty()) selMark_ = ann_.addNote(kColors[static_cast<std::size_t>(pdfColor_)], pdfText_, noteAt_.page, noteAt_.x, noteAt_.y, text);
    noteEdit_ = 0;
    pdfSaveMarks();
}

// ------------------------------------------------------------------------------------------------ drawing

void App::pdfDrawToolbar() {
    const Rect& r = L_.pdfTools;
    if (r.h <= 0) return;
    const float s = S();
    auto p = painter();
    fill(r, theme::panelHead);
    fill(r.x, r.bottom() - 1, r.w, 1, Color::rgb(0xffffff, 12));
    const float cell = std::min(r.h - 6 * s, (r.w - 16 * s) / 12.6f);
    float x = r.x + 8 * s;
    const float y = r.y + (r.h - cell) / 2;
    auto button = [&](int id, char32_t glyph, bool on) {
        const Rect b{x, y, cell, cell};
        hits_.add(b, id);
        if (on) fill(b, theme::accent.alpha(50), 6 * s);
        ui::iconAction(p, b, glyph, hits_.hot(id) || on, on ? theme::accent : theme::dim);
        x += cell;
    };
    const char32_t glyphs[] = {IcPointer, IcHighlight, IcUnderline, IcStrike, IcBox, IcNote};
    for (int i = 0; i < 6; ++i) button(BPdfTool0 + i, glyphs[i], pdfTool_ == static_cast<PdfTool>(i));
    x += cell * 0.3f;
    for (int i = 0; i < 4; ++i) {
        const Rect b{x, y, cell, cell};
        hits_.add(b, BPdfColor0 + i);
        const float d = std::round(cell * (pdfColor_ == i ? 0.62f : 0.45f));
        fill(x + (cell - d) / 2, y + (cell - d) / 2, d, d, Color::rgb(kColors[static_cast<std::size_t>(i)]), d / 2);
        x += cell;
    }
    x = std::max(x + cell * 0.3f, r.right() - 8 * s - 2 * cell);
    button(BPdfList, IcList, false);
    button(BPdfExport, IcExport, false);
}

// The markings, the selection and a box being drawn, over the pages.
void App::pdfDrawMarks() {
    const float s = S();
    auto p = painter();
    const Rect area = view_.area;
    auto clip = [&](Rect r) {
        const float x0 = std::max(r.x, area.x), y0 = std::max(r.y, area.y), x1 = std::min(r.right(), area.right()), y1 = std::min(r.bottom(), area.bottom());
        return Rect{x0, y0, std::max(0.0f, x1 - x0), std::max(0.0f, y1 - y0)};
    };
    auto put = [&](const Rect& r, Color c, float radius = 0) { if (const Rect v = clip(r); v.w > 0 && v.h > 0) fill(v, c, radius); };
    auto frame = [&](const Rect& r, Color c, float t) { put({r.x, r.y, r.w, t}, c); put({r.x, r.bottom() - t, r.w, t}, c); put({r.x, r.y, t, r.h}, c); put({r.right() - t, r.y, t, r.h}, c); };
    std::vector<PdfText::Hit> selection;
    if (selA_ >= 0 && pdfText_.loaded()) selection = pdfText_.rangeRects(selA_, selB_);
    std::string tip;
    Rect tipAt{};
    for (const auto& pb : view_.visible()) {
        const auto [w, h] = pages_.sizePt(pb.page);
        const float sx = pb.r.w / w, sy = pb.r.h / h;
        auto screen = [&](const PdfText::Hit& q) { return Rect{pb.r.x + q.x * sx, pb.r.y + q.y * sy, q.w * sx, q.h * sy}; };
        for (const PdfMark& m : ann_.all()) {
            if (m.orphan) continue;
            const Color c = Color::rgb(m.color);
            for (const auto& q : m.rects) {
                if (q.page != pb.page) continue;
                const Rect r = screen(q);
                const float t = std::max(1.0f, std::round(1.2f * sy));
                if (m.kind == PdfMark::Kind::Highlight) put(r, c.alpha(95), 2 * s);
                else if (m.kind == PdfMark::Kind::Underline) put({r.x, r.bottom() - t, r.w, t}, c);
                else if (m.kind == PdfMark::Kind::Strike) put({r.x, r.y + r.h * 0.55f, r.w, t}, c);
                else if (m.kind == PdfMark::Kind::Box) frame(r, c, std::max(2.0f, t));
                else {
                    put(r, c, 3 * s);
                    for (int i = 1; i <= 3; ++i) put({r.x + r.w * 0.2f, r.y + r.h * 0.25f * static_cast<float>(i), r.w * 0.6f, std::max(1.0f, r.h * 0.08f)}, Color::rgb(0x333333));
                }
                if (m.id == selMark_) frame({r.x - 2, r.y - 2, r.w + 4, r.h + 4}, theme::accent, std::max(1.0f, std::round(s)));
                if (!m.note.empty() && r.contains(mx_, my_) && area.contains(mx_, my_)) { tip = m.note; tipAt = r; }
                if (!m.note.empty() && m.kind != PdfMark::Kind::Note) put({r.right() - 3 * s, r.y - 3 * s, 6 * s, 6 * s}, c, 3 * s);
            }
        }
        for (const auto& q : selection) if (q.page == pb.page) put(screen(q), Color::rgb(0x3a7bfd, 85));
        if (drag_ == Drag::PdfBox && pdfBox_.page == pb.page) {
            PdfText::Hit b = pdfBox_;
            if (b.w < 0) { b.x += b.w; b.w = -b.w; }
            if (b.h < 0) { b.y += b.h; b.h = -b.h; }
            frame(screen(b), Color::rgb(kColors[static_cast<std::size_t>(pdfColor_)]), 2 * s);
        }
    }
    if (!tip.empty()) {   // the note's text beside the pointer
        const float tw = std::min(320 * s, area.w - 20 * s), lh2 = uiH() + 4 * s;
        const auto lines = p.wrap(tip, tw - 20 * s);
        const float th = static_cast<float>(lines.size()) * lh2 + 12 * s;
        const Rect box{std::clamp(tipAt.x, area.x + 4 * s, area.right() - tw - 4 * s), tipAt.bottom() + th + 6 * s < area.bottom() ? tipAt.bottom() + 6 * s : tipAt.y - th - 6 * s, tw, th};
        fill(box, Color::rgb(0x1b1d22), 8 * s);
        dl_.ring(font_, box.x, box.y, box.w, box.h, theme::pillEdge, 8 * s, std::max(1.0f, std::round(s)));
        float y = box.y + 6 * s;
        for (const auto& l : lines) { p.label(box.x + 10 * s, y, lh2, l, theme::text); y += lh2; }
    }
}

// ------------------------------------------------------------------------------------------------ export

// A copy of the PDF with the markings as annotations any viewer shows: Tectonic includes each page (pdfpages) and writes them on it.
void App::pdfExport() {
    if (!pages_.isOpen() || std::ranges::none_of(ann_.all(), [](const PdfMark& m) { return !m.orphan; })) { setMessage("Nothing to export: mark something first", true); return; }
    const std::string engine = Compiler::findEngine();
    if (engine.empty()) { setMessage("Export needs the Tectonic engine (Tools > Check Tools...)", true, 7); return; }
    std::string tex = "\\documentclass{article}\n\\usepackage{pdfpages}\n\\begin{document}\n\\setlength{\\unitlength}{1bp}\n";
    int plainFrom = 0;
    auto flush = [&](int upTo) {   // pages without markings go in one piece
        if (plainFrom && upTo >= plainFrom) tex += std::format("\\includepdf[pages={}-{},fitpaper=true]{{in.pdf}}\n", plainFrom, upTo);
        plainFrom = 0;
    };
    for (int page = 0; page < pages_.count(); ++page) {
        const float H = pages_.sizePt(page).second;
        std::string marks;
        for (const PdfMark& m : ann_.all()) {
            if (m.orphan) continue;
            float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
            std::string quads;
            for (const auto& q : m.rects) {
                if (q.page != page) continue;
                x0 = std::min(x0, q.x); y0 = std::min(y0, q.y); x1 = std::max(x1, q.x + q.w); y1 = std::max(y1, q.y + q.h);
                quads += std::format("{:.2f} {:.2f} {:.2f} {:.2f} {:.2f} {:.2f} {:.2f} {:.2f} ", q.x, H - q.y, q.x + q.w, H - q.y, q.x, H - q.y - q.h, q.x + q.w, H - q.y - q.h);
            }
            if (quads.empty()) continue;
            const char* sub = m.kind == PdfMark::Kind::Highlight ? "Highlight" : m.kind == PdfMark::Kind::Underline ? "Underline" : m.kind == PdfMark::Kind::Strike ? "StrikeOut" : m.kind == PdfMark::Kind::Box ? "Square" : "Text";
            std::string dict = std::format("/Type /Annot /Subtype /{} /F 4 /T (Syrax) /C [{:.3f} {:.3f} {:.3f}]", sub, static_cast<double>((m.color >> 16) & 255) / 255, static_cast<double>((m.color >> 8) & 255) / 255, static_cast<double>(m.color & 255) / 255);
            if (m.kind == PdfMark::Kind::Highlight || m.kind == PdfMark::Kind::Underline || m.kind == PdfMark::Kind::Strike) dict += " /QuadPoints [" + quads + "]";
            if (m.kind == PdfMark::Kind::Box) dict += " /BS << /W 1.5 >>";
            if (m.kind == PdfMark::Kind::Note) dict += " /Name /Comment";
            if (!m.note.empty()) dict += " /Contents " + pdfString(m.note);
            marks += std::format("\\put({:.2f},{:.2f}){{\\special{{pdf:ann width {:.2f}bp height {:.2f}bp << {} >>}}}}", x0, H - y1, x1 - x0, y1 - y0, dict);
        }
        if (marks.empty()) { if (!plainFrom) plainFrom = page + 1; continue; }
        flush(page);
        tex += std::format("\\includepdf[pages={},fitpaper=true,picturecommand={{{}}}]{{in.pdf}}\n", page + 1, marks);
    }
    flush(pages_.count());
    tex += "\\end{document}\n";

    const fs::path src = pdfPath_;
    const fs::path out = src.parent_path() / (src.stem().string() + " (annotated).pdf");
    std::error_code ec;
    const fs::path work = fs::temp_directory_path(ec) / std::format("syrax-export-{}", static_cast<long>(::getpid()));
    fs::create_directories(work, ec);
    fs::copy_file(src, work / "in.pdf", fs::copy_options::overwrite_existing, ec);
    if (ec || !writeFile(work / "export.tex", tex)) { setMessage("cannot prepare the export in " + work.string(), true, 7); return; }
    setMessage("Exporting...", false, 60);
    spawn([this, engine, work, out] {
        ProcessOptions o;
        o.argv = {engine, "--outdir", work.string(), (work / "export.tex").string()};
        o.cwd = work.string();
        o.mergeStderr = true;
        const auto r = Process::runCapture(o, 600000);
        std::error_code e;
        std::string error;
        if (!r.error.empty()) error = r.error;
        else if (r.exitCode != 0 || !fs::exists(work / "export.pdf", e)) error = r.output.substr(r.output.size() > 400 ? r.output.size() - 400 : 0);
        else if (!fs::copy_file(work / "export.pdf", out, fs::copy_options::overwrite_existing, e)) error = e.message();
        fs::remove_all(work, e);
        return std::function<void()>([this, out, error] {
            if (error.empty()) { setMessage("Saved " + out.string(), false, 8); if (tree_.isOpen()) tree_.refresh(); }
            else { setMessage("Export failed (the first one needs the network for the pdfpages package)", true, 10); lastLog_ = error; panelShown_ = true; panelTab_ = 1; }
            dirty_ = true;
        });
    });
}

}  // namespace syrax
