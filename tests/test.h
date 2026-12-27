// 測試用的小工具：沒有框架，失敗會印出是哪一行
#pragma once
#include <stdlib.h>
#include <unistd.h>

#include <filesystem>

#include "../engine/core/json.h"
using namespace i2m;

inline int gFail = 0, gRun = 0;
#define CHECK(c, ...) do { gRun++; if (!(c)) { gFail++; LOG("  ✗ %s:%d  %s", __FILE__, __LINE__, #c); LOG("      " __VA_ARGS__); } } while (0)
struct Test { const char* name; void (*fn)(); };
inline std::vector<Test>& all() { static std::vector<Test> t; return t; }
struct Reg { Reg(const char* n, void (*f)()) { all().push_back({n, f}); } };
#define TEST(id, name) static void id(); static Reg reg_##id(name, id); static void id()
inline std::string tmpDir() { static std::string d; if (d.empty()) { char b[] = "/tmp/i2m-test-XXXXXX"; d = mkdtemp(b); atexit([] { std::error_code e; std::filesystem::remove_all(d, e); }); } return d; }
inline Json J(const char* t) { std::string e; Json j = Json::parse(t, &e); CHECK(e.empty(), "%s", e.c_str()); return j; }
