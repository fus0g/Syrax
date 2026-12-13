// SPDX-License-Identifier: MIT
// syrax.app / icon - the application icon (a golden dragon on a dark tile, filled from outlines) and the launcher entry.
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

struct Pt { float x, y; };

float rrectDist(float px, float py, float hx, float hy, float r) {   // signed distance to a rounded rectangle centred on the origin
    const float qx = std::abs(px) - hx + r, qy = std::abs(py) - hy + r;
    return std::hypot(std::max(qx, 0.0f), std::max(qy, 0.0f)) + std::min(std::max(qx, qy), 0.0f) - r;
}

float coverage(float sd, float px) { return std::clamp(0.5f - sd * px, 0.0f, 1.0f); }

// Fills `poly` (even-odd, unit coordinates) into `mask` (size*size, union by max) with 4 sub-scanlines per pixel row and exact horizontal spans.
void fillPolygon(std::vector<float>& mask, int size, const std::vector<Pt>& poly) {
    if (poly.size() < 3) return;
    const float n = static_cast<float>(size);
    std::vector<Pt> fitted;   // the drawing is a little smaller and lower than the tile so the horns keep clear of its edge
    for (const Pt& q : poly) fitted.push_back({(q.x - 0.5f) * 0.88f + 0.5f - 0.015f, (q.y - 0.5f) * 0.88f + 0.5f + 0.045f});
    const std::vector<Pt>& poly2 = fitted;
    float y0 = 1e9f, y1 = -1e9f;
    for (const Pt& p : poly2) { y0 = std::min(y0, p.y * n); y1 = std::max(y1, p.y * n); }
    const int r0 = std::max(0, static_cast<int>(std::floor(y0))), r1 = std::min(size - 1, static_cast<int>(std::floor(y1)));
    std::vector<float> row(static_cast<std::size_t>(size));
    std::vector<float> xs;
    for (int py = r0; py <= r1; ++py) {
        std::ranges::fill(row, 0.0f);
        for (int k = 0; k < 4; ++k) {
            const float y = static_cast<float>(py) + (static_cast<float>(k) + 0.5f) / 4;
            xs.clear();
            for (std::size_t i = 0; i < poly2.size(); ++i) {
                const Pt a{poly2[i].x * n, poly2[i].y * n}, b{poly2[(i + 1) % poly2.size()].x * n, poly2[(i + 1) % poly2.size()].y * n};
                if ((a.y <= y) == (b.y <= y)) continue;
                xs.push_back(a.x + (y - a.y) / (b.y - a.y) * (b.x - a.x));
            }
            std::ranges::sort(xs);
            for (std::size_t i = 0; i + 1 < xs.size(); i += 2) {
                const float xa = std::max(0.0f, xs[i]), xb = std::min(n, xs[i + 1]);
                for (int px = static_cast<int>(std::floor(xa)); px <= static_cast<int>(std::floor(xb)) && px < size; ++px)
                    row[static_cast<std::size_t>(px)] += (std::min(xb, static_cast<float>(px + 1)) - std::max(xa, static_cast<float>(px))) * 0.25f;
            }
        }
        for (int px = 0; px < size; ++px) {
            float& m = mask[static_cast<std::size_t>(py) * static_cast<std::size_t>(size) + static_cast<std::size_t>(px)];
            m = std::max(m, std::min(1.0f, row[static_cast<std::size_t>(px)]));
        }
    }
}

// The dragon: an S-shaped body that narrows to a tail, a ridge of spines along the back, and a head with horns and whiskers.
// Returns its coverage (the body, head and spines) and the eye.
void dragonMasks(int size, std::vector<float>& gold, std::vector<float>& eye) {
    const std::array<Pt, 10> ctl = {{{0.74f, 0.27f}, {0.69f, 0.25f}, {0.50f, 0.19f}, {0.31f, 0.31f}, {0.40f, 0.47f}, {0.62f, 0.56f}, {0.68f, 0.71f}, {0.54f, 0.83f}, {0.33f, 0.80f}, {0.22f, 0.66f}}};
    // Catmull-Rom through the control points
    std::vector<Pt> c;
    for (std::size_t i = 1; i + 2 < ctl.size(); ++i)
        for (int k = 0; k < 24; ++k) {
            const float t = static_cast<float>(k) / 24, t2 = t * t, t3 = t2 * t;
            const Pt &p0 = ctl[i - 1], &p1 = ctl[i], &p2 = ctl[i + 1], &p3 = ctl[i + 2];
            const auto f = [&](float a, float b, float cc, float d) { return 0.5f * (2 * b + (-a + cc) * t + (2 * a - 5 * b + 4 * cc - d) * t2 + (-a + 3 * b - 3 * cc + d) * t3); };
            c.push_back({f(p0.x, p1.x, p2.x, p3.x), f(p0.y, p1.y, p2.y, p3.y)});
        }
    c.push_back(ctl[ctl.size() - 2]);
    const std::size_t N = c.size();
    std::vector<Pt> tan(N), nor(N);
    std::vector<float> w(N);
    for (std::size_t i = 0; i < N; ++i) {
        const Pt a = c[i == 0 ? 0 : i - 1], b = c[std::min(N - 1, i + 1)];
        const float l = std::max(1e-6f, std::hypot(b.x - a.x, b.y - a.y));
        tan[i] = {(b.x - a.x) / l, (b.y - a.y) / l};
        nor[i] = {-tan[i].y, tan[i].x};   // the back (towards the screen top at the head)
        const float t = static_cast<float>(i) / static_cast<float>(N - 1);
        w[i] = 0.058f * std::pow(1.0f - t, 0.75f) + 0.004f;   // half width: thick neck, a point at the tail
    }
    std::vector<Pt> body;
    for (std::size_t i = 0; i < N; ++i) body.push_back({c[i].x + nor[i].x * w[i], c[i].y + nor[i].y * w[i]});
    for (std::size_t i = N; i-- > 0;) body.push_back({c[i].x - nor[i].x * w[i], c[i].y - nor[i].y * w[i]});
    fillPolygon(gold, size, body);
    // spines along the back
    for (std::size_t i = 10; i + 6 < N; i += 7) {
        const float t = static_cast<float>(i) / static_cast<float>(N - 1), h = 0.045f * (1.0f - t * 0.8f), hw = w[i] * 0.5f + 0.012f;
        const Pt base = {c[i].x + nor[i].x * (w[i] - 0.004f), c[i].y + nor[i].y * (w[i] - 0.004f)};
        fillPolygon(gold, size, {{base.x - tan[i].x * hw, base.y - tan[i].y * hw},
                                 {base.x + nor[i].x * h + tan[i].x * hw * 0.9f, base.y + nor[i].y * h + tan[i].y * hw * 0.9f},
                                 {base.x + tan[i].x * hw, base.y + tan[i].y * hw}});
    }
    // the head in its own frame: f = the way the dragon looks, s = up
    const Pt f = {-tan[0].x, -tan[0].y}, s = nor[0], o = c[0];
    const auto H = [&](float a, float b) { return Pt{o.x + f.x * a + s.x * b, o.y + f.y * a + s.y * b}; };
    fillPolygon(gold, size, {H(-0.05f, 0.07f), H(0.02f, 0.085f), H(0.08f, 0.078f), H(0.15f, 0.05f), H(0.215f, 0.04f), H(0.235f, 0.015f), H(0.19f, 0.0f),
                             H(0.11f, -0.004f), H(0.19f, -0.025f), H(0.16f, -0.055f), H(0.07f, -0.08f), H(-0.02f, -0.08f), H(-0.06f, -0.06f)});
    fillPolygon(gold, size, {H(0.03f, 0.08f), H(-0.05f, 0.15f), H(-0.15f, 0.165f), H(-0.08f, 0.115f), H(-0.03f, 0.07f)});    // horns
    fillPolygon(gold, size, {H(0.07f, 0.078f), H(0.03f, 0.17f), H(-0.05f, 0.235f), H(-0.01f, 0.14f), H(0.02f, 0.08f)});
    fillPolygon(gold, size, {H(0.2f, 0.03f), H(0.16f, 0.1f), H(0.1f, 0.15f), H(0.14f, 0.085f), H(0.17f, 0.04f)});           // a brow ridge / crest
    fillPolygon(gold, size, {H(0.2f, 0.0f), H(0.28f, -0.05f), H(0.3f, -0.12f), H(0.25f, -0.07f), H(0.18f, -0.015f)});       // a whisker
    fillPolygon(gold, size, {H(0.09f, -0.07f), H(0.12f, -0.15f), H(0.08f, -0.2f), H(0.08f, -0.13f), H(0.05f, -0.075f)});    // a chin whisker
    // the eye
    fillPolygon(eye, size, {H(0.085f, 0.052f), H(0.125f, 0.056f), H(0.135f, 0.038f), H(0.095f, 0.03f)});
}

}  // namespace

std::vector<std::uint32_t> appIconPixels(int size) {
    const std::size_t total = static_cast<std::size_t>(size) * static_cast<std::size_t>(size);
    std::vector<float> gold(total, 0.0f), eye(total, 0.0f);
    dragonMasks(size, gold, eye);
    std::vector<std::uint32_t> out(total, 0);
    const float n = static_cast<float>(size);
    for (int yi = 0; yi < size; ++yi)
        for (int xi = 0; xi < size; ++xi) {
            const std::size_t at = static_cast<std::size_t>(yi) * static_cast<std::size_t>(size) + static_cast<std::size_t>(xi);
            const float x = (static_cast<float>(xi) + 0.5f) / n, y = (static_cast<float>(yi) + 0.5f) / n;
            const float tileCov = coverage(rrectDist(x - 0.5f, y - 0.5f, 0.47f, 0.47f, 0.215f), n);
            if (tileCov <= 0) continue;
            // dark tile with a hairline of light at its edge and a faint golden glow
            float r = 0x1d + (0x0b - 0x1d) * y, g = 0x1f + (0x0c - 0x1f) * y, b = 0x29 + (0x10 - 0x29) * y;
            const float edge = std::clamp(1.0f - std::abs(rrectDist(x - 0.5f, y - 0.5f, 0.47f, 0.47f, 0.215f) + 0.004f) * n * 0.7f, 0.0f, 1.0f) * 0.10f;
            r += (255 - r) * edge; g += (255 - g) * edge; b += (255 - b) * edge;
            const float glow = std::clamp(1.0f - std::hypot(x - 0.5f, y - 0.5f) / 0.45f, 0.0f, 1.0f);
            r += (0xe8 - r) * glow * glow * 0.12f; g += (0xa8 - g) * glow * glow * 0.12f; b += (0x30 - b) * glow * glow * 0.12f;
            // the dragon in gold: bright at the top, deep amber at the tail
            if (const float m = gold[at]; m > 0) {
                const float t = std::clamp((y - 0.15f) / 0.7f, 0.0f, 1.0f);
                const float lr = t < 0.5f ? 0xff + (0xf2 - 0xff) * t * 2 : 0xf2 + (0xc2 - 0xf2) * (t - 0.5f) * 2;
                const float lg = t < 0.5f ? 0xe3 + (0xb4 - 0xe3) * t * 2 : 0xb4 + (0x7a - 0xb4) * (t - 0.5f) * 2;
                const float lb = t < 0.5f ? 0x8a + (0x3a - 0x8a) * t * 2 : 0x3a + (0x1c - 0x3a) * (t - 0.5f) * 2;
                r += (lr - r) * m; g += (lg - g) * m; b += (lb - b) * m;
            }
            if (const float m = eye[at]; m > 0) { r += (0x2a - r) * m; g += (0x10 - g) * m; b += (0x08 - b) * m; }
            const auto q = [&](float v) { return static_cast<std::uint32_t>(std::clamp(v * tileCov, 0.0f, 255.0f)); };
            out[at] = (static_cast<std::uint32_t>(std::round(tileCov * 255.0f)) << 24) | (q(r) << 16) | (q(g) << 8) | q(b);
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
    const fs::path exe = fs::read_symlink("/proc/self/exe", ec);
    if (ec || exe.empty()) return;
    const fs::path desktop = data / "applications/syrax.desktop";
    const fs::path stamp = data / "icons/hicolor/.syrax-icon-rev";
    // an installed package provides its own entry; do not shadow it
    for (const char* prefix : {"/usr", "/usr/local"}) {
        if (!fs::exists(fs::path(prefix) / "share/applications/syrax.desktop", ec)) continue;
        // A copy run earlier from a build folder or an archive may have written one of its own, which would hide the package's for
        // good. The installed program removes it; only what this function wrote (its stamp and its wording) is touched.
        const std::string own = readFile(desktop.string()).value_or("");
        if (exe == fs::path(prefix) / "bin/syrax" && fs::exists(stamp, ec) && own.find("\nComment=Offline LaTeX editor\n") != std::string::npos) {
            fs::remove(desktop, ec);
            for (const int size : {48, 128, 256}) fs::remove(data / "icons/hicolor" / std::format("{}x{}", size, size) / "apps/syrax.png", ec);
            fs::remove(stamp, ec);
            fs::last_write_time(data / "icons/hicolor", fs::file_time_type::clock::now(), ec);
        }
        return;
    }

    std::string quoted;   // the Exec line: quoted, with " ` $ and \ escaped
    for (const char c : exe.string()) { if (c == '"' || c == '`' || c == '$' || c == '\\') quoted += '\\'; quoted += c; }
    const std::string entry =
        "[Desktop Entry]\nType=Application\nName=Syrax\nGenericName=LaTeX Editor\nComment=Offline LaTeX editor\n"
        "Exec=\"" + quoted + "\" %F\nIcon=syrax\nTerminal=false\nCategories=Office;Publishing;TextEditor;Development;\n"
        "MimeType=text/x-tex;\nStartupWMClass=syrax\nStartupNotify=true\n"
        "Actions=new-window;\n\n[Desktop Action new-window]\nName=New Window\nExec=\"" + quoted + "\" --new-window\n";
    bool changed = false;
    if (auto cur = readFile(desktop.string()); !cur || *cur != entry) {
        fs::create_directories(desktop.parent_path(), ec);
        if (writeFile(desktop.string(), entry)) changed = true;
    }

    constexpr std::string_view kIconRev = "dragon-1";   // bump when the drawing changes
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
