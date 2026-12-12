// SPDX-License-Identifier: MIT
// syrax.app / updates - ported from Daemon (app/impl/update_view.cpp). How an available update announces itself, from quiet to loud:
//   1. a chip at the right end of the status bar (always there while an update waits; never moves, never blinks),
//   2. a toast above the status bar that appears ONCE per version, and only when you have not typed for a few seconds,
//      leaves by itself after 14 s (hovering it keeps it) and never takes the keyboard,
//   3. a panel with the details (what is new, how it will be installed, progress) that opens when you click the chip.
// Behind it: a check of the GitHub releases on every start (Help > Check on Start), and the update itself, done the way this copy was
// installed (darksister.update). Nothing is installed without a click. SYRAX_DEMO_UPDATE=panel|toast|chip|progress|installing|done|
// terminal|failed|checking|uptodate|manual shows the design with made-up data. syrax --check-update / --update do the same in a terminal.
module;
#include <unistd.h>
module syrax.app;
import std;
import darksister.draw;
import darksister.geometry;
import darksister.input;
import darksister.process;
import darksister.util;
import darksister.widgets;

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

namespace {
constexpr char32_t kIconUpdate = 0xF0CE2, kIconDownload = 0xF0B8F, kIconBusy = 0xF04E6, kIconDone = 0xF05E1, kIconClose = 0xF0156,   // outline icons: arrow-up-circle, download, sync, check-circle
                   kIconAlert = 0xF0028, kIconOpen = 0xF03CC, kIconCheck = 0xF012C;
const Color kGreen = Color::rgb(0x6aab73);
using std::chrono::milliseconds;
using std::chrono::seconds;
using Stage = UpdateStage;

// Formats that need an administrator password to install (everything that goes into the system), for the demo.
bool demoNeedsPassword(const std::string& format) { return format != "appimage" && format != "tar" && format != "run"; }

std::string distroName() {
    if (const auto text = readFile("/etc/os-release")) {
        const auto at = text->find("PRETTY_NAME=");
        if (at != std::string::npos) {
            const auto end = text->find('\n', at);
            std::string v = text->substr(at + 12, end == std::string::npos ? std::string::npos : end - at - 12);
            std::erase(v, '"');
            if (const auto paren = v.find(" ("); paren != std::string::npos) v.resize(paren);   // "Fedora Linux 45 (Workstation Edition)" -> "Fedora Linux 45"
            return v;
        }
    }
    return {};
}

float easeOutIn(float t) { return t * t * (3 - 2 * t); }

void openUrl(const std::string& url) {
    if (url.empty()) return;
    ProcessOptions o;
    o.argv = {"setsid", "-f", "xdg-open", url};
    Process::runCapture(o, 5000);
}
}  // namespace

float App::updText(float x, float y, float h, std::string_view text, Color c, float maxX) {
    auto p = painter();
    p.label(x, y, h, text, c, maxX);
    return std::min(maxX, x + uiW(text));
}
void App::updTextR(float right, float y, float h, std::string_view text, Color c) { auto p = painter(); p.labelRight(right, y, h, text, c); }
void App::updTextC(float cx, float y, float h, std::string_view text, Color c) { auto p = painter(); p.labelCenter(cx, y, h, text, c); }

// Started again once this window has closed; the project and the open files come back.
void App::restartIfAsked() {
    if (!restartAfterQuit_ || restartProgram_.empty()) return;
    ProcessOptions o;
    o.argv = {"setsid", "-f", restartProgram_};
    if (const auto r = Process::runCapture(o, 5000); !r.error.empty()) std::println(std::cerr, "syrax: cannot start the new version: {}", r.error);
}

bool App::updateHot(float x, float y) const {
    return upd_.stage != Stage::Off && (upd_.chip.contains(x, y) || (upd_.toastOpen && upd_.toast.contains(x, y)) || (upd_.panelOpen && upd_.panel.contains(x, y)));
}

float App::updateAnim(Clock::time_point since, float secs) const {
    if (!opt_.screenshot.empty()) return 1.0f;
    return std::clamp(std::chrono::duration<float>(Clock::now() - since).count() / secs, 0.0f, 1.0f);
}

// ---- starting up: what is installed, what was found last time, and when to ask again
void App::updateInit() {
    if (std::getenv("SYRAX_DEMO_UPDATE")) { updateDemoInit(); return; }
    upd_.inst = up::detectHere();
    upd_.current = SYRAX_VERSION_FULL;
    upd_.format = std::string(up::formatId(upd_.inst.format));
    upd_.distro = upd_.inst.distro;
    upd_.live = true;
    const bool allowed = checkUpdates_ && !std::getenv("SYRAX_NO_UPDATE_CHECK") && opt_.screenshot.empty() && upd_.inst.format != up::Format::Source;
    const bool known = up::isNewer(updLatest_, upd_.current) && upSkipped_ != updLatest_;
    const auto now = Clock::now();
    if (known) {   // found earlier: the chip is there from the first second, no network needed
        upd_.latest = updLatest_;
        upd_.stage = Stage::Available;
        upd_.manual = !upd_.inst.selfUpdate;
        upd_.toastDone = updToasted_ == upd_.latest;
        upd_.appearAfter = now + seconds(8);
    }
    if (allowed) upd_.checkAt = now + seconds(known ? 6 : 15);   // on every start, a moment after start-up (not during it)
}

void App::updateDemoInit() {
    const char* env = std::getenv("SYRAX_DEMO_UPDATE");
    if (!env || !*env) return;
    const std::string mode = env;
    const auto now = Clock::now();
    upd_.demo = true;
    upd_.current = SYRAX_VERSION;
    upd_.latest = "9.9.9";
    const char* fmt = std::getenv("SYRAX_DEMO_FORMAT");
    upd_.format = fmt && *fmt ? fmt : "rpm";
    upd_.root = demoNeedsPassword(upd_.format);
    upd_.distro = distroName();
    upd_.inst.format = up::formatFromId(upd_.format);
    upd_.asset = up::assetName(upd_.inst.format, upd_.latest);
    upd_.notes = {"Select, highlight and annotate the PDF", "Markings follow their text after a recompile", "Updates install from inside Syrax", "Update notifications, like this one"};
    upd_.stage = Stage::Available;
    upd_.stageAt = now;
    if (mode == "1" || mode == "live") { upd_.live = true; upd_.appearAfter = now + seconds(4); return; }
    if (mode == "chip") { upd_.toastDone = true; return; }
    if (mode == "toast") { upd_.toastOpen = true; upd_.toastAt = now - seconds(2); upd_.toastDeadline = now + seconds(3600); return; }
    upd_.toastDone = true;
    upd_.panelOpen = true;
    upd_.panelAt = now - seconds(2);
    if (mode == "progress") { upd_.stage = Stage::Downloading; upd_.progress = 0.62f; }
    else if (mode == "installing") { upd_.stage = Stage::Installing; upd_.step = 2; }
    else if (mode == "done") upd_.stage = Stage::Done;
    else if (mode == "terminal") { upd_.stage = Stage::Terminal; upd_.command = "sudo dnf install -y /tmp/syrax.rpm"; }
    else if (mode == "failed") { upd_.stage = Stage::Failed; upd_.error = "Installing the package failed (exit code 1): Error: Transaction failed"; upd_.haveRel = true; }
    else if (mode == "checking") { upd_.stage = Stage::Checking; upd_.latest.clear(); }
    else if (mode == "uptodate") { upd_.stage = Stage::UpToDate; upd_.latest.clear(); }
    else if (mode == "manual") { upd_.manual = true; upd_.inst.note = "Updated by your package manager."; }
}

// ---- asking GitHub
void App::updateCheck(bool user) {
    if (upd_.demo) {   // fake: what the Help menu would say
        upd_.stage = user && upd_.stage == Stage::Off ? Stage::UpToDate : upd_.stage;
        upd_.panelOpen = true;
        dirty_ = true;
        return;
    }
    // Already known (and the full release is loaded), or in progress: just show it. A version number remembered from an earlier run is not enough.
    const bool busy = upd_.stage == Stage::Downloading || upd_.stage == Stage::Installing || upd_.stage == Stage::Terminal || upd_.stage == Stage::Done ||
                      ((upd_.stage == Stage::Available || upd_.stage == Stage::Failed) && upd_.haveRel);
    if (user && busy) { upd_.panelOpen = true; upd_.panelAt = Clock::now(); dirty_ = true; return; }   // already known: show it
    if (upd_.checking) { if (user) { upd_.user = true; upd_.panelOpen = true; dirty_ = true; } return; }
    upd_.checking = true;
    upd_.user = user;
    if (user) { upd_.stage = Stage::Checking; upd_.error.clear(); upd_.panelOpen = true; upd_.panelAt = Clock::now(); upd_.stageAt = Clock::now(); }
    dirty_ = true;
    spawn([this, current = upd_.current] {
        auto result = up::checkLatest(current);
        return [this, result = std::move(result)]() { updateChecked(result); };
    });
}

void App::updateChecked(const up::Check& c) {
    const auto now = Clock::now();
    upd_.checking = false;
    const bool user = std::exchange(upd_.user, false);
    dirty_ = true;
    if (!c.ok) {
        if (user) { upd_.stage = Stage::Failed; upd_.haveRel = false; upd_.error = c.error; upd_.panelOpen = true; }
        else if (upd_.stage == Stage::Checking) upd_.stage = Stage::Off;   // a quiet check that failed stays quiet
        upd_.startAfterCheck = false;
        saveSettings();
        return;
    }
    if (c.newer) {
        const auto& r = c.release;
        upd_.rel = r;
        upd_.haveRel = true;
        upd_.latest = r.version;
        upd_.page = r.page;
        upd_.notes = up::noteLines(r.notes, 4);
        const auto a = up::pickAsset(r, upd_.inst.format);
        upd_.asset = a ? a->name : std::string();
        upd_.manual = !upd_.inst.selfUpdate || !a;
        const auto steps = up::plan(upd_.inst, "/tmp/x", r.version);
        upd_.root = std::ranges::any_of(steps, [](const up::Step& st) { return st.root; });
        updLatest_ = r.version;
        const bool running = upd_.stage == Stage::Downloading || upd_.stage == Stage::Installing || upd_.stage == Stage::Terminal || upd_.stage == Stage::Done;
        if (!running) {
            if (upSkipped_ == r.version && !user) upd_.stage = Stage::Off;
            else {
                upd_.stage = Stage::Available;
                upd_.toastDone = user || updToasted_ == r.version;   // the toast is for the unasked: once per version
                upd_.appearAfter = now + seconds(3);
                if (user) { upd_.panelOpen = true; upd_.panelAt = now; }
            }
        }
    } else {
        updLatest_.clear();
        if (upd_.stage == Stage::Available || upd_.stage == Stage::Checking) upd_.stage = user ? Stage::UpToDate : Stage::Off;
        if (user) { upd_.panelOpen = true; upd_.panelAt = now; }
    }
    saveSettings();
    if (std::exchange(upd_.startAfterCheck, false) && upd_.stage == Stage::Available) updateStart();   // the click that needed the release
}

void App::updateSkip() {
    if (!upd_.demo && !upd_.latest.empty()) { upSkipped_ = upd_.latest; saveSettings(); }
    upd_.stage = Stage::Off;
    upd_.toastOpen = false;
    upd_.panelOpen = false;
    dirty_ = true;
}

// ---- the update itself
void App::updateStart() {
    const auto now = Clock::now();
    upd_.error.clear();
    if (upd_.demo) {
        upd_.stage = Stage::Downloading; upd_.progress = 0; upd_.step = 0; upd_.stageAt = now;
        upd_.panelOpen = true; upd_.panelAt = now; upd_.toastOpen = false; upd_.toastDone = true;
        dirty_ = true;
        return;
    }
    upd_.toastOpen = false;
    upd_.toastDone = true;
    upd_.panelOpen = true;
    upd_.panelAt = now;
    dirty_ = true;
    if (!upd_.haveRel) { upd_.startAfterCheck = true; updateCheck(true); return; }   // only the version number is known so far: fetch the release, then go on
    if (upd_.manual) {   // package-manager installs and the like: the release page is the honest answer
        openUrl(upd_.page);
        return;
    }
    const auto asset = up::pickAsset(upd_.rel, upd_.inst.format);
    if (!asset) { updateFailed("This release has no file for your installation"); return; }
    upd_.stage = Stage::Downloading;
    upd_.progress = 0;
    upd_.step = 0;
    upd_.stageAt = now;
    upd_.job = std::make_shared<UpdateJob>();
    spawn([this, job = upd_.job, rel = upd_.rel, asset = *asset, inst = upd_.inst] {
        auto dl = up::download(asset, job->prog, &job->step, &job->cancel);
        if (!dl.ok) return std::function<void()>([this, job, why = dl.error] { if (upd_.job == job) updateFailed(why); });
        job->step = 2;
        job->prog.setPhase("Installing");
        auto applied = up::apply(inst, dl.file, rel.version, up::Elevation::Pkexec);   // the password prompt is the system's (polkit)
        return std::function<void()>([this, job, applied = std::move(applied)] { if (upd_.job == job) updateApplied(applied); });
    });
}

void App::updateCancel() {
    if (upd_.job) upd_.job->cancel = true;
    upd_.job.reset();
    upd_.stage = Stage::Available;
    upd_.progress = 0;
    upd_.step = 0;
    dirty_ = true;
}

void App::updateFailed(const std::string& why) {
    upd_.job.reset();
    upd_.stage = Stage::Failed;
    upd_.error = why;
    upd_.haveRel = upd_.haveRel || !upd_.latest.empty();
    upd_.panelOpen = true;
    upd_.panelAt = Clock::now();
    dirty_ = true;
}

void App::updateApplied(const up::Applied& a) {
    upd_.job.reset();
    upd_.log = a.log;
    upd_.panelOpen = true;
    upd_.panelAt = Clock::now();
    dirty_ = true;
    if (a.needsTerminal) {   // no password prompt on this desktop: the same command, in the terminal, where you can type your password
        upd_.stage = Stage::Terminal;
        upd_.command = a.command;
        return;
    }
    if (!a.ok) { updateFailed(a.error); return; }
    upd_.stage = Stage::Done;
    upd_.stageAt = Clock::now();
}

void App::updateRestart() {
    if (upd_.demo) { setMessage("Demo: Syrax would restart now and bring your files back", false, 5); upd_.panelOpen = false; return; }
    restartProgram_ = up::restartProgram(upd_.inst);
    restartAfterQuit_ = true;   // started once this window has closed; the session (tabs, splits, cursors) comes back
    upd_.panelOpen = false;
    requestQuit();
}

void App::updateTick(Clock::time_point now) {
    if (upd_.checkAt != Clock::time_point{} && now >= upd_.checkAt && focused_ && !upd_.checking && !upd_.demo) {
        upd_.checkAt = {};
        if (!updNotice_) {   // the first time: say that this happens, and where to turn it off
            updNotice_ = true;
            saveSettings();
            setMessage("Syrax checks GitHub for updates when it starts. Help > Check on Start turns this off.", false, 9);
        }
        updateCheck(false);
    }
    if (upd_.stage == Stage::Off) return;
    const bool over = upd_.toastOpen && upd_.toast.w > 0 && upd_.toast.contains(mx_, my_);
    if (over != upd_.hoverToast) { upd_.hoverToast = over; dirty_ = true; }
    if (upd_.job) {   // the real transfer / install
        const auto total = upd_.job->prog.total.load();
        if (upd_.stage == Stage::Downloading && total > 0) upd_.progress = std::clamp(static_cast<float>(upd_.job->prog.done.load()) / static_cast<float>(total), 0.0f, 1.0f);
        upd_.step = upd_.job->step;
        if (upd_.step >= 1 && upd_.stage == Stage::Downloading) { upd_.stage = Stage::Installing; upd_.stageAt = now; }
        dirty_ = true;
    }
    if (upd_.stage == Stage::Checking) dirty_ = true;   // the moving bar
    if (upd_.live) {
        // The toast waits for a calm moment: window focused, nothing open, no typing or clicking for 4 s.
        const bool calm = focused_ && now - lastKeyAt_ >= seconds(4) && dialog_ == DialogKind::None && !menu_.open &&
                          promptKind_ == PromptKind::None && !compOpen_;
        if (upd_.stage == Stage::Available && !upd_.toastOpen && !upd_.toastDone && !upd_.panelOpen && now >= upd_.appearAfter && calm) {
            upd_.toastOpen = true;
            upd_.toastAt = now;
            upd_.toastDeadline = now + seconds(14);
            if (!upd_.demo) { updToasted_ = upd_.latest; saveSettings(); }   // once per version, also across restarts
            dirty_ = true;
        }
        if (upd_.toastOpen) {
            if (upd_.hoverToast) upd_.toastDeadline = std::max(upd_.toastDeadline, now + seconds(6));   // reading it: it stays
            if (now >= upd_.toastDeadline) { upd_.toastOpen = false; upd_.toastDone = true; dirty_ = true; }
        }
        if (upd_.demo) {   // simulated transfer
            if (upd_.stage == Stage::Downloading) {
                upd_.progress = std::min(1.0f, std::chrono::duration<float>(now - upd_.stageAt).count() / 6.0f);
                dirty_ = true;
                if (upd_.progress >= 1.0f) { upd_.stage = Stage::Installing; upd_.step = 2; upd_.stageAt = now; }
            } else if (upd_.stage == Stage::Installing) {
                dirty_ = true;
                if (now - upd_.stageAt > milliseconds(2800)) { upd_.stage = Stage::Done; upd_.stageAt = now; }
            }
        }
    }
}

bool App::updateKey(const KeyEvent& k) {
    if (upd_.stage == Stage::Off || !upd_.panelOpen || k.key != Key::Escape) return false;
    upd_.panelOpen = false;
    dirty_ = true;
    return true;
}

bool App::updatePress(Button b) {
    if (upd_.stage == Stage::Off) return false;
    const auto hit = [&](const Rect& r) { return r.w > 0 && r.contains(mx_, my_); };
    const bool left = b == Button::Left;
    dirty_ = true;
    if (hit(upd_.chip)) {
        if (left) {
            upd_.panelOpen = !upd_.panelOpen;
            upd_.panelAt = Clock::now();
            if (upd_.panelOpen) { upd_.toastOpen = false; upd_.toastDone = true; }
        }
        return true;
    }
    if (upd_.toastOpen && hit(upd_.toast)) {
        if (!left) return true;
        if (hit(upd_.toastUpdate)) updateStart();
        else if (hit(upd_.toastLater) || hit(upd_.toastClose)) { upd_.toastOpen = false; upd_.toastDone = true; }
        else { upd_.panelOpen = true; upd_.panelAt = Clock::now(); upd_.toastOpen = false; upd_.toastDone = true; }   // "What's new" or the card itself
        return true;
    }
    if (upd_.panelOpen && hit(upd_.panel)) {
        if (!left) return true;
        if (hit(upd_.panelClose)) upd_.panelOpen = false;
        else if (hit(upd_.panelRestart)) updateRestart();
        else if (hit(upd_.panelLater)) {
            if (upd_.stage == Stage::Failed && upd_.error.size() > 0 && upd_.haveRel) win_.setClipboard(upd_.error + "\n" + upd_.log), setMessage("Details copied", false, 2);   // "Copy details"
            else upd_.panelOpen = false;
        }
        else if (hit(upd_.panelUpdate)) {
            switch (upd_.stage) {
                case Stage::Available: updateStart(); break;
                case Stage::Downloading: updateCancel(); break;
                case Stage::Failed: if (upd_.haveRel) updateStart(); else updateCheck(true); break;
                case Stage::Terminal: win_.setClipboard(upd_.command); setMessage("Command copied", false, 3); break;
                default: upd_.panelOpen = false; break;
            }
        }
        else if (hit(upd_.panelSkip)) updateSkip();
        return true;
    }
    if (upd_.panelOpen) upd_.panelOpen = false;   // a click elsewhere closes the panel; the click itself goes on to what is under it
    return false;
}

// ---- drawing. One surface language with the rest of the IDE: an island fill with a 1 px ring, outlined pills, outline icons,
// dim secondary text. Nothing here changes size when its text changes (a moving status bar or a resizing popup is jarring).
void App::updateCard(const Rect& r) {
    const float s = S(), hair = std::max(1.0f, std::round(s * 0.7f)), rad = L_.radius;
    fill(r.x - 2 * s, r.y + 3 * s, r.w + 4 * s, r.h + 6 * s, Color{0, 0, 0, 38}, rad + 3 * s);   // a soft shadow lifts it off the editor
    fill(r, Color::rgb(0xffffff, 34), rad);
    fill(r.x + hair, r.y + hair, r.w - 2 * hair, r.h - 2 * hair, theme::sideBg, rad - hair);
}

void App::updatePill(const Rect& r, std::string_view label, bool primary, char32_t icon) {
    const float s = S();
    const bool hot = r.contains(mx_, my_);
    if (primary) fill(r, hot ? theme::accent.mix(Color::rgb(0xffffff), 0.14f) : theme::accent, r.h / 2);
    else {
        fill(r, Color::rgb(0xffffff, hot ? 60 : 34), r.h / 2);
        fill(r.x + 1, r.y + 1, r.w - 2, r.h - 2, hot ? Color::rgb(0x15171b) : Color::rgb(0x0a0b0d), r.h / 2 - 1);
    }
    const Color tc = primary ? theme::onAccent : theme::text;
    if (icon) {
        const int ip = std::max(13, static_cast<int>(std::round(uiH() * 1.1f)));
        const float tw = static_cast<float>(ip) + 8 * s + uiW(label), x0 = r.x + (r.w - tw) / 2;
        this->icon(x0, r.y + (r.h - static_cast<float>(ip)) / 2, ip, icon, tc);
        updText(x0 + static_cast<float>(ip) + 8 * s, r.y, r.h, label, tc);
    } else updTextC(r.x + r.w / 2, r.y, r.h, label, tc);
}

void App::updateLink(const Rect& r, std::string_view label, bool right) {
    const bool hot = r.contains(mx_, my_);
    if (right) updTextR(r.right(), r.y, r.h, label, hot ? theme::text : theme::dim);
    else updText(r.x, r.y, r.h, label, hot ? theme::text : theme::dim);
}

float App::drawUpdateChip(const Rect& r) {
    upd_.chip = {};
    const bool shown = upd_.stage == Stage::Available || upd_.stage == Stage::Downloading || upd_.stage == Stage::Installing || upd_.stage == Stage::Terminal ||
                       upd_.stage == Stage::Done || (upd_.stage == Stage::Failed && upd_.haveRel);
    if (!shown) return 0;
    const float s = S();
    const int ip = std::max(12, static_cast<int>(std::round(uiH() * 0.98f)));
    // The width is that of the longest thing it can say, so it never changes when the state does.
    const float textW = std::max({uiW(upd_.latest), uiW("Updating"), uiW("Restart"), uiW("Failed")});
    const float h = std::round(r.h - 6 * s), w = std::round(11 * s + static_cast<float>(ip) + 7 * s + textW + 13 * s);
    const Rect c{r.w - std::round(12 * s) - w, r.y + std::round((r.h - h) / 2), w, h};
    upd_.chip = c;
    const bool hot = c.contains(mx_, my_) || upd_.panelOpen;
    fill(c, Color::rgb(0xffffff, hot ? 60 : 34), h / 2);
    fill(c.x + 1, c.y + 1, c.w - 2, c.h - 2, hot ? Color::rgb(0x15171b) : Color::rgb(0x0a0b0d), h / 2 - 1);
    std::string text;
    char32_t icon = kIconUpdate;
    Color ic = theme::caret, tc = theme::text;
    switch (upd_.stage) {
        case Stage::Available: text = upd_.latest; break;
        case Stage::Downloading: text = "Updating"; icon = kIconDownload; ic = theme::text; tc = theme::dim; break;
        case Stage::Installing: case Stage::Terminal: text = "Updating"; icon = kIconBusy; ic = theme::text; tc = theme::dim; break;
        case Stage::Failed: text = "Failed"; icon = kIconAlert; ic = theme::text; tc = theme::dim; break;
        default: text = "Restart"; icon = kIconDone; ic = kGreen; break;
    }
    const float x0 = c.x + 11 * s;
    this->icon(x0, c.y + (c.h - static_cast<float>(ip)) / 2, ip, icon, ic);
    updText(x0 + static_cast<float>(ip) + 7 * s, c.y, c.h, text, tc);   // left-aligned in a box as wide as the longest text
    if (upd_.stage == Stage::Downloading) {   // progress is a hairline along the bottom of the pill, not a changing number
        const float bx = c.x + c.h / 2, bw = c.w - c.h, bh = std::max(1.5f, std::round(1.6f * s));
        fill(bx, c.bottom() - 4 * s, bw, bh, Color::rgb(0xffffff, 26), bh / 2);
        fill(bx, c.bottom() - 4 * s, std::max(bh, bw * upd_.progress), bh, theme::accent.mix(Color::rgb(0xffffff), 0.2f), bh / 2);
    }
    return w + std::round(22 * s);
}

void App::drawUpdateToast() {
    upd_.toast = upd_.toastUpdate = upd_.toastLater = upd_.toastMore = upd_.toastClose = {};
    if (upd_.stage != Stage::Available || !upd_.toastOpen) return;
    const float s = S(), t = easeOutIn(updateAnim(upd_.toastAt, 0.22f));
    const float w = std::round(344 * s), h = std::round(112 * s), pad = std::round(16 * s);
    const float x = L_.status.w - std::round(14 * s) - w, y = L_.status.y - std::round(10 * s) - h + (1.0f - t) * std::round(10 * s);
    const Rect r{x, y, w, h};
    upd_.toast = r;
    updateCard(r);
    const int ip = std::max(14, static_cast<int>(std::round(uiH() * 1.25f)));
    const float tx = r.x + pad + static_cast<float>(ip) + 10 * s;
    icon(r.x + pad, r.y + 14 * s + (std::round(22 * s) - static_cast<float>(ip)) / 2, ip, kIconUpdate, theme::caret);
    updText(tx, r.y + 14 * s, std::round(22 * s), "Syrax " + upd_.latest + " is available", theme::text, r.right() - 44 * s);
    updText(tx, r.y + 36 * s, std::round(20 * s), upd_.current + "  \xE2\x86\x92  " + upd_.latest + "   -   " + up::formatLabel(upd_.inst.format), theme::dim, r.right() - pad);
    const float cs = std::round(24 * s);
    upd_.toastClose = {r.right() - cs - 10 * s, r.y + 11 * s, cs, cs};
    const bool chot = upd_.toastClose.contains(mx_, my_);
    if (chot) fill(upd_.toastClose, Color::rgb(0xffffff, 28), 6 * s);
    const int cp = std::max(10, static_cast<int>(std::round(13 * s)));
    icon(upd_.toastClose.x + (cs - static_cast<float>(cp)) / 2, upd_.toastClose.y + (cs - static_cast<float>(cp)) / 2, cp, kIconClose, chot ? theme::text : theme::dim);
    const float bh = std::round(30 * s), by = r.bottom() - bh - pad;
    upd_.toastUpdate = {tx, by, std::round(92 * s), bh};
    upd_.toastMore = {upd_.toastUpdate.right() + 8 * s, by, std::round(104 * s), bh};
    updatePill(upd_.toastUpdate, "Update", true);
    updatePill(upd_.toastMore, "What's new", false);
}

void App::drawUpdatePanel() {
    upd_.panel = upd_.panelUpdate = upd_.panelSkip = upd_.panelClose = upd_.panelRestart = upd_.panelLater = {};
    if (upd_.stage == Stage::Off || !upd_.panelOpen) return;
    const float s = S();
    const bool compact = upd_.stage == Stage::Checking || upd_.stage == Stage::UpToDate || (upd_.stage == Stage::Failed && !upd_.haveRel);
    const bool done = upd_.stage == Stage::Done, failed = upd_.stage == Stage::Failed;
    const float w = std::round(372 * s), h = std::round((compact ? 168 : 336) * s), pad = std::round(20 * s);   // one height per kind of card: it never resizes while it changes
    const Rect r{L_.status.w - std::round(14 * s) - w, L_.status.y - std::round(10 * s) - h, w, h};
    upd_.panel = r;
    updateCard(r);
    const float lx = r.x + pad, rw = r.w - 2 * pad;

    // header: icon, state, close
    char32_t gi = kIconUpdate;
    const char* head = "Update available";
    Color gc = theme::caret;
    switch (upd_.stage) {
        case Stage::Checking: gi = kIconBusy; head = "Checking for updates"; gc = theme::text; break;
        case Stage::UpToDate: gi = kIconDone; head = "Syrax is up to date"; gc = kGreen; break;
        case Stage::Failed: gi = kIconAlert; head = upd_.haveRel ? "Update failed" : "Could not check for updates"; gc = theme::text; break;
        case Stage::Downloading: gi = kIconDownload; head = "Downloading update"; break;
        case Stage::Installing: gi = kIconBusy; head = "Installing update"; break;
        case Stage::Terminal: gi = kIconBusy; head = "Finish in a terminal"; break;
        case Stage::Done: gi = kIconDone; head = "Update installed"; gc = kGreen; break;
        default: break;
    }
    const int ip = std::max(15, static_cast<int>(std::round(uiH() * 1.3f)));
    const float hy = r.y + std::round(14 * s), hh = std::round(28 * s);
    icon(lx, hy + (hh - static_cast<float>(ip)) / 2, ip, gi, gc);
    updText(lx + static_cast<float>(ip) + 10 * s, hy, hh, head, theme::text, r.right() - 56 * s);
    const float cs = std::round(24 * s);
    upd_.panelClose = {r.right() - cs - 12 * s, hy + (hh - cs) / 2, cs, cs};
    const bool chot = upd_.panelClose.contains(mx_, my_);
    if (chot) fill(upd_.panelClose, Color::rgb(0xffffff, 28), 6 * s);
    const int cp = std::max(10, static_cast<int>(std::round(13 * s)));
    icon(upd_.panelClose.x + (cs - static_cast<float>(cp)) / 2, upd_.panelClose.y + (cs - static_cast<float>(cp)) / 2, cp, kIconClose, chot ? theme::text : theme::dim);

    const float bh = std::round(34 * s), by = r.bottom() - bh - std::round(18 * s);
    float y = hy + hh + std::round(10 * s);
    const float rowH = std::round(24 * s), col = lx + std::round(78 * s);
    auto wrap = [&](const std::string& text, float maxW, int maxLines) {   // word wrap to a width, the last line cut with "..." when it does not fit
        std::vector<std::string> lines;
        std::string cur, word;
        auto flush = [&] {
            if (word.empty()) return;
            const std::string next = cur.empty() ? word : cur + " " + word;
            if (uiW(next) <= maxW || cur.empty()) cur = next; else { lines.push_back(cur); cur = word; }
            word.clear();
        };
        for (char ch : text) { if (ch == ' ' || ch == '\n') flush(); else word += ch; }
        flush();
        if (!cur.empty()) lines.push_back(cur);
        if (static_cast<int>(lines.size()) > maxLines) { lines.resize(static_cast<std::size_t>(maxLines)); lines.back() += "..."; }
        return lines;
    };

    if (compact) {
        if (upd_.stage == Stage::Checking) {
            updText(lx, y, rowH, "Asking GitHub for the latest release...", theme::dim);
            y += rowH + std::round(8 * s);
            const float bar = std::max(3.0f, std::round(4 * s));
            fill(lx, y, rw, bar, Color::rgb(0xffffff, 22), bar / 2);
            const float ph = !opt_.screenshot.empty() ? 0.35f : std::fmod(std::chrono::duration<float>(Clock::now().time_since_epoch()).count() * 0.8f, 1.0f);
            fill(lx + (rw - rw * 0.28f) * ph, y, rw * 0.28f, bar, theme::accent, bar / 2);
        } else if (upd_.stage == Stage::UpToDate) {
            updText(lx, y, rowH, "Version", theme::dim);
            updText(col, y, rowH, upd_.current + (upd_.inst.format == up::Format::Unknown ? "" : "  -  " + up::formatLabel(upd_.inst.format)), theme::text, r.right() - pad);
            y += rowH;
            updText(lx, y, rowH, "You have the newest release.", theme::dim);
        } else {
            for (const auto& line : wrap(upd_.error.empty() ? "Something went wrong." : upd_.error, rw, 3)) { updText(lx, y, rowH, line, theme::dim, r.right() - pad); y += rowH; }
            upd_.panelUpdate = {lx, by, std::round(110 * s), bh};
            updatePill(upd_.panelUpdate, "Try again", false);
        }
        return;
    }

    // facts, as an aligned list
    auto fact = [&](std::string_view key, const std::string& value, Color c = theme::text) {
        updText(lx, y, rowH, key, theme::dim);
        updText(col, y, rowH, value, c, r.right() - pad);
        y += rowH;
    };
    updText(lx, y, rowH, "Version", theme::dim);
    float vx = updText(col, y, rowH, upd_.current, theme::dim);
    vx = updText(vx + 8 * s, y, rowH, "\xE2\x86\x92", theme::dim) + 8 * s;
    updText(vx, y, rowH, upd_.latest, theme::text);
    y += rowH;
    fact("Package", up::formatLabel(upd_.inst.format) + (upd_.distro.empty() ? "" : "  -  " + upd_.distro));
    fact("Install", upd_.manual ? (upd_.inst.note.empty() ? "Updated by your package manager" : upd_.inst.note) : upd_.root ? "Asks for your password" : "No password needed");
    y += std::round(12 * s);
    fill(lx, y, rw, std::max(1.0f, std::round(0.8f * s)), theme::border);
    y += std::round(14 * s);

    if (upd_.stage == Stage::Available) {
        updText(lx, y, std::round(20 * s), "WHAT'S NEW", theme::lineNum);
        y += std::round(26 * s);
        if (upd_.notes.empty()) updText(lx, y, std::round(22 * s), upd_.haveRel ? "See the release page for the details." : "The details load when you update.", theme::dim, r.right() - pad);
        for (const auto& n : upd_.notes) {
            fill(lx + 1 * s, y + (std::round(22 * s) - 3 * s) / 2, 3 * s, 3 * s, theme::dim, 1.5f * s);
            updText(lx + 14 * s, y, std::round(22 * s), n, theme::text.mix(theme::dim, 0.25f), r.right() - pad);
            y += std::round(22 * s);
        }
    } else if (upd_.stage == Stage::Terminal) {
        const float lh = std::round(22 * s);
        updText(lx, y, lh, "No password prompt is available here.", theme::text, r.right() - pad);
        y += lh;
        updText(lx, y, lh, "Run this in a terminal, then restart Syrax:", theme::dim, r.right() - pad);
        y += lh + std::round(6 * s);
        fill(lx, y, rw, std::round(2 * lh), Color::rgb(0x07080a), 8 * s);
        float ty = y;
        for (const auto& line : wrap(upd_.command, rw - 20 * s, 2)) { updText(lx + 10 * s, ty, lh, line, theme::accent, r.right() - pad - 8 * s); ty += lh; }
    } else if (failed) {
        const float lh = std::round(22 * s);
        updText(lx, y, lh, "WHAT HAPPENED", theme::lineNum);
        y += std::round(26 * s);
        for (const auto& line : wrap(upd_.error.empty() ? "Something went wrong." : upd_.error, rw, 3)) { updText(lx, y, lh, line, theme::text.mix(theme::dim, 0.25f), r.right() - pad); y += lh; }
        updText(lx, y + 4 * s, lh, "Your current version is unchanged.", theme::lineNum);
    } else {
        // steps: Download - Verify - Install, so you can see what is going on and what comes next
        const int cur = done ? 3 : upd_.stage == Stage::Installing ? (upd_.step >= 2 ? 2 : 1) : 0;
        const char* names[3] = {"Download", "Verify", "Install"};
        const float sw = rw / 3.0f;
        for (int i = 0; i < 3; ++i) {
            const float sx = lx + sw * static_cast<float>(i), rowY = y, rh = std::round(20 * s);
            const int di = std::max(11, static_cast<int>(std::round(uiH() * 0.85f)));
            if (i < cur) icon(sx, rowY + (rh - static_cast<float>(di)) / 2, di, kIconCheck, kGreen);
            else {
                const float d = std::round(7 * s);
                if (i == cur) fill(sx + 2 * s, rowY + (rh - d) / 2, d, d, theme::caret, d / 2);
                else { fill(sx + 2 * s, rowY + (rh - d) / 2, d, d, Color::rgb(0xffffff, 40), d / 2); fill(sx + 3 * s, rowY + (rh - d) / 2 + 1 * s, d - 2 * s, d - 2 * s, theme::sideBg, (d - 2 * s) / 2); }
            }
            updText(sx + static_cast<float>(di) + 7 * s, rowY, rh, names[i], i == cur ? theme::text : (i < cur ? theme::dim : theme::lineNum));
        }
        y += std::round(30 * s);
        const float bar = std::max(3.0f, std::round(4 * s));
        fill(lx, y, rw, bar, Color::rgb(0xffffff, 22), bar / 2);
        if (upd_.stage == Stage::Downloading) fill(lx, y, std::max(bar, rw * upd_.progress), bar, theme::accent, bar / 2);
        else if (done) fill(lx, y, rw, bar, kGreen, bar / 2);
        else {   // nothing to measure while the package manager works: a segment that runs along
            const float ph = !opt_.screenshot.empty() ? 0.35f : std::fmod(std::chrono::duration<float>(Clock::now().time_since_epoch()).count() * 0.8f, 1.0f);
            const float sg = rw * 0.28f;
            fill(lx + (rw - sg) * ph, y, sg, bar, theme::accent, bar / 2);
        }
        y += bar + std::round(10 * s);
        const float lh = std::round(20 * s);
        const std::string left = upd_.stage == Stage::Downloading ? upd_.asset : done ? "Syrax " + upd_.latest + " is installed" : (upd_.step < 2 ? "Checking the download" : upd_.root ? "Waiting for your password" : "Replacing the installed copy");
        updText(lx, y, lh, left, theme::dim, lx + rw - std::round(48 * s));
        if (upd_.stage == Stage::Downloading) updTextR(lx + rw, y, lh, std::format("{}%", static_cast<int>(upd_.progress * 100)), theme::text);   // right-aligned: it does not jitter
        y += lh + std::round(2 * s);
        const std::string hint = upd_.stage == Stage::Downloading ? (upd_.root ? "Then Syrax asks for your password to install it." : "Then Syrax replaces itself.")
                               : done ? "Restart to use it. Tabs and cursors come back." : "This takes a few seconds.";
        updText(lx, y, lh, hint, theme::lineNum, r.right() - pad);
    }

    // actions: always in the same place
    if (upd_.stage == Stage::Available) {
        upd_.panelUpdate = {lx, by, std::round(upd_.manual ? 176.0f * s : 132.0f * s), bh};
        updatePill(upd_.panelUpdate, upd_.manual ? "Open release page" : "Update now", true, upd_.manual ? kIconOpen : kIconDownload);
        upd_.panelSkip = {r.right() - pad - std::round(120 * s), by, std::round(120 * s), bh};
        updateLink(upd_.panelSkip, "Skip this version", true);
    } else if (upd_.stage == Stage::Downloading) {
        upd_.panelUpdate = {lx, by, std::round(96 * s), bh};   // Cancel
        updatePill(upd_.panelUpdate, "Cancel", false);
    } else if (failed) {
        upd_.panelUpdate = {lx, by, std::round(120 * s), bh};   // Try again
        updatePill(upd_.panelUpdate, "Try again", true);
        upd_.panelLater = {r.right() - pad - std::round(110 * s), by, std::round(110 * s), bh};   // Copy details
        updateLink(upd_.panelLater, "Copy details", true);
    } else if (upd_.stage == Stage::Terminal) {
        upd_.panelUpdate = {lx, by, std::round(150 * s), bh};
        updatePill(upd_.panelUpdate, "Copy command", true);
        upd_.panelRestart = {upd_.panelUpdate.right() + 8 * s, by, std::round(128 * s), bh};
        updatePill(upd_.panelRestart, "Restart now", false);
    } else if (done) {
        upd_.panelRestart = {lx, by, std::round(132 * s), bh};
        updatePill(upd_.panelRestart, "Restart now", true, kIconBusy);
        upd_.panelLater = {r.right() - pad - std::round(64 * s), by, std::round(64 * s), bh};
        updateLink(upd_.panelLater, "Later", true);
    }
}

}  // namespace syrax
