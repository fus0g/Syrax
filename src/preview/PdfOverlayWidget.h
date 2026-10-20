#pragma once

#include <QWidget>
#include <QPdfView>
#include <QPdfDocument>
#include <QList>
#include <QMap>
#include <QPolygonF>
#include <QTimer>
#include "PdfAnnotation.h"

class PdfOverlayWidget : public QWidget {
    Q_OBJECT

public:
    explicit PdfOverlayWidget(QPdfView* pdfView, QPdfDocument* document, QWidget* parent = nullptr);
    ~PdfOverlayWidget() override = default;

    void setTool(PdfTool tool);
    PdfTool tool() const { return m_currentTool; }

    void setColor(const QColor& color);
    QColor color() const { return m_activeColor; }

    void setPenWidth(qreal width);
    qreal penWidth() const { return m_penWidth; }

    const QList<PdfAnnotation>& annotations() const { return m_annotations; }
    void setAnnotations(const QList<PdfAnnotation>& list);
    void clearAnnotations();
    void removeLastAnnotation();

    QRectF getPageRect(int pageIndex) const;
    int pageAtPos(const QPointF& pos) const;

    void setSearchMatches(const QList<QPair<int, QRectF>>& matches, int activeIndex);
    void clearSearchMatches();

    // Text Selection & Copy
    bool hasSelection() const { return !m_selectedText.isEmpty(); }
    QString selectedText() const { return m_selectedText; }
    void copySelectedText();
    void clearSelection();
    void convertSelectionToHighlight();
    void convertSelectionToUnderline();

signals:
    void annotationsChanged();
    void syncBackwardRequested(int page, double x, double y);
    void textSelected(const QString& text);

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void mouseDoubleClickEvent(QMouseEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void contextMenuEvent(QContextMenuEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;

    // In-document search matches: pair of <pageIndex, pagePointsRect>
    QList<QPair<int, QRectF>> m_searchMatches;
    int m_activeSearchIndex = -1;

private:
    QPointF toNormalized(int pageIndex, const QPointF& screenPos) const;
    QPointF toScreen(int pageIndex, const QPointF& normPos) const;
    QRectF toScreenRect(int pageIndex, const QRectF& normRect) const;

    QPointF toPagePoints(int pageIndex, const QPointF& screenPos) const;
    QPointF fromPagePoints(int pageIndex, const QPointF& pagePt) const;
    QPointF snapToNearestText(int pageIndex, const QPointF& pagePt) const;
    int findClosestPage(const QPointF& pos) const;
    void updateMultiPageSelection(const QPointF& screenCurrent);

    QPdfView* m_pdfView = nullptr;
    QPdfDocument* m_document = nullptr;
    QList<PdfAnnotation> m_annotations;

    PdfTool m_currentTool = PdfTool::Pointer;
    QColor m_activeColor = QColor(255, 199, 153, 110);
    qreal m_penWidth = 2.5;

    bool m_isInteracting = false;
    int m_interactionPage = -1;
    QPointF m_pressPos;
    QPointF m_currentPos;
    QVector<QPointF> m_activeNormStroke;

    // Text Selection State (Scroll-invariant & multi-page)
    bool m_isSelectingText = false;
    int m_startPage = -1;
    QPointF m_startPagePt;
    int m_endPage = -1;
    QPointF m_endPagePt;
    QString m_selectedText;
    QMap<int, QList<QPolygonF>> m_selectionBoundsMap; // page -> polygons in page points (1/72")
    QTimer* m_autoScrollTimer = nullptr;
    QPointF m_lastMousePos;
};
