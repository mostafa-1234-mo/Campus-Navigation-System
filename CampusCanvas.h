// CampusCanvas.h - the interactive, animated campus map (QPainter).
// It only READS the graph. Node positions are visual data and live here.
#ifndef CAMPUSCANVAS_H
#define CAMPUSCANVAS_H

#include <QColor>
#include <QPainterPath>
#include <QPointF>
#include <QTimer>
#include <QVariantAnimation>
#include <QWidget>

#include "CampusGraph.h"

class CampusCanvas : public QWidget {
    Q_OBJECT
public:
    explicit CampusCanvas(const CampusGraph* graph, QWidget* parent = nullptr);

    void syncWithGraph();                       // call after ANY graph change
    void placeBuilding(int id, QPointF position);
    void setSelectedBuilding(int id);           // -1 clears the selection
    int selectedBuilding() const { return selectedId; }

    void startBfs(const BfsResult& result, int startId, int endId);
    void clearBfs();
    void setStepInterval(int milliseconds);

signals:
    void buildingSelected(int id);              // -1 = clicked empty space
    void bfsStepped(const QString& description, const QString& queueText);
    void bfsFinished(bool found);
    void bfsCleared();

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void leaveEvent(QEvent* event) override;

private:
    enum class NodeState { Unseen, Queued, Current, Visited };
    enum class Phase { Idle, Exploring, Route, Unreachable };

    struct NodeVisual {
        int id = -1;
        QPointF position;                       // world coordinates
        double emphasis = 0.0;                  // eased hover/selection, 0..1
        NodeState state = NodeState::Unseen;
        int parentId = -1;                      // BFS tree edge
        double appear = 0.0;                    // pop-in, 0..1
        double label = 0.0;                     // name pill opacity
        double tree = 0.0;                      // BFS tree edge growth
        double ripple = 1.0;                    // one-shot ring, 1 = finished
        double shake = 0.0;                     // "unreachable" feedback
    };

    const CampusGraph* graph;
    NodeVisual nodes[MAX_BUILDINGS];            // same order as the graph array
    int nodeCount = 0;

    int selectedId = -1;
    int hoveredId = -1;
    int draggedId = -1;
    QPointF dragOffset;

    QTimer frameTimer;                          // pulse + easing
    QTimer stepTimer;                           // one BFS dequeue per tick
    QVariantAnimation routeAnimation;           // dot travelling along the route
    double pulse = 0.0;
    double flow = 0.0;                          // moving light on the edges
    double routeProgress = 0.0;
    bool routeRevealed = false;

    BfsResult bfsResult;
    Phase phase = Phase::Idle;
    int nextStep = 0;
    int startId = -1;
    int endId = -1;

    void onFrame();
    void onBfsStep();
    void resetBfsState();

    int nodeIndex(int id) const;
    QString nameOf(int id) const;
    QPointF freePosition() const;

    double viewScale() const;
    QPointF viewOrigin() const;
    QPointF toWorld(QPointF widgetPoint) const;
    int nodeAt(QPointF worldPoint) const;

    QPainterPath edgePath(int fromIndex, int toIndex) const;
    bool isRouteHop(int fromId, int toId) const;

    void drawEdges(QPainter& painter) const;
    void drawRoute(QPainter& painter) const;
    void drawBadges(QPainter& painter) const;
    void drawNodes(QPainter& painter) const;
    void drawLegend(QPainter& painter) const;
};

#endif
