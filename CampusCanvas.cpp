#include "CampusCanvas.h"

#include <QFontMetricsF>
#include <QMouseEvent>
#include <QPainter>
#include <QtMath>

#include <cmath>

#include "Theme.h"

namespace {
const double WORLD_W = 920.0;
const double WORLD_H = 620.0;
const double RADIUS = 28.0;

using theme::CYAN;
using theme::GREEN;
using theme::AMBER;
using theme::RED;
using theme::TEXT;
using theme::MUTED;
const QColor CARD = theme::NAVY_SOFT;
const QColor BACKGROUND = theme::NAVY;
const QColor BORDER(96, 125, 160);

QColor withAlpha(QColor color, int alpha) { return theme::alpha(color, alpha); }

// overshoots a little, then settles
double easeOutBack(double t) {
    const double u = t - 1;
    return 1 + 2.7 * u * u * u + 1.7 * u * u;
}

QFont pixelFont(int size, bool bold = false) {
    QFont font;
    font.setPixelSize(size);
    font.setBold(bold);
    return font;
}
}

CampusCanvas::CampusCanvas(const CampusGraph* campus, QWidget* parent)
    : QWidget(parent), graph(campus) {
    setMouseTracking(true);
    setMinimumSize(480, 360);

    connect(&frameTimer, &QTimer::timeout, this, &CampusCanvas::onFrame);
    frameTimer.start(16);

    stepTimer.setInterval(700);
    connect(&stepTimer, &QTimer::timeout, this, &CampusCanvas::onBfsStep);

    routeAnimation.setStartValue(0.0);
    routeAnimation.setEndValue(1.0);
    connect(&routeAnimation, &QVariantAnimation::valueChanged, this,
            [this](const QVariant& value) {
                routeProgress = value.toDouble();
                update();
            });
    connect(&routeAnimation, &QVariantAnimation::currentLoopChanged, this,
            [this](int) { routeRevealed = true; });
}

// ------------------------------------------------------------ graph sync

int CampusCanvas::nodeIndex(int id) const {
    for (int i = 0; i < nodeCount; i++) {
        if (nodes[i].id == id) return i;
    }
    return -1;
}

QString CampusCanvas::nameOf(int id) const {
    int i = graph->findBuildingIndexById(id);
    return i < 0 ? QString() : QString::fromStdString(graph->buildingAt(i).name);
}

// Picks the grid spot that is farthest from every existing node.
QPointF CampusCanvas::freePosition() const {
    QPointF best(WORLD_W / 2, WORLD_H / 2);
    double bestDistance = -1.0;
    for (int y = 70; y <= WORLD_H - 90; y += 60) {
        for (int x = 80; x <= WORLD_W - 80; x += 60) {
            double nearest = 1e9;
            for (int i = 0; i < nodeCount; i++) {
                double d = QLineF(QPointF(x, y), nodes[i].position).length();
                nearest = qMin(nearest, d);
            }
            if (nearest > bestDistance) {
                bestDistance = nearest;
                best = QPointF(x, y);
            }
        }
    }
    return best;
}

// The graph shifts indices on deletion, so visuals are matched by ID.
void CampusCanvas::syncWithGraph() {
    clearBfs();

    NodeVisual old[MAX_BUILDINGS];
    const int oldCount = nodeCount;
    for (int i = 0; i < oldCount; i++) old[i] = nodes[i];

    // Keep the survivors first, so new nodes can avoid all of them.
    nodeCount = 0;
    for (int i = 0; i < oldCount; i++) {
        if (graph->findBuildingIndexById(old[i].id) >= 0) nodes[nodeCount++] = old[i];
    }
    for (int i = 0; i < graph->buildingCount(); i++) {
        int id = graph->buildingAt(i).id;
        if (nodeIndex(id) < 0) {
            NodeVisual fresh;
            fresh.id = id;
            fresh.position = freePosition();
            fresh.appear = -0.12 * qMin(nodeCount, 10);
            nodes[nodeCount++] = fresh;
        }
    }

    // Reorder so that nodes[i] matches buildings[i].
    for (int i = 0; i < graph->buildingCount(); i++) {
        int j = nodeIndex(graph->buildingAt(i).id);
        if (j != i) {
            NodeVisual temp = nodes[i];
            nodes[i] = nodes[j];
            nodes[j] = temp;
        }
    }

    if (nodeIndex(selectedId) < 0) selectedId = -1;
    hoveredId = -1;
    draggedId = -1;
    update();
}

void CampusCanvas::placeBuilding(int id, QPointF position) {
    int i = nodeIndex(id);
    if (i >= 0) {
        nodes[i].position = position;
        update();
    }
}

void CampusCanvas::setSelectedBuilding(int id) {
    selectedId = nodeIndex(id) >= 0 ? id : -1;
    update();
}

// ------------------------------------------------------------ BFS animation

void CampusCanvas::resetBfsState() {
    stepTimer.stop();
    routeAnimation.stop();
    phase = Phase::Idle;
    nextStep = 0;
    routeProgress = 0.0;
    routeRevealed = false;
    for (int i = 0; i < nodeCount; i++) {
        nodes[i].state = NodeState::Unseen;
        nodes[i].parentId = -1;
        nodes[i].tree = 0.0;
        nodes[i].ripple = 1.0;
        nodes[i].shake = 0.0;
    }
}

void CampusCanvas::clearBfs() {
    const bool wasActive = phase != Phase::Idle;
    resetBfsState();
    update();
    if (wasActive) emit bfsCleared();
}

void CampusCanvas::startBfs(const BfsResult& result, int from, int to) {
    resetBfsState();
    bfsResult = result;
    startId = from;
    endId = to;
    phase = Phase::Exploring;

    int i = nodeIndex(startId);
    if (i >= 0) nodes[i].state = NodeState::Queued;

    emit bfsStepped(QString("Start: enqueue %1").arg(nameOf(startId)), nameOf(startId));
    stepTimer.start();
    update();
}

void CampusCanvas::setStepInterval(int milliseconds) {
    stepTimer.setInterval(milliseconds);
}

void CampusCanvas::onBfsStep() {
    // The previous "current" building is now fully processed.
    for (int i = 0; i < nodeCount; i++) {
        if (nodes[i].state == NodeState::Current) nodes[i].state = NodeState::Visited;
    }

    if (nextStep >= bfsResult.stepCount) {
        stepTimer.stop();
        if (bfsResult.found) {
            phase = Phase::Route;
            routeAnimation.setDuration(qMax(1, bfsResult.hopCount()) * 800);
            routeAnimation.setLoopCount(-1);
            routeAnimation.start();
        } else {
            phase = Phase::Unreachable;
            const int e = nodeIndex(endId);
            if (e >= 0) nodes[e].shake = 1.0;
        }
        update();
        emit bfsFinished(bfsResult.found);
        return;
    }

    const BfsStep& step = bfsResult.steps[nextStep++];
    int current = nodeIndex(step.currentId);
    if (current >= 0) {
        nodes[current].state = NodeState::Current;
        nodes[current].ripple = 0.0;
    }

    for (int i = 0; i < step.discoveredCount; i++) {
        int n = nodeIndex(step.discovered[i]);
        if (n >= 0) {
            nodes[n].state = NodeState::Queued;
            nodes[n].parentId = step.currentId;
        }
    }

    QString queueText;
    for (int i = 0; i < step.queuedCount; i++) {
        if (i > 0) queueText += " | ";
        queueText += nameOf(step.queued[i]);
    }
    if (queueText.isEmpty()) queueText = "(empty)";

    QString text = QString("Step %1: dequeue %2").arg(nextStep).arg(nameOf(step.currentId));
    if (step.currentId == endId) text += " - destination reached";
    else text += QString(", enqueue %1 new").arg(step.discoveredCount);

    emit bfsStepped(text, queueText);
    update();
}

void CampusCanvas::onFrame() {
    const int selectedIndex = nodeIndex(selectedId);
    for (int i = 0; i < nodeCount; i++) {
        NodeVisual& n = nodes[i];
        const bool focus = n.id == hoveredId || n.id == selectedId;
        n.emphasis += ((focus ? 1.0 : 0.0) - n.emphasis) * 0.18;

        // names appear only where they help, which keeps the map uncluttered
        bool named = focus || n.state == NodeState::Current;
        if (phase == Phase::Idle && selectedIndex >= 0)
            named = named || graph->findEdge(selectedIndex, i) != nullptr;
        if (phase != Phase::Idle) named = named || n.id == startId || n.id == endId;
        if (phase == Phase::Route) {
            for (int k = 0; k < bfsResult.pathLength; k++) named = named || bfsResult.path[k] == n.id;
        }
        n.label += ((named ? 1.0 : 0.0) - n.label) * 0.16;

        n.appear = qMin(1.0, n.appear + 0.035);
        if (n.parentId >= 0) n.tree = qMin(1.0, n.tree + 0.06);
        n.ripple = qMin(1.0, n.ripple + 0.025);
        n.shake = qMax(0.0, n.shake - 0.02);
    }
    pulse = std::fmod(pulse + 0.045, 6.283185307179586);
    flow = std::fmod(flow + 0.35, 1000.0);
    update();
}

// ------------------------------------------------------------ geometry

double CampusCanvas::viewScale() const {
    return qMin(width() / WORLD_W, height() / WORLD_H);
}

QPointF CampusCanvas::viewOrigin() const {
    const double s = viewScale();
    return QPointF((width() - WORLD_W * s) / 2, (height() - WORLD_H * s) / 2);
}

QPointF CampusCanvas::toWorld(QPointF widgetPoint) const {
    return (widgetPoint - viewOrigin()) / viewScale();
}

int CampusCanvas::nodeAt(QPointF worldPoint) const {
    for (int i = nodeCount - 1; i >= 0; i--) {   // topmost first
        if (QLineF(worldPoint, nodes[i].position).length() <= RADIUS + 4) return nodes[i].id;
    }
    return -1;
}

// Straight line, except when A->B and B->A have DIFFERENT distances:
// then each direction bends to its own side so both stay readable.
QPainterPath CampusCanvas::edgePath(int fromIndex, int toIndex) const {
    const QPointF a = nodes[fromIndex].position;
    const QPointF b = nodes[toIndex].position;
    QPainterPath path(a);

    const EdgeNode* forward = graph->findEdge(fromIndex, toIndex);
    const EdgeNode* backward = graph->findEdge(toIndex, fromIndex);
    const double length = QLineF(a, b).length();

    if (forward && backward && forward->distance != backward->distance && length > 1) {
        const QPointF normal(-(b.y() - a.y()) / length, (b.x() - a.x()) / length);
        path.quadTo((a + b) / 2 + normal * 55, b);
    } else {
        path.lineTo(b);
    }
    return path;
}

bool CampusCanvas::isRouteHop(int fromId, int toId) const {
    if (phase != Phase::Route) return false;
    for (int i = 0; i + 1 < bfsResult.pathLength; i++) {
        if (bfsResult.path[i] == fromId && bfsResult.path[i + 1] == toId) return true;
    }
    return false;
}

// ------------------------------------------------------------ painting

void CampusCanvas::paintEvent(QPaintEvent*) {
    QPainter painter(this);                     // transparent: the photo shows through
    painter.setRenderHint(QPainter::Antialiasing);

    painter.save();
    painter.translate(viewOrigin());
    painter.scale(viewScale(), viewScale());

    // No dim wash behind the map: the background photo is shown exactly as the
    // file stored it, and the nodes/badges carry their own dark plates so the
    // labels stay readable over a bright photo.

    drawEdges(painter);
    drawRoute(painter);
    drawBadges(painter);
    drawNodes(painter);
    painter.restore();

    drawLegend(painter);

    if (nodeCount == 0) {
        painter.setPen(TEXT);
        painter.setFont(pixelFont(16));
        painter.drawText(rect(), Qt::AlignCenter, "The campus is empty. Add a building to begin.");
    }
}

void CampusCanvas::drawEdges(QPainter& painter) const {
    // Pass 0 draws ordinary edges, pass 1 draws highlighted ones on top.
    for (int pass = 0; pass < 2; pass++) {
        for (int i = 0; i < graph->buildingCount(); i++) {
            for (const EdgeNode* e = graph->buildingAt(i).adjHead; e != nullptr; e = e->next) {
                const int j = e->destIndex;
                const EdgeNode* back = graph->findEdge(j, i);
                const bool twoWay = back != nullptr && back->distance == e->distance;
                if (twoWay && j < i) continue;          // draw a two-way road once

                const int fromId = nodes[i].id;
                const int toId = nodes[j].id;

                QColor color = withAlpha(CYAN, 175);
                double width = 1.8;
                bool highlighted = false;
                int treeChild = -1;                     // node reached over this edge

                if (phase == Phase::Idle && selectedId >= 0) {
                    // outgoing edges of the selected building (its linked list)
                    if (fromId == selectedId || (twoWay && toId == selectedId)) {
                        color = CYAN;
                        width = 3.2;
                        highlighted = true;
                    } else {
                        color = withAlpha(CYAN, 70);
                    }
                } else if (phase != Phase::Idle) {
                    color = withAlpha(MUTED, 75);
                    if (nodes[j].parentId == fromId) treeChild = j;
                    else if (twoWay && nodes[i].parentId == toId) treeChild = i;
                    highlighted = treeChild >= 0;
                }

                if (pass == 1 && !highlighted) continue;

                const QPainterPath path = edgePath(i, j);
                const double grow = qBound(0.0, qMin(nodes[i].appear, nodes[j].appear), 1.0);
                painter.setBrush(Qt::NoBrush);
                if (pass == 0) {
                    const QColor base = phase == Phase::Idle ? color : withAlpha(MUTED, 75);
                    QColor halo = withAlpha(base, int(base.alpha() * 0.22 * grow));
                    painter.setPen(QPen(halo, 7, Qt::SolidLine, Qt::RoundCap));
                    painter.drawPath(path);
                    painter.setPen(QPen(withAlpha(base, int(base.alpha() * grow)), 1.8,
                                        Qt::SolidLine, Qt::RoundCap));
                    painter.drawPath(path);
                    if (phase == Phase::Idle) {         // slow travelling light
                        QPen light(withAlpha(theme::ICE, int((highlighted ? 220 : 110) * grow)),
                                   2.0, Qt::CustomDashLine, Qt::RoundCap);
                        light.setDashPattern({ 3, 22 });
                        light.setDashOffset(-flow / 2.0);
                        painter.setPen(light);
                        painter.drawPath(path);
                    }
                    if (highlighted) continue;
                } else {
                    // BFS tree edges grow from the parent towards the child
                    QPainterPath lit = path;
                    if (treeChild >= 0) {
                        const double t = nodes[treeChild].tree;
                        const bool forward = treeChild == j;
                        lit = QPainterPath(path.pointAtPercent(forward ? 0 : 1));
                        for (int k = 1; k <= 40; k++) {
                            const double u = t * k / 40.0;
                            lit.lineTo(path.pointAtPercent(forward ? u : 1 - u));
                        }
                        color = CYAN;
                        width = 3.0;
                    }
                    painter.setPen(QPen(withAlpha(color, 55), width + 7, Qt::SolidLine, Qt::RoundCap));
                    painter.drawPath(lit);
                    painter.setPen(QPen(color, width, Qt::SolidLine, Qt::RoundCap));
                    painter.drawPath(lit);
                }

                const double length = path.length();
                if (!twoWay && length > 2 * RADIUS + 20) {   // arrow = one-way
                    // kept short of the node so its name label cannot hide it
                    const double tipLength = qMin(length * 0.74, length - RADIUS - 5);
                    const double tipAt = path.percentAtLength(tipLength);
                    const double baseAt = path.percentAtLength(tipLength - 14);
                    const QPointF tip = path.pointAtPercent(tipAt);
                    const QLineF shaft(tip, path.pointAtPercent(baseAt));
                    const QPointF base = shaft.p2();
                    const QPointF side(-shaft.dy() * 0.55, shaft.dx() * 0.55);
                    const QPointF triangle[3] = { tip, base + side, base - side };
                    painter.setPen(Qt::NoPen);
                    painter.setBrush(color.alpha() < 160 ? withAlpha(color, 200) : color);
                    painter.drawPolygon(triangle, 3);
                }

            }
        }
    }
}

// Drawn after the route beam so the distances stay readable.
void CampusCanvas::drawBadges(QPainter& painter) const {
    painter.setFont(pixelFont(12, true));
    for (int i = 0; i < graph->buildingCount(); i++) {
        for (const EdgeNode* e = graph->buildingAt(i).adjHead; e != nullptr; e = e->next) {
            const int j = e->destIndex;
            const EdgeNode* back = graph->findEdge(j, i);
            const bool twoWay = back != nullptr && back->distance == e->distance;
            if (twoWay && j < i) continue;

            const bool highlighted =
                (phase == Phase::Idle && (nodes[i].id == selectedId ||
                                          (twoWay && nodes[j].id == selectedId))) ||
                isRouteHop(nodes[i].id, nodes[j].id) ||
                (twoWay && isRouteHop(nodes[j].id, nodes[i].id));

            const QString label = QString("%1 m").arg(e->distance);
            const double w = QFontMetricsF(painter.font()).horizontalAdvance(label) + 14;
            const QPointF middle = edgePath(i, j).pointAtPercent(0.5);
            const QRectF badge(middle.x() - w / 2, middle.y() - 10, w, 20);
            painter.setOpacity(qBound(0.0, qMin(nodes[i].appear, nodes[j].appear), 1.0));
            painter.setPen(QPen(highlighted ? CYAN : withAlpha(CYAN, 80), 1));
            painter.setBrush(withAlpha(BACKGROUND, 220));
            painter.drawRoundedRect(badge, 10, 10);
            painter.setPen(highlighted ? TEXT : theme::ICE);
            painter.drawText(badge, Qt::AlignCenter, label);
            painter.setOpacity(1.0);
        }
    }
}

// Glowing beam that grows along the route, then a dot that keeps travelling.
void CampusCanvas::drawRoute(QPainter& painter) const {
    if (phase != Phase::Route || bfsResult.pathLength < 2) return;

    QPainterPath route;
    for (int i = 0; i + 1 < bfsResult.pathLength; i++) {
        const int a = nodeIndex(bfsResult.path[i]);
        const int b = nodeIndex(bfsResult.path[i + 1]);
        if (a < 0 || b < 0) return;
        if (i == 0) route = edgePath(a, b);
        else route.connectPath(edgePath(a, b));
    }

    const double reveal = routeRevealed ? 1.0 : routeProgress;
    QPainterPath beam(route.pointAtPercent(0));
    for (int i = 1; i <= 200; i++) beam.lineTo(route.pointAtPercent(reveal * i / 200.0));

    painter.setBrush(Qt::NoBrush);
    const int widths[3] = { 16, 9, 4 };
    const int alphas[3] = { 35, 80, 255 };
    for (int k = 0; k < 3; k++) {
        painter.setPen(QPen(withAlpha(GREEN, alphas[k]), widths[k], Qt::SolidLine,
                            Qt::RoundCap, Qt::RoundJoin));
        painter.drawPath(beam);
    }

    painter.setPen(Qt::NoPen);
    for (int k = 14; k >= 1; k--) {
        const double u = routeProgress - k * 0.012;
        if (u < 0) continue;
        painter.setBrush(withAlpha(theme::ICE, 150 - k * 10));
        painter.drawEllipse(route.pointAtPercent(u), 6.0 - k * 0.3, 6.0 - k * 0.3);
    }
    const QPointF dot = route.pointAtPercent(routeProgress);
    painter.setBrush(withAlpha(TEXT, 70));
    painter.drawEllipse(dot, 13, 13);
    painter.setBrush(TEXT);
    painter.drawEllipse(dot, 6, 6);
}

void CampusCanvas::drawNodes(QPainter& painter) const {
    const double wave = (qSin(pulse * 2) + 1) / 2;      // 0..1
    const int selectedIndex = nodeIndex(selectedId);

    for (int i = 0; i < nodeCount; i++) {
        const NodeVisual& node = nodes[i];
        if (node.appear <= 0) continue;
        const double breathe = (qSin(pulse + i * 0.7) + 1) / 2;
        const QPointF c = node.position + QPointF(qSin(node.shake * 40) * 7 * node.shake, 0);
        const double r = (RADIUS + 5 * node.emphasis) * easeOutBack(node.appear);

        QColor ring = CYAN;
        QColor fill = withAlpha(BACKGROUND, 105);          // hollow, glass-like
        bool neighbour = phase == Phase::Idle && selectedIndex >= 0 &&
                         graph->findEdge(selectedIndex, i) != nullptr;
        double strength = 0.55 + 0.15 * breathe + 0.45 * node.emphasis;

        if (node.id == hoveredId) ring = AMBER;
        if (node.id == selectedId) ring = GREEN;

        if (phase != Phase::Idle) {
            if (node.state == NodeState::Unseen) { ring = BORDER; strength = 0.15; }
            if (node.state == NodeState::Visited) { ring = CYAN; fill = withAlpha(CYAN, 70); }
            if (node.state == NodeState::Queued) { ring = CYAN; strength = 0.6 + 0.4 * wave; }
            if (node.state == NodeState::Current) { ring = TEXT; fill = withAlpha(CYAN, 150); strength = 1.0; }
            if (phase == Phase::Route) {
                for (int k = 0; k < bfsResult.pathLength; k++) {
                    if (bfsResult.path[k] == node.id) {
                        ring = GREEN;
                        fill = withAlpha(GREEN, 90);
                        strength = 0.75 + 0.25 * wave;
                    }
                }
            }
            if (node.id == startId) { ring = GREEN; strength = qMax(strength, 0.7); }
            if (node.id == endId) {
                ring = phase == Phase::Unreachable ? RED : AMBER;
                strength = qMax(strength, 0.7);
            }
        }

        painter.setOpacity(qBound(0.0, node.appear * 2, 1.0));

        // outer glow
        const double outer = r + 12 + 7 * strength;
        QRadialGradient gradient(c, outer);
        gradient.setColorAt(0.0, withAlpha(ring, 0));
        gradient.setColorAt(qBound(0.0, (r - 5) / outer, 1.0), withAlpha(ring, 0));
        gradient.setColorAt(qBound(0.0, r / outer, 1.0), withAlpha(ring, int(175 * strength)));
        gradient.setColorAt(1.0, withAlpha(ring, 0));
        painter.setPen(Qt::NoPen);
        painter.setBrush(gradient);
        painter.drawEllipse(c, outer, outer);

        painter.setBrush(Qt::NoBrush);
        if (node.ripple < 1.0) {                       // BFS dequeue ripple
            painter.setPen(QPen(withAlpha(CYAN, int(220 * (1 - node.ripple))), 2));
            painter.drawEllipse(c, r + 34 * node.ripple, r + 34 * node.ripple);
        }
        if (node.state == NodeState::Queued && phase == Phase::Exploring) {
            painter.setPen(QPen(withAlpha(CYAN, int(230 - 180 * wave)), 2));
            painter.drawEllipse(c, r + 5 + 8 * wave, r + 5 + 8 * wave);
        }
        if (neighbour) {                               // slowly rotating marker
            QPen dashed(CYAN, 1.8, Qt::CustomDashLine, Qt::RoundCap);
            dashed.setDashPattern({ 4, 4 });
            dashed.setDashOffset(flow / 4.0);
            painter.setPen(dashed);
            painter.drawEllipse(c, r + 8, r + 8);
        }

        painter.setPen(QPen(ring, 2.4));
        painter.setBrush(fill);
        painter.drawEllipse(c, r, r);

        const int index = graph->findBuildingIndexById(node.id);
        const QString mark = index < 0 ? QString() : theme::shortName(*graph, index);
        painter.setPen(TEXT);
        painter.setFont(pixelFont(mark.size() > 2 ? 14 : 17, true));
        painter.drawText(QRectF(c.x() - r, c.y() - r, 2 * r, 2 * r), Qt::AlignCenter, mark);

        if (node.label > 0.02) {                       // name pill fades and slides in
            painter.setOpacity(node.label);
            painter.setFont(pixelFont(13, true));
            const QFontMetricsF metrics(painter.font());
            const QString name = metrics.elidedText(nameOf(node.id), Qt::ElideRight, 170);
            const double w = metrics.horizontalAdvance(name) + 18;
            const QRectF pill(c.x() - w / 2, c.y() + r + 3 + 6 * node.label, w, 22);
            painter.setPen(QPen(withAlpha(ring, 150), 1));
            painter.setBrush(withAlpha(BACKGROUND, 235));
            painter.drawRoundedRect(pill, 11, 11);
            painter.setPen(TEXT);
            painter.drawText(pill, Qt::AlignCenter, name);
        }
        painter.setOpacity(1.0);
    }
}

void CampusCanvas::drawLegend(QPainter& painter) const {
    const char* labels[4] = { "Explored", "Start / route", "Destination / hover", "Unreachable" };
    const QColor colors[4] = { CYAN, GREEN, AMBER, RED };

    painter.setFont(pixelFont(12));
    const QFontMetricsF metrics(painter.font());
    double total = 12;
    for (int i = 0; i < 4; i++) total += 26 + metrics.horizontalAdvance(labels[i]);

    const auto capsule = [&painter](const QRectF& r) {
        painter.setPen(QPen(withAlpha(CYAN, 90), 1));
        painter.setBrush(withAlpha(BACKGROUND, 205));
        painter.drawRoundedRect(r, r.height() / 2, r.height() / 2);
    };

    double x = (width() - total) / 2;
    const double y = height() - 22;
    capsule(QRectF(x, y - 14, total, 28));
    x += 12;
    for (int i = 0; i < 4; i++) {
        painter.setPen(Qt::NoPen);
        painter.setBrush(colors[i]);
        painter.drawEllipse(QPointF(x + 4, y), 4, 4);
        painter.setPen(TEXT);
        painter.drawText(QPointF(x + 13, y + 4), labels[i]);
        x += 26 + metrics.horizontalAdvance(labels[i]);
    }
    const QString hint = "Drag to rearrange  |  Arrow = one-way";
    const double w = metrics.horizontalAdvance(hint) + 28;
    const QRectF top((width() - w) / 2, 4, w, 26);
    capsule(top);
    painter.setPen(theme::ICE);
    painter.drawText(top, Qt::AlignCenter, hint);
}

// ------------------------------------------------------------ mouse

void CampusCanvas::mousePressEvent(QMouseEvent* event) {
    if (event->button() != Qt::LeftButton) return;
    const QPointF world = toWorld(event->position());
    const int id = nodeAt(world);

    if (id >= 0) {
        draggedId = id;
        dragOffset = nodes[nodeIndex(id)].position - world;
        setCursor(Qt::ClosedHandCursor);
    } else if (phase == Phase::Route || phase == Phase::Unreachable) {
        clearBfs();
    }
    selectedId = id;
    update();
    emit buildingSelected(id);
}

void CampusCanvas::mouseMoveEvent(QMouseEvent* event) {
    const QPointF world = toWorld(event->position());

    if (draggedId >= 0) {
        const int i = nodeIndex(draggedId);
        if (i >= 0) {
            const QPointF target = world + dragOffset;
            nodes[i].position = QPointF(qBound(40.0, target.x(), WORLD_W - 40),
                                        qBound(40.0, target.y(), WORLD_H - 70));
            update();
        }
        return;
    }

    const int id = nodeAt(world);
    if (id != hoveredId) {
        hoveredId = id;
        setCursor(id >= 0 ? Qt::OpenHandCursor : Qt::ArrowCursor);
        update();
    }
}

void CampusCanvas::mouseReleaseEvent(QMouseEvent*) {
    draggedId = -1;
    setCursor(hoveredId >= 0 ? Qt::OpenHandCursor : Qt::ArrowCursor);
}

void CampusCanvas::leaveEvent(QEvent*) {
    hoveredId = -1;
    update();
}
