#pragma once

#include <QWidget>
#include <QPdfView>
#include <QPdfDocument>
#include <QPdfSearchModel>
#include <QLabel>
#include <QPushButton>
#include <QLineEdit>
#include <QTimer>
#include "PdfAnnotation.h"
#include "PdfOverlayWidget.h"
#include "../compiler/SyncTeXEngine.h"

class PdfPreviewWidget : public QWidget {
    Q_OBJECT

public:
    explicit PdfPreviewWidget(QWidget* parent = nullptr);
    ~PdfPreviewWidget() override;

    bool loadPdf(const QString& pdfPath);
    void highlightSyncLocation(const SyncLocation& loc);
    QString currentPdfPath() const { return m_pdfPath; }
    QPdfDocument* document() const { return m_document; }
    PdfOverlayWidget* overlay() const { return m_overlay; }

    bool exportAnnotatedPdf(const QString& outputPath);
    void setDetached(bool detached);
    bool isDetached() const { return m_isDetached; }

signals:
    void syncBackwardRequested(int page, double x, double y);
    void refreshRequested();
    void detachRequested();

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;

private slots:
    void zoomIn();
    void zoomOut();
    void zoomReset();
    void zoomFitWidth();
    void zoomFitPage();
    void rotateClockwise();
    void togglePageMode();
    void updatePageLabel();
    void onResizeDebounceTimeout();

    // Annotation Tools
    void setPdfTool(PdfTool tool);
    void setHighlightColor(const QColor& color);
    void clearAnnotations();
    void exportAnnotatedPdfDialog();

    // In-Document Search
    void toggleSearch();
    void onSearchTextChanged(const QString& text);
    void searchNext();
    void searchPrev();
    void updateSearchMatches();

private:
    void setupUi();
    void repositionFloatingBars();
    void applyFitWidth();
    void applyFitPage();
    void updateToolButtonStyles();

    QPdfDocument* m_document = nullptr;
    QPdfView* m_pdfView = nullptr;
    PdfOverlayWidget* m_overlay = nullptr;
    QPdfSearchModel* m_searchModel = nullptr;

    // Floating Bars
    QWidget* m_floatingBar = nullptr;
    QWidget* m_searchBar = nullptr;

    QLabel* m_pageLabel = nullptr;
    QLabel* m_zoomLabel = nullptr;
    QLineEdit* m_searchEdit = nullptr;
    QLabel* m_searchCountLabel = nullptr;

    // Tool Buttons
    QPushButton* m_btnPointer = nullptr;
    QPushButton* m_btnTextSelect = nullptr;
    QPushButton* m_btnHighlight = nullptr;
    QPushButton* m_btnPen = nullptr;
    QPushButton* m_btnUnderline = nullptr;
    QPushButton* m_btnNote = nullptr;
    QPushButton* m_btnEraser = nullptr;
    QPushButton* m_btnSearch = nullptr;
    QPushButton* m_btnRotate = nullptr;
    QPushButton* m_btnPageMode = nullptr;
    QPushButton* m_btnPopOut = nullptr;

    bool m_isDetached = false;

    QString m_pdfPath;
    double m_zoomFactor = 1.0;
    class QBuffer* m_pdfBuffer = nullptr;
    QByteArray m_pdfData;

    QTimer m_resizeDebounceTimer;
    bool m_fitWidthMode = true;
    bool m_fitPageMode = false;
    int m_currentRotation = 0;
    int m_activeSearchIndex = -1;
};
