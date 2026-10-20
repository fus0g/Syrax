#include "ImageViewerWidget.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QPainter>
#include <QWheelEvent>
#include <QMouseEvent>
#include <QFileInfo>
#include <QDir>
#include <QGuiApplication>
#include <QClipboard>
#include <QFrame>

ImageViewerWidget::ImageViewerWidget(QWidget* parent)
    : QWidget(parent)
{
    setupUi();
}

ImageViewerWidget::~ImageViewerWidget() {
    if (m_movie) {
        m_movie->stop();
        delete m_movie;
    }
    delete m_svgRenderer;
}

void ImageViewerWidget::setupUi() {
    setObjectName(QStringLiteral("imageViewerWidget"));
    setAttribute(Qt::WA_OpaquePaintEvent, false);
    setMouseTracking(true);
    setFocusPolicy(Qt::StrongFocus);

    // Floating Glassmorphic Control Bar
    m_floatingBar = new QWidget(this);
    m_floatingBar->setObjectName(QStringLiteral("pdfFloatingBar"));

    auto* barLayout = new QHBoxLayout(m_floatingBar);
    barLayout->setContentsMargins(8, 4, 8, 4);
    barLayout->setSpacing(6);

    // Zoom Out
    auto* btnZoomOut = new QPushButton(m_floatingBar);
    btnZoomOut->setIcon(QIcon(QStringLiteral(":/icons/zoom-out.svg")));
    btnZoomOut->setIconSize(QSize(13, 13));
    btnZoomOut->setFixedSize(24, 24);
    btnZoomOut->setToolTip(QStringLiteral("Zoom Out (Ctrl+Wheel)"));
    btnZoomOut->setObjectName(QStringLiteral("pdfBtn"));
    connect(btnZoomOut, &QPushButton::clicked, this, &ImageViewerWidget::zoomOut);
    barLayout->addWidget(btnZoomOut);

    // Zoom Reset / Percentage Label
    m_lblZoom = new QLabel(QStringLiteral("100%"), m_floatingBar);
    m_lblZoom->setObjectName(QStringLiteral("pdfZoomLabel"));
    m_lblZoom->setCursor(Qt::PointingHandCursor);
    m_lblZoom->setToolTip(QStringLiteral("Reset to 100%"));
    barLayout->addWidget(m_lblZoom);

    // Zoom In
    auto* btnZoomIn = new QPushButton(m_floatingBar);
    btnZoomIn->setIcon(QIcon(QStringLiteral(":/icons/zoom-in.svg")));
    btnZoomIn->setIconSize(QSize(13, 13));
    btnZoomIn->setFixedSize(24, 24);
    btnZoomIn->setToolTip(QStringLiteral("Zoom In (Ctrl+Wheel)"));
    btnZoomIn->setObjectName(QStringLiteral("pdfBtn"));
    connect(btnZoomIn, &QPushButton::clicked, this, &ImageViewerWidget::zoomIn);
    barLayout->addWidget(btnZoomIn);

    // Fit to Viewport Button
    m_btnFit = new QPushButton(m_floatingBar);
    m_btnFit->setIcon(QIcon(QStringLiteral(":/icons/fit-width.svg")));
    m_btnFit->setIconSize(QSize(13, 13));
    m_btnFit->setFixedSize(24, 24);
    m_btnFit->setToolTip(QStringLiteral("Fit to Window"));
    m_btnFit->setObjectName(QStringLiteral("pdfBtn"));
    connect(m_btnFit, &QPushButton::clicked, this, &ImageViewerWidget::zoomFit);
    barLayout->addWidget(m_btnFit);

    // Rotate Clockwise
    auto* btnRotate = new QPushButton(m_floatingBar);
    btnRotate->setIcon(QIcon(QStringLiteral(":/icons/rotate.svg")));
    btnRotate->setIconSize(QSize(13, 13));
    btnRotate->setFixedSize(24, 24);
    btnRotate->setToolTip(QStringLiteral("Rotate Clockwise (90°)"));
    btnRotate->setObjectName(QStringLiteral("pdfBtn"));
    connect(btnRotate, &QPushButton::clicked, this, &ImageViewerWidget::rotateClockwise);
    barLayout->addWidget(btnRotate);

    // Separator
    auto* sep1 = new QFrame(m_floatingBar);
    sep1->setFrameShape(QFrame::VLine);
    sep1->setObjectName(QStringLiteral("pdfSeparator"));
    barLayout->addWidget(sep1);

    // Image Metadata Badge (Dimensions, Format, Size)
    m_lblInfo = new QLabel(QStringLiteral("0 × 0 px"), m_floatingBar);
    m_lblInfo->setObjectName(QStringLiteral("pdfPageLabel"));
    barLayout->addWidget(m_lblInfo);

    // Separator
    auto* sep2 = new QFrame(m_floatingBar);
    sep2->setFrameShape(QFrame::VLine);
    sep2->setObjectName(QStringLiteral("pdfSeparator"));
    barLayout->addWidget(sep2);

    // Copy Image Action
    auto* btnCopy = new QPushButton(QStringLiteral("Copy"), m_floatingBar);
    btnCopy->setFixedHeight(24);
    btnCopy->setToolTip(QStringLiteral("Copy Image to Clipboard"));
    btnCopy->setObjectName(QStringLiteral("pdfTextBtn"));
    connect(btnCopy, &QPushButton::clicked, this, &ImageViewerWidget::copyImageToClipboard);
    barLayout->addWidget(btnCopy);

    // Insert \includegraphics snippet into LaTeX
    m_btnInsert = new QPushButton(QStringLiteral("Insert into LaTeX"), m_floatingBar);
    m_btnInsert->setFixedHeight(24);
    m_btnInsert->setToolTip(QStringLiteral("Insert \\includegraphics figure into LaTeX document"));
    m_btnInsert->setObjectName(QStringLiteral("pdfTextBtn"));
    connect(m_btnInsert, &QPushButton::clicked, this, &ImageViewerWidget::insertIntoLatex);
    barLayout->addWidget(m_btnInsert);

    repositionFloatingBar();
}

bool ImageViewerWidget::loadImage(const QString& filePath, const QString& projectRoot) {
    m_filePath = filePath;
    m_relPath = projectRoot.isEmpty() ? QFileInfo(filePath).fileName() 
                                      : QDir(projectRoot).relativeFilePath(filePath);
    // Replace Windows backslashes with LaTeX forward slashes
    m_relPath.replace(QLatin1Char('\\'), QLatin1Char('/'));

    if (m_movie) {
        m_movie->stop();
        delete m_movie;
        m_movie = nullptr;
    }
    delete m_svgRenderer;
    m_svgRenderer = nullptr;
    m_image = QImage();
    m_isSvg = false;
    m_isGif = false;
    m_rotationAngle = 0;
    m_panOffset = QPointF(0, 0);

    QFileInfo fi(filePath);
    QString ext = fi.suffix().toLower();

    if (ext == QStringLiteral("svg")) {
        m_isSvg = true;
        m_svgRenderer = new QSvgRenderer(filePath, this);
        if (!m_svgRenderer->isValid()) {
            delete m_svgRenderer;
            m_svgRenderer = nullptr;
            return false;
        }
    } else if (ext == QStringLiteral("gif")) {
        m_isGif = true;
        m_movie = new QMovie(filePath, QByteArray(), this);
        if (m_movie->isValid()) {
            connect(m_movie, &QMovie::frameChanged, this, [this]() {
                update();
            });
            m_movie->start();
        } else {
            delete m_movie;
            m_movie = nullptr;
            m_image.load(filePath);
        }
    } else {
        if (!m_image.load(filePath)) {
            return false;
        }
    }

    m_fitMode = true;
    updateInfoText();
    zoomFit();
    update();
    return true;
}

QSize ImageViewerWidget::naturalSize() const {
    if (m_isSvg && m_svgRenderer && m_svgRenderer->isValid()) {
        return m_svgRenderer->defaultSize();
    }
    if (m_isGif && m_movie && m_movie->isValid()) {
        QSize s = m_movie->currentPixmap().size();
        if (s.isEmpty()) s = m_movie->frameRect().size();
        return s;
    }
    return m_image.size();
}

void ImageViewerWidget::updateInfoText() {
    QFileInfo fi(m_filePath);
    QSize sz = naturalSize();
    QString sizeStr = QString::number(fi.size() / 1024.0, 'f', 1) + QStringLiteral(" KB");
    if (fi.size() >= 1024 * 1024) {
        sizeStr = QString::number(fi.size() / (1024.0 * 1024.0), 'f', 2) + QStringLiteral(" MB");
    }

    QString format = fi.suffix().toUpper();
    if (m_isSvg) {
        format = QStringLiteral("SVG Vector");
    }

    m_lblInfo->setText(QStringLiteral("%1 × %2 px • %3 • %4")
                           .arg(sz.width())
                           .arg(sz.height())
                           .arg(format, sizeStr));
}

void ImageViewerWidget::repositionFloatingBar() {
    if (!m_floatingBar) return;
    int barW = m_floatingBar->sizeHint().width();
    int barH = m_floatingBar->sizeHint().height();
    int x = qMax(8, (width() - barW) / 2);
    int y = height() - barH - 16;
    m_floatingBar->setGeometry(x, y, barW, barH);
}

void ImageViewerWidget::resizeEvent(QResizeEvent* event) {
    QWidget::resizeEvent(event);
    repositionFloatingBar();
    if (m_fitMode) {
        zoomFit();
    }
}

void ImageViewerWidget::zoomFit() {
    QSize sz = naturalSize();
    if (sz.isEmpty()) return;

    m_fitMode = true;
    m_panOffset = QPointF(0, 0);

    double availW = qMax(50, width() - 40);
    double availH = qMax(50, height() - 80);

    double sx = availW / sz.width();
    double sy = availH / sz.height();
    m_zoom = qMin(sx, sy);
    if (m_zoom <= 0.0) m_zoom = 1.0;

    m_lblZoom->setText(QStringLiteral("Fit"));
    update();
}

void ImageViewerWidget::zoomIn() {
    m_fitMode = false;
    m_zoom = qMin(10.0, m_zoom * 1.25);
    m_lblZoom->setText(QStringLiteral("%1%").arg(qRound(m_zoom * 100)));
    update();
}

void ImageViewerWidget::zoomOut() {
    m_fitMode = false;
    m_zoom = qMax(0.05, m_zoom / 1.25);
    m_lblZoom->setText(QStringLiteral("%1%").arg(qRound(m_zoom * 100)));
    update();
}

void ImageViewerWidget::zoomReset() {
    m_fitMode = false;
    m_zoom = 1.0;
    m_panOffset = QPointF(0, 0);
    m_lblZoom->setText(QStringLiteral("100%"));
    update();
}

void ImageViewerWidget::rotateClockwise() {
    m_rotationAngle = (m_rotationAngle + 90) % 360;
    update();
}

void ImageViewerWidget::copyImageToClipboard() {
    if (m_isSvg && m_svgRenderer && m_svgRenderer->isValid()) {
        QSize sz = m_svgRenderer->defaultSize();
        QImage rendered(sz * 2, QImage::Format_ARGB32_Premultiplied);
        rendered.fill(Qt::transparent);
        QPainter p(&rendered);
        m_svgRenderer->render(&p);
        p.end();
        QGuiApplication::clipboard()->setImage(rendered);
    } else if (m_isGif && m_movie && m_movie->isValid()) {
        QGuiApplication::clipboard()->setPixmap(m_movie->currentPixmap());
    } else if (!m_image.isNull()) {
        QGuiApplication::clipboard()->setImage(m_image);
    }
}

void ImageViewerWidget::insertIntoLatex() {
    if (m_relPath.isEmpty()) return;
    QFileInfo fi(m_relPath);
    QString label = fi.baseName().toLower();
    label.replace(QRegularExpression(QStringLiteral("[^a-zA-Z0-9_]")), QStringLiteral("_"));

    QString snippet = QStringLiteral(
        "\\begin{figure}[htbp]\n"
        "    \\centering\n"
        "    \\includegraphics[width=0.8\\textwidth]{%1}\n"
        "    \\caption{%2}\n"
        "    \\label{fig:%3}\n"
        "\\end{figure}\n"
    ).arg(m_relPath, fi.baseName(), label);

    emit insertLatexRequested(snippet);
}

void ImageViewerWidget::wheelEvent(QWheelEvent* event) {
    if (event->modifiers() & Qt::ControlModifier || event->buttons() == Qt::NoButton) {
        m_fitMode = false;
        double factor = (event->angleDelta().y() > 0) ? 1.15 : 0.85;
        m_zoom = qBound(0.05, m_zoom * factor, 12.0);
        m_lblZoom->setText(QStringLiteral("%1%").arg(qRound(m_zoom * 100)));
        update();
        event->accept();
        return;
    }
    QWidget::wheelEvent(event);
}

void ImageViewerWidget::mousePressEvent(QMouseEvent* event) {
    if (event->button() == Qt::LeftButton) {
        m_isPanning = true;
        m_lastMousePos = event->pos();
        setCursor(Qt::ClosedHandCursor);
        event->accept();
        return;
    }
    QWidget::mousePressEvent(event);
}

void ImageViewerWidget::mouseMoveEvent(QMouseEvent* event) {
    if (m_isPanning && (event->buttons() & Qt::LeftButton)) {
        QPoint delta = event->pos() - m_lastMousePos;
        m_lastMousePos = event->pos();
        m_panOffset += delta;
        update();
        event->accept();
        return;
    }
    if (!m_isPanning) {
        setCursor(Qt::OpenHandCursor);
    }
    QWidget::mouseMoveEvent(event);
}

void ImageViewerWidget::mouseReleaseEvent(QMouseEvent* event) {
    if (event->button() == Qt::LeftButton && m_isPanning) {
        m_isPanning = false;
        setCursor(Qt::OpenHandCursor);
        event->accept();
        return;
    }
    QWidget::mouseReleaseEvent(event);
}

void ImageViewerWidget::drawCheckerboard(QPainter& painter, const QRect& rect) {
    const int tileSize = 12;
    QColor c1(24, 24, 28);
    QColor c2(18, 18, 22);

    for (int y = rect.top(); y < rect.bottom(); y += tileSize) {
        for (int x = rect.left(); x < rect.right(); x += tileSize) {
            bool odd = ((x / tileSize) + (y / tileSize)) % 2 != 0;
            painter.fillRect(QRect(x, y, tileSize, tileSize), odd ? c1 : c2);
        }
    }
}

void ImageViewerWidget::paintEvent(QPaintEvent* event) {
    Q_UNUSED(event);
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);

    // Deep dark background
    painter.fillRect(rect(), QColor(14, 14, 17));

    QSize sz = naturalSize();
    if (sz.isEmpty()) {
        painter.setPen(QColor(120, 120, 130));
        painter.setFont(QFont(QStringLiteral("Segoe UI"), 12));
        painter.drawText(rect(), Qt::AlignCenter, QStringLiteral("No image loaded"));
        return;
    }

    double renderW = sz.width() * m_zoom;
    double renderH = sz.height() * m_zoom;

    QPointF center = QPointF(width() / 2.0, height() / 2.0) + m_panOffset;
    QRectF targetRect(center.x() - renderW / 2.0, center.y() - renderH / 2.0, renderW, renderH);

    // Checkerboard backdrop behind image
    drawCheckerboard(painter, targetRect.toAlignedRect());

    // Subtle drop shadow / border
    painter.setPen(QPen(QColor(255, 255, 255, 25), 1));
    painter.drawRect(targetRect);

    painter.save();
    painter.translate(center);
    if (m_rotationAngle != 0) {
        painter.rotate(m_rotationAngle);
    }
    QRectF drawRect(-renderW / 2.0, -renderH / 2.0, renderW, renderH);

    if (m_isSvg && m_svgRenderer && m_svgRenderer->isValid()) {
        m_svgRenderer->render(&painter, drawRect);
    } else if (m_isGif && m_movie && m_movie->isValid()) {
        painter.drawPixmap(drawRect.toRect(), m_movie->currentPixmap());
    } else if (!m_image.isNull()) {
        painter.drawImage(drawRect, m_image);
    }

    painter.restore();
}
