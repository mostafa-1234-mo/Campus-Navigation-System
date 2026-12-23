# Campus Navigation System (CF216)

C++17, Qt 6 Widgets.

## Run it in Visual Studio 2022
1. Install the "Desktop development with C++" workload, Qt 6 (MSVC 2022 64-bit kit) and the
   Qt Visual Studio Tools extension. In Extensions > Qt VS Tools > Qt Versions, add your Qt kit.
2. Create a new "Qt Widgets Application" project named CampusNavigation.
3. Remove the generated .cpp, .h and .ui files from the project and delete them from disk.
4. Copy the .h and .cpp files into the project folder, then Project > Add Existing Item and
   select all of them, including Widgets.h/.cpp, Theme.h and resources.qrc
   (keep the resources folder next to resources.qrc).
5. Project Properties > C/C++ > Language > C++ Language Standard: ISO C++17.
6. Build in x64 and press F5.

Alternative: File > Open > Folder on this folder and use the included CMakeLists.txt
(set CMAKE_PREFIX_PATH to your Qt kit, e.g. C:/Qt/6.x.x/msvc2022_64).

If the build fails with `No rule to make target '.../resources/campus.png'`, the project was
copied from another folder together with an old `build/` directory, whose CMake cache still
remembers the old absolute paths. Delete the `build` folder and build again; Qt Creator recreates
it for the current location. The background photo is `resources/campus.png` and is compiled into
the executable through resources.qrc.

## Files
| File | Contents |
|---|---|
| CampusGraph.h/.cpp | EdgeNode, Building, IntQueue, CampusGraph, BFS. No Qt. |
| CampusCanvas.h/.cpp | Map drawing, dragging, hover, BFS and route animation |
| MainWindow.h/.cpp | Sidebar, inspector, log, toast, style, startup data |
| Widgets.h/.cpp | Background photo, glass panels, animated lists |
| Theme.h | Shared colours, glow and building abbreviations |
| resources.qrc, resources/campus.png | Default background |
| main.cpp | Entry point |

## Demo script
1. Click Gate A: its linked list appears in the Inspector, in memory order.
2. Route tab, Gate A to Student Cafeteria: watch the queue. 3 hops, 380 m.
3. Admin Block to Student Cafeteria: 2 hops, 610 m, although a 4-hop route is only 480 m.
4. Gate A to Sports Complex: unreachable, because its paths only lead outwards.
5. Delete every building, then press Delete once more: empty-structure guard.

## Oral defense notes (V = buildings, E = directed edges)
| Operation | Time | Why |
|---|---|---|
| Find by ID | O(V) | linear search of the array |
| Add building | O(V) | duplicate check, then O(1) append |
| Delete building | O(V + E) | remove incoming edges, fix indices, shift array |
| Add / delete path | O(V + degree) | find both buildings, walk the list |
| BFS | O(V + E) | each vertex queued once, each list scanned once |
| BFS animation trace | O(V^2) extra | queue is copied after every step |

- **Why does BFS give the fewest edges?** The FIFO queue visits all buildings k hops away
  before any building k+1 hops away.
- **Why not the shortest distance?** BFS ignores weights; that would need Dijkstra.
- **Two routes with equal hops?** The one discovered first wins. New edges are inserted at the
  head of the list, so insertion order affects the choice.
- **Why do indices change on deletion?** The array is shifted, so every destIndex greater
  than the deleted index is decreased by one.
- **Is a two-way road one edge?** No, it is two directed edges, one in each list.
- **Where is STL/Qt used?** The core uses std::string for names only. The UI uses Qt widgets
  to display data; the graph never depends on them.
  ## Contributors
- Mostafa Mahmoud
