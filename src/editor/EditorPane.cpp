#include "EditorPane.h"
#include "SyraxHighlighter.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFileInfo>
#include <QDir>
#include <QFile>
#include <QMessageBox>
#include <QTabBar>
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

    // 1. Breadcrumb Bar
    m_breadcrumbBar = new QWidget(this);
    m_breadcrumbBar->setFixedHeight(26);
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

    // 2. Tab Widget
    m_tabWidget = new QTabWidget(this);
    m_tabWidget->setObjectName(QStringLiteral("editorTabWidget"));
    m_tabWidget->setTabsClosable(true);
    m_tabWidget->setMovable(true);
    m_tabWidget->setDocumentMode(true);
    m_tabWidget->setElideMode(Qt::ElideMiddle);
    m_tabWidget->setUsesScrollButtons(true);

    auto* bar = m_tabWidget->tabBar();
    bar->installEventFilter(this);
    bar->setContextMenuPolicy(Qt::CustomContextMenu);

    connect(m_tabWidget, &QTabWidget::tabCloseRequested, this, &EditorPane::closeTab);
    connect(m_tabWidget, &QTabWidget::currentChanged, this, &EditorPane::onTabCurrentChanged);
    connect(bar, &QTabBar::tabMoved, this, [this](int from, int to) {
        if (from >= 0 && from < m_tabs.size() && to >= 0 && to < m_tabs.size()) {
            m_tabs.move(from, to);
        }
    });
    connect(bar, &QTabBar::customContextMenuRequested, this, &EditorPane::onTabBarContextMenuRequested);

    mainLayout->addWidget(m_tabWidget);

    // 3. Empty State Placeholder (Visible when no tabs open)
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
    mainLayout->addWidget(m_emptyPlaceholder);

    updatePlaceholderVisibility();
}

bool EditorPane::eventFilter(QObject* watched, QEvent* event) {
    if (watched == m_tabWidget->tabBar()) {
        if (event->type() == QEvent::MouseButtonRelease) {
            auto* me = static_cast<QMouseEvent*>(event);
            if (me->button() == Qt::MiddleButton) {
                int tabIdx = m_tabWidget->tabBar()->tabAt(me->pos());
                if (tabIdx >= 0) {
                    closeTab(tabIdx);
                    return true;
                }
            }
        } else if (event->type() == QEvent::MouseButtonDblClick) {
            auto* me = static_cast<QMouseEvent*>(event);
            if (me->button() == Qt::LeftButton) {
                int tabIdx = m_tabWidget->tabBar()->tabAt(me->pos());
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
    m_tabWidget->setVisible(hasTabs);
    m_emptyPlaceholder->setVisible(!hasTabs);
    m_breadcrumbBar->setVisible(hasTabs);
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
    m_tabWidget->setTabText(index, title);
    m_tabWidget->setTabToolTip(index, tab.filePath);
}

bool EditorPane::openFile(const QString& fullPath, const QString& projectRoot) {
    if (fullPath.isEmpty() || !QFile::exists(fullPath)) return false;

    // Check if already open
    for (int i = 0; i < m_tabs.size(); ++i) {
        if (QFileInfo(m_tabs[i].filePath) == QFileInfo(fullPath)) {
            m_tabWidget->setCurrentIndex(i);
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

    int newIdx = m_tabWidget->addTab(editor, getFileIcon(fullPath), tab.fileName);
    m_tabs.append(tab);
    m_tabWidget->setCurrentIndex(newIdx);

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

    int newIdx = m_tabWidget->addTab(viewer, QIcon(QStringLiteral(":/icons/file-image.svg")), tab.fileName);
    m_tabs.append(tab);
    m_tabWidget->setCurrentIndex(newIdx);

    updatePlaceholderVisibility();
    updateActiveTabInfo();
    return true;
}

bool EditorPane::openPdf(const QString& fullPath, const QString& projectRoot) {
    Q_UNUSED(projectRoot);
    auto* preview = new PdfPreviewWidget(this);
    preview->loadPdf(fullPath);
    connect(preview, &PdfPreviewWidget::syncBackwardRequested, this, &EditorPane::syncBackwardRequested);
    connect(preview, &PdfPreviewWidget::refreshRequested, this, &EditorPane::compileRequested);

    EditorTabItem tab;
    tab.filePath = fullPath;
    tab.fileName = QFileInfo(fullPath).fileName();
    tab.type = TabContentType::Pdf;
    tab.widget = preview;
    tab.pdfPreview = preview;
    tab.isModified = false;

    int newIdx = m_tabWidget->addTab(preview, QIcon(QStringLiteral(":/icons/file-pdf.svg")), tab.fileName);
    m_tabs.append(tab);
    m_tabWidget->setCurrentIndex(newIdx);

    updatePlaceholderVisibility();
    updateActiveTabInfo();
    return true;
}

bool EditorPane::closeTab(int index) {
    if (index < 0 || index >= m_tabs.size()) return false;

    const auto& tab = m_tabs[index];
    if (tab.isModified && tab.editor) {
        auto res = QMessageBox::question(
            this,
            QStringLiteral("Save Changes?"),
            QStringLiteral("Do you want to save the changes made to '%1' before closing?").arg(tab.fileName),
            QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel,
            QMessageBox::Save
        );
        if (res == QMessageBox::Save) {
            saveFile(index);
        } else if (res == QMessageBox::Cancel) {
            return false;
        }
    }

    QWidget* w = m_tabWidget->widget(index);
    m_tabWidget->removeTab(index);
    m_tabs.removeAt(index);
    delete w;

    updatePlaceholderVisibility();
    updateActiveTabInfo();
    return true;
}

bool EditorPane::closeCurrentTab() {
    return closeTab(m_tabWidget->currentIndex());
}

void EditorPane::closeOtherTabs(int keepIndex) {
    for (int i = m_tabs.size() - 1; i >= 0; --i) {
        if (i != keepIndex) {
            if (!closeTab(i)) return;
            if (i < keepIndex) keepIndex--;
        }
    }
}

void EditorPane::closeTabsToRight(int fromIndex) {
    for (int i = m_tabs.size() - 1; i > fromIndex; --i) {
        if (!closeTab(i)) return;
    }
}

void EditorPane::closeAllTabs() {
    for (int i = m_tabs.size() - 1; i >= 0; --i) {
        if (!closeTab(i)) return;
    }
}

void EditorPane::nextTab() {
    if (m_tabs.size() > 1) {
        int next = (m_tabWidget->currentIndex() + 1) % m_tabs.size();
        m_tabWidget->setCurrentIndex(next);
    }
}

void EditorPane::prevTab() {
    if (m_tabs.size() > 1) {
        int prev = (m_tabWidget->currentIndex() - 1 + m_tabs.size()) % m_tabs.size();
        m_tabWidget->setCurrentIndex(prev);
    }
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
    return saveFile(m_tabWidget->currentIndex());
}

bool EditorPane::saveAllFiles() {
    bool ok = true;
    for (int i = 0; i < m_tabs.size(); ++i) {
        if (m_tabs[i].isModified) {
            if (!saveFile(i)) ok = false;
        }
    }
    return ok;
}

CodeEditor* EditorPane::currentEditor() const {
    int idx = m_tabWidget ? m_tabWidget->currentIndex() : -1;
    if (idx >= 0 && idx < m_tabs.size()) {
        return m_tabs[idx].editor;
    }
    return nullptr;
}

ImageViewerWidget* EditorPane::imageViewer() const {
    int idx = m_tabWidget ? m_tabWidget->currentIndex() : -1;
    if (idx >= 0 && idx < m_tabs.size()) {
        return m_tabs[idx].imageViewer;
    }
    return nullptr;
}

PdfPreviewWidget* EditorPane::pdfPreview() const {
    int idx = m_tabWidget ? m_tabWidget->currentIndex() : -1;
    if (idx >= 0 && idx < m_tabs.size()) {
        return m_tabs[idx].pdfPreview;
    }
    return nullptr;
}

QString EditorPane::currentFilePath() const {
    int idx = m_tabWidget ? m_tabWidget->currentIndex() : -1;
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
    int idx = m_tabWidget ? m_tabWidget->currentIndex() : -1;
    if (idx >= 0 && idx < m_tabs.size()) {
        return m_tabs[idx].type == TabContentType::Pdf;
    }
    return false;
}

bool EditorPane::isImage() const {
    int idx = m_tabWidget ? m_tabWidget->currentIndex() : -1;
    if (idx >= 0 && idx < m_tabs.size()) {
        return m_tabs[idx].type == TabContentType::Image;
    }
    return false;
}

void EditorPane::onTabCurrentChanged(int index) {
    updateActiveTabInfo();
    if (index >= 0 && index < m_tabs.size()) {
        emit currentFileChanged(m_tabs[index].filePath);
        if (m_tabs[index].editor) {
            emit cursorInfoChanged(m_tabs[index].editor->currentLineNumber(), m_tabs[index].editor->currentColumnNumber());
            m_tabs[index].editor->setFocus();
        }
    }
}

void EditorPane::updateActiveTabInfo() {
    int idx = m_tabWidget->currentIndex();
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
    int tabIdx = m_tabWidget->tabBar()->tabAt(pos);
    if (tabIdx < 0 || tabIdx >= m_tabs.size()) return;

    QMenu menu(this);
    auto* actClose = menu.addAction(QStringLiteral("Close\tCtrl+W"));
    auto* actCloseOthers = menu.addAction(QStringLiteral("Close Others"));
    auto* actCloseRight = menu.addAction(QStringLiteral("Close to the Right"));
    auto* actCloseAll = menu.addAction(QStringLiteral("Close All\tCtrl+Shift+W"));
    menu.addSeparator();
    auto* actCopyRel = menu.addAction(QStringLiteral("Copy Relative Path"));
    auto* actCopyFull = menu.addAction(QStringLiteral("Copy Full Path"));
    menu.addSeparator();
    auto* actReveal = menu.addAction(QIcon(QStringLiteral(":/icons/external.svg")), QStringLiteral("Reveal in File Explorer"));

    QAction* selected = menu.exec(m_tabWidget->tabBar()->mapToGlobal(pos));
    if (selected == actClose) {
        closeTab(tabIdx);
    } else if (selected == actCloseOthers) {
        closeOtherTabs(tabIdx);
    } else if (selected == actCloseRight) {
        closeTabsToRight(tabIdx);
    } else if (selected == actCloseAll) {
        closeAllTabs();
    } else if (selected == actCopyRel) {
        QString rel = QDir(m_projectRoot).relativeFilePath(m_tabs[tabIdx].filePath);
        QGuiApplication::clipboard()->setText(rel);
    } else if (selected == actCopyFull) {
        QGuiApplication::clipboard()->setText(m_tabs[tabIdx].filePath);
    } else if (selected == actReveal) {
        QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(m_tabs[tabIdx].filePath).absolutePath()));
    }
}

void EditorPane::showEditor() {
    for (int i = 0; i < m_tabs.size(); ++i) {
        if (m_tabs[i].type == TabContentType::Text) {
            m_tabWidget->setCurrentIndex(i);
            return;
        }
    }
}

void EditorPane::showVisualPdf() {
    for (int i = 0; i < m_tabs.size(); ++i) {
        if (m_tabs[i].type == TabContentType::Pdf) {
            m_tabWidget->setCurrentIndex(i);
            return;
        }
    }
}

void EditorPane::showImageViewer() {
    for (int i = 0; i < m_tabs.size(); ++i) {
        if (m_tabs[i].type == TabContentType::Image) {
            m_tabWidget->setCurrentIndex(i);
            return;
        }
    }
}
