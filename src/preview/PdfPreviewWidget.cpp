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
#include <QFileDialog>
#include <QMessageBox>
#include <QPainter>
#include <QPainterPath>
#include <QStyle>
#include <QShortcut>
#include <QPdfWriter>

PdfPreviewWidget::PdfPreviewWidget(QWidget* parent)
    : QWidget(parent)
    , m_document(new QPdfDocument(this))
    , m_pdfView(new QPdfView(this))
    , m_searchModel(new QPdfSearchModel(this))
{
    m_searchModel->setDocument(m_document);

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

    connect(m_searchModel, &QPdfSearchModel::countChanged, this, &PdfPreviewWidget::updateSearchMatches);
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
    setObjectName(QStringLiteral("pdfPreviewWidget"));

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

    // Interactive Annotation Overlay
    m_overlay = new PdfOverlayWidget(m_pdfView, m_document, m_pdfView->viewport());
    m_overlay->setGeometry(m_pdfView->viewport()->rect());
    connect(m_overlay, &PdfOverlayWidget::syncBackwardRequested, this, &PdfPreviewWidget::syncBackwardRequested);

    auto* copyShortcut = new QShortcut(QKeySequence::Copy, this);
    connect(copyShortcut, &QShortcut::activated, this, [this]() {
        if (m_overlay) m_overlay->copySelectedText();
    });

    auto* scFind = new QShortcut(QKeySequence(Qt::CTRL | Qt::Key_F), this);
    scFind->setContext(Qt::WidgetWithChildrenShortcut);
    connect(scFind, &QShortcut::activated, this, &PdfPreviewWidget::toggleSearch);

    // Debounce timer for smooth resizing
    m_resizeDebounceTimer.setSingleShot(true);
    m_resizeDebounceTimer.setInterval(40);
    connect(&m_resizeDebounceTimer, &QTimer::timeout, this, &PdfPreviewWidget::onResizeDebounceTimeout);

    if (m_pdfView->pageNavigator()) {
        connect(m_pdfView->pageNavigator(), &QPdfPageNavigator::currentPageChanged, 
                this, &PdfPreviewWidget::updatePageLabel);
    }

    mainLayout->addWidget(m_pdfView);

    // 1. Floating Glassmorphic Pro PDF Control Bar
    m_floatingBar = new QWidget(this);
    m_floatingBar->setObjectName(QStringLiteral("pdfFloatingBar"));

    auto* barLayout = new QHBoxLayout(m_floatingBar);
    barLayout->setContentsMargins(8, 4, 8, 4);
    barLayout->setSpacing(4);

    // Zoom Controls
    auto* btnZoomOut = new QPushButton(m_floatingBar);
    btnZoomOut->setIcon(QIcon(QStringLiteral(":/icons/zoom-out.svg")));
    btnZoomOut->setIconSize(QSize(13, 13));
    btnZoomOut->setFixedSize(24, 24);
    btnZoomOut->setToolTip(QStringLiteral("Zoom Out"));
    btnZoomOut->setObjectName(QStringLiteral("pdfBtn"));
    connect(btnZoomOut, &QPushButton::clicked, this, &PdfPreviewWidget::zoomOut);
    barLayout->addWidget(btnZoomOut);

    m_zoomLabel = new QLabel(QStringLiteral("100%"), m_floatingBar);
    m_zoomLabel->setObjectName(QStringLiteral("pdfZoomLabel"));
    m_zoomLabel->setCursor(Qt::PointingHandCursor);
    m_zoomLabel->setToolTip(QStringLiteral("Click to Reset 100%"));
    barLayout->addWidget(m_zoomLabel);

    auto* btnZoomIn = new QPushButton(m_floatingBar);
    btnZoomIn->setIcon(QIcon(QStringLiteral(":/icons/zoom-in.svg")));
    btnZoomIn->setIconSize(QSize(13, 13));
    btnZoomIn->setFixedSize(24, 24);
    btnZoomIn->setToolTip(QStringLiteral("Zoom In"));
    btnZoomIn->setObjectName(QStringLiteral("pdfBtn"));
    connect(btnZoomIn, &QPushButton::clicked, this, &PdfPreviewWidget::zoomIn);
    barLayout->addWidget(btnZoomIn);

    auto* btnFitWidth = new QPushButton(m_floatingBar);
    btnFitWidth->setIcon(QIcon(QStringLiteral(":/icons/fit-width.svg")));
    btnFitWidth->setIconSize(QSize(13, 13));
    btnFitWidth->setFixedSize(24, 24);
    btnFitWidth->setToolTip(QStringLiteral("Fit to Width"));
    btnFitWidth->setObjectName(QStringLiteral("pdfBtn"));
    connect(btnFitWidth, &QPushButton::clicked, this, &PdfPreviewWidget::zoomFitWidth);
    barLayout->addWidget(btnFitWidth);

    auto* btnFitPage = new QPushButton(m_floatingBar);
    btnFitPage->setIcon(QIcon(QStringLiteral(":/icons/fit-page.svg")));
    btnFitPage->setIconSize(QSize(13, 13));
    btnFitPage->setFixedSize(24, 24);
    btnFitPage->setToolTip(QStringLiteral("Fit to Page"));
    btnFitPage->setObjectName(QStringLiteral("pdfBtn"));
    connect(btnFitPage, &QPushButton::clicked, this, &PdfPreviewWidget::zoomFitPage);
    barLayout->addWidget(btnFitPage);

    // Separator
    auto* sep1 = new QFrame(m_floatingBar);
    sep1->setFrameShape(QFrame::VLine);
    sep1->setObjectName(QStringLiteral("pdfSeparator"));
    barLayout->addWidget(sep1);

    // Page Navigation
    auto* btnPrevPage = new QPushButton(m_floatingBar);
    btnPrevPage->setIcon(QIcon(QStringLiteral(":/icons/chevron-up.svg")));
    btnPrevPage->setIconSize(QSize(12, 12));
    btnPrevPage->setFixedSize(22, 24);
    btnPrevPage->setToolTip(QStringLiteral("Previous Page"));
    btnPrevPage->setObjectName(QStringLiteral("pdfBtn"));
    connect(btnPrevPage, &QPushButton::clicked, [this]() {
        if (m_pdfView->pageNavigator()) {
            m_pdfView->pageNavigator()->jump(qMax(0, m_pdfView->pageNavigator()->currentPage() - 1), QPointF());
        }
    });
    barLayout->addWidget(btnPrevPage);

    m_pageLabel = new QLabel(QStringLiteral("1 / 1"), m_floatingBar);
    m_pageLabel->setObjectName(QStringLiteral("pdfPageLabel"));
    barLayout->addWidget(m_pageLabel);

    auto* btnNextPage = new QPushButton(m_floatingBar);
    btnNextPage->setIcon(QIcon(QStringLiteral(":/icons/chevron-down.svg")));
    btnNextPage->setIconSize(QSize(12, 12));
    btnNextPage->setFixedSize(22, 24);
    btnNextPage->setToolTip(QStringLiteral("Next Page"));
    btnNextPage->setObjectName(QStringLiteral("pdfBtn"));
    connect(btnNextPage, &QPushButton::clicked, [this]() {
        if (m_pdfView->pageNavigator()) {
            m_pdfView->pageNavigator()->jump(qMin(m_document->pageCount() - 1, m_pdfView->pageNavigator()->currentPage() + 1), QPointF());
        }
    });
    barLayout->addWidget(btnNextPage);

    // Separator
    auto* sep2 = new QFrame(m_floatingBar);
    sep2->setFrameShape(QFrame::VLine);
    sep2->setObjectName(QStringLiteral("pdfSeparator"));
    barLayout->addWidget(sep2);

    // 2. Annotation & Markup Tool Buttons
    m_btnPointer = new QPushButton(m_floatingBar);
    m_btnPointer->setIcon(QIcon(QStringLiteral(":/icons/pointer.svg")));
    m_btnPointer->setIconSize(QSize(13, 13));
    m_btnPointer->setFixedSize(24, 24);
    m_btnPointer->setToolTip(QStringLiteral("Pointer / SyncTeX Navigate"));
    m_btnPointer->setObjectName(QStringLiteral("pdfToolBtn"));
    connect(m_btnPointer, &QPushButton::clicked, this, [this]() { setPdfTool(PdfTool::Pointer); });
    barLayout->addWidget(m_btnPointer);

    m_btnHighlight = new QPushButton(m_floatingBar);
    m_btnHighlight->setIcon(QIcon(QStringLiteral(":/icons/highlighter.svg")));
    m_btnHighlight->setIconSize(QSize(13, 13));
    m_btnHighlight->setFixedSize(24, 24);
    m_btnHighlight->setToolTip(QStringLiteral("Highlight Area"));
    m_btnHighlight->setObjectName(QStringLiteral("pdfToolBtn"));
    connect(m_btnHighlight, &QPushButton::clicked, this, [this]() { setPdfTool(PdfTool::Highlight); });
    barLayout->addWidget(m_btnHighlight);

    m_btnPen = new QPushButton(m_floatingBar);
    m_btnPen->setIcon(QIcon(QStringLiteral(":/icons/pen.svg")));
    m_btnPen->setIconSize(QSize(13, 13));
    m_btnPen->setFixedSize(24, 24);
    m_btnPen->setToolTip(QStringLiteral("Freehand Pen / Ink Drawing"));
    m_btnPen->setObjectName(QStringLiteral("pdfToolBtn"));
    connect(m_btnPen, &QPushButton::clicked, this, [this]() { setPdfTool(PdfTool::Pen); });
    barLayout->addWidget(m_btnPen);

    m_btnUnderline = new QPushButton(m_floatingBar);
    m_btnUnderline->setIcon(QIcon(QStringLiteral(":/icons/underline.svg")));
    m_btnUnderline->setIconSize(QSize(13, 13));
    m_btnUnderline->setFixedSize(24, 24);
    m_btnUnderline->setToolTip(QStringLiteral("Underline Markup"));
    m_btnUnderline->setObjectName(QStringLiteral("pdfToolBtn"));
    connect(m_btnUnderline, &QPushButton::clicked, this, [this]() { setPdfTool(PdfTool::Underline); });
    barLayout->addWidget(m_btnUnderline);

    m_btnNote = new QPushButton(m_floatingBar);
    m_btnNote->setIcon(QIcon(QStringLiteral(":/icons/note.svg")));
    m_btnNote->setIconSize(QSize(13, 13));
    m_btnNote->setFixedSize(24, 24);
    m_btnNote->setToolTip(QStringLiteral("Drop Sticky Note 📌"));
    m_btnNote->setObjectName(QStringLiteral("pdfToolBtn"));
    connect(m_btnNote, &QPushButton::clicked, this, [this]() { setPdfTool(PdfTool::Note); });
    barLayout->addWidget(m_btnNote);

    m_btnEraser = new QPushButton(m_floatingBar);
    m_btnEraser->setIcon(QIcon(QStringLiteral(":/icons/eraser.svg")));
    m_btnEraser->setIconSize(QSize(13, 13));
    m_btnEraser->setFixedSize(24, 24);
    m_btnEraser->setToolTip(QStringLiteral("Eraser Tool (Click mark to delete)"));
    m_btnEraser->setObjectName(QStringLiteral("pdfToolBtn"));
    connect(m_btnEraser, &QPushButton::clicked, this, [this]() { setPdfTool(PdfTool::Eraser); });
    barLayout->addWidget(m_btnEraser);

    // Separator
    auto* sep3 = new QFrame(m_floatingBar);
    sep3->setFrameShape(QFrame::VLine);
    sep3->setObjectName(QStringLiteral("pdfSeparator"));
    barLayout->addWidget(sep3);

    // Quick Color Dot Selectors
    auto addColorDot = [this, barLayout](const QColor& color, const QString& tip) {
        auto* dot = new QPushButton(m_floatingBar);
        dot->setFixedSize(14, 14);
        dot->setToolTip(tip);
        dot->setStyleSheet(QStringLiteral("QPushButton { background-color: %1; border-radius: 7px; border: 1px solid rgba(255,255,255,0.3); } "
                                         "QPushButton:hover { border: 2px solid #FFFFFF; }")
                               .arg(color.name()));
        connect(dot, &QPushButton::clicked, this, [this, color]() {
            QColor withAlpha = color;
            withAlpha.setAlpha(120);
            setHighlightColor(withAlpha);
        });
        barLayout->addWidget(dot);
    };

    addColorDot(QColor(255, 199, 153), QStringLiteral("Peach (Theme Accent)"));
    addColorDot(QColor(255, 224, 194), QStringLiteral("Light Peach"));
    addColorDot(QColor(232, 158, 94), QStringLiteral("Warm Amber"));
    addColorDot(QColor(244, 244, 245), QStringLiteral("Ivory White"));
    addColorDot(QColor(161, 161, 170), QStringLiteral("Muted Silver"));

    // Separator
    auto* sep4 = new QFrame(m_floatingBar);
    sep4->setFrameShape(QFrame::VLine);
    sep4->setObjectName(QStringLiteral("pdfSeparator"));
    barLayout->addWidget(sep4);

    // Search In PDF
    m_btnSearch = new QPushButton(m_floatingBar);
    m_btnSearch->setIcon(QIcon(QStringLiteral(":/icons/search.svg")));
    m_btnSearch->setIconSize(QSize(13, 13));
    m_btnSearch->setFixedSize(24, 24);
    m_btnSearch->setToolTip(QStringLiteral("Find in Document (Ctrl+F)"));
    m_btnSearch->setObjectName(QStringLiteral("pdfBtn"));
    connect(m_btnSearch, &QPushButton::clicked, this, &PdfPreviewWidget::toggleSearch);
    barLayout->addWidget(m_btnSearch);

    // Rotate View
    m_btnRotate = new QPushButton(m_floatingBar);
    m_btnRotate->setIcon(QIcon(QStringLiteral(":/icons/rotate.svg")));
    m_btnRotate->setIconSize(QSize(13, 13));
    m_btnRotate->setFixedSize(24, 24);
    m_btnRotate->setToolTip(QStringLiteral("Rotate Document (90°)"));
    m_btnRotate->setObjectName(QStringLiteral("pdfBtn"));
    connect(m_btnRotate, &QPushButton::clicked, this, &PdfPreviewWidget::rotateClockwise);
    barLayout->addWidget(m_btnRotate);

    // Clear All Marks
    auto* btnClear = new QPushButton(QStringLiteral("Clear"), m_floatingBar);
    btnClear->setFixedHeight(24);
    btnClear->setToolTip(QStringLiteral("Clear All Markings"));
    btnClear->setObjectName(QStringLiteral("pdfTextBtn"));
    connect(btnClear, &QPushButton::clicked, this, &PdfPreviewWidget::clearAnnotations);
    barLayout->addWidget(btnClear);

    // Export Annotated PDF
    auto* btnExport = new QPushButton(QStringLiteral("Export"), m_floatingBar);
    btnExport->setFixedHeight(24);
    btnExport->setToolTip(QStringLiteral("Export Annotated PDF with Marks"));
    btnExport->setObjectName(QStringLiteral("pdfTextBtn"));
    connect(btnExport, &QPushButton::clicked, this, &PdfPreviewWidget::exportAnnotatedPdfDialog);
    barLayout->addWidget(btnExport);

    // Open External
    auto* btnExternal = new QPushButton(m_floatingBar);
    btnExternal->setIcon(QIcon(QStringLiteral(":/icons/external.svg")));
    btnExternal->setIconSize(QSize(13, 13));
    btnExternal->setFixedSize(24, 24);
    btnExternal->setToolTip(QStringLiteral("Open in System PDF Viewer"));
    btnExternal->setObjectName(QStringLiteral("pdfBtn"));
    connect(btnExternal, &QPushButton::clicked, [this]() {
        if (!m_pdfPath.isEmpty()) {
            QDesktopServices::openUrl(QUrl::fromLocalFile(m_pdfPath));
        }
    });
    barLayout->addWidget(btnExternal);

    // Detach / Dock Floating Window (Multi-Monitor Support)
    m_btnPopOut = new QPushButton(m_floatingBar);
    m_btnPopOut->setIcon(QIcon(QStringLiteral(":/icons/external.svg")));
    m_btnPopOut->setIconSize(QSize(13, 13));
    m_btnPopOut->setFixedSize(24, 24);
    m_btnPopOut->setToolTip(QStringLiteral("Detach to Floating Window (Dual Monitor Support)"));
    m_btnPopOut->setObjectName(QStringLiteral("pdfBtn"));
    connect(m_btnPopOut, &QPushButton::clicked, this, &PdfPreviewWidget::detachRequested);
    barLayout->addWidget(m_btnPopOut);

    // 2. Floating Search Bar
    m_searchBar = new QWidget(this);
    m_searchBar->setObjectName(QStringLiteral("pdfSearchBar"));
    m_searchBar->hide();

    auto* searchLayout = new QHBoxLayout(m_searchBar);
    searchLayout->setContentsMargins(8, 4, 8, 4);
    searchLayout->setSpacing(6);

    auto* searchIcon = new QLabel(m_searchBar);
    searchIcon->setPixmap(QIcon(QStringLiteral(":/icons/search.svg")).pixmap(12, 12));
    searchLayout->addWidget(searchIcon);

    m_searchEdit = new QLineEdit(m_searchBar);
    m_searchEdit->setObjectName(QStringLiteral("pdfSearchInput"));
    m_searchEdit->setPlaceholderText(QStringLiteral("Find in PDF..."));
    m_searchEdit->setFixedWidth(140);
    connect(m_searchEdit, &QLineEdit::textChanged, this, &PdfPreviewWidget::onSearchTextChanged);
    connect(m_searchEdit, &QLineEdit::returnPressed, this, &PdfPreviewWidget::searchNext);
    searchLayout->addWidget(m_searchEdit);

    m_searchCountLabel = new QLabel(QStringLiteral("0 matches"), m_searchBar);
    m_searchCountLabel->setObjectName(QStringLiteral("pdfSearchCount"));
    searchLayout->addWidget(m_searchCountLabel);

    auto* btnSearchPrev = new QPushButton(m_searchBar);
    btnSearchPrev->setIcon(QIcon(QStringLiteral(":/icons/chevron-up.svg")));
    btnSearchPrev->setIconSize(QSize(11, 11));
    btnSearchPrev->setFixedSize(20, 20);
    btnSearchPrev->setToolTip(QStringLiteral("Previous Match (Shift+Enter)"));
    btnSearchPrev->setObjectName(QStringLiteral("pdfBtn"));
    connect(btnSearchPrev, &QPushButton::clicked, this, &PdfPreviewWidget::searchPrev);
    searchLayout->addWidget(btnSearchPrev);

    auto* btnSearchNext = new QPushButton(m_searchBar);
    btnSearchNext->setIcon(QIcon(QStringLiteral(":/icons/chevron-down.svg")));
    btnSearchNext->setIconSize(QSize(11, 11));
    btnSearchNext->setFixedSize(20, 20);
    btnSearchNext->setToolTip(QStringLiteral("Next Match (Enter)"));
    btnSearchNext->setObjectName(QStringLiteral("pdfBtn"));
    connect(btnSearchNext, &QPushButton::clicked, this, &PdfPreviewWidget::searchNext);
    searchLayout->addWidget(btnSearchNext);

    auto* btnSearchClose = new QPushButton(m_searchBar);
    btnSearchClose->setIcon(QIcon(QStringLiteral(":/icons/window-close.svg")));
    btnSearchClose->setIconSize(QSize(11, 11));
    btnSearchClose->setFixedSize(20, 20);
    btnSearchClose->setToolTip(QStringLiteral("Close Search (Esc)"));
    btnSearchClose->setObjectName(QStringLiteral("pdfBtn"));
    connect(btnSearchClose, &QPushButton::clicked, this, &PdfPreviewWidget::toggleSearch);
    searchLayout->addWidget(btnSearchClose);

    updateToolButtonStyles();
    repositionFloatingBars();
}

void PdfPreviewWidget::resizeEvent(QResizeEvent* event) {
    QWidget::resizeEvent(event);
    if (m_overlay) {
        m_overlay->setGeometry(m_pdfView->viewport()->rect());
    }
    repositionFloatingBars();

    if (m_fitWidthMode || m_fitPageMode) {
        m_resizeDebounceTimer.start(40);
    }
}

void PdfPreviewWidget::repositionFloatingBars() {
    if (!m_floatingBar) return;
    if (width() < 160) {
        m_floatingBar->hide();
        if (m_searchBar) m_searchBar->hide();
        return;
    }
    m_floatingBar->adjustSize();
    if (!m_floatingBar->isVisible()) {
        m_floatingBar->show();
    }
    int barW = m_floatingBar->sizeHint().width();
    int barH = m_floatingBar->sizeHint().height();
    int x = (width() - barW) / 2;
    int y = 14;
    m_floatingBar->setGeometry(qMax(8, x), y, barW, barH);

    if (m_searchBar && m_searchBar->isVisible()) {
        m_searchBar->adjustSize();
        int sW = m_searchBar->sizeHint().width();
        int sH = m_searchBar->sizeHint().height();
        int sX = (width() - sW) / 2;
        int sY = y + barH + 6;
        m_searchBar->setGeometry(qMax(8, sX), sY, sW, sH);
    }
}

void PdfPreviewWidget::setPdfTool(PdfTool tool) {
    if (m_overlay) {
        m_overlay->setTool(tool);
    }
    updateToolButtonStyles();
}

void PdfPreviewWidget::setHighlightColor(const QColor& color) {
    if (m_overlay) {
        m_overlay->setColor(color);
    }
}

void PdfPreviewWidget::clearAnnotations() {
    if (m_overlay) {
        m_overlay->clearAnnotations();
    }
}

void PdfPreviewWidget::updateToolButtonStyles() {
    PdfTool active = m_overlay ? m_overlay->tool() : PdfTool::Pointer;
    auto setBtnActive = [](QPushButton* btn, bool on) {
        if (!btn) return;
        btn->setProperty("active", on);
        btn->style()->unpolish(btn);
        btn->style()->polish(btn);
    };

    setBtnActive(m_btnPointer, active == PdfTool::Pointer);
    setBtnActive(m_btnHighlight, active == PdfTool::Highlight);
    setBtnActive(m_btnPen, active == PdfTool::Pen);
    setBtnActive(m_btnUnderline, active == PdfTool::Underline);
    setBtnActive(m_btnNote, active == PdfTool::Note);
    setBtnActive(m_btnEraser, active == PdfTool::Eraser);
}

void PdfPreviewWidget::rotateClockwise() {
    m_currentRotation = (m_currentRotation + 90) % 360;
    // In QPdfDocument / view: reload with new orientation
    m_pdfView->update();
    if (m_overlay) m_overlay->update();
}

void PdfPreviewWidget::togglePageMode() {
    if (m_pdfView->pageMode() == QPdfView::PageMode::MultiPage) {
        m_pdfView->setPageMode(QPdfView::PageMode::SinglePage);
        if (m_btnPageMode) m_btnPageMode->setToolTip(QStringLiteral("Switch to Multi-Page View"));
    } else {
        m_pdfView->setPageMode(QPdfView::PageMode::MultiPage);
        if (m_btnPageMode) m_btnPageMode->setToolTip(QStringLiteral("Switch to Single-Page View"));
    }
    updatePageLabel();
    if (m_overlay) m_overlay->update();
}

void PdfPreviewWidget::toggleSearch() {
    if (!m_searchBar) return;
    bool willShow = !m_searchBar->isVisible();
    m_searchBar->setVisible(willShow);
    if (willShow) {
        m_searchEdit->setFocus();
        m_searchEdit->selectAll();
        repositionFloatingBars();
    } else {
        if (m_overlay) m_overlay->clearSearchMatches();
    }
}

void PdfPreviewWidget::onSearchTextChanged(const QString& text) {
    if (text.trimmed().isEmpty()) {
        m_searchModel->setSearchString(QString());
        m_searchCountLabel->setText(QStringLiteral("0 matches"));
        if (m_overlay) m_overlay->clearSearchMatches();
        return;
    }
    m_searchModel->setSearchString(text);
}

void PdfPreviewWidget::updateSearchMatches() {
    int count = m_searchModel->count();
    m_searchCountLabel->setText(QStringLiteral("%1 %2").arg(count).arg(count == 1 ? "match" : "matches"));

    QList<QPair<int, QRectF>> matches;
    for (int i = 0; i < count; ++i) {
        QPdfLink link = m_searchModel->resultAtIndex(i);
        int page = link.page();
        auto rects = link.rectangles();
        for (const auto& r : rects) {
            matches.append(qMakePair(page, r));
        }
    }
    m_activeSearchIndex = (count > 0) ? 0 : -1;
    if (m_overlay) {
        m_overlay->setSearchMatches(matches, m_activeSearchIndex);
    }
    if (count > 0) {
        searchNext();
    }
}

void PdfPreviewWidget::searchNext() {
    int count = m_searchModel->count();
    if (count == 0) return;

    m_activeSearchIndex = (m_activeSearchIndex + 1) % count;
    QPdfLink link = m_searchModel->resultAtIndex(m_activeSearchIndex);
    int page = link.page();
    QPointF loc = link.location();

    if (m_pdfView->pageNavigator()) {
        m_pdfView->pageNavigator()->jump(page, loc);
    }
    m_searchCountLabel->setText(QStringLiteral("%1 of %2").arg(m_activeSearchIndex + 1).arg(count));
    updatePageLabel();
}

void PdfPreviewWidget::searchPrev() {
    int count = m_searchModel->count();
    if (count == 0) return;

    m_activeSearchIndex = (m_activeSearchIndex - 1 + count) % count;
    QPdfLink link = m_searchModel->resultAtIndex(m_activeSearchIndex);
    int page = link.page();
    QPointF loc = link.location();

    if (m_pdfView->pageNavigator()) {
        m_pdfView->pageNavigator()->jump(page, loc);
    }
    m_searchCountLabel->setText(QStringLiteral("%1 of %2").arg(m_activeSearchIndex + 1).arg(count));
    updatePageLabel();
}

void PdfPreviewWidget::exportAnnotatedPdfDialog() {
    if (!m_document || m_document->pageCount() == 0) {
        QMessageBox::information(this, QStringLiteral("Export PDF"), QStringLiteral("No active PDF loaded to export."));
        return;
    }

    QString defaultName = QFileInfo(m_pdfPath).baseName() + QStringLiteral("_annotated.pdf");
    QString savePath = QFileDialog::getSaveFileName(this, QStringLiteral("Export Annotated PDF"),
                                                    defaultName, QStringLiteral("PDF Document (*.pdf)"));
    if (savePath.isEmpty()) return;

    if (exportAnnotatedPdf(savePath)) {
        QMessageBox::information(this, QStringLiteral("Export Succeeded"),
                                 QStringLiteral("Annotated PDF exported successfully to:\n") + savePath);
    } else {
        QMessageBox::warning(this, QStringLiteral("Export Failed"),
                             QStringLiteral("Failed to export annotated PDF."));
    }
}

bool PdfPreviewWidget::exportAnnotatedPdf(const QString& outputPath) {
    if (!m_document || m_document->pageCount() == 0) return false;

    QPdfWriter writer(outputPath);
    writer.setResolution(150);

    QPainter painter(&writer);
    painter.setRenderHint(QPainter::Antialiasing, true);

    for (int p = 0; p < m_document->pageCount(); ++p) {
        if (p > 0) {
            writer.newPage();
        }

        QSizeF ptSize = m_document->pagePointSize(p);
        writer.setPageSize(QPageSize(ptSize, QPageSize::Point));

        // Render PDF page to high-res image
        QSize pixelSize(qRound(ptSize.width() * 2.0), qRound(ptSize.height() * 2.0));
        QImage pageImg = m_document->render(p, pixelSize);

        // Draw page image
        QRectF destRect(0, 0, writer.width(), writer.height());
        painter.drawImage(destRect, pageImg);

        // Draw annotations on top
        if (m_overlay) {
            for (const auto& ann : m_overlay->annotations()) {
                if (ann.page != p) continue;

                if (ann.type == AnnotationType::Highlight) {
                    QRectF r(destRect.left() + ann.normRect.x() * destRect.width(),
                            destRect.top() + ann.normRect.y() * destRect.height(),
                            ann.normRect.width() * destRect.width(),
                            ann.normRect.height() * destRect.height());
                    painter.fillRect(r, ann.color);
                } else if (ann.type == AnnotationType::Freehand) {
                    if (ann.normPoints.size() > 1) {
                        QPainterPath path;
                        QPointF p0(destRect.left() + ann.normPoints.first().x() * destRect.width(),
                                   destRect.top() + ann.normPoints.first().y() * destRect.height());
                        path.moveTo(p0);
                        for (int i = 1; i < ann.normPoints.size(); ++i) {
                            QPointF pi(destRect.left() + ann.normPoints[i].x() * destRect.width(),
                                       destRect.top() + ann.normPoints[i].y() * destRect.height());
                            path.lineTo(pi);
                        }
                        painter.strokePath(path, QPen(ann.color, ann.strokeWidth * 2.0, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
                    }
                } else if (ann.type == AnnotationType::Underline) {
                    QRectF r(destRect.left() + ann.normRect.x() * destRect.width(),
                            destRect.top() + ann.normRect.y() * destRect.height(),
                            ann.normRect.width() * destRect.width(),
                            ann.normRect.height() * destRect.height());
                    painter.setPen(QPen(ann.color, ann.strokeWidth * 2.0));
                    painter.drawLine(r.bottomLeft(), r.bottomRight());
                } else if (ann.type == AnnotationType::Note) {
                    QPointF pos(destRect.left() + ann.normRect.x() * destRect.width(),
                                destRect.top() + ann.normRect.y() * destRect.height());
                    painter.setBrush(ann.color);
                    painter.drawEllipse(pos, 14, 14);
                    painter.setPen(QColor(0, 0, 0));
                    painter.setFont(QFont(QStringLiteral("Segoe UI"), 10, QFont::Bold));
                    painter.drawText(QRectF(pos.x() - 14, pos.y() - 14, 28, 28), Qt::AlignCenter, QStringLiteral("📌"));
                }
            }
        }
    }
    painter.end();
    return true;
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
    m_pdfView->setZoomMode(QPdfView::ZoomMode::FitToWidth);
    m_zoomFactor = m_pdfView->zoomFactor();
    m_pdfView->setZoomMode(QPdfView::ZoomMode::Custom);
    m_pdfView->setZoomFactor(m_zoomFactor);
    m_zoomLabel->setText(QStringLiteral("Fit"));
    if (m_overlay) m_overlay->update();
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
    if (m_overlay) m_overlay->update();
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
    if (m_overlay) {
        m_overlay->clearSelection();
        m_overlay->update();
    }
    return true;
}

void PdfPreviewWidget::updatePageLabel() {
    int cur = 1;
    if (m_pdfView->pageNavigator()) {
        cur = m_pdfView->pageNavigator()->currentPage() + 1;
    }
    int total = qMax(1, m_document->pageCount());
    m_pageLabel->setText(QStringLiteral("%1 / %2").arg(cur).arg(total));
    repositionFloatingBars();
}

void PdfPreviewWidget::zoomIn() {
    m_fitWidthMode = false;
    m_fitPageMode = false;
    m_pdfView->setZoomMode(QPdfView::ZoomMode::Custom);
    m_zoomFactor = qMin(3.0, m_pdfView->zoomFactor() * 1.15);
    m_pdfView->setZoomFactor(m_zoomFactor);
    m_zoomLabel->setText(QStringLiteral("%1%").arg(qRound(m_zoomFactor * 100)));
    if (m_overlay) m_overlay->update();
}

void PdfPreviewWidget::zoomOut() {
    m_fitWidthMode = false;
    m_fitPageMode = false;
    m_pdfView->setZoomMode(QPdfView::ZoomMode::Custom);
    m_zoomFactor = qMax(0.2, m_pdfView->zoomFactor() / 1.15);
    m_pdfView->setZoomFactor(m_zoomFactor);
    m_zoomLabel->setText(QStringLiteral("%1%").arg(qRound(m_zoomFactor * 100)));
    if (m_overlay) m_overlay->update();
}

void PdfPreviewWidget::zoomReset() {
    m_fitWidthMode = false;
    m_fitPageMode = false;
    m_pdfView->setZoomMode(QPdfView::ZoomMode::Custom);
    m_zoomFactor = 1.0;
    m_pdfView->setZoomFactor(1.0);
    m_zoomLabel->setText(QStringLiteral("100%"));
    if (m_overlay) m_overlay->update();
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
    if (m_overlay) m_overlay->update();
}

bool PdfPreviewWidget::eventFilter(QObject* watched, QEvent* event) {
    return QWidget::eventFilter(watched, event);
}

void PdfPreviewWidget::setDetached(bool detached) {
    m_isDetached = detached;
    if (m_btnPopOut) {
        if (detached) {
            m_btnPopOut->setIcon(QIcon(QStringLiteral(":/icons/window-restore.svg")));
            m_btnPopOut->setToolTip(QStringLiteral("Dock back into Main Window"));
        } else {
            m_btnPopOut->setIcon(QIcon(QStringLiteral(":/icons/external.svg")));
            m_btnPopOut->setToolTip(QStringLiteral("Detach to Floating Window (Dual Monitor Support)"));
        }
    }
}
