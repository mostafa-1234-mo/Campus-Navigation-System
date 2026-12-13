// Theme.h - one palette shared by the canvas and the panels (UI only).
#ifndef THEME_H
#define THEME_H

#include <QColor>
#include <QFont>
#include <QPainter>
#include <QRegularExpression>
#include <QStringList>

#include "CampusGraph.h"

namespace theme {
const QColor NAVY(11, 22, 43);
const QColor NAVY_SOFT(19, 35, 63);
const QColor CYAN(56, 214, 238);
const QColor ICE(207, 244, 252);
const QColor TEXT(244, 249, 255);
const QColor MUTED(160, 180, 205);
const QColor GREEN(52, 211, 153);
const QColor AMBER(251, 191, 36);
const QColor RED(248, 113, 113);

inline QColor alpha(QColor color, int a) {
    color.setAlpha(qBound(0, a, 255));
    return color;
}

inline QFont font(int pixels, bool bold = false) {
    QFont f;
    f.setPixelSize(pixels);
    f.setWeight(bold ? QFont::DemiBold : QFont::Normal);
    return f;
}

// Soft light around a rounded rectangle: wide faint strokes, then a crisp edge.
inline void glowRect(QPainter& p, const QRectF& r, qreal radius, const QColor& c, qreal power) {
    p.setBrush(Qt::NoBrush);
    for (int i = 6; i >= 1; i--) {
        p.setPen(QPen(alpha(c, int(power * (34 - i * 5))), i * 2.0));
        p.drawRoundedRect(r, radius, radius);
    }
    p.setPen(QPen(alpha(c, int(90 + 110 * power)), 1.2));
    p.drawRoundedRect(r, radius, radius);
}

// "CS & IT Building" -> "CI", "Pharmacy" -> "PH".
inline QString initials(const QString& name) {
    const QStringList words =
        name.split(QRegularExpression("[^\\w]+", QRegularExpression::UseUnicodePropertiesOption),
                   Qt::SkipEmptyParts);
    if (words.isEmpty()) return "?";
    if (words.size() == 1) return words[0].left(2).toUpper();
    return (words[0].left(1) + words[1].left(1)).toUpper();
}

// Same, but when two buildings would clash both get one more letter.
inline QString shortName(const CampusGraph& graph, int index) {
    const QString name = QString::fromStdString(graph.buildingAt(index).name);
    const QString mine = initials(name);
    for (int i = 0; i < graph.buildingCount(); i++) {
        if (i == index) continue;
        if (initials(QString::fromStdString(graph.buildingAt(i).name)) != mine) continue;
        const QStringList words = name.split(' ', Qt::SkipEmptyParts);
        if (words.size() > 1) return (words[0].left(1) + words[1].left(2)).toUpper();
        return name.left(3).toUpper();
    }
    return mine;
}
}

#endif
