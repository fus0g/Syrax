// SPDX-License-Identifier: MIT
// syrax.app / layout - where everything goes: the islands, their rows, the editor's gutter.
module syrax.app;
import std;
import syrax.analysis;
import syrax.compiler;
import syrax.tex;
import darksister.process;
import darksister.codeview;
import darksister.geometry;
import darksister.util;

using namespace darksister;

namespace syrax {

void App::layout() {
    const float W = static_cast<float>(physical(wLog_, scale_)), H = static_cast<float>(physical(hLog_, scale_));
    const float s = S(), uh = uiH();
    L_.csd = !win_.serverDecorations() && !win_.fullscreen();
    const float titleH = std::round(uh + 18 * s);
    const float tabH = std::round(uh + 20 * s);
    const float statusH = std::round(uh + 10 * s);
    const float m = std::round(5 * s);
    L_.margin = m;
    L_.rowH = std::round(uh + 14 * s);
    L_.radius = std::round(12 * s);
    L_.title = {0, 0, W, titleH};
    L_.status = {0, H - statusH, W, statusH};
    const float top = titleH + std::round(1 * s);
    const float bodyH = std::max(0.0f, H - statusH - top);

    // columns, as in Daemon: [pdf] [editor over the output panel] [sidebar] [activity bar]. Panels slide in and out.
    const float act = std::round(50 * s);
    float sideW = 0;
    if (sidebar_) sideW = std::clamp(std::round(sideW_ * s), 150 * s, std::max(150 * s, W * 0.4f));
    const float baseFree = W - 2 * m - act - (sideW > 0 ? sideW + m : 0);
    float pdfW = 0;
    if (!pdfShown_) editorShown_ = true;   // one of the two is always there
    if (!editorShown_) pdfW = std::max(0.0f, baseFree);
    else if (pdfShown_) {
        pdfW = pdfW_ > 0 ? std::round(pdfW_ * s) : std::round(baseFree * 0.45f);
        pdfW = std::clamp(pdfW, 260 * s, std::max(260 * s, baseFree - 360 * s - m));
    }
    const float centerW = editorShown_ ? std::max(0.0f, baseFree - (pdfW > 0 ? pdfW + m : 0)) : 0.0f;
    float x = m;
    L_.pdf = pdfW > 0 ? Rect{x, top, pdfW, bodyH} : Rect{};
    if (pdfW > 0) x += pdfW + (editorShown_ ? m : 0);
    const Rect center{x, top, centerW, bodyH};
    x += centerW;
    L_.side = sideW > 0 ? Rect{x + m, top, sideW, bodyH} : Rect{};
    L_.activity = {W - act, top, act, bodyH};

    float panelH = 0;
    if (panelShown_) panelH = std::clamp(std::round(panelH_ * s), 90 * s, std::max(90 * s, bodyH * 0.65f));
    L_.island = {center.x, center.y, center.w, std::max(0.0f, center.h - (panelH > 0 ? panelH + m : 0))};
    L_.panel = panelH > 0 ? Rect{center.x, L_.island.bottom() + m, center.w, panelH} : Rect{};
    if (!editorShown_) {   // Problems and Log move under the PDF
        L_.island = {center.x, top, 0, 0};
        if (panelH > 0) {
            L_.pdf.h = std::max(0.0f, bodyH - panelH - m);
            L_.panel = {L_.pdf.x, L_.pdf.bottom() + m, L_.pdf.w, panelH};
        }
    }

    const float headH = std::round(uh + 14 * s);
    L_.sideHead = {L_.side.x, L_.side.y, L_.side.w, headH};
    const float tabsH = sideView_ == 3 ? headH : 0;   // Help | Symbols belong to the Reference view
    L_.sideTabs = {L_.side.x, L_.side.y + headH, L_.side.w, tabsH};
    const Rect sideBody{L_.side.x, L_.side.y + headH + tabsH, L_.side.w, std::max(0.0f, L_.side.h - headH - tabsH)};
    L_.sideList = sideBody;
    L_.outline = L_.outlineHead = L_.outlineList = L_.outlineSplit = {};
    if (sideView_ == 0 && sideBody.h > 220 * s) {   // as in Daemon: the file tree on top, the document outline below it
        const float oh = std::round(uh + 12 * s);
        const float bodyH = outlineOpen_ ? std::clamp(std::round(sideBody.h * outlinePct_ / 100), 90 * s, sideBody.h - oh - 120 * s) : 0.0f;
        const float total = oh + bodyH;
        L_.outline = {sideBody.x, sideBody.bottom() - total, sideBody.w, total};
        L_.outlineHead = {L_.outline.x, L_.outline.y, L_.outline.w, oh};
        L_.outlineList = {L_.outline.x, L_.outline.y + oh, L_.outline.w, bodyH};
        if (outlineOpen_) L_.outlineSplit = {sideBody.x, L_.outline.y - std::round(4 * s), sideBody.w, std::round(8 * s)};
        L_.sideList = {sideBody.x, sideBody.y, sideBody.w, sideBody.h - total};
    }
    L_.pdfHead = {L_.pdf.x, L_.pdf.y, L_.pdf.w, headH};
    L_.pdfTools = pages_.isOpen() && L_.pdf.w > 0 ? Rect{L_.pdf.x, L_.pdf.y + headH, L_.pdf.w, headH} : Rect{};
    L_.pdfBody = {L_.pdf.x, L_.pdf.y + headH + L_.pdfTools.h, L_.pdf.w, std::max(0.0f, L_.pdf.h - headH - L_.pdfTools.h)};
    L_.panelHead = {L_.panel.x, L_.panel.y, L_.panel.w, headH};
    L_.panelBody = {L_.panel.x, L_.panel.y + headH, L_.panel.w, std::max(0.0f, L_.panel.h - headH)};

    const float promptH = promptKind_ == PromptKind::None ? 0 : L_.rowH * static_cast<float>(prompt_.size());
    L_.tabs = {L_.island.x, L_.island.y, std::max(0.0f, L_.island.w - tabH), tabH};
    L_.tabsEnd = {L_.tabs.right(), L_.island.y, L_.island.w - L_.tabs.w, tabH};
    L_.prompt = {L_.island.x, L_.island.bottom() - promptH, L_.island.w, promptH};
    L_.editor = {L_.island.x, L_.island.y + tabH, L_.island.w, std::max(0.0f, L_.island.h - tabH - promptH)};
    TextDocument* d = doc();
    const float mapW = (d && L_.island.w > 640 * s) ? std::round(92 * s) : 0;
    L_.minimap = {L_.editor.right() - mapW, L_.editor.y, mapW, L_.editor.h};
    L_.gutterW = d ? gutterW(*d) : 0;
    L_.textX = L_.editor.x + L_.gutterW;
    L_.textW = std::max(0.0f, L_.editor.w - L_.gutterW - mapW - 12 * s);

    // dividers: the strips between the islands
    L_.gapSide = sideW > 0 ? Rect{center.right(), top, m, bodyH} : Rect{};
    L_.gapPdf = pdfW > 0 && editorShown_ ? Rect{L_.pdf.right(), top, m, bodyH} : Rect{};
    L_.gapPanel = panelH > 0 ? Rect{L_.panel.x, L_.panel.y - m, L_.panel.w, m} : Rect{};
    if (!editorShown_ && promptH > 0) {   // only "Find in PDF" can be open: it sits at the foot of the PDF
        L_.prompt = {L_.pdf.x, L_.pdf.bottom() - promptH, L_.pdf.w, promptH};
        L_.pdfBody.h = std::max(0.0f, L_.pdfBody.h - promptH);
    }

    if (pages_.isOpen() && pdfW > 0) view_.layout(pages_, L_.pdfBody, s);
    syncTabs();
}

void App::syncTabs() {
    std::vector<ui::TabBar::Item> items;
    items.reserve(tabs_.size());
    for (const auto& t : tabs_) items.push_back({t.get(), t->name});
    const bool snap = frames_ < 2;
    bar_.sync(items, [this](const std::string& n) { return std::clamp(uiW(n) + std::round(88 * S()), std::round(110 * S()), std::round(260 * S())); }, snap);
    bar_.layout(L_.tabs, S(), cur(), snap);
}

float App::gutterW(const TextDocument& d) const {
    return (static_cast<float>(std::max<std::size_t>(3, std::to_string(d.buf.lineCount()).size())) + 3.4f) * font_.cellW();
}

float App::maxScroll(TextDocument& d) const {
    return std::max(0.0f, static_cast<float>(d.buf.lineCount()) * font_.lineHeight() - L_.editor.h * 0.5f);
}

// How far the text can be scrolled sideways: to the end of the longest line, plus a little air.
float App::maxScrollX(const TextDocument& d) {
    if (&d != widthDoc_ || d.buf.version() != widthVersion_ || d.path != widthPath_) {
        int cols = 0;
        for (int l = 0; l < d.buf.lineCount(); ++l) {
            const std::string& str = d.buf.line(l);
            // This runs after every edit: without a tab a line is never wider than it has bytes, so most need no measuring.
            if (static_cast<int>(str.size()) <= cols && str.find('\t') == std::string::npos) continue;
            cols = std::max(cols, displayCol(str, static_cast<int>(str.size()), d.tabWidth));
        }
        codeWidth_ = static_cast<float>(cols);
        widthDoc_ = &d;
        widthVersion_ = d.buf.version();
        widthPath_ = d.path;
    }
    return std::max(0.0f, (codeWidth_ + 2) * font_.cellW() - L_.textW);
}

void App::clampScroll(TextDocument& d) {
    const float m = maxScroll(d);
    d.targetY = std::clamp(d.targetY, 0.0f, m);
    d.scrollY = std::clamp(d.scrollY, 0.0f, m);
    d.scrollX = std::clamp(d.scrollX, 0.0f, maxScrollX(d));
}

void App::ensureCursorVisible(TextDocument& d) {
    if (L_.editor.h <= 0) return;
    ui::revealCursor(d, L_.editor.h, std::max(L_.textW, 40.0f), font_.lineHeight(), font_.cellW());
}

Pos App::posAt(TextDocument& d, float x, float y) {
    return ui::posAtPoint(d, L_.editor, L_.textX, font_.lineHeight(), font_.cellW(), x, std::clamp(y, L_.editor.y, std::max(L_.editor.y, L_.editor.bottom() - 1)));
}

}  // namespace syrax
