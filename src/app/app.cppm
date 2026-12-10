// SPDX-License-Identifier: MIT
// syrax.app - the Syrax application: the project tree, the LaTeX editor with its tabs, the compiler, the PDF preview and the
// problems panel, drawn with darksister in the Daemon "island" style. The class is declared here; its members live in impl/*.cpp
// (core: loop, compile, sync; files: documents and the project; layout; render; input; overlays: menus, prompts, dialogs, completion).
export module syrax.app;
import std;
import darksister.codeview;
import darksister.controls;
import darksister.dialog;
import darksister.draw;
import darksister.filedialog;
import darksister.filetree;
import darksister.font;
import darksister.geometry;
import darksister.icons;
import darksister.image;
import darksister.input;
import darksister.lineedit;
import darksister.panels;
import darksister.pdf;
import darksister.pictures;
import darksister.raster;
import darksister.splits;
import darksister.syntax;
import darksister.search;
import darksister.spell;
import darksister.synctex;
import darksister.textbuffer;
import darksister.textdocument;
import darksister.util;
import darksister.vulkan;
import darksister.wayland;
import darksister.widgets;
import syrax.analysis;
import syrax.compiler;
import syrax.tex;
import syrax.theme;

export namespace syrax {

struct Options {
    std::vector<std::string> paths;   // files and folders to open
    std::string screenshot;           // draw one frame on the CPU, write it as a PNG and exit
    int shotW = 1360, shotH = 820;
    std::string script;               // commands played before the screenshot: "compile", "problems", "menu:file", "templates", "find", ...
};

// The whole program: argument parsing and the run loop (kept out of main.cpp, where the module-aware compiler struggles).
int run(int argc, char** argv);

// What a click on the chrome (buttons, tabs of the panels) means. Recorded with the rectangle in Hits while drawing.
enum Btn : int {
    BNone = -1, BLogo = 1, BMenuFile, BMenuView, BCompile, BAuto, BWinMin, BWinMax, BWinClose,
    BPdfZoomIn, BPdfZoomOut, BPdfFit, BPdfSync, BPdfHide, BPdfShow,
    BTabProblems, BTabLog, BPanelHide, BPanelShow, BSideNewFile, BSideNewFolder, BSideRefresh, BSideHide,
    BPromptClose, BFindNext, BFindPrev, BFindCase, BReplaceOne, BReplaceAll,
    BOpenFolder, BOpenFile, BNewDoc, BTemplates, BReveal,
    BSideTabFiles, BSideTabOutline, BSideTabSymbols, BMenuInsert, BMenuTools, BMenuEdit, BMenuHelp,
    BAct0 = 59100, BActFiles = BAct0, BActOutline, BActSymbols, BActBuild, BActProblems, BActSearch, BActPdf,
    BToolCompile, BToolStop, BToolSync, BToolAuto, BToolMain,
    BDlgOk, BDlgCancel, BDlgDiscard, BDlgField, BDlgF0 = 900, BDlgChk0 = 950,   // wizard fields and check boxes: + i
    BDlgRow0 = 1000,   // template rows: BDlgRow0 + i
    BOutlineRow0 = 20000, BSymGroup0 = 29000, BSymbol0 = 30000, BImgRow0 = 40000, BDlgRecent0 = 70000, BDlgRecentDel0 = 70200, BDlgProjTab0 = 70400, BSearchRow0 = 60000, BTabSearch = 59000, BPdfFind = 59001,
    BProblemRow0 = 100000,                                          // problem rows: BProblemRow0 + i
};

enum class TabKind { Text, Image };

struct Tab {
    TabKind kind = TabKind::Text;
    std::unique_ptr<darksister::TextDocument> doc;
    std::string path, name;
    darksister::PictureCache::Key pic = 0;   // image tabs
    int picW = 0, picH = 0;
    std::string error;
    bool modified() const { return doc && doc->modified(); }
};

enum class PromptKind { None, Find, Replace, GotoLine, NewFile, NewFolder, Rename, FindInFiles, PdfFind };
enum class DialogKind { None, Templates, Confirm, Message, Shortcuts, Table, Figure, WordCount, Projects };

// What the confirm dialog will do once the user decides.
struct PendingAction {
    enum class Kind { None, CloseTab, Quit, CloseProject, Delete } kind = Kind::None;
    int tab = -1;
    std::string path;   // Delete
};

struct Candidate {
    std::string label, insert, detail;
};

class App {
public:
    App();
    ~App();
    int run(const Options& opt);

private:
    using Clock = std::chrono::steady_clock;
    using Rect = darksister::Rect;
    using Color = darksister::Color;

    // ------------------------------------------------------------ core.cpp
    void setup(const Options& opt);
    void loadSettings();
    void saveSettings() const;
    bool update(Clock::time_point now, float dt);          // timers, async results; true while animating
    void onResize(int w, int h, float s);
    void setMessage(std::string m, bool error = false, float seconds = 4);
    void command(std::string_view name);                     // a command by name (used by menus, shortcuts and scripts)
    void startCompile(bool silent = false);
    void finishCompile(CompileResult r);
    void loadPdf(const std::string& path);
    void forwardSearch();
    void backwardSearch(float px, float py);
    void refreshLabels();
    void refreshBib();
    void rebuildDiags();
    void runLint();
    void rebuildOutline();
    void format(std::string_view open, std::string_view close);   // wraps the selection (or an empty pair at the cursor)
    void insertSnippet(std::string_view text);      // text at the cursor; a `{}` marks where the cursor goes
    void startSpell();
    void openEditorMenu(float x, float y);
    void runSearch();
    void openSearchHit(std::size_t i);
    void pdfFindUpdate();
    void pdfFindStep(bool forward);
    void exportZip();
    void cleanAux();
    void openWizard(DialogKind k);
    void applyWizard();
    std::string findMainFile() const;
    void screenshot(const Options& opt);

    // ------------------------------------------------------------ files.cpp
    Tab* cur() { return cur_ >= 0 && cur_ < static_cast<int>(tabs_.size()) ? tabs_[static_cast<std::size_t>(cur_)].get() : nullptr; }
    darksister::TextDocument* doc() { Tab* t = cur(); return t && t->kind == TabKind::Text ? t->doc.get() : nullptr; }
    int tabIndex(const std::string& path) const;
    bool openPath(const std::string& path, int line = -1);
    bool openText(const std::string& path);
    bool openImage(const std::string& path);
    void newUntitled();
    bool saveTab(int i);
    bool saveCurrentAs();
    void saveAll();
    void closeTab(int i, bool force = false);
    void closeAllTabs();
    void requestClose(int i);
    void requestQuit();
    void openProject(const std::string& dir);
    void closeProject();
    void reloadChangedFiles();
    void createFile(const std::string& name, bool folder, const std::string& body = {});
    void renameEntry(const std::string& from, const std::string& newName);
    void deleteEntry(const std::string& path);
    void applyTemplate(int index, const std::string& fileName);
    std::string dirForNew() const;
    void revealCurrent();

    // ------------------------------------------------------------ layout.cpp
    void layout();
    float S() const { return scale_; }
    float treeRowH() const { return std::round(font_.uiLineHeight() + 10 * scale_); }
    float uiH() const { return font_.uiLineHeight(); }
    float lh() const { return font_.lineHeight(); }
    float cw() const { return font_.cellW(); }
    float uiW(std::string_view t) { return font_.uiWidth(t); }
    float maxScroll(darksister::TextDocument& d) const;
    void clampScroll(darksister::TextDocument& d);
    void ensureCursorVisible(darksister::TextDocument& d);
    darksister::Pos posAt(darksister::TextDocument& d, float x, float y);
    float gutterW(const darksister::TextDocument& d) const;
    void syncTabs();

    // ------------------------------------------------------------ render.cpp
    void draw();
    void carve(const Rect& r, float radius = 0);
    void fill(const Rect& r, Color c, float radius = 0) { dl_.rect(font_, r.x, r.y, r.w, r.h, c, radius); }
    void fill(float x, float y, float w, float h, Color c, float radius = 0) { dl_.rect(font_, x, y, w, h, c, radius); }
    darksister::ui::Painter painter() { return {dl_, font_, scale_, theme::widgets()}; }
    float label(float x, const Rect& row, std::string_view t, Color c, float maxX = std::numeric_limits<float>::infinity());
    float labelRight(float xRight, const Rect& row, std::string_view t, Color c);
    void icon(float x, float y, int size, char32_t glyph, Color c);
    void iconIn(const Rect& r, int size, char32_t glyph, Color c);
    void pillBox(const Rect& r, bool hot, Color fillHot);
    void drawTitleBar();
    void drawToolbarTip();
    void openMainMenu(const Rect& anchor);
    Rect closePill() const;
    Rect logoPill() const;
    float barShift() const;
    int mbarIndex(int id) const;
    void mbarLayout();
    void mbarToggle();
    void mbarHide();
    void mbarOpen(int i);
    void mbarTick(Clock::time_point now);
    void drawMenuBar();
    void drawProjects(const Rect& r);
    void addRecentProject(const std::string& dir);
    void addRecentFile(const std::string& path);
    void autosave(Clock::time_point now);
    void drawSidebar();
    void drawActivityBar();
    void drawOutline();
    void drawSymbols();
    void drawEditorIsland();
    void drawTabStrip();
    void drawEditor(darksister::TextDocument& d);
    void drawImageTab(Tab& t);
    void drawPdfIsland();
    void drawPanel();
    void drawStatus();
    void drawPrompt();
    void drawWelcome();
    void drawFileIcon(float x, float y, const std::string& name, float alpha);
    char32_t fileGlyph(const std::string& name, bool dir) const;
    Color diagColor(tex::Severity s) const;

    // ------------------------------------------------------------ input.cpp
    void onKey(const darksister::KeyEvent& k);
    void onButton(darksister::Button b, bool pressed);
    void onMove(float x, float y);
    void onScroll(float dxPx, float dyPx, int stepsX, int stepsY);
    bool shortcut(const darksister::KeyEvent& k);
    void editorKey(const darksister::KeyEvent& k);
    bool smartEnter(darksister::TextDocument& d);
    void click(int id, bool dbl);
    void pressInEditor(bool shift);
    void updateCursor();
    darksister::Edge edgeAt(float x, float y) const;

    // ------------------------------------------------------------ overlays.cpp
    void openMenu(int which, const Rect& anchor);
    void openTreeMenu(float x, float y);
    void menuCommand(int id);
    void drawMenu();
    void openPrompt(PromptKind k, const std::string& initial = {});
    void closePrompt();
    bool promptKey(const darksister::KeyEvent& k);
    void findStep(bool forward);
    void replaceOne();
    void replaceAll();
    void openDialog(DialogKind k);
    void closeDialog();
    void drawDialog();
    bool dialogKey(const darksister::KeyEvent& k);
    void dialogClick(int id, bool dbl);
    void confirm(PendingAction a, std::string text);
    void runPending(bool save);
    void message(std::string title, std::string text);
    void updateCompletion(bool force = false);
    bool completionKey(const darksister::KeyEvent& k);
    void acceptCompletion();
    void drawCompletion();
    void closeCompletion() { compOpen_ = false; }

    // ------------------------------------------------------------ state
    darksister::Window win_;
    darksister::Renderer ren_;
    darksister::FontAtlas font_;
    darksister::DrawList dl_;
    darksister::PictureCache pics_{256u << 20};
    float scale_ = 1;
    float codePx_ = 14;
    int wLog_ = 1360, hLog_ = 820;
    bool running_ = true, dirty_ = true, focused_ = true;
    std::uint64_t frames_ = 0;
    Clock::time_point caretReset_ = Clock::now(), blinkAt_ = Clock::now(), lastTick_ = Clock::now(), lastEdit_ = Clock::now(), msgUntil_{};
    bool caretOn_ = true;
    Options opt_;

    // documents
    std::vector<std::unique_ptr<Tab>> tabs_;
    int cur_ = -1;
    int untitled_ = 0;
    darksister::FileTree tree_;
    std::string root_;
    std::string mainFile_;                 // the document that is compiled (empty: the current tab's)
    darksister::ui::TabBar bar_;
    darksister::ui::CaretAnimator caret_;
    darksister::ui::Minimap mini_;
    darksister::ui::ClickCounter clicks_;
    int hoverTab_ = -1, hoverClose_ = -1;
    std::vector<std::string> labels_, bibKeys_, diskLabels_;
    Clock::time_point diskCheck_ = Clock::now();

    // geometry and chrome
    struct Layout {
        Rect title, status, side, sideHead, sideTabs, sideList, island, tabs, editor, minimap, pdf, pdfHead, pdfBody, panel, panelHead, panelBody, prompt, activity;
        Rect gapSide, gapPdf, gapPanel;       // the strips that resize the islands when dragged
        float gutterW = 0, textX = 0, textW = 0, rowH = 26, radius = 12, margin = 5;
        bool csd = false;
    } L_;
    darksister::ui::Hits hits_;
    bool sidebar_ = true, pdfShown_ = true, panelShown_ = false;
    float sideW_ = 250, pdfW_ = 0, panelH_ = 200;         // logical pixels; pdfW_ 0 = half of the free width
    int panelTab_ = 0;                                    // 0 problems, 1 log
    float treeScroll_ = 0;
    int treeHover_ = -1;
    float mx_ = 0, my_ = 0;
    enum class Drag { None, Select, Minimap, Scrollbar, GapSide, GapPdf, GapPanel, PdfPan, PdfScrollbar, Panel, TreeBar } drag_ = Drag::None;
    float dragOffX_ = 0, dragOffY_ = 0;
    float panelScroll_ = 0;
    int problemHover_ = -1;
    darksister::ui::RowSel logSel_;
    darksister::ui::LogView logView_;
    std::string tip_;
    bool autoCompile_ = false;
    std::string message_;
    bool messageError_ = false;
    int hoverBtn_ = BNone;

    // the title bar: a menu bar that the logo slides out, a toolbar that is pushed along
    struct MenuBar {
        bool shown = false;
        float anim = 0;                 // 0 hidden .. 1 fully out
        int active = -1;                // the open dropdown (index into the labels)
        float x = 0, w = 0;
        std::vector<Rect> rects;
        Clock::time_point lastUse{};
    } mbar_;
    int toolHover_ = -1;
    Clock::time_point toolHoverAt_{};
    bool toolTipShown_ = false;
    // recent projects and files, autosave
    std::vector<std::string> recentProjects_, recentFiles_;
    int projTab_ = 0;
    float recentScroll_ = 0, recentMax_ = 0;
    std::vector<std::string> recentShown_;
    bool autosave_ = true;
    int autosaveSec_ = 10;
    Clock::time_point lastAutosave_ = Clock::now();

    // spelling, search
    darksister::SpellChecker spell_;
    bool spellOn_ = true;
    std::string spellLang_;
    std::string spellWord_;
    std::vector<std::string> menuSuggestions_;
    darksister::Pos spellAt_;
    int spellLen_ = 0;
    darksister::SearchResult search_;
    std::string searchNeedle_;
    float searchScroll_ = 0;
    darksister::PdfText pdfText_;
    std::string pdfTextFor_;
    std::vector<darksister::PdfText::Hit> pdfFindHits_;
    std::vector<int> pdfFindGroup_;
    int pdfFindCur_ = -1;

    // sidebar sections, analysis
    int sideTab_ = 0;                                     // 0 files, 1 outline, 2 symbols
    float outlineScroll_ = 0, symScroll_ = 0;
    int symGroup_ = 0;
    std::vector<analysis::OutlineItem> outline_;
    std::uint64_t outlineVersion_ = 0;
    const darksister::TextDocument* outlineDoc_ = nullptr;
    std::vector<tex::Diagnostic> compileDiags_, lintDiags_;
    std::uint64_t lintVersion_ = 0;
    const darksister::TextDocument* lintDoc_ = nullptr;
    std::vector<darksister::LineEdit> dlgF_;
    int dlgFocus_ = 0;
    std::array<bool, 4> dlgChk_{};
    std::vector<std::string> dlgImages_;

    // compile and preview
    Compiler compiler_;
    bool compiling_ = false, compileSilent_ = false;
    std::string lastLog_;
    std::vector<std::string> logLines_;
    std::size_t logLinesFrom_ = std::numeric_limits<std::size_t>::max();
    long long lastMs_ = 0;
    bool lastOk_ = true;
    bool everCompiled_ = false;
    std::vector<tex::Diagnostic> diags_;
    std::string pdfPath_;
    darksister::PdfPages pages_;
    darksister::PdfView view_;
    darksister::SyncTeX sync_;
    std::vector<darksister::PdfView::Mark> marks_;
    Clock::time_point markUntil_{};
    bool pdfDrag_ = false;
    float pdfDragX_ = 0, pdfDragY_ = 0;
    std::string pdfMainTex_;

    // overlays
    darksister::ui::Menu menu_;
    int menuKind_ = 0;                       // which menu is open (BMenuFile, BMenuView, 0 = tree context)
    std::string menuTarget_;
    std::vector<std::string> mainChoices_;                 // path the tree context menu is about
    PromptKind promptKind_ = PromptKind::None;
    std::vector<darksister::ui::PromptField> prompt_;
    int promptActive_ = 0;
    bool matchCase_ = false;
    std::string promptTarget_;               // the path a Rename prompt is about
    std::string promptError_;
    DialogKind dialog_ = DialogKind::None;
    darksister::ui::DialogStyle dstyle_ = theme::dialog();
    darksister::FileDialog fileDialog_;
    enum class Chooser { None, Folder, File, SaveAs } chooser_ = Chooser::None;
    int dlgSel_ = 0;
    darksister::LineEdit dlgName_;
    std::string dlgTitle_, dlgText_;
    PendingAction pending_;
    bool compOpen_ = false;
    std::vector<Candidate> comp_;
    int compSel_ = 0;
    darksister::Pos compStart_;
    std::string compPrefix_;
    darksister::Rect compRect_;
    std::chrono::steady_clock::time_point dialogOpened_{};
    std::vector<std::string> scriptQueue_;
};

}  // namespace syrax
