#!/bin/sh
# 在這台電腦上編網站的伺服器（從 Mac 搬到 Linux，或換了不同的處理器時用）。大約一兩分鐘。
# 只要有 C++ 編譯器：Debian、Ubuntu 執行 sudo apt install g++；Fedora 執行 sudo dnf install gcc-c++；Mac 執行 xcode-select --install
set -e
cd "$(dirname "$0")"
CXX=${CXX:-$(command -v g++ || command -v clang++ || true)}; CC=${CC:-$(command -v gcc || command -v clang || true)}
if [ -z "$CXX" ] || [ -z "$CC" ]; then echo "找不到 C++ 編譯器。Debian、Ubuntu：sudo apt install g++　Mac：xcode-select --install" >&2; exit 1; fi
o=$(mktemp -d); trap 'rm -rf "$o"' EXIT; all=
echo "編 SQLite"; "$CC" -O2 -c site/sqlite.c -o "$o/sqlite.o"; all="$o/sqlite.o"
for f in engine/core/base engine/core/json engine/net/http engine/live/parcel site/auth site/store site/files site/app site/main; do
  echo "編 $f"; n="$o/$(echo "$f" | tr / _).o"; "$CXX" -std=c++20 -O2 -pthread -I. -c "$f.cpp" -o "$n"; all="$all $n"
done
# Linux：盡量全部包進執行檔，搬到別台同樣處理器的 Linux 就能直接用。先拿一小段程式真的跑跑看：比較舊的系統這樣編得過，但一開執行緒就當掉
st=
if [ "$(uname)" = Linux ]; then
  cat > "$o/try.cpp" <<'END'
#include <condition_variable>
#include <mutex>
#include <thread>
int main() { std::mutex m; std::condition_variable c; bool ok = false; std::thread t([&] { std::lock_guard<std::mutex> l(m); ok = true; c.notify_one(); }); { std::unique_lock<std::mutex> l(m); c.wait(l, [&] { return ok; }); } t.join(); return 0; }
END
  if "$CXX" -std=c++20 -static -pthread "$o/try.cpp" -o "$o/try" 2>/dev/null && "$o/try" 2>/dev/null; then st=-static; fi
fi
"$CXX" $st -pthread $all -o "$o/out"
"$o/out" --help >/dev/null
mv "$o/out" ../img2movie-site
echo "好了：$(cd .. && pwd)/img2movie-site"
