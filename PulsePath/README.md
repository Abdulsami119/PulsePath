# PulsePath: Emergency Ambulance Dispatch and Hospital Management System

A university Data Structures and Algorithms project in C++11. A dispatcher enters
emergencies on a city map. The system serves the most serious waiting case first,
sends the nearest free ambulance, takes the patient to the nearest hospital with a
free bed, and keeps finished cases in a searchable history.

## The five data structures (all written from scratch)

| Structure | File | Used for |
|---|---|---|
| Linked list | `include/LinkedList.h` | Road lists in the graph, status history of each case, routes |
| Binary heap | `include/Heap.h` | The waiting list (by severity, then arrival) and Dijkstra's priority queue |
| Hash table (separate chaining) | `include/HashTable.h` | Active cases, ambulances and hospitals by ID |
| AVL tree | `include/AVLTree.h` | Discharged-case history, sorted by ID |
| Weighted graph (adjacency list) | `include/Graph.h`, `src/Graph.cpp` | City roads and Dijkstra shortest paths |

No STL containers (`vector`, `list`, `map`, `queue` and so on) are used for these.

## Folder layout

```
PulsePath/
  include/   all headers (the four data-structure templates are header-only)
  src/       Graph.cpp, System.cpp, FileHandler.cpp, main.cpp (console), gui_main.cpp (SFML)
  data/      city_map.txt, ambulances.txt, hospitals.txt, cases.txt
  tests/     one test file per stage, plus test_main.cpp (the 14 edge cases)
  assets/    arial.ttf, front_ambulance.jpg (font and front-page image for the GUI)
  Makefile
```

## Requirements

- Windows with MinGW g++ (C++11). The console app and tests work with MinGW 6.3.0 or newer.
- For the GUI only: **MinGW 7.3.0 (32-bit, DW2)** and **SFML 2.5.1 GCC 7.3.0 MinGW (DW2) 32-bit**.
  The SFML build must match the compiler exactly.

## Build and run: console version

From the `PulsePath` folder in PowerShell:

```powershell
mingw32-make console
.\pulsepath.exe
```

Without make:

```powershell
g++ -std=c++11 -Wall -Wextra -Iinclude src\main.cpp src\FileHandler.cpp src\System.cpp src\Graph.cpp -o pulsepath.exe
```

Menu option 15 (Save) overwrites the data files. To try the program safely, use a copy:

```powershell
Copy-Item data data_demo -Recurse
.\pulsepath.exe data_demo
```

## Build and run: GUI version

1. Install SFML so that `C:\SFML\include` and `C:\SFML\lib` exist (change `SFML_DIR` in the Makefile if yours is elsewhere).
2. Copy `arial.ttf` from `C:\Windows\Fonts` into `assets`.
3. Copy these DLLs next to the `.exe`: `sfml-graphics-2.dll`, `sfml-window-2.dll`, `sfml-system-2.dll` (from `C:\SFML\bin`) and `libgcc_s_dw2-1.dll`, `libstdc++-6.dll`, `libwinpthread-1.dll` (from the 7.3.0 compiler's `bin` folder).
4. Put the 7.3.0 compiler first in PATH for this terminal and build:

```powershell
$env:Path = "C:\SFML\mingw32\bin;" + $env:Path
g++ --version
mingw32-make gui
.\pulsepath_gui.exe data_demo
```

Without make:

```powershell
g++ -std=c++11 -Wall -Wextra -Iinclude -IC:\SFML\include src\gui_main.cpp src\FileHandler.cpp src\System.cpp src\Graph.cpp -o pulsepath_gui.exe -LC:\SFML\lib -lsfml-graphics -lsfml-window -lsfml-system
```

## Run the tests

```powershell
mingw32-make test
```

Each test prints `[PASS]` or `[FAIL]` lines and ends with a `Passed/Failed` count.
`tests/test_main.cpp` covers the core edge cases plus the full workflow
(32 checks). Run it alone with:

```powershell
g++ -std=c++11 -Wall -Wextra -Iinclude tests\test_main.cpp src\FileHandler.cpp src\System.cpp src\Graph.cpp -o test_main.exe
.\test_main.exe
```

Expected totals: stage 2a 24, 2b 18, 3a 16, 3b 15, stage 4 30, 5a 34, 5b 25, 5c 22, 6a 52, 6b 47, main 32.

## How the system works

1. **Add:** a new case is validated, stored in the hash table, and inserted into the heap.
2. **Dispatch:** the top heap entry is inspected without removing it. Dijkstra runs once
   from the patient's node. The nearest free ambulance and the nearest hospital with a free
   bed are chosen (ties go to the smaller ID). If either is missing or unreachable, nothing
   changes. Otherwise the case leaves the heap, the ambulance becomes busy, a bed is
   reserved, and the status becomes Dispatched.
3. **Delivered:** status Delivered, the ambulance becomes free and moves to the hospital.
4. **Discharge:** status Discharged, the bed is freed, and the case moves from the hash
   table into the AVL history tree.

Status order is always Waiting, Dispatched, Delivered, Discharged. Other transitions are rejected.

## Data file formats

All four files allow blank lines and `#` comment lines.

- `city_map.txt`: node count; one line per node `id name x y`; road count; one line per road `nodeA nodeB length`.
- `ambulances.txt`: count; one line per ambulance `id location free` (`free` is 1 or 0).
- `hospitals.txt`: count; one line per hospital `id location totalBeds availableBeds`.
- `cases.txt`: `nextArrivalNumber eventCounter`; case count; one line per case
  `id name type location severity status ambulanceId hospitalId sequence historyCount` followed by a `status eventNumber` pair per history entry.

A missing or damaged file is reported with the file name and line number, and the program does not start with partial data.

## Complexity summary

| Operation | Cost |
|---|---|
| Heap insert / remove top | O(log n) |
| Dijkstra with a binary heap | O((V + E) log V) |
| Hash table lookup / insert / delete | O(1) average |
| AVL insert / search / delete | O(log n) worst case |
| Linked-list insert at head or tail | O(1) |
| Edit or cancel a waiting case | O(n) to find it in the heap, then O(log n) to repair the order |

## Limits and simplifications

- Roads are two-way with equal length in both directions (no one-way roads).
- Dispatch computes the shortest path and animates the ambulance along the route in the GUI; status transitions (`Delivered`, `Discharged`) are triggered explicitly by the dispatcher.
- If the top-priority case cannot be dispatched, nothing is dispatched, even if a lower case could be.
- Patient names and emergency types are one word each (use `_` for spaces).