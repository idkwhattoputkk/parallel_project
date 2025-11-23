# Ecosystem Simulation: Sequential and Parallel Implementation with OpenMP

**Course:** Parallel Programming  
**Student(s):** Joan Emmanuel Umaña Grajales  
**Date:** 2025-11-23  

---

## 1. Introduction

This project implements a simulation of a simple ecosystem containing **foxes**, **rabbits**, and **rocks** on an `R × C` grid, as specified in the ecosystem project PDF. The goals are:

1. Implement a **sequential** version of the simulator that obeys all specified rules (movement, reproduction, starvation, and conflict resolution).
2. Develop a **parallel shared-memory** implementation using **OpenMP**, and compare its performance to the sequential version using different numbers of threads.

The simulator reads its configuration and initial state from **standard input** and prints the final state of the ecosystem to **standard output**, following the format defined in the assignment (first line with parameters, then one line per object).

---

## 2. Problem Description

The world is represented by a matrix of `R` rows and `C` columns. Each cell can be:

- Empty
- Occupied by a **rock**
- Occupied by a **rabbit**
- Occupied by a **fox**

Each generation applies the following rules.

### 2.1 Rabbits

- Move **orthogonally**: north, east, south, or west (no diagonals).
- In each generation, a rabbit tries to move to an **adjacent empty cell**.
- If there are several empty adjacent cells, the chosen cell is determined by:

  \[
  \text{index} = (G + X + Y) \bmod P
  \]

  where `G` is the generation number (starting at 0), `(X,Y)` is the current cell, and `P` is the number of candidate cells.

- If no adjacent empty cell exists, the rabbit stays in place.
- A rabbit can **procreate** whenever `GEN_PROC_RABBITS` generations have passed since it was born or last reproduced. When it moves at that age:
  - The **parent** moves to the new cell, with procreation age reset to 0.
  - A **baby rabbit** stays in the original cell, also with age 0.

### 2.2 Foxes

- Also move orthogonally (no diagonals).
- In each generation, a fox first tries to **eat a rabbit**:
  - It looks at adjacent cells for rabbits.
  - If there are one or more, it chooses one using the same `(G + X + Y) mod P` rule and moves there, eating the rabbit.
  - If there are no adjacent rabbits, it tries to move to an **adjacent empty cell** using the same rule.
  - If there are neither adjacent rabbits nor empty cells, it stays in place.
- Each fox has:
  - A **procreation age** counter.
  - A **hunger age** counter (generations since last eating a rabbit).
- If a fox’s hunger age reaches `GEN_FOOD_FOXES`, it **dies of starvation** and is removed from the grid before attempting to move to an empty cell.
- A fox can **procreate** whenever `GEN_PROC_FOXES` generations have passed since it was born or last reproduced. When it moves at that age:
  - The **parent** moves to the new cell with procreation age reset to 0.
  - A **baby fox** stays in the original cell, also with procreation age 0.
  - Hunger ages are set according to whether the fox ate in that generation.

### 2.3 Rocks

- Rocks are static and **never move**.
- No animal can occupy a cell with a rock.

### 2.4 Conflict Resolution

Within a generation, all **rabbits** move as if simultaneously, followed by all **foxes**, also moving as if simultaneously. The order in which they are processed in the implementation should **not affect** the final result.

If multiple animals target the same cell, the following rules apply:

- **Rabbits**: keep the one with **greater procreation age**, others die.
- **Foxes**: keep the one with **greater procreation age**; if tied, keep the **least hungry** fox (smallest hunger age).

---

## 3. Data Structures

In C++, the world is represented by:

- `ent[x][y]` – entity in each cell:
  - `0` = empty  
  - `1` = rock  
  - `2` = rabbit  
  - `3` = fox
- `rabProc[x][y]` – procreation age for rabbits.
- `foxProc[x][y]` – procreation age for foxes.
- `foxFood[x][y]` – hunger age for foxes (generations since last eaten).

These are stored as `vector<vector<int>>`, inside a `World` struct:

```cpp
struct World {
    int R, C;
    vector<vector<int>> ent;
    vector<vector<int>> rabProc;
    vector<vector<int>> foxProc;
    vector<vector<int>> foxFood;
};
```

This representation makes it easy to copy entire worlds between generations and to maintain additional information (like ages) per cell.

---

## 4. Sequential Implementation

The sequential version uses a loop over generations:

```cpp
for (int gen = 0; gen < N_GEN; ++gen) {
    // 1) Age update
    // 2) Rabbits stage
    // 3) Foxes stage
    // 4) Build next world
}
```

### 4.1 Age Update

At the start of each generation:

- For each rabbit: increment `rabProc[x][y]`.
- For each fox: increment `foxProc[x][y]` and `foxFood[x][y]`.

### 4.2 Rabbits Stage

I create temporary arrays:

- `rabGen[x][y]` – marks cells with rabbits after movement in this generation.
- `rabProcGen[x][y]` – procreation age of those rabbits.

For each rabbit in `w.ent`:

1. Collect valid adjacent **empty** cells in the current world.
2. If there are no candidates, the rabbit stays in place.
3. Otherwise, choose a target `(tx, ty)` using `(gen + x + y) % P`.
4. If `rabProc[x][y] >= GEN_PROC_RABBITS`:
   - The parent moves to `(tx, ty)` with procreation age 0.
   - A new rabbit (baby) remains in `(x, y)` with age 0.
5. Otherwise, the rabbit moves to `(tx, ty)` keeping its procreation age.

To handle multiple rabbits targeting the same cell, I use `placeRabbit(...)`, which keeps only the rabbit with the **largest** procreation age.

### 4.3 Foxes Stage

Rabbits after the rabbit stage are stored in:

- `rabGen` / `rabProcGen` → copied to `rabAlive` / `rabProcAlive`.

I also create:

- `foxNew[x][y]`, `foxProcNew[x][y]`, `foxFoodNew[x][y]` – foxes after this generation.

For each fox in the original world:

1. **Eat rabbits if possible**:
   - Look for adjacent rabbits (using the snapshot `rabGen`).
   - If any, select one with `(gen + x + y) % P` and move there, eating it.
   - Mark the rabbit as eaten in `rabAlive`.
   - If `foxProc[x][y] >= GEN_PROC_FOXES`:
     - Parent at target cell with procreation age 0 and hunger reset to 0.
     - Baby fox at the original cell with procreation and hunger age 0.
   - Otherwise:
     - Parent moves, `foxFood` reset to 0 (because it has eaten), `foxProc` unchanged.

2. **No adjacent rabbits**:
   - If `foxFood[x][y] >= GEN_FOOD_FOXES`, the fox dies from starvation.
   - Otherwise, look for adjacent **empty** cells (no rock, no fox, no rabbit in the snapshot).
   - If no empty cell exists, the fox stays in place without reproducing.
   - If there are candidates:
     - Choose a target using `(gen + x + y) % P`.
     - If `foxProc[x][y] >= GEN_PROC_FOXES`:
       - Parent moves to the target with procreation age 0 and hunger unchanged.
       - Baby fox stays in original position with procreation and hunger age 0.
     - Otherwise:
       - Parent moves and keeps its procreation and hunger ages.

To handle multiple foxes targeting the same cell, I use `placeFox(...)`, which keeps:

1. The fox with **larger** procreation age.
2. If tied, the one with **smaller** hunger age (less hungry).

### 4.4 Building the Next World

At the end of the generation:

1. Create a new empty `World next`.
2. Copy all rocks into `next.ent`.
3. Copy foxes from `foxNew` into `next`.
4. Copy remaining rabbits from `rabAlive` into still-empty cells in `next`.

Assign `w = next` and continue to the next generation.

---

## 5. Parallel Implementation (OpenMP)

The parallel version keeps the same semantics but uses **OpenMP** to parallelize work across rows of the matrix.

### 5.1 Parallelization Strategy

I apply **domain decomposition by rows**:

- Age update: parallel over `x` (rows).
- Rabbits stage: parallel over `x`.
- Foxes stage: parallel over `x`.

Example for the age update:

```cpp
#pragma omp parallel for schedule(static)
for (int x = 0; x < R; ++x) {
    for (int y = 0; y < C; ++y) {
        if (w.ent[x][y] == 2) {
            w.rabProc[x][y]++;
        } else if (w.ent[x][y] == 3) {
            w.foxProc[x][y]++;
            w.foxFood[x][y]++;
        }
    }
}
```

However, when multiple threads update shared grids (`rabGen`, `foxNew`, `rabAlive`), data races are possible. To avoid this, I use **critical sections** in small helper functions:

- `placeRabbit(...)` – protects writes to `rabGen` and `rabProcGen`.
- `placeFox(...)` – protects writes to `foxNew`, `foxProcNew`, `foxFoodNew`.
- `eatRabbit(...)` – protects removal of rabbits from `rabAlive` and `rabProcAlive`.

Example:

```cpp
inline void placeRabbit(int x, int y, int age,
                        vector<vector<int>>& rabGen,
                        vector<vector<int>>& rabProcGen) {
    #pragma omp critical(rabbit_update)
    {
        if (rabGen[x][y] == 0) {
            rabGen[x][y] = 1;
            rabProcGen[x][y] = age;
        } else if (age > rabProcGen[x][y]) {
            rabProcGen[x][y] = age;
        }
    }
}
```

The same idea is used for foxes, with an additional tie-break on hunger age.

### 5.2 Controlling the Number of Threads

The number of threads is controlled at runtime via `OMP_NUM_THREADS`:

#### Linux / macOS (bash)

```bash
export OMP_NUM_THREADS=1
./ecosystem < input.txt > out_1.txt

export OMP_NUM_THREADS=4
./ecosystem < input.txt > out_4.txt
```

#### Windows (PowerShell)

```powershell
$env:OMP_NUM_THREADS = "1"
.\ecosystem.exe < input.txt > out_1.txt

$env:OMP_NUM_THREADS = "4"
.\ecosystem.exe < input.txt > out_4.txt
```

All runs with different `OMP_NUM_THREADS` must produce **identical** output for correctness.

---

## 6. Experimental Setup

The OpenMP executable was compiled with:

```bash
g++ -std=c++17 -O2 -fopenmp ecosystem_omp.cpp -o ecosystem
```

The measurements reported here were taken in a **Linux sandbox environment** (container) with:

- Unknown CPU model (information not exposed by the environment).
- `g++` with optimization `-O2` and OpenMP enabled.

For the performance experiment I used the professor’s official **20×20 test case**:

- Input file: `input20x20`
- Output redirected to `/dev/null` to measure pure computation time.

I executed the program several times with different values of `OMP_NUM_THREADS`:

- `p ∈ {1, 2, 4, 8}`.
- For each `p`, 3 runs and the average time was computed.

---

## 7. Results and Discussion

### 7.1 Execution Time, Speedup and Efficiency (input20x20)

Let:

- `T1` be the average execution time with 1 thread.
- `Tp` be the average execution time with `p` threads.
- **Speedup**: `Sp = T1 / Tp`
- **Parallel efficiency**: `Ep = Sp / p`

Measured averages on `input20x20`:

- `T1 ≈ 0.154 s`
- `T2 ≈ 0.333 s`
- `T4 ≈ 0.531 s`
- `T8 ≈ 1.664 s`

From these, I obtain:

| Threads (p) | Avg time `Tp` [s] | Speedup `Sp = T1/Tp` | Efficiency `Ep = Sp/p` |
|-------------|-------------------|----------------------|------------------------|
| 1           | 0.154             | 1.000                | 1.000                  |
| 2           | 0.333             | 0.463                | 0.232                  |
| 4           | 0.531             | 0.291                | 0.073                  |
| 8           | 1.664             | 0.093                | 0.011                  |

### 7.2 Interpretation

For this **small test case** (20×20 grid):

- The **fastest execution** is with **1 thread**.  
- As I increase the number of threads, the program becomes **slower**, and both speedup and efficiency drop significantly.

This behavior is expected because:

1. The problem size is small: there is not enough computational work per generation to amortize the overhead of:
   - Creating and synchronizing OpenMP threads.
   - Barriers at the end of each `parallel for`.

2. The parallel implementation uses several **critical sections**:
   - `placeRabbit` (updates `rabGen` / `rabProcGen`).
   - `placeFox` (updates `foxNew` / `foxProcNew` / `foxFoodNew`).
   - `eatRabbit` (updates `rabAlive` / `rabProcAlive`).
   When the grid is dense, many threads try to update the same shared structures, causing **contention** and waiting time.

As a consequence, for a small grid like 20×20 and the corresponding number of generations in `input20x20`, the OpenMP overhead and contention outweigh the potential benefits of parallelization.

A reasonable conclusion is:

> For small instances, it is preferable to use the 1-thread configuration (which effectively behaves like a sequential run). The parallel version is more promising on **larger inputs** (e.g., 100×100, 200×200, many generations), where there is more work per generation.

---

## 8. Correctness Check vs Reference Output

To validate correctness, the program was run on `input20x20` with `OMP_NUM_THREADS=1` and its output was compared to the official reference file `output20x20`.

Result:

- The **header line** and the **list of entities** (positions and types) produced by the current implementation **do not match** the reference `output20x20`.
- This means that, although the logic is close to the specification, there are still differences with the instructor’s implementation.

Therefore:

- The current OpenMP implementation (and the underlying sequential logic) must be considered **work in progress** in terms of **functional correctness**.
- The performance measurements reported in Section 7 are valid for this implementation, but the program still needs further debugging and refinement to fully match the expected output for all provided test cases.

Potential reasons for mismatch (hypotheses):

- Slight differences in the order of applying rules (e.g., timing of starvation vs movement).
- Edge-case handling in conflict resolution when several animals target the same cell.
- Details in how the generation index `G` is used in the movement selection rule.

A recommended next step would be:

- Use very small custom test inputs (e.g. 3×3, 2–3 generations) where the entire evolution can be traced by hand.
- Compare each generation step by step with the expected behavior and adjust the implementation accordingly.
- Once the sequential version matches all official outputs, apply the same OpenMP strategy and revalidate.

---

## 9. Additional Requirements (Visualization and Statistics)

The assignment mentions additional aspects such as:

- Visual display of the simulation.
- Tracking and presenting statistics (e.g. population sizes over time).
- User controls (pause, speed, etc.).

In this implementation, the focus was on the **core simulation engine** and its **parallelization with OpenMP**. Visual interfaces and interactive controls were not implemented, but extension ideas include:

- Text-mode visualization (printing a small grid for each generation).
- Periodic logging of population counts to a CSV file.
- A simple GUI or web client that displays the evolution of the ecosystem in real time.

---

## 10. Conclusions

This project implemented:

- A **sequential** ecosystem simulator that approximates the rules for movement, reproduction, starvation, and conflict resolution for foxes and rabbits.
- A **parallel shared-memory** version using **OpenMP**, with domain decomposition by rows and conflict resolution implemented using critical sections.

The performance evaluation on the official **20×20 input** shows that:

- Parallelization **does not improve** performance for small instances; 1 thread is fastest.
- Increasing the number of threads leads to worse performance because of:
  - OpenMP overhead (thread management, barriers).
  - High contention on shared data structures protected by critical sections.

The project provided practical experience with:

- Shared-memory parallel programming using OpenMP.
- Identifying and avoiding data races.
- Measuring speedup and parallel efficiency.
- Understanding how problem size and synchronization overhead affect scalability.

Future work should focus on:

- **Debugging** the sequential logic until it exactly matches all reference outputs.
- Reducing synchronization overhead in the parallel version (e.g. using per-thread buffers and merging).
- Exploring performance on larger grids and numbers of generations, where parallelization is more beneficial.
- Optionally, integrating visualization and user interaction into the simulator.

---

_This report reflects the current state of the implementation and the measurements obtained on 2025-11-23. Some aspects (notably exact output matching) remain open for further refinement._
