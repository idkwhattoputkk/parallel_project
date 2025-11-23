#include <iostream>
#include <vector>
#include <string>
#include <utility>
#include <algorithm>
#include <cstdint>
#include <cassert>

#ifdef _OPENMP
#include <omp.h>
#endif

using namespace std;

struct World {
    int R, C;
    vector<vector<int>> ent;     // 0 empty, 1 rock, 2 rabbit, 3 fox
    vector<vector<int>> rabProc; // rabbits procreation age
    vector<vector<int>> foxProc; // foxes procreation age
    vector<vector<int>> foxFood; // foxes starvation age
};

// Place a rabbit into the intermediate rabbit grid, with conflict resolution.
inline void placeRabbit(int x, int y, int age,
                        vector<vector<int>>& rabGen,
                        vector<vector<int>>& rabProcGen) {
    #pragma omp critical(rabbit_update)
    {
        if (rabGen[x][y] == 0) {
            rabGen[x][y] = 1;
            rabProcGen[x][y] = age;
        } else {
            // keep rabbit with older (greater) procreation age
            if (age > rabProcGen[x][y]) {
                rabProcGen[x][y] = age;
            }
        }
    }
}

// Place a fox into the intermediate fox grid, with conflict resolution.
inline void placeFox(int x, int y, int procAge, int foodAge,
                     vector<vector<int>>& foxNew,
                     vector<vector<int>>& foxProcNew,
                     vector<vector<int>>& foxFoodNew) {
    #pragma omp critical(fox_update)
    {
        if (foxNew[x][y] == 0) {
            foxNew[x][y] = 1;
            foxProcNew[x][y] = procAge;
            foxFoodNew[x][y] = foodAge;
        } else {
            int curProc = foxProcNew[x][y];
            int curFood = foxFoodNew[x][y];
            bool replace = false;
            // prefer fox with older procreation age
            if (procAge > curProc) {
                replace = true;
            } else if (procAge == curProc && foodAge < curFood) {
                // if same, prefer fox less hungry (smaller foodAge)
                replace = true;
            }
            if (replace) {
                foxProcNew[x][y] = procAge;
                foxFoodNew[x][y] = foodAge;
            }
        }
    }
}

// Mark a rabbit as eaten in the final rabbits grid.
inline void eatRabbit(int x, int y,
                      vector<vector<int>>& rabAlive,
                      vector<vector<int>>& rabProcAlive) {
    #pragma omp critical(rabbit_eaten)
    {
        rabAlive[x][y] = 0;
        rabProcAlive[x][y] = 0;
    }
}

int main() {
    ios::sync_with_stdio(false);
    cin.tie(nullptr);

    int GEN_PROC_RABBITS, GEN_PROC_FOXES, GEN_FOOD_FOXES;
    int N_GEN, R, C, N;

    if (!(cin >> GEN_PROC_RABBITS >> GEN_PROC_FOXES >> GEN_FOOD_FOXES
              >> N_GEN >> R >> C >> N)) {
        return 0;
    }

    World w;
    w.R = R;
    w.C = C;
    w.ent.assign(R, vector<int>(C, 0));
    w.rabProc.assign(R, vector<int>(C, 0));
    w.foxProc.assign(R, vector<int>(C, 0));
    w.foxFood.assign(R, vector<int>(C, 0));

    // Initial objects
    for (int i = 0; i < N; ++i) {
        string obj;
        int x, y;
        cin >> obj >> x >> y;
        if (obj == "ROCK") {
            w.ent[x][y] = 1;
        } else if (obj == "RABBIT") {
            w.ent[x][y] = 2;
            w.rabProc[x][y] = 0;
        } else if (obj == "FOX") {
            w.ent[x][y] = 3;
            w.foxProc[x][y] = 0;
            w.foxFood[x][y] = 0;
        }
    }

    const int dx[4] = {-1, 0, 1, 0};
    const int dy[4] = {0, 1, 0, -1};

    // Simulation over generations
    for (int gen = 0; gen < N_GEN; ++gen) {
        // 1) Increase ages of all animals (parallel over rows)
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

        // ---------- Rabbits stage ----------
        vector<vector<int>> rabGen(R, vector<int>(C, 0));
        vector<vector<int>> rabProcGen(R, vector<int>(C, 0));

        // Rabbits move/reproduce based on current world (w.ent)
        #pragma omp parallel for schedule(static)
        for (int x = 0; x < R; ++x) {
            for (int y = 0; y < C; ++y) {
                if (w.ent[x][y] != 2) continue; // not a rabbit

                // Find empty adjacent cells in current world
                vector<pair<int,int>> cand;
                for (int dir = 0; dir < 4; ++dir) {
                    int nx = x + dx[dir];
                    int ny = y + dy[dir];
                    if (nx < 0 || nx >= R || ny < 0 || ny >= C) continue;
                    if (w.ent[nx][ny] == 0) {
                        cand.emplace_back(nx, ny);
                    }
                }

                if (cand.empty()) {
                    // no move, rabbit stays
                    placeRabbit(x, y, w.rabProc[x][y], rabGen, rabProcGen);
                } else {
                    int P = (int)cand.size();
                    int idx = (gen + x + y) % P;
                    int tx = cand[idx].first;
                    int ty = cand[idx].second;

                    bool canReprod = (w.rabProc[x][y] >= GEN_PROC_RABBITS);
                    if (canReprod) {
                        // Parent moves, baby stays at original cell
                        placeRabbit(tx, ty, 0, rabGen, rabProcGen);  // parent
                        placeRabbit(x,  y, 0, rabGen, rabProcGen);   // baby
                    } else {
                        placeRabbit(tx, ty, w.rabProc[x][y], rabGen, rabProcGen);
                    }
                }
            }
        }

        // ---------- Foxes stage ----------
        vector<vector<int>> foxNew(R, vector<int>(C, 0));
        vector<vector<int>> foxProcNew(R, vector<int>(C, 0));
        vector<vector<int>> foxFoodNew(R, vector<int>(C, 0));

        // Rabbits after foxes: start from rabbits after rabbit stage
        vector<vector<int>> rabAlive = rabGen;
        vector<vector<int>> rabProcAlive = rabProcGen;

        auto hasRabbitSnapshot = [&](int x, int y) {
            return rabGen[x][y] == 1;      // snapshot: rabbits just after their move
        };
        auto isRock = [&](int x, int y) {
            return w.ent[x][y] == 1;
        };
        auto hasFoxCurrent = [&](int x, int y) {
            return w.ent[x][y] == 3;       // foxes at start of this generation
        };

        // Foxes move/eat based on snapshot (rabGen + w.ent)
        #pragma omp parallel for schedule(static)
        for (int x = 0; x < R; ++x) {
            for (int y = 0; y < C; ++y) {
                if (w.ent[x][y] != 3) continue; // not a fox

                int procAge = w.foxProc[x][y];
                int foodAge = w.foxFood[x][y];

                // 1) Try to eat a rabbit (based on rabbits snapshot)
                vector<pair<int,int>> rabCand;
                for (int dir = 0; dir < 4; ++dir) {
                    int nx = x + dx[dir];
                    int ny = y + dy[dir];
                    if (nx < 0 || nx >= R || ny < 0 || ny >= C) continue;
                    if (hasRabbitSnapshot(nx, ny)) {
                        rabCand.emplace_back(nx, ny);
                    }
                }

                if (!rabCand.empty()) {
                    int P = (int)rabCand.size();
                    int idx = (gen + x + y) % P;
                    int tx = rabCand[idx].first;
                    int ty = rabCand[idx].second;

                    // mark rabbit as eaten in final rabbits grid
                    eatRabbit(tx, ty, rabAlive, rabProcAlive);

                    bool canReprod = (procAge >= GEN_PROC_FOXES);
                    if (canReprod) {
                        // Parent at target, baby at original position
                        placeFox(tx, ty, 0, 0, foxNew, foxProcNew, foxFoodNew);
                        placeFox(x,  y, 0, 0, foxNew, foxProcNew, foxFoodNew);
                    } else {
                        // Parent moves, hunger reset to 0
                        placeFox(tx, ty, procAge, 0, foxNew, foxProcNew, foxFoodNew);
                    }

                } else {
                    // 2) No rabbits around, check starvation
                    if (foodAge >= GEN_FOOD_FOXES) {
                        // fox starves and dies
                        continue;
                    }

                    // 3) Try to move to an empty adjacent cell
                    // (snapshot: rock/fox from w.ent, rabbit from rabGen)
                    vector<pair<int,int>> emptyCand;
                    for (int dir = 0; dir < 4; ++dir) {
                        int nx = x + dx[dir];
                        int ny = y + dy[dir];
                        if (nx < 0 || nx >= R || ny < 0 || ny >= C) continue;
                        if (isRock(nx, ny)) continue;
                        if (hasFoxCurrent(nx, ny)) continue;
                        if (hasRabbitSnapshot(nx, ny)) continue;
                        emptyCand.emplace_back(nx, ny);
                    }

                    if (emptyCand.empty()) {
                        // stays in place, no reproduction
                        placeFox(x, y, procAge, foodAge,
                                 foxNew, foxProcNew, foxFoodNew);
                    } else {
                        int P = (int)emptyCand.size();
                        int idx = (gen + x + y) % P;
                        int tx = emptyCand[idx].first;
                        int ty = emptyCand[idx].second;

                        bool canReprod = (procAge >= GEN_PROC_FOXES);
                        if (canReprod) {
                            // Parent moves to target
                            placeFox(tx, ty, 0, foodAge,
                                     foxNew, foxProcNew, foxFoodNew);
                            // Baby stays at original pos, newborn not hungry
                            placeFox(x,  y, 0, 0,
                                     foxNew, foxProcNew, foxFoodNew);
                        } else {
                            placeFox(tx, ty, procAge, foodAge,
                                     foxNew, foxProcNew, foxFoodNew);
                        }
                    }
                }
            }
        }

        // ---------- Build next world state ----------
        World next;
        next.R = R;
        next.C = C;
        next.ent.assign(R, vector<int>(C, 0));
        next.rabProc.assign(R, vector<int>(C, 0));
        next.foxProc.assign(R, vector<int>(C, 0));
        next.foxFood.assign(R, vector<int>(C, 0));

        // Rocks stay
        for (int x = 0; x < R; ++x) {
            for (int y = 0; y < C; ++y) {
                if (w.ent[x][y] == 1) {
                    next.ent[x][y] = 1;
                }
            }
        }

        // Place foxes
        for (int x = 0; x < R; ++x) {
            for (int y = 0; y < C; ++y) {
                if (foxNew[x][y]) {
                    next.ent[x][y] = 3;
                    next.foxProc[x][y] = foxProcNew[x][y];
                    next.foxFood[x][y] = foxFoodNew[x][y];
                }
            }
        }

        // Place rabbits (only into cells that are still empty)
        for (int x = 0; x < R; ++x) {
            for (int y = 0; y < C; ++y) {
                if (rabAlive[x][y]) {
                    if (next.ent[x][y] == 0) {
                        next.ent[x][y] = 2;
                        next.rabProc[x][y] = rabProcAlive[x][y];
                    }
                }
            }
        }

        w = std::move(next);
    }

    // Count final objects (parallel reduction)
    int N_final = 0;
    #pragma omp parallel for reduction(+:N_final) schedule(static)
    for (int x = 0; x < R; ++x) {
        for (int y = 0; y < C; ++y) {
            if (w.ent[x][y] != 0) {
                ++N_final;
            }
        }
    }

    // Output header: same params, but N_GEN = 0, N = N_final
    cout << GEN_PROC_RABBITS << ' '
         << GEN_PROC_FOXES   << ' '
         << GEN_FOOD_FOXES   << ' '
         << 0                << ' '
         << R << ' ' << C << ' ' << N_final << "\n";

    // Output objects in row-major order
    for (int x = 0; x < R; ++x) {
        for (int y = 0; y < C; ++y) {
            if (w.ent[x][y] == 1) {
                cout << "ROCK " << x << ' ' << y << "\n";
            } else if (w.ent[x][y] == 2) {
                cout << "RABBIT " << x << ' ' << y << "\n";
            } else if (w.ent[x][y] == 3) {
                cout << "FOX " << x << ' ' << y << "\n";
            }
        }
    }

    return 0;
}
