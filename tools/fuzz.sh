#!/bin/bash
# 讀場景檔的模糊測試：把好的包隨便改壞（改位元組、截斷、把個數改很大、接上別的包），再做一遍網頁收到場景會做的事。
# 有 AddressSanitizer 和 UndefinedBehaviorSanitizer 看著：讀寫過界、整數溢位、用太多記憶體、跑太久都會停下來，印出怎麼重現。
#   tools/fuzz.sh                       手工做的小場景（tests/review.cpp），八份同時跑，共一萬六千次
#   tools/fuzz.sh -n 5000 a.i2m b.i2m   每一份跑五千次，一半用這些檔裡的包
#   tools/fuzz.sh -s 種子 -o 第幾次 …   只做那一次（出錯時印的那一行；後面的檔案要一樣）
set -euo pipefail; R=$(cd "$(dirname "$0")/.." && pwd); O=${OUT:-$R/build/fuzz}; mkdir -p "$O"; J=${J:-8}
CC=(${CXX:-clang++} -std=c++20 -O1 -g -fsanitize=address,undefined,float-cast-overflow -fno-sanitize-recover=all -fno-omit-frame-pointer -ffp-contract=off -fno-math-errno -Wno-attributes -Wno-unknown-attributes -Wno-ignored-attributes -DFUZZ_MAIN "-I$O" "-I$R" ${FLAGS:-})
# 假的顯示卡：gl.h 列的每個函式都什麼也不做；tests/review.cpp 自己寫的那幾個（會檢查大小）優先。著色器也不必有
{ echo '#include "engine/web/gl.h"'; grep -o 'GLI([^;]*);' "$R/engine/web/gl.h" | sed -E 's/^GLI\(([a-z]+), ([A-Za-z0-9]+)(, )?(.*)\);$/extern "C" __attribute__((weak)) \1 gl_\2(\4) { return (\1)1; }/'; } > "$O/fakegl.cpp"; echo '{"none", ""},' > "$O/shaders.inc"
SRC=("$R"/tests/review.cpp "$O"/fakegl.cpp "$R"/engine/web/{gl,crate,people,stage}.cpp "$R"/engine/live/{live,cast,comb,meshcodec,pack,plantcodec,bundle,walk}.cpp "$R"/engine/gfx/sky.cpp "$R"/engine/geo/mesh.cpp "$R"/engine/core/{noise,json,base}.cpp)
make -s -j "$J" -f - <<MAKE
$(for f in "${SRC[@]}"; do n=$(basename "$f" .cpp); echo "$O/fuzz: $O/$n.o"; echo "$O/$n.o: $f; ${CC[*]} -MMD -c $f -o $O/$n.o"; echo "-include $O/$n.d"; done)
$O/fuzz: ; ${CC[*]} \$^ -o $O/fuzz
MAKE
export ASAN_OPTIONS=${ASAN_OPTIONS:-max_allocation_size_mb=900:detect_stack_use_after_return=0:quarantine_size_mb=16} UBSAN_OPTIONS=${UBSAN_OPTIONS:-print_stacktrace=0}
[ -n "${BUILD_ONLY:-}" ] && exit 0
case " $* " in *" -o "*|*" -s "*) exec "$O/fuzz" "$@" ;; esac
case " $* " in *" -n "*) N=() ;; *) N=(-n 2000) ;; esac
bad=0; p=(); for s in $(seq 1 "$J"); do "$O/fuzz" -s "$s" ${N[@]+"${N[@]}"} "$@" > "$O/$s.log" 2>&1 & p+=($!); done; for s in $(seq 1 "$J"); do if wait "${p[$((s - 1))]}"; then tail -1 "$O/$s.log"; else bad=1; echo "── 種子 $s 出錯 ──"; grep -vE '^\s*$|^=+$' "$O/$s.log" | grep -E 'ERROR|error:|^ +#[0-9]+ |重現' | head -14; fi; done; exit $bad
