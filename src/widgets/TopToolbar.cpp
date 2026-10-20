#include "TopToolbar.h"
#include <QHBoxLayout>
#include <QLabel>
#include <QIcon>
#include <QStyle>
#include <QWindow>
#include <QMenu>
#include <QAction>

TopToolbar::TopToolbar(QWidget* parent)
    : QWidget(parent)
{
    setupUi();
}

void TopToolbar::setupUi() {
    setFixedHeight(35);
    setMinimumWidth(0);
    setObjectName(QStringLiteral("topToolbar"));

    auto* mainLayout = new QHBoxLayout(this);
    mainLayout->setContentsMargins(0, 0, 0, 0);
    mainLayout->setSpacing(0);
    mainLayout->setSizeConstraint(QLayout::SetNoConstraint);

    // 1. Left container: Brand Logo & File Menu
    auto* leftContainer = new QWidget(this);
    leftContainer->setMinimumWidth(0);
    leftContainer->setObjectName(QStringLiteral("brandContainer"));
    auto* leftLayout = new QHBoxLayout(leftContainer);
    leftLayout->setContentsMargins(10, 0, 8, 0);
    leftLayout->setSpacing(8);

    auto* brandIcon = new QLabel(leftContainer);
    brandIcon->setPixmap(QIcon(QStringLiteral(":/icons/sparkle.svg")).pixmap(15, 15));
    brandIcon->setAttribute(Qt::WA_TransparentForMouseEvents);
    leftLayout->addWidget(brandIcon);

    auto* brandTitle = new QLabel(QStringLiteral("SYRAX"), leftContainer);
    brandTitle->setObjectName(QStringLiteral("brandTitle"));
    brandTitle->setAttribute(Qt::WA_TransparentForMouseEvents);
    leftLayout->addWidget(brandTitle);

    // File Menu Button
    m_btnFileMenu = new QPushButton(QStringLiteral("File"), leftContainer);
    m_btnFileMenu->setObjectName(QStringLiteral("btnFileMenu"));
    m_btnFileMenu->setToolTip(QStringLiteral("File Operations"));

    m_fileMenu = new QMenu(m_btnFileMenu);
    m_fileMenu->setObjectName(QStringLiteral("topFileMenu"));

    auto* actNewFile = m_fileMenu->addAction(QIcon(QStringLiteral(":/icons/file-tex.svg")), QStringLiteral("New LaTeX File..."));
    actNewFile->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_N));
    connect(actNewFile, &QAction::triggered, this, &TopToolbar::newFileClicked);

    auto* actNewBib = m_fileMenu->addAction(QIcon(QStringLiteral(":/icons/file-bib.svg")), QStringLiteral("New BibTeX File..."));
    connect(actNewBib, &QAction::triggered, this, &TopToolbar::newBibFileClicked);

    auto* actNewProject = m_fileMenu->addAction(QIcon(QStringLiteral(":/icons/folder-open.svg")), QStringLiteral("New Project..."));
    actNewProject->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_N));
    connect(actNewProject, &QAction::triggered, this, &TopToolbar::newProjectClicked);

    m_fileMenu->addSeparator();

    auto* actOpenFolder = m_fileMenu->addAction(QIcon(QStringLiteral(":/icons/folder.svg")), QStringLiteral("Open Project Folder..."));
    actOpenFolder->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_O));
    connect(actOpenFolder, &QAction::triggered, this, &TopToolbar::openFolderClicked);

    auto* actOpenFile = m_fileMenu->addAction(QIcon(QStringLiteral(":/icons/file-tex.svg")), QStringLiteral("Open File..."));
    actOpenFile->setShortcut(QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_O));
    connect(actOpenFile, &QAction::triggered, this, &TopToolbar::openFileClicked);

    m_fileMenu->addSeparator();

    auto* actSave = m_fileMenu->addAction(QStringLiteral("Save"));
    actSave->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_S));
    connect(actSave, &QAction::triggered, this, &TopToolbar::saveClicked);

    auto* actSaveAll = m_fileMenu->addAction(QStringLiteral("Save All"));
    actSaveAll->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_S));
    connect(actSaveAll, &QAction::triggered, this, &TopToolbar::saveAllClicked);

    m_fileMenu->addSeparator();

    auto* actTemplates = m_fileMenu->addAction(QIcon(QStringLiteral(":/icons/templates.svg")), QStringLiteral("LaTeX Templates..."));
    connect(actTemplates, &QAction::triggered, this, &TopToolbar::templatesClicked);

    auto* actCompile = m_fileMenu->addAction(QIcon(QStringLiteral(":/icons/play.svg")), QStringLiteral("Recompile Document"));
    actCompile->setShortcuts({QKeySequence(Qt::CTRL | Qt::Key_Return), QKeySequence(Qt::CTRL | Qt::Key_Enter)});
    connect(actCompile, &QAction::triggered, this, &TopToolbar::compileClicked);

    m_fileMenu->addSeparator();

    auto* actReveal = m_fileMenu->addAction(QIcon(QStringLiteral(":/icons/external.svg")), QStringLiteral("Reveal in File Explorer"));
    connect(actReveal, &QAction::triggered, this, &TopToolbar::revealExplorerClicked);

    auto* actCloseProject = m_fileMenu->addAction(QStringLiteral("Close Project"));
    connect(actCloseProject, &QAction::triggered, this, &TopToolbar::closeProjectClicked);

    m_fileMenu->addSeparator();

    auto* actExit = m_fileMenu->addAction(QIcon(QStringLiteral(":/icons/window-close.svg")), QStringLiteral("Exit"));
    actExit->setShortcut(QKeySequence(Qt::ALT | Qt::Key_F4));
    connect(actExit, &QAction::triggered, this, &TopToolbar::exitClicked);

    m_btnFileMenu->setMenu(m_fileMenu);
    leftLayout->addWidget(m_btnFileMenu);

    // Top Bar View Menu Button
    m_btnViewMenu = new QPushButton(QStringLiteral("View"), leftContainer);
    m_btnViewMenu->setObjectName(QStringLiteral("btnFileMenu"));
    m_viewMenu = new QMenu(m_btnViewMenu);
    m_viewMenu->setObjectName(QStringLiteral("topFileMenu"));

    auto* actExplorer = m_viewMenu->addAction(QIcon(QStringLiteral(":/icons/folder.svg")), QStringLiteral("Project Explorer"));
    actExplorer->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_B));
    connect(actExplorer, &QAction::triggered, this, &TopToolbar::toggleExplorerClicked);

    auto* actPreview = m_viewMenu->addAction(QIcon(QStringLiteral(":/icons/file-pdf.svg")), QStringLiteral("PDF Preview"));
    actPreview->setShortcut(QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_P));
    connect(actPreview, &QAction::triggered, this, &TopToolbar::togglePreviewClicked);

    auto* actDiagnostics = m_viewMenu->addAction(QIcon(QStringLiteral(":/icons/alert-circle.svg")), QStringLiteral("Diagnostics & Log"));
    actDiagnostics->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_J));
    connect(actDiagnostics, &QAction::triggered, this, &TopToolbar::toggleDiagnosticsClicked);

    m_viewMenu->addSeparator();

    auto* actGotoLine = m_viewMenu->addAction(QStringLiteral("Go to Line..."));
    actGotoLine->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_G));
    connect(actGotoLine, &QAction::triggered, this, &TopToolbar::gotoLineClicked);

    m_viewMenu->addSeparator();

    auto* actCloseTab = m_viewMenu->addAction(QStringLiteral("Close Active Tab"));
    actCloseTab->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_W));
    connect(actCloseTab, &QAction::triggered, this, &TopToolbar::closeTabClicked);

    auto* actCloseAll = m_viewMenu->addAction(QStringLiteral("Close All Tabs"));
    actCloseAll->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_W));
    connect(actCloseAll, &QAction::triggered, this, &TopToolbar::closeAllTabsClicked);

    auto* actNextTab = m_viewMenu->addAction(QStringLiteral("Next Tab"));
    actNextTab->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_Tab));
    connect(actNextTab, &QAction::triggered, this, &TopToolbar::nextTabClicked);

    auto* actPrevTab = m_viewMenu->addAction(QStringLiteral("Previous Tab"));
    actPrevTab->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_Tab));
    connect(actPrevTab, &QAction::triggered, this, &TopToolbar::prevTabClicked);

    m_viewMenu->addSeparator();

    auto* actResetLayout = m_viewMenu->addAction(QIcon(QStringLiteral(":/icons/refresh.svg")), QStringLiteral("Reset Window Layout"));
    connect(actResetLayout, &QAction::triggered, this, &TopToolbar::resetLayoutClicked);

    m_btnViewMenu->setMenu(m_viewMenu);
    leftLayout->addWidget(m_btnViewMenu);

    leftContainer->installEventFilter(this);
    mainLayout->addWidget(leftContainer);

    // Draggable center spacer
    mainLayout->addStretch(1);

    // 2. Action buttons: Recompile, Auto-Compile & Templates
    auto* rightActionsContainer = new QWidget(this);
    rightActionsContainer->setMinimumWidth(0);
    rightActionsContainer->setObjectName(QStringLiteral("rightActionsContainer"));
    auto* rightActionsLayout = new QHBoxLayout(rightActionsContainer);
    rightActionsLayout->setContentsMargins(0, 0, 8, 0);
    rightActionsLayout->setSpacing(6);

    m_btnCompile = new QPushButton(rightActionsContainer);
    m_btnCompile->setObjectName(QStringLiteral("btnCompile"));
    m_btnCompile->setIcon(QIcon(QStringLiteral(":/icons/play.svg")));
    m_btnCompile->setIconSize(QSize(12, 12));
    m_btnCompile->setText(QStringLiteral("Recompile"));
    m_btnCompile->setToolTip(QStringLiteral("Recompile LaTeX Document (Ctrl+Enter)"));
    connect(m_btnCompile, &QPushButton::clicked, this, &TopToolbar::compileClicked);
    rightActionsLayout->addWidget(m_btnCompile);

    m_btnAuto = new QPushButton(rightActionsContainer);
    m_btnAuto->setObjectName(QStringLiteral("btnAuto"));
    m_btnAuto->setIcon(QIcon(QStringLiteral(":/icons/clock.svg")));
    m_btnAuto->setIconSize(QSize(13, 13));
    m_btnAuto->setText(QStringLiteral("Auto: Save"));
    m_btnAuto->setToolTip(QStringLiteral("Toggle Auto-Compile Mode: On Save / While Typing / Off"));
    connect(m_btnAuto, &QPushButton::clicked, this, &TopToolbar::cycleAutoCompileMode);
    rightActionsLayout->addWidget(m_btnAuto);

    m_btnTemplates = new QPushButton(rightActionsContainer);
    m_btnTemplates->setObjectName(QStringLiteral("btnTemplates"));
    m_btnTemplates->setIcon(QIcon(QStringLiteral(":/icons/templates.svg")));
    m_btnTemplates->setIconSize(QSize(13, 13));
    m_btnTemplates->setText(QStringLiteral("Templates"));
    m_btnTemplates->setToolTip(QStringLiteral("Browse Offline LaTeX Templates"));
    connect(m_btnTemplates, &QPushButton::clicked, this, &TopToolbar::templatesClicked);
    rightActionsLayout->addWidget(m_btnTemplates);

    rightActionsContainer->installEventFilter(this);
    mainLayout->addWidget(rightActionsContainer);

    // 4. Far Right: Window Controls (Minimize, Maximize/Restore, Close)
    auto* winControls = new QWidget(this);
    winControls->setObjectName(QStringLiteral("winControlsContainer"));
    auto* winLayout = new QHBoxLayout(winControls);
    winLayout->setContentsMargins(0, 0, 0, 0);
    winLayout->setSpacing(0);

    m_btnMinimize = new QPushButton(winControls);
    m_btnMinimize->setObjectName(QStringLiteral("btnWinMin"));
    m_btnMinimize->setIcon(QIcon(QStringLiteral(":/icons/window-minimize.svg")));
    m_btnMinimize->setIconSize(QSize(16, 16));
    m_btnMinimize->setFixedSize(46, 35);
    m_btnMinimize->setToolTip(QStringLiteral("Minimize"));
    connect(m_btnMinimize, &QPushButton::clicked, this, &TopToolbar::minimizeClicked);
    winLayout->addWidget(m_btnMinimize);

    m_btnMaximize = new QPushButton(winControls);
    m_btnMaximize->setObjectName(QStringLiteral("btnWinMax"));
    m_btnMaximize->setIcon(QIcon(QStringLiteral(":/icons/window-maximize.svg")));
    m_btnMaximize->setIconSize(QSize(16, 16));
    m_btnMaximize->setFixedSize(46, 35);
    m_btnMaximize->setToolTip(QStringLiteral("Maximize"));
    connect(m_btnMaximize, &QPushButton::clicked, this, &TopToolbar::maximizeClicked);
    winLayout->addWidget(m_btnMaximize);

    m_btnClose = new QPushButton(winControls);
    m_btnClose->setObjectName(QStringLiteral("btnWinClose"));
    m_btnClose->setIcon(QIcon(QStringLiteral(":/icons/window-close.svg")));
    m_btnClose->setIconSize(QSize(16, 16));
    m_btnClose->setFixedSize(46, 35);
    m_btnClose->setToolTip(QStringLiteral("Close"));
    connect(m_btnClose, &QPushButton::clicked, this, &TopToolbar::closeClicked);
    winLayout->addWidget(m_btnClose);

    mainLayout->addWidget(winControls);
}

void TopToolbar::mousePressEvent(QMouseEvent* event) {
    if (event->button() == Qt::LeftButton) {
        if (window()->windowHandle()) {
            window()->windowHandle()->startSystemMove();
            return;
        }
    }
    QWidget::mousePressEvent(event);
}

void TopToolbar::mouseDoubleClickEvent(QMouseEvent* event) {
    if (event->button() == Qt::LeftButton) {
        emit maximizeClicked();
        return;
    }
    QWidget::mouseDoubleClickEvent(event);
}

bool TopToolbar::eventFilter(QObject* watched, QEvent* event) {
    if (event->type() == QEvent::MouseButtonPress) {
        auto* me = static_cast<QMouseEvent*>(event);
        if (me->button() == Qt::LeftButton) {
            if (window()->windowHandle()) {
                window()->windowHandle()->startSystemMove();
                return true;
            }
        }
    } else if (event->type() == QEvent::MouseButtonDblClick) {
        auto* me = static_cast<QMouseEvent*>(event);
        if (me->button() == Qt::LeftButton) {
            emit maximizeClicked();
            return true;
        }
    }
    return QWidget::eventFilter(watched, event);
}

void TopToolbar::setMaximizedState(bool isMaximized) {
    m_isMaximized = isMaximized;
    if (isMaximized) {
        m_btnMaximize->setIcon(QIcon(QStringLiteral(":/icons/window-restore.svg")));
        m_btnMaximize->setToolTip(QStringLiteral("Restore Down"));
    } else {
        m_btnMaximize->setIcon(QIcon(QStringLiteral(":/icons/window-maximize.svg")));
        m_btnMaximize->setToolTip(QStringLiteral("Maximize"));
    }
}

void TopToolbar::setProjectName(const QString& name) {
    Q_UNUSED(name);
}

void TopToolbar::setCompilingState(bool isCompiling) {
    m_btnCompile->setEnabled(!isCompiling);
    if (isCompiling) {
        m_btnCompile->setIcon(QIcon(QStringLiteral(":/icons/refresh.svg")));
        m_btnCompile->setText(QStringLiteral("Compiling..."));
    } else {
        m_btnCompile->setIcon(QIcon(QStringLiteral(":/icons/play.svg")));
        m_btnCompile->setText(QStringLiteral("Recompile"));
    }
}

void TopToolbar::setLastDuration(qint64 durationMs, bool success, int errorCount) {
    Q_UNUSED(errorCount);
    double sec = durationMs / 1000.0;
    QString timeStr;
    if (durationMs < 1000) {
        timeStr = QStringLiteral("%1ms").arg(durationMs);
    } else {
        timeStr = QString::asprintf("%.2fs", sec);
    }

    if (success) {
        m_btnCompile->setToolTip(QStringLiteral("Recompile LaTeX Document (Ctrl+Enter)\nLast compile succeeded in %1").arg(timeStr));
    } else {
        m_btnCompile->setToolTip(QStringLiteral("Recompile LaTeX Document (Ctrl+Enter)\nLast compile failed after %1").arg(timeStr));
    }
}

void TopToolbar::cycleAutoCompileMode() {
    switch (m_autoMode) {
    case AutoCompileMode::OnSave:
        m_autoMode = AutoCompileMode::WhileTyping;
        m_btnAuto->setText(QStringLiteral("Auto: Typing"));
        break;
    case AutoCompileMode::WhileTyping:
        m_autoMode = AutoCompileMode::Off;
        m_btnAuto->setText(QStringLiteral("Auto: Off"));
        break;
    case AutoCompileMode::Off:
        m_autoMode = AutoCompileMode::OnSave;
        m_btnAuto->setText(QStringLiteral("Auto: Save"));
        break;
    }
    emit autoCompileModeChanged(m_autoMode);
}

void TopToolbar::attachActionsToWindow(QWidget* window) {
    if (!window) return;
    if (m_fileMenu) {
        for (auto* act : m_fileMenu->actions()) {
            if (!act->isSeparator()) {
                window->addAction(act);
            }
        }
    }
    if (m_viewMenu) {
        for (auto* act : m_viewMenu->actions()) {
            if (!act->isSeparator()) {
                window->addAction(act);
            }
        }
    }
}
