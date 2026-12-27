// 編進執行檔裡的網頁和引擎。清單是建置時自動產生的（img2movie export webfiles，見 cli/site.cpp）
#pragma once
#include <stddef.h>

namespace i2m {
struct SiteFile { const char* name; const unsigned char* raw; size_t rawN; const unsigned char* gz; size_t gzN; };      // raw 或 gz 可以沒有：引擎只放壓過的，網頁的範本只放沒壓的
const SiteFile* siteFiles(size_t* n);
}  // namespace i2m
