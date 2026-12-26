#!/bin/bash
# 把 engine/live 編成瀏覽器用的 WASM：WASI_SDK=/path/to/wasi-sdk web/live/build.sh
cd "$(dirname "$0")/../.." && : "${WASI_SDK:?請設定 WASI_SDK}"
"$WASI_SDK/bin/clang++" --target=wasm32-wasip1 --sysroot="$WASI_SDK/share/wasi-sysroot" -std=c++20 -O3 -msimd128 -ffp-contract=off -fno-exceptions -fno-rtti -DNDEBUG -fvisibility=hidden -Wall -Wextra -Wno-misleading-indentation -Wno-missing-field-initializers \
  -mexec-model=reactor -Wl,-z,stack-size=1048576 -Wl,--strip-debug -Wl,--import-undefined -Wl,--gc-sections engine/live/wasm.cpp engine/live/live.cpp engine/geo/mesh.cpp engine/core/noise.cpp -o web/live/live.wasm && ls -l web/live/live.wasm | awk '{print $5, "bytes"}'
