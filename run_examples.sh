#!/usr/bin/env bash
echo "Preparing to compile OpenMP version (ecosystem_omp.cpp)"
total=0
set -euo pipefail

PROJ_ROOT="$(cd "$(dirname "$0")" && pwd)"
EX_DIR="$PROJ_ROOT/ecosystem_examples"
BIN_DIR="$PROJ_ROOT/bin"
mkdir -p "$BIN_DIR"

ONLY_SERIAL=0
ONLY_OMP=0
SINGLE_TEST=""

usage() {
    cat <<EOF
Usage: $(basename "$0") [--only-serial] [--only-omp] [--test NAME]

Options:
  --only-serial    Run only the serial binary (skip building/running omp binary)
  --only-omp       Run only the OpenMP binary (skip building/running serial binary)
  --test NAME      Run a single test; NAME should match the input file after 'input' (e.g. '100x100' for 'input100x100')
EOF
}

while [ "$#" -gt 0 ]; do
    case "$1" in
        --only-serial) ONLY_SERIAL=1; shift ;;
        --only-omp) ONLY_OMP=1; shift ;;
        --test) SINGLE_TEST="$2"; shift 2 ;;
        -h|--help) usage; exit 0 ;;
        *) echo "Unknown arg: $1"; usage; exit 1 ;;
    esac
done

echo "Compiling serial: ecosystem.cpp -> $BIN_DIR/ecosystem"
if [ "$ONLY_OMP" -eq 0 ]; then
    if ! g++ -std=c++17 -O2 -Wall "$PROJ_ROOT/ecosystem.cpp" -o "$BIN_DIR/ecosystem"; then
        echo "ERROR: failed to compile ecosystem.cpp" >&2
        exit 1
    fi
fi

# Function: try to build OpenMP binary, with several fallbacks
build_omp_binary() {
    echo "Preparing to compile OpenMP version (ecosystem_omp.cpp)"
    TMP_TEST="$BIN_DIR/tmp_openmp_test.cpp"
    cat > "$TMP_TEST" <<'EOF'
#include <omp.h>
#include <iostream>
int main(){ std::cout<<"ok"; return 0; }
EOF

    OPENMP_SUPPORTED=0
    if g++ -std=c++17 -fopenmp "$TMP_TEST" -o "$BIN_DIR/tmp_openmp_test" 2>/dev/null; then
        OPENMP_SUPPORTED=1
        echo "g++ supports -fopenmp"
    fi
    # cleanup temporary files
    rm -f "$BIN_DIR/tmp_openmp_test" "$TMP_TEST" 2>/dev/null || true

    if [ "$OPENMP_SUPPORTED" -eq 1 ]; then
        echo "Compiling ecosystem_omp.cpp with -fopenmp"
        if ! g++ -std=c++17 -O2 -Wall -fopenmp "$PROJ_ROOT/ecosystem_omp.cpp" -o "$BIN_DIR/ecosystem_omp"; then
            echo "ERROR: failed to compile ecosystem_omp.cpp with -fopenmp" >&2
            return 1
        fi
        return 0
    fi

    echo "-fopenmp not supported by default g++. Trying clang + libomp (Homebrew)..."
    # If Homebrew libomp exists, try clang++ with the libomp flags
    if command -v clang++ >/dev/null 2>&1; then
        for prefix in /opt/homebrew /usr/local; do
            if [ -d "$prefix/include" ] && [ -d "$prefix/lib" ]; then
                echo "Attempting clang++ with libomp at $prefix"
                if clang++ -std=c++17 -O2 -Wall -Xpreprocessor -fopenmp \
                      -I"$prefix/include" -L"$prefix/lib" -lomp \
                      "$PROJ_ROOT/ecosystem_omp.cpp" -o "$BIN_DIR/ecosystem_omp" 2>/dev/null; then
                    echo "Compiled ecosystem_omp with clang++ + libomp"
                    return 0
                fi
            fi
        done
    fi

    echo "clang++ + libomp not available or compile failed. Will attempt to install libomp via Homebrew if available."
    if command -v brew >/dev/null 2>&1; then
        echo "Running: brew install libomp"
        if brew install libomp; then
            echo "Retrying clang++ with libomp (using Homebrew paths)..."
            prefix="$(brew --prefix libomp 2>/dev/null || true)"
            if [ -z "$prefix" ]; then
                prefix="$(brew --prefix 2>/dev/null || echo /opt/homebrew)"
            fi
            if clang++ -std=c++17 -O2 -Wall -Xpreprocessor -fopenmp \
                  -I"$prefix/include" -L"$prefix/lib" -lomp \
                  "$PROJ_ROOT/ecosystem_omp.cpp" -o "$BIN_DIR/ecosystem_omp" 2>/dev/null; then
                echo "Compiled ecosystem_omp with clang++ + libomp"
                return 0
            else
                echo "clang++ + libomp compile failed after installing libomp"
            fi
        else
            echo "brew install libomp failed or was skipped"
        fi
    else
        echo "Homebrew not found; cannot auto-install libomp"
    fi

    # Last resort: try brew GCC
    if command -v brew >/dev/null 2>&1; then
        echo "Attempting to install gcc via Homebrew and build with brewed g++"
        if brew install gcc; then
            # try typical brewed gcc binary names
            for gxx in g++-14 g++-13 g++-12 g++-11; do
                if command -v "/opt/homebrew/bin/$gxx" >/dev/null 2>&1 || command -v "/usr/local/bin/$gxx" >/dev/null 2>&1; then
                    BREW_GXX="$(command -v $gxx)" || true
                    echo "Found brewed g++: $BREW_GXX"
                    if "$BREW_GXX" -std=c++17 -O2 -Wall -fopenmp "$PROJ_ROOT/ecosystem_omp.cpp" -o "$BIN_DIR/ecosystem_omp" 2>/dev/null; then
                        echo "Compiled ecosystem_omp with brewed g++ ($BREW_GXX)"
                        return 0
                    fi
                fi
            done
            echo "Tried brewed g++ compilers but build failed"
        else
            echo "brew install gcc failed or was skipped"
        fi
    fi

    # Fallback: compile without OpenMP so correctness can be tested
    echo "Falling back: compiling ecosystem_omp.cpp without OpenMP (serial build)"
    if ! g++ -std=c++17 -O2 -Wall "$PROJ_ROOT/ecosystem_omp.cpp" -o "$BIN_DIR/ecosystem_omp"; then
        echo "ERROR: failed to compile ecosystem_omp.cpp (serial fallback)" >&2
        return 1
    fi
    return 0
}

if [ "$ONLY_SERIAL" -eq 0 ]; then
    if ! build_omp_binary; then
        echo "Failed to produce an omp-capable binary; a serial fallback may have been produced."
    fi
fi

echo "\nRunning tests in $EX_DIR"
passed=0
total=0

shopt -s nullglob
for inpath in "$EX_DIR"/input*; do
    [ -e "$inpath" ] || continue
    infile_basename="$(basename "$inpath")"
    if [ -n "$SINGLE_TEST" ]; then
        if [[ "$infile_basename" != "input$SINGLE_TEST" ]]; then
            continue
        fi
    fi
    suffix="${infile_basename#input}"
    expected_out="$EX_DIR/output${suffix}"
    if [ ! -f "$expected_out" ]; then
        echo "Skipping $infile_basename: expected output $expected_out not found"
        continue
    fi
    total=$((total+1))
    echo "\n=== Test $total: $infile_basename ==="

    serial_ok=0
    omp_ok=0

    serial_out="$BIN_DIR/serial_out${suffix}.txt"
    serial_time="$BIN_DIR/serial_time${suffix}.txt"
    omp_out="$BIN_DIR/omp_out${suffix}.txt"
    omp_time="$BIN_DIR/omp_time${suffix}.txt"
    serial_diff="$BIN_DIR/serial_diff${suffix}.txt"
    omp_diff="$BIN_DIR/omp_diff${suffix}.txt"

    if [ "$ONLY_OMP" -eq 0 ]; then
        echo "Running serial binary..."
        /usr/bin/time -p "$BIN_DIR/ecosystem" < "$inpath" > "$serial_out" 2> "$serial_time" || true

        if diff -u "$expected_out" "$serial_out" > "$serial_diff"; then
            echo "Serial: PASS"
            serial_ok=1
        else
            echo "Serial: FAIL (see $serial_diff)"
        fi

        echo "Serial time (from /usr/bin/time -p):"
        cat "$serial_time" || true
    fi

    if [ "$ONLY_SERIAL" -eq 0 ]; then
        echo "Running omp binary..."
        /usr/bin/time -p "$BIN_DIR/ecosystem_omp" < "$inpath" > "$omp_out" 2> "$omp_time" || true

        if diff -u "$expected_out" "$omp_out" > "$omp_diff"; then
            echo "OMP: PASS"
            omp_ok=1
        else
            echo "OMP: FAIL (see $omp_diff)"
        fi

        echo "OMP time (from /usr/bin/time -p):"
        cat "$omp_time" || true
    fi

    if { [ "$ONLY_OMP" -eq 1 ] || [ "$serial_ok" -eq 1 ]; } && { [ "$ONLY_SERIAL" -eq 1 ] || [ "$omp_ok" -eq 1 ]; }; then
        passed=$((passed+1))
        echo "Result: BOTH PASS (or only requested ones passed)"
    else
        echo "Result: some FAILED or were skipped"
    fi

done

echo "\nSummary: $passed / $total tests passed (according to requested builds)."

exit 0
