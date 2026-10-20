#include "EditorPane.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFileInfo>
#include <QDir>
#include <QIcon>

EditorPane::EditorPane(QWidget* parent)
    : QWidget(parent)
    , m_editor(new CodeEditor(this))
{
    setupUi();
}

void EditorPane::setupUi() {
    setMinimumWidth(0);

    auto* mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(0, 0, 0, 0);
    mainLayout->setSpacing(0);
    setObjectName(QStringLiteral("editorPane"));

    // Breadcrumb Header
    auto* header = new QWidget(this);
    header->setFixedHeight(30);
    header->setMinimumWidth(0);
    header->setObjectName(QStringLiteral("editorHeader"));

    auto* headerLayout = new QHBoxLayout(header);
    headerLayout->setContentsMargins(12, 0, 12, 0);
    headerLayout->setSpacing(8);

    m_fileIcon = new QLabel(header);
    m_fileIcon->setPixmap(QIcon(QStringLiteral(":/icons/file-tex.svg")).pixmap(14, 14));
    headerLayout->addWidget(m_fileIcon);

    m_breadcrumb = new QLabel(QStringLiteral("main.tex"), header);
    m_breadcrumb->setObjectName(QStringLiteral("editorBreadcrumb"));
    m_breadcrumb->setMinimumWidth(0);
    headerLayout->addWidget(m_breadcrumb);

    headerLayout->addStretch();

    mainLayout->addWidget(header);

    m_editor->setMinimumWidth(0);
    mainLayout->addWidget(m_editor);
}

void EditorPane::setFilePath(const QString& fullPath, const QString& projectRoot) {
    QFileInfo fi(fullPath);
    QString relPath = QDir(projectRoot).relativeFilePath(fullPath);
    QString folder = QDir(projectRoot).dirName();

    m_breadcrumb->setText(QStringLiteral("%1 › %2").arg(folder, relPath.isEmpty() ? fi.fileName() : relPath));

    QString ext = fi.suffix().toLower();
    if (ext == QStringLiteral("tex") || ext == QStringLiteral("sty") || ext == QStringLiteral("cls")) {
        m_fileIcon->setPixmap(QIcon(QStringLiteral(":/icons/file-tex.svg")).pixmap(14, 14));
    } else if (ext == QStringLiteral("bib")) {
        m_fileIcon->setPixmap(QIcon(QStringLiteral(":/icons/file-bib.svg")).pixmap(14, 14));
    } else {
        m_fileIcon->setPixmap(QIcon(QStringLiteral(":/icons/file-generic.svg")).pixmap(14, 14));
    }
}
