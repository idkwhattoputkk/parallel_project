#include <iostream>
#include <vector>
#include <string>
#include <utility>
#include <algorithm>
#include <cstdint>
#include <cassert>

using namespace std;

struct World {
    int R, C;
    vector<vector<int>> ent;     // 0 empty, 1 rock, 2 rabbit, 3 fox
    vector<vector<int>> rabProc; // rabbits procreation age
    vector<vector<int>> foxProc; // foxes procreation age
    vector<vector<int>> foxFood; // foxes starvation age
};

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

    // Read initial objects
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

    // Simulation
    for (int gen = 0; gen < N_GEN; ++gen) {
        // 1) Increase ages of all animals
        for (int x = 0; x < R; ++x) {
            for (int y = 0; y < C; ++y) {
                if (w.ent[x][y] == 2) {
                    // rabbit
                    w.rabProc[x][y]++;
                } else if (w.ent[x][y] == 3) {
                    // fox
                    w.foxProc[x][y]++;
                    w.foxFood[x][y]++;
                }
            }
        }

        // ---------- Rabbits stage ----------
        vector<vector<int>> rabNew(R, vector<int>(C, 0));
        vector<vector<int>> rabProcNew(R, vector<int>(C, 0));

        auto placeRabbit = [&](int x, int y, int age) {
            if (rabNew[x][y] == 0) {
                rabNew[x][y] = 1;
                rabProcNew[x][y] = age;
            } else {
                // keep rabbit with older (greater) procreation age
                if (age > rabProcNew[x][y]) {
                    rabProcNew[x][y] = age;
                }
            }
        };

        for (int x = 0; x < R; ++x) {
            for (int y = 0; y < C; ++y) {
                if (w.ent[x][y] != 2) continue; // not a rabbit

                // Find empty adjacent cells (based on current world)
                vector<pair<int,int>> cand;
                for (int dir = 0; dir < 4; ++dir) {
                    int nx = x + dx[dir];
                    int ny = y + dy[dir];
                    if (nx < 0 || nx >= R || ny < 0 || ny >= C) continue;
                    if (w.ent[nx][ny] == 0) { // empty in current world
                        cand.emplace_back(nx, ny);
                    }
                }

                if (cand.empty()) {
                    // no move, rabbit stays
                    placeRabbit(x, y, w.rabProc[x][y]);
                } else {
                    int P = (int)cand.size();
                    int idx = (gen + x + y) % P;
                    int tx = cand[idx].first;
                    int ty = cand[idx].second;

                    bool canReprod = (w.rabProc[x][y] >= GEN_PROC_RABBITS);
                    if (canReprod) {
                        // Parent moves, baby stays at original cell
                        placeRabbit(tx, ty, 0);  // parent with reset age
                        placeRabbit(x,  y, 0);   // baby
                    } else {
                        placeRabbit(tx, ty, w.rabProc[x][y]);
                    }
                }
            }
        }

        // ---------- Foxes stage ----------
        vector<vector<int>> foxNew(R, vector<int>(C, 0));
        vector<vector<int>> foxProcNew(R, vector<int>(C, 0));
        vector<vector<int>> foxFoodNew(R, vector<int>(C, 0));

        auto placeFox = [&](int x, int y, int procAge, int foodAge) {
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
        };

        auto hasRabbitAfter = [&](int x, int y) {
            return rabNew[x][y] == 1;
        };
        auto isRock = [&](int x, int y) {
            return w.ent[x][y] == 1;
        };
        auto hasFoxCurrent = [&](int x, int y) {
            return w.ent[x][y] == 3;
        };

        for (int x = 0; x < R; ++x) {
            for (int y = 0; y < C; ++y) {
                if (w.ent[x][y] != 3) continue; // not a fox

                int procAge = w.foxProc[x][y];
                int foodAge = w.foxFood[x][y];

                // 1) Try to eat a rabbit (based on rabbits after movement)
                vector<pair<int,int>> rabCand;
                for (int dir = 0; dir < 4; ++dir) {
                    int nx = x + dx[dir];
                    int ny = y + dy[dir];
                    if (nx < 0 || nx >= R || ny < 0 || ny >= C) continue;
                    if (hasRabbitAfter(nx, ny)) {
                        rabCand.emplace_back(nx, ny);
                    }
                }

                if (!rabCand.empty()) {
                    int P = (int)rabCand.size();
                    int idx = (gen + x + y) % P;
                    int tx = rabCand[idx].first;
                    int ty = rabCand[idx].second;

                    // eat rabbit
                    rabNew[tx][ty] = 0;
                    rabProcNew[tx][ty] = 0;

                    bool canReprod = (procAge >= GEN_PROC_FOXES);
                    if (canReprod) {
                        // Parent at target, baby at original position
                        placeFox(tx, ty, 0, 0);
                        placeFox(x,  y, 0, 0);
                    } else {
                        // Parent moves, hunger reset to 0
                        placeFox(tx, ty, procAge, 0);
                    }

                } else {
                    // 2) No rabbits around, check starvation
                    if (foodAge >= GEN_FOOD_FOXES) {
                        // fox starves and dies
                        continue;
                    }

                    // 3) Try move to empty adjacent cell (after rabbits move)
                    vector<pair<int,int>> emptyCand;
                    for (int dir = 0; dir < 4; ++dir) {
                        int nx = x + dx[dir];
                        int ny = y + dy[dir];
                        if (nx < 0 || nx >= R || ny < 0 || ny >= C) continue;
                        if (isRock(nx, ny)) continue;
                        if (hasFoxCurrent(nx, ny)) continue;
                        if (hasRabbitAfter(nx, ny)) continue;
                        emptyCand.emplace_back(nx, ny);
                    }

                    if (emptyCand.empty()) {
                        // stays in place, no reproduction
                        placeFox(x, y, procAge, foodAge);
                    } else {
                        int P = (int)emptyCand.size();
                        int idx = (gen + x + y) % P;
                        int tx = emptyCand[idx].first;
                        int ty = emptyCand[idx].second;

                        bool canReprod = (procAge >= GEN_PROC_FOXES);
                        if (canReprod) {
                            // Parent moves to target
                            placeFox(tx, ty, 0, foodAge);
                            // Baby stays at original pos, newborn not hungry
                            placeFox(x,  y, 0, 0);
                        } else {
                            placeFox(tx, ty, procAge, foodAge);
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
                if (rabNew[x][y]) {
                    if (next.ent[x][y] == 0) {
                        next.ent[x][y] = 2;
                        next.rabProc[x][y] = rabProcNew[x][y];
                    }
                }
            }
        }

        w = std::move(next);
    }

    // Count final objects
    int N_final = 0;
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
