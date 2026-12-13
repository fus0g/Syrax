// SPDX-License-Identifier: MIT
// syrax.app / tools - the tool check: what Syrax drives (the Tectonic TeX engine, poppler, hunspell, git), with downloads of the
// ones that publish official Linux binaries (checksum verified, kept in ~/.local/share/syrax/tools, nothing system-wide).
module;
#include <stdlib.h>
module syrax.app;
import std;
import darksister.draw;
import darksister.geometry;
import darksister.toolchain;
import darksister.util;

using namespace darksister;
namespace fs = std::filesystem;

namespace syrax {

void App::configureTools() {
    using namespace toolchain;
    // LanguageTool brings its own Java; its launcher would use these instead, and an older Java cannot run it.
    ::unsetenv("JAVA_HOME");
    ::unsetenv("JAVACMD");
    Config c;
    c.app = "syrax";
    c.tools = {
        {"tectonic", "Tectonic", "the TeX engine that compiles your documents to PDF", 0, 0, Need::Required, "--version", {{"pacman", "tectonic"}}},
        {"pdftoppm", "poppler", "renders the PDF preview (pdftoppm, pdfinfo, pdftotext)", 0, 0, Need::Required, "-v",
         {{"dnf", "poppler-utils"}, {"apt", "poppler-utils"}, {"pacman", "poppler"}, {"zypper", "poppler-tools"}, {"apk", "poppler-utils"}}},
        {"hunspell", "Hunspell", "spell checking (optional)", 0, 0, Need::Optional, "--version",
         {{"dnf", "hunspell hunspell-en-US"}, {"apt", "hunspell hunspell-en-us"}, {"pacman", "hunspell hunspell-en_us"}, {"zypper", "hunspell myspell-en_US"}, {"apk", "hunspell hunspell-en"}}},
        {"ltex-ls-plus", "LanguageTool", "grammar checking (optional, 320 MB)", 0, 0, Need::Optional, "--version", {}},
        {"git", "Git", "the Source Control view and git marks in the editor (optional)", 2, 20, Need::Optional, "--version",
         {{"dnf", "git"}, {"apt", "git"}, {"pacman", "git"}, {"zypper", "git"}, {"apk", "git"}}},
    };
    Source tec;
    tec.toolId = "tectonic";
    tec.repo = "tectonic-typesetting/tectonic";
    tec.pick = [](const std::string& n, const std::string& arch) { return n.starts_with("tectonic-") && n.ends_with(std::format("-{}-unknown-linux-musl.tar.gz", arch)); };
    Source lt;
    lt.toolId = "ltex-ls-plus";
    lt.repo = "ltex-plus/ltex-ls-plus";
    lt.pick = [](const std::string& n, const std::string& arch) { return n.starts_with("ltex-ls-plus-") && n.ends_with(std::format("-linux-{}.tar.gz", arch == "x86_64" ? "x64" : arch)); };
    lt.inBinDir = true;
    c.sources = {tec, lt};
    configure(std::move(c));
}

void App::toolsCheck(bool atStart) {
    if (toolsChecking_) return;
    toolsChecking_ = true;
    spawn([this, atStart] {
        auto found = toolchain::detect();
        auto distro = toolchain::distro();
        return std::function<void()>([this, atStart, found = std::move(found), distro = std::move(distro)]() mutable {
            toolsChecking_ = false;
            tools_ = std::move(found);
            distro_ = std::move(distro);
            toolsCmd_ = toolchain::installCommand(tools_, distro_);
            const bool missing = std::ranges::any_of(tools_, [](const auto& s) { return !s.ok() && s.tool.need == toolchain::Need::Required; });
            if (atStart && missing && toolReminders_ && dialog_ == DialogKind::None) openDialog(DialogKind::Tools);
            dirty_ = true;
        });
    });
}

void App::toolsDownload(const std::string& id) {
    if (toolDl_) return;
    toolDlError_.clear();
    auto prog = std::make_shared<toolchain::Progress>();
    toolDl_ = ToolDownload{id, prog};
    spawn([this, id, prog] {
        auto result = toolchain::install(id, *prog);
        return std::function<void()>([this, id, result = std::move(result)]() {
            toolDl_.reset();
            if (!result.ok) {
                toolDlError_ = result.error;
                setMessage("Could not install " + id + ": " + result.error, true, 6);
                dirty_ = true;
                return;
            }
            toolchain::init();   // the tools folder may not have existed at start-up
            if (id == "ltex-ls-plus") { grammarFailed_ = false; grammarLookAgain_ = {}; grammar_.stop(); grammarDocs_.clear(); }
            setMessage(std::format("{} {} installed", id, result.version), false, 4);
            toolsCheck(false);
        });
    });
}

// Tools without an official binary: the system's package manager, asked through a graphical password prompt.
void App::toolsInstallPackages(const std::string& id) {
    if (toolDl_) return;
    const auto it = std::ranges::find_if(tools_, [&](const auto& t) { return t.tool.id == id; });
    if (it == tools_.end()) return;
    toolDlError_.clear();
    auto prog = std::make_shared<toolchain::Progress>();
    toolDl_ = ToolDownload{id, prog};
    spawn([this, id, prog, st = *it, distro = distro_] {
        auto result = toolchain::installPackages(st, distro, *prog);
        return std::function<void()>([this, id, result = std::move(result)]() {
            toolDl_.reset();
            if (!result.ok) {
                toolDlError_ = result.error;
                setMessage("Could not install " + id + ": " + result.error, true, 6);
                dirty_ = true;
                return;
            }
            if (id == "hunspell") startSpell();
            setMessage(id + " installed", false, 4);
            toolsCheck(false);
        });
    });
}

void App::toolsClick(int id) {
    if (id >= BToolsPkg0 && id < BToolsPkg0 + 20) {
        const auto i = static_cast<std::size_t>(id - BToolsPkg0);
        if (i < tools_.size()) toolsInstallPackages(tools_[i].tool.id);
        return;
    }
    if (id >= BToolsDl0 && id < BToolsDl0 + 20) {
        const auto i = static_cast<std::size_t>(id - BToolsDl0);
        if (i < tools_.size()) toolsDownload(tools_[i].tool.id);
    } else if (id == BToolsRecheck) { toolsCheck(false); setMessage("Checking tools...", false, 1.5f); }
    else if (id == BToolsCopy && !toolsCmd_.empty()) { win_.setClipboard(toolsCmd_); setMessage("Install command copied - paste it in a terminal", false, 3); }
    else if (id == BToolsMute) { toolReminders_ = false; saveSettings(); closeDialog(); setMessage("Tool reminders off (Tools > Check Tools... still works)", false, 4); }
    else if (id == BDlgOk || id == -1) closeDialog();
}

void App::drawToolsDialog(const Rect& area) {
    const float s = S();
    auto p = painter();
    const Rect r = ui::modalPanel(hits_, area, s, 720, 470);
    p.fill(r, dstyle_.mainBg, std::round(14 * s));
    dl_.ring(font_, r.x, r.y, r.w, r.h, theme::pillEdge, std::round(14 * s), std::max(1.0f, std::round(0.8f * s)));
    const float lx = r.x + std::round(26 * s), right = r.right() - std::round(26 * s), w = right - lx;
    float y = r.y + std::round(20 * s);
    p.label(lx, y, uiH(), "Tools", theme::text);
    y += uiH() + std::round(6 * s);
    const bool checking = toolsChecking_ || tools_.empty();
    const bool allOk = !checking && std::ranges::all_of(tools_, [](const auto& t) { return t.ok() || t.tool.need == toolchain::Need::Optional; });
    const std::string sub = checking ? "Checking installed tools..." : allOk ? "Everything Syrax needs is installed." :
        "Download what Syrax can fetch (checksum verified, kept inside Syrax's data folder), or use your package manager.";
    for (const auto& line : p.wrap(sub, w)) { p.label(lx, y, uiH() + 4 * s, line, theme::dim); y += uiH() + 4 * s; }
    y += std::round(12 * s);
    const float rowH = std::round(40 * s);
    const Color okC = Color::rgb(0x6cc070), warnC = Color::rgb(0xe5b567);
    const int ip = std::max(14, static_cast<int>(std::round(uiH() * 1.2f)));
    for (std::size_t i = 0; i < tools_.size(); ++i) {
        const auto& t = tools_[i];
        const float ry = y + static_cast<float>(i) * rowH;
        if (i % 2 == 0) fill(r.x + 14 * s, ry, r.w - 28 * s, rowH, Color::rgb(0xffffff, 6), 8 * s);
        icon(lx, ry + (rowH - static_cast<float>(ip)) / 2, ip, t.ok() ? 0xF012C : 0xF002A, t.ok() ? okC : warnC);
        const float nx = lx + static_cast<float>(ip) + 12 * s;
        p.label(nx, ry, rowH, t.tool.name, theme::text);
        const bool dl = toolchain::canDownload(t.tool.id) && !t.ok();
        const bool busy = toolDl_ && toolDl_->id == t.tool.id;
        float reserve = 0;
        if (busy) {
            auto& pr = *toolDl_->progress;
            const long long done = pr.done, total = pr.total;
            const std::string phase = pr.getPhase();
            const bool dlPhase = total > 0 && phase.starts_with("Downloading");
            const std::string text = dlPhase ? std::format("{:.0f} / {:.0f} MB", static_cast<double>(done) / 1e6, static_cast<double>(total) / 1e6) : phase;
            const float bw = std::round(130 * s), bx = right - bw - 8 * s;
            p.labelRight(bx - 12 * s, ry, rowH, text, theme::dim);
            const float barH = std::round(6 * s), by = ry + (rowH - barH) / 2;
            fill(bx, by, bw, barH, Color::rgb(0xffffff, 28), barH / 2);
            const float frac = dlPhase ? std::clamp(static_cast<float>(done) / static_cast<float>(total), 0.0f, 1.0f) : 0.04f;
            fill(bx, by, std::max(barH, bw * frac), barH, theme::accent, barH / 2);
            reserve = bw + uiW(text) + 40 * s;
        } else {
            std::string status;
            Color sc = theme::dim;
            if (!t.found) { status = t.tool.need == toolchain::Need::Optional ? "not installed (optional)" : "not installed"; sc = warnC; }
            else if (t.tooOld) { status = std::format("{} - too old (need {}.{}+)", t.version, t.tool.minMajor, t.tool.minMinor); sc = warnC; }
            else status = (t.version.empty() ? "installed" : t.version) + (t.bundled ? "  (managed)" : "");
            float sx = right - 8 * s;
            const bool pkg = !t.ok() && !dl && toolchain::canInstallPackages() && !toolchain::packageCommand(t, distro_).empty();
            if (pkg && !toolDl_) {
                const float bw = std::round(120 * s), bh2 = rowH - std::round(10 * s);
                ui::button(p, hits_, dstyle_, {right - 8 * s - bw, ry + (rowH - bh2) / 2, bw, bh2}, "Install", BToolsPkg0 + static_cast<int>(i), true, 0xF01DA);
                sx = right - 8 * s - bw - 12 * s;
                reserve += bw + 12 * s;
            }
            if (dl && !toolDl_) {
                const float bw = std::round(120 * s), bh2 = rowH - std::round(10 * s);
                ui::button(p, hits_, dstyle_, {right - 8 * s - bw, ry + (rowH - bh2) / 2, bw, bh2}, "Download", BToolsDl0 + static_cast<int>(i), true, 0xF01DA);
                sx = right - 8 * s - bw - 12 * s;
                reserve += bw + 12 * s;
            }
            p.labelRight(sx, ry, rowH, status, sc);
            reserve += uiW(status) + 24 * s;
        }
        const float px = nx + 92 * s, avail = right - reserve - px;
        if (avail > 24 * s) p.label(px, ry, rowH, p.fit(t.tool.purpose, avail), theme::lineNum, right - reserve);
    }
    y += static_cast<float>(tools_.size()) * rowH + std::round(8 * s);
    if (!toolDlError_.empty()) {
        for (const auto& line : p.wrap(toolDlError_, w)) { p.label(lx, y, uiH() + 4 * s, line, Color::rgb(0xe06c75)); y += uiH() + 4 * s; }
        y += std::round(6 * s);
    }
    if (!allOk && !checking && !toolsCmd_.empty()) {
        p.label(lx, y, uiH() + 4 * s, std::format("Or install with your package manager on {}:", distro_.name), theme::dim);
        y += uiH() + std::round(10 * s);
        const float ch = std::round(40 * s);
        fill(lx, y, w, ch, Color::rgb(0x07080a), 8 * s);
        p.label(lx + 14 * s, y, ch, p.fit(toolsCmd_, w - 28 * s), theme::accent.mix(Color::rgb(0xffffff), 0.3f), right - 14 * s);
    }
    const float bh = std::round(uiH() + 16 * s), by = r.bottom() - bh - std::round(18 * s);
    float bx = right;
    const float bw = std::round(110 * s);
    ui::button(p, hits_, dstyle_, {bx - bw, by, bw, bh}, "Close", BDlgOk, true);
    bx -= bw + std::round(8 * s);
    ui::button(p, hits_, dstyle_, {bx - bw, by, bw, bh}, "Re-check", BToolsRecheck, false);
    bx -= bw + std::round(8 * s);
    if (!allOk && !checking && !toolsCmd_.empty()) { ui::button(p, hits_, dstyle_, {bx - std::round(140 * s), by, std::round(140 * s), bh}, "Copy command", BToolsCopy, false); bx -= std::round(148 * s); }
    if (toolReminders_) ui::button(p, hits_, dstyle_, {lx, by, std::round(190 * s), bh}, "Don't remind me", BToolsMute, false);
}

}  // namespace syrax
