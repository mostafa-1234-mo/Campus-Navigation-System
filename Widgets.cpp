#include "Widgets.h"

#include <QCoreApplication>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QStyledItemDelegate>

#include "Theme.h"

using namespace theme;

// ============================================================ Backdrop

Backdrop::Backdrop(QWidget* parent) : QWidget(parent) {
    loadDefault();
}

bool Backdrop::loadImage(const QString& path) {
    QPixmap loaded(path);
    if (loaded.isNull()) return false;
    original = loaded;
    sharp = QPixmap();
    update();
    return true;
}

void Backdrop::loadDefault() {
    if (loadImage(":/resources/campus.png")) return;
    const QString dir = QCoreApplication::applicationDirPath();
    if (loadImage(dir + "/resources/campus.png")) return;
    loadImage(dir + "/campus.png");
}

void Backdrop::clearImage() {
    original = QPixmap();
    sharp = frosted = QPixmap();
    update();
}

void Backdrop::rebuild() const {
    const qreal ratio = devicePixelRatioF();
    const QSize target = size() * ratio;
    if (!sharp.isNull() && sharp.size() == target) return;

    // "cover": fill the window, keep the aspect ratio, crop the overflow
    const QPixmap scaled =
        original.scaled(target, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
    sharp = scaled.copy((scaled.width() - target.width()) / 2,
                        (scaled.height() - target.height()) / 2,
                        target.width(), target.height());
    frosted = sharp.scaled(qMax(1, target.width() / 14), qMax(1, target.height() / 14),
                           Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
                  .scaled(target, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    sharp.setDevicePixelRatio(ratio);
    frosted.setDevicePixelRatio(ratio);
}

// Blurred copy of what lies behind a panel ("area" is in backdrop coordinates).
void Backdrop::paintFrosted(QPainter& painter, const QRect& area) const {
    if (original.isNull()) return;
    rebuild();
    painter.drawPixmap(-area.topLeft(), frosted);
}

void Backdrop::paintEvent(QPaintEvent*) {
    QPainter painter(this);
    if (original.isNull()) {
        QLinearGradient night(0, 0, width(), height());
        night.setColorAt(0, NAVY_SOFT);
        night.setColorAt(1, NAVY);
        painter.fillRect(rect(), night);
        return;
    }
    rebuild();
    // The photo is drawn untouched: no dimming or colour wash on top of it.
    painter.drawPixmap(0, 0, sharp);
}

// ============================================================ GlowPanel

GlowPanel::GlowPanel(const Backdrop* source, QWidget* parent) : QFrame(parent), backdrop(source) {
    connect(&timer, &QTimer::timeout, this, [this]() {
        const qreal target = underMouse() ? 1.0 : 0.0;
        if (qAbs(target - hover) < 0.01) return;
        hover += (target - hover) * 0.12;
        update();
    });
    timer.start(16);
}

void GlowPanel::paintEvent(QPaintEvent*) {
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    const QRectF r = QRectF(rect()).adjusted(MARGIN, MARGIN, -MARGIN, -MARGIN);

    QPainterPath shape;
    shape.addRoundedRect(r, 14, 14);
    painter.save();
    painter.setClipPath(shape);
    backdrop->paintFrosted(painter, QRect(mapTo(backdrop, QPoint(0, 0)), size()));
    QLinearGradient glass(r.topLeft(), r.bottomLeft());
    glass.setColorAt(0, alpha(NAVY_SOFT, 198));
    glass.setColorAt(1, alpha(NAVY, 214));
    painter.fillRect(r, glass);
    painter.restore();

    glowRect(painter, r, 14, CYAN, 0.35 + 0.5 * hover);
}

// ============================================================ rows

namespace {
class RowDelegate : public QStyledItemDelegate {
public:
    RowDelegate(RowStyle s, QObject* parent) : QStyledItemDelegate(parent), style(s) {}

    QSize sizeHint(const QStyleOptionViewItem& option, const QModelIndex& index) const override {
        if (style != RowStyle::Log) return QSize(0, 50);
        const auto* view = qobject_cast<const QListWidget*>(option.widget);
        const int width = view ? view->viewport()->width() : 240;
        const QRect text = QFontMetrics(font(12)).boundingRect(
            QRect(0, 0, qMax(80, width - 38), 2000), Qt::TextWordWrap,
            index.data(ModernList::Title).toString());
        return QSize(0, text.height() + 32);
    }

    void paint(QPainter* p, const QStyleOptionViewItem& option,
               const QModelIndex& index) const override {
        const qreal hover = index.data(ModernList::HoverValue).toDouble();
        const qreal enter = index.data(ModernList::EnterValue).toDouble();
        const bool selected = option.state & QStyle::State_Selected;
        const QColor accent = index.data(ModernList::Accent).value<QColor>();

        p->save();
        p->setRenderHint(QPainter::Antialiasing);
        p->setClipRect(option.rect);
        p->setOpacity(enter);
        QRectF card = QRectF(option.rect).adjusted(4, 3, -4, -3);
        card.translate((1.0 - enter) * 24 + hover * 2, 0);     // slide in, nudge on hover

        p->setPen(Qt::NoPen);
        p->setBrush(selected ? alpha(accent, 52) : alpha(ICE, int(12 + 22 * hover)));
        p->drawRoundedRect(card, 10, 10);
        if (selected || hover > 0.02)
            glowRect(*p, card, 10, accent, selected ? 0.6 : 0.35 * hover);

        const QString title = index.data(ModernList::Title).toString();
        const QString subtitle = index.data(ModernList::Subtitle).toString();

        if (style == RowStyle::Log) {
            p->setPen(Qt::NoPen);
            p->setBrush(accent);
            p->drawEllipse(QPointF(card.left() + 11, card.top() + 11), 3.5, 3.5);
            p->setFont(font(10));
            p->setPen(MUTED);
            p->drawText(QRectF(card.left() + 22, card.top() + 3, card.width() - 28, 16),
                        Qt::AlignVCenter, subtitle);
            p->setFont(font(12));
            p->setPen(TEXT);
            p->drawText(card.adjusted(22, 20, -6, -2), Qt::TextWordWrap, title);
            p->restore();
            return;
        }

        const QPointF centre(card.left() + 22, card.center().y());
        const qreal radius = 15 + hover;
        p->setPen(QPen(accent, 1.6));
        p->setBrush(alpha(accent, 28));
        p->drawEllipse(centre, radius, radius);
        p->setFont(font(11, true));
        p->setPen(TEXT);
        p->drawText(QRectF(centre.x() - 18, centre.y() - 10, 36, 20), Qt::AlignCenter,
                    index.data(ModernList::Badge).toString());

        qreal right = card.right() - 8;
        const QString trailing = index.data(ModernList::Trailing).toString();
        if (!trailing.isEmpty()) {
            p->setFont(font(11, true));
            const qreal w = QFontMetricsF(p->font()).horizontalAdvance(trailing) + 14;
            const QRectF pill(right - w, centre.y() - 10, w, 20);
            p->setPen(Qt::NoPen);
            p->setBrush(alpha(accent, 40));
            p->drawRoundedRect(pill, 10, 10);
            p->setPen(ICE);
            p->drawText(pill, Qt::AlignCenter, trailing);
            right = pill.left() - 6;
        }

        const qreal left = card.left() + 45;
        const int room = int(right - left);
        p->setFont(font(13, true));
        p->setPen(TEXT);
        p->drawText(QRectF(left, card.top() + 4, room, 18), Qt::AlignVCenter,
                    QFontMetrics(p->font()).elidedText(title, Qt::ElideRight, room));
        p->setFont(font(11));
        p->setPen(MUTED);
        p->drawText(QRectF(left, card.top() + 22, room, 18), Qt::AlignVCenter,
                    QFontMetrics(p->font()).elidedText(subtitle, Qt::ElideRight, room));
        p->restore();
    }

private:
    RowStyle style;
};
}

ModernList::ModernList(RowStyle style, QWidget* parent) : QListWidget(parent) {
    setItemDelegate(new RowDelegate(style, this));
    setMouseTracking(true);
    setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setResizeMode(QListView::Adjust);
    setFocusPolicy(Qt::NoFocus);
    setMinimumHeight(60);
    connect(&timer, &QTimer::timeout, this, [this]() { animate(); });
    timer.start(16);
}

QListWidgetItem* ModernList::addRow(const QString& badge, const QString& title,
                                    const QString& subtitle, const QString& trailing,
                                    const QColor& accent, int row) {
    QListWidgetItem* item = new QListWidgetItem;
    item->setData(Badge, badge);
    item->setData(Title, title);
    item->setData(Subtitle, subtitle);
    item->setData(Trailing, trailing);
    item->setData(Accent, accent);
    item->setData(HoverValue, 0.0);
    // later rows start further back, which gives a staggered entrance
    item->setData(EnterValue, row == 0 ? 0.0 : -0.12 * qMin(count(), 10));
    item->setToolTip(title);
    if (row < 0) addItem(item);
    else insertItem(row, item);
    return item;
}

void ModernList::animate() {
    for (int i = 0; i < count(); i++) {
        QListWidgetItem* it = item(i);
        const qreal enter = it->data(EnterValue).toDouble();
        if (enter < 1.0) it->setData(EnterValue, qMin(1.0, enter + 0.075));

        const qreal hover = it->data(HoverValue).toDouble();
        const qreal target = i == hoverRow ? 1.0 : 0.0;
        if (hover != target) {
            qreal next = hover + (target - hover) * 0.2;
            if (qAbs(target - next) < 0.01) next = target;
            it->setData(HoverValue, next);
        }
    }
}

void ModernList::mouseMoveEvent(QMouseEvent* event) {
    const QModelIndex index = indexAt(event->position().toPoint());
    hoverRow = index.isValid() ? index.row() : -1;
    QListWidget::mouseMoveEvent(event);
}

void ModernList::leaveEvent(QEvent* event) {
    hoverRow = -1;
    QListWidget::leaveEvent(event);
}
