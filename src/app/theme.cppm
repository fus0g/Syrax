// SPDX-License-Identifier: MIT
// syrax.theme - the colours of Syrax: the Daemon design system's "island" theme (a translucent, blurred frame with near-black rounded
// panels floating on it, outlined pills, soft pastel syntax colours) with Syrax's golden peach as the accent.
export module syrax.theme;
import std;
import darksister.draw;
import darksister.widgets;
import darksister.codeview;
import darksister.dialog;
import darksister.controls;
import darksister.syntax;
using namespace darksister;

export namespace syrax {
namespace theme {
inline constexpr Color frame = Color::rgb(0x111218, 214);   // the chrome between the islands (the compositor blurs what is behind it)
inline constexpr Color editorBg = Color::rgb(0x0a0b0d);
inline constexpr Color bg = Color::rgb(0x1a1b1f);
inline constexpr Color lineHl = Color::rgb(0x15171b);
inline constexpr Color selection = Color::rgb(0x4d3a26);       // peach, darkened
inline constexpr Color selectionIdle = Color::rgb(0x34363d);
inline constexpr Color text = Color::rgb(0xd1d4da);
inline constexpr Color lineNum = Color::rgb(0x565962);
inline constexpr Color lineNumActive = Color::rgb(0xaeb2bb);
inline constexpr Color guide = Color::rgb(0x1f2126);
inline constexpr Color caret = Color::rgb(0xffc799);
inline constexpr Color stripBg = Color::rgb(0x060709);          // tab strip: darker than the editor
inline constexpr Color sideBg = Color::rgb(0x0d0e11);           // project island
inline constexpr Color sideSel = Color::rgb(0x1a1c21);
inline constexpr Color sideHover = Color::rgb(0x121317);
inline constexpr Color panelBg = Color::rgb(0x0b0c0f);          // problems / log island
inline constexpr Color panelHead = Color::rgb(0x07080a);
inline constexpr Color pdfBg = Color::rgb(0x15161a);            // the canvas behind the PDF pages
inline constexpr Color border = Color::rgb(0x2e3036);
inline constexpr Color accent = Color::rgb(0xffc799);           // golden peach
inline constexpr Color accentDeep = Color::rgb(0xe89e5e);
inline constexpr Color onAccent = Color::rgb(0x14110d);         // text on the accent
inline constexpr Color dim = Color::rgb(0x8a8e98);
inline constexpr Color match = Color::rgb(0x5a4a22);
inline constexpr Color bracket = Color::rgb(0x7d8494);
inline constexpr Color danger = Color::rgb(0xe5484d);
inline constexpr Color warning = Color::rgb(0xe5c07b);
inline constexpr Color ok = Color::rgb(0x6aab73);
inline constexpr Color scrollbar = Color::rgb(0x7a8090, 110);
inline constexpr Color pillEdge = Color::rgb(0xffffff, 34);
inline constexpr Color pillFill = Color::rgb(0x0d0e11);

inline constexpr Color syntax(Tok t) {
    switch (t) {
        case Tok::Keyword: return Color::rgb(0xcf8e6d);    // warm orange: \section, \begin, \usepackage
        case Tok::Type: return Color::rgb(0x4ec9b0);       // teal: environment and package names
        case Tok::String: return Color::rgb(0x6aab73);     // soft green: labels, references, citations
        case Tok::Number: return Color::rgb(0xb5cea8);
        case Tok::Comment: return Color::rgb(0x6c7280);
        case Tok::Preproc: return Color::rgb(0xc586c0);
        case Tok::Function: return Color::rgb(0x56a8f5);   // blue: other commands
        case Tok::Operator: return Color::rgb(0x9aa0ac);   // braces, & ~ ^ _
        case Tok::Constant: return Color::rgb(0xc77dbb);   // violet: math
        case Tok::Key: return Color::rgb(0x7fb7ff);
        default: return text;
    }
}

inline const ui::Theme& widgets() {
    static const ui::Theme t{.text = text, .dim = dim, .border = border, .selection = selection, .accent = accent, .rowIdle = sideSel, .rowHover = sideHover, .guide = guide, .scrollbar = scrollbar};
    return t;
}

inline const ui::CodeStyle& codeStyle() {
    static const ui::CodeStyle st = [] {
        ui::CodeStyle c{.bg = editorBg, .lineHl = lineHl, .selection = selection, .selectionIdle = selectionIdle, .bracket = bracket, .guide = guide,
                        .caret = caret, .lineNum = lineNum, .lineNumActive = lineNumActive};
        for (std::size_t i = 0; i < c.syntax.size(); ++i) c.syntax[i] = syntax(static_cast<Tok>(i));
        return c;
    }();
    return st;
}

inline const ui::DialogStyle& dialog() {
    static const ui::DialogStyle st = [] {
        ui::DialogStyle d;
        d.accent = accent; d.onAccent = onAccent; d.text = text; d.dim = dim; d.placeholder = lineNum; d.caret = caret; d.error = danger;
        d.sideBg = sideBg; d.mainBg = editorBg; d.rowSel = Color::rgb(0x2a2218); d.rowHover = sideHover;
        return d;
    }();
    return st;
}

inline const ui::PopupStyle& popup() {
    static const ui::PopupStyle p{.text = text, .detail = Color::rgb(0x7a7e88), .dim = dim, .accent = accent, .border = border, .scrollbar = Color::rgb(0x3a3d45)};
    return p;
}
}  // namespace theme
}  // namespace syrax
