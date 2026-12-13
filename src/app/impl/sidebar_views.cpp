// SPDX-License-Identifier: MIT
// syrax.app / sidebar_views - background jobs and the sidebar's Search and Git views, laid out and behaving as in Daemon
// (project-wide find and replace; changes, history with the commit graph, branches; changed lines in the editor gutter).
module;
#include <unistd.h>
module syrax.app;
import std;
import darksister.codeview;
import darksister.draw;
import darksister.geometry;
import darksister.git;
import darksister.input;
import darksister.projsearch;
import darksister.util;

using namespace darksister;
namespace fs = std::filesystem;

namespace syrax {

// ------------------------------------------------------------------------------------------------ jobs and helpers

void App::pollJobs() {
    for (std::size_t i = 0; i < jobs_.size();) {
        if (jobs_[i].wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
            auto apply = jobs_[i].get();
            jobs_.erase(jobs_.begin() + static_cast<std::ptrdiff_t>(i));
            if (apply) apply();
            dirty_ = true;
        } else ++i;
    }
}

float App::uiLabel(float x, float y, float h, std::string_view t, Color c, float maxX) {
    auto p = painter();
    return p.label(x, y, h, t, c, maxX);
}

void App::uiLabelC(float cx, float y, float h, std::string_view t, Color c) {
    auto p = painter();
    p.labelCenter(cx, y, h, t, c);
}

void App::fieldPress(LineEdit& t, float textX) {
    const std::size_t pos = ui::caretFromX(font_, t.text, mx_ - textX);
    t.place(pos, win_.shiftDown());
    dirty_ = true;
}

// A text field in Daemon's style: a hairline (the accent when focused) around a near-black well.
void App::drawField(const Rect& r, LineEdit& t, bool focused, std::string_view placeholder, float rightPad) {
    const float s = S();
    fill(r, focused ? theme::accent : Color::rgb(0xffffff, 34), 7 * s);
    fill(r.x + 1, r.y + 1, r.w - 2, r.h - 2, Color::rgb(0x07080a), 6 * s);
    const float x0 = r.x + 10 * s, maxX = r.right() - rightPad;
    std::size_t start = 0;
    const std::size_t cur = std::min(t.cur, t.text.size());
    while (start < cur && uiW(std::string_view(t.text).substr(start, cur - start)) > maxX - x0 - 4 * s) start = utf8Next(t.text, start);
    auto p = painter();
    if (focused) ui::fieldSelection(p, t, start, x0, maxX, r.y + 6 * s, r.h - 12 * s);
    if (t.text.empty()) uiLabel(x0, r.y, r.h, placeholder, theme::lineNum, maxX);
    else uiLabel(x0, r.y, r.h, std::string_view(t.text).substr(start), theme::text, maxX);
    if (focused && caretOn_ && focused_) {
        const float cx = x0 + uiW(std::string_view(t.text).substr(start, cur - start));
        fill(std::round(cx), r.y + 7 * s, std::max(2.0f, std::round(1.4f * s)), r.h - 14 * s, theme::caret);
    }
}

// ------------------------------------------------------------------------------------------------ search

projsearch::Options App::searchOptions() const {
    projsearch::Options o;
    o.query = sQuery_.text; o.matchCase = sCase_; o.wholeWord = sWord_; o.regex = sRegex_;
    o.include = sInclude_.text; o.exclude = sExclude_.text;
    return o;
}

void App::openSearch(bool replace) {
    if (root_.empty()) { setMessage("Open a folder to search in it", false, 2.5f); return; }
    sidebar_ = true; sideView_ = 1;
    if (TextDocument* d = doc(); d && d->hasSelection()) {
        const std::string t = d->selectedText();
        if (!t.empty() && t.find('\n') == std::string::npos && t != sQuery_.text) { sQuery_.set(t); scheduleSearch(); }
    }
    sField_ = replace ? 1 : 0;
    setFocus(Focus::Search);
    sQuery_.selectAll();   // typing starts a new search; arrows keep editing the old one
    if (replace) sReplace_.place(sReplace_.text.size());
    dirty_ = true;
}

void App::rebuildSearchRows() {
    sRows_.clear();
    for (int i = 0; i < static_cast<int>(sRes_.size()); ++i) {
        sRows_.push_back({i, -1});
        if (sRes_[static_cast<std::size_t>(i)].collapsed) continue;
        for (int m = 0; m < static_cast<int>(sRes_[static_cast<std::size_t>(i)].matches.size()); ++m) sRows_.push_back({i, m});
    }
    sRowsDirty_ = false;
}

void App::recountSearch() {
    sTotal_ = 0;
    for (const auto& f : sRes_) sTotal_ += static_cast<int>(f.matches.size());
    sRowsDirty_ = true;
}

void App::startSearch() {
    sPending_ = false;
    const int gen = ++*sGen_;
    sSearched_ = false;
    if (sQuery_.text.empty() || root_.empty()) {
        sRes_.clear(); sTotal_ = 0; sError_.clear(); sBusy_ = false; sTrunc_ = false; sRowsDirty_ = true; sScroll_ = 0;
        dirty_ = true;
        return;
    }
    const projsearch::Options o = searchOptions();
    if (projsearch::Matcher m(o); !m.ok()) {   // typos in a regex are reported, not searched
        sRes_.clear(); sTotal_ = 0; sError_ = m.error(); sBusy_ = false; sTrunc_ = false; sRowsDirty_ = true;
        dirty_ = true;
        return;
    }
    std::map<std::string, std::string> overrides;   // unsaved edits are searched too
    for (const auto& t : tabs_) if (t->doc && !t->path.empty() && t->modified()) overrides[t->path] = t->doc->buf.text();
    sBusy_ = true;
    sError_.clear();
    const fs::path root = root_;
    auto g = sGen_;
    spawn([this, g, gen, root, o, overrides]() -> std::function<void()> {
        auto r = projsearch::run(root, o, overrides, [g, gen] { return g->load() != gen; });
        return [this, g, gen, r = std::move(r)]() mutable {
            if (g->load() != gen) return;   // a newer search superseded this one
            sRes_ = std::move(r.files);
            sTotal_ = r.total; sTrunc_ = r.truncated; sError_ = r.error;
            sBusy_ = false; sSearched_ = true; sRowsDirty_ = true; sScroll_ = 0;
        };
    });
    dirty_ = true;
}

void App::searchOpenMatch(int fi, int mi) {
    if (fi < 0 || fi >= static_cast<int>(sRes_.size())) return;
    const auto& f = sRes_[static_cast<std::size_t>(fi)];
    const int line = mi >= 0 && mi < static_cast<int>(f.matches.size()) ? f.matches[static_cast<std::size_t>(mi)].line : -1;
    if (!openPath(f.path, line)) return;
    if (mi >= 0 && mi < static_cast<int>(f.matches.size())) {
        const auto& m = f.matches[static_cast<std::size_t>(mi)];
        if (TextDocument* d = doc()) { d->select({m.line, m.col}, {m.line, m.col + m.len}); ensureCursorVisible(*d); caret_.doc = nullptr; }
    }
    setFocus(Focus::Editor);
}

void App::searchReplace(int fi, int mi) {
    const projsearch::Options o = searchOptions();
    const std::string with = sReplace_.text;
    int total = 0, files = 0, skipped = 0;
    for (int i = 0; i < static_cast<int>(sRes_.size()); ++i) {
        if (fi >= 0 && i != fi) continue;
        const auto& fr = sRes_[static_cast<std::size_t>(i)];
        const bool unsaved = std::ranges::any_of(tabs_, [&](const auto& t) { return t->path == fr.path && t->modified(); });
        if (unsaved) { ++skipped; continue; }   // never overwrite the user's unsaved edits
        std::set<std::pair<int, int>> only;
        if (mi >= 0) { const auto& m = fr.matches[static_cast<std::size_t>(mi)]; only.insert({m.line, m.col}); }
        else for (const auto& m : fr.matches) only.insert({m.line, m.col});
        const int n = projsearch::replaceInFile(fr.path, o, with, &only);
        if (n > 0) { total += n; ++files; } else if (n < 0) ++skipped;
    }
    reloadChangedFiles();   // open, unmodified files reload right away
    gitNextPoll_ = {};
    std::string msg = std::format("Replaced {} occurrence{} in {} file{}", total, total == 1 ? "" : "s", files, files == 1 ? "" : "s");
    if (skipped > 0) msg += std::format(" ({} skipped: unsaved changes or unreadable)", skipped);
    setMessage(msg, skipped > 0 && total == 0, 4);
    startSearch();
}

void App::searchDismiss(int fi, int mi) {
    if (fi < 0 || fi >= static_cast<int>(sRes_.size())) return;
    auto& f = sRes_[static_cast<std::size_t>(fi)];
    if (mi >= 0 && mi < static_cast<int>(f.matches.size())) f.matches.erase(f.matches.begin() + mi);
    if (mi < 0 || f.matches.empty()) sRes_.erase(sRes_.begin() + fi);
    recountSearch();
    dirty_ = true;
}

bool App::searchKey(const KeyEvent& k) {
    LineEdit* boxes[4] = {&sQuery_, &sReplace_, &sInclude_, &sExclude_};
    auto visible = [&](int i) { return i < 2 || sFilters_; };
    if (k.key == Key::Escape) { setFocus(Focus::Editor); return true; }
    if (k.key == Key::Tab) {
        int n = sField_;
        for (int step = 0; step < 4; ++step) { n = (n + (k.shift ? 3 : 1)) % 4; if (visible(n)) break; }
        sField_ = n;
        return true;
    }
    if (k.key == Key::Enter) {
        if (k.ctrl && sField_ == 1) { searchReplace(-1, -1); return true; }
        startSearch();
        return true;
    }
    if (k.alt && !k.ctrl && k.key == Key::Char) {
        if (k.ch == 'c') { sCase_ = !sCase_; startSearch(); return true; }
        if (k.ch == 'w') { sWord_ = !sWord_; startSearch(); return true; }
        if (k.ch == 'r') { sRegex_ = !sRegex_; startSearch(); return true; }
    }
    if (k.key >= Key::F1) return false;
    if (k.ctrl && !LineEdit::wants(k)) return false;   // application shortcuts keep working
    LineEdit& t = *boxes[std::clamp(sField_, 0, 3)];
    const std::string before = t.text;
    const bool used = t.key(k, [this] { return win_.clipboard(); }, [this](const std::string& c) { win_.setClipboard(c); });
    if (used && t.text != before && sField_ != 1) scheduleSearch();
    return used;
}

void App::searchClick() {
    for (auto it = sHits_.rbegin(); it != sHits_.rend(); ++it) {
        if (!it->r.contains(mx_, my_)) continue;
        switch (it->kind) {
            case 1: case 2: case 3: case 4: {
                sField_ = it->kind - 1;
                setFocus(Focus::Search);
                LineEdit& t = sField_ == 0 ? sQuery_ : sField_ == 1 ? sReplace_ : sField_ == 2 ? sInclude_ : sExclude_;
                fieldPress(t, it->r.x + 10 * S());
                break;
            }
            case 5: sCase_ = !sCase_; startSearch(); sField_ = 0; setFocus(Focus::Search); break;
            case 6: sWord_ = !sWord_; startSearch(); sField_ = 0; setFocus(Focus::Search); break;
            case 7: sRegex_ = !sRegex_; startSearch(); sField_ = 0; setFocus(Focus::Search); break;
            case 8: {
                setFocus(Focus::Search);
                if (sTotal_ == 0) break;
                const auto now = Clock::now();
                if (now - sReplaceArmAt_ < std::chrono::seconds(4)) { sReplaceArmAt_ = {}; searchReplace(-1, -1); }
                else {
                    sReplaceArmAt_ = now;
                    setMessage(std::format("Replace {} occurrence{} with \"{}\"? Click again to confirm", sTotal_, sTotal_ == 1 ? "" : "s", sReplace_.text), false, 4);
                }
                break;
            }
            case 9: sFilters_ = !sFilters_; sField_ = sFilters_ ? 2 : 0; setFocus(Focus::Search); break;
            default: break;
        }
        dirty_ = true;
        return;
    }
    if (!L_.sideList.contains(mx_, my_) || my_ < sResultsTop_) return;
    if (sRowsDirty_) rebuildSearchRows();
    const float rh = L_.rowH;
    const int row = static_cast<int>(std::floor((my_ - sResultsTop_ + sScroll_) / rh));
    if (row < 0 || row >= static_cast<int>(sRows_.size())) return;
    const SRow r = sRows_[static_cast<std::size_t>(row)];
    const float s = S(), bs = std::round(rh - 8 * s);
    const Rect dismiss{L_.side.right() - 10 * s - bs, sResultsTop_ + static_cast<float>(row) * rh - sScroll_ + 4 * s, bs, bs};
    const Rect repl{dismiss.x - 2 * s - bs, dismiss.y, bs, bs};
    if (dismiss.contains(mx_, my_)) { searchDismiss(r.file, r.match); return; }
    if (repl.contains(mx_, my_)) { searchReplace(r.file, r.match); return; }
    if (r.match < 0) { auto& f = sRes_[static_cast<std::size_t>(r.file)]; f.collapsed = !f.collapsed; sRowsDirty_ = true; }
    else searchOpenMatch(r.file, r.match);
    dirty_ = true;
}

void App::drawSearchView() {
    const Rect& sd = L_.side;
    const float s = S(), rh = L_.rowH, fh = std::round(uiH() + 12 * s), gap = std::round(6 * s);
    const int isz = std::max(12, static_cast<int>(std::round(uiH() * 0.95f)));
    sHits_.clear();
    const float x0 = sd.x + 10 * s, w = sd.w - 20 * s;
    float y = L_.sideList.y + 6 * s;
    const Rect qR{x0, y, w, fh};
    y += fh + gap;
    const Rect rR{x0, y, w, fh};
    y += fh + gap;
    Rect iR{}, eR{};
    if (sFilters_) { iR = {x0, y, w, fh}; y += fh + gap; eR = {x0, y, w, fh}; y += fh + gap; }
    const Rect sumR{sd.x, y, sd.w, rh};
    sResultsTop_ = std::round(sumR.bottom() + 2 * s);
    auto p = painter();

    // results first; the field block is painted over rows that scroll beneath it
    if (sRowsDirty_) rebuildSearchRows();
    const float viewH = std::max(0.0f, L_.sideList.bottom() - sResultsTop_);
    sMax_ = std::max(0.0f, static_cast<float>(sRows_.size()) * rh - viewH * 0.5f);
    sScroll_ = std::clamp(sScroll_, 0.0f, sMax_);
    const float sy = std::round(sScroll_);
    const int first = std::max(0, static_cast<int>(std::floor(sy / rh)));
    const int last = std::min(static_cast<int>(sRows_.size()) - 1, static_cast<int>(std::floor((sy + viewH) / rh)));
    const bool hasRepl = !sReplace_.text.empty();
    const float indent = std::round(16 * s);
    for (int i = first; i <= last; ++i) {
        const SRow r = sRows_[static_cast<std::size_t>(i)];
        const auto& f = sRes_[static_cast<std::size_t>(r.file)];
        const float ry = sResultsTop_ + static_cast<float>(i) * rh - sy;
        const Rect rr{sd.x + 6 * s, ry + 1, sd.w - 12 * s, rh - 2};
        const bool hot = L_.sideList.contains(mx_, my_) && my_ >= sResultsTop_ && rr.contains(mx_, my_);
        if (hot) fill(rr, theme::sideHover, 6 * s);
        const float bs = std::round(rh - 8 * s);
        const Rect dismiss{sd.right() - 10 * s - bs, ry + 4 * s, bs, bs};
        const Rect repl{dismiss.x - 2 * s - bs, dismiss.y, bs, bs};
        auto actionIcon = [&](const Rect& b, char32_t g) { ui::iconAction(p, b, g, b.contains(mx_, my_), Color::rgb(0xffffff)); };
        if (r.match < 0) {
            const int cs = std::max(8, static_cast<int>(std::round(isz * 0.55f)));
            icon(sd.x + 12 * s + (indent - static_cast<float>(cs)) / 2, ry + (rh - static_cast<float>(cs)) / 2, cs, f.collapsed ? mdi::ChevronRight : mdi::ChevronDown, theme::dim);
            const float ix = sd.x + 12 * s + indent, iy = ry + (rh - static_cast<float>(isz)) / 2;
            const std::string name = fs::path(f.rel).filename().string();
            drawFileIcon(ix, iy, name, 1);
            const float nx = ix + static_cast<float>(isz) + 8 * s;
            const float rightEdge = hot ? repl.x - 6 * s : sd.right() - 14 * s;
            const float after = uiLabel(nx, ry, rh, name, theme::text, rightEdge - 30 * s);
            const std::string dir = fs::path(f.rel).parent_path().generic_string();
            if (!dir.empty()) uiLabel(after + 8 * s, ry, rh, dir, theme::lineNum, rightEdge - 30 * s);
            if (hot) { actionIcon(repl, 0xF06D4); actionIcon(dismiss, 0xF0156); }
            else ui::countBadge(p, sd.right() - 14 * s, ry, rh, std::to_string(f.matches.size()), theme::dim);
        } else {
            const auto& m = f.matches[static_cast<std::size_t>(r.match)];
            float x = sd.x + 12 * s + indent * 2;
            const float maxX = hot ? repl.x - 6 * s : sd.right() - 14 * s;
            const std::string_view pv = m.preview;
            const std::size_t pc = std::min(static_cast<std::size_t>(std::max(0, m.pcol)), pv.size());
            const std::size_t pl = std::min(static_cast<std::size_t>(m.len), pv.size() - pc);
            const Color base = Color::rgb(0xb9bdc6);
            x = uiLabel(x, ry, rh, pv.substr(0, pc), base, maxX);
            const float mw = uiW(pv.substr(pc, pl));
            if (hasRepl) {
                fill(x, ry + 4 * s, std::min(mw, maxX - x), rh - 8 * s, Color::rgb(0xe06c75, 60), 3 * s);
                const float xe = uiLabel(x, ry, rh, pv.substr(pc, pl), Color::rgb(0xe9a3a8), maxX);
                fill(x, ry + rh / 2, std::max(0.0f, std::min(mw, maxX - x)), std::max(1.0f, std::round(s)), Color::rgb(0xe9a3a8));
                const float nw = uiW(sReplace_.text);
                fill(xe, ry + 4 * s, std::max(0.0f, std::min(nw, maxX - xe)), rh - 8 * s, Color::rgb(0x73c990, 60), 3 * s);
                x = uiLabel(xe, ry, rh, sReplace_.text, Color::rgb(0xa5e0b8), maxX);
            } else {
                fill(x, ry + 4 * s, std::min(mw, maxX - x), rh - 8 * s, Color::rgb(0xe5c07b, 70), 3 * s);
                x = uiLabel(x, ry, rh, pv.substr(pc, pl), Color::rgb(0xffffff), maxX);
            }
            if (pc + pl < pv.size()) uiLabel(x, ry, rh, pv.substr(pc + pl), base, maxX);
            if (hot) { actionIcon(repl, 0xF06D4); actionIcon(dismiss, 0xF0156); }
        }
    }
    if (static_cast<float>(sRows_.size()) * rh > viewH) {
        const float contentH = static_cast<float>(sRows_.size()) * rh;
        p.scrollbar(ui::scrollThumb(sd.right() - 9 * s, 5 * s, sResultsTop_, viewH, contentH + viewH * 0.5f, sy, sMax_, 24 * s));
        regBar(sd.right() - 9 * s, 5 * s, sResultsTop_, viewH, contentH + viewH * 0.5f, sMax_, &sScroll_, 24 * s);
    }

    // inputs and summary (opaque, so results scrolling underneath disappear)
    fill(sd.x, L_.sideList.y, sd.w, sResultsTop_ - L_.sideList.y, theme::sideBg);
    auto chip = [&](float right, const Rect& field, std::string_view label, bool on, int kind) {
        const float cw2 = std::max(uiW(label) + 12 * s, std::round(26 * s));
        const Rect c{right - cw2, field.y + 4 * s, cw2, field.h - 8 * s};
        sHits_.push_back({c, kind});
        if (on) fill(c, theme::accent.alpha(80), 5 * s);
        else if (c.contains(mx_, my_)) fill(c, Color::rgb(0xffffff, 24), 5 * s);
        uiLabelC(c.x + c.w / 2, c.y, c.h, label, on ? Color::rgb(0xffffff) : theme::dim);
        return c.x - 2 * s;
    };
    {
        auto chipW = [&](std::string_view l) { return std::max(uiW(l) + 12 * s, std::round(26 * s)) + 2 * s; };
        const float reserve = chipW(".*") + chipW("ab") + chipW("Aa") + 10 * s;
        sHits_.push_back({qR, 1});
        drawField(qR, sQuery_, keyFocus() == Focus::Search && sField_ == 0, "Search", reserve);
        float rp = qR.right() - 6 * s;
        rp = chip(rp, qR, ".*", sRegex_, 7);
        rp = chip(rp, qR, "ab", sWord_, 6);
        chip(rp, qR, "Aa", sCase_, 5);
    }
    {   // replace-all button docked in the replace field
        const float bw = std::round(fh - 6 * s);
        const Rect b{rR.right() - 3 * s - bw, rR.y + 3 * s, bw, rR.h - 6 * s};
        sHits_.push_back({rR, 2});
        drawField(rR, sReplace_, keyFocus() == Focus::Search && sField_ == 1, "Replace", bw + 12 * s);
        sHits_.push_back({b, 8});
        const bool armed = Clock::now() - sReplaceArmAt_ < std::chrono::seconds(4);
        if (armed) fill(b, theme::accent.alpha(120), 5 * s);
        else if (b.contains(mx_, my_)) fill(b, Color::rgb(0xffffff, 28), 5 * s);
        const int ip = std::max(12, static_cast<int>(std::round(b.h * 0.7f)));
        icon(std::round(b.x + (b.w - static_cast<float>(ip)) / 2), std::round(b.y + (b.h - static_cast<float>(ip)) / 2), ip, 0xF06D4, sTotal_ > 0 ? Color::rgb(0xffffff) : theme::lineNum);
    }
    if (sFilters_) {
        sHits_.push_back({iR, 3}); sHits_.push_back({eR, 4});
        drawField(iR, sInclude_, keyFocus() == Focus::Search && sField_ == 2, "files to include (*.tex, chapters/**)", 10 * s);
        drawField(eR, sExclude_, keyFocus() == Focus::Search && sField_ == 3, "files to exclude", 10 * s);
    }
    std::string sum;
    Color sc = theme::dim;
    if (!sError_.empty()) { sum = sError_; sc = sError_ == "Type to search" ? theme::lineNum : Color::rgb(0xf2777a); }
    else if (sBusy_ || sPending_) sum = "Searching...";
    else if (sSearched_ && sTotal_ == 0) sum = "No results";
    else if (sTotal_ > 0) sum = std::format("{}{} result{} in {} file{}", sTotal_, sTrunc_ ? "+" : "", sTotal_ == 1 ? "" : "s", sRes_.size(), sRes_.size() == 1 ? "" : "s");
    const std::string flt = "Filters";
    const float fw = uiW(flt) + 16 * s;
    const Rect fR{sd.right() - 10 * s - fw, sumR.y + 3 * s, fw, rh - 6 * s};
    sHits_.push_back({fR, 9});
    if (sFilters_) fill(fR, theme::accent.alpha(60), 5 * s);
    else if (fR.contains(mx_, my_)) fill(fR, Color::rgb(0xffffff, 22), 5 * s);
    uiLabelC(fR.x + fR.w / 2, fR.y, fR.h, flt, sFilters_ ? Color::rgb(0xffffff) : theme::dim);
    uiLabel(sd.x + 14 * s, sumR.y, rh, sum, sc, fR.x - 6 * s);
}

// ------------------------------------------------------------------------------------------------ git: state

void App::gitDetect() {
    if (gitDetecting_ || root_.empty()) return;
    gitDetecting_ = true;
    const fs::path dir = root_;
    spawn([this, dir] {
        auto root = git::repoRoot(dir);
        return std::function<void()>([this, root] {
            gitDetecting_ = false;
            gitRoot_ = root;
            gitNextPoll_ = {};
            if (root) gitRefresh();
            else { gitEntries_.clear(); gitFiles_.clear(); gitDirs_.clear(); gitBranch_.clear(); }
        });
    });
}

void App::gitReset() {   // a different project was opened
    gitRoot_.reset();
    gitDocs_.clear();
    gitEntries_.clear(); gitFiles_.clear(); gitDirs_.clear();
    gitBranch_.clear(); gitHead_.clear(); gitUpstream_.clear();
    gitAhead_ = gitBehind_ = 0;
    gitInvalidateLists();
    sRes_.clear(); sRowsDirty_ = true; sTotal_ = 0; sSearched_ = false;
    gitDetect();
}

std::string App::gitRel(const std::string& absPath) const {
    if (!gitRoot_) return {};
    auto r = fs::path(absPath).lexically_relative(*gitRoot_);
    if (r.empty() || *r.begin() == "..") return {};
    return r.string();
}

void App::gitRefresh() {
    if (!gitRoot_ || gitStatusBusy_) return;
    gitStatusBusy_ = true;
    const fs::path root = *gitRoot_;
    spawn([this, root] {
        auto st = git::status(root);
        return std::function<void()>([this, root, st = std::move(st)] {
            gitStatusBusy_ = false;
            if (!st) return;
            const bool headChanged = st->head != gitHead_;
            gitBranch_ = st->branch; gitHead_ = st->head; gitUpstream_ = st->upstream;
            gitAhead_ = st->ahead; gitBehind_ = st->behind;
            gitEntries_ = st->entries;
            gitFiles_.clear();
            gitDirs_.clear();
            for (const auto& e : st->entries) {
                std::string absStr = (root / e.path).lexically_normal().string();
                while (absStr.size() > 1 && absStr.back() == '/') absStr.pop_back();   // untracked folders come with a trailing slash
                const fs::path abs = absStr;
                gitFiles_[abs.string()] = e;
                for (fs::path q = abs.parent_path(); q.string().size() >= root.string().size() && q != q.parent_path(); q = q.parent_path()) {
                    gitDirs_.insert(q.string());
                    if (q == root) break;
                }
            }
            if (headChanged) { for (auto& [d, g] : gitDocs_) { g.headAsked = false; g.headKnown = false; g.hunksVersion = ~0ull; } gitInvalidateLists(); }
            reloadChangedFiles();   // a switch, pull or discard changed files under open tabs
            dirty_ = true;
        });
    });
}

// The lines of an open file that differ from HEAD (the gutter bars): HEAD's text is fetched once per commit, the diff is redone on edits.
void App::gitUpdateDoc(TextDocument& d) {
    if (!gitRoot_) return;
    const Tab* tab = cur();
    if (!tab || tab->doc.get() != &d || tab->path.empty()) return;
    const std::string rel = gitRel(tab->path);
    if (rel.empty()) return;
    GitDoc& g = gitDocs_[&d];
    const fs::path root = *gitRoot_;
    const TextDocument* key = &d;
    if (!g.headAsked) {
        g.headAsked = true;
        spawn([this, root, rel, key] {
            auto head = git::headContent(root, rel);
            return std::function<void()>([this, key, head = std::move(head)]() mutable {
                const bool alive = std::ranges::any_of(tabs_, [&](const auto& t) { return t->doc.get() == key; });
                if (!alive) return;
                GitDoc& gg = gitDocs_[key];
                gg.head = std::move(head);
                gg.headKnown = true;
                gg.hunksVersion = ~0ull;
            });
        });
    }
    if (!g.headKnown) return;
    const std::uint64_t ver = d.buf.version();
    if (g.hunksVersion == ver) return;
    const std::string text = d.buf.text();
    const int n = d.buf.lineCount();
    if (!g.head) g.hunks = {{0, n, 0, 0}};
    else g.hunks = git::diffLines(git::splitLines(*g.head), git::splitLines(text));
    g.kinds.assign(static_cast<std::size_t>(n), 0);
    g.deletedAt.clear();
    for (const auto& h : g.hunks) {
        if (h.removed()) g.deletedAt.push_back(std::min(h.newStart, n));
        else for (int l = h.newStart; l < h.newStart + h.newCount && l < n; ++l) g.kinds[static_cast<std::size_t>(l)] = h.oldCount == 0 ? 1 : 2;
    }
    g.hunksVersion = ver;
    dirty_ = true;
}

void App::gitTick(Clock::time_point now) {
    if (!jobs_.empty()) pollJobs();
    if (sPending_ && now >= sRunAt_) startSearch();   // any folder can be searched, a git repository or not
    if (!gitRoot_) return;
    if (focused_ && now >= gitNextPoll_) { gitNextPoll_ = now + std::chrono::seconds(8); gitRefresh(); }
    if (TextDocument* d = doc()) gitUpdateDoc(*d);
}

void App::gitAction(std::function<git::Result(const fs::path&)> fn, std::string okMsg) {
    if (!gitRoot_) return;
    const fs::path root = *gitRoot_;
    spawn([this, root, fn = std::move(fn), okMsg = std::move(okMsg)] {
        auto r = fn(root);
        return std::function<void()>([this, r = std::move(r), okMsg] {
            if (!r.ok()) {
                const std::string first = r.out.substr(0, r.out.find('\n'));
                setMessage(first.empty() ? "git command failed" : first, true, 5);
            } else if (!okMsg.empty()) setMessage(okMsg, false, 3);
            gitNextPoll_ = {};
            gitRefresh();
        });
    });
}

void App::gitCommit() {
    if (!gitRoot_) return;
    const std::string msg = git::trim(gitMsg_.text);
    const bool anyStaged = std::ranges::any_of(gitEntries_, [](const git::Entry& e) { return e.staged(); });
    if (msg.empty()) { setMessage("Enter a commit message first", true, 2.5f); return; }
    if (!anyStaged) { setMessage("Nothing staged - stage some files first", true, 2.5f); return; }
    gitMsg_ = {};
    const std::string summary = msg.substr(0, msg.find('\n'));
    gitAction([msg](const fs::path& root) { return git::commit(root, msg); }, "Committed: " + summary);
}

bool App::gitMsgKey(const KeyEvent& k) {
    if (k.key == Key::Escape) { setFocus(Focus::Editor); return true; }
    if (k.key == Key::Enter) { gitCommit(); return true; }
    if (k.key >= Key::F1) return false;
    if (k.ctrl && !LineEdit::wants(k)) return false;
    return gitMsg_.key(k, [this] { return win_.clipboard(); }, [this](const std::string& c) { win_.setClipboard(c); });
}

void App::gitOpenEntry(const git::Entry& e) {
    if (!gitRoot_) return;
    const fs::path abs = *gitRoot_ / e.path;
    std::error_code ec;
    if (fs::is_regular_file(abs, ec)) openPath(abs.string());
    else setMessage("File no longer exists: " + e.path, true, 2.5f);
}

void App::gitClick() {
    const GitHit* hit = nullptr;
    for (auto it = gitHits_.rbegin(); it != gitHits_.rend(); ++it)
        if (it->r.contains(mx_, my_)) { hit = &*it; break; }
    if (!hit) return;
    auto entryOf = [&](const GitHit& h) -> const git::Entry* {
        int n = 0;
        for (const auto& e : gitEntries_) {
            if ((h.sec == 0 && !e.staged()) || (h.sec == 1 && !e.unstaged())) continue;
            if (n++ == h.idx) return &e;
        }
        return nullptr;
    };
    switch (hit->kind) {
        case 1: setFocus(Focus::GitMsg); fieldPress(gitMsg_, hit->r.x + 10 * S()); break;
        case 2: gitCommit(); break;
        case 20: case 21: case 22: gitSub_ = hit->kind - 20; gitScroll_ = 0; break;
        case 30: gitAction([](const fs::path& r) { return git::fetch(r); }, "Fetched"); gitInvalidateLists(); break;
        case 31: gitAction([](const fs::path& r) { return git::pull(r); }, "Pulled"); gitInvalidateLists(); break;
        case 32: gitAction([](const fs::path& r) { return git::push(r); }, "Pushed"); break;
        case 40: if (hit->idx >= 0 && hit->idx < static_cast<int>(gitLog_.size())) gitToggleCommit(gitLog_[static_cast<std::size_t>(hit->idx)].hash); break;
        case 41:
            if (hit->sec >= 0 && hit->sec < static_cast<int>(gitLog_.size())) {
                auto it = gitDetails_.find(gitLog_[static_cast<std::size_t>(hit->sec)].hash);
                if (it != gitDetails_.end() && hit->idx < static_cast<int>(it->second.files.size())) {
                    git::Entry e; e.path = it->second.files[static_cast<std::size_t>(hit->idx)].path;
                    gitOpenEntry(e);
                }
            }
            break;
        case 50:
            if (hit->idx >= 0 && hit->idx < static_cast<int>(gitBranches_.size())) {
                const auto& b = gitBranches_[static_cast<std::size_t>(hit->idx)];
                std::string name = b.name;
                if (b.remote) name = name.substr(name.find('/') + 1);   // origin/feature -> feature (git creates the tracking branch)
                gitAction([name](const fs::path& r) { return git::checkout(r, name); }, "Switched to " + name);
                gitInvalidateLists();
            }
            break;
        case 3: gitAction([](const fs::path& r) { return git::stageAll(r); }); break;
        case 4: gitAction([](const fs::path& r) { return git::unstageAll(r); }); break;
        case 10: if (auto* e = entryOf(*hit)) gitOpenEntry(*e); break;
        case 11: if (auto* e = entryOf(*hit)) { const std::string p = e->path; gitAction([p](const fs::path& r) { return git::stage(r, {p}); }); } break;
        case 12: if (auto* e = entryOf(*hit)) { const std::string p = e->path; gitAction([p](const fs::path& r) { return git::unstage(r, {p}); }); } break;
        case 13:
            if (auto* e = entryOf(*hit)) {
                const auto now = Clock::now();
                if (gitDiscardArm_ == e->path && now - gitDiscardAt_ < std::chrono::seconds(4)) {
                    gitDiscardArm_.clear();
                    const git::Entry copy = *e;
                    gitAction([copy](const fs::path& r) { return git::discard(r, copy); }, "Discarded changes to " + copy.path);
                } else {
                    gitDiscardArm_ = e->path;
                    gitDiscardAt_ = now;
                    setMessage("Click again to discard the changes to " + e->path, true, 4);
                }
            }
            break;
        default: break;
    }
    dirty_ = true;
}

void App::buildGraph() {
    gitGraph_.clear();
    gitGraphWidth_ = 1;
    std::vector<std::string> lanes;
    for (const auto& c : gitLog_) {
        GraphRow gr;
        std::vector<int> expecting;
        for (std::size_t j = 0; j < lanes.size(); ++j) if (lanes[j] == c.hash) expecting.push_back(static_cast<int>(j));
        int lane = -1;
        if (!expecting.empty()) lane = expecting.front();
        else {
            for (std::size_t j = 0; j < lanes.size(); ++j) if (lanes[j].empty()) { lane = static_cast<int>(j); break; }
            if (lane < 0) { lane = static_cast<int>(lanes.size()); lanes.emplace_back(); }
        }
        gr.lane = lane;
        gr.hasTop = !expecting.empty();
        for (std::size_t j = 0; j < lanes.size(); ++j)
            if (!lanes[j].empty() && lanes[j] != c.hash) gr.through.push_back(static_cast<int>(j));
        for (std::size_t k = 1; k < expecting.size(); ++k) gr.converge.push_back(expecting[k]);
        for (int j : expecting) lanes[static_cast<std::size_t>(j)].clear();
        for (std::size_t pi = 0; pi < c.parents.size(); ++pi) {
            const std::string& p = c.parents[pi];
            int k = -1;
            for (std::size_t j = 0; j < lanes.size(); ++j) if (lanes[j] == p) { k = static_cast<int>(j); break; }
            if (k < 0) {
                if (pi == 0) k = lane;
                else {
                    for (std::size_t j = 0; j < lanes.size(); ++j) if (lanes[j].empty() && static_cast<int>(j) != lane) { k = static_cast<int>(j); break; }
                    if (k < 0) { k = static_cast<int>(lanes.size()); lanes.emplace_back(); }
                }
                if (static_cast<std::size_t>(k) >= lanes.size()) lanes.resize(static_cast<std::size_t>(k) + 1);
                lanes[static_cast<std::size_t>(k)] = p;
            }
            gr.parentLanes.push_back(k);
        }
        while (!lanes.empty() && lanes.back().empty()) lanes.pop_back();
        int w = std::max(static_cast<int>(lanes.size()), lane + 1);
        for (int j : gr.through) w = std::max(w, j + 1);
        for (int j : gr.parentLanes) w = std::max(w, j + 1);
        gitGraphWidth_ = std::max(gitGraphWidth_, w);
        gitGraph_.push_back(std::move(gr));
    }
}

void App::gitEnsureLoaded() {
    if (!gitRoot_) return;
    const fs::path root = *gitRoot_;
    if (gitSub_ == 1 && !gitLogLoaded_ && !gitLogBusy_) {
        gitLogBusy_ = true;
        spawn([this, root] {
            auto lg = git::log(root, 400);
            return std::function<void()>([this, lg = std::move(lg)]() mutable {
                gitLogBusy_ = false;
                gitLog_ = std::move(lg);
                gitLogLoaded_ = true;
                buildGraph();
            });
        });
    }
    if (gitSub_ == 2 && !gitBranchesLoaded_ && !gitBranchesBusy_) {
        gitBranchesBusy_ = true;
        spawn([this, root] {
            auto br = git::branches(root);
            return std::function<void()>([this, br = std::move(br)]() mutable {
                gitBranchesBusy_ = false;
                gitBranches_ = std::move(br);
                gitBranchesLoaded_ = true;
            });
        });
    }
}

void App::gitToggleCommit(const std::string& hash) {
    if (gitExpanded_ == hash) { gitExpanded_.clear(); return; }
    gitExpanded_ = hash;
    if (gitDetails_.contains(hash) || !gitRoot_) return;
    gitDetails_[hash] = {};
    const fs::path root = *gitRoot_;
    spawn([this, root, hash] {
        auto card = git::commitCard(root, hash);
        auto files = git::commitFiles(root, hash);
        return std::function<void()>([this, hash, card = std::move(card), files = std::move(files)]() mutable {
            auto& d = gitDetails_[hash];
            d.card = std::move(card);
            d.files = std::move(files);
            d.ready = true;
        });
    });
}

// ------------------------------------------------------------------------------------------------ git: drawing

void App::gLine(float x0, float y0, float x1, float y1, Color c, float w) {
    if (x0 == x1) { fill(x0 - w / 2, std::min(y0, y1), w, std::abs(y1 - y0) + 0.5f, c); return; }
    const float len = std::max(std::abs(x1 - x0), std::abs(y1 - y0));
    const int n = std::max(2, static_cast<int>(len / (w * 0.6f)));
    for (int i = 0; i <= n; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(n);
        fill(x0 + (x1 - x0) * t - w / 2, y0 + (y1 - y0) * t - w / 2, w, w, c, w / 2);
    }
}

void App::drawGitChanges(const Rect& body) {
    const float s = S();
    auto p = painter();
    std::vector<const git::Entry*> staged, changes;
    for (const auto& e : gitEntries_) {
        if (e.staged()) staged.push_back(&e);
        if (e.unstaged()) changes.push_back(&e);
    }
    const int isz = std::max(12, static_cast<int>(std::round(uiH() * 0.95f)));
    const float top = std::round(58 * s), rowH = std::round(lh() + 8 * s), headH = std::round(lh() + 12 * s);
    const float listH = std::max(0.0f, body.h - top);
    const float contentH = (staged.empty() ? 0 : headH + static_cast<float>(staged.size()) * rowH) + (changes.empty() ? 0 : headH + static_cast<float>(changes.size()) * rowH);
    gitMax_ = std::max(0.0f, contentH - listH + 8 * s);
    gitScroll_ = std::clamp(gitScroll_, 0.0f, gitMax_);
    float y = body.y + top - std::round(gitScroll_);

    auto section = [&](const char* title, const std::vector<const git::Entry*>& list, int sec) {
        if (list.empty()) return;
        const float hy = y;
        uiLabel(body.x + 14 * s, hy, headH, std::format("{}  {}", title, list.size()), theme::dim);
        const std::string btn = sec == 0 ? "Unstage All" : "Stage All";
        const float bw = uiW(btn) + 18 * s;
        const Rect br{body.right() - bw - 14 * s, hy + 3 * s, bw, headH - 6 * s};
        const bool bh = hy + headH > body.y + top && br.contains(mx_, my_);
        if (hy >= body.y + top - 1) { gitHits_.push_back({br, sec == 0 ? 4 : 3, sec, 0}); if (bh) fill(br, Color::rgb(0xffffff, 26), 6 * s); }
        uiLabelC(br.x + br.w / 2, br.y, br.h, btn, bh ? theme::text : theme::dim);
        y += headH;
        int idx = 0;
        for (const git::Entry* e : list) {
            const Rect row{body.x + 6 * s, y, body.w - 12 * s, rowH - 2 * s};
            const bool visible = y + rowH > body.y + top && y < body.bottom();
            if (visible) {
                const bool inside = y >= body.y + top - 1;
                const bool hot = inside && row.contains(mx_, my_);
                if (inside) gitHits_.push_back({row, 10, sec, idx});
                if (hot) fill(row, Color::rgb(0xffffff, 16), 7 * s);
                const fs::path pth(e->path);
                drawFileIcon(row.x + 10 * s, row.y + (row.h - static_cast<float>(isz)) / 2, pth.filename().string(), 1);
                float x = row.x + 10 * s + static_cast<float>(isz) + 10 * s;
                const char ch = e->x == '?' ? 'U' : (e->conflicted() ? '!' : (sec == 0 ? e->x : (e->y != ' ' ? e->y : e->x)));
                const Color lc = gitLetterColor(ch);
                x = uiLabel(x, row.y, row.h, pth.filename().string(), lc.mix(theme::text, 0.55f));
                if (pth.has_parent_path()) uiLabel(x + 10 * s, row.y, row.h, pth.parent_path().string(), theme::lineNum, row.right() - 110 * s);
                float rx = row.right() - 12 * s;
                const std::string letter(1, ch);
                rx -= uiW(letter);
                uiLabel(rx, row.y, row.h, letter, lc);
                if (hot) {   // row actions
                    const float bs = std::round(row.h - 4 * s);
                    auto act = [&](int kind, char32_t glyph) {
                        rx -= bs + 6 * s;
                        const Rect ar{rx, row.y + 2 * s, bs, bs};
                        gitHits_.push_back({ar, kind, sec, idx});
                        const bool ah = ar.contains(mx_, my_);
                        if (ah) fill(ar, Color::rgb(0xffffff, 40), 6 * s);
                        const int ip = std::max(12, static_cast<int>(std::round(bs * 0.62f)));
                        icon(ar.x + (bs - static_cast<float>(ip)) / 2, ar.y + (bs - static_cast<float>(ip)) / 2, ip, glyph, ah ? Color::rgb(0xffffff) : theme::dim);
                    };
                    if (sec == 0) act(12, 0xF0374);
                    else { act(11, 0xF0415); act(13, 0xF054C); }
                }
            }
            y += rowH;
            ++idx;
        }
    };
    section("Staged Changes", staged, 0);
    section("Changes", changes, 1);
    if (gitEntries_.empty()) uiLabel(body.x + 14 * s, body.y + top, rowH, "No changes - the working tree is clean", theme::lineNum);

    // commit box (drawn last so scrolled rows disappear beneath it)
    fill(body.x, body.y, body.w, top - 2 * s, theme::sideBg);
    const float bw = std::round(96 * s);
    const Rect field{body.x + 12 * s, body.y + 10 * s, body.w - 24 * s - bw - 10 * s, std::round(34 * s)};
    gitHits_.push_back({field, 1, 0, 0});
    drawField(field, gitMsg_, keyFocus() == Focus::GitMsg, gitBranch_.empty() || body.w < 520 * s ? "Commit message" : "Commit message  (Enter to commit to " + gitBranch_ + ")", 10 * s);
    const Rect cb{field.right() + 10 * s, field.y, bw, field.h};
    gitHits_.push_back({cb, 2, 0, 0});
    const bool ready = !staged.empty() && !git::trim(gitMsg_.text).empty();
    const bool chot = cb.contains(mx_, my_);
    fill(cb, ready ? (chot ? theme::accent.mix(Color::rgb(0xffffff), 0.14f) : theme::accent) : Color::rgb(0xffffff, chot ? 40 : 26), 9 * s);
    uiLabelC(cb.x + cb.w / 2, cb.y, cb.h, "Commit", ready ? Color::rgb(0x1a1208) : theme::dim);
    (void)p;
}

void App::drawGitHeader(const Rect& body, float headH, float buttonsY) {
    const float s = S();
    auto gp = painter();
    const auto tabRects = ui::pillTabs(gp, body.x + 10 * s, body.y, headH, {"Changes", "History", "Branches"}, gitSub_, (body.w < 560 * s ? 12 : 24), mx_, my_, theme::text, theme::dim);
    for (std::size_t i = 0; i < tabRects.size(); ++i) gitHits_.push_back({tabRects[i], 20 + static_cast<int>(i), 0, 0});
    float rx = body.right() - 10 * s;
    struct B { int kind; char32_t icon; std::string label; };
    const std::array<B, 3> bs = {{{32, 0xF005D, gitAhead_ ? std::format("Push {}", gitAhead_) : std::string("Push")},
                                  {31, 0xF0045, gitBehind_ ? std::format("Pull {}", gitBehind_) : std::string("Pull")},
                                  {30, 0xF04E6, "Fetch"}}};
    const bool compact = true;   // the sidebar is narrow: icons only
    for (const auto& b : bs) {
        const int ip = std::max(12, static_cast<int>(std::round(uiH() * 0.95f)));
        const float w = compact ? static_cast<float>(ip) + 14 * s : uiW(b.label) + static_cast<float>(ip) + 28 * s;
        const Rect r{rx - w, body.y + buttonsY + 5 * s, w, headH - 10 * s};
        gitHits_.push_back({r, b.kind, 0, 0});
        ui::toolButton(gp, r, b.icon, b.label, compact, r.contains(mx_, my_), theme::dim, theme::text);
        rx -= w + 6 * s;
    }
}

void App::drawGitHistory(const Rect& body) {
    const float s = S();
    if (!gitLogLoaded_ || gitLog_.empty()) { uiLabel(body.x + 14 * s, body.y, lh() * 1.5f, gitLogBusy_ || !gitLogLoaded_ ? "Loading history..." : "No commits yet", theme::lineNum); return; }
    const float rowH = std::round(lh() + 10 * s), lane = std::round(14 * s);
    const bool narrow = body.w < 520 * s;
    const int showLanes = std::min(gitGraphWidth_, narrow ? 5 : 9);
    const float gw = static_cast<float>(showLanes) * lane + 12 * s;
    const std::int64_t now = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();
    const float detailLine = std::round(lh() + 2 * s);
    auto p = painter();

    float total = 0;
    for (const auto& c : gitLog_) {
        total += rowH;
        if (c.hash == gitExpanded_) {
            auto it = gitDetails_.find(c.hash);
            total += (it == gitDetails_.end() || !it->second.ready ? 1.0f : static_cast<float>(it->second.card.size() + it->second.files.size())) * detailLine + 8 * s;
        }
    }
    gitMax_ = std::max(0.0f, total - body.h + 8 * s);
    gitScroll_ = std::clamp(gitScroll_, 0.0f, gitMax_);

    float y = body.y - std::round(gitScroll_);
    const auto laneX = [&](int l) { return body.x + 16 * s + static_cast<float>(std::min(l, showLanes - 1)) * lane; };
    for (std::size_t i = 0; i < gitLog_.size(); ++i) {
        const auto& c = gitLog_[i];
        const GraphRow& gr = gitGraph_[i];
        const bool expanded = c.hash == gitExpanded_;
        float extra = 0;
        const GitDetail* det = nullptr;
        if (expanded) {
            auto it = gitDetails_.find(c.hash);
            if (it != gitDetails_.end()) det = &it->second;
            extra = (det && det->ready ? static_cast<float>(det->card.size() + det->files.size()) : 1.0f) * detailLine + 8 * s;
        }
        const float rowTotal = rowH + extra;
        if (y + rowTotal < body.y) { y += rowTotal; continue; }
        if (y > body.bottom()) break;
        const Rect row{body.x + 4 * s, y, body.w - 8 * s, rowH - 1};
        const bool inside = y >= body.y - 1;
        if (inside) gitHits_.push_back({row, 40, 0, static_cast<int>(i)});
        const bool hot = row.contains(mx_, my_) || expanded;
        if (hot) fill(row, Color::rgb(0xffffff, expanded ? 20 : 12), 7 * s);

        const float yc = y + rowH / 2, yb = y + rowTotal;
        const float lw = std::max(1.5f, std::round(1.8f * s));
        for (int j : gr.through) gLine(laneX(j), y, laneX(j), yb, laneColor(j), lw);
        if (gr.hasTop) gLine(laneX(gr.lane), y, laneX(gr.lane), yc, laneColor(gr.lane), lw);
        for (int j : gr.converge) gLine(laneX(j), y, laneX(gr.lane), yc, laneColor(j), lw);
        for (int pl : gr.parentLanes) {
            gLine(laneX(gr.lane), yc, laneX(pl), y + rowH, laneColor(pl), lw);
            if (extra > 0) gLine(laneX(pl), y + rowH, laneX(pl), yb, laneColor(pl), lw);
        }
        const bool isHead = c.hash == gitHead_;
        const float nr = std::round((isHead ? 5.5f : 4.5f) * s);
        fill(laneX(gr.lane) - nr - (isHead ? s : 0), yc - nr - (isHead ? s : 0), 2 * (nr + (isHead ? s : 0)), 2 * (nr + (isHead ? s : 0)), isHead ? Color::rgb(0xffffff) : theme::sideBg, nr + s);
        fill(laneX(gr.lane) - nr + s, yc - nr + s, 2 * nr - 2 * s, 2 * nr - 2 * s, laneColor(gr.lane), nr);

        float x = body.x + gw + 8 * s;
        const float right = row.right() - 12 * s;
        float rx = right;
        if (!narrow) {
            rx -= uiW(c.shortHash);
            uiLabel(rx, y, rowH, c.shortHash, theme::lineNum);
        }
        std::string when = git::relativeTime(c.time, now);
        if (narrow) {   // "3 days ago" -> "3d"
            const auto sp = when.find(' ');
            when = when == "just now" || sp == std::string::npos ? "now" : when.substr(0, sp) + when.substr(sp + 1, 1);
        }
        rx -= uiW(when) + (narrow ? 0.0f : 16 * s);
        uiLabel(rx, y, rowH, when, theme::lineNum);
        if (!narrow) {
            const float ww = std::min(uiW(c.author), 150 * s);
            rx -= ww + 16 * s;
            uiLabel(rx, y, rowH, c.author, theme::dim, rx + ww);
        }
        const float textMax = rx - 12 * s;
        for (std::size_t q = 0; q < c.refs.size() && !c.refs.empty();) {
            auto e = c.refs.find(", ", q);
            if (e == std::string::npos) e = c.refs.size();
            std::string ref = c.refs.substr(q, e - q);
            q = e + 2;
            Color rc = Color::rgb(0x61afef);   // remote branch
            bool head = false;
            if (ref.starts_with("HEAD -> ")) { ref = ref.substr(8); head = true; rc = theme::accent.mix(Color::rgb(0xffffff), 0.1f); }
            else if (ref.starts_with("tag: ")) { ref = ref.substr(5); rc = Color::rgb(0xe5c07b); }
            else if (ref == "HEAD") rc = Color::rgb(0xffffff);
            else if (ref.find('/') == std::string::npos) rc = Color::rgb(0x73c990);   // local branch
            if (x + uiW(ref) + 20 * s < textMax) ui::tintChip(p, x, y, rowH, (head ? "\xE2\x97\x8F " : "") + ref, rc);
        }
        uiLabel(x, y, rowH, c.subject, expanded ? theme::text : Color::rgb(0xc4c8d0), textMax);

        if (expanded) {
            float dy = y + rowH + 4 * s;
            const float dx = body.x + gw + 8 * s;
            if (!det || !det->ready) uiLabel(dx, dy, detailLine, "Loading...", theme::lineNum);
            else {
                for (const auto& l : det->card) { uiLabel(dx, dy, detailLine, l, l.starts_with("commit ") ? theme::lineNum : theme::dim, right); dy += detailLine; }
                int fi = 0;
                for (const auto& f : det->files) {
                    const Rect fr{dx - 4 * s, dy, right - dx + 8 * s, detailLine};
                    if (dy >= body.y - 1 && dy + detailLine <= body.bottom() + 1) gitHits_.push_back({fr, 41, static_cast<int>(i), fi});
                    if (fr.contains(mx_, my_)) fill(fr, Color::rgb(0xffffff, 14), 5 * s);
                    const Color fc = gitLetterColor(f.status == 'A' ? 'A' : f.status == 'D' ? 'D' : f.status == 'R' ? 'R' : 'M');
                    uiLabel(dx, dy, detailLine, std::string(1, f.status), fc);
                    uiLabel(dx + 22 * s, dy, detailLine, f.path, theme::text, right);
                    dy += detailLine;
                    ++fi;
                }
            }
        }
        y += rowTotal;
    }
}

void App::drawGitBranches(const Rect& body) {
    const float s = S();
    auto p = painter();
    if (!gitBranchesLoaded_) { uiLabel(body.x + 14 * s, body.y, lh() * 1.5f, "Loading branches...", theme::lineNum); return; }
    const float rowH = std::round(lh() + 10 * s), headH = std::round(lh() + 12 * s);
    std::vector<int> local, remote;
    for (std::size_t i = 0; i < gitBranches_.size(); ++i) (gitBranches_[i].remote ? remote : local).push_back(static_cast<int>(i));
    const float total = (local.empty() ? 0 : headH + static_cast<float>(local.size()) * rowH) + (remote.empty() ? 0 : headH + static_cast<float>(remote.size()) * rowH);
    gitMax_ = std::max(0.0f, total - body.h + 8 * s);
    gitScroll_ = std::clamp(gitScroll_, 0.0f, gitMax_);
    float y = body.y - std::round(gitScroll_);
    const Color green = Color::rgb(0x73c990);
    auto section = [&](const char* title, const std::vector<int>& list) {
        if (list.empty()) return;
        uiLabel(body.x + 14 * s, y, headH, std::format("{}  {}", title, list.size()), theme::dim);
        y += headH;
        for (int bi : list) {
            const auto& b = gitBranches_[static_cast<std::size_t>(bi)];
            const Rect row{body.x + 6 * s, y, body.w - 12 * s, rowH - 2 * s};
            if (y + rowH > body.y && y < body.bottom()) {
                const bool inside = y >= body.y - 1;
                const bool hot = row.contains(mx_, my_);
                if (hot) fill(row, Color::rgb(0xffffff, 16), 7 * s);
                const int ip = std::max(12, static_cast<int>(std::round(uiH() * 0.95f)));
                icon(row.x + 10 * s, row.y + (row.h - static_cast<float>(ip)) / 2, ip, 0xF062C, b.current ? green : theme::dim);
                float x = uiLabel(row.x + 10 * s + static_cast<float>(ip) + 8 * s, row.y, row.h, b.name, b.current ? green : theme::text);
                if (b.current) { float cx = x + 10 * s; ui::tintChip(p, cx, row.y, row.h, "current", green); x = cx; }
                else if (!b.upstream.empty() && row.w > 300 * s) { x += 10 * s; uiLabel(x, row.y, row.h, "\xE2\x86\x92 " + b.upstream, theme::lineNum); }
                float rx = row.right() - 12 * s;
                if (hot && !b.current && inside) {
                    const float bw = uiW("Checkout") + 20 * s;
                    const Rect br{rx - bw, row.y + 2 * s, bw, row.h - 4 * s};
                    gitHits_.push_back({br, 50, 0, bi});
                    const bool bh = br.contains(mx_, my_);
                    fill(br, bh ? theme::accent.mix(Color::rgb(0xffffff), 0.12f) : theme::accent, 7 * s);
                    uiLabelC(br.x + br.w / 2, br.y, br.h, "Checkout", Color::rgb(0x1a1208));
                }
            }
            y += rowH;
        }
    };
    section("Local", local);
    section("Remote", remote);
    if (gitBranches_.empty()) uiLabel(body.x + 14 * s, body.y, lh() * 1.5f, "No branches", theme::lineNum);
}

void App::drawGitView() {
    const float s = S();
    const Rect body = L_.sideList;
    gitHits_.clear();
    if (!gitRoot_) {
        uiLabel(body.x + 14 * s, body.y + 8 * s, uiH() + 6 * s, "Not a git repository", theme::dim);
        uiLabel(body.x + 14 * s, body.y + 8 * s + uiH() + 8 * s, uiH() + 6 * s, "Run `git init` in the project folder.", theme::lineNum, body.right() - 8 * s);
        return;
    }
    gitEnsureLoaded();
    const float headH = std::round(uiH() + 20 * s);
    // fetch / pull / push go on a row of their own when the sidebar is too narrow to hold them beside the three tabs
    const float tabsW = uiW("Changes") + uiW("History") + uiW("Branches") + 3 * 12 * s + 2 * 4 * s + 10 * s;
    const float buttonsW = 3 * (std::max(12.0f, std::round(uiH() * 0.95f)) + 14 * s) + 2 * 6 * s + 10 * s;
    const float buttonsY = body.w < 560 * s && tabsW + buttonsW > body.w ? headH - std::round(6 * s) : 0;
    const float allH = headH + buttonsY;
    const Rect content{body.x, body.y + allH, body.w, std::max(0.0f, body.h - allH)};
    if (gitSub_ == 0) drawGitChanges(content);
    else if (gitSub_ == 1) drawGitHistory(content);
    else drawGitBranches(content);
    fill(body.x, body.y, body.w, allH, theme::sideBg);   // the header covers rows scrolled beneath it
    drawGitHeader(body, headH, buttonsY);
}

}  // namespace syrax
