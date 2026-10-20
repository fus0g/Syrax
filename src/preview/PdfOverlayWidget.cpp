#include "PdfOverlayWidget.h"
#include <QPainter>
#include <QPainterPath>
#include <QMouseEvent>
#include <QKeyEvent>
#include <QContextMenuEvent>
#include <QMenu>
#include <QAction>
#include <QScrollBar>
#include <QPdfPageNavigator>
#include <QInputDialog>
#include <QGuiApplication>
#include <QClipboard>
#include <QUuid>
#include <QKeySequence>

PdfOverlayWidget::PdfOverlayWidget(QPdfView* pdfView, QPdfDocument* document, QWidget* parent)
    : QWidget(parent ? parent : pdfView->viewport())
    , m_pdfView(pdfView)
    , m_document(document)
{
    setAttribute(Qt::WA_NoSystemBackground);
    setAttribute(Qt::WA_TranslucentBackground);
    setMouseTracking(true);
    setFocusPolicy(Qt::StrongFocus);

    if (m_pdfView->viewport()) {
        m_pdfView->viewport()->installEventFilter(this);
    }

    if (m_pdfView->verticalScrollBar()) {
        connect(m_pdfView->verticalScrollBar(), &QScrollBar::valueChanged, this, [this]() {
            if (m_isSelectingText) {
                updateMultiPageSelection(m_lastMousePos);
            }
            update();
        });
    }
    if (m_pdfView->horizontalScrollBar()) {
        connect(m_pdfView->horizontalScrollBar(), &QScrollBar::valueChanged, this, [this]() {
            if (m_isSelectingText) {
                updateMultiPageSelection(m_lastMousePos);
            }
            update();
        });
    }

    m_autoScrollTimer = new QTimer(this);
    m_autoScrollTimer->setInterval(30);
    connect(m_autoScrollTimer, &QTimer::timeout, this, [this]() {
        if (!m_isSelectingText || !m_pdfView || !m_pdfView->verticalScrollBar()) return;

        int topThreshold = 40;
        int bottomThreshold = height() - 40;
        int curY = static_cast<int>(m_lastMousePos.y());
        int vVal = m_pdfView->verticalScrollBar()->value();

        if (curY < topThreshold) {
            int speed = qBound(4, (topThreshold - curY) / 2, 40);
            m_pdfView->verticalScrollBar()->setValue(vVal - speed);
        } else if (curY > bottomThreshold) {
            int speed = qBound(4, (curY - bottomThreshold) / 2, 40);
            m_pdfView->verticalScrollBar()->setValue(vVal + speed);
        } else {
            m_autoScrollTimer->stop();
        }
    });
}

bool PdfOverlayWidget::eventFilter(QObject* watched, QEvent* event) {
    if (watched == m_pdfView->viewport()) {
        if (event->type() == QEvent::Resize) {
            setGeometry(m_pdfView->viewport()->rect());
            update();
        }
    }
    return QWidget::eventFilter(watched, event);
}

void PdfOverlayWidget::setTool(PdfTool tool) {
    m_currentTool = tool;
    m_isInteracting = false;
    m_isSelectingText = false;
    m_activeNormStroke.clear();

    switch (tool) {
    case PdfTool::Pointer:
        setCursor(Qt::ArrowCursor);
        break;
    case PdfTool::TextSelect:
        setCursor(Qt::IBeamCursor);
        break;
    case PdfTool::Highlight:
    case PdfTool::Pen:
    case PdfTool::Underline:
        setCursor(Qt::CrossCursor);
        break;
    case PdfTool::Note:
        setCursor(Qt::PointingHandCursor);
        break;
    case PdfTool::Eraser:
        setCursor(Qt::ForbiddenCursor);
        break;
    }
    update();
}

void PdfOverlayWidget::setColor(const QColor& color) {
    m_activeColor = color;
    update();
}

void PdfOverlayWidget::setPenWidth(qreal width) {
    m_penWidth = width;
    update();
}

void PdfOverlayWidget::setAnnotations(const QList<PdfAnnotation>& list) {
    m_annotations = list;
    update();
    emit annotationsChanged();
}

void PdfOverlayWidget::clearAnnotations() {
    m_annotations.clear();
    update();
    emit annotationsChanged();
}

void PdfOverlayWidget::removeLastAnnotation() {
    if (!m_annotations.isEmpty()) {
        m_annotations.removeLast();
        update();
        emit annotationsChanged();
    }
}

void PdfOverlayWidget::copySelectedText() {
    if (!m_selectedText.isEmpty()) {
        QGuiApplication::clipboard()->setText(m_selectedText);
    }
}

void PdfOverlayWidget::clearSelection() {
    m_isSelectingText = false;
    m_startPage = -1;
    m_endPage = -1;
    m_selectedText.clear();
    m_selectionBoundsMap.clear();
    if (m_autoScrollTimer) {
        m_autoScrollTimer->stop();
    }
    update();
}

void PdfOverlayWidget::convertSelectionToHighlight() {
    if (m_selectionBoundsMap.isEmpty() || !m_document) return;

    for (auto it = m_selectionBoundsMap.begin(); it != m_selectionBoundsMap.end(); ++it) {
        int page = it.key();
        QSizeF ptSize = m_document->pagePointSize(page);
        if (ptSize.isEmpty()) continue;

        for (const auto& poly : it.value()) {
            QRectF r = poly.boundingRect();
            PdfAnnotation ann;
            ann.id = QUuid::createUuid().toString();
            ann.page = page;
            ann.type = AnnotationType::Highlight;
            ann.color = m_activeColor;
            ann.normRect = QRectF(r.x() / ptSize.width(), r.y() / ptSize.height(),
                                  r.width() / ptSize.width(), r.height() / ptSize.height());
            ann.timestamp = QDateTime::currentDateTime();
            m_annotations.append(ann);
        }
    }
    clearSelection();
    update();
    emit annotationsChanged();
}

void PdfOverlayWidget::convertSelectionToUnderline() {
    if (m_selectionBoundsMap.isEmpty() || !m_document) return;

    for (auto it = m_selectionBoundsMap.begin(); it != m_selectionBoundsMap.end(); ++it) {
        int page = it.key();
        QSizeF ptSize = m_document->pagePointSize(page);
        if (ptSize.isEmpty()) continue;

        for (const auto& poly : it.value()) {
            QRectF r = poly.boundingRect();
            PdfAnnotation ann;
            ann.id = QUuid::createUuid().toString();
            ann.page = page;
            ann.type = AnnotationType::Underline;
            ann.color = m_activeColor;
            ann.strokeWidth = m_penWidth;
            ann.normRect = QRectF(r.x() / ptSize.width(), (r.y() + r.height()) / ptSize.height(),
                                  r.width() / ptSize.width(), 0.003);
            ann.timestamp = QDateTime::currentDateTime();
            m_annotations.append(ann);
        }
    }
    clearSelection();
    update();
    emit annotationsChanged();
}

QRectF PdfOverlayWidget::getPageRect(int pageIndex) const {
    if (!m_document || m_document->status() != QPdfDocument::Status::Ready) {
        return QRectF();
    }
    if (pageIndex < 0 || pageIndex >= m_document->pageCount()) {
        return QRectF();
    }

    QMargins margins = m_pdfView->documentMargins();
    int spacing = m_pdfView->pageSpacing();
    double vScroll = m_pdfView->verticalScrollBar() ? m_pdfView->verticalScrollBar()->value() : 0.0;
    double hScroll = m_pdfView->horizontalScrollBar() ? m_pdfView->horizontalScrollBar()->value() : 0.0;
    int vpWidth = m_pdfView->viewport()->width();
    int vpHeight = m_pdfView->viewport()->height();

    QSizeF ptSize = m_document->pagePointSize(pageIndex);
    if (ptSize.isEmpty()) return QRectF();

    double totalScale = 1.0;
    if (m_pdfView->zoomMode() == QPdfView::ZoomMode::FitToWidth) {
        double availW = qMax(50.0, static_cast<double>(vpWidth - margins.left() - margins.right()));
        totalScale = availW / ptSize.width();
    } else if (m_pdfView->zoomMode() == QPdfView::ZoomMode::FitInView) {
        double availW = qMax(50.0, static_cast<double>(vpWidth - margins.left() - margins.right()));
        double availH = qMax(50.0, static_cast<double>(vpHeight - margins.top() - margins.bottom()));
        totalScale = qMin(availW / ptSize.width(), availH / ptSize.height());
    } else {
        double screenDpiScale = (m_pdfView->logicalDpiY() > 0 ? m_pdfView->logicalDpiY() : 96.0) / 72.0;
        double zoom = m_pdfView->zoomFactor() > 0 ? m_pdfView->zoomFactor() : 1.0;
        totalScale = screenDpiScale * zoom;
    }

    double w = ptSize.width() * totalScale;
    double h = ptSize.height() * totalScale;
    double x = qMax(static_cast<double>(margins.left()), (vpWidth - w) / 2.0) - hScroll;

    if (m_pdfView->pageMode() == QPdfView::PageMode::SinglePage) {
        int curPage = m_pdfView->pageNavigator() ? m_pdfView->pageNavigator()->currentPage() : 0;
        if (pageIndex != curPage) return QRectF();
        double y = qMax(static_cast<double>(margins.top()), (vpHeight - h) / 2.0) - vScroll;
        return QRectF(x, y, w, h);
    }

    double y = margins.top() - vScroll;
    for (int i = 0; i < pageIndex; ++i) {
        QSizeF prevPt = m_document->pagePointSize(i);
        double prevH = prevPt.height() * totalScale;
        y += prevH + spacing;
    }

    return QRectF(x, y, w, h);
}

int PdfOverlayWidget::pageAtPos(const QPointF& pos) const {
    if (!m_document || m_document->status() != QPdfDocument::Status::Ready) {
        return -1;
    }
    int count = m_document->pageCount();
    for (int i = 0; i < count; ++i) {
        QRectF pr = getPageRect(i);
        if (pr.contains(pos)) {
            return i;
        }
    }
    return -1;
}

QPointF PdfOverlayWidget::toNormalized(int pageIndex, const QPointF& screenPos) const {
    QRectF pageRect = getPageRect(pageIndex);
    if (pageRect.isEmpty()) return QPointF();
    double nx = (screenPos.x() - pageRect.left()) / pageRect.width();
    double ny = (screenPos.y() - pageRect.top()) / pageRect.height();
    return QPointF(qBound(0.0, nx, 1.0), qBound(0.0, ny, 1.0));
}

QPointF PdfOverlayWidget::toScreen(int pageIndex, const QPointF& normPos) const {
    QRectF pageRect = getPageRect(pageIndex);
    return QPointF(pageRect.left() + normPos.x() * pageRect.width(),
                   pageRect.top() + normPos.y() * pageRect.height());
}

QRectF PdfOverlayWidget::toScreenRect(int pageIndex, const QRectF& normRect) const {
    QRectF pageRect = getPageRect(pageIndex);
    return QRectF(pageRect.left() + normRect.x() * pageRect.width(),
                  pageRect.top() + normRect.y() * pageRect.height(),
                  normRect.width() * pageRect.width(),
                  normRect.height() * pageRect.height());
}

QPointF PdfOverlayWidget::toPagePoints(int pageIndex, const QPointF& screenPos) const {
    QRectF pageRect = getPageRect(pageIndex);
    if (pageRect.isEmpty()) return QPointF();
    QSizeF ptSize = m_document->pagePointSize(pageIndex);
    if (ptSize.isEmpty()) return QPointF();

    double scaleX = pageRect.width() / ptSize.width();
    double scaleY = pageRect.height() / ptSize.height();
    return QPointF((screenPos.x() - pageRect.left()) / scaleX,
                   (screenPos.y() - pageRect.top()) / scaleY);
}

QPointF PdfOverlayWidget::fromPagePoints(int pageIndex, const QPointF& pagePt) const {
    QRectF pageRect = getPageRect(pageIndex);
    if (pageRect.isEmpty()) return QPointF();
    QSizeF ptSize = m_document->pagePointSize(pageIndex);
    if (ptSize.isEmpty()) return QPointF();

    double scaleX = pageRect.width() / ptSize.width();
    double scaleY = pageRect.height() / ptSize.height();
    return QPointF(pageRect.left() + pagePt.x() * scaleX,
                   pageRect.top() + pagePt.y() * scaleY);
}

QPointF PdfOverlayWidget::snapToNearestText(int pageIndex, const QPointF& pagePt) const {
    if (!m_document || pageIndex < 0 || pageIndex >= m_document->pageCount()) return pagePt;
    auto all = m_document->getAllText(pageIndex);
    const auto& bounds = all.bounds();
    if (bounds.isEmpty()) return pagePt;

    qreal minDist = 1e9;
    QPointF bestPoint = pagePt;

    for (const auto& poly : bounds) {
        QRectF r = poly.boundingRect();
        if (r.contains(pagePt)) {
            return pagePt;
        }
        qreal cx = qBound(r.left(), pagePt.x(), r.right());
        qreal cy = qBound(r.top(), pagePt.y(), r.bottom());
        qreal dist = QLineF(pagePt, QPointF(cx, cy)).length();
        if (dist < minDist) {
            minDist = dist;
            bestPoint = QPointF(cx, cy);
        }
    }
    if (minDist < 80.0) {
        return bestPoint;
    }
    return pagePt;
}

int PdfOverlayWidget::findClosestPage(const QPointF& pos) const {
    if (!m_document || m_document->status() != QPdfDocument::Status::Ready) return -1;
    int count = m_document->pageCount();
    if (count == 0) return -1;

    int direct = pageAtPos(pos);
    if (direct >= 0) return direct;

    QRectF r0 = getPageRect(0);
    if (!r0.isEmpty() && pos.y() < r0.top()) return 0;

    QRectF rLast = getPageRect(count - 1);
    if (!rLast.isEmpty() && pos.y() > rLast.bottom()) return count - 1;

    double minDist = 1e9;
    int bestPage = 0;
    for (int i = 0; i < count; ++i) {
        QRectF pr = getPageRect(i);
        if (pr.isEmpty()) continue;
        double dist = 0.0;
        if (pos.y() < pr.top()) {
            dist = pr.top() - pos.y();
        } else if (pos.y() > pr.bottom()) {
            dist = pos.y() - pr.bottom();
        } else {
            return i;
        }
        if (dist < minDist) {
            minDist = dist;
            bestPage = i;
        }
    }
    return bestPage;
}

void PdfOverlayWidget::updateMultiPageSelection(const QPointF& screenCurrent) {
    if (!m_document || m_startPage < 0 || m_startPage >= m_document->pageCount()) {
        return;
    }

    int curPage = findClosestPage(screenCurrent);
    if (curPage < 0 || curPage >= m_document->pageCount()) {
        return;
    }

    QSizeF curPtSize = m_document->pagePointSize(curPage);
    if (curPtSize.isEmpty()) return;

    QPointF curPt = toPagePoints(curPage, screenCurrent);
    curPt.setX(qBound(0.0, curPt.x(), curPtSize.width()));
    curPt.setY(qBound(0.0, curPt.y(), curPtSize.height()));

    m_endPage = curPage;
    m_endPagePt = curPt;

    m_selectionBoundsMap.clear();
    m_selectedText.clear();

    if (m_startPage == m_endPage) {
        bool forward = (m_startPagePt.y() < m_endPagePt.y() - 2.0) ||
                       (qAbs(m_startPagePt.y() - m_endPagePt.y()) <= 2.0 && m_startPagePt.x() <= m_endPagePt.x());
        QPointF p1 = forward ? m_startPagePt : m_endPagePt;
        QPointF p2 = forward ? m_endPagePt : m_startPagePt;

        auto sel = m_document->getSelection(m_startPage, p1, p2);
        if (!sel.isValid() || sel.text().isEmpty()) {
            QPointF s1 = snapToNearestText(m_startPage, p1);
            QPointF s2 = snapToNearestText(m_startPage, p2);
            sel = m_document->getSelection(m_startPage, s1, s2);
        }

        if (sel.isValid() && !sel.text().isEmpty()) {
            m_selectedText = sel.text();
            m_selectionBoundsMap[m_startPage] = sel.bounds();
        }
    } else if (m_startPage < m_endPage) {
        // Forward multi-page selection
        QStringList textParts;
        QSizeF startPtSize = m_document->pagePointSize(m_startPage);

        auto selStart = m_document->getSelection(m_startPage, m_startPagePt, QPointF(startPtSize.width(), startPtSize.height()));
        if (!selStart.isValid() || selStart.text().isEmpty()) {
            QPointF s1 = snapToNearestText(m_startPage, m_startPagePt);
            selStart = m_document->getSelection(m_startPage, s1, QPointF(startPtSize.width(), startPtSize.height()));
        }
        if (selStart.isValid() && !selStart.text().isEmpty()) {
            m_selectionBoundsMap[m_startPage] = selStart.bounds();
            textParts.append(selStart.text());
        }

        for (int p = m_startPage + 1; p < m_endPage; ++p) {
            auto selMid = m_document->getAllText(p);
            if (selMid.isValid() && !selMid.text().isEmpty()) {
                m_selectionBoundsMap[p] = selMid.bounds();
                textParts.append(selMid.text());
            }
        }

        auto selEnd = m_document->getSelection(m_endPage, QPointF(0, 0), m_endPagePt);
        if (!selEnd.isValid() || selEnd.text().isEmpty()) {
            QPointF s2 = snapToNearestText(m_endPage, m_endPagePt);
            selEnd = m_document->getSelection(m_endPage, QPointF(0, 0), s2);
        }
        if (selEnd.isValid() && !selEnd.text().isEmpty()) {
            m_selectionBoundsMap[m_endPage] = selEnd.bounds();
            textParts.append(selEnd.text());
        }

        m_selectedText = textParts.join(QStringLiteral("\n\n"));
    } else {
        // Backward multi-page selection
        QStringList textParts;
        QSizeF endPtSize = m_document->pagePointSize(m_endPage);

        auto selEnd = m_document->getSelection(m_endPage, m_endPagePt, QPointF(endPtSize.width(), endPtSize.height()));
        if (!selEnd.isValid() || selEnd.text().isEmpty()) {
            QPointF s1 = snapToNearestText(m_endPage, m_endPagePt);
            selEnd = m_document->getSelection(m_endPage, s1, QPointF(endPtSize.width(), endPtSize.height()));
        }
        if (selEnd.isValid() && !selEnd.text().isEmpty()) {
            m_selectionBoundsMap[m_endPage] = selEnd.bounds();
            textParts.append(selEnd.text());
        }

        for (int p = m_endPage + 1; p < m_startPage; ++p) {
            auto selMid = m_document->getAllText(p);
            if (selMid.isValid() && !selMid.text().isEmpty()) {
                m_selectionBoundsMap[p] = selMid.bounds();
                textParts.append(selMid.text());
            }
        }

        auto selStart = m_document->getSelection(m_startPage, QPointF(0, 0), m_startPagePt);
        if (!selStart.isValid() || selStart.text().isEmpty()) {
            QPointF s2 = snapToNearestText(m_startPage, m_startPagePt);
            selStart = m_document->getSelection(m_startPage, QPointF(0, 0), s2);
        }
        if (selStart.isValid() && !selStart.text().isEmpty()) {
            m_selectionBoundsMap[m_startPage] = selStart.bounds();
            textParts.append(selStart.text());
        }

        m_selectedText = textParts.join(QStringLiteral("\n\n"));
    }
}

void PdfOverlayWidget::setSearchMatches(const QList<QPair<int, QRectF>>& matches, int activeIndex) {
    m_searchMatches = matches;
    m_activeSearchIndex = activeIndex;
    update();
}

void PdfOverlayWidget::clearSearchMatches() {
    m_searchMatches.clear();
    m_activeSearchIndex = -1;
    update();
}

void PdfOverlayWidget::mousePressEvent(QMouseEvent* event) {
    if (event->button() == Qt::LeftButton) {
        int page = pageAtPos(event->position());
        if (page >= 0) {
            setFocus();

            // Ctrl + Click = Backward SyncTeX jump
            if (event->modifiers() & Qt::ControlModifier) {
                QRectF pageRect = getPageRect(page);
                QSizeF ptSize = m_document->pagePointSize(page);
                if (!pageRect.isEmpty() && !ptSize.isEmpty()) {
                    double scaleX = pageRect.width() / ptSize.width();
                    double scaleY = pageRect.height() / ptSize.height();
                    double localX = (event->position().x() - pageRect.left()) / scaleX;
                    double localY = (event->position().y() - pageRect.top()) / scaleY;
                    emit syncBackwardRequested(page + 1, localX, localY);
                    return;
                }
            }

            // Eraser Tool
            if (m_currentTool == PdfTool::Eraser) {
                QPointF normClick = toNormalized(page, event->position());
                for (int i = m_annotations.size() - 1; i >= 0; --i) {
                    const auto& ann = m_annotations[i];
                    if (ann.page != page) continue;

                    if (ann.type == AnnotationType::Highlight || ann.type == AnnotationType::Underline || ann.type == AnnotationType::Note) {
                        if (ann.normRect.adjusted(-0.02, -0.02, 0.02, 0.02).contains(normClick)) {
                            m_annotations.removeAt(i);
                            update();
                            emit annotationsChanged();
                            return;
                        }
                    } else if (ann.type == AnnotationType::Freehand) {
                        for (const auto& pt : ann.normPoints) {
                            if (QLineF(pt, normClick).length() < 0.03) {
                                m_annotations.removeAt(i);
                                update();
                                emit annotationsChanged();
                                return;
                            }
                        }
                    }
                }
                return;
            }

            // Note Tool
            if (m_currentTool == PdfTool::Note) {
                QPointF normClick = toNormalized(page, event->position());
                for (auto& ann : m_annotations) {
                    if (ann.page == page && ann.type == AnnotationType::Note) {
                        if (QLineF(toScreen(page, ann.normRect.topLeft()), event->position()).length() < 18) {
                            ann.isNoteOpen = !ann.isNoteOpen;
                            update();
                            return;
                        }
                    }
                }
            }

            // Annotation Drawing Tools
            if (m_currentTool == PdfTool::Highlight || m_currentTool == PdfTool::Pen || m_currentTool == PdfTool::Underline || m_currentTool == PdfTool::Note) {
                clearSelection();
                m_isInteracting = true;
                m_interactionPage = page;
                m_pressPos = event->position();
                m_currentPos = event->position();
                m_activeNormStroke.clear();
                m_activeNormStroke.append(toNormalized(page, event->position()));
                update();
                return;
            }

            // Pointer or TextSelect Tool -> Interactive Text Selection
            if (m_currentTool == PdfTool::Pointer || m_currentTool == PdfTool::TextSelect) {
                m_isSelectingText = true;
                m_startPage = page;
                m_startPagePt = toPagePoints(page, event->position());
                m_endPage = page;
                m_endPagePt = m_startPagePt;
                m_lastMousePos = event->position();
                m_selectedText.clear();
                m_selectionBoundsMap.clear();
                update();
                return;
            }
        } else {
            // Clicked outside pages
            clearSelection();
        }
    }
    QWidget::mousePressEvent(event);
}

void PdfOverlayWidget::mouseMoveEvent(QMouseEvent* event) {
    // 1. Text Selection in progress
    if (m_isSelectingText && m_startPage >= 0) {
        m_lastMousePos = event->position();
        updateMultiPageSelection(m_lastMousePos);

        int topThreshold = 40;
        int bottomThreshold = height() - 40;
        if (m_lastMousePos.y() < topThreshold || m_lastMousePos.y() > bottomThreshold) {
            if (m_autoScrollTimer && !m_autoScrollTimer->isActive()) {
                m_autoScrollTimer->start();
            }
        }

        update();
        return;
    }

    // 2. Annotation drawing in progress
    if (m_isInteracting && m_interactionPage >= 0) {
        m_currentPos = event->position();
        if (m_currentTool == PdfTool::Pen) {
            m_activeNormStroke.append(toNormalized(m_interactionPage, event->position()));
        }
        update();
        return;
    }

    // 3. Hovering with Pointer or TextSelect -> Dynamic I-Beam cursor over text
    if (m_currentTool == PdfTool::Pointer || m_currentTool == PdfTool::TextSelect) {
        int page = pageAtPos(event->position());
        if (page >= 0 && m_document && m_document->status() == QPdfDocument::Status::Ready) {
            QPointF pt = toPagePoints(page, event->position());
            auto all = m_document->getAllText(page);
            bool overText = false;
            for (const auto& poly : all.bounds()) {
                if (poly.boundingRect().adjusted(-2, -2, 2, 2).contains(pt)) {
                    overText = true;
                    break;
                }
            }
            setCursor(overText ? Qt::IBeamCursor : Qt::ArrowCursor);
        } else {
            setCursor(Qt::ArrowCursor);
        }
    }

    QWidget::mouseMoveEvent(event);
}

void PdfOverlayWidget::mouseReleaseEvent(QMouseEvent* event) {
    // 1. Complete Text Selection
    if (m_isSelectingText && m_startPage >= 0) {
        m_isSelectingText = false;
        if (m_autoScrollTimer) {
            m_autoScrollTimer->stop();
        }
        m_lastMousePos = event->position();
        updateMultiPageSelection(m_lastMousePos);

        if (!m_selectedText.isEmpty()) {
            QGuiApplication::clipboard()->setText(m_selectedText);
            emit textSelected(m_selectedText);
        }
        update();
        return;
    }

    // 2. Complete Annotation Creation
    if (m_isInteracting && m_interactionPage >= 0) {
        m_currentPos = event->position();
        int page = m_interactionPage;
        QPointF p1 = toNormalized(page, m_pressPos);
        QPointF p2 = toNormalized(page, m_currentPos);
        QRectF box(QPointF(qMin(p1.x(), p2.x()), qMin(p1.y(), p2.y())),
                   QPointF(qMax(p1.x(), p2.x()), qMax(p1.y(), p2.y())));

        if (m_currentTool == PdfTool::Highlight) {
            if (box.width() > 0.005 && box.height() > 0.005) {
                PdfAnnotation ann;
                ann.id = QUuid::createUuid().toString();
                ann.page = page;
                ann.type = AnnotationType::Highlight;
                ann.color = m_activeColor;
                ann.normRect = box;
                ann.timestamp = QDateTime::currentDateTime();
                m_annotations.append(ann);
                emit annotationsChanged();
            }
        } else if (m_currentTool == PdfTool::Pen) {
            if (m_activeNormStroke.size() > 1) {
                PdfAnnotation ann;
                ann.id = QUuid::createUuid().toString();
                ann.page = page;
                ann.type = AnnotationType::Freehand;
                ann.color = m_activeColor;
                ann.strokeWidth = m_penWidth;
                ann.normPoints = m_activeNormStroke;
                ann.timestamp = QDateTime::currentDateTime();
                m_annotations.append(ann);
                emit annotationsChanged();
            }
        } else if (m_currentTool == PdfTool::Underline) {
            if (qAbs(p2.x() - p1.x()) > 0.01) {
                PdfAnnotation ann;
                ann.id = QUuid::createUuid().toString();
                ann.page = page;
                ann.type = AnnotationType::Underline;
                ann.color = m_activeColor;
                ann.strokeWidth = m_penWidth;
                ann.normRect = QRectF(qMin(p1.x(), p2.x()), qMax(p1.y(), p2.y()), qAbs(p2.x() - p1.x()), 0.003);
                ann.timestamp = QDateTime::currentDateTime();
                m_annotations.append(ann);
                emit annotationsChanged();
            }
        } else if (m_currentTool == PdfTool::Note) {
            bool ok = false;
            QString note = QInputDialog::getMultiLineText(this, QStringLiteral("Add PDF Note"),
                                                          QStringLiteral("Note comment:"), QString(), &ok);
            if (ok && !note.trimmed().isEmpty()) {
                PdfAnnotation ann;
                ann.id = QUuid::createUuid().toString();
                ann.page = page;
                ann.type = AnnotationType::Note;
                ann.color = m_activeColor;
                ann.normRect = QRectF(p2.x(), p2.y(), 0.03, 0.03);
                ann.noteText = note.trimmed();
                ann.isNoteOpen = true;
                ann.timestamp = QDateTime::currentDateTime();
                m_annotations.append(ann);
                emit annotationsChanged();
            }
        }

        m_isInteracting = false;
        m_interactionPage = -1;
        m_activeNormStroke.clear();
        update();
        return;
    }
    QWidget::mouseReleaseEvent(event);
}

void PdfOverlayWidget::mouseDoubleClickEvent(QMouseEvent* event) {
    if (event->button() == Qt::LeftButton) {
        int page = pageAtPos(event->position());
        if (page >= 0) {
            // Ctrl + Double Click -> SyncTeX jump
            if (event->modifiers() & Qt::ControlModifier) {
                QRectF pageRect = getPageRect(page);
                QSizeF ptSize = m_document->pagePointSize(page);
                if (!pageRect.isEmpty() && !ptSize.isEmpty()) {
                    double scaleX = pageRect.width() / ptSize.width();
                    double scaleY = pageRect.height() / ptSize.height();
                    double localX = (event->position().x() - pageRect.left()) / scaleX;
                    double localY = (event->position().y() - pageRect.top()) / scaleY;
                    emit syncBackwardRequested(page + 1, localX, localY);
                    return;
                }
            }

            // Word Selection on Double Click
            if (m_currentTool == PdfTool::Pointer || m_currentTool == PdfTool::TextSelect) {
                QPointF pt = toPagePoints(page, event->position());
                auto all = m_document->getAllText(page);
                for (const auto& poly : all.bounds()) {
                    QRectF r = poly.boundingRect();
                    if (r.adjusted(-3, -3, 3, 3).contains(pt)) {
                        auto sel = m_document->getSelection(page, r.topLeft(), r.bottomRight());
                        if (sel.isValid() && !sel.text().isEmpty()) {
                            m_startPage = page;
                            m_startPagePt = r.topLeft();
                            m_endPage = page;
                            m_endPagePt = r.bottomRight();
                            m_selectionBoundsMap.clear();
                            m_selectionBoundsMap[page] = sel.bounds();
                            m_selectedText = sel.text();
                            QGuiApplication::clipboard()->setText(m_selectedText);
                            emit textSelected(m_selectedText);
                            update();
                            return;
                        }
                    }
                }

                // Double click in empty margin defaults to SyncTeX backward jump
                QRectF pageRect = getPageRect(page);
                QSizeF ptSize = m_document->pagePointSize(page);
                if (!pageRect.isEmpty() && !ptSize.isEmpty()) {
                    double scaleX = pageRect.width() / ptSize.width();
                    double scaleY = pageRect.height() / ptSize.height();
                    double localX = (event->position().x() - pageRect.left()) / scaleX;
                    double localY = (event->position().y() - pageRect.top()) / scaleY;
                    emit syncBackwardRequested(page + 1, localX, localY);
                    return;
                }
            }
        }
    }
    QWidget::mouseDoubleClickEvent(event);
}

void PdfOverlayWidget::keyPressEvent(QKeyEvent* event) {
    if (event->matches(QKeySequence::Copy) || (event->key() == Qt::Key_C && (event->modifiers() & Qt::ControlModifier))) {
        copySelectedText();
        event->accept();
        return;
    } else if (event->key() == Qt::Key_Escape) {
        clearSelection();
        event->accept();
        return;
    }
    QWidget::keyPressEvent(event);
}

void PdfOverlayWidget::contextMenuEvent(QContextMenuEvent* event) {
    if (!m_selectedText.isEmpty()) {
        QMenu menu(this);
        auto* copyAct = menu.addAction(QIcon(QStringLiteral(":/icons/file-generic.svg")), QStringLiteral("Copy (Ctrl+C)"));
        menu.addSeparator();
        auto* hlAct = menu.addAction(QIcon(QStringLiteral(":/icons/highlighter.svg")), QStringLiteral("Highlight Selection"));
        auto* ulAct = menu.addAction(QIcon(QStringLiteral(":/icons/underline.svg")), QStringLiteral("Underline Selection"));
        menu.addSeparator();
        auto* clearAct = menu.addAction(QStringLiteral("Deselect"));

        QAction* selected = menu.exec(event->globalPos());
        if (selected == copyAct) {
            copySelectedText();
        } else if (selected == hlAct) {
            convertSelectionToHighlight();
        } else if (selected == ulAct) {
            convertSelectionToUnderline();
        } else if (selected == clearAct) {
            clearSelection();
        }
        event->accept();
        return;
    }
    QWidget::contextMenuEvent(event);
}

void PdfOverlayWidget::paintEvent(QPaintEvent* event) {
    Q_UNUSED(event);
    if (!m_document || m_document->status() != QPdfDocument::Status::Ready) return;

    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);

    // 1. Draw Saved Annotations
    for (const auto& ann : m_annotations) {
        QRectF pageRect = getPageRect(ann.page);
        if (pageRect.isEmpty() || !pageRect.intersects(rect())) continue;

        if (ann.type == AnnotationType::Highlight) {
            QRectF r = toScreenRect(ann.page, ann.normRect);
            painter.fillRect(r, ann.color);
            QColor borderCol = ann.color;
            borderCol.setAlpha(qMin(255, ann.color.alpha() + 80));
            painter.setPen(QPen(borderCol, 1));
            painter.drawRect(r);
        } else if (ann.type == AnnotationType::Freehand) {
            if (ann.normPoints.size() > 1) {
                QPainterPath path;
                path.moveTo(toScreen(ann.page, ann.normPoints.first()));
                for (int i = 1; i < ann.normPoints.size(); ++i) {
                    path.lineTo(toScreen(ann.page, ann.normPoints[i]));
                }
                QSizeF pts = m_document->pagePointSize(ann.page);
                double sc = (!pageRect.isEmpty() && !pts.isEmpty()) ? (pageRect.width() / pts.width()) : 1.0;
                QPen pen(ann.color, ann.strokeWidth * sc,
                         Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
                painter.strokePath(path, pen);
            }
        } else if (ann.type == AnnotationType::Underline) {
            QRectF r = toScreenRect(ann.page, ann.normRect);
            QSizeF pts = m_document->pagePointSize(ann.page);
            double sc = (!pageRect.isEmpty() && !pts.isEmpty()) ? (pageRect.width() / pts.width()) : 1.0;
            QPen pen(ann.color, ann.strokeWidth * sc,
                     Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
            painter.setPen(pen);
            painter.drawLine(r.bottomLeft(), r.bottomRight());
        } else if (ann.type == AnnotationType::Note) {
            QPointF p = toScreen(ann.page, ann.normRect.topLeft());
            painter.setPen(QPen(QColor(0, 0, 0, 150), 1));
            painter.setBrush(ann.color);
            painter.drawEllipse(p, 9, 9);
            painter.setPen(QColor(20, 20, 20));
            painter.setFont(QFont(QStringLiteral("Segoe UI"), 8, QFont::Bold));
            painter.drawText(QRectF(p.x() - 9, p.y() - 9, 18, 18), Qt::AlignCenter, QStringLiteral("📌"));

            if (ann.isNoteOpen && !ann.noteText.isEmpty()) {
                QRectF card(p.x() + 14, p.y() - 10, 180, 60);
                painter.setBrush(QColor(26, 26, 32, 235));
                painter.setPen(QPen(QColor(60, 60, 72), 1));
                painter.drawRoundedRect(card, 4, 4);

                painter.setPen(QColor(240, 240, 245));
                painter.setFont(QFont(QStringLiteral("Segoe UI"), 8));
                painter.drawText(card.adjusted(6, 6, -6, -6), Qt::TextWordWrap, ann.noteText);
            }
        }
    }

    // 2. Draw In-Document Search Matches
    for (int i = 0; i < m_searchMatches.size(); ++i) {
        int page = m_searchMatches[i].first;
        QRectF ptRect = m_searchMatches[i].second;
        QRectF pageRect = getPageRect(page);
        QSizeF ptSize = m_document->pagePointSize(page);
        if (pageRect.isEmpty() || ptSize.isEmpty()) continue;

        double scaleX = pageRect.width() / ptSize.width();
        double scaleY = pageRect.height() / ptSize.height();
        QRectF screenRect(pageRect.left() + ptRect.x() * scaleX,
                          pageRect.top() + ptRect.y() * scaleY,
                          ptRect.width() * scaleX,
                          ptRect.height() * scaleY);

        bool isActive = (i == m_activeSearchIndex);
        QColor matchColor = isActive ? QColor(255, 140, 0, 180) : QColor(255, 235, 59, 130);
        painter.fillRect(screenRect, matchColor);
        painter.setPen(QPen(isActive ? QColor(255, 255, 255) : QColor(220, 180, 0), isActive ? 2 : 1));
        painter.drawRect(screenRect);
    }

    // 3. Draw Active Text Selection (Pixel-Perfect High-Contrast Blue Highlight)
    for (auto it = m_selectionBoundsMap.begin(); it != m_selectionBoundsMap.end(); ++it) {
        int page = it.key();
        const auto& bounds = it.value();
        QRectF pageRect = getPageRect(page);
        QSizeF ptSize = m_document->pagePointSize(page);
        if (pageRect.isEmpty() || ptSize.isEmpty() || bounds.isEmpty()) continue;

        double scaleX = pageRect.width() / ptSize.width();
        double scaleY = pageRect.height() / ptSize.height();

        painter.setBrush(QColor(40, 130, 245, 95));
        painter.setPen(QPen(QColor(40, 130, 245, 180), 1));

        for (const auto& poly : bounds) {
            QRectF r = poly.boundingRect();
            QRectF screenRect(pageRect.left() + r.x() * scaleX,
                              pageRect.top() + r.y() * scaleY,
                              r.width() * scaleX,
                              r.height() * scaleY);
            painter.fillRect(screenRect, QColor(40, 130, 245, 95));
            painter.drawRect(screenRect);
        }
    }

    // 4. Draw Active Interaction Previews
    if (m_isInteracting && m_interactionPage >= 0) {
        if (m_currentTool == PdfTool::Highlight) {
            QRectF r(QPointF(qMin(m_pressPos.x(), m_currentPos.x()), qMin(m_pressPos.y(), m_currentPos.y())),
                     QPointF(qMax(m_pressPos.x(), m_currentPos.x()), qMax(m_pressPos.y(), m_currentPos.y())));
            painter.fillRect(r, m_activeColor);
            painter.setPen(QPen(m_activeColor.darker(120), 1, Qt::DashLine));
            painter.drawRect(r);
        } else if (m_currentTool == PdfTool::Pen) {
            if (m_activeNormStroke.size() > 1) {
                QPainterPath path;
                path.moveTo(toScreen(m_interactionPage, m_activeNormStroke.first()));
                for (int i = 1; i < m_activeNormStroke.size(); ++i) {
                    path.lineTo(toScreen(m_interactionPage, m_activeNormStroke[i]));
                }
                QRectF pr = getPageRect(m_interactionPage);
                QSizeF pts = m_document->pagePointSize(m_interactionPage);
                double sc = (!pr.isEmpty() && !pts.isEmpty()) ? (pr.width() / pts.width()) : 1.0;
                QPen pen(m_activeColor, m_penWidth * sc,
                         Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
                painter.strokePath(path, pen);
            }
        } else if (m_currentTool == PdfTool::Underline) {
            QRectF pr = getPageRect(m_interactionPage);
            QSizeF pts = m_document->pagePointSize(m_interactionPage);
            double sc = (!pr.isEmpty() && !pts.isEmpty()) ? (pr.width() / pts.width()) : 1.0;
            QPen pen(m_activeColor, m_penWidth * sc, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
            painter.setPen(pen);
            painter.drawLine(QPointF(m_pressPos.x(), m_currentPos.y()),
                             QPointF(m_currentPos.x(), m_currentPos.y()));
        }
    }
}
