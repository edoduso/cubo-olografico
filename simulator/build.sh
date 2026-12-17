#!/usr/bin/env bash
# Compila il codice condiviso del firmware in WebAssembly per il simulatore.
# Richiede zig (pip install ziglang). Uscita: simulator/cubo.wasm
set -euo pipefail
cd "$(dirname "$0")/.."
TMP=$(mktemp -d)
python3 -m ziglang cc -target wasm32-wasi -O2 -Wno-unknown-pragmas \
  -c firmware/src/core/qrcode.c -o "$TMP/qrcode.o"
python3 -m ziglang c++ -target wasm32-wasi -O2 -std=c++17 \
  -fno-exceptions -fno-rtti -Wno-unknown-pragmas \
  -Ifirmware/src -mexec-model=reactor -Wl,--export-dynamic -Wl,--strip-all \
  -o simulator/cubo.wasm \
  simulator/sim_main.cpp firmware/src/core/*.cpp "$TMP/qrcode.o"
rm -rf "$TMP"
ls -la simulator/cubo.wasm
