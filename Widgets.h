// Widgets.h - background photo, glass panels and animated modern lists.
#ifndef WIDGETS_H
#define WIDGETS_H

#include <QFrame>
#include <QListWidget>
#include <QPixmap>
#include <QTimer>
#include <QWidget>

// Full-window photo, painted exactly as stored: no dim or tint layer, and the
// original pixmap is kept untouched so every resize rescales from the source
// instead of from an already scaled copy.
class Backdrop : public QWidget {
public:
    explicit Backdrop(QWidget* parent = nullptr);

    bool loadImage(const QString& path);
    void loadDefault();
    void clearImage();
    void paintFrosted(QPainter& painter, const QRect& area) const;

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    QPixmap original;
    mutable QPixmap sharp;          // cached for the current size and DPI
    mutable QPixmap frosted;

    void rebuild() const;
};

// Translucent navy card with a glowing border that brightens on hover.
class GlowPanel : public QFrame {
public:
    static const int MARGIN = 7;    // room for the glow, so it is never clipped
    explicit GlowPanel(const Backdrop* backdrop, QWidget* parent = nullptr);

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    const Backdrop* backdrop;
    QTimer timer;
    qreal hover = 0.0;
};

enum class RowStyle { Building, Path, Neighbour, Log };

// A QListWidget whose rows are animated cards.
class ModernList : public QListWidget {
public:
    // item data roles used by the row painter
    enum Role {
        Badge = Qt::UserRole + 10,   // short text inside the circle
        Title,
        Subtitle,
        Trailing,                    // pill on the right
        Accent,                      // QColor
        HoverValue,
        EnterValue
    };

    explicit ModernList(RowStyle style, QWidget* parent = nullptr);
    QListWidgetItem* addRow(const QString& badge, const QString& title,
                            const QString& subtitle, const QString& trailing,
                            const QColor& accent, int row = -1);

protected:
    void mouseMoveEvent(QMouseEvent* event) override;
    void leaveEvent(QEvent* event) override;

private:
    QTimer timer;
    int hoverRow = -1;
    void animate();
};

#endif
