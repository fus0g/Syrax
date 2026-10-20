#include "MainWindow.h"
#include "dialogs/TemplatesDialog.h"
#include <QFileDialog>
#include <QStandardPaths>
#include <QDir>
#include <QFile>
#include <QTextStream>
#include <QIcon>
#include <QInputDialog>
#include <QVBoxLayout>
#include <QStyle>
#include <QDesktopServices>
#include <QUrl>
#include <QShortcut>

#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <windowsx.h>
#endif

MainWindow::MainWindow(const QString& initialPath, QWidget* parent)
    : QMainWindow(parent)
    , m_compiler(new TectonicProcess(this))
{
    setupUi();

    m_typingDebounceTimer.setSingleShot(true);
    m_typingDebounceTimer.setInterval(350);
    connect(&m_typingDebounceTimer, &QTimer::timeout, this, &MainWindow::onAutoCompileTimeout);

    // Multi-Tab Editor signals
    connect(m_editorPane, &EditorPane::textChanged, this, &MainWindow::onTextChanged);
    connect(m_editorPane, &EditorPane::compileRequested, this, &MainWindow::onCompileRequested);
    connect(m_editorPane, &EditorPane::saveRequested, this, &MainWindow::onSaveRequested);
    connect(m_editorPane, &EditorPane::syncForwardRequested, this, &MainWindow::onSyncForward);
    connect(m_editorPane, &EditorPane::syncBackwardRequested, this, &MainWindow::onSyncBackward);
    connect(m_editorPane, &EditorPane::cursorInfoChanged, m_statusBar, &BottomStatusBar::setCursorInfo);
    connect(m_editorPane, &EditorPane::currentFileChanged, this, &MainWindow::onCurrentTabFileChanged);
    connect(m_editorPane, &EditorPane::newFileRequested, this, &MainWindow::onNewFile);

    connect(m_editorPane, &EditorPane::insertLatexSnippet, this, [this](const QString& snippet) {
        if (!m_lastTexFilePath.isEmpty() && (m_editorPane->isImage() || m_editorPane->isPdf())) {
            openFile(m_lastTexFilePath);
        } else {
            m_editorPane->showEditor();
        }
        if (m_editorPane->editor()) {
            m_editorPane->editor()->insertPlainText(snippet);
            m_editorPane->editor()->setFocus();
        }
    });

    // Compiler signals
    connect(m_compiler, &TectonicProcess::compilationStarted, this, &MainWindow::onCompilationStarted);
    connect(m_compiler, &TectonicProcess::compilationFinished, this, &MainWindow::onCompilationFinished);

    // Preview Sync & Compile
    connect(m_pdfPreview, &PdfPreviewWidget::syncBackwardRequested, this, &MainWindow::onSyncBackward);
    connect(m_pdfPreview, &PdfPreviewWidget::refreshRequested, this, &MainWindow::onCompileRequested);

    // Diagnostics navigation
    connect(m_diagnostics, &DiagnosticsDrawer::jumpToLine, this, [this](int line) {
        if (m_editorPane->editor()) {
            m_editorPane->editor()->gotoLine(line);
            m_editorPane->editor()->setFocus();
        }
    });

    if (!initialPath.isEmpty()) {
        QFileInfo fi(initialPath);
        if (fi.isDir()) {
            openProjectDirectory(fi.absoluteFilePath());
        } else if (fi.isFile()) {
            openProjectDirectory(fi.absolutePath(), fi.absoluteFilePath());
        } else {
            setupDefaultProject();
        }
    } else {
        setupDefaultProject();
    }
}

MainWindow::~MainWindow() = default;

void MainWindow::setupUi() {
    setWindowFlags(Qt::Window | Qt::FramelessWindowHint | Qt::WindowMinMaxButtonsHint);
    setWindowTitle(QStringLiteral("Syrax"));
    setWindowIcon(QIcon(QStringLiteral(":/icons/sparkle.svg")));
    resize(1440, 900);
    setMinimumSize(320, 240);

    // Root container holding the top bar, dock workspace, and status bar
    auto* rootWidget = new QWidget(this);
    rootWidget->setObjectName(QStringLiteral("rootWidget"));
    auto* rootLayout = new QVBoxLayout(rootWidget);
    rootLayout->setContentsMargins(0, 0, 0, 0);
    rootLayout->setSpacing(0);

    // 1. Unified Top Title Bar
    m_toolbar = new TopToolbar(rootWidget);
    rootLayout->addWidget(m_toolbar);

    // File Menu Connections
    connect(m_toolbar, &TopToolbar::newFileClicked, this, &MainWindow::onNewFile);
    connect(m_toolbar, &TopToolbar::newBibFileClicked, this, &MainWindow::onNewBibFile);
    connect(m_toolbar, &TopToolbar::newProjectClicked, this, &MainWindow::onNewProject);
    connect(m_toolbar, &TopToolbar::openFolderClicked, this, &MainWindow::onOpenFolder);
    connect(m_toolbar, &TopToolbar::openFileClicked, this, &MainWindow::onOpenFile);
    connect(m_toolbar, &TopToolbar::saveClicked, this, &MainWindow::onSaveRequested);
    connect(m_toolbar, &TopToolbar::saveAllClicked, this, &MainWindow::onSaveAll);
    connect(m_toolbar, &TopToolbar::templatesClicked, this, &MainWindow::onOpenTemplates);
    connect(m_toolbar, &TopToolbar::compileClicked, this, &MainWindow::onCompileRequested);
    connect(m_toolbar, &TopToolbar::revealExplorerClicked, this, &MainWindow::onRevealInExplorer);
    connect(m_toolbar, &TopToolbar::closeProjectClicked, this, &MainWindow::onCloseProject);

    // View Menu Connections
    connect(m_toolbar, &TopToolbar::toggleExplorerClicked, this, &MainWindow::toggleExplorer);
    connect(m_toolbar, &TopToolbar::togglePreviewClicked, this, &MainWindow::togglePreview);
    connect(m_toolbar, &TopToolbar::toggleDiagnosticsClicked, this, &MainWindow::toggleDiagnostics);
    connect(m_toolbar, &TopToolbar::resetLayoutClicked, this, &MainWindow::resetLayout);
    connect(m_toolbar, &TopToolbar::closeTabClicked, this, [this]() { m_editorPane->closeCurrentTab(); });
    connect(m_toolbar, &TopToolbar::closeAllTabsClicked, this, [this]() { m_editorPane->closeAllTabs(); });
    connect(m_toolbar, &TopToolbar::nextTabClicked, this, [this]() { m_editorPane->nextTab(); });
    connect(m_toolbar, &TopToolbar::prevTabClicked, this, [this]() { m_editorPane->prevTab(); });

    // Attach all toolbar menu actions directly to MainWindow so their shortcuts trigger application-wide
    m_toolbar->attachActionsToWindow(this);

    // Window Buttons
    connect(m_toolbar, &TopToolbar::minimizeClicked, this, &MainWindow::showMinimized);
    connect(m_toolbar, &TopToolbar::maximizeClicked, this, [this]() {
        if (isMaximized()) {
            showNormal();
        } else {
            showMaximized();
        }
    });
    connect(m_toolbar, &TopToolbar::closeClicked, this, &MainWindow::close);

    // 2. Main Workspace Splitters (Left: Explorer, Center: Editor tabs, Right: PDF Preview)
    auto* workspaceContainer = new QWidget(rootWidget);
    workspaceContainer->setObjectName(QStringLiteral("workspaceContainer"));
    auto* wsLayout = new QVBoxLayout(workspaceContainer);
    wsLayout->setContentsMargins(8, 8, 8, 0);
    wsLayout->setSpacing(0);

    m_verticalSplitter = new QSplitter(Qt::Vertical, workspaceContainer);
    m_verticalSplitter->setChildrenCollapsible(true);
    m_verticalSplitter->setHandleWidth(8);
    m_verticalSplitter->setObjectName(QStringLiteral("verticalSplitter"));

    m_mainSplitter = new QSplitter(Qt::Horizontal, m_verticalSplitter);
    m_mainSplitter->setChildrenCollapsible(true);
    m_mainSplitter->setHandleWidth(8);
    m_mainSplitter->setObjectName(QStringLiteral("mainSplitter"));

    // A. Project File Tree
    m_projectTree = new ProjectTreeWidget(m_mainSplitter);
    m_projectTree->setMinimumWidth(0);
    connect(m_projectTree, &ProjectTreeWidget::fileSelected, this, &MainWindow::onFileSelected);
    connect(m_projectTree, &ProjectTreeWidget::fileCreated, this, &MainWindow::onFileCreated);
    m_mainSplitter->addWidget(m_projectTree);

    // B. Central Multi-Tab Editor Workspace
    m_editorPane = new EditorPane(m_mainSplitter);
    m_editorPane->setMinimumWidth(0);
    connect(m_editorPane, &EditorPane::insertLatexSnippet, this, [this](const QString& snippet) {
        if (m_editorPane->editor()) {
            m_editorPane->editor()->insertPlainText(snippet);
            m_editorPane->editor()->setFocus();
        }
    });
    connect(m_editorPane, &EditorPane::currentFileChanged, this, &MainWindow::onCurrentTabFileChanged);
    connect(m_editorPane, &EditorPane::cursorInfoChanged, this, [this](int line, int col) {
        m_statusBar->setCursorInfo(line, col);
    });
    connect(m_editorPane, &EditorPane::compileRequested, this, &MainWindow::onCompileRequested);
    connect(m_editorPane, &EditorPane::saveRequested, this, &MainWindow::onSaveRequested);
    connect(m_editorPane, &EditorPane::syncForwardRequested, this, &MainWindow::onSyncForward);
    connect(m_editorPane, &EditorPane::syncBackwardRequested, this, &MainWindow::onSyncBackward);
    connect(m_editorPane, &EditorPane::newFileRequested, this, &MainWindow::onNewFile);
    m_mainSplitter->addWidget(m_editorPane);

    // C. Live Rendered PDF Preview
    m_pdfPreview = new PdfPreviewWidget(m_mainSplitter);
    m_pdfPreview->setMinimumWidth(0);
    connect(m_pdfPreview, &PdfPreviewWidget::syncBackwardRequested, this, &MainWindow::onSyncBackward);
    connect(m_pdfPreview, &PdfPreviewWidget::detachRequested, this, &MainWindow::togglePdfDetach);
    m_mainSplitter->addWidget(m_pdfPreview);

    // D. Detached PDF Placeholder (Visible when PDF preview is popped out)
    m_detachedPlaceholder = new QWidget(m_mainSplitter);
    m_detachedPlaceholder->setObjectName(QStringLiteral("detachedPlaceholder"));
    auto* detachedLayout = new QVBoxLayout(m_detachedPlaceholder);
    detachedLayout->setContentsMargins(20, 20, 20, 20);
    detachedLayout->setSpacing(12);
    detachedLayout->addStretch();
    auto* lblDetachedIcon = new QLabel(m_detachedPlaceholder);
    lblDetachedIcon->setPixmap(QIcon(QStringLiteral(":/icons/file-pdf.svg")).pixmap(36, 36));
    lblDetachedIcon->setAlignment(Qt::AlignCenter);
    detachedLayout->addWidget(lblDetachedIcon);
    auto* lblDetachedText = new QLabel(QStringLiteral("PDF Preview Detached\n(Open in Floating Window)"), m_detachedPlaceholder);
    lblDetachedText->setAlignment(Qt::AlignCenter);
    lblDetachedText->setStyleSheet(QStringLiteral("color: #8B949E; font-size: 13px;"));
    detachedLayout->addWidget(lblDetachedText);
    auto* btnDockBack = new QPushButton(QStringLiteral("Dock Back"), m_detachedPlaceholder);
    btnDockBack->setFixedSize(100, 28);
    btnDockBack->setStyleSheet(QStringLiteral("QPushButton { background-color: #FFC799; color: #0d0d0f; font-weight: 600; border: 1px solid #FFC799; border-radius: 2px; } "
                                             "QPushButton:hover { background-color: #FFD4AD; }"));
    connect(btnDockBack, &QPushButton::clicked, this, &MainWindow::dockPdfPreview);
    detachedLayout->addWidget(btnDockBack, 0, Qt::AlignCenter);
    detachedLayout->addStretch();
    m_detachedPlaceholder->hide();
    m_mainSplitter->addWidget(m_detachedPlaceholder);

    // Proportions: 220px Sidebar, 45% Editor, 55% PDF
    m_mainSplitter->setCollapsible(0, true);
    m_mainSplitter->setCollapsible(1, false);
    m_mainSplitter->setCollapsible(2, true);
    m_mainSplitter->setStretchFactor(0, 0);
    m_mainSplitter->setStretchFactor(1, 1);
    m_mainSplitter->setStretchFactor(2, 1);
    m_mainSplitter->setSizes({220, 600, 620});

    m_verticalSplitter->addWidget(m_mainSplitter);

    // E. Diagnostics Drawer
    m_diagnostics = new DiagnosticsDrawer(m_verticalSplitter);
    m_diagnostics->setMinimumHeight(0);
    connect(m_diagnostics, &DiagnosticsDrawer::jumpToLine, this, [this](int line) {
        if (m_editorPane->editor()) {
            m_editorPane->editor()->gotoLine(line);
            m_editorPane->editor()->setFocus();
        }
    });
    m_verticalSplitter->addWidget(m_diagnostics);
    m_diagnostics->hide(); // HIDDEN BY DEFAULT!

    m_verticalSplitter->setStretchFactor(0, 1);
    m_verticalSplitter->setStretchFactor(1, 0);

    wsLayout->addWidget(m_verticalSplitter);
    rootLayout->addWidget(workspaceContainer, 1);

    // 3. Floating Bottom Status Bar (VS Code Island style capsule)
    auto* statusContainer = new QWidget(rootWidget);
    statusContainer->setObjectName(QStringLiteral("statusContainer"));
    auto* statusLayout = new QVBoxLayout(statusContainer);
    statusLayout->setContentsMargins(8, 8, 8, 8);
    statusLayout->setSpacing(0);

    m_statusBar = new BottomStatusBar(statusContainer);
    statusLayout->addWidget(m_statusBar);
    rootLayout->addWidget(statusContainer);

    connect(m_statusBar, &BottomStatusBar::diagnosticsClicked, this, &MainWindow::toggleDiagnostics);

    connect(m_statusBar, &BottomStatusBar::syncClicked, this, [this]() {
        if (m_editorPane->editor()) {
            onSyncForward(m_editorPane->editor()->currentLineNumber());
        }
    });

    auto openGotoLineDialog = [this]() {
        int curLine = m_editorPane->editor() ? m_editorPane->editor()->currentLineNumber() : 1;
        bool ok = false;
        int line = QInputDialog::getInt(this, QStringLiteral("Go to Line"),
                                       QStringLiteral("Line number:"),
                                       curLine,
                                       1, 100000, 1, &ok);
        if (ok && m_editorPane->editor()) {
            m_editorPane->editor()->gotoLine(line);
        }
    };
    connect(m_toolbar, &TopToolbar::gotoLineClicked, this, openGotoLineDialog);
    connect(m_statusBar, &BottomStatusBar::gotoLineClicked, this, openGotoLineDialog);

    // 4. Application-wide Tab Switching & SyncTeX Shortcuts
    auto* scNextTab = new QShortcut(QKeySequence(Qt::CTRL | Qt::Key_Tab), this);
    scNextTab->setContext(Qt::ApplicationShortcut);
    connect(scNextTab, &QShortcut::activated, this, [this]() { m_editorPane->nextTab(); });

    auto* scPrevTab = new QShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_Tab), this);
    scPrevTab->setContext(Qt::ApplicationShortcut);
    connect(scPrevTab, &QShortcut::activated, this, [this]() { m_editorPane->prevTab(); });

    auto* scNextTabPg = new QShortcut(QKeySequence(Qt::CTRL | Qt::Key_PageDown), this);
    scNextTabPg->setContext(Qt::ApplicationShortcut);
    connect(scNextTabPg, &QShortcut::activated, this, [this]() { m_editorPane->nextTab(); });

    auto* scPrevTabPg = new QShortcut(QKeySequence(Qt::CTRL | Qt::Key_PageUp), this);
    scPrevTabPg->setContext(Qt::ApplicationShortcut);
    connect(scPrevTabPg, &QShortcut::activated, this, [this]() { m_editorPane->prevTab(); });

    auto* scSyncForward = new QShortcut(QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_J), this);
    scSyncForward->setContext(Qt::ApplicationShortcut);
    connect(scSyncForward, &QShortcut::activated, this, [this]() {
        if (m_editorPane->editor()) {
            onSyncForward(m_editorPane->editor()->currentLineNumber());
        }
    });

    setCentralWidget(rootWidget);
}

void MainWindow::setupDefaultProject() {
    QString appData = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QString sampleDir = appData + QStringLiteral("/SampleProject");
    QDir().mkpath(sampleDir);

    QString mainTex = sampleDir + QStringLiteral("/main.tex");
    QString bibFile = sampleDir + QStringLiteral("/references.bib");

    if (!QFile::exists(mainTex)) {
        QFile file(mainTex);
        if (file.open(QIODevice::WriteOnly | QIODevice::Text)) {
            QTextStream out(&file);
            out << "\\documentclass[11pt,a4paper]{article}\n"
                << "\\usepackage[utf8]{inputenc}\n"
                << "\\usepackage{amsmath,amssymb,amsfonts}\n"
                << "\\usepackage{graphicx}\n"
                << "\\usepackage{xcolor}\n"
                << "\\usepackage{hyperref}\n"
                << "\\usepackage{booktabs}\n\n"
                << "\\hypersetup{\n"
                << "    colorlinks=true,\n"
                << "    linkcolor=teal,\n"
                << "    urlcolor=blue,\n"
                << "    citecolor=teal\n"
                << "}\n\n"
                << "\\title{\\textbf{Syrax: High-Performance Offline \\LaTeX\\ Studio}}\n"
                << "\\author{\\textbf{Prabh} \\\\ \\small Powered by C++20, Qt6 and Native Tectonic Engine}\n"
                << "\\date{\\today}\n\n"
                << "\\begin{document}\n"
                << "\\maketitle\n\n"
                << "\\begin{abstract}\n"
                << "Syrax is a blazingly fast, 100\\% offline desktop \\LaTeX\\ environment built natively in C++ and Qt6.\n"
                << "\\end{abstract}\n\n"
                << "\\section{Introduction}\n"
                << "Experience instantaneous typesetting with sub-second compilation on Intel 12th Gen processors.\n\n"
                << "\\section{Mathematical Formulation}\n"
                << "\\begin{equation}\n"
                << "\\label{eq:einstein}\n"
                << "E = mc^2 + \\int_0^\\infty e^{-x} dx\n"
                << "\\end{equation}\n"
                << "Cross-referencing equation~\\eqref{eq:einstein} is automated and instantaneous.\n\n"
                << "\\end{document}\n";
        }
    }

    if (!QFile::exists(bibFile)) {
        QFile file(bibFile);
        if (file.open(QIODevice::WriteOnly | QIODevice::Text)) {
            QTextStream out(&file);
            out << "@article{knuth1984,\n"
                << "  author = {Donald E. Knuth},\n"
                << "  title = {Literate Programming},\n"
                << "  journal = {The Computer Journal},\n"
                << "  year = {1984}\n"
                << "}\n";
        }
    }

    QString figDir = sampleDir + QStringLiteral("/figures");
    QDir().mkpath(figDir);
    QString sampleSvg = figDir + QStringLiteral("/architecture.svg");
    if (!QFile::exists(sampleSvg)) {
        QFile file(sampleSvg);
        if (file.open(QIODevice::WriteOnly | QIODevice::Text)) {
            QTextStream out(&file);
            out << "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 400 200\" width=\"400\" height=\"200\">\n"
                << "  <defs>\n"
                << "    <linearGradient id=\"grad\" x1=\"0%\" y1=\"0%\" x2=\"100%\" y2=\"100%\">\n"
                << "      <stop offset=\"0%\" stop-color=\"#0d1117\"/>\n"
                << "      <stop offset=\"100%\" stop-color=\"#161b22\"/>\n"
                << "    </linearGradient>\n"
                << "  </defs>\n"
                << "  <rect width=\"400\" height=\"200\" rx=\"12\" fill=\"url(#grad)\" stroke=\"#30363d\" stroke-width=\"2\"/>\n"
                << "  <circle cx=\"80\" cy=\"100\" r=\"35\" fill=\"#238636\" opacity=\"0.8\"/>\n"
                << "  <text x=\"80\" y=\"106\" font-family=\"Segoe UI, sans-serif\" font-size=\"14\" font-weight=\"bold\" fill=\"#ffffff\" text-anchor=\"middle\">C++20</text>\n"
                << "  <line x1=\"115\" y1=\"100\" x2=\"165\" y2=\"100\" stroke=\"#58a6ff\" stroke-width=\"3\" stroke-dasharray=\"4,4\"/>\n"
                << "  <rect x=\"165\" y=\"65\" width=\"80\" height=\"70\" rx=\"8\" fill=\"#1f6feb\" opacity=\"0.8\"/>\n"
                << "  <text x=\"205\" y=\"106\" font-family=\"Segoe UI, sans-serif\" font-size=\"14\" font-weight=\"bold\" fill=\"#ffffff\" text-anchor=\"middle\">Qt 6.8</text>\n"
                << "  <line x1=\"245\" y1=\"100\" x2=\"295\" y2=\"100\" stroke=\"#58a6ff\" stroke-width=\"3\" stroke-dasharray=\"4,4\"/>\n"
                << "  <circle cx=\"330\" cy=\"100\" r=\"35\" fill=\"#d29922\" opacity=\"0.8\"/>\n"
                << "  <text x=\"330\" y=\"106\" font-family=\"Segoe UI, sans-serif\" font-size=\"14\" font-weight=\"bold\" fill=\"#ffffff\" text-anchor=\"middle\">Tectonic</text>\n"
                << "</svg>\n";
        }
    }

    openProjectDirectory(sampleDir);
}

void MainWindow::openProjectDirectory(const QString& dirPath, const QString& preferredFile) {
    if (dirPath.isEmpty() || !QDir(dirPath).exists()) return;

    m_projectDir = dirPath;
    m_projectTree->setRootPath(dirPath);
    m_editorPane->setProjectRoot(dirPath);
    m_toolbar->setProjectName(QDir(dirPath).dirName());

    // Check for .bib files to populate autocompleter
    QDir dir(dirPath);
    QStringList bibFiles = dir.entryList({QStringLiteral("*.bib")}, QDir::Files);
    if (!bibFiles.isEmpty()) {
        QFile bib(dir.filePath(bibFiles.first()));
        if (bib.open(QIODevice::ReadOnly | QIODevice::Text)) {
            m_editorPane->updateCitationsFromBib(QString::fromUtf8(bib.readAll()));
        }
    }

    // Smartly discover primary root .tex file
    QString primaryTex;
    if (!preferredFile.isEmpty() && QFile::exists(preferredFile)) {
        primaryTex = preferredFile;
    } else {
        QString mainTexPath = dirPath + QStringLiteral("/main.tex");
        if (QFile::exists(mainTexPath)) {
            primaryTex = mainTexPath;
        } else {
            QStringList texFiles = dir.entryList({QStringLiteral("*.tex")}, QDir::Files, QDir::Name);
            for (const auto& tf : texFiles) {
                QString full = dir.filePath(tf);
                QFile f(full);
                if (f.open(QIODevice::ReadOnly | QIODevice::Text)) {
                    QString head = QString::fromUtf8(f.read(2048));
                    if (head.contains(QStringLiteral(R"(\documentclass)"))) {
                        primaryTex = full;
                        break;
                    }
                }
            }
            if (primaryTex.isEmpty() && !texFiles.isEmpty()) {
                primaryTex = dir.filePath(texFiles.first());
            }
        }
    }

    if (!primaryTex.isEmpty()) {
        openFile(primaryTex);
    }
}

void MainWindow::openFile(const QString& filePath) {
    if (filePath.isEmpty() || !QFile::exists(filePath)) return;

    QFileInfo fi(filePath);
    QString ext = fi.suffix().toLower();
    if (ext == QStringLiteral("tex")) {
        m_lastTexFilePath = filePath;
    }

    m_editorPane->openFile(filePath, m_projectDir);
    m_activeFilePath = filePath;
    onCurrentTabFileChanged(filePath);

    // Initial compilation trigger for .tex files
    if (ext == QStringLiteral("tex")) {
        onCompileRequested();
    }
}

void MainWindow::onCurrentTabFileChanged(const QString& filePath) {
    m_activeFilePath = filePath;
    if (filePath.isEmpty()) {
        setWindowTitle(QStringLiteral("Syrax"));
        m_statusBar->setLanguageMode(QStringLiteral("READY"));
        m_statusBar->setCursorInfo(1, 1);
        return;
    }

    QFileInfo fi(filePath);
    QString ext = fi.suffix().toLower();
    if (ext == QStringLiteral("tex")) {
        m_lastTexFilePath = filePath;
        m_statusBar->setLanguageMode(QStringLiteral("LATEX"));
        setWindowTitle(QStringLiteral("Syrax — %1").arg(fi.fileName()));
    } else if (ext == QStringLiteral("bib")) {
        m_statusBar->setLanguageMode(QStringLiteral("BIB"));
        setWindowTitle(QStringLiteral("Syrax — %1 [BibTeX]").arg(fi.fileName()));
    } else if (ext == QStringLiteral("pdf")) {
        m_statusBar->setLanguageMode(QStringLiteral("PDF"));
        setWindowTitle(QStringLiteral("Syrax — %1 [PDF]").arg(fi.fileName()));
    } else if (m_editorPane->isImage()) {
        m_statusBar->setLanguageMode(QStringLiteral("IMAGE"));
        setWindowTitle(QStringLiteral("Syrax — %1 [Image]").arg(fi.fileName()));
    } else {
        m_statusBar->setLanguageMode(ext.toUpper());
        setWindowTitle(QStringLiteral("Syrax — %1").arg(fi.fileName()));
    }

    if (m_editorPane->editor()) {
        m_statusBar->setCursorInfo(m_editorPane->editor()->currentLineNumber(), m_editorPane->editor()->currentColumnNumber());
    } else {
        m_statusBar->setCursorInfo(1, 1);
    }
}

void MainWindow::resetLayout() {
    if (m_pdfPreview->isDetached()) {
        dockPdfPreview();
    }
    m_projectTree->show();
    m_editorPane->show();
    m_pdfPreview->show();
    m_diagnostics->hide();
    m_mainSplitter->setSizes({220, 600, 620});
}

void MainWindow::toggleExplorer() {
    m_projectTree->setVisible(!m_projectTree->isVisible());
    if (m_projectTree->isVisible()) {
        QList<int> sizes = m_mainSplitter->sizes();
        if (sizes.size() >= 3 && sizes[0] < 50) {
            sizes[0] = 220;
            m_mainSplitter->setSizes(sizes);
        }
    }
}

void MainWindow::togglePreview() {
    if (m_pdfPreview->isDetached()) {
        dockPdfPreview();
    } else {
        m_pdfPreview->setVisible(!m_pdfPreview->isVisible());
        if (m_pdfPreview->isVisible()) {
            QList<int> sizes = m_mainSplitter->sizes();
            if (sizes.size() >= 3 && sizes[2] < 50) {
                sizes[2] = 620;
                m_mainSplitter->setSizes(sizes);
            }
        }
    }
}

void MainWindow::toggleDiagnostics() {
    m_diagnostics->setVisible(!m_diagnostics->isVisible());
    if (m_diagnostics->isVisible()) {
        m_diagnostics->raise();
        QList<int> sizes = m_verticalSplitter->sizes();
        if (sizes.size() >= 2 && sizes[1] < 50) {
            sizes[1] = 180;
            m_verticalSplitter->setSizes(sizes);
        }
    }
}

void MainWindow::togglePdfDetach() {
    if (m_pdfPreview->isDetached()) {
        dockPdfPreview();
    } else {
        if (!m_floatingPdfWindow) {
            m_floatingPdfWindow = new QWidget(nullptr, Qt::Window);
            m_floatingPdfWindow->setObjectName(QStringLiteral("floatingPdfWindow"));
            m_floatingPdfWindow->setWindowTitle(QStringLiteral("Syrax — PDF Preview [Detached]"));
            m_floatingPdfWindow->setWindowIcon(QIcon(QStringLiteral(":/icons/file-pdf.svg")));
            m_floatingPdfWindow->resize(800, 950);

            auto* flLayout = new QVBoxLayout(m_floatingPdfWindow);
            flLayout->setContentsMargins(0, 0, 0, 0);
            flLayout->setSpacing(0);

            m_floatingPdfWindow->installEventFilter(this);
        }

        m_mainSplitter->setUpdatesEnabled(false);
        m_pdfPreview->setParent(m_floatingPdfWindow);
        m_floatingPdfWindow->layout()->addWidget(m_pdfPreview);
        m_pdfPreview->show();
        m_pdfPreview->setDetached(true);

        m_detachedPlaceholder->show();
        m_mainSplitter->setUpdatesEnabled(true);
        m_floatingPdfWindow->show();
        m_floatingPdfWindow->raise();
        m_floatingPdfWindow->activateWindow();
    }
}

void MainWindow::dockPdfPreview() {
    if (!m_pdfPreview->isDetached()) return;

    if (m_floatingPdfWindow && m_floatingPdfWindow->isVisible()) {
        m_floatingPdfWindow->hide();
    }

    m_mainSplitter->setUpdatesEnabled(false);
    m_detachedPlaceholder->hide();

    // Re-insert into main splitter at index 2
    m_mainSplitter->insertWidget(2, m_pdfPreview);
    m_pdfPreview->show();
    m_pdfPreview->setDetached(false);

    m_mainSplitter->setSizes({220, 600, 620});
    m_mainSplitter->setUpdatesEnabled(true);
}

void MainWindow::saveCurrentFile() {
    m_editorPane->saveCurrentFile();
}

void MainWindow::onSaveAll() {
    m_editorPane->saveAllFiles();
    if (m_toolbar->autoCompileMode() == AutoCompileMode::OnSave) {
        onCompileRequested();
    }
}

void MainWindow::onCompileRequested() {
    m_editorPane->saveCurrentFile();

    QString compileTarget = m_activeFilePath;
    if (compileTarget.isEmpty() || compileTarget.endsWith(QStringLiteral(".pdf"), Qt::CaseInsensitive) || m_editorPane->isImage()) {
        if (!m_lastTexFilePath.isEmpty() && QFile::exists(m_lastTexFilePath)) {
            compileTarget = m_lastTexFilePath;
        } else {
            QString mainTex = m_projectDir + QStringLiteral("/main.tex");
            if (QFile::exists(mainTex)) {
                compileTarget = mainTex;
            } else {
                QDir dir(m_projectDir);
                QStringList texFiles = dir.entryList({QStringLiteral("*.tex")}, QDir::Files, QDir::Name);
                if (!texFiles.isEmpty()) {
                    compileTarget = dir.filePath(texFiles.first());
                } else {
                    return;
                }
            }
        }
    }

    m_compiler->compile(compileTarget, m_projectDir);
}

void MainWindow::onSaveRequested() {
    saveCurrentFile();
    if (m_toolbar->autoCompileMode() == AutoCompileMode::OnSave) {
        onCompileRequested();
    }
}

void MainWindow::onTextChanged() {
    if (m_editorPane->editor()) {
        m_editorPane->editor()->completer()->updateLabelsFromText(m_editorPane->editor()->toPlainText());
    }

    if (m_toolbar->autoCompileMode() == AutoCompileMode::WhileTyping) {
        m_typingDebounceTimer.start();
    }
}

void MainWindow::onAutoCompileTimeout() {
    onCompileRequested();
}

void MainWindow::onOpenFolder() {
    QString selected = QFileDialog::getExistingDirectory(this, QStringLiteral("Select Project Folder"), m_projectDir);
    if (!selected.isEmpty()) {
        openProjectDirectory(selected);
    }
}

void MainWindow::onOpenTemplates() {
    TemplatesDialog dialog(this);
    connect(&dialog, &TemplatesDialog::templateSelected, [this](const QString& content) {
        bool ok = false;
        QString name = QInputDialog::getText(this, QStringLiteral("New Template Document"),
                                             QStringLiteral("Create new document as:"),
                                             QLineEdit::Normal, QStringLiteral("template_article.tex"), &ok);
        if (ok && !name.isEmpty()) {
            if (!name.endsWith(QStringLiteral(".tex"))) name += QStringLiteral(".tex");
            QString target = m_projectDir + QStringLiteral("/") + name;
            QFile file(target);
            if (file.open(QIODevice::WriteOnly | QIODevice::Text)) {
                QTextStream out(&file);
                out << content;
                file.close();
                openFile(target);
            }
        }
    });
    dialog.exec();
}

void MainWindow::onNewFile() {
    bool ok = false;
    QString name = QInputDialog::getText(this, QStringLiteral("New LaTeX File"),
                                         QStringLiteral("Filename:"), QLineEdit::Normal,
                                         QStringLiteral("document.tex"), &ok);
    if (ok && !name.trimmed().isEmpty()) {
        name = name.trimmed();
        if (!name.endsWith(QStringLiteral(".tex"), Qt::CaseInsensitive)) {
            name += QStringLiteral(".tex");
        }
        QString target = m_projectDir + QStringLiteral("/") + name;
        QFile file(target);
        if (file.open(QIODevice::WriteOnly | QIODevice::Text)) {
            QTextStream out(&file);
            out << "% " << name << "\n\\section{" << QFileInfo(name).baseName() << "}\n\n";
            file.close();
            openFile(target);
        }
    }
}

void MainWindow::onNewBibFile() {
    bool ok = false;
    QString name = QInputDialog::getText(this, QStringLiteral("New BibTeX File"),
                                         QStringLiteral("Filename:"), QLineEdit::Normal,
                                         QStringLiteral("references.bib"), &ok);
    if (ok && !name.trimmed().isEmpty()) {
        name = name.trimmed();
        if (!name.endsWith(QStringLiteral(".bib"), Qt::CaseInsensitive)) {
            name += QStringLiteral(".bib");
        }
        QString target = m_projectDir + QStringLiteral("/") + name;
        QFile file(target);
        if (file.open(QIODevice::WriteOnly | QIODevice::Text)) {
            file.close();
            openFile(target);
        }
    }
}

void MainWindow::onNewProject() {
    QString selected = QFileDialog::getExistingDirectory(this, QStringLiteral("Select or Create Directory for New Project"));
    if (!selected.isEmpty()) {
        QString mainTex = selected + QStringLiteral("/main.tex");
        if (!QFile::exists(mainTex)) {
            QFile file(mainTex);
            if (file.open(QIODevice::WriteOnly | QIODevice::Text)) {
                QTextStream out(&file);
                out << "\\documentclass[11pt,a4paper]{article}\n"
                    << "\\usepackage[utf8]{inputenc}\n"
                    << "\\usepackage{amsmath,amsfonts,amssymb}\n"
                    << "\\usepackage{graphicx}\n"
                    << "\\usepackage{hyperref}\n\n"
                    << "\\title{" << QDir(selected).dirName() << "}\n"
                    << "\\author{Author}\n"
                    << "\\date{\\today}\n\n"
                    << "\\begin{document}\n\n"
                    << "\\maketitle\n\n"
                    << "\\section{Introduction}\n"
                    << "Welcome to your new LaTeX project in Syrax.\n\n"
                    << "\\end{document}\n";
                file.close();
            }
        }
        openProjectDirectory(selected);
    }
}

void MainWindow::onOpenFile() {
    QString filePath = QFileDialog::getOpenFileName(this, QStringLiteral("Open File"),
                                                   m_projectDir,
                                                   QStringLiteral("All Supported (*.tex *.bib *.sty *.cls *.pdf *.png *.jpg *.jpeg *.webp *.bmp *.gif *.svg *.ico *.tiff *.tif);;LaTeX Files (*.tex *.bib *.sty *.cls);;Image Files (*.png *.jpg *.jpeg *.webp *.bmp *.gif *.svg *.ico *.tiff *.tif);;PDF Files (*.pdf);;All Files (*.*)"));
    if (!filePath.isEmpty()) {
        openFile(filePath);
    }
}

void MainWindow::onRevealInExplorer() {
    if (!m_projectDir.isEmpty()) {
        QDesktopServices::openUrl(QUrl::fromLocalFile(m_projectDir));
    }
}

void MainWindow::onCloseProject() {
    setupDefaultProject();
}

void MainWindow::onFileSelected(const QString& filePath) {
    if (QFileInfo(filePath).isFile()) {
        openFile(filePath);
    }
}

void MainWindow::onFileCreated(const QString& filePath) {
    openFile(filePath);
}

void MainWindow::onCompilationStarted() {
    m_toolbar->setCompilingState(true);
    m_statusBar->setCompilingState(true);
}

void MainWindow::onCompilationFinished(bool success, 
                                       const QString& pdfPath, 
                                       const QString& synctexPath, 
                                       qint64 durationMs, 
                                       const QString& rawLog, 
                                       const QList<LaTeXDiagnostic>& diagnostics)
{
    m_toolbar->setCompilingState(false);
    m_toolbar->setLastDuration(durationMs, success, diagnostics.size());
    m_statusBar->setCompileStatus(durationMs, success, diagnostics.size());
    m_diagnostics->setDiagnostics(diagnostics, rawLog, durationMs);

    if (!m_activeFilePath.isEmpty()) {
        QString baseName = QFileInfo(m_activeFilePath).fileName();
        QString timeStr = (durationMs < 1000) ? QStringLiteral("%1ms").arg(durationMs) 
                                              : QString::asprintf("%.2fs", durationMs / 1000.0);
        setWindowTitle(QStringLiteral("Syrax — %1  [%2 in %3]").arg(
            baseName, 
            success ? QStringLiteral("Compiled") : QStringLiteral("Failed"), 
            timeStr));
    }

    if (!synctexPath.isEmpty()) {
        m_synctexPath = synctexPath;
        m_synctex.load(synctexPath);
    }

    if (!pdfPath.isEmpty() && QFile::exists(pdfPath)) {
        m_pdfPreview->loadPdf(pdfPath);
        if (m_editorPane->isPdf() && QFileInfo(m_editorPane->currentFilePath()) == QFileInfo(pdfPath)) {
            m_editorPane->openPdf(m_editorPane->currentFilePath(), m_projectDir);
        }
    }
}

void MainWindow::onSyncForward(int line) {
    if (m_activeFilePath.isEmpty() || m_synctexPath.isEmpty()) return;

    auto loc = m_synctex.forwardSync(m_activeFilePath, line);
    if (loc) {
        m_pdfPreview->highlightSyncLocation(*loc);
    }
}

void MainWindow::onSyncBackward(int page, double x, double y) {
    if (m_synctexPath.isEmpty()) return;

    auto srcLoc = m_synctex.backwardSync(page, x, y);
    if (srcLoc) {
        if (!m_activeFilePath.endsWith(srcLoc->file, Qt::CaseInsensitive)) {
            QString targetPath = m_projectDir + QStringLiteral("/") + srcLoc->file;
            if (QFile::exists(targetPath)) {
                openFile(targetPath);
            }
        }
        if (m_editorPane->editor()) {
            m_editorPane->editor()->gotoLine(srcLoc->line);
            m_editorPane->editor()->setFocus();
        }
    }
}

bool MainWindow::nativeEvent(const QByteArray& eventType, void* message, qintptr* result) {
#ifdef Q_OS_WIN
    if (eventType == "windows_generic_MSG") {
        MSG* msg = static_cast<MSG*>(message);
        if (msg->message == WM_NCHITTEST) {
            if (isMaximized() || isFullScreen()) {
                return QMainWindow::nativeEvent(eventType, message, result);
            }

            POINT pt = { GET_X_LPARAM(msg->lParam), GET_Y_LPARAM(msg->lParam) };
            RECT winrect;
            GetWindowRect(msg->hwnd, &winrect);

            const int border = 7;
            const int topBorder = 4;
            bool left   = pt.x >= winrect.left   && pt.x < winrect.left + border;
            bool right  = pt.x <  winrect.right  && pt.x >= winrect.right - border;
            bool top    = pt.y >= winrect.top    && pt.y < winrect.top + topBorder;
            bool bottom = pt.y <  winrect.bottom && pt.y >= winrect.bottom - border;

            if (top && left) {
                *result = HTTOPLEFT;
                return true;
            }
            if (top && right) {
                *result = HTTOPRIGHT;
                return true;
            }
            if (bottom && left) {
                *result = HTBOTTOMLEFT;
                return true;
            }
            if (bottom && right) {
                *result = HTBOTTOMRIGHT;
                return true;
            }
            if (left) {
                *result = HTLEFT;
                return true;
            }
            if (right) {
                *result = HTRIGHT;
                return true;
            }
            if (top) {
                *result = HTTOP;
                return true;
            }
            if (bottom) {
                *result = HTBOTTOM;
                return true;
            }
        }
    }
#endif
    return QMainWindow::nativeEvent(eventType, message, result);
}

void MainWindow::changeEvent(QEvent* event) {
    if (event->type() == QEvent::WindowStateChange) {
        bool max = isMaximized();
        if (m_toolbar) {
            m_toolbar->setMaximizedState(max);
        }
        setProperty("maximized", max);
        style()->unpolish(this);
        style()->polish(this);
    }
    QMainWindow::changeEvent(event);
}

bool MainWindow::eventFilter(QObject* watched, QEvent* event) {
    if (watched == m_floatingPdfWindow && event->type() == QEvent::Close) {
        dockPdfPreview();
        return true;
    }
    return QMainWindow::eventFilter(watched, event);
}
