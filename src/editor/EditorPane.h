#pragma once

#include <QWidget>
#include <QLabel>
#include <QPushButton>
#include <QStackedWidget>
#include <QPlainTextEdit>
#include "CodeEditor.h"
#include "../preview/PdfPreviewWidget.h"

class EditorPane : public QWidget {
    Q_OBJECT

public:
    explicit EditorPane(QWidget* parent = nullptr);
    ~EditorPane() override = default;

    CodeEditor* editor() const { return m_editor; }
    PdfPreviewWidget* pdfPreview() const { return m_pdfPreview; }
    QPlainTextEdit* streamInspector() const { return m_streamInspector; }

    void setFilePath(const QString& fullPath, const QString& projectRoot);
    void openPdf(const QString& fullPath, const QString& projectRoot);
    void openText(const QString& fullPath, const QString& projectRoot);

    bool isPdf() const { return m_isPdf; }
    QString currentFilePath() const { return m_currentFilePath; }

public slots:
    void showVisualPdf();
    void showStreamInspector();

private:
    void setupUi();
    void loadPdfStreamInspection(const QString& pdfPath);

    QStackedWidget* m_stack = nullptr;
    CodeEditor* m_editor = nullptr;
    PdfPreviewWidget* m_pdfPreview = nullptr;
    QPlainTextEdit* m_streamInspector = nullptr;

    QLabel* m_fileIcon = nullptr;
    QLabel* m_breadcrumb = nullptr;

    QWidget* m_pdfToggleContainer = nullptr;
    QPushButton* m_btnVisualDoc = nullptr;
    QPushButton* m_btnStreamInspect = nullptr;

    bool m_isPdf = false;
    QString m_currentFilePath;
};
