# Parallel Ecosystem Simulation

This repository contains a sequential and OpenMP-parallel implementation of an ecosystem simulation (foxes, rabbits, rocks).

Files:
- `ecosystem.cpp` — Sequential implementation.
- `ecosystem_omp.cpp` — OpenMP-ready implementation (falls back to serial if OpenMP not available).
- `run_examples.sh` — Test runner that compiles and runs examples in `ecosystem_examples/` and produces per-test outputs and diffs.
- `ecosystem_examples/` — Example input/output sets used for testing.

Build & test (macOS Intel example):

- Serial build:

```bash
g++ -std=c++17 -O2 -Wall ecosystem.cpp -o bin/ecosystem
```

- OpenMP build (macOS):

```bash
brew install libomp        # if not installed
clang++ -std=c++17 -O2 -Xpreprocessor -fopenmp \
  -I$(brew --prefix libomp)/include -L$(brew --prefix libomp)/lib -lomp \
  ecosystem_omp.cpp -o bin/ecosystem_omp
```

- Run tests:

```bash
./run_examples.sh
# or run a single test:
./run_examples.sh --test 100x100
```
