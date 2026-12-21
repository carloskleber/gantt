// Mini-framework de testes (sem dependências externas).
#pragma once
#include <cstdio>
#include <string>
#include <vector>

namespace check {
struct Case { const char* name; void (*fn)(); };
inline std::vector<Case>& cases() { static std::vector<Case> v; return v; }
inline int& failures() { static int n = 0; return n; }
struct Reg { Reg(const char* n, void (*f)()) { cases().push_back({ n, f }); } };
inline void fail(const char* file, int line, const char* expr) {
    std::printf("  FALHOU %s:%d: %s\n", file, line, expr);
    ++failures();
}
} // namespace check

#define TCAT2(a, b) a##b
#define TCAT(a, b) TCAT2(a, b)
#define TEST_CASE(name) \
    static void TCAT(test_fn_, __LINE__)(); \
    static check::Reg TCAT(test_reg_, __LINE__)(name, &TCAT(test_fn_, __LINE__)); \
    static void TCAT(test_fn_, __LINE__)()
#define CHECK(expr) do { if (!(expr)) check::fail(__FILE__, __LINE__, #expr); } while (0)
#define REQUIRE(expr) do { if (!(expr)) { check::fail(__FILE__, __LINE__, #expr); return; } } while (0)
