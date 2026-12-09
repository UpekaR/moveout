#!/usr/bin/env bash
# Builds build/moveout_engine and build/moveout_tests with g++ (or $CXX). No CMake needed.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
ENGINE="$ROOT/engine"
BUILD="$ROOT/build"
OBJ="$BUILD/obj"
CXX="${CXX:-g++}"
FLAGS=(-std=c++17 -O2 -Wall -Wextra -Wpedantic)
INCLUDES=(-I"$ENGINE/include" -I"$ENGINE/tests" -isystem "$ENGINE/third_party")

if ! command -v "$CXX" >/dev/null 2>&1; then
    echo "ERROR: $CXX was not found. Install g++ 9 or newer (e.g. sudo apt install g++, or xcode-select --install)." >&2
    exit 1
fi

LINK=()
case "$(uname -s)" in
    MINGW*|MSYS*|CYGWIN*) LINK=(-static); EXE=".exe" ;;
    *) EXE="" ;;
esac

mkdir -p "$OBJ/core" "$OBJ/tests"

echo "[1/4] Compiling engine core..."
CORE_OBJS=()
for f in "$ENGINE"/src/*.cpp; do
    name="$(basename "$f" .cpp)"
    [ "$name" = "main" ] && continue
    echo "    $name.cpp"
    "$CXX" "${FLAGS[@]}" "${INCLUDES[@]}" -c "$f" -o "$OBJ/core/$name.o" || { echo "ERROR: compilation failed." >&2; exit 1; }
    CORE_OBJS+=("$OBJ/core/$name.o")
done

echo "[2/4] Linking moveout_engine..."
"$CXX" "${FLAGS[@]}" "${INCLUDES[@]}" -c "$ENGINE/src/main.cpp" -o "$OBJ/main.o" || { echo "ERROR: compilation failed." >&2; exit 1; }
"$CXX" "${LINK[@]}" -o "$BUILD/moveout_engine$EXE" "$OBJ/main.o" "${CORE_OBJS[@]}" || { echo "ERROR: linking failed." >&2; exit 1; }

echo "[3/4] Compiling tests..."
TEST_OBJS=()
for f in "$ENGINE"/tests/*.cpp; do
    name="$(basename "$f" .cpp)"
    echo "    $name.cpp"
    "$CXX" "${FLAGS[@]}" "${INCLUDES[@]}" -c "$f" -o "$OBJ/tests/$name.o" || { echo "ERROR: compilation failed." >&2; exit 1; }
    TEST_OBJS+=("$OBJ/tests/$name.o")
done

echo "[4/4] Linking moveout_tests..."
"$CXX" "${LINK[@]}" -o "$BUILD/moveout_tests$EXE" "${TEST_OBJS[@]}" "${CORE_OBJS[@]}" || { echo "ERROR: linking failed." >&2; exit 1; }

echo
echo "Build OK:"
echo "    $BUILD/moveout_engine$EXE"
echo "    $BUILD/moveout_tests$EXE"
