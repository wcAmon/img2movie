// 網頁端替引擎做的事（除了畫圖）
#pragma once
#include "../core/base.h"
extern "C" __attribute__((import_module("page"), import_name("fail"))) void page_fail(const char* s, int n);
extern "C" __attribute__((import_module("page"), import_name("now"))) double page_now();      // 毫秒
namespace i2m { inline void fail(const std::string& s) { page_fail(s.data(), (int)s.size()); } }      // 丟出錯誤，不會回來
