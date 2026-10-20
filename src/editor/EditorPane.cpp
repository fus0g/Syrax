#include "EditorPane.h"
#include "SyraxHighlighter.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFileInfo>
#include <QDir>
#include <QFile>
#include <QMessageBox>
#include <QMenu>
#include <QAction>
#include <QDesktopServices>
#include <QUrl>
#include <QGuiApplication>
#include <QClipboard>
#include <QMouseEvent>
#include <QShortcut>

EditorPane::EditorPane(QWidget* parent)
    : QWidget(parent)
{
    setupUi();
}

void EditorPane::setupUi() {
    setMinimumWidth(0);
    setObjectName(QStringLiteral("editorPane"));

    auto* mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(0, 0, 0, 0);
    mainLayout->setSpacing(0);

    // 1. Top Tab Bar (VS Code / Zed Style)
    m_tabBar = new QTabBar(this);
    m_tabBar->setObjectName(QStringLiteral("editorTabBar"));
    m_tabBar->setTabsClosable(true);
    m_tabBar->setMovable(true);
    m_tabBar->setDocumentMode(true);
    m_tabBar->setElideMode(Qt::ElideMiddle);
    m_tabBar->setUsesScrollButtons(true);
    m_tabBar->setContextMenuPolicy(Qt::CustomContextMenu);
    m_tabBar->installEventFilter(this);

    connect(m_tabBar, &QTabBar::tabCloseRequested, this, &EditorPane::closeTab);
    connect(m_tabBar, &QTabBar::currentChanged, this, &EditorPane::onTabCurrentChanged);
    connect(m_tabBar, &QTabBar::tabMoved, this, [this](int from, int to) {
        if (from >= 0 && from < m_tabs.size() && to >= 0 && to < m_tabs.size()) {
            m_tabs.move(from, to);
        }
    });
    connect(m_tabBar, &QTabBar::customContextMenuRequested, this, &EditorPane::onTabBarContextMenuRequested);

    mainLayout->addWidget(m_tabBar);

    // 2. Breadcrumb Row (Directly below tab bar)
    m_breadcrumbBar = new QWidget(this);
    m_breadcrumbBar->setFixedHeight(24);
    m_breadcrumbBar->setObjectName(QStringLiteral("editorHeader"));

    auto* breadcrumbLayout = new QHBoxLayout(m_breadcrumbBar);
    breadcrumbLayout->setContentsMargins(12, 0, 12, 0);
    breadcrumbLayout->setSpacing(6);

    m_fileIcon = new QLabel(m_breadcrumbBar);
    m_fileIcon->setPixmap(QIcon(QStringLiteral(":/icons/file-tex.svg")).pixmap(14, 14));
    breadcrumbLayout->addWidget(m_fileIcon);

    m_breadcrumb = new QLabel(QStringLiteral("No file open"), m_breadcrumbBar);
    m_breadcrumb->setObjectName(QStringLiteral("editorBreadcrumb"));
    breadcrumbLayout->addWidget(m_breadcrumb);

    breadcrumbLayout->addStretch();
    mainLayout->addWidget(m_breadcrumbBar);

    // 3. Central Stack (Holds tab content widgets + empty state placeholder)
    m_stack = new QStackedWidget(this);
    m_stack->setObjectName(QStringLiteral("editorStack"));

    // Empty State Placeholder
    m_emptyPlaceholder = new QWidget(this);
    m_emptyPlaceholder->setObjectName(QStringLiteral("editorEmptyPlaceholder"));

    auto* emptyLayout = new QVBoxLayout(m_emptyPlaceholder);
    emptyLayout->setContentsMargins(40, 40, 40, 40);
    emptyLayout->setSpacing(12);
    emptyLayout->addStretch();

    auto* lblLogo = new QLabel(m_emptyPlaceholder);
    lblLogo->setPixmap(QIcon(QStringLiteral(":/icons/sparkle.svg")).pixmap(48, 48));
    lblLogo->setAlignment(Qt::AlignCenter);
    emptyLayout->addWidget(lblLogo);

    auto* lblTitle = new QLabel(QStringLiteral("Syrax LaTeX Studio"), m_emptyPlaceholder);
    lblTitle->setObjectName(QStringLiteral("emptyStateTitle"));
    lblTitle->setAlignment(Qt::AlignCenter);
    emptyLayout->addWidget(lblTitle);

    auto* lblHint = new QLabel(
        QStringLiteral("No file open\n\n"
                       "Ctrl+N : New LaTeX Document   •   Ctrl+O : Open Project Folder\n"
                       "Ctrl+Alt+O : Open File   •   Ctrl+Enter : Recompile"),
        m_emptyPlaceholder);
    lblHint->setObjectName(QStringLiteral("emptyStateHint"));
    lblHint->setAlignment(Qt::AlignCenter);
    emptyLayout->addWidget(lblHint);

    emptyLayout->addStretch();
    m_stack->addWidget(m_emptyPlaceholder);

    mainLayout->addWidget(m_stack, 1);

    updatePlaceholderVisibility();
}

bool EditorPane::eventFilter(QObject* watched, QEvent* event) {
    if (watched == m_tabBar) {
        if (event->type() == QEvent::MouseButtonRelease) {
            auto* me = static_cast<QMouseEvent*>(event);
            if (me->button() == Qt::MiddleButton) {
                int tabIdx = m_tabBar->tabAt(me->pos());
                if (tabIdx >= 0) {
                    closeTab(tabIdx);
                    return true;
                }
            }
        } else if (event->type() == QEvent::MouseButtonDblClick) {
            auto* me = static_cast<QMouseEvent*>(event);
            if (me->button() == Qt::LeftButton) {
                int tabIdx = m_tabBar->tabAt(me->pos());
                if (tabIdx < 0) {
                    emit newFileRequested();
                    return true;
                }
            }
        }
    }
    return QWidget::eventFilter(watched, event);
}

void EditorPane::updatePlaceholderVisibility() {
    bool hasTabs = !m_tabs.isEmpty();
    m_tabBar->setVisible(hasTabs);
    m_breadcrumbBar->setVisible(hasTabs);

    if (hasTabs) {
        int idx = m_tabBar->currentIndex();
        if (idx >= 0 && idx < m_tabs.size() && m_tabs[idx].widget) {
            m_stack->setCurrentWidget(m_tabs[idx].widget);
        }
    } else {
        m_stack->setCurrentWidget(m_emptyPlaceholder);
    }
}

void EditorPane::setProjectRoot(const QString& root) {
    m_projectRoot = root;
    for (auto& tab : m_tabs) {
        if (tab.editor) {
            tab.editor->setProjectPath(root);
        }
    }
}

void EditorPane::updateCitationsFromBib(const QString& bibContent) {
    m_cachedBibContent = bibContent;
    for (auto& tab : m_tabs) {
        if (tab.editor && tab.editor->completer()) {
            tab.editor->completer()->updateCitationsFromBib(bibContent);
        }
    }
}

QIcon EditorPane::getFileIcon(const QString& filePath) const {
    QString ext = QFileInfo(filePath).suffix().toLower();
    if (ext == QStringLiteral("tex") || ext == QStringLiteral("sty") || ext == QStringLiteral("cls")) {
        return QIcon(QStringLiteral(":/icons/file-tex.svg"));
    } else if (ext == QStringLiteral("bib")) {
        return QIcon(QStringLiteral(":/icons/file-bib.svg"));
    } else if (ext == QStringLiteral("pdf")) {
        return QIcon(QStringLiteral(":/icons/file-pdf.svg"));
    } else if (ext == QStringLiteral("png") || ext == QStringLiteral("jpg") || ext == QStringLiteral("jpeg") ||
               ext == QStringLiteral("webp") || ext == QStringLiteral("bmp") || ext == QStringLiteral("gif") ||
               ext == QStringLiteral("svg") || ext == QStringLiteral("ico") || ext == QStringLiteral("tiff") ||
               ext == QStringLiteral("tif")) {
        return QIcon(QStringLiteral(":/icons/file-image.svg"));
    }
    return QIcon(QStringLiteral(":/icons/file-generic.svg"));
}

void EditorPane::updateTabDisplay(int index) {
    if (index < 0 || index >= m_tabs.size()) return;
    const auto& tab = m_tabs[index];
    QString title = tab.fileName;
    if (tab.isModified) {
        title += QStringLiteral("  ●");
    }
    m_tabBar->setTabText(index, title);
    m_tabBar->setTabToolTip(index, tab.filePath);
}

bool EditorPane::openFile(const QString& fullPath, const QString& projectRoot) {
    if (fullPath.isEmpty() || !QFile::exists(fullPath)) return false;

    // Check if already open
    for (int i = 0; i < m_tabs.size(); ++i) {
        if (QFileInfo(m_tabs[i].filePath) == QFileInfo(fullPath)) {
            m_tabBar->setCurrentIndex(i);
            return true;
        }
    }

    QFileInfo fi(fullPath);
    QString ext = fi.suffix().toLower();
    bool isImg = (ext == QStringLiteral("png") || ext == QStringLiteral("jpg") || ext == QStringLiteral("jpeg") ||
                  ext == QStringLiteral("webp") || ext == QStringLiteral("bmp") || ext == QStringLiteral("gif") ||
                  ext == QStringLiteral("svg") || ext == QStringLiteral("ico") || ext == QStringLiteral("tiff") ||
                  ext == QStringLiteral("tif"));
    bool isPdfFile = (ext == QStringLiteral("pdf"));

    if (isImg) {
        return openImage(fullPath, projectRoot);
    } else if (isPdfFile) {
        return openPdf(fullPath, projectRoot);
    } else {
        return openText(fullPath, projectRoot);
    }
}

bool EditorPane::openText(const QString& fullPath, const QString& projectRoot) {
    QFile file(fullPath);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return false;
    }
    QString content = QString::fromUtf8(file.readAll());
    file.close();

    auto* editor = new CodeEditor(this);
    editor->setProjectPath(projectRoot.isEmpty() ? m_projectRoot : projectRoot);
    if (!m_cachedBibContent.isEmpty()) {
        editor->completer()->updateCitationsFromBib(m_cachedBibContent);
    }

    new SyraxHighlighter(editor->document());

    editor->blockSignals(true);
    editor->setPlainText(content);
    editor->document()->setModified(false);
    editor->blockSignals(false);
    editor->completer()->updateLabelsFromText(content);

    connect(editor, &CodeEditor::textChanged, this, [this, editor]() {
        if (editor == currentEditor()) {
            emit textChanged();
        }
    });
    connect(editor, &CodeEditor::cursorInfoChanged, this, [this, editor](int line, int col) {
        if (editor == currentEditor()) {
            emit cursorInfoChanged(line, col);
        }
    });
    connect(editor, &CodeEditor::saveRequested, this, [this]() {
        saveCurrentFile();
        emit saveRequested();
    });
    connect(editor, &CodeEditor::compileRequested, this, &EditorPane::compileRequested);
    connect(editor, &CodeEditor::syncForwardRequested, this, &EditorPane::syncForwardRequested);

    connect(editor->document(), &QTextDocument::modificationChanged, this, [this, editor](bool modified) {
        for (int i = 0; i < m_tabs.size(); ++i) {
            if (m_tabs[i].editor == editor) {
                m_tabs[i].isModified = modified;
                updateTabDisplay(i);
                emit fileModifiedChanged(m_tabs[i].filePath, modified);
                break;
            }
        }
    });

    EditorTabItem tab;
    tab.filePath = fullPath;
    tab.fileName = QFileInfo(fullPath).fileName();
    tab.type = TabContentType::Text;
    tab.widget = editor;
    tab.editor = editor;
    tab.isModified = false;

    m_stack->addWidget(editor);
    int newIdx = m_tabBar->addTab(getFileIcon(fullPath), tab.fileName);
    m_tabs.append(tab);
    m_tabBar->setCurrentIndex(newIdx);

    updatePlaceholderVisibility();
    updateActiveTabInfo();
    return true;
}

bool EditorPane::openImage(const QString& fullPath, const QString& projectRoot) {
    auto* viewer = new ImageViewerWidget(this);
    if (!viewer->loadImage(fullPath, projectRoot.isEmpty() ? m_projectRoot : projectRoot)) {
        delete viewer;
        return false;
    }
    connect(viewer, &ImageViewerWidget::insertLatexRequested, this, &EditorPane::insertLatexSnippet);

    EditorTabItem tab;
    tab.filePath = fullPath;
    tab.fileName = QFileInfo(fullPath).fileName();
    tab.type = TabContentType::Image;
    tab.widget = viewer;
    tab.imageViewer = viewer;
    tab.isModified = false;

    m_stack->addWidget(viewer);
    int newIdx = m_tabBar->addTab(QIcon(QStringLiteral(":/icons/file-image.svg")), tab.fileName);
    m_tabs.append(tab);
    m_tabBar->setCurrentIndex(newIdx);

    updatePlaceholderVisibility();
    updateActiveTabInfo();
    return true;
}

bool EditorPane::openPdf(const QString& fullPath, const QString& projectRoot) {
    Q_UNUSED(projectRoot);
    auto* pdfViewer = new PdfPreviewWidget(this);
    pdfViewer->loadPdf(fullPath);

    connect(pdfViewer, &PdfPreviewWidget::syncBackwardRequested, this, &EditorPane::syncBackwardRequested);

    EditorTabItem tab;
    tab.filePath = fullPath;
    tab.fileName = QFileInfo(fullPath).fileName();
    tab.type = TabContentType::Pdf;
    tab.widget = pdfViewer;
    tab.pdfPreview = pdfViewer;
    tab.isModified = false;

    m_stack->addWidget(pdfViewer);
    int newIdx = m_tabBar->addTab(QIcon(QStringLiteral(":/icons/file-pdf.svg")), tab.fileName);
    m_tabs.append(tab);
    m_tabBar->setCurrentIndex(newIdx);

    updatePlaceholderVisibility();
    updateActiveTabInfo();
    return true;
}

bool EditorPane::closeTab(int index) {
    if (index < 0 || index >= m_tabs.size()) return false;

    const auto& tab = m_tabs[index];

    // Check if unsaved
    if (tab.type == TabContentType::Text && tab.editor && tab.isModified) {
        QMessageBox msgBox(this);
        msgBox.setWindowTitle(QStringLiteral("Unsaved Changes"));
        msgBox.setText(QStringLiteral("Do you want to save changes to \"%1\"?").arg(tab.fileName));
        msgBox.setInformativeText(QStringLiteral("Your changes will be lost if you don't save them."));
        msgBox.setStandardButtons(QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel);
        msgBox.setDefaultButton(QMessageBox::Save);
        int ret = msgBox.exec();

        if (ret == QMessageBox::Save) {
            saveFile(index);
        } else if (ret == QMessageBox::Cancel) {
            return false;
        }
    }

    QWidget* w = tab.widget;
    m_tabs.removeAt(index);
    m_tabBar->removeTab(index);

    if (w) {
        m_stack->removeWidget(w);
        w->deleteLater();
    }

    updatePlaceholderVisibility();
    updateActiveTabInfo();

    if (m_tabs.isEmpty()) {
        emit currentFileChanged(QString());
    } else {
        int cur = m_tabBar->currentIndex();
        if (cur >= 0 && cur < m_tabs.size()) {
            emit currentFileChanged(m_tabs[cur].filePath);
            if (m_tabs[cur].editor) {
                emit cursorInfoChanged(m_tabs[cur].editor->currentLineNumber(), m_tabs[cur].editor->currentColumnNumber());
            }
        }
    }
    return true;
}

bool EditorPane::closeCurrentTab() {
    return closeTab(m_tabBar ? m_tabBar->currentIndex() : -1);
}

void EditorPane::closeOtherTabs(int keepIndex) {
    if (keepIndex < 0 || keepIndex >= m_tabs.size()) return;

    // Close tabs to right
    for (int i = m_tabs.size() - 1; i > keepIndex; --i) {
        if (!closeTab(i)) return;
    }
    // Close tabs to left
    for (int i = keepIndex - 1; i >= 0; --i) {
        if (!closeTab(i)) return;
    }
}

void EditorPane::closeTabsToRight(int fromIndex) {
    if (fromIndex < 0 || fromIndex >= m_tabs.size()) return;
    for (int i = m_tabs.size() - 1; i > fromIndex; --i) {
        if (!closeTab(i)) return;
    }
}

void EditorPane::closeAllTabs() {
    while (!m_tabs.isEmpty()) {
        if (!closeTab(m_tabs.size() - 1)) break;
    }
}

void EditorPane::nextTab() {
    if (m_tabs.size() <= 1) return;
    int next = (m_tabBar->currentIndex() + 1) % m_tabs.size();
    m_tabBar->setCurrentIndex(next);
}

void EditorPane::prevTab() {
    if (m_tabs.size() <= 1) return;
    int prev = (m_tabBar->currentIndex() - 1 + m_tabs.size()) % m_tabs.size();
    m_tabBar->setCurrentIndex(prev);
}

bool EditorPane::saveFile(int index) {
    if (index < 0 || index >= m_tabs.size()) return false;
    auto& tab = m_tabs[index];
    if (tab.type != TabContentType::Text || !tab.editor) return true;

    QFile file(tab.filePath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        return false;
    }
    QTextStream out(&file);
    out << tab.editor->toPlainText();
    file.close();

    tab.editor->document()->setModified(false);
    tab.isModified = false;
    updateTabDisplay(index);
    emit fileModifiedChanged(tab.filePath, false);
    return true;
}

bool EditorPane::saveCurrentFile() {
    return saveFile(m_tabBar ? m_tabBar->currentIndex() : -1);
}

bool EditorPane::saveAllFiles() {
    bool ok = true;
    for (int i = 0; i < m_tabs.size(); ++i) {
        if (!saveFile(i)) ok = false;
    }
    return ok;
}

CodeEditor* EditorPane::currentEditor() const {
    int idx = m_tabBar ? m_tabBar->currentIndex() : -1;
    if (idx >= 0 && idx < m_tabs.size()) {
        return m_tabs[idx].editor;
    }
    return nullptr;
}

ImageViewerWidget* EditorPane::imageViewer() const {
    int idx = m_tabBar ? m_tabBar->currentIndex() : -1;
    if (idx >= 0 && idx < m_tabs.size()) {
        return m_tabs[idx].imageViewer;
    }
    return nullptr;
}

PdfPreviewWidget* EditorPane::pdfPreview() const {
    int idx = m_tabBar ? m_tabBar->currentIndex() : -1;
    if (idx >= 0 && idx < m_tabs.size()) {
        return m_tabs[idx].pdfPreview;
    }
    return nullptr;
}

QString EditorPane::currentFilePath() const {
    int idx = m_tabBar ? m_tabBar->currentIndex() : -1;
    if (idx >= 0 && idx < m_tabs.size()) {
        return m_tabs[idx].filePath;
    }
    return QString();
}

QString EditorPane::filePathAt(int index) const {
    if (index >= 0 && index < m_tabs.size()) {
        return m_tabs[index].filePath;
    }
    return QString();
}

bool EditorPane::isModifiedAt(int index) const {
    if (index >= 0 && index < m_tabs.size()) {
        return m_tabs[index].isModified;
    }
    return false;
}

bool EditorPane::isPdf() const {
    int idx = m_tabBar ? m_tabBar->currentIndex() : -1;
    if (idx >= 0 && idx < m_tabs.size()) {
        return m_tabs[idx].type == TabContentType::Pdf;
    }
    return false;
}

bool EditorPane::isImage() const {
    int idx = m_tabBar ? m_tabBar->currentIndex() : -1;
    if (idx >= 0 && idx < m_tabs.size()) {
        return m_tabs[idx].type == TabContentType::Image;
    }
    return false;
}

void EditorPane::onTabCurrentChanged(int index) {
    if (index >= 0 && index < m_tabs.size() && m_tabs[index].widget) {
        m_stack->setCurrentWidget(m_tabs[index].widget);
        updateActiveTabInfo();
        emit currentFileChanged(m_tabs[index].filePath);
        if (m_tabs[index].editor) {
            emit cursorInfoChanged(m_tabs[index].editor->currentLineNumber(), m_tabs[index].editor->currentColumnNumber());
            m_tabs[index].editor->setFocus();
        }
    } else {
        m_stack->setCurrentWidget(m_emptyPlaceholder);
        updateActiveTabInfo();
        emit currentFileChanged(QString());
    }
}

void EditorPane::updateActiveTabInfo() {
    int idx = m_tabBar->currentIndex();
    if (idx >= 0 && idx < m_tabs.size()) {
        const auto& tab = m_tabs[idx];
        m_fileIcon->setPixmap(getFileIcon(tab.filePath).pixmap(14, 14));
        QString relPath = m_projectRoot.isEmpty() ? tab.fileName : QDir(m_projectRoot).relativeFilePath(tab.filePath);
        QString folder = m_projectRoot.isEmpty() ? QStringLiteral("Project") : QDir(m_projectRoot).dirName();
        m_breadcrumb->setText(QStringLiteral("%1 › %2").arg(folder, relPath.isEmpty() ? tab.fileName : relPath));
    } else {
        m_breadcrumb->setText(QStringLiteral("No file open"));
    }
}

void EditorPane::onTabBarContextMenuRequested(const QPoint& pos) {
    int tabIdx = m_tabBar->tabAt(pos);
    if (tabIdx < 0 || tabIdx >= m_tabs.size()) return;

    const auto& tab = m_tabs[tabIdx];

    QMenu menu(this);
    menu.setObjectName(QStringLiteral("tabContextMenu"));

    auto* actClose = menu.addAction(QStringLiteral("Close"));
    actClose->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_W));
    connect(actClose, &QAction::triggered, this, [this, tabIdx]() { closeTab(tabIdx); });

    auto* actCloseOthers = menu.addAction(QStringLiteral("Close Others"));
    connect(actCloseOthers, &QAction::triggered, this, [this, tabIdx]() { closeOtherTabs(tabIdx); });

    auto* actCloseRight = menu.addAction(QStringLiteral("Close to the Right"));
    connect(actCloseRight, &QAction::triggered, this, [this, tabIdx]() { closeTabsToRight(tabIdx); });

    auto* actCloseAll = menu.addAction(QStringLiteral("Close All"));
    connect(actCloseAll, &QAction::triggered, this, &EditorPane::closeAllTabs);

    menu.addSeparator();

    auto* actCopyRel = menu.addAction(QStringLiteral("Copy Relative Path"));
    connect(actCopyRel, &QAction::triggered, this, [this, tab]() {
        QString rel = m_projectRoot.isEmpty() ? tab.fileName : QDir(m_projectRoot).relativeFilePath(tab.filePath);
        QGuiApplication::clipboard()->setText(rel);
    });

    auto* actCopyFull = menu.addAction(QStringLiteral("Copy Full Path"));
    connect(actCopyFull, &QAction::triggered, this, [tab]() {
        QGuiApplication::clipboard()->setText(tab.filePath);
    });

    menu.addSeparator();

    auto* actReveal = menu.addAction(QIcon(QStringLiteral(":/icons/external.svg")), QStringLiteral("Reveal in File Explorer"));
    connect(actReveal, &QAction::triggered, this, [tab]() {
        QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(tab.filePath).absolutePath()));
    });

    menu.exec(m_tabBar->mapToGlobal(pos));
}

void EditorPane::showEditor() {
    int idx = m_tabBar->currentIndex();
    if (idx >= 0 && idx < m_tabs.size() && m_tabs[idx].editor) {
        m_stack->setCurrentWidget(m_tabs[idx].editor);
    }
}

void EditorPane::showVisualPdf() {
    int idx = m_tabBar->currentIndex();
    if (idx >= 0 && idx < m_tabs.size() && m_tabs[idx].pdfPreview) {
        m_stack->setCurrentWidget(m_tabs[idx].pdfPreview);
    }
}

void EditorPane::showImageViewer() {
    int idx = m_tabBar->currentIndex();
    if (idx >= 0 && idx < m_tabs.size() && m_tabs[idx].imageViewer) {
        m_stack->setCurrentWidget(m_tabs[idx].imageViewer);
    }
}
