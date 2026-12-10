// SPDX-License-Identifier: MIT
// syrax.app / icon - the application icon (a peach "S" on a dark tile, drawn from distance fields) and the launcher entry.
//
// Wayland shells pick the taskbar icon from a .desktop file whose name matches the window's app id, so Syrax writes
// ~/.local/share/applications/syrax.desktop and the icon PNGs on start (idempotent, user level). Compositors that support
// xdg-toplevel-icon get the pixels directly (App::run calls win_.setIcon).
module syrax.app;
import std;
import darksister.util;

using namespace darksister;
namespace fs = std::filesystem;

namespace syrax {
namespace {

constexpr float kPi = 3.14159265f;

float rrectDist(float px, float py, float hx, float hy, float r) {   // signed distance to a rounded rectangle centred on the origin
    const float qx = std::abs(px) - hx + r, qy = std::abs(py) - hy + r;
    return std::hypot(std::max(qx, 0.0f), std::max(qy, 0.0f)) + std::min(std::max(qx, qy), 0.0f) - r;
}

// Distance to a stroked circular arc with round caps: centre (cx, cy), radius R, half stroke width hw, the arc covers the
// angles within `half` of `mid` (radians, y down).
float arcDist(float px, float py, float cx, float cy, float R, float hw, float mid, float half) {
    const float dx = px - cx, dy = py - cy;
    float d = std::atan2(dy, dx) - mid;
    while (d > kPi) d -= 2 * kPi;
    while (d < -kPi) d += 2 * kPi;
    if (std::abs(d) <= half) return std::abs(std::hypot(dx, dy) - R) - hw;
    float best = 1e9f;
    for (const float sgn : {-1.0f, 1.0f}) {
        const float a = mid + sgn * half;
        best = std::min(best, std::hypot(px - (cx + R * std::cos(a)), py - (cy + R * std::sin(a))) - hw);
    }
    return best;
}

// The "S": two bowls, the top one open to the lower right, the bottom one to the upper left.
float letterDist(float x, float y) {
    constexpr float R = 0.135f, hw = 0.077f, deg = kPi / 180.0f;
    const float top = arcDist(x, y, 0.5f, 0.365f, R, hw, -152.5f * deg, 117.5f * deg);
    const float bot = arcDist(x, y, 0.5f, 0.635f, R, hw, 27.5f * deg, 117.5f * deg);
    return std::min(top, bot);
}

float coverage(float sd, float px) { return std::clamp(0.5f - sd * px, 0.0f, 1.0f); }

}  // namespace

std::vector<std::uint32_t> appIconPixels(int size) {
    std::vector<std::uint32_t> out(static_cast<std::size_t>(size) * static_cast<std::size_t>(size), 0);
    const float n = static_cast<float>(size);
    for (int yi = 0; yi < size; ++yi)
        for (int xi = 0; xi < size; ++xi) {
            const float x = (static_cast<float>(xi) + 0.5f) / n, y = (static_cast<float>(yi) + 0.5f) / n;
            const float tileCov = coverage(rrectDist(x - 0.5f, y - 0.5f, 0.47f, 0.47f, 0.215f), n);
            if (tileCov <= 0) continue;
            // dark tile, a little lighter at the top, with a hairline of light around its edge
            float r = 0x1d + (0x0b - 0x1d) * y, g = 0x1f + (0x0c - 0x1f) * y, b = 0x29 + (0x10 - 0x29) * y;
            const float edge = std::clamp(1.0f - std::abs(rrectDist(x - 0.5f, y - 0.5f, 0.47f, 0.47f, 0.215f) + 0.004f) * n * 0.7f, 0.0f, 1.0f) * 0.10f;
            r += (255 - r) * edge; g += (255 - g) * edge; b += (255 - b) * edge;
            // a soft peach glow behind the letter
            const float glow = std::clamp(1.0f - std::hypot(x - 0.5f, y - 0.5f) / 0.42f, 0.0f, 1.0f);
            r += (0xff - r) * glow * glow * 0.10f; g += (0xc7 - g) * glow * glow * 0.10f; b += (0x99 - b) * glow * glow * 0.10f;
            // the letter: peach, lighter on top
            const float lc = coverage(letterDist(x, y), n);
            if (lc > 0) {
                const float t = std::clamp((y - 0.2f) / 0.6f, 0.0f, 1.0f);
                const float lr = 0xff + (0xf0 - 0xff) * t, lg = 0xdf + (0x93 - 0xdf) * t, lb = 0xc0 + (0x5a - 0xc0) * t;
                r += (lr - r) * lc; g += (lg - g) * lc; b += (lb - b) * lc;
            }
            const auto q = [&](float v) { return static_cast<std::uint32_t>(std::clamp(v * tileCov, 0.0f, 255.0f)); };
            out[static_cast<std::size_t>(yi) * static_cast<std::size_t>(size) + static_cast<std::size_t>(xi)] =
                (static_cast<std::uint32_t>(std::round(tileCov * 255.0f)) << 24) | (q(r) << 16) | (q(g) << 8) | q(b);
        }
    return out;
}

void App::installDesktopEntry() {
    if (!opt_.screenshot.empty() || std::getenv("SYRAX_NO_INTEGRATION")) return;
    std::error_code ec;
    fs::path data;
    if (const char* x = std::getenv("XDG_DATA_HOME"); x && *x) data = x;
    else if (const char* h = std::getenv("HOME"); h && *h) data = fs::path(h) / ".local/share";
    else return;
    // an installed package provides its own entry; do not shadow it
    for (const char* sys : {"/usr/share/applications/syrax.desktop", "/usr/local/share/applications/syrax.desktop"})
        if (fs::exists(sys, ec)) return;
    const fs::path exe = fs::read_symlink("/proc/self/exe", ec);
    if (ec || exe.empty()) return;

    std::string quoted;   // the Exec line: quoted, with " ` $ and \ escaped
    for (const char c : exe.string()) { if (c == '"' || c == '`' || c == '$' || c == '\\') quoted += '\\'; quoted += c; }
    const std::string entry =
        "[Desktop Entry]\nType=Application\nName=Syrax\nGenericName=LaTeX Editor\nComment=Offline LaTeX editor\n"
        "Exec=\"" + quoted + "\" %F\nIcon=syrax\nTerminal=false\nCategories=Office;Publishing;TextEditor;Development;\n"
        "MimeType=text/x-tex;\nStartupWMClass=syrax\nStartupNotify=true\n";
    const fs::path desktop = data / "applications/syrax.desktop";
    bool changed = false;
    if (auto cur = readFile(desktop.string()); !cur || *cur != entry) {
        fs::create_directories(desktop.parent_path(), ec);
        if (writeFile(desktop.string(), entry)) changed = true;
    }

    constexpr std::string_view kIconRev = "s-1";   // bump when the drawing changes
    const fs::path stamp = data / "icons/hicolor/.syrax-icon-rev";
    const bool fresh = readFile(stamp.string()).value_or("") == kIconRev;
    for (const int size : {48, 128, 256}) {
        const fs::path png = data / "icons/hicolor" / std::format("{}x{}", size, size) / "apps/syrax.png";
        if (fresh && fs::exists(png, ec)) continue;
        fs::create_directories(png.parent_path(), ec);
        const auto argb = appIconPixels(size);
        std::vector<std::uint8_t> rgba(argb.size() * 4);
        for (std::size_t i = 0; i < argb.size(); ++i) {   // premultiplied ARGB -> straight RGBA
            const std::uint32_t p = argb[i], a = p >> 24;
            const auto un = [&](std::uint32_t c) { return static_cast<std::uint8_t>(a ? std::min<std::uint32_t>(255, c * 255 / a) : 0); };
            rgba[i * 4] = un((p >> 16) & 255); rgba[i * 4 + 1] = un((p >> 8) & 255); rgba[i * 4 + 2] = un(p & 255);
            rgba[i * 4 + 3] = static_cast<std::uint8_t>(a);
        }
        if (writePng(png, static_cast<std::uint32_t>(size), static_cast<std::uint32_t>(size), rgba)) changed = true;
    }
    if (!fresh) writeFile(stamp.string(), std::string(kIconRev));
    if (changed) {   // a stale icon cache would hide the new icon until the next login
        fs::remove(data / "icons/hicolor/icon-theme.cache", ec);
        std::error_code ec2;
        fs::last_write_time(data / "icons/hicolor", fs::file_time_type::clock::now(), ec2);
    }
}

}  // namespace syrax
