#!/bin/bash
# 把 engine/live 編成瀏覽器用的 WASM：WASI_SDK=/path/to/wasi-sdk web/live/build.sh
cd "$(dirname "$0")/../.." && : "${WASI_SDK:?請設定 WASI_SDK}"
SRC=(engine/live/{wasm,live,cast,meshcodec,pack,plantcodec,bundle,walk}.cpp engine/gfx/sky.cpp engine/geo/mesh.cpp engine/core/noise.cpp)
"$WASI_SDK/bin/clang++" --target=wasm32-wasip1 --sysroot="$WASI_SDK/share/wasi-sysroot" -std=c++20 -O3 -msimd128 -ffp-contract=off -fno-exceptions -fno-rtti -DNDEBUG -fvisibility=hidden -Wall -Wextra -Wno-misleading-indentation -Wno-missing-field-initializers \
  -mexec-model=reactor -Wl,-z,stack-size=1048576 -Wl,--strip-debug -Wl,--gc-sections "${SRC[@]}" -o web/live/live.wasm && gzip -9 -n -c web/live/live.wasm > web/live/live.wasm.gz && rm web/live/live.wasm && ls -l web/live/live.wasm.gz | awk '{print $5, "bytes"}' &&
# 用到的每個原始檔記一筆 cksum：改了原始碼卻忘記重編，測試會說出來
"$WASI_SDK/bin/clang++" --target=wasm32-wasip1 --sysroot="$WASI_SDK/share/wasi-sysroot" -std=c++20 -MM "${SRC[@]}" | tr ' \\' '\n\n' | grep '^engine/' | sort -u | xargs cksum > web/live/live.wasm.src
