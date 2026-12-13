#include "CampusGraph.h"

// ---------------------------------------------------------------- IntQueue

bool IntQueue::enqueue(int value) {
    if (isFull()) return false;
    rear = (rear + 1) % MAX_BUILDINGS;
    data[rear] = value;
    count++;
    return true;
}

bool IntQueue::dequeue(int& value) {
    if (isEmpty()) return false;
    value = data[front];
    front = (front + 1) % MAX_BUILDINGS;
    count--;
    return true;
}

int IntQueue::at(int offset) const {
    return data[(front + offset) % MAX_BUILDINGS];
}

// ---------------------------------------------------------------- helpers

const char* statusMessage(GraphStatus status) {
    switch (status) {
    case GraphStatus::Ok:              return "Done";
    case GraphStatus::Updated:         return "Path already existed: distance updated";
    case GraphStatus::CapacityFull:    return "Campus capacity reached";
    case GraphStatus::Empty:           return "There are no buildings";
    case GraphStatus::InvalidId:       return "Building ID must be positive";
    case GraphStatus::InvalidName:     return "Building name cannot be empty";
    case GraphStatus::DuplicateId:     return "A building with this ID already exists";
    case GraphStatus::NotFound:        return "Building not found";
    case GraphStatus::SelfLoop:        return "A path cannot connect a building to itself";
    case GraphStatus::InvalidDistance: return "Distance must be between 1 and 100000";
    case GraphStatus::PathNotFound:    return "That path does not exist";
    }
    return "Unknown error";
}

// Lower-cases ASCII letters only, so other UTF-8 text is left untouched.
static std::string toLowerAscii(std::string text) {
    for (char& c : text) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    }
    return text;
}

static bool isBlank(const std::string& text) {
    return text.find_first_not_of(" \t\r\n") == std::string::npos;
}

// ---------------------------------------------------------------- CampusGraph

// O(V + E)
CampusGraph::~CampusGraph() {
    for (int i = 0; i < count; i++) freeList(buildings[i].adjHead);
}

void CampusGraph::freeList(EdgeNode*& head) {
    while (head != nullptr) {
        EdgeNode* toDelete = head;
        head = head->next;
        delete toDelete;
    }
}

// Linear search: O(V)
int CampusGraph::findBuildingIndexById(int id) const {
    for (int i = 0; i < count; i++) {
        if (buildings[i].id == id) return i;
    }
    return -1;
}

// O(V * L), L = name length
int CampusGraph::findBuildingIndexByName(const std::string& text, int startIndex) const {
    if (count == 0 || isBlank(text)) return -1;
    if (startIndex < 0) startIndex = 0;
    const std::string wanted = toLowerAscii(text);
    for (int step = 0; step < count; step++) {
        int i = (startIndex + step) % count;
        if (toLowerAscii(buildings[i].name).find(wanted) != std::string::npos) return i;
    }
    return -1;
}

// O(V) for the duplicate check, O(1) to insert at the end of the array
GraphStatus CampusGraph::addBuilding(int id, const std::string& name) {
    if (count >= MAX_BUILDINGS) return GraphStatus::CapacityFull;
    if (id <= 0) return GraphStatus::InvalidId;
    if (isBlank(name)) return GraphStatus::InvalidName;
    if (findBuildingIndexById(id) != -1) return GraphStatus::DuplicateId;

    buildings[count].id = id;
    buildings[count].name = name;
    buildings[count].adjHead = nullptr;
    count++;
    return GraphStatus::Ok;
}

// O(V)
GraphStatus CampusGraph::updateBuilding(int id, const std::string& newName) {
    int index = findBuildingIndexById(id);
    if (index == -1) return GraphStatus::NotFound;
    if (isBlank(newName)) return GraphStatus::InvalidName;
    buildings[index].name = newName;
    return GraphStatus::Ok;
}

// O(V + E)
GraphStatus CampusGraph::deleteBuilding(int id) {
    if (count == 0) return GraphStatus::Empty;
    int target = findBuildingIndexById(id);
    if (target == -1) return GraphStatus::NotFound;

    // 1) free the deleted building's own outgoing edges
    freeList(buildings[target].adjHead);

    // 2) remove incoming edges and fix indices that are about to shift
    for (int i = 0; i < count; i++) {
        if (i == target) continue;
        removeDirectedEdge(i, target);
        for (EdgeNode* e = buildings[i].adjHead; e != nullptr; e = e->next) {
            if (e->destIndex > target) e->destIndex--;
        }
    }

    // 3) shift the array left to close the gap
    for (int i = target; i < count - 1; i++) buildings[i] = buildings[i + 1];
    count--;

    // 4) clear the vacated slot so no second pointer to a list remains
    buildings[count] = Building();
    return GraphStatus::Ok;
}

// O(degree(src)). New edges are inserted at the head of the list.
bool CampusGraph::addDirectedEdge(int srcIndex, int destIndex, int distance) {
    for (EdgeNode* e = buildings[srcIndex].adjHead; e != nullptr; e = e->next) {
        if (e->destIndex == destIndex) {       // duplicate: just update it
            e->distance = distance;
            return false;
        }
    }
    EdgeNode* node = new EdgeNode(destIndex, distance);
    node->next = buildings[srcIndex].adjHead;
    buildings[srcIndex].adjHead = node;
    return true;
}

// O(degree(src))
bool CampusGraph::removeDirectedEdge(int srcIndex, int destIndex) {
    EdgeNode* previous = nullptr;
    EdgeNode* current = buildings[srcIndex].adjHead;
    while (current != nullptr) {
        if (current->destIndex == destIndex) {
            if (previous == nullptr) buildings[srcIndex].adjHead = current->next;
            else previous->next = current->next;
            delete current;
            return true;
        }
        previous = current;
        current = current->next;
    }
    return false;
}

GraphStatus CampusGraph::addPath(int srcId, int destId, int distance, bool bidirectional) {
    int src = findBuildingIndexById(srcId);
    int dest = findBuildingIndexById(destId);
    if (src == -1 || dest == -1) return GraphStatus::NotFound;
    if (src == dest) return GraphStatus::SelfLoop;
    if (distance <= 0 || distance > MAX_DISTANCE) return GraphStatus::InvalidDistance;

    bool added = addDirectedEdge(src, dest, distance);
    if (bidirectional && addDirectedEdge(dest, src, distance)) added = true;
    return added ? GraphStatus::Ok : GraphStatus::Updated;
}

GraphStatus CampusGraph::deletePath(int srcId, int destId, bool bidirectional) {
    int src = findBuildingIndexById(srcId);
    int dest = findBuildingIndexById(destId);
    if (src == -1 || dest == -1) return GraphStatus::NotFound;

    bool removed = removeDirectedEdge(src, dest);
    if (bidirectional && removeDirectedEdge(dest, src)) removed = true;
    return removed ? GraphStatus::Ok : GraphStatus::PathNotFound;
}

const EdgeNode* CampusGraph::findEdge(int srcIndex, int destIndex) const {
    if (srcIndex < 0 || srcIndex >= count) return nullptr;
    for (const EdgeNode* e = buildings[srcIndex].adjHead; e != nullptr; e = e->next) {
        if (e->destIndex == destIndex) return e;
    }
    return nullptr;
}

int CampusGraph::edgeCount() const {
    int total = 0;
    for (int i = 0; i < count; i++) {
        for (const EdgeNode* e = buildings[i].adjHead; e != nullptr; e = e->next) total++;
    }
    return total;
}

// Breadth-First Search.
// The search itself is O(V + E): each building is enqueued at most once and
// each adjacency list is scanned at most once. Copying the queue into the
// trace (only needed for the animation) adds O(V^2) in the worst case.
// Extra space: O(V) for the search.
GraphStatus CampusGraph::bfs(int startId, int endId, BfsResult& result) const {
    result.found = false;
    result.pathLength = 0;
    result.totalDistance = 0;
    result.stepCount = 0;

    int start = findBuildingIndexById(startId);
    int end = findBuildingIndexById(endId);
    if (start == -1 || end == -1) return GraphStatus::NotFound;

    bool visited[MAX_BUILDINGS];
    int parent[MAX_BUILDINGS];
    for (int i = 0; i < count; i++) {
        visited[i] = false;
        parent[i] = -1;
    }

    IntQueue queue;
    visited[start] = true;
    queue.enqueue(start);

    int current = -1;
    while (queue.dequeue(current)) {
        BfsStep& step = result.steps[result.stepCount++];
        step.currentId = buildings[current].id;
        step.discoveredCount = 0;

        if (current == end) {
            result.found = true;
        } else {
            for (const EdgeNode* e = buildings[current].adjHead; e != nullptr; e = e->next) {
                int next = e->destIndex;
                if (!visited[next]) {
                    visited[next] = true;
                    parent[next] = current;
                    queue.enqueue(next);
                    step.discovered[step.discoveredCount++] = buildings[next].id;
                }
            }
        }

        step.queuedCount = queue.count;
        for (int i = 0; i < queue.count; i++) step.queued[i] = buildings[queue.at(i)].id;

        if (result.found) break;
    }

    if (!result.found) return GraphStatus::Ok;   // unreachable is a valid answer

    // Walk the parent chain backwards, then reverse it into result.path.
    int reversed[MAX_BUILDINGS];
    int length = 0;
    for (int i = end; i != -1; i = parent[i]) reversed[length++] = i;

    for (int i = 0; i < length; i++) {
        int index = reversed[length - 1 - i];
        result.path[i] = buildings[index].id;
        if (i > 0) {
            const EdgeNode* e = findEdge(reversed[length - i], index);
            if (e != nullptr) result.totalDistance += e->distance;
        }
    }
    result.pathLength = length;
    return GraphStatus::Ok;
}
