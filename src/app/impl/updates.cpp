// SPDX-License-Identifier: MIT
// syrax.app / updates - finding out that a newer Syrax exists and installing it the way this copy was installed (darksister.update).
// A chip at the right end of the status bar, a toast once per version, and a dialog: what is new, how it will be installed, progress,
// restart. Nothing is installed without a click. The same check and install run from a terminal: syrax --check-update / --update.
module;
#include <unistd.h>
module syrax.app;
import std;
import darksister.draw;
import darksister.geometry;
import darksister.process;
import darksister.util;
import darksister.widgets;
import darksister.controls;
import darksister.dialog;

using namespace darksister;
namespace fs = std::filesystem;
namespace up = darksister::update;

namespace syrax {

void configureUpdates() {
    up::configure({.name = "Syrax", .id = "syrax", .repo = "fus0g/syrax", .package = "syrax", .appImage = "Syrax", .flatpakId = "io.github.fus0g.Syrax",
                   .envPrefix = "SYRAX", .gentooDir = "/opt/syrax/", .gentooPackage = "app-text/syrax-bin", .guixPackage = "syrax"});
}

// syrax --check-update / --update [--yes]. Exit codes: 0 up to date (or updated), 10 an update is available (--check-update),
// 3 this copy cannot update itself, 4 the install command needs a terminal, 1 an error.
int updateCli(bool install, bool yes) {
    configureUpdates();
    const auto inst = up::detectHere();
    const std::string current = SYRAX_VERSION_FULL;
    std::println("Syrax {} - {}{}", current, up::formatLabel(inst.format), inst.distro.empty() ? std::string() : " on " + inst.distro);
    const auto check = up::checkLatest(current);
    if (!check.ok) { std::println(std::cerr, "syrax: {}", check.error); return 1; }
    const auto& rel = check.release;
    if (!check.newer) { std::println("Up to date (the latest release is {}).", rel.version); return 0; }
    std::println("Update available: {} -> {}", current, rel.version);
    for (const auto& n : up::noteLines(rel.notes)) std::println("  - {}", n);
    if (!install) { std::println("Run `syrax --update` to install it."); return 10; }
    if (!inst.selfUpdate) { std::println("Syrax cannot install this update itself. {}\nRelease page: {}", inst.note, rel.page); return 3; }
    const auto asset = up::pickAsset(rel, inst.format);
    if (!asset) { std::println(std::cerr, "syrax: release {} has no file for this installation", rel.version); return 1; }
    if (!yes) {
        std::print("Install {} now? [y/N] ", rel.version);
        std::string line;
        if (!std::getline(std::cin, line) || (line != "y" && line != "Y" && line != "yes")) { std::println("Not installing."); return 0; }
    }
    toolchain::Progress progress;
    std::atomic<int> step{0};
    std::println("Downloading {} ...", asset->name);
    const auto dl = up::download(*asset, progress, &step);
    if (!dl.ok) { std::println(std::cerr, "syrax: {}", dl.error); return 1; }
    std::println("Checksum ok. Installing ...");
    const auto how = ::geteuid() == 0 ? up::Elevation::Direct : (::isatty(0) ? up::Elevation::Sudo : up::Elevation::Pkexec);
    const auto res = up::apply(inst, dl.file, rel.version, how);
    if (res.needsTerminal) { std::println("Run this in a terminal:\n  {}", res.command); return 4; }
    if (!res.ok) { std::println(std::cerr, "syrax: {}\n{}", res.error, res.log); return 1; }
    std::println("Updated to {}. Start Syrax again to use it.", rel.version);
    return 0;
}

// ------------------------------------------------------------------------------------------------ in the window

void App::updatesTick(Clock::time_point now) {
    if (!opt_.screenshot.empty() || !checkUpdates_ || upState_ != UpState::Idle || now < upNext_) return;
    updatesCheck(false);
}

void App::updatesCheck(bool manual) {
    if (upState_ == UpState::Checking || upState_ == UpState::Downloading || upState_ == UpState::Installing) { if (manual) openDialog(DialogKind::Update); return; }
    if (!manual && std::getenv("SYRAX_NO_UPDATE_CHECK")) return;
    upInst_ = up::detectHere();
    if (!manual && upInst_.format == up::Format::Source) { upNext_ = Clock::now() + std::chrono::hours(24 * 365); return; }   // development builds do not ask
    upState_ = UpState::Checking;
    upError_.clear();
    if (manual) openDialog(DialogKind::Update);
    spawn([this, manual] {
        auto c = up::checkLatest(SYRAX_VERSION_FULL);
        return std::function<void()>([this, manual, c = std::move(c)]() mutable {
            upNext_ = Clock::now() + std::chrono::hours(6);
            dirty_ = true;
            if (!c.ok) { upState_ = UpState::Idle; upError_ = c.error; return; }
            upRel_ = std::move(c.release);
            if (!c.newer) { upState_ = UpState::Idle; upUpToDate_ = true; return; }
            upUpToDate_ = false;
            if (!manual && upRel_->version == upSkipped_) { upState_ = UpState::Idle; return; }
            upState_ = UpState::Available;
            if (upToastFor_ != upRel_->version) {   // once per version
                upToastFor_ = upRel_->version;
                setMessage("Syrax " + upRel_->version + " is available: click Update in the status bar", false, 12);
            }
        });
    });
}

void App::updatesInstall() {
    if (upState_ != UpState::Available || !upRel_) return;
    const auto asset = up::pickAsset(*upRel_, upInst_.format);
    if (!asset || !upInst_.selfUpdate) { upError_ = "This release has no file for this installation."; upState_ = UpState::Failed; return; }
    upProg_ = std::make_shared<toolchain::Progress>();
    upState_ = UpState::Downloading;
    upError_.clear();
    upCommand_.clear();
    spawn([this, asset = *asset, inst = upInst_, version = upRel_->version, prog = upProg_] {
        std::atomic<int> step{0};
        auto dl = up::download(asset, *prog, &step);
        up::Applied res;
        if (dl.ok) {
            prog->setPhase("Installing");
            res = up::apply(inst, dl.file, version, ::geteuid() == 0 ? up::Elevation::Direct : up::Elevation::Pkexec);
        }
        return std::function<void()>([this, dl = std::move(dl), res = std::move(res)]() {
            dirty_ = true;
            if (!dl.ok) { upState_ = UpState::Failed; upError_ = dl.error; return; }
            if (res.needsTerminal) { upState_ = UpState::Failed; upCommand_ = res.command; upError_ = "No password prompt is available. Run this in a terminal:"; return; }
            if (!res.ok) { upState_ = UpState::Failed; upError_ = res.error; return; }
            upState_ = UpState::Done;
        });
    });
    upState_ = UpState::Downloading;
}

void App::updatesRestart() {
    if (upState_ != UpState::Done) return;
    saveSettings();
    for (auto& t : tabs_) if (t->doc && t->modified() && !t->path.empty()) saveTab(static_cast<int>(&t - tabs_.data()));
    ProcessOptions o;
    o.argv = {"setsid", "-f", up::restartProgram(upInst_)};
    if (const auto r = Process::runCapture(o, 5000); !r.error.empty()) { upError_ = "Cannot start the new version: " + r.error; upState_ = UpState::Failed; return; }
    running_ = false;
}

void App::updatesClick(int id) {
    switch (id) {
        case BUpdInstall: updatesInstall(); break;
        case BUpdRestart: updatesRestart(); break;
        case BUpdSkip: if (upRel_) upSkipped_ = upRel_->version; upState_ = UpState::Idle; saveSettings(); closeDialog(); break;
        case BUpdRetry: upState_ = upRel_ && upRel_->version != SYRAX_VERSION ? UpState::Available : UpState::Idle; updatesCheck(true); break;
        case BUpdPage: if (upRel_ && !upRel_->page.empty()) { ProcessOptions o; o.argv = {"xdg-open", upRel_->page}; Process::runCapture(o, 3000); } break;
        case BUpdCopy: if (!upCommand_.empty()) { win_.setClipboard(upCommand_); setMessage("Command copied", false, 3); } break;
        case BUpdAuto: checkUpdates_ = !checkUpdates_; saveSettings(); break;
        case BDlgOk: case -1: closeDialog(); break;
        default: break;
    }
}

void App::drawUpdateDialog(const Rect& area) {
    const float s = S();
    auto p = painter();
    const bool busy = upState_ == UpState::Downloading || upState_ == UpState::Installing;
    const Rect r = ui::modalPanel(hits_, area, s, 600, 380);
    p.fill(r, dstyle_.mainBg, std::round(14 * s));
    dl_.ring(font_, r.x, r.y, r.w, r.h, theme::pillEdge, std::round(14 * s), std::max(1.0f, std::round(0.8f * s)));
    const float lx = r.x + std::round(26 * s), right = r.right() - std::round(26 * s), w = right - lx;
    float y = r.y + std::round(22 * s);
    const float lh2 = uiH() + 4 * s;
    auto line = [&](const std::string& t, Color c) { for (const auto& l : p.wrap(t, w)) { p.label(lx, y, lh2, l, c); y += lh2; } };
    const bool avail = upRel_ && upState_ != UpState::Idle && upState_ != UpState::Checking;
    p.label(lx, y, uiH(), upState_ == UpState::Done ? "Update installed" : avail ? "Update available" : "Updates", theme::text);
    y += uiH() + std::round(8 * s);
    if (upState_ == UpState::Checking) line("Checking GitHub for a newer version...", theme::dim);
    else if (upState_ == UpState::Idle && upError_.empty() && upUpToDate_) line("Syrax " + std::string(SYRAX_VERSION_FULL) + " is up to date.", theme::dim);
    else if (upState_ == UpState::Idle && !upError_.empty()) line(upError_, Color::rgb(0xe06c75));
    else if (avail) {
        line(std::format("Syrax {} is available. You have {}.", upRel_->version, SYRAX_VERSION_FULL), theme::dim);
        y += std::round(6 * s);
        for (const auto& n : up::noteLines(upRel_->notes, 6, 90)) {
            p.label(lx, y, lh2, "\xE2\x80\xA2", theme::accent);
            for (const auto& l : p.wrap(n, w - 18 * s)) { p.label(lx + 18 * s, y, lh2, l, theme::text.mix(theme::dim, 0.25f)); y += lh2; }
        }
        y += std::round(8 * s);
        if (upInst_.selfUpdate) line("It installs as a " + up::formatLabel(upInst_.format) + (upInst_.distro.empty() ? "" : " on " + upInst_.distro) + (upInst_.format == up::Format::AppImage ? " (the file is replaced; the old one is kept as .old)." : ", with your password in the system's prompt."), theme::lineNum);
        else line(upInst_.note.empty() ? "This copy cannot update itself: open the release page." : upInst_.note, theme::lineNum);
    }
    if (busy && upProg_) {
        y += std::round(10 * s);
        const long long done = upProg_->done, total = upProg_->total;
        const std::string phase = upProg_->getPhase();
        const bool dlPhase = total > 0 && phase.starts_with("Downloading");
        const std::string text = dlPhase ? std::format("Downloading {:.1f} / {:.1f} MB", static_cast<double>(done) / 1e6, static_cast<double>(total) / 1e6) : phase.empty() ? "Starting..." : phase + "...";
        p.label(lx, y, lh2, text, theme::dim);
        y += lh2 + std::round(4 * s);
        const float barH = std::round(6 * s);
        fill(lx, y, w, barH, Color::rgb(0xffffff, 28), barH / 2);
        const float frac = dlPhase ? std::clamp(static_cast<float>(done) / static_cast<float>(total), 0.0f, 1.0f) : 0.97f;
        fill(lx, y, std::max(barH, w * frac), barH, theme::accent, barH / 2);
    }
    if (upState_ == UpState::Failed) {
        y += std::round(8 * s);
        line(upError_, Color::rgb(0xe06c75));
        if (!upCommand_.empty()) {
            y += std::round(4 * s);
            const float ch = std::round(40 * s);
            fill(lx, y, w, ch, Color::rgb(0x07080a), 8 * s);
            p.label(lx + 14 * s, y, ch, p.fit(upCommand_, w - 28 * s), theme::accent.mix(Color::rgb(0xffffff), 0.3f), right - 14 * s);
        }
    }
    if (upState_ == UpState::Done) line("Restart Syrax to use " + (upRel_ ? upRel_->version : std::string("the new version")) + ". Open files and tabs come back.", theme::dim);

    const float bh = std::round(uiH() + 16 * s), by = r.bottom() - bh - std::round(18 * s), bw = std::round(130 * s);
    float bx = right;
    auto btn = [&](const char* label, int id, bool primary, float width = 0) { const float ww = width > 0 ? width : bw; ui::button(p, hits_, dstyle_, {bx - ww, by, ww, bh}, label, id, primary); bx -= ww + std::round(8 * s); };
    if (upState_ == UpState::Done) btn("Restart now", BUpdRestart, true);
    else if (upState_ == UpState::Available && upInst_.selfUpdate) btn("Install", BUpdInstall, true);
    else if (upState_ == UpState::Available && upRel_) btn("Release page", BUpdPage, true);
    else if (upState_ == UpState::Failed && !upCommand_.empty()) btn("Copy command", BUpdCopy, true, std::round(150 * s));
    else if (upState_ == UpState::Failed) btn("Try again", BUpdRetry, true);
    else if (upState_ == UpState::Idle) btn("Check again", BUpdRetry, false);
    if (!busy) btn(upState_ == UpState::Available ? "Later" : "Close", BDlgOk, upState_ == UpState::Idle || upState_ == UpState::Checking);
    if (upState_ == UpState::Available) { ui::button(p, hits_, dstyle_, {lx, by, std::round(170 * s), bh}, "Skip this version", BUpdSkip, false); }
    else {
        const float cw = std::round(26 * s);
        const Rect box{lx, by + (bh - cw) / 2, cw, cw};
        hits_.add({lx, by, std::round(260 * s), bh}, BUpdAuto);
        fill(box, checkUpdates_ ? theme::accent.alpha(60) : Color::rgb(0xffffff, 14), 6 * s);
        if (checkUpdates_) p.labelCenter(box.x + box.w / 2, box.y, box.h, "\xE2\x9C\x93", theme::accent);
        p.label(lx + cw + 10 * s, by, bh, "Check for updates automatically", theme::dim);
    }
}

}  // namespace syrax
