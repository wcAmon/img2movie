#!/bin/sh
# 編測試用的兩個程式：fuzz（亂數壞輸入，帶記憶體檢查）和 load（量可以服務多少人）
#   sh site/test/build.sh 放哪裡 [site_files.inc 所在的資料夾，預設 build/gen]
set -e
cd "$(dirname "$0")/../.."
o=${1:?要寫放在哪裡}; g=${2:-build/gen}; CXX=${CXX:-c++}; CC=${CC:-cc}; mkdir -p "$o/obj"
S="-fsanitize=address,undefined -fno-sanitize-recover=undefined"
$CC -O1 -g $S -c site/sqlite.c -o "$o/obj/sqlite.o" &
for f in engine/core/base engine/core/json engine/net/http engine/live/parcel site/auth site/store site/files site/app site/test/fuzz; do $CXX -std=c++20 -O1 -g $S -pthread -I. -I"$g" -c "$f.cpp" -o "$o/obj/$(echo "$f" | tr / _).o" & done
$CXX -std=c++20 -O2 -pthread -I. site/test/load.cpp engine/core/base.cpp -o "$o/load" &
wait
$CXX $S -pthread "$o"/obj/*.o -o "$o/fuzz"
echo "好了：$o/fuzz、$o/load"
