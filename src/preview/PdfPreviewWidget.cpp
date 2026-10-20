#include "PdfPreviewWidget.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QMouseEvent>
#include <QDesktopServices>
#include <QUrl>
#include <QFileInfo>
#include <QPdfPageNavigator>
#include <QFrame>
#include <QBuffer>
#include <QFile>

PdfPreviewWidget::PdfPreviewWidget(QWidget* parent)
    : QWidget(parent)
    , m_document(new QPdfDocument(this))
    , m_pdfView(new QPdfView(this))
{
    setupUi();
    connect(m_document, &QPdfDocument::statusChanged, this, [this](QPdfDocument::Status status) {
        if (status == QPdfDocument::Status::Ready) {
            updatePageLabel();
            if (m_fitWidthMode) {
                applyFitWidth();
            } else if (m_fitPageMode) {
                applyFitPage();
            }
        }
    });
}

PdfPreviewWidget::~PdfPreviewWidget() {
    if (m_document) {
        m_document->close();
    }
    if (m_pdfBuffer) {
        m_pdfBuffer->close();
    }
}

void PdfPreviewWidget::setupUi() {
    setMinimumWidth(0);

    auto* mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(0, 0, 0, 0);
    mainLayout->setSpacing(0);

    // PDF View configuration
    m_pdfView->setMinimumWidth(0);
    m_pdfView->setDocument(m_document);
    m_pdfView->setPageMode(QPdfView::PageMode::MultiPage);
    m_pdfView->setZoomMode(QPdfView::ZoomMode::Custom);
    m_pdfView->setObjectName(QStringLiteral("pdfView"));

    // Prevent vertical scrollbar jitter loop
    m_pdfView->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOn);
    m_pdfView->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);

    // Debounce timer for smooth, jitter-free resizing
    m_resizeDebounceTimer.setSingleShot(true);
    m_resizeDebounceTimer.setInterval(40);
    connect(&m_resizeDebounceTimer, &QTimer::timeout, this, &PdfPreviewWidget::onResizeDebounceTimeout);

    // Event filter for double click (backward SyncTeX)
    m_pdfView->viewport()->installEventFilter(this);

    if (m_pdfView->pageNavigator()) {
        connect(m_pdfView->pageNavigator(), &QPdfPageNavigator::currentPageChanged, 
                this, &PdfPreviewWidget::updatePageLabel);
    }

    mainLayout->addWidget(m_pdfView);

    // Floating Glassmorphic Control Bar
    m_floatingBar = new QWidget(this);
    m_floatingBar->setObjectName(QStringLiteral("pdfFloatingBar"));

    auto* barLayout = new QHBoxLayout(m_floatingBar);
    barLayout->setContentsMargins(8, 4, 8, 4);
    barLayout->setSpacing(6);

    // Zoom Out Button
    auto* btnZoomOut = new QPushButton(m_floatingBar);
    btnZoomOut->setIcon(QIcon(QStringLiteral(":/icons/zoom-out.svg")));
    btnZoomOut->setIconSize(QSize(14, 14));
    btnZoomOut->setFixedSize(26, 26);
    btnZoomOut->setToolTip(QStringLiteral("Zoom Out"));
    btnZoomOut->setObjectName(QStringLiteral("pdfBtn"));
    connect(btnZoomOut, &QPushButton::clicked, this, &PdfPreviewWidget::zoomOut);
    barLayout->addWidget(btnZoomOut);

    // Zoom Label (clickable to reset 100%)
    m_zoomLabel = new QLabel(QStringLiteral("100%"), m_floatingBar);
    m_zoomLabel->setObjectName(QStringLiteral("pdfZoomLabel"));
    m_zoomLabel->setCursor(Qt::PointingHandCursor);
    m_zoomLabel->setToolTip(QStringLiteral("Click to Reset 100%"));
    barLayout->addWidget(m_zoomLabel);

    // Zoom In Button
    auto* btnZoomIn = new QPushButton(m_floatingBar);
    btnZoomIn->setIcon(QIcon(QStringLiteral(":/icons/zoom-in.svg")));
    btnZoomIn->setIconSize(QSize(14, 14));
    btnZoomIn->setFixedSize(26, 26);
    btnZoomIn->setToolTip(QStringLiteral("Zoom In"));
    btnZoomIn->setObjectName(QStringLiteral("pdfBtn"));
    connect(btnZoomIn, &QPushButton::clicked, this, &PdfPreviewWidget::zoomIn);
    barLayout->addWidget(btnZoomIn);

    // Separator
    auto* sep1 = new QFrame(m_floatingBar);
    sep1->setFrameShape(QFrame::VLine);
    sep1->setObjectName(QStringLiteral("pdfSeparator"));
    barLayout->addWidget(sep1);

    // Fit Width
    auto* btnFitWidth = new QPushButton(m_floatingBar);
    btnFitWidth->setIcon(QIcon(QStringLiteral(":/icons/fit-width.svg")));
    btnFitWidth->setIconSize(QSize(14, 14));
    btnFitWidth->setFixedSize(26, 26);
    btnFitWidth->setToolTip(QStringLiteral("Fit to Width"));
    btnFitWidth->setObjectName(QStringLiteral("pdfBtn"));
    connect(btnFitWidth, &QPushButton::clicked, this, &PdfPreviewWidget::zoomFitWidth);
    barLayout->addWidget(btnFitWidth);

    // Fit Page
    auto* btnFitPage = new QPushButton(m_floatingBar);
    btnFitPage->setIcon(QIcon(QStringLiteral(":/icons/fit-page.svg")));
    btnFitPage->setIconSize(QSize(14, 14));
    btnFitPage->setFixedSize(26, 26);
    btnFitPage->setToolTip(QStringLiteral("Fit to Page"));
    btnFitPage->setObjectName(QStringLiteral("pdfBtn"));
    connect(btnFitPage, &QPushButton::clicked, this, &PdfPreviewWidget::zoomFitPage);
    barLayout->addWidget(btnFitPage);

    // Separator
    auto* sep2 = new QFrame(m_floatingBar);
    sep2->setFrameShape(QFrame::VLine);
    sep2->setObjectName(QStringLiteral("pdfSeparator"));
    barLayout->addWidget(sep2);

    // Page Indicator
    m_pageLabel = new QLabel(QStringLiteral("Page 1 of 1"), m_floatingBar);
    m_pageLabel->setObjectName(QStringLiteral("pdfPageLabel"));
    barLayout->addWidget(m_pageLabel);

    // Separator
    auto* sep3 = new QFrame(m_floatingBar);
    sep3->setFrameShape(QFrame::VLine);
    sep3->setObjectName(QStringLiteral("pdfSeparator"));
    barLayout->addWidget(sep3);

    // External Reader Button
    auto* btnExternal = new QPushButton(m_floatingBar);
    btnExternal->setIcon(QIcon(QStringLiteral(":/icons/external.svg")));
    btnExternal->setIconSize(QSize(14, 14));
    btnExternal->setFixedSize(26, 26);
    btnExternal->setToolTip(QStringLiteral("Open in System PDF Viewer"));
    btnExternal->setObjectName(QStringLiteral("pdfBtn"));
    connect(btnExternal, &QPushButton::clicked, [this]() {
        if (!m_pdfPath.isEmpty()) {
            QDesktopServices::openUrl(QUrl::fromLocalFile(m_pdfPath));
        }
    });
    barLayout->addWidget(btnExternal);

    m_floatingBar->adjustSize();
    repositionFloatingBar();
}

void PdfPreviewWidget::resizeEvent(QResizeEvent* event) {
    QWidget::resizeEvent(event);
    repositionFloatingBar();

    if (m_fitWidthMode || m_fitPageMode) {
        m_resizeDebounceTimer.start(40);
    }
}

void PdfPreviewWidget::repositionFloatingBar() {
    if (!m_floatingBar) return;
    if (width() < 160) {
        m_floatingBar->hide();
        return;
    }
    if (!m_floatingBar->isVisible()) {
        m_floatingBar->show();
    }
    int barW = m_floatingBar->sizeHint().width();
    int barH = m_floatingBar->sizeHint().height();
    int x = (width() - barW) / 2;
    int y = 14;
    m_floatingBar->setGeometry(qMax(8, x), y, barW, barH);
}

void PdfPreviewWidget::onResizeDebounceTimeout() {
    if (m_fitWidthMode) {
        applyFitWidth();
    } else if (m_fitPageMode) {
        applyFitPage();
    }
}

void PdfPreviewWidget::applyFitWidth() {
    if (!m_document || m_document->status() != QPdfDocument::Status::Ready || m_document->pageCount() == 0) {
        return;
    }
    // Calculate the exact fitted zoom factor from QPdfView then freeze it in Custom mode
    m_pdfView->setZoomMode(QPdfView::ZoomMode::FitToWidth);
    m_zoomFactor = m_pdfView->zoomFactor();
    m_pdfView->setZoomMode(QPdfView::ZoomMode::Custom);
    m_pdfView->setZoomFactor(m_zoomFactor);
    m_zoomLabel->setText(QStringLiteral("Fit"));
}

void PdfPreviewWidget::applyFitPage() {
    if (!m_document || m_document->status() != QPdfDocument::Status::Ready || m_document->pageCount() == 0) {
        return;
    }
    m_pdfView->setZoomMode(QPdfView::ZoomMode::FitInView);
    m_zoomFactor = m_pdfView->zoomFactor();
    m_pdfView->setZoomMode(QPdfView::ZoomMode::Custom);
    m_pdfView->setZoomFactor(m_zoomFactor);
    m_zoomLabel->setText(QStringLiteral("Page"));
}

bool PdfPreviewWidget::loadPdf(const QString& pdfPath) {
    m_pdfPath = pdfPath;

    QFile file(pdfPath);
    if (!file.open(QIODevice::ReadOnly)) {
        return false;
    }
    m_pdfData = file.readAll();
    file.close(); // Immediately unlock file on disk!

    if (m_pdfBuffer) {
        m_pdfBuffer->close();
        delete m_pdfBuffer;
        m_pdfBuffer = nullptr;
    }

    m_pdfBuffer = new QBuffer(&m_pdfData, this);
    m_pdfBuffer->open(QIODevice::ReadOnly);

    m_document->load(m_pdfBuffer);
    if (m_document->status() == QPdfDocument::Status::Ready) {
        updatePageLabel();
        if (m_fitWidthMode) {
            applyFitWidth();
        } else if (m_fitPageMode) {
            applyFitPage();
        }
    }
    return true;
}

void PdfPreviewWidget::updatePageLabel() {
    int cur = 1;
    if (m_pdfView->pageNavigator()) {
        cur = m_pdfView->pageNavigator()->currentPage() + 1;
    }
    int total = qMax(1, m_document->pageCount());
    m_pageLabel->setText(QStringLiteral("Page %1 of %2").arg(cur).arg(total));
    m_floatingBar->adjustSize();
    repositionFloatingBar();
}

void PdfPreviewWidget::zoomIn() {
    m_fitWidthMode = false;
    m_fitPageMode = false;
    m_pdfView->setZoomMode(QPdfView::ZoomMode::Custom);
    m_zoomFactor = qMin(3.0, m_pdfView->zoomFactor() * 1.15);
    m_pdfView->setZoomFactor(m_zoomFactor);
    m_zoomLabel->setText(QStringLiteral("%1%").arg(qRound(m_zoomFactor * 100)));
}

void PdfPreviewWidget::zoomOut() {
    m_fitWidthMode = false;
    m_fitPageMode = false;
    m_pdfView->setZoomMode(QPdfView::ZoomMode::Custom);
    m_zoomFactor = qMax(0.2, m_pdfView->zoomFactor() / 1.15);
    m_pdfView->setZoomFactor(m_zoomFactor);
    m_zoomLabel->setText(QStringLiteral("%1%").arg(qRound(m_zoomFactor * 100)));
}

void PdfPreviewWidget::zoomReset() {
    m_fitWidthMode = false;
    m_fitPageMode = false;
    m_pdfView->setZoomMode(QPdfView::ZoomMode::Custom);
    m_zoomFactor = 1.0;
    m_pdfView->setZoomFactor(1.0);
    m_zoomLabel->setText(QStringLiteral("100%"));
}

void PdfPreviewWidget::zoomFitWidth() {
    m_fitWidthMode = true;
    m_fitPageMode = false;
    applyFitWidth();
}

void PdfPreviewWidget::zoomFitPage() {
    m_fitWidthMode = false;
    m_fitPageMode = true;
    applyFitPage();
}

void PdfPreviewWidget::highlightSyncLocation(const SyncLocation& loc) {
    if (!m_document || m_document->status() != QPdfDocument::Status::Ready) return;

    int pageIndex = qMax(0, loc.page - 1);
    if (m_pdfView->pageNavigator()) {
        m_pdfView->pageNavigator()->jump(pageIndex, QPointF(loc.x, loc.y));
    }
    updatePageLabel();
}

bool PdfPreviewWidget::eventFilter(QObject* watched, QEvent* event) {
    if (watched == m_pdfView->viewport() && event->type() == QEvent::MouseButtonDblClick) {
        auto* mouseEvent = static_cast<QMouseEvent*>(event);
        if (mouseEvent->button() == Qt::LeftButton) {
            int page = 1;
            if (m_pdfView->pageNavigator()) {
                page = m_pdfView->pageNavigator()->currentPage() + 1;
            }
            double scale = m_pdfView->zoomFactor() > 0 ? m_pdfView->zoomFactor() : 1.0;
            double x = mouseEvent->position().x() / scale;
            double y = mouseEvent->position().y() / scale;
            emit syncBackwardRequested(page, x, y);
            return true;
        }
    }
    return QWidget::eventFilter(watched, event);
}
