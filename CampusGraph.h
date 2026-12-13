// CampusGraph.h
// CF216 Data Structures - Campus Navigation System
// Pure C++17 (no Qt). The graph, linked lists, queue and BFS are all manual:
// no std::vector / list / queue / map and no Qt containers.
//
// V = number of buildings, E = number of directed edges.
#ifndef CAMPUSGRAPH_H
#define CAMPUSGRAPH_H

#include <string>

const int MAX_BUILDINGS = 50;
const int MAX_DISTANCE = 100000;   // keeps route totals far from int overflow

// One directed edge: a node in a building's singly linked adjacency list.
struct EdgeNode {
    int destIndex;      // index of the destination inside the buildings array
    int distance;       // metres
    EdgeNode* next;

    EdgeNode(int dest, int dist) : destIndex(dest), distance(dist), next(nullptr) {}
};

// A vertex: one building plus the head of its outgoing-edge list.
struct Building {
    int id = -1;
    std::string name;
    EdgeNode* adjHead = nullptr;
};

// Circular array queue, used only by BFS. Every operation is O(1).
struct IntQueue {
    int data[MAX_BUILDINGS];
    int front = 0;
    int rear = -1;
    int count = 0;

    bool isEmpty() const { return count == 0; }
    bool isFull() const { return count == MAX_BUILDINGS; }
    bool enqueue(int value);
    bool dequeue(int& value);
    int at(int offset) const;   // read the offset-th item from the front
};

enum class GraphStatus {
    Ok,
    Updated,            // the path already existed, its distance was changed
    CapacityFull,
    Empty,
    InvalidId,
    InvalidName,
    DuplicateId,
    NotFound,
    SelfLoop,
    InvalidDistance,
    PathNotFound
};

const char* statusMessage(GraphStatus status);

// What happened when BFS dequeued one building (used for the animation).
// All values are building IDs.
struct BfsStep {
    int currentId;
    int discovered[MAX_BUILDINGS];   // neighbours enqueued during this step
    int discoveredCount;
    int queued[MAX_BUILDINGS];       // queue contents after this step
    int queuedCount;
};

struct BfsResult {
    bool found = false;
    int path[MAX_BUILDINGS];         // building IDs, start -> destination
    int pathLength = 0;              // number of buildings on the path
    int totalDistance = 0;
    BfsStep steps[MAX_BUILDINGS];
    int stepCount = 0;

    int hopCount() const { return pathLength > 0 ? pathLength - 1 : 0; }
};

class CampusGraph {
public:
    CampusGraph() = default;
    ~CampusGraph();

    // The graph owns raw pointers, so copying it would cause a double delete.
    CampusGraph(const CampusGraph&) = delete;
    CampusGraph& operator=(const CampusGraph&) = delete;

    // Buildings (vertices)
    GraphStatus addBuilding(int id, const std::string& name);
    GraphStatus updateBuilding(int id, const std::string& newName);
    GraphStatus deleteBuilding(int id);

    // Search
    int findBuildingIndexById(int id) const;
    // First building whose name contains 'text' (ASCII case ignored),
    // looking from startIndex and wrapping around. Returns -1 if none.
    int findBuildingIndexByName(const std::string& text, int startIndex = 0) const;

    // Pathways (edges)
    GraphStatus addPath(int srcId, int destId, int distance, bool bidirectional);
    GraphStatus deletePath(int srcId, int destId, bool bidirectional);

    // Read-only access for the user interface
    int buildingCount() const { return count; }
    const Building& buildingAt(int index) const { return buildings[index]; }  // 0 <= index < buildingCount()
    const EdgeNode* findEdge(int srcIndex, int destIndex) const;
    int edgeCount() const;

    // Route with the FEWEST EDGES (not necessarily the shortest distance).
    GraphStatus bfs(int startId, int endId, BfsResult& result) const;

private:
    Building buildings[MAX_BUILDINGS];
    int count = 0;

    bool addDirectedEdge(int srcIndex, int destIndex, int distance);  // true if new
    bool removeDirectedEdge(int srcIndex, int destIndex);             // true if removed
    void freeList(EdgeNode*& head);
};

#endif
