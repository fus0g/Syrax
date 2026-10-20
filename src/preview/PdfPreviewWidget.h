#pragma once

#include <QWidget>
#include <QPdfView>
#include <QPdfDocument>
#include <QLabel>
#include <QPushButton>
#include <QTimer>
#include "../compiler/SyncTeXEngine.h"

class PdfPreviewWidget : public QWidget {
    Q_OBJECT

public:
    explicit PdfPreviewWidget(QWidget* parent = nullptr);
    ~PdfPreviewWidget() override;

    bool loadPdf(const QString& pdfPath);
    void highlightSyncLocation(const SyncLocation& loc);
    QString currentPdfPath() const { return m_pdfPath; }

signals:
    void syncBackwardRequested(int page, double x, double y);
    void refreshRequested();

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;

private slots:
    void zoomIn();
    void zoomOut();
    void zoomReset();
    void zoomFitWidth();
    void zoomFitPage();
    void updatePageLabel();
    void onResizeDebounceTimeout();

private:
    void setupUi();
    void repositionFloatingBar();
    void applyFitWidth();
    void applyFitPage();

    QPdfDocument* m_document = nullptr;
    QPdfView* m_pdfView = nullptr;
    QWidget* m_floatingBar = nullptr;
    QLabel* m_pageLabel = nullptr;
    QLabel* m_zoomLabel = nullptr;
    QString m_pdfPath;
    double m_zoomFactor = 1.0;
    class QBuffer* m_pdfBuffer = nullptr;
    QByteArray m_pdfData;

    QTimer m_resizeDebounceTimer;
    bool m_fitWidthMode = true;
    bool m_fitPageMode = false;
};
