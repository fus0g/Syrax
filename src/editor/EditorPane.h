#pragma once

#include <QWidget>
#include <QLabel>
#include <QPushButton>
#include <QStackedWidget>
#include <QPlainTextEdit>
#include "CodeEditor.h"
#include "ImageViewerWidget.h"
#include "../preview/PdfPreviewWidget.h"

class EditorPane : public QWidget {
    Q_OBJECT

public:
    explicit EditorPane(QWidget* parent = nullptr);
    ~EditorPane() override = default;

    CodeEditor* editor() const { return m_editor; }
    PdfPreviewWidget* pdfPreview() const { return m_pdfPreview; }
    QPlainTextEdit* streamInspector() const { return m_streamInspector; }
    ImageViewerWidget* imageViewer() const { return m_imageViewer; }

    void setFilePath(const QString& fullPath, const QString& projectRoot);
    void openPdf(const QString& fullPath, const QString& projectRoot);
    void openText(const QString& fullPath, const QString& projectRoot);
    void openImage(const QString& fullPath, const QString& projectRoot);

    bool isPdf() const { return m_isPdf; }
    bool isImage() const { return m_isImage; }
    QString currentFilePath() const { return m_currentFilePath; }

signals:
    void insertLatexSnippet(const QString& snippet);

public slots:
    void showEditor();
    void showVisualPdf();
    void showStreamInspector();
    void showImageViewer();

private:
    void setupUi();
    void loadPdfStreamInspection(const QString& pdfPath);

    QStackedWidget* m_stack = nullptr;
    CodeEditor* m_editor = nullptr;
    PdfPreviewWidget* m_pdfPreview = nullptr;
    QPlainTextEdit* m_streamInspector = nullptr;
    ImageViewerWidget* m_imageViewer = nullptr;

    QLabel* m_fileIcon = nullptr;
    QLabel* m_breadcrumb = nullptr;

    QWidget* m_pdfToggleContainer = nullptr;
    QPushButton* m_btnVisualDoc = nullptr;
    QPushButton* m_btnStreamInspect = nullptr;

    bool m_isPdf = false;
    bool m_isImage = false;
    QString m_currentFilePath;
};
