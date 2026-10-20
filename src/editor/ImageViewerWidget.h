#pragma once

#include <QWidget>
#include <QLabel>
#include <QPushButton>
#include <QImage>
#include <QPixmap>
#include <QMovie>
#include <QSvgRenderer>

class ImageViewerWidget : public QWidget {
    Q_OBJECT

public:
    explicit ImageViewerWidget(QWidget* parent = nullptr);
    ~ImageViewerWidget() override;

    bool loadImage(const QString& filePath, const QString& projectRoot = QString());
    QString currentFilePath() const { return m_filePath; }
    QString relativePath() const { return m_relPath; }
    bool hasImage() const { return !m_image.isNull() || m_isSvg || m_movie != nullptr; }

signals:
    void insertLatexRequested(const QString& snippet);

public slots:
    void zoomIn();
    void zoomOut();
    void zoomReset();
    void zoomFit();
    void rotateClockwise();
    void copyImageToClipboard();
    void insertIntoLatex();

protected:
    void paintEvent(QPaintEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;

private:
    void setupUi();
    void repositionFloatingBar();
    void updateInfoText();
    QSize naturalSize() const;
    void drawCheckerboard(QPainter& painter, const QRect& rect);

    QString m_filePath;
    QString m_relPath;
    QImage m_image;
    QMovie* m_movie = nullptr;
    QSvgRenderer* m_svgRenderer = nullptr;

    bool m_isSvg = false;
    bool m_isGif = false;
    double m_zoom = 1.0;
    bool m_fitMode = true;
    int m_rotationAngle = 0; // 0, 90, 180, 270

    // Panning state
    bool m_isPanning = false;
    QPoint m_lastMousePos;
    QPointF m_panOffset; // viewport pixel offset from center

    // Floating Control Bar
    QWidget* m_floatingBar = nullptr;
    QLabel* m_lblInfo = nullptr;
    QLabel* m_lblZoom = nullptr;
    QPushButton* m_btnFit = nullptr;
    QPushButton* m_btnInsert = nullptr;
};
