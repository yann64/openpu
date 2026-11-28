#!/bin/sh
# SPDX-License-Identifier: MIT
# Full local quality gate: build + tests, ASan/UBSan tests, valgrind, clang-tidy, cppcheck.
# usage: tools/check.sh [build-root]   (default: ~/build/openpu-check)
set -eu

SRC=$(cd "$(dirname "$0")/.." && pwd)
OUT=${1:-"$HOME/build/openpu-check"}

step() { printf '\n==> %s\n' "$*"; }

step "debug build + tests"
cmake -S "$SRC" -B "$OUT/debug" -G Ninja -DCMAKE_BUILD_TYPE=Debug -DOPENPU_WERROR=ON >/dev/null
cmake --build "$OUT/debug"
ctest --test-dir "$OUT/debug" --output-on-failure

step "ASan + UBSan tests"
cmake -S "$SRC" -B "$OUT/asan" -G Ninja -DCMAKE_BUILD_TYPE=Debug -DOPENPU_SANITIZE=ON >/dev/null
cmake --build "$OUT/asan"
UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 ctest --test-dir "$OUT/asan" --output-on-failure

if command -v valgrind >/dev/null; then
    step "valgrind memcheck"
    valgrind --quiet --error-exitcode=1 --leak-check=full --errors-for-leak-kinds=definite \
        "$OUT/debug/tests/openpu_tests" >/dev/null
fi

if command -v clang-tidy >/dev/null; then
    step "clang-tidy"
    # Only our sources; compile_commands.json comes from the debug build.
    # Only files of this build: usb_haiku.cpp / usb_none.cpp are not compiled on Linux.
    find "$SRC/src" -name '*.cpp' -not -path '*/ui-*' -not -name 'usb_haiku.cpp' -not -name 'usb_none.cpp' -print0 |
        xargs -0 clang-tidy -p "$OUT/debug" --quiet --warnings-as-errors='*'
fi

if pkg-config --exists gtkmm-4.0; then
    step "GTK user interface build"
    cmake -S "$SRC" -B "$OUT/gtk" -G Ninja -DCMAKE_BUILD_TYPE=Debug -DOPENPU_WERROR=ON -DOPENPU_UI_GTK=ON \
        -DOPENPU_BUILD_TESTS=OFF >/dev/null
    cmake --build "$OUT/gtk"
    if command -v clang-tidy >/dev/null; then
        step "clang-tidy (GTK user interface)"
        find "$SRC/src/ui-gtk" -name '*.cpp' -print0 |
            xargs -0 clang-tidy -p "$OUT/gtk" --quiet --warnings-as-errors='*'
    fi
fi

if command -v cppcheck >/dev/null; then
    step "cppcheck"
    cppcheck --quiet --error-exitcode=1 --std=c++17 --enable=warning,performance,portability \
        --inline-suppr --suppress=missingIncludeSystem -I "$SRC/src/core/include" "$SRC/src"
fi

step "all checks passed"
