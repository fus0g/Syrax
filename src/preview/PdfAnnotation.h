#pragma once

#include <QString>
#include <QColor>
#include <QRectF>
#include <QPointF>
#include <QVector>
#include <QDateTime>

enum class PdfTool {
    Pointer,
    TextSelect,
    Highlight,
    Pen,
    Underline,
    Note,
    Eraser
};

enum class AnnotationType {
    Highlight,
    Freehand,
    Underline,
    Note
};

struct PdfAnnotation {
    QString id;
    int page = 0;
    AnnotationType type = AnnotationType::Highlight;
    QColor color = QColor(122, 162, 247, 110); // Theme peach highlight
    qreal strokeWidth = 2.0;

    // Normalized coordinates (0.0 to 1.0 relative to page width and height)
    // Ensures markings remain 100% resolution/zoom invariant
    QRectF normRect;
    QVector<QPointF> normPoints;
    QString noteText;
    bool isNoteOpen = false;
    QDateTime timestamp;
};
