// SPDX-License-Identifier: MIT
// syrax.app / input - keys, pointer, wheel.
module syrax.app;
import std;
import syrax.analysis;
import syrax.compiler;
import syrax.tex;
import darksister.process;
import darksister.codeview;
import darksister.controls;
import darksister.geometry;
import darksister.input;
import darksister.syntax;
import darksister.textdocument;
import darksister.util;
import darksister.widgets;

using namespace darksister;
namespace fs = std::filesystem;

namespace syrax {

// ------------------------------------------------------------------------------------------------ keys

bool App::shortcut(const KeyEvent& k) {
    if (k.key == Key::F1) { command("shortcuts"); return true; }
    if (k.key == Key::F5) { command("compile"); return true; }
    if (!k.ctrl || k.super) return false;
    if (k.key == Key::Enter && !k.alt) { command("compile"); return true; }
    if (k.key == Key::Tab) { command(k.shift ? "prev-tab" : "next-tab"); return true; }
    if (k.key == Key::PageDown) { command("next-tab"); return true; }
    if (k.key == Key::PageUp) { command("prev-tab"); return true; }
    if (k.key != Key::Char) return false;
    if (k.alt) {
        switch (k.ch) {
            case 'j': command("sync"); return true;
            case 'n': command("new-window"); return true;
            case 'p': command("toggle-pdf"); return true;
            case 'e': command("toggle-editor"); return true;
            case 'o': command("open-file"); return true;
            case 'm': command("set-main"); return true;
            default: return false;
        }
    }
    // with the editor hidden, the keys that write into the source do nothing: a slip must not change text nobody is looking at
    if (!editorShown_ && ((k.ch == 'b' && !k.shift) || k.ch == 'i' || k.ch == 'u' || k.ch == 'e' || k.ch == 'm')) return true;
    switch (k.ch) {
        case 's': command(k.shift ? "save-all" : "save"); return true;
        case 'o': command(k.shift ? "open-file" : "open-folder"); return true;
        case 'p': command("projects"); return true;
        case 'n': command(k.shift ? "new-project" : "new-file"); return true;
        case 'b': command(k.shift ? "toggle-sidebar" : "bold"); return true;
        case 'i': command("italic"); return true;
        case 'u': if (k.shift) return false; command("underline"); return true;
        case 'm': command(k.shift ? "math-display" : "math-inline"); return true;
        case 'e': command("emph"); return true;
        case 'j': command("toggle-panel"); return true;
        case 'g': command("goto"); return true;
        case 'f': command(k.shift ? "find-in-files" : "find"); return true;
        case 'h': command(k.shift ? "replace-in-files" : "replace"); return true;
        case 'w': command(k.shift ? "close-all" : "close-tab"); return true;
        case 'q': command("quit"); return true;
        case ' ': if (editorShown_) updateCompletion(true); return true;
        case '=': case '+': command("font-bigger"); return true;
        case '-': command("font-smaller"); return true;
        case '0': command("font-reset"); return true;
        default: return false;
    }
}

void App::onKey(const KeyEvent& k) {
    stopGlide();
    lastKeyAt_ = Clock::now();
    if (dialog_ == DialogKind::None && !menu_.open && updateKey(k)) return;
    caretOn_ = true;
    blinkAt_ = Clock::now();
    if (mbar_.shown && k.key == Key::Escape) { mbarHide(); return; }
    if (menu_.open) {
        const auto r = menu_.key(k);
        if (r == ui::Menu::KeyResult::Close) menu_.open = false;
        else if (r == ui::Menu::KeyResult::Activate && menu_.hover >= 0) { const int id = menu_.items[static_cast<std::size_t>(menu_.hover)].id; menu_.open = false; menuCommand(id); }
        return;
    }
    if (dialog_ != DialogKind::None) { dialogKey(k); return; }
    const Focus f = keyFocus();
    switch (f) {
        case Focus::Prompt: if (promptKey(k)) return; break;
        case Focus::Pdf:
            if (k.key == Key::Escape && promptKind_ == PromptKind::PdfFind) { closePrompt(); return; }
            if (pdfKey(k)) return;
            break;
        case Focus::Help: if (helpKey(k)) return; break;
        case Focus::Search: if (searchKey(k)) return; break;
        case Focus::GitMsg: if (gitMsgKey(k)) return; break;
        case Focus::Editor: break;
    }
    if (shortcut(k)) return;
    // Only the editor types into the source. The prompt bar still passes Ctrl keys on (Ctrl+Z after a Replace).
    if (!editorShown_ || (f != Focus::Editor && !(f == Focus::Prompt && k.ctrl))) return;
    if (compOpen_ && completionKey(k)) return;
    if (k.key == Key::Escape && promptKind_ != PromptKind::None) { closePrompt(); return; }
    editorKey(k);
}

Focus App::keyFocus() const {
    bool there = true;
    switch (focus_) {
        case Focus::Editor: break;
        case Focus::Pdf: there = pdfShown_ && pages_.isOpen(); break;
        case Focus::Prompt: there = promptKind_ != PromptKind::None && !prompt_.empty(); break;
        case Focus::Help: there = sidebar_ && sideView_ == 3 && refTab_ == 0; break;
        case Focus::Search: there = sidebar_ && sideView_ == 1; break;
        case Focus::GitMsg: there = sidebar_ && sideView_ == 2 && gitRoot_.has_value() && gitSub_ == 0; break;
    }
    const Focus f = there ? focus_ : Focus::Editor;
    return f == Focus::Editor && !editorShown_ ? Focus::Pdf : f;   // nothing types into source that is not on screen
}

void App::setFocus(Focus f) {
    if (f != Focus::Editor) closeCompletion();
    focus_ = f;
    caretOn_ = true;
    blinkAt_ = Clock::now();
    dirty_ = true;
}

// Called for every press that is not on a menu, a dialog or a scrollbar. The title bar, the status bar, the activity bar and
// the dividers do not take the keyboard. Fields in the sidebar take it themselves, after this has handed it to the editor.
void App::focusAt(float x, float y) {
    if (promptKind_ != PromptKind::None && L_.prompt.contains(x, y)) setFocus(Focus::Prompt);
    else if (L_.pdf.contains(x, y)) setFocus(Focus::Pdf);
    else if (L_.island.contains(x, y) || L_.side.contains(x, y) || L_.panel.contains(x, y)) setFocus(Focus::Editor);
}

void App::pressInPrompt() {
    for (const auto& [box, i] : promptBoxes_) {
        if (!box.contains(mx_, my_) || i >= static_cast<int>(prompt_.size())) continue;
        promptActive_ = i;
        fieldPress(prompt_[static_cast<std::size_t>(i)], box.x + 4 * S());
        return;
    }
}

// Enter after \begin{x} also writes \end{x}; Enter at the end of an \item starts the next one.
bool App::smartEnter(TextDocument& d) {
    if (d.hasSelection()) return false;
    const std::string line = d.buf.line(d.cursor.line);
    if (d.cursor.col != static_cast<int>(line.size())) return false;
    const std::size_t first = line.find_first_not_of(" \t");
    if (first == std::string::npos) return false;
    const std::string indent = line.substr(0, first);
    const std::string_view body = std::string_view(line).substr(first);
    if (body.starts_with("\\begin{")) {
        const auto close = body.find('}');
        if (close == std::string_view::npos) return false;
        const std::string env(body.substr(7, close - 7));
        // already closed further down? then only break the line
        for (int l = d.cursor.line + 1; l < std::min(d.buf.lineCount(), d.cursor.line + 200); ++l) {
            const std::string& t = d.buf.line(l);
            if (t.find("\\end{" + env + "}") != std::string::npos) return false;
            if (t.find("\\begin{" + env + "}") != std::string::npos) break;
        }
        const std::string unit = d.indentUnit();
        const std::string mid = "\n" + indent + (env == "document" ? std::string() : unit);
        const Pos at = d.cursor;
        d.buf.breakGroup();
        d.replaceSelection(mid + "\n" + indent + "\\end{" + env + "}");
        d.setCursor({at.line + 1, static_cast<int>(mid.size()) - 1});
        return true;
    }
    if (body.starts_with("\\item")) {
        if (body == "\\item" || body == "\\item ") {   // an empty item ends the list
            d.select({d.cursor.line, 0}, {d.cursor.line, static_cast<int>(line.size())});
            d.replaceSelection(indent);
            d.newline();
            return true;
        }
        d.buf.breakGroup();
        d.replaceSelection("\n" + indent + "\\item ");
        return true;
    }
    return false;
}

void App::editorKey(const KeyEvent& k) {
    TextDocument* d = doc();
    if (!d) return;
    const std::uint64_t before = d->buf.version();
    const Pos curBefore = d->cursor;
    bool used = false;
    if (k.key == Key::Enter && !k.ctrl && !k.alt && !k.shift && smartEnter(*d)) used = true;
    if (!used) {
        const ui::EditorClipboard clip{[this] { return win_.clipboard(); }, [this](const std::string& t) { win_.setClipboard(t); }};
        used = ui::editorKey(*d, k, static_cast<int>(L_.editor.h / lh()), clip);
    }
    if (!used) return;
    ensureCursorVisible(*d);
    clampScroll(*d);
    if (d->buf.version() != before) {
        lastEdit_ = Clock::now();
        if (d->path.ends_with(".tex") || d->path.empty()) {
            // labels change as the user types: refresh them cheaply, only when the line had a \label
            if (d->buf.line(d->cursor.line).find("\\label") != std::string::npos || d->buf.version() % 40 == 0) refreshLabels();
        }
    }
    if (d->buf.version() != before || d->cursor.line != curBefore.line || d->cursor.col != curBefore.col) {
        if (k.key == Key::Char || k.key == Key::Backspace || (!k.text.empty() && !k.ctrl)) updateCompletion();
        else closeCompletion();
    }
}

// ------------------------------------------------------------------------------------------------ pointer

Edge App::edgeAt(float x, float y) const {
    if (!L_.csd || win_.maximized() || win_.fullscreen()) return Edge::None;
    const float W = static_cast<float>(physical(wLog_, scale_)), H = static_cast<float>(physical(hLog_, scale_));
    const float b = std::round(5 * scale_);
    const bool l = x < b, r = x >= W - b, t = y < b, bt = y >= H - b;
    if (t && l) return Edge::TopLeft;
    if (t && r) return Edge::TopRight;
    if (bt && l) return Edge::BottomLeft;
    if (bt && r) return Edge::BottomRight;
    if (t) return Edge::Top;
    if (bt) return Edge::Bottom;
    if (l) return Edge::Left;
    if (r) return Edge::Right;
    return Edge::None;
}

void App::updateCursor() {
    Cursor c = Cursor::Default;
    switch (edgeAt(mx_, my_)) {
        case Edge::Top: c = Cursor::ResizeN; break;
        case Edge::Bottom: c = Cursor::ResizeS; break;
        case Edge::Left: c = Cursor::ResizeW; break;
        case Edge::Right: c = Cursor::ResizeE; break;
        case Edge::TopLeft: c = Cursor::ResizeNW; break;
        case Edge::TopRight: c = Cursor::ResizeNE; break;
        case Edge::BottomLeft: c = Cursor::ResizeSW; break;
        case Edge::BottomRight: c = Cursor::ResizeSE; break;
        default:
            if (menu_.open || dialog_ != DialogKind::None) c = hits_.hover >= 0 ? Cursor::Hand : Cursor::Default;
            else if (drag_ == Drag::GapSide || drag_ == Drag::GapPdf || L_.gapSide.contains(mx_, my_) || L_.gapPdf.contains(mx_, my_)) c = Cursor::ResizeW;
            else if (drag_ == Drag::GapPanel || L_.gapPanel.contains(mx_, my_)) c = Cursor::ResizeN;
            else if (hits_.hover >= 0) c = Cursor::Hand;
            else if (doc() && L_.editor.contains(mx_, my_) && mx_ >= L_.textX && !L_.minimap.contains(mx_, my_)) c = Cursor::Text;
            else if (L_.pdfBody.contains(mx_, my_) && pages_.isOpen())
                c = pdfTool_ != PdfTool::Pointer || drag_ == Drag::PdfSelect || pdfWordUnder(mx_, my_) >= 0 ? Cursor::Text : Cursor::Hand;
    }
    if (dialog_ == DialogKind::None && !menu_.open && updateHot(mx_, my_)) c = Cursor::Hand;
    win_.setCursor(c);
}

void App::onMove(float x, float y) {
    mx_ = x; my_ = y;
    dirty_ = true;
    hits_.pointerMoved(x, y);
    {
        const int h = hits_.at(x, y);
        const int th = h >= BToolCompile && h <= BToolMain ? h : -1;
        if (th != toolHover_) { toolHover_ = th; toolHoverAt_ = Clock::now(); toolTipShown_ = false; }
        if (menu_.open && mbar_.active >= 0) {   // with a dropdown open, pointing at another label opens that one
            const int idx = mbarIndex(h);
            if (idx >= 0 && idx != mbar_.active) mbarOpen(idx);
        }
    }
    if (menu_.open) { menu_.hover = menu_.itemAt(x, y, S()); updateCursor(); return; }
    hoverTab_ = L_.tabs.contains(x, y) ? bar_.tabAt(x, y) : -1;
    hoverClose_ = hoverTab_ >= 0 && bar_.onClose(hoverTab_, x, y) ? hoverTab_ : -1;
    treeHover_ = L_.sideList.contains(x, y) && tree_.isOpen() && sideView_ == 0 ? ui::TreeView{.rowH = treeRowH()}.rowAt(L_.sideList, treeScroll_, x, y, static_cast<int>(tree_.rows().size())) : -1;
    problemHover_ = -1;
    TextDocument* d = doc();
    switch (drag_) {
        case Drag::Select: if (d) { ui::dragSelect(*d, L_.editor, lh(), posAt(*d, x, y), y); ensureCursorVisible(*d); } break;
        case Drag::Minimap: if (d) d->targetY = mini_.jumpTarget(*d, L_.minimap, S(), maxScroll(*d), lh(), L_.editor.h, y); break;
        case Drag::Scrollbar: if (d) d->targetY = ui::scrollbarDragTarget(L_.editor, maxScroll(*d), y); break;
        case Drag::GapSide: sideW_ = std::clamp((static_cast<float>(physical(wLog_, scale_)) - L_.activity.w - L_.margin * 1.5f - x - dragOffX_) / S(), 150.0f, 600.0f); break;
        case Drag::GapPdf: {
            pdfW_ = std::clamp((x - L_.margin * 1.5f - dragOffX_) / S(), 240.0f, 1600.0f);
            break;
        }
        case Drag::Bar: if (barIdx_ >= 0 && barIdx_ < static_cast<int>(bars_.size())) dragBar(bars_[static_cast<std::size_t>(barIdx_)].horizontal ? x : y); break;
        case Drag::OutlineSplit: outlinePct_ = std::clamp((L_.side.bottom() - y - dragOffY_) / std::max(1.0f, L_.side.h) * 100, 15.0f, 70.0f); break;
        case Drag::GapPanel: panelH_ = std::clamp((static_cast<float>(physical(hLog_, scale_)) - (L_.status.h) - y - dragOffY_) / S(), 90.0f, 800.0f); break;
        case Drag::PdfSelect: case Drag::PdfBox: pdfDragMove(x, y); break;
        case Drag::PdfPan: {
            view_.scroll -= y - pdfDragY_; view_.scrollX -= x - pdfDragX_;
            view_.clamp();
            pdfDragX_ = x; pdfDragY_ = y;
            break;
        }
        case Drag::Panel:
            if (logSel_.dragging && panelTab_ == 1 && !logLines_.empty()) {
                const auto [row, col] = logView_.posAt(L_.panelBody, S(), lh(), cw(), static_cast<int>(logLines_.size()), [&](int i) { return logLines_[static_cast<std::size_t>(i)]; }, x, y);
                logSel_.extend(row, col, x, y, S());
            }
            break;
        default: break;
    }
    updateCursor();
}

void App::pressInEditor(bool shift) {
    TextDocument* d = doc();
    if (!d) return;
    if (ui::Minimap::hit(L_.minimap, S(), mx_, my_)) { drag_ = Drag::Minimap; d->targetY = mini_.jumpTarget(*d, L_.minimap, S(), maxScroll(*d), lh(), L_.editor.h, my_); return; }
    if (ui::inScrollbar(L_.editor, S(), maxScroll(*d), mx_, my_) && mx_ > L_.minimap.right() - 14 * S() - 1) { drag_ = Drag::Scrollbar; d->targetY = ui::scrollbarDragTarget(L_.editor, maxScroll(*d), my_); return; }
    if (mx_ < L_.textX && my_ >= L_.editor.y) {   // the gutter: select the line
        const Pos at = posAt(*d, L_.textX + 1, my_);
        d->selectLine(at.line);
        drag_ = Drag::None;
        return;
    }
    if (ui::pressInText(*d, posAt(*d, mx_, my_), shift, clicks_, mx_, my_, S())) drag_ = Drag::Select;
    closeCompletion();
    blinkAt_ = Clock::now();
    caretOn_ = true;
}

void App::onButton(Button b, bool pressed) {
    if (pressed) stopGlide();   // a tap holds the page
    if (!pressed) {
        if (drag_ == Drag::Panel && logSel_.dragging) { logSel_.dragging = false; if (logSel_.moved) win_.setClipboard(ui::selectedRows(logSel_, [&](int i) { return logLines_[static_cast<std::size_t>(i)]; }, static_cast<int>(logLines_.size()))); }
        if (drag_ == Drag::GapSide || drag_ == Drag::GapPdf || drag_ == Drag::GapPanel) saveSettings();
        if (drag_ == Drag::PdfSelect || drag_ == Drag::PdfBox) pdfRelease();
        drag_ = Drag::None;
        return;
    }
    lastKeyAt_ = Clock::now();
    if (!menu_.open && dialog_ == DialogKind::None && updatePress(b)) return;
    // a menu swallows the press that is not on it
    if (menu_.open) {
        const int i = menu_.itemAt(mx_, my_, S());
        const bool inside = menu_.rect.contains(mx_, my_);
        if (i >= 0 && b == Button::Left) { const int id = menu_.items[static_cast<std::size_t>(i)].id; menu_.open = false; menuCommand(id); return; }
        menu_.open = false;
        if (inside) return;
        const int hit = hits_.at(mx_, my_);
        if (mbarIndex(hit) >= 0) return;   // clicking the button that opened it closes it
    }
    if (dialog_ != DialogKind::None) {
        const auto pr = hits_.press(mx_, my_);
        if (b == Button::Left) dialogClick(pr.id, pr.doubleClick);
        return;
    }
    if (b == Button::Left) {
        if (const Edge e = edgeAt(mx_, my_); e != Edge::None) { win_.startResize(e); return; }
    }
    if (b == Button::Left && pressBar()) return;   // dragging a scrollbar leaves the keyboard where it is
    focusAt(mx_, my_);
    const auto pr = hits_.press(mx_, my_);
    if (b == Button::Right) {
        if (L_.pdfBody.contains(mx_, my_) && pages_.isOpen()) { openPdfMenu(mx_, my_); return; }
        if (L_.sideList.contains(mx_, my_) && tree_.isOpen() && sideView_ == 0) {
            const int i = ui::TreeView{.rowH = treeRowH()}.rowAt(L_.sideList, treeScroll_, mx_, my_, static_cast<int>(tree_.rows().size()));
            tree_.select(i >= 0 ? tree_.rows()[static_cast<std::size_t>(i)].node->path.string() : std::string());   // empty space acts on the project folder
            openTreeMenu(mx_, my_);
        } else if (L_.editor.contains(mx_, my_) && doc()) {
            TextDocument* d = doc();
            const Pos at = posAt(*d, mx_, my_);
            if (!d->hasSelection() || at.line < d->selBegin().line || at.line > d->selEnd().line) d->setCursor(at);
            openEditorMenu(mx_, my_);
        } else if (L_.tabs.contains(mx_, my_)) {
            const int i = bar_.tabAt(mx_, my_);
            if (i >= 0) { cur_ = i; menuTarget_.clear(); openMenu(-2, {mx_, my_, 0, 0}); }
        }
        return;
    }
    if (b == Button::Middle) {
        if (L_.tabs.contains(mx_, my_)) { const int i = bar_.tabAt(mx_, my_); if (i >= 0) requestClose(i); }
        return;
    }
    // chrome buttons
    if (pr.id >= 0) { click(pr.id, pr.doubleClick); return; }
    if (promptKind_ != PromptKind::None && L_.prompt.contains(mx_, my_)) { pressInPrompt(); return; }
    // the title bar drags the window
    if (L_.title.contains(mx_, my_)) {
        if (pr.doubleClick || clicks_.press(mx_, my_, S()) == 2) win_.toggleMaximize();
        else win_.startMove();
        return;
    }
    // dividers
    if (L_.outlineSplit.h > 0 && L_.outlineSplit.contains(mx_, my_)) { drag_ = Drag::OutlineSplit; dragOffY_ = 0; return; }
    if (L_.gapSide.contains(mx_, my_) || (L_.side.w > 0 && std::abs(mx_ - L_.side.x + L_.margin / 2) < 4 * S() && my_ > L_.side.y)) { drag_ = Drag::GapSide; dragOffX_ = 0; return; }
    if (L_.gapPdf.contains(mx_, my_)) { drag_ = Drag::GapPdf; dragOffX_ = 0; return; }
    if (L_.gapPanel.contains(mx_, my_)) { drag_ = Drag::GapPanel; dragOffY_ = 0; return; }
    // tabs
    if (L_.tabs.contains(mx_, my_)) {
        const int i = bar_.tabAt(mx_, my_);
        if (i >= 0) { if (bar_.onClose(i, mx_, my_)) requestClose(i); else { cur_ = i; closeCompletion(); caret_.doc = nullptr; } }
        return;
    }
    // the Search and Git views
    if (L_.side.contains(mx_, my_) && sideView_ == 1) { searchClick(); return; }
    if (L_.side.contains(mx_, my_) && sideView_ == 2) { gitClick(); return; }
    // project tree
    if (L_.sideList.contains(mx_, my_) && tree_.isOpen() && sideView_ == 0) {
        const auto& rows = tree_.rows();
        const int i = ui::TreeView{.rowH = treeRowH()}.rowAt(L_.sideList, treeScroll_, mx_, my_, static_cast<int>(rows.size()));
        if (i >= 0) {
            FileNode& n = *rows[static_cast<std::size_t>(i)].node;
            tree_.select(n.path.string());
            if (n.dir) tree_.toggle(n); else openPath(n.path.string());
        }
        return;
    }
    // PDF
    if (L_.pdfBody.contains(mx_, my_) && pages_.isOpen()) { pdfPress(); return; }
    // problems / log
    if (L_.panelBody.contains(mx_, my_)) {
        if (panelTab_ == 1 && !logLines_.empty()) {
            const auto [row, col] = logView_.posAt(L_.panelBody, S(), lh(), cw(), static_cast<int>(logLines_.size()), [&](int i) { return logLines_[static_cast<std::size_t>(i)]; }, mx_, my_);
            logSel_.begin(1, row, col, mx_, my_);
            drag_ = Drag::Panel;
        }
        return;
    }
    // the editor
    if (L_.editor.contains(mx_, my_) && doc()) { pressInEditor(win_.shiftDown()); return; }
    if (L_.island.contains(mx_, my_) && !cur()) return;
}

void App::click(int id, bool) {
    if (id >= BHelpRow0 && id < BHelpRow0 + 5000) { insertHelp(id - BHelpRow0); return; }
    if (id >= BPdfTool0 && id < BPdfList) { pdfToolClick(id); return; }
    if (id >= BSymbol0 && id < BImgRow0) {
        const auto& groups = analysis::symbolGroups();
        const auto& syms = groups[static_cast<std::size_t>(std::clamp(symGroup_, 0, static_cast<int>(groups.size()) - 1))].symbols;
        const std::size_t i = static_cast<std::size_t>(id - BSymbol0);
        if (i < syms.size()) {
            std::string c = syms[i].command;
            // `\\frac{}{}` and friends: the cursor goes into the first braces
            std::string snippet;
            bool placed = false;
            for (std::size_t k = 0; k < c.size(); ++k) {
                snippet += c[k];
                if (!placed && (c[k] == '{' || c[k] == '[') && k + 1 < c.size() && (c[k + 1] == '}' || c[k + 1] == ']')) { snippet += '\x01'; placed = true; }
            }
            insertSnippet(snippet);
        }
        return;
    }
    if (id >= BSymGroup0 && id < BSymbol0) { symGroup_ = id - BSymGroup0; symScroll_ = 0; return; }
    if (id >= BOutlineRow0 && id < BSymGroup0) {
        const std::size_t i = static_cast<std::size_t>(id - BOutlineRow0);
        if (i < outline_.size()) if (TextDocument* d = doc()) { showEditor(); d->gotoLine(outline_[i].line); d->targetY = std::max(0.0f, static_cast<float>(outline_[i].line) * lh() - L_.editor.h / 3); ensureCursorVisible(*d); caret_.doc = nullptr; }
        return;
    }
    if (id >= BProblemRow0) {
        const std::size_t i = static_cast<std::size_t>(id - BProblemRow0);
        if (i < diags_.size()) {
            const auto& dg = diags_[i];
            fs::path f = dg.file;
            if (f.is_relative()) f = fs::path(pdfMainTex_.empty() ? root_ : fs::path(pdfMainTex_).parent_path().string()) / f;
            std::error_code ec;
            if (!fs::exists(f, ec) && !mainFile_.empty()) f = mainFile_;
            if (!fs::exists(f, ec) && cur()) f = cur()->path;
            if (!f.empty()) openPath(f.lexically_normal().string(), dg.line > 0 ? dg.line - 1 : 0);
        }
        return;
    }
    if (id >= BWelcomeRecent0 && id < BWelcomeRecentDel0 + 100) {
        const bool forget = id >= BWelcomeRecentDel0;
        const auto i = static_cast<std::size_t>(id - (forget ? BWelcomeRecentDel0 : BWelcomeRecent0));
        if (i >= welcomeShown_.size()) return;
        const std::string path = welcomeShown_[i];
        if (forget) { forgotten_.insert(path); std::erase(recentProjects_, path); saveSettings(); }
        else if (win_.shiftDown()) openNewWindow(path);
        else openProject(path);
        dirty_ = true;
        return;
    }
    switch (id) {
        case BLogo: mbarToggle(); break;
        case BActFiles: case BActSearch: case BActGit: case BActRef: {
            const int v = id - BActFiles;
            if (sidebar_ && sideView_ == v) { sidebar_ = false; setFocus(Focus::Editor); }
            else if (v == 1) openSearch(false);
            else { sidebar_ = true; sideView_ = v; setFocus(v == 3 && refTab_ == 0 ? Focus::Help : Focus::Editor); if (v == 2) { gitNextPoll_ = {}; if (!gitRoot_) gitDetect(); } }
            break;
        }
        case BActBuild: case BActProblems: {
            const int t = id == BActBuild ? 1 : 0;
            if (panelShown_ && panelTab_ == t) panelShown_ = false; else { panelShown_ = true; panelTab_ = t; }
            break;
        }
        case BActPdf: pdfShown_ = !pdfShown_; break;
        case BActEditor: case BPdfWide: case BEditorHide: toggleEditor(); break;
        case BRefTabHelp: refTab_ = 0; setFocus(Focus::Help); break;
        case BRefTabSymbols: refTab_ = 1; break;
        case BHelpField: setFocus(Focus::Help); fieldPress(helpQuery_, L_.sideList.x + 20 * S()); break;
        case BOutlineHead: outlineOpen_ = !outlineOpen_; break;
        case BMenuFile: case BMenuView: case BMenuInsert: case BMenuTools: case BMenuEdit: case BMenuHelp: {
            if (menu_.open && menuKind_ == id) { menu_.open = false; mbar_.active = -1; break; }
            mbarOpen(mbarIndex(id));
            break;
        }
        case BToolCompile: if (!compiling_) command("compile"); break;
        case BToolStop: if (compiling_) { compiler_.cancel(); compiling_ = false; setMessage("Compilation cancelled"); } break;
        case BToolSync: command("sync"); break;
        case BToolMain: if (menu_.open && menuKind_ == BToolMain) menu_.open = false; else openMainMenu(hits_.rect(BToolMain)); break;
        case BToolAuto: command("auto"); break;
        case BWinClose: requestQuit(); break;
        case BPdfZoomIn: command("pdf-zoom-in"); break;
        case BPdfZoomOut: command("pdf-zoom-out"); break;
        case BPdfFit: command("pdf-fit"); break;
        case BPdfSync: command("sync"); break;
        case BPdfHide: pdfShown_ = false; break;
        case BTabProblems: panelTab_ = 0; break;
        case BTabLog: panelTab_ = 1; break;
        case BPdfFind: command("pdf-find"); break;
        case BPdfList: case BPdfExport: case BPdfPage: pdfToolClick(id); break;
        case BPanelHide: panelShown_ = false; break;
        case BSideNewFile: command("new-file"); break;
        case BSideNewFolder: command("new-folder"); break;
        case BSideRefresh: tree_.refresh(); refreshBib(); break;
        case BOpenFolder: command("open-folder"); break;
        case BNewWindow: command("new-window"); break;
        case BOpenFile: command("open-file"); break;
        case BNewDoc: command("new-untitled"); break;
        case BTemplates: command("templates"); break;
        case BAllProjects: projTab_ = 0; recentScroll_ = 0; command("projects"); break;
        case BPromptClose: closePrompt(); break;
        case BFindNext: setFocus(Focus::Prompt); findStep(true); break;
        case BFindPrev: setFocus(Focus::Prompt); findStep(false); break;
        case BFindCase: setFocus(Focus::Prompt); matchCase_ = !matchCase_; break;
        case BReplaceOne: setFocus(Focus::Prompt); replaceOne(); break;
        case BReplaceAll: setFocus(Focus::Prompt); replaceAll(); break;
        default: break;
    }
    dirty_ = true;
}

// ------------------------------------------------------------------------------------------------ wheel

void App::onScroll(float dxPx, float dyPx, int stepsX, int stepsY) {
    const float dy = stepsY != 0 ? static_cast<float>(stepsY) * 3 * lh() : dyPx * scale_;
    const float dx = stepsX != 0 ? static_cast<float>(stepsX) * 3 * cw() : dxPx * scale_;
    stopGlide();
    if (dialog_ == DialogKind::Projects) { recentScroll_ = std::clamp(recentScroll_ + dy, 0.0f, std::max(0.0f, recentMax_)); return; }
    if (dialog_ == DialogKind::NewProject) { newProjectScroll(dy); return; }
    if (menu_.open) return;
    if (L_.sideList.contains(mx_, my_) && sideView_ == 1) { sScroll_ = std::max(0.0f, sScroll_ + dy); return; }
    if (L_.sideList.contains(mx_, my_) && sideView_ == 2) { gitScroll_ = std::max(0.0f, gitScroll_ + dy); return; }
    if (L_.outlineList.contains(mx_, my_)) { outlineScroll_ = std::max(0.0f, outlineScroll_ + dy); return; }
    if (L_.sideList.contains(mx_, my_)) { float& sc = sideView_ == 0 ? treeScroll_ : refTab_ == 0 ? helpScroll_ : symScroll_; sc = std::max(0.0f, sc + dy); return; }
    if (L_.pdfBody.contains(mx_, my_) && pages_.isOpen()) {
        if (win_.ctrlDown()) view_.zoomBy(dy < 0 ? 1.1f : 1 / 1.1f, mx_, my_);
        else {
            const float along = win_.shiftDown() ? dx + dy : dx, down = win_.shiftDown() ? 0 : dy;
            view_.scrollX += along;
            view_.scroll += down;
            view_.clamp();
            if (stepsX == 0 && stepsY == 0) {   // fingers, not wheel notches
                const auto now = Clock::now();
                std::erase_if(scrolled_, [&](const ScrollSample& q) { return now - q.at > std::chrono::milliseconds(100); });
                scrolled_.push_back({now, along, down});
            }
        }
        return;
    }
    if (L_.panelBody.contains(mx_, my_)) {
        if (panelTab_ == 0) panelScroll_ = std::max(0.0f, panelScroll_ + dy);
        else { logView_.follow = false; logView_.scroll = std::max(0.0f, logView_.scroll + dy); }
        return;
    }
    if (TextDocument* d = doc(); d && L_.editor.contains(mx_, my_)) {
        if (win_.ctrlDown()) { command(dy < 0 ? "font-bigger" : "font-smaller"); return; }
        if (win_.shiftDown()) d->scrollX += dy; else d->targetY = std::clamp(d->targetY + dy, 0.0f, maxScroll(*d));
        d->scrollX = std::clamp(d->scrollX + dx, 0.0f, maxScrollX(*d));
    }
}


// ---- touchpad

void App::onPinch(float factor, float dxPx, float dyPx) {
    stopGlide();
    scrolled_.clear();
    if (dialog_ != DialogKind::None || menu_.open || !pages_.isOpen() || !L_.pdfBody.contains(mx_, my_)) return;
    view_.zoomBy(factor, mx_, my_);
    view_.scrollX -= dxPx * scale_;   // the fingers carry the page with them
    view_.scroll -= dyPx * scale_;
    view_.layout(pages_, L_.pdfBody, S());   // several of these can come between two frames
    dirty_ = true;
}

// The fingers left the pad: keep going at the speed they had, if they were still moving.
void App::onScrollStop() {
    const auto now = Clock::now();
    std::erase_if(scrolled_, [&](const ScrollSample& q) { return now - q.at > std::chrono::milliseconds(100); });
    if (scrolled_.size() >= 2 && now - scrolled_.back().at < std::chrono::milliseconds(50) && pages_.isOpen() && L_.pdfBody.contains(mx_, my_)) {
        const float span = std::chrono::duration<float>(scrolled_.back().at - scrolled_.front().at).count();
        float x = 0, y = 0;
        for (std::size_t i = 1; i < scrolled_.size(); ++i) { x += scrolled_[i].dx; y += scrolled_[i].dy; }
        if (span > 0.004f && std::hypot(x, y) / span > 150 * scale_) { glideX_ = x / span; glideY_ = y / span; dirty_ = true; }
    }
    scrolled_.clear();
}

bool App::glideStep(float dt) {
    if (!gliding()) return false;
    if (!pdfShown_ || !pages_.isOpen() || dialog_ != DialogKind::None) { stopGlide(); return false; }
    const float step = std::min(dt, 0.05f);
    const float x = view_.scrollX + glideX_ * step, y = view_.scroll + glideY_ * step;
    view_.scrollX = x;
    view_.scroll = y;
    view_.clamp();
    if (view_.scrollX != x) glideX_ = 0;   // an edge
    if (view_.scroll != y) glideY_ = 0;
    const float slow = std::exp(-step * 4);
    glideX_ *= slow;
    glideY_ *= slow;
    if (std::hypot(glideX_, glideY_) < 30 * scale_) stopGlide();
    return true;
}

// ---- scrollbars of the lists
bool App::pressBar() {
    const float s = S();
    for (std::size_t i = bars_.size(); i-- > 0;) {
        const auto& b = bars_[i];
        const float slackX = b.horizontal ? 0 : 6 * s, slackY = b.horizontal ? 6 * s : 0;
        if (mx_ < b.x - slackX || mx_ > b.x + b.w + slackX || my_ < b.y - slackY || my_ > b.y + b.h + slackY) continue;
        // a horizontal bar is a vertical one with the axes swapped
        const float at = b.horizontal ? mx_ : my_, start = b.horizontal ? b.x : b.y;
        const Rect th = b.horizontal ? ui::scrollThumb(b.y, b.h, b.x, b.w, b.extent, *b.scroll, b.max, b.minH)
                                     : ui::scrollThumb(b.x, b.w, b.y, b.h, b.extent, *b.scroll, b.max, b.minH);
        barIdx_ = static_cast<int>(i);
        barGrab_ = at >= start && at >= th.y && at <= th.bottom() ? at - th.y : th.h / 2;   // on the thumb: keep the grip; on the track: centre it
        drag_ = Drag::Bar;
        dragBar(at);
        return true;
    }
    return false;
}

void App::dragBar(float at) {
    if (barIdx_ < 0 || barIdx_ >= static_cast<int>(bars_.size())) return;
    const auto& b = bars_[static_cast<std::size_t>(barIdx_)];
    const float start = b.horizontal ? b.x : b.y, len = b.horizontal ? b.w : b.h;
    const Rect th = b.horizontal ? ui::scrollThumb(b.y, b.h, b.x, b.w, b.extent, 0, b.max, b.minH) : ui::scrollThumb(b.x, b.w, b.y, b.h, b.extent, 0, b.max, b.minH);
    const float range = std::max(1.0f, len - th.h);
    *b.scroll = std::clamp((at - barGrab_ - start) / range, 0.0f, 1.0f) * b.max;
    if (b.scroll == &view_.scroll || b.scroll == &view_.scrollX) view_.clamp();
    dirty_ = true;
}

}  // namespace syrax
