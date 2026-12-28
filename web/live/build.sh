#!/bin/bash
# 把瀏覽器用的引擎編成一個檔 web/live/engine.wasm.gz：engine/live（解資料、挑東西、算姿勢）＋ engine/web（畫圖、鏡頭、播放）＋著色器
#   WASI_SDK=/path/to/wasi-sdk web/live/build.sh
# 改了 engine/web、engine/live 或著色器（web/live/glsl、engine/gfx/shaders 的 material 和 shade）都要重編；忘了的話測試會說
set -euo pipefail; cd "$(dirname "$0")/../.."; : "${WASI_SDK:?請設定 WASI_SDK}"; OUT=$(mktemp -d); export OUT; trap 'rm -rf "$OUT"' EXIT
SRC=(engine/web/{main,render,people,stage,player,things,crate,gl}.cpp engine/live/{live,cast,comb,meshcodec,pack,plantcodec,bundle,walk}.cpp engine/gfx/sky.cpp engine/geo/mesh.cpp engine/core/{noise,json}.cpp)
GLSL=(web/live/glsl/*.glsl engine/gfx/shaders/{material,shade}.glsl)
# -O3 不要換成 -Os 省大小：Vec3 的 [i] 寫成 (&x)[i]，-Os 會把 y、z 省掉，按 W 變成往上飛（試過）
FLAGS=(--target=wasm32-wasip1 "--sysroot=$WASI_SDK/share/wasi-sysroot" -std=c++20 -O3 -msimd128 -ffp-contract=off -fno-exceptions -fno-rtti -DNDEBUG -fvisibility=hidden -ffunction-sections -fdata-sections -Wall -Wextra -Wno-misleading-indentation -Wno-missing-field-initializers -Wno-unused-but-set-variable "-I$OUT")

# 著色器：註解、縮排、符號旁邊的空白不必送給每個訪客（# 開頭的行照原樣，巨集的空白有意義；所以不要寫 a - -b，去掉空白就變成 a--b）。材質程式和電影版是同一份，只換掉查噪聲的兩行（瀏覽器用 8 位元的圖），圖片材質那一段不要
for f in "${GLSL[@]}"; do
  n=$(basename "$f"); printf '{"%s", R"GLSL(' "$n"
  if [ "$n" = material.glsl ]; then
    sed -e '/^Surf evalSurf(/,$d' -e '/^struct HitI/d' -e '/^const uint K_PLAIN/s/= \([0-9][0-9]*\)/= \1u/g' \
      -e 's/^vec4 nz(.*$/vec4 nz(vec3 p, float lod) { return (textureLod(tN, p * 0.125, lod) * 2.0 - 1.0) * vec4(1.25, 3.2, 3.2, 3.2); }/' -e 's/^vec4 wz(.*$/vec4 wz(vec3 p, float lod) { return (textureLod(tW, p * 0.125, lod) * 2.0 - 1.0) * vec4(1.5, 1.0, 1.0, 1.0); }/' "$f"
  else cat "$f"; fi | sed -e 's,//.*$,,' -e 's/^[[:space:]]*//' -e 's/[[:space:]]*$//' -e '/^$/d' -e '/^#/!s/ *\([-+*\/=<>(){},;?:&|!]\) */\1/g'
  printf ')GLSL"},\n'
done > "$OUT/shaders.inc"

printf '%s\n' "${SRC[@]}" | xargs -P 8 -I '{}' bash -c 'f=$1; shift; "$@" -c "$f" -o "$OUT/${f//\//_}.o" 2> "$OUT/${f//\//_}.log" || echo "$f 編不過"' _ '{}' "$WASI_SDK/bin/clang++" "${FLAGS[@]}"; cat "$OUT"/*.log; ! grep -q 'error:' "$OUT"/*.log || exit 1
# strip-all：連函式的名字也拿掉（壓縮後 15 KB，訪客用不到）。要看瀏覽器的效能圖時改成 --strip-debug
"$WASI_SDK/bin/clang++" "${FLAGS[@]}" -mexec-model=reactor -Wl,-z,stack-size=1048576 -Wl,--strip-all -Wl,--gc-sections "$OUT"/*.o -o "$OUT/engine.wasm"
gzip -9 -n -c "$OUT/engine.wasm" > web/live/engine.wasm.gz; echo "$(wc -c < "$OUT/engine.wasm" | tr -d ' ') → $(wc -c < web/live/engine.wasm.gz | tr -d ' ') bytes"
# 用到的每個原始檔記一筆 cksum：改了卻忘記重編，測試會說出來
{ "$WASI_SDK/bin/clang++" "${FLAGS[@]}" -MM "${SRC[@]}" | tr ' \\' '\n\n' | grep '^engine/' | sed -e ':a' -e 's,[^/]*/\.\./,,' -e 'ta'; printf '%s\n' "${GLSL[@]}"; } | sort -u | xargs cksum > web/live/engine.wasm.src
