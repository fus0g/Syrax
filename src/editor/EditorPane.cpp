#include "EditorPane.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFileInfo>
#include <QDir>
#include <QIcon>
#include <QFile>
#include <QRegularExpression>
#include <QStyle>
#include <QFontDatabase>

EditorPane::EditorPane(QWidget* parent)
    : QWidget(parent)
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
    header->setFixedHeight(32);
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

    // PDF View Mode Toggle Container
    m_pdfToggleContainer = new QWidget(header);
    m_pdfToggleContainer->setObjectName(QStringLiteral("pdfToggleContainer"));
    auto* toggleLayout = new QHBoxLayout(m_pdfToggleContainer);
    toggleLayout->setContentsMargins(0, 0, 0, 0);
    toggleLayout->setSpacing(2);

    m_btnVisualDoc = new QPushButton(QStringLiteral("Document View"), m_pdfToggleContainer);
    m_btnVisualDoc->setObjectName(QStringLiteral("editorPdfToggleBtn"));
    m_btnVisualDoc->setCheckable(true);
    m_btnVisualDoc->setChecked(true);
    m_btnVisualDoc->setProperty("active", true);
    m_btnVisualDoc->setToolTip(QStringLiteral("Visual interactive PDF viewer with highlights & markings"));
    connect(m_btnVisualDoc, &QPushButton::clicked, this, &EditorPane::showVisualPdf);
    toggleLayout->addWidget(m_btnVisualDoc);

    m_btnStreamInspect = new QPushButton(QStringLiteral("PDF Stream Inspector"), m_pdfToggleContainer);
    m_btnStreamInspect->setObjectName(QStringLiteral("editorPdfToggleBtn"));
    m_btnStreamInspect->setCheckable(true);
    m_btnStreamInspect->setProperty("active", false);
    m_btnStreamInspect->setToolTip(QStringLiteral("Inspect PDF source objects, catalog, fonts and streams"));
    connect(m_btnStreamInspect, &QPushButton::clicked, this, &EditorPane::showStreamInspector);
    toggleLayout->addWidget(m_btnStreamInspect);

    m_pdfToggleContainer->setVisible(false);
    headerLayout->addWidget(m_pdfToggleContainer);

    mainLayout->addWidget(header);

    // Stacked widget for switching between CodeEditor, visual PdfPreviewWidget, and PDF Stream Inspector
    m_stack = new QStackedWidget(this);

    m_editor = new CodeEditor(this);
    m_editor->setMinimumWidth(0);
    m_stack->addWidget(m_editor); // Index 0

    m_pdfPreview = new PdfPreviewWidget(this);
    m_pdfPreview->setMinimumWidth(0);
    m_stack->addWidget(m_pdfPreview); // Index 1

    m_streamInspector = new QPlainTextEdit(this);
    m_streamInspector->setObjectName(QStringLiteral("pdfStreamInspector"));
    m_streamInspector->setReadOnly(true);
    m_streamInspector->setWordWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);

    QFont monoFont = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    monoFont.setPointSize(10);
    m_streamInspector->setFont(monoFont);
    m_stack->addWidget(m_streamInspector); // Index 2

    m_imageViewer = new ImageViewerWidget(this);
    m_imageViewer->setMinimumWidth(0);
    connect(m_imageViewer, &ImageViewerWidget::insertLatexRequested, this, &EditorPane::insertLatexSnippet);
    m_stack->addWidget(m_imageViewer); // Index 3

    mainLayout->addWidget(m_stack);
}

void EditorPane::openText(const QString& fullPath, const QString& projectRoot) {
    m_isPdf = false;
    m_isImage = false;
    m_currentFilePath = fullPath;
    m_pdfToggleContainer->setVisible(false);
    m_stack->setCurrentWidget(m_editor);
    setFilePath(fullPath, projectRoot);
}

void EditorPane::openPdf(const QString& fullPath, const QString& projectRoot) {
    m_isPdf = true;
    m_isImage = false;
    m_currentFilePath = fullPath;
    m_pdfToggleContainer->setVisible(true);

    m_pdfPreview->loadPdf(fullPath);
    loadPdfStreamInspection(fullPath);

    showVisualPdf();
    setFilePath(fullPath, projectRoot);
}

void EditorPane::openImage(const QString& fullPath, const QString& projectRoot) {
    m_isPdf = false;
    m_isImage = true;
    m_currentFilePath = fullPath;
    m_pdfToggleContainer->setVisible(false);

    m_imageViewer->loadImage(fullPath, projectRoot);
    m_stack->setCurrentWidget(m_imageViewer);
    setFilePath(fullPath, projectRoot);
}

void EditorPane::showEditor() {
    m_isPdf = false;
    m_isImage = false;
    m_pdfToggleContainer->setVisible(false);
    m_stack->setCurrentWidget(m_editor);
}

void EditorPane::showImageViewer() {
    m_pdfToggleContainer->setVisible(false);
    m_stack->setCurrentWidget(m_imageViewer);
}

void EditorPane::showVisualPdf() {
    m_stack->setCurrentWidget(m_pdfPreview);
    m_btnVisualDoc->setChecked(true);
    m_btnStreamInspect->setChecked(false);
    m_btnVisualDoc->setProperty("active", true);
    m_btnStreamInspect->setProperty("active", false);
    m_btnVisualDoc->style()->unpolish(m_btnVisualDoc);
    m_btnVisualDoc->style()->polish(m_btnVisualDoc);
    m_btnStreamInspect->style()->unpolish(m_btnStreamInspect);
    m_btnStreamInspect->style()->polish(m_btnStreamInspect);
}

void EditorPane::showStreamInspector() {
    m_stack->setCurrentWidget(m_streamInspector);
    m_btnVisualDoc->setChecked(false);
    m_btnStreamInspect->setChecked(true);
    m_btnVisualDoc->setProperty("active", false);
    m_btnStreamInspect->setProperty("active", true);
    m_btnVisualDoc->style()->unpolish(m_btnVisualDoc);
    m_btnVisualDoc->style()->polish(m_btnVisualDoc);
    m_btnStreamInspect->style()->unpolish(m_btnStreamInspect);
    m_btnStreamInspect->style()->polish(m_btnStreamInspect);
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
    } else if (ext == QStringLiteral("pdf")) {
        m_fileIcon->setPixmap(QIcon(QStringLiteral(":/icons/file-pdf.svg")).pixmap(14, 14));
    } else if (ext == QStringLiteral("png") || ext == QStringLiteral("jpg") || ext == QStringLiteral("jpeg") ||
               ext == QStringLiteral("webp") || ext == QStringLiteral("bmp") || ext == QStringLiteral("gif") ||
               ext == QStringLiteral("svg") || ext == QStringLiteral("ico") || ext == QStringLiteral("tiff") ||
               ext == QStringLiteral("tif")) {
        m_fileIcon->setPixmap(QIcon(QStringLiteral(":/icons/file-image.svg")).pixmap(14, 14));
    } else {
        m_fileIcon->setPixmap(QIcon(QStringLiteral(":/icons/file-generic.svg")).pixmap(14, 14));
    }
}

void EditorPane::loadPdfStreamInspection(const QString& pdfPath) {
    QFile file(pdfPath);
    if (!file.open(QIODevice::ReadOnly)) {
        m_streamInspector->setPlainText(QStringLiteral("// Error: Unable to open PDF file for inspection"));
        return;
    }

    QByteArray rawData = file.readAll();
    file.close();

    QFileInfo fi(pdfPath);
    QString report;
    QTextStream out(&report);

    out << "================================================================================\n";
    out << " SYRAX PDF ENGINE — STREAM & STRUCTURE INSPECTOR\n";
    out << " File: " << fi.fileName() << " (" << rawData.size() << " bytes, " 
        << QString::number(rawData.size() / 1024.0, 'f', 2) << " KB)\n";
    out << " Path: " << pdfPath << "\n";
    out << "================================================================================\n\n";

    // Header Detection
    int headerEnd = rawData.indexOf('\n');
    if (headerEnd == -1) headerEnd = rawData.indexOf('\r');
    QString headerLine = QString::fromLatin1(rawData.left(headerEnd > 0 ? headerEnd : 32).trimmed());
    out << "[1] PDF SPECIFICATION HEADER\n";
    out << "    Signature: " << headerLine << "\n\n";

    // Scan for objects
    QRegularExpression objRegex(QStringLiteral(R"((\d+)\s+(\d+)\s+obj)"));
    auto objMatchIter = objRegex.globalMatch(QString::fromLatin1(rawData));
    int objCount = 0;
    QStringList topObjects;
    while (objMatchIter.hasNext()) {
        auto match = objMatchIter.next();
        objCount++;
        if (topObjects.size() < 25) {
            topObjects.append(QStringLiteral("Object %1 (gen %2)").arg(match.captured(1), match.captured(2)));
        }
    }

    // Scan for streams
    int streamCount = 0;
    int streamPos = 0;
    while ((streamPos = rawData.indexOf("stream", streamPos)) != -1) {
        streamCount++;
        streamPos += 6;
    }

    out << "[2] OBJECT CATALOG & STREAM ANALYSIS\n";
    out << "    Indirect Objects Count: " << objCount << "\n";
    out << "    Embedded Data Streams:  " << streamCount << "\n";
    if (!topObjects.isEmpty()) {
        out << "    Indexed Objects:        " << topObjects.join(QStringLiteral(", ")) 
            << (objCount > topObjects.size() ? QStringLiteral(" ... (+%1 more)").arg(objCount - topObjects.size()) : QStringLiteral("")) << "\n";
    }
    out << "\n";

    // Information Dictionary Scan (/Title, /Author, /Creator, /Producer, /CreationDate)
    out << "[3] DOCUMENT METADATA DICTIONARY\n";
    auto extractField = [&](const char* fieldName) -> QString {
        int pos = rawData.indexOf(fieldName);
        if (pos == -1) return QStringLiteral("<not defined>");
        int openParen = rawData.indexOf('(', pos);
        int closeParen = rawData.indexOf(')', openParen);
        if (openParen != -1 && closeParen != -1 && closeParen - openParen < 200) {
            return QString::fromUtf8(rawData.mid(openParen + 1, closeParen - openParen - 1));
        }
        return QStringLiteral("<present in stream>");
    };

    out << "    Producer:      " << extractField("/Producer") << "\n";
    out << "    Creator:       " << extractField("/Creator") << "\n";
    out << "    Title:         " << extractField("/Title") << "\n";
    out << "    Author:        " << extractField("/Author") << "\n";
    out << "    Creation Date: " << extractField("/CreationDate") << "\n\n";

    // Trailer / Cross Reference
    int xrefPos = rawData.lastIndexOf("xref");
    int startxrefPos = rawData.lastIndexOf("startxref");
    out << "[4] CROSS-REFERENCE & RECOVERY TABLE\n";
    out << "    startxref offset: " << (startxrefPos != -1 ? QString::number(startxrefPos) : QStringLiteral("compressed XRefStream")) << "\n";
    out << "    Traditional xref: " << (xrefPos != -1 ? QString::number(xrefPos) : QStringLiteral("no (modern cross-reference stream)")) << "\n\n";

    out << "================================================================================\n";
    out << " [5] RAW PDF BYTE STREAM (First 64 KB Preview)\n";
    out << "================================================================================\n\n";

    // Show printable ASCII representation with safe non-printable character substitution
    int previewLimit = qMin(rawData.size(), 65536);
    QString safeStream;
    safeStream.reserve(previewLimit + 1000);

    for (int i = 0; i < previewLimit; ++i) {
        unsigned char c = static_cast<unsigned char>(rawData.at(i));
        if (c == '\n') {
            safeStream.append('\n');
        } else if (c == '\r') {
            // skip carriage return if followed by newline
            if (i + 1 < previewLimit && rawData.at(i + 1) == '\n') continue;
            safeStream.append('\n');
        } else if (c == '\t') {
            safeStream.append(QStringLiteral("    "));
        } else if (c >= 32 && c <= 126) {
            safeStream.append(QChar(c));
        } else {
            safeStream.append(QChar(0x00B7)); // Middle dot '·' for binary/compressed stream bytes
        }
    }

    if (rawData.size() > previewLimit) {
        safeStream.append(QStringLiteral("\n\n... [Truncated: %1 KB remaining in binary streams] ...\n")
            .arg(QString::number((rawData.size() - previewLimit) / 1024.0, 'f', 1)));
    }

    out << safeStream;

    m_streamInspector->setPlainText(report);
}
