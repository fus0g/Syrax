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
import darksister.git;
import darksister.projsearch;
import darksister.icons;
import darksister.image;
import darksister.input;
import darksister.lineedit;
import darksister.panels;
import darksister.pdf;
import darksister.pdfmarks;
import darksister.pictures;
import darksister.raster;
import darksister.splits;
import darksister.syntax;
import darksister.search;
import darksister.spell;
import darksister.json;
import darksister.lsp;
import darksister.synctex;
import darksister.textbuffer;
import darksister.textdocument;
import darksister.toolchain;
import darksister.update;
import darksister.util;
import darksister.vulkan;
import darksister.wayland;
import darksister.widgets;
import syrax.analysis;
import syrax.latexhelp;
import syrax.compiler;
import syrax.tex;
import syrax.theme;

export namespace syrax {

struct Options {
    std::vector<std::string> paths;   // files and folders to open
    std::string screenshot;           // draw one frame on the CPU, write it as a PNG and exit
    int shotW = 1360, shotH = 820;
    bool newWindow = false;           // --new-window: another window, which does not reopen the last project
    std::string script;               // commands played before the screenshot: "compile", "problems", "menu:file", "templates", "find", ...
};

// The whole program: argument parsing and the run loop (kept out of main.cpp, where the module-aware compiler struggles).
int run(int argc, char** argv);
// syrax --check-update / --update [--yes] (impl/updates.cpp)
int updateCli(bool install, bool yes);
void configureUpdates();
// The application icon: size*size premultiplied ARGB pixels (a peach "S" on a dark tile).
std::vector<std::uint32_t> appIconPixels(int size);

// What a click on the chrome (buttons, tabs of the panels) means. Recorded with the rectangle in Hits while drawing.
// menu item ids, and the two helpers that build items (used by every menu)
enum MenuId : int {
    MNewFile = 1, MNewWindow, MFolderInNewWindow, MNewDoc, MTemplates, MOpenFolder, MOpenFile, MSave, MSaveAs, MSaveAll, MCloseTab, MCloseAll, MCloseProject, MQuit,
    MSidebar, MPdf, MProblems, MLog, MFind, MReplace, MGoto, MZoomIn, MZoomOut, MZoomReset, MSetMain, MShortcuts, MCompile, MSync,
    MUndo, MRedo, MFindMenu, MReplaceMenu, MGotoMenu, MComment, MProjects, MAutosave, MAutosaveEvery, MAbout, MBold, MItalic, MUnderline, MEmph, MMono, MMathInline, MMathDisplay, MItemize, MEnumerate, MTable, MFigure, MSymbols, MOutline, MUpdates, MUpdatesAuto,
    MTools, MWordCount, MCheck, MZip, MClean, MSpell, MSpellLang, MFindFiles, MPdfFind, MEditor, MCut, MCopy, MPaste, MSelectAll, MAddDict, MIgnore, MGrammar, MSuggest0 = 500,   // 500-519 are spelling suggestions
    MGrammarFix0 = 520,   // 520-539 are grammar fixes
    MTreeNewFile = 600, MTreeNewFolder, MTreeRename, MTreeDelete, MTreeMain, MTreeRefresh, MTreeOpen, MTreeNewWindow,
    MPdfCopy = 700, MPdfHighlight, MPdfUnderline, MPdfStrike, MPdfEditNote, MPdfRemove, MPdfNoteHere, MPdfSource, MPdfSelectPage, MPdfUndo, MPdfGotoPage,
    MPdfFitWidth, MPdfFitPage, MPdfOpenExternal, MPdfExportItem, MPdfClear, MPdfColor0 = 720,
    MPdfJump0 = 900,
};

inline darksister::ui::MenuItem item(std::string label, int id, std::string hint = {}, bool enabled = true) { return {std::move(label), std::move(hint), id, enabled, false, false}; }
inline darksister::ui::MenuItem sep() { darksister::ui::MenuItem m; m.separator = true; return m; }

enum Btn : int {
    BNone = -1, BLogo = 1, BMenuFile, BMenuView, BCompile, BAuto, BWinMin, BWinMax, BWinClose,
    BPdfZoomIn, BPdfZoomOut, BPdfFit, BPdfSync, BPdfHide, BPdfShow, BPdfWide, BEditorHide,
    BTabProblems, BTabLog, BPanelHide, BPanelShow, BSideNewFile, BSideNewFolder, BSideRefresh, BSideHide,
    BPromptClose, BFindNext, BFindPrev, BFindCase, BReplaceOne, BReplaceAll,
    BOpenFolder, BOpenFile, BNewDoc, BTemplates, BReveal, BNewWindow, BAllProjects,
    BRefTabHelp, BRefTabSymbols, BHelpField, BOutlineHead, BMenuInsert, BMenuTools, BMenuEdit, BMenuHelp,
    BAct0 = 59100, BActFiles = BAct0, BActSearch, BActGit, BActRef, BActBuild, BActProblems, BActPdf, BActEditor,
    BPdfTool0 = 59400, BPdfColor0 = 59410, BPdfList = 59420, BPdfExport, BPdfPage,
    BToolsDl0 = 59200, BToolsPkg0 = 59260, BToolsRecheck = 59230, BToolsCopy, BToolsMute,
    BToolCompile, BToolStop, BToolSync, BToolAuto, BToolMain,
    BDlgOk, BDlgCancel, BDlgDiscard, BDlgField, BDlgF0 = 900, BDlgChk0 = 950,   // wizard fields and check boxes: + i
    BTplCard0 = 61000, BTplCat0 = 61200, BTplName = 61300, BTplDir, BTplBrowse, BTplAsFile,   // New Project
    BOutlineRow0 = 20000, BSymGroup0 = 29000, BSymbol0 = 30000, BImgRow0 = 40000, BDlgRecent0 = 70000, BDlgRecentDel0 = 70200, BDlgProjTab0 = 70400, BWelcomeRecent0 = 70600, BWelcomeRecentDel0 = 70700, BPdfFind = 59001,
    BHelpRow0 = 300000,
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

// Where the update notification is (impl/updates.cpp).
enum class UpdateStage { Off, Checking, UpToDate, Failed, Available, Downloading, Installing, Terminal, Done };
// Who has the keyboard. Exactly one place at a time: the last thing the user clicked or opened.
enum class Focus { Editor, Pdf, Prompt, Help, Search, GitMsg };
enum class PromptKind { None, Find, Replace, GotoLine, NewFile, NewFolder, Rename, PdfFind, PdfNote, PdfGoto };
enum class DialogKind { None, NewProject, Confirm, Message, Shortcuts, Table, Figure, WordCount, Projects, Tools };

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
    std::string outputName(const std::string& texFile) const;
    void startCompile(bool silent = false);
    void finishCompile(CompileResult r);
    void loadPdf(const std::string& path);
    void forwardSearch();
    void backwardSearch(float px, float py);
    void refreshLabels();
    void refreshBib();
    void rebuildDiags();
    void runLint();
    void installDesktopEntry();   // the launcher entry and icon files (the taskbar icon on GNOME)
    void rebuildOutline();
    void format(std::string_view open, std::string_view close);   // wraps the selection (or an empty pair at the cursor)
    void insertSnippet(std::string_view text);      // text at the cursor; a `{}` marks where the cursor goes
    void startSpell();
    void openEditorMenu(float x, float y);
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
    // ---- New Project (impl/projects.cpp): a gallery of templates with a picture of each
    std::vector<tex::Template> tpls_;
    std::vector<std::string> tplCats_;
    std::vector<int> tplShown_;                    // the templates of the chosen category
    int tplCat_ = 0, tplSel_ = 0, tplRow_ = 0;     // tplSel_ indexes tplShown_
    darksister::ui::CardGrid tplGrid_;
    darksister::LineEdit projDir_;
    std::string projectsDir_, tplError_;
    std::unordered_map<std::string, darksister::ImageLevels> tplPics_;
    void openNewProject();
    void dropTemplatePictures();
    void filterTemplates();
    void newProjectClick(int id, bool dbl);
    void newProjectKey(const darksister::KeyEvent& k);
    void newProjectScroll(float dy);
    void drawNewProject(const Rect& area);
    void createFromTemplate();
    void addTemplateAsFile();
    void drawTemplatePicture(const tex::Template& t, const Rect& box);
    std::string projectName(const tex::Template& t) const;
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
    float maxScrollX(const darksister::TextDocument& d);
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
    // one entry of a recent list, in the project dialog and on the welcome screen; `clickable` is false for a row cut by the list's edge
    void drawRecentRow(const Rect& row, const std::string& path, bool isProject, int id, int del, bool clickable);
    void drawFileIcon(float x, float y, const std::string& name, float alpha);
    char32_t fileGlyph(const std::string& name, bool dir) const;
    Color diagColor(tex::Severity s) const;

    // ------------------------------------------------------------ input.cpp
    void onKey(const darksister::KeyEvent& k);
    Focus keyFocus() const;             // focus_, or the editor when its owner is no longer on screen
    void setFocus(Focus f);
    void focusAt(float x, float y);     // a press moves the keyboard to what was pressed
    void pressInPrompt();
    void updateTitle();
    void onButton(darksister::Button b, bool pressed);
    void onMove(float x, float y);
    void onScroll(float dxPx, float dyPx, int stepsX, int stepsY);
    // touchpad, over the PDF: pinch zooms, and a two-finger scroll that ends moving glides on
    void onPinch(float factor, float dxPx, float dyPx);
    void onScrollStop();
    bool gliding() const { return glideX_ != 0 || glideY_ != 0; }
    void stopGlide() { glideX_ = glideY_ = 0; }
    bool glideStep(float dt);
    struct ScrollSample { Clock::time_point at; float dx, dy; };
    std::vector<ScrollSample> scrolled_;   // the last tenth of a second of finger scrolling over the PDF
    float glideX_ = 0, glideY_ = 0;        // pixels per second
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
    std::string lastRoot_;                                // the project to reopen next time (kept when a file is opened on its own)
    std::vector<std::string> sessionTabs_;                // the files that were open, restored with the project
    int sessionCur_ = 0;
    std::string mainFile_;                 // the document that is compiled (empty: the current tab's)
    darksister::ui::TabBar bar_;
    darksister::ui::CaretAnimator caret_;
    darksister::ui::Minimap mini_;
    darksister::ui::ClickCounter clicks_;
    bool pdfKeepSel_ = false;   // a selection made by clicking (twice, three times, shift) survives the release
    int hoverTab_ = -1, hoverClose_ = -1;
    std::vector<std::string> labels_, bibKeys_, diskLabels_;
    Clock::time_point diskCheck_ = Clock::now();

    // geometry and chrome
    struct Layout {
        Rect title, status, side, sideHead, sideTabs, sideList, island, tabs, tabsEnd, editor, minimap, pdf, pdfHead, pdfBody, panel, panelHead, panelBody, prompt, pdfTools, activity, outline, outlineHead, outlineList, outlineSplit;
        Rect gapSide, gapPdf, gapPanel;       // the strips that resize the islands when dragged
        float gutterW = 0, textX = 0, textW = 0, rowH = 26, radius = 12, margin = 5;
        bool csd = false;
    } L_;
    darksister::ui::Hits hits_;
    bool sidebar_ = true, pdfShown_ = true, panelShown_ = false;
    bool editorShown_ = true;   // false: the PDF has the editor's room too. Never saved: a window starts with its source
    void showEditor();
    void toggleEditor();
    float sideW_ = 250, pdfW_ = 0, panelH_ = 200;         // logical pixels; pdfW_ 0 = half of the free width
    int panelTab_ = 0;                                    // 0 problems, 1 log
    float treeScroll_ = 0;
    int treeHover_ = -1;
    float mx_ = 0, my_ = 0;
    enum class Drag { None, Bar, OutlineSplit, Select, Minimap, Scrollbar, GapSide, GapPdf, GapPanel, PdfPan, PdfScrollbar, Panel, TreeBar, PdfSelect, PdfBox } drag_ = Drag::None;
    float dragOffX_ = 0, dragOffY_ = 0;
    float panelScroll_ = 0;
    int problemHover_ = -1;
    darksister::ui::RowSel logSel_;
    darksister::ui::LogView logView_;
    std::string tip_;
    bool autoCompile_ = false;
    bool compileOnSave_ = false;      // a file was saved while Auto compile is on: compile as soon as the engine is free
    bool inCompileSave_ = false;      // the saves that startCompile makes do not ask for another compile
    void savedForCompile(const std::string& path) { if (autoCompile_ && !inCompileSave_ && (path.ends_with(".tex") || path.ends_with(".bib") || path.ends_with(".sty") || path.ends_with(".cls"))) compileOnSave_ = true; }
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
    std::vector<std::string> welcomeShown_;   // the welcome screen's rows, as last drawn
    bool autosave_ = true;
    int autosaveSec_ = 10;
    Clock::time_point lastAutosave_ = Clock::now();

    // spelling, search
    darksister::SpellChecker spell_;
    bool spellWait_ = false;          // a line was drawn before hunspell had answered for it
    std::uint64_t spellGen_ = 0;
    bool spellOn_ = true;
    std::string spellLang_;
    std::string spellWord_;
    std::vector<std::string> menuSuggestions_;
    darksister::Pos spellAt_;
    int spellLen_ = 0;
    darksister::PdfText pdfText_;
    std::string pdfTextFor_;
    std::vector<darksister::PdfText::Hit> pdfFindHits_;
    std::vector<int> pdfFindGroup_;
    int pdfFindCur_ = -1;

    // ---- grammar (impl/grammar.cpp): LanguageTool through ltex-ls-plus, on this computer
    struct GrammarMark { int line = 0, col = 0, end = 0; std::string text; darksister::lsp::Diagnostic found; };   // text: the line as checked
    struct GrammarDoc { int version = 0; std::uint64_t sent = 0; bool waiting = false; std::string text; std::vector<GrammarMark> marks; };
    darksister::lsp::Client grammar_;
    std::unordered_map<std::string, GrammarDoc> grammarDocs_;
    std::vector<std::string> grammarLearnt_;
    std::vector<darksister::lsp::Action> grammarFixes_;
    std::string grammarFixesFor_;
    bool grammarOn_ = true, grammarFailed_ = false, grammarFixesReady_ = false;
    Clock::time_point grammarLookAgain_{};
    std::string grammarProgram() const;
    std::string configDir() const;
    void grammarTick(Clock::time_point now);
    void grammarStop();
    void grammarToggle();
    bool grammarBusy() const;
    void grammarLoadLearnt();
    darksister::json::Value grammarSettings() const;
    void grammarFound(const std::string& path, std::vector<darksister::lsp::Diagnostic> found);
    const GrammarMark* grammarAt(const darksister::TextDocument& d) const;
    const std::vector<GrammarMark>* grammarMarks(const darksister::TextDocument& d) const;
    void grammarMenu(float x, float y);
    void grammarApply(std::size_t i);

    // ---- working in the PDF (impl/pdftools.cpp)
    enum class PdfTool { Pointer, Highlight, Underline, Strike, Box, Note };
    PdfTool pdfTool_ = PdfTool::Pointer;
    darksister::PdfMarks ann_;
    std::string annFile_;
    std::uint64_t pdfTextGen_ = 0;
    int pdfColor_ = 0, selA_ = -1, selB_ = -1, selMark_ = 0, noteEdit_ = 0;
    bool pdfDragged_ = false;
    float pdfPressX_ = 0, pdfPressY_ = 0, pdfMenuX_ = 0, pdfMenuY_ = 0;
    darksister::PdfText::Hit pdfBox_{}, noteAt_{}, pdfMenuAt_{};
    std::vector<int> pdfListIds_;
    void pdfDocumentLoaded(const std::string& path);
    void pdfSaveMarks();
    darksister::PdfView::PagePoint pdfPoint(float x, float y, int onlyPage) const;
    int pdfWordUnder(float x, float y) const;
    void pdfPress();
    void pdfDragMove(float x, float y);
    void pdfRelease();
    void pdfMarkSelection(PdfTool tool);
    void pdfCopy();
    bool pdfKey(const darksister::KeyEvent& k);
    void pdfToolClick(int id);
    void openPdfMenu(float x, float y);
    void openPdfList(const darksister::Rect& anchor);
    void pdfMenuCommand(int id);
    void pdfNoteEntered(const std::string& text);
    void pdfDrawToolbar();
    void pdfDrawMarks();
    void pdfExport();

    // sidebar sections, analysis
    int refTab_ = 0;                                      // the Reference view: 0 LaTeX help, 1 symbols
    // Scrollbars of the lists, registered while drawing so that they can be grabbed (thumb: drag; track: jump).
    struct ScrollReg { float x, w, y, h, extent, max, minH; float* scroll; bool horizontal; };
    std::vector<ScrollReg> bars_;
    int barIdx_ = -1;
    float barGrab_ = 0;
    void regBar(float x, float w, float y, float h, float extent, float max, float* scroll, float minH) { if (max > 0) bars_.push_back({x, w, y, h, extent, max, minH, scroll, false}); }
    // A horizontal one: the track starts at (x, y), is `len` long and `thick` high.
    void regBarH(float y, float thick, float x, float len, float extent, float max, float* scroll, float minH) { if (max > 0) bars_.push_back({x, len, y, thick, extent, max, minH, scroll, true}); }
    bool pressBar();
    void dragBar(float y);
    bool outlineOpen_ = true;                             // the outline under the file tree
    float outlinePct_ = 40;                               // its share of the sidebar height
    darksister::LineEdit helpQuery_;
    float helpScroll_ = 0, helpMax_ = 0;
    std::vector<int> helpResults_;
    std::string helpFor_ = "\x01";
    void drawHelp();
    bool helpKey(const darksister::KeyEvent& k);
    void insertHelp(int entry);
    int sideView_ = 0;                                    // the right-hand island: 0 files (with outline, symbols), 1 search, 2 git

    // ---- background work: a job runs on a worker thread and returns what to apply on the main thread
    std::vector<std::future<std::function<void()>>> jobs_;
    void spawn(std::function<std::function<void()>()> work) {
        // A detached thread (not std::async, whose future blocks on destruction): closing the window never waits for a slow git call.
        std::packaged_task<std::function<void()>()> task(std::move(work));
        jobs_.push_back(task.get_future());
        std::thread(std::move(task)).detach();
    }
    void pollJobs();

    // ---- tools: what Syrax needs (the TeX engine, poppler, ...), checked at start-up, downloadable into the user's data folder
    struct ToolDownload { std::string id; std::shared_ptr<darksister::toolchain::Progress> progress; };
    std::vector<darksister::toolchain::Status> tools_;
    darksister::toolchain::Distro distro_;
    std::string toolsCmd_, toolDlError_;
    bool toolsChecking_ = false, toolReminders_ = true;
    std::optional<ToolDownload> toolDl_;
    void toolsCheck(bool atStart);
    void toolsDownload(const std::string& id);
    void toolsInstallPackages(const std::string& id);

    // ---- update notification (impl/updates.cpp): a chip in the status bar, a toast once per version, a panel with the details
    struct UpdateJob { darksister::toolchain::Progress prog; std::atomic<int> step{0}; std::atomic<bool> cancel{false}; };   // shared with the worker
    struct UpdateUi {
        UpdateStage stage = UpdateStage::Off;
        darksister::update::Install inst;
        darksister::update::Release rel;
        std::string current, latest, format, distro, asset, page, command, error, log;
        std::vector<std::string> notes;
        float progress = 0;
        int step = 0;
        bool demo = false, live = false, user = false, checking = false, haveRel = false, manual = false, root = false, startAfterCheck = false;
        bool toastOpen = false, toastDone = false, panelOpen = false, hoverToast = false;
        Clock::time_point checkAt{}, appearAfter{}, toastAt{}, toastDeadline{}, panelAt{}, stageAt{};
        std::shared_ptr<UpdateJob> job;
        Rect chip, toast, toastUpdate, toastLater, toastMore, toastClose;
        Rect panel, panelUpdate, panelSkip, panelClose, panelRestart, panelLater;
    };
    UpdateUi upd_;
    bool checkUpdates_ = true, updNotice_ = false, restartAfterQuit_ = false;
    std::string upSkipped_, updLatest_, updToasted_, restartProgram_;
    Clock::time_point lastKeyAt_{};
    void updateInit();
    void updateDemoInit();
    void updateCheck(bool user);
    void updateChecked(const darksister::update::Check& c);
    void updateApplied(const darksister::update::Applied& a);
    void updateFailed(const std::string& why);
    void updateSkip();
    void updateStart();
    void updateCancel();
    void updateRestart();
    void updateTick(Clock::time_point now);
    float updateAnim(Clock::time_point since, float seconds) const;
    float drawUpdateChip(const Rect& status);   // returns the width it takes at the right end of the status bar
    void drawUpdateToast();
    void drawUpdatePanel();
    void updateCard(const Rect& r);
    void updatePill(const Rect& r, std::string_view label, bool primary, char32_t icon = 0);
    void updateLink(const Rect& r, std::string_view label, bool right);
    float updText(float x, float y, float h, std::string_view text, darksister::Color c, float maxX = 1e9f);
    void updTextR(float right, float y, float h, std::string_view text, darksister::Color c);
    void updTextC(float cx, float y, float h, std::string_view text, darksister::Color c);
    bool updatePress(darksister::Button b);
    bool updateKey(const darksister::KeyEvent& k);
    bool updateHot(float x, float y) const;   // the pointer is on the update UI
    void restartIfAsked();
    void drawToolsDialog(const Rect& area);
    void toolsClick(int id);
    static void configureTools();

    // ---- helpers for the sidebar views
    float uiLabel(float x, float y, float h, std::string_view t, Color c, float maxX = std::numeric_limits<float>::infinity());
    void uiLabelC(float cx, float y, float h, std::string_view t, Color c);
    void fieldPress(darksister::LineEdit& t, float textX);
    void drawField(const Rect& r, darksister::LineEdit& t, bool focused, std::string_view placeholder, float rightPad);

    // ---- search (the sidebar's Search view): project-wide find and replace
    struct SRow { int file, match; };
    struct SHit { Rect r; int kind; };
    darksister::LineEdit sQuery_, sReplace_, sInclude_, sExclude_;
    int sField_ = 0;                                      // the field that has the keyboard when focus_ is Search: 0 query, 1 replace, 2 include, 3 exclude
    bool sCase_ = false, sWord_ = false, sRegex_ = false, sFilters_ = false;
    std::vector<darksister::projsearch::FileResult> sRes_;
    std::vector<SRow> sRows_;
    std::vector<SHit> sHits_;
    bool sRowsDirty_ = true, sBusy_ = false, sSearched_ = false, sPending_ = false, sTrunc_ = false;
    int sTotal_ = 0;
    std::string sError_;
    float sScroll_ = 0, sMax_ = 0, sResultsTop_ = 0;
    std::shared_ptr<std::atomic<int>> sGen_ = std::make_shared<std::atomic<int>>(0);
    Clock::time_point sRunAt_{}, sReplaceArmAt_{};
    darksister::projsearch::Options searchOptions() const;
    void openSearch(bool replace);
    void scheduleSearch() { sPending_ = true; sRunAt_ = Clock::now() + std::chrono::milliseconds(220); dirty_ = true; }
    void startSearch();
    void rebuildSearchRows();
    void recountSearch();
    void searchOpenMatch(int fi, int mi);
    void searchReplace(int fi, int mi);
    void searchDismiss(int fi, int mi);
    bool searchKey(const darksister::KeyEvent& k);
    void searchClick();
    void drawSearchView();

    // ---- git (the sidebar's Git view): changes, history, branches; the editor gutter shows changed lines
    struct GitDoc {
        bool headAsked = false, headKnown = false;
        std::optional<std::string> head;
        std::uint64_t hunksVersion = ~0ull;
        std::vector<darksister::git::Hunk> hunks;
        std::vector<std::uint8_t> kinds;                  // per line: 0 none, 1 added, 2 modified
        std::vector<int> deletedAt;
    };
    std::unordered_map<const darksister::TextDocument*, GitDoc> gitDocs_;
    std::optional<std::filesystem::path> gitRoot_;
    std::string gitBranch_, gitHead_, gitUpstream_;
    int gitAhead_ = 0, gitBehind_ = 0;
    std::vector<darksister::git::Entry> gitEntries_;
    std::unordered_map<std::string, darksister::git::Entry> gitFiles_;   // absolute path -> status
    std::unordered_set<std::string> gitDirs_;
    bool gitStatusBusy_ = false, gitDetecting_ = false;
    Clock::time_point gitNextPoll_{};
    struct GitHit { Rect r; int kind = 0, sec = 0, idx = 0; };
    std::vector<GitHit> gitHits_;
    darksister::LineEdit gitMsg_;
    float gitScroll_ = 0, gitMax_ = 0;
    std::string gitDiscardArm_;
    Clock::time_point gitDiscardAt_{};
    int gitSub_ = 0;                                      // 0 changes, 1 history, 2 branches
    std::vector<darksister::git::LogEntry> gitLog_;
    std::vector<darksister::git::Branch> gitBranches_;
    bool gitLogLoaded_ = false, gitLogBusy_ = false, gitBranchesLoaded_ = false, gitBranchesBusy_ = false;
    struct GraphRow { int lane = 0; bool hasTop = false; std::vector<int> through, converge, parentLanes; };
    std::vector<GraphRow> gitGraph_;
    int gitGraphWidth_ = 1;
    std::string gitExpanded_;
    struct GitDetail { std::vector<std::string> card; std::vector<darksister::git::FileChange> files; bool ready = false; };
    std::unordered_map<std::string, GitDetail> gitDetails_;
    void gitInvalidateLists() { gitLogLoaded_ = false; gitBranchesLoaded_ = false; gitDetails_.clear(); }
    static Color gitLetterColor(char ch) {
        return (ch == 'U' || ch == 'A') ? Color::rgb(0x73c990) : (ch == 'D' || ch == '!') ? Color::rgb(0xe06c75) : ch == 'R' ? Color::rgb(0x61afef) : Color::rgb(0xe5c07b);
    }
    static Color laneColor(int lane) {
        static constexpr std::array<std::uint32_t, 7> pal = {0xe5484d, 0x5b9bff, 0x73c990, 0xe5c07b, 0xc586c0, 0x4ec9b0, 0xf0a04b};
        return Color::rgb(pal[static_cast<std::size_t>(lane) % pal.size()]);
    }
    void gitDetect();
    void gitReset();
    std::string gitRel(const std::string& absPath) const;
    void gitRefresh();
    void gitUpdateDoc(darksister::TextDocument& d);
    void gitTick(Clock::time_point now);
    void gitAction(std::function<darksister::git::Result(const std::filesystem::path&)> fn, std::string okMsg = {});
    void gitCommit();
    bool gitMsgKey(const darksister::KeyEvent& k);
    void gitOpenEntry(const darksister::git::Entry& e);
    void gitClick();
    void gitEnsureLoaded();
    void gitToggleCommit(const std::string& hash);
    void buildGraph();
    void gLine(float x0, float y0, float x1, float y1, Color c, float w);
    void drawGitView();
    void drawGitChanges(const Rect& body);
    void drawGitHeader(const Rect& body, float headH, float buttonsY);
    void drawGitHistory(const Rect& body);
    void drawGitBranches(const Rect& body);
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
    Focus focus_ = Focus::Editor;
    std::vector<std::pair<Rect, int>> promptBoxes_;       // the fields of the prompt bar as last drawn
    std::string title_ = "Syrax";                         // the window title as last set
    float codeWidth_ = 0;                                 // the widest line of the current document, cached by version
    const darksister::TextDocument* widthDoc_ = nullptr;
    std::uint64_t widthVersion_ = 0;
    std::string widthPath_;
    PromptKind promptKind_ = PromptKind::None;
    std::vector<darksister::ui::PromptField> prompt_;
    int promptActive_ = 0;
    bool matchCase_ = false;
    std::string promptTarget_;               // the path a Rename prompt is about
    std::string promptError_;
    DialogKind dialog_ = DialogKind::None;
    darksister::ui::DialogStyle dstyle_ = theme::dialog();
    darksister::FileDialog fileDialog_;
    enum class Chooser { None, Folder, File, SaveAs, ProjectDir, FolderNewWindow } chooser_ = Chooser::None;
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
    std::unordered_set<std::string> forgotten_;          // recents removed here: another window's list does not bring them back
    void openNewWindow(const std::string& folder = {});   // another Syrax process
};

}  // namespace syrax
