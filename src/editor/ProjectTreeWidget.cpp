#include "ProjectTreeWidget.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QMessageBox>
#include <QDesktopServices>
#include <QUrl>
#include <QDir>
#include <QFile>
#include <QStyledItemDelegate>

namespace {
class TreeItemDelegate : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    void initStyleOption(QStyleOptionViewItem* option, const QModelIndex& index) const override {
        QStyledItemDelegate::initStyleOption(option, index);
        QString text = index.data(Qt::DisplayRole).toString();
        auto* fsModel = qobject_cast<const QFileSystemModel*>(index.model());
        if (fsModel && fsModel->isDir(index)) {
            static QIcon folderIcon(QStringLiteral(":/icons/folder.svg"));
            option->icon = folderIcon;
            if (!(option->state & QStyle::State_Selected)) {
                option->palette.setColor(QPalette::Text, QColor(QStringLiteral("#E6EDF3")));
            }
        } else {
            QString lower = text.toLower();
            if (lower.endsWith(QStringLiteral(".tex")) || lower.endsWith(QStringLiteral(".sty")) || lower.endsWith(QStringLiteral(".cls"))) {
                static QIcon texIcon(QStringLiteral(":/icons/file-tex.svg"));
                option->icon = texIcon;
                if (!(option->state & QStyle::State_Selected)) {
                    option->palette.setColor(QPalette::Text, QColor(QStringLiteral("#FFD9B3")));
                }
            } else if (lower.endsWith(QStringLiteral(".bib"))) {
                static QIcon bibIcon(QStringLiteral(":/icons/file-bib.svg"));
                option->icon = bibIcon;
                if (!(option->state & QStyle::State_Selected)) {
                    option->palette.setColor(QPalette::Text, QColor(QStringLiteral("#70E1CA")));
                }
            } else if (lower.endsWith(QStringLiteral(".pdf"))) {
                static QIcon pdfIcon(QStringLiteral(":/icons/file-pdf.svg"));
                option->icon = pdfIcon;
                if (!(option->state & QStyle::State_Selected)) {
                    option->palette.setColor(QPalette::Text, QColor(QStringLiteral("#FF7B92")));
                }
            } else if (lower.endsWith(QStringLiteral(".png")) || lower.endsWith(QStringLiteral(".jpg")) || 
                       lower.endsWith(QStringLiteral(".jpeg")) || lower.endsWith(QStringLiteral(".svg")) ||
                       lower.endsWith(QStringLiteral(".webp")) || lower.endsWith(QStringLiteral(".bmp")) ||
                       lower.endsWith(QStringLiteral(".gif")) || lower.endsWith(QStringLiteral(".ico")) ||
                       lower.endsWith(QStringLiteral(".tiff")) || lower.endsWith(QStringLiteral(".tif"))) {
                static QIcon imgIcon(QStringLiteral(":/icons/file-image.svg"));
                option->icon = imgIcon;
                if (!(option->state & QStyle::State_Selected)) {
                    option->palette.setColor(QPalette::Text, QColor(QStringLiteral("#64D2FF")));
                }
            } else if (lower.endsWith(QStringLiteral(".aux")) || lower.endsWith(QStringLiteral(".log")) ||
                       lower.endsWith(QStringLiteral(".out")) || lower.endsWith(QStringLiteral(".toc")) ||
                       lower.endsWith(QStringLiteral(".fls")) || lower.endsWith(QStringLiteral(".fdb_latexmk")) ||
                       lower.endsWith(QStringLiteral(".synctex.gz"))) {
                if (!(option->state & QStyle::State_Selected)) {
                    option->palette.setColor(QPalette::Text, QColor(QStringLiteral("#5D6677")));
                }
            }
        }
    }
};
}

ProjectTreeWidget::ProjectTreeWidget(QWidget* parent)
    : QWidget(parent)
{
    setupUi();
}

void ProjectTreeWidget::setupUi() {
    setMinimumWidth(0);
    setObjectName(QStringLiteral("projectTreeWidget"));

    auto* mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(0, 0, 0, 0);
    mainLayout->setSpacing(0);

    // Sidebar Header
    auto* headerWidget = new QWidget(this);
    headerWidget->setFixedHeight(32);
    headerWidget->setMinimumWidth(0);
    headerWidget->setObjectName(QStringLiteral("sidebarHeader"));

    auto* headerLayout = new QHBoxLayout(headerWidget);
    headerLayout->setContentsMargins(12, 0, 8, 0);
    headerLayout->setSpacing(4);

    m_lblTitle = new QLabel(QStringLiteral("PROJECT"), headerWidget);
    m_lblTitle->setObjectName(QStringLiteral("sidebarTitle"));
    m_lblTitle->setMinimumWidth(0);
    headerLayout->addWidget(m_lblTitle);

    headerLayout->addStretch();

    m_btnNewFile = new QPushButton(headerWidget);
    m_btnNewFile->setIcon(QIcon(QStringLiteral(":/icons/plus.svg")));
    m_btnNewFile->setIconSize(QSize(13, 13));
    m_btnNewFile->setFixedSize(24, 24);
    m_btnNewFile->setToolTip(QStringLiteral("New File"));
    m_btnNewFile->setObjectName(QStringLiteral("sidebarBtn"));
    connect(m_btnNewFile, &QPushButton::clicked, this, &ProjectTreeWidget::createNewFile);
    headerLayout->addWidget(m_btnNewFile);

    m_btnRefresh = new QPushButton(headerWidget);
    m_btnRefresh->setIcon(QIcon(QStringLiteral(":/icons/refresh.svg")));
    m_btnRefresh->setIconSize(QSize(13, 13));
    m_btnRefresh->setFixedSize(24, 24);
    m_btnRefresh->setToolTip(QStringLiteral("Refresh Explorer"));
    m_btnRefresh->setObjectName(QStringLiteral("sidebarBtn"));
    connect(m_btnRefresh, &QPushButton::clicked, this, &ProjectTreeWidget::refreshTree);
    headerLayout->addWidget(m_btnRefresh);

    mainLayout->addWidget(headerWidget);

    // Tree View
    m_treeView = new QTreeView(this);
    m_treeView->setMinimumWidth(0);
    m_treeView->setObjectName(QStringLiteral("projectTreeView"));
    m_treeView->setHeaderHidden(true);
    m_treeView->setContextMenuPolicy(Qt::CustomContextMenu);
    m_treeView->setUniformRowHeights(true);
    m_treeView->setAnimated(true);
    m_treeView->setItemDelegate(new TreeItemDelegate(this));

    m_fileModel = new QFileSystemModel(this);
    m_fileModel->setFilter(QDir::AllDirs | QDir::Files | QDir::NoDotAndDotDot);
    m_treeView->setModel(m_fileModel);

    m_treeView->hideColumn(1); // Size
    m_treeView->hideColumn(2); // Type
    m_treeView->hideColumn(3); // Date

    connect(m_treeView, &QTreeView::clicked, this, &ProjectTreeWidget::onItemClicked);
    connect(m_treeView, &QTreeView::customContextMenuRequested, this, &ProjectTreeWidget::showContextMenu);

    mainLayout->addWidget(m_treeView);
}

void ProjectTreeWidget::setRootPath(const QString& path) {
    m_rootPath = path;
    QModelIndex rootIndex = m_fileModel->setRootPath(path);
    m_treeView->setRootIndex(rootIndex);
    m_treeView->expand(rootIndex);

    QString folderName = QDir(path).dirName();
    m_lblTitle->setText(folderName.toUpper());
}

QString ProjectTreeWidget::currentFilePath() const {
    QModelIndex index = m_treeView->currentIndex();
    if (index.isValid() && !m_fileModel->isDir(index)) {
        return m_fileModel->filePath(index);
    }
    return QString();
}

void ProjectTreeWidget::onItemClicked(const QModelIndex& index) {
    if (!m_fileModel->isDir(index)) {
        emit fileSelected(m_fileModel->filePath(index));
    }
}

void ProjectTreeWidget::showContextMenu(const QPoint& pos) {
    QModelIndex index = m_treeView->indexAt(pos);
    QMenu menu(this);
    menu.setObjectName(QStringLiteral("contextMenu"));

    auto* actNewFile = menu.addAction(QIcon(QStringLiteral(":/icons/file-tex.svg")), QStringLiteral("New LaTeX File"));
    auto* actNewBib = menu.addAction(QIcon(QStringLiteral(":/icons/file-bib.svg")), QStringLiteral("New BibTeX File"));
    auto* actNewFolder = menu.addAction(QIcon(QStringLiteral(":/icons/folder.svg")), QStringLiteral("New Folder"));
    menu.addSeparator();

    QAction* actRename = nullptr;
    QAction* actDelete = nullptr;
    if (index.isValid()) {
        actRename = menu.addAction(QStringLiteral("Rename"));
        actDelete = menu.addAction(QStringLiteral("Delete"));
        menu.addSeparator();
    }

    auto* actReveal = menu.addAction(QIcon(QStringLiteral(":/icons/external.svg")), QStringLiteral("Reveal in File Explorer"));

    QAction* selected = menu.exec(m_treeView->viewport()->mapToGlobal(pos));
    if (!selected) return;

    if (selected == actNewFile) {
        createNewFile();
    } else if (selected == actNewBib) {
        bool ok = false;
        QString name = QInputDialog::getText(this, QStringLiteral("New BibTeX File"), 
                                             QStringLiteral("Filename:"), QLineEdit::Normal, 
                                             QStringLiteral("references.bib"), &ok);
        if (ok && !name.isEmpty()) {
            if (!name.endsWith(QStringLiteral(".bib"))) name += QStringLiteral(".bib");
            QString target = m_rootPath + QStringLiteral("/") + name;
            QFile file(target);
            if (file.open(QIODevice::WriteOnly | QIODevice::Text)) {
                file.close();
                emit fileCreated(target);
                emit fileSelected(target);
            }
        }
    } else if (selected == actNewFolder) {
        createNewFolder();
    } else if (selected == actRename) {
        renameSelected();
    } else if (selected == actDelete) {
        deleteSelected();
    } else if (selected == actReveal) {
        revealInExplorer();
    }
}

void ProjectTreeWidget::createNewFile() {
    bool ok = false;
    QString name = QInputDialog::getText(this, QStringLiteral("New File"), 
                                         QStringLiteral("File name:"), QLineEdit::Normal, 
                                         QStringLiteral("document.tex"), &ok);
    if (ok && !name.isEmpty()) {
        if (!name.contains(QLatin1Char('.'))) {
            name += QStringLiteral(".tex");
        }
        QString target = m_rootPath + QStringLiteral("/") + name;
        QFile file(target);
        if (file.open(QIODevice::WriteOnly | QIODevice::Text)) {
            file.close();
            emit fileCreated(target);
            emit fileSelected(target);
        }
    }
}

void ProjectTreeWidget::createNewFolder() {
    bool ok = false;
    QString name = QInputDialog::getText(this, QStringLiteral("New Folder"), 
                                         QStringLiteral("Folder name:"), QLineEdit::Normal, 
                                         QStringLiteral("figures"), &ok);
    if (ok && !name.isEmpty()) {
        QDir(m_rootPath).mkdir(name);
    }
}

void ProjectTreeWidget::renameSelected() {
    QModelIndex index = m_treeView->currentIndex();
    if (!index.isValid()) return;

    QString oldPath = m_fileModel->filePath(index);
    QString oldName = m_fileModel->fileName(index);

    bool ok = false;
    QString newName = QInputDialog::getText(this, QStringLiteral("Rename"), 
                                            QStringLiteral("New name:"), QLineEdit::Normal, 
                                            oldName, &ok);
    if (ok && !newName.isEmpty() && newName != oldName) {
        QString newPath = QFileInfo(oldPath).absolutePath() + QStringLiteral("/") + newName;
        QFile::rename(oldPath, newPath);
    }
}

void ProjectTreeWidget::deleteSelected() {
    QModelIndex index = m_treeView->currentIndex();
    if (!index.isValid()) return;

    QString path = m_fileModel->filePath(index);
    auto res = QMessageBox::question(this, QStringLiteral("Confirm Delete"), 
                                     QStringLiteral("Are you sure you want to delete '%1'?")
                                     .arg(QFileInfo(path).fileName()),
                                     QMessageBox::Yes | QMessageBox::No);
    if (res == QMessageBox::Yes) {
        if (m_fileModel->isDir(index)) {
            QDir(path).removeRecursively();
        } else {
            QFile::remove(path);
        }
    }
}

void ProjectTreeWidget::revealInExplorer() {
    QModelIndex index = m_treeView->currentIndex();
    QString path = index.isValid() ? m_fileModel->filePath(index) : m_rootPath;
    QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(path).isDir() ? path : QFileInfo(path).absolutePath()));
}

void ProjectTreeWidget::refreshTree() {
    m_fileModel->setRootPath(m_rootPath);
}
