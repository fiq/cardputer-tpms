#include "harness.h"

#include <cstdio>

namespace tpms_test {
namespace {
struct Registered {
  const char* id;
  Fn fn;
};
// Capacity for the whole suite with generous headroom. Overflow is LOUD:
// a dropped test would silently never run, which is exactly the
// "test that has only ever been observed passing" trap. If this cap is
// ever reached, run_all fails and names the problem.
constexpr size_t kMaxCases = 256;
Registered g_cases[kMaxCases];
size_t g_count = 0;
size_t g_dropped = 0;
}  // namespace

void add(const char* id, Fn fn) {
  if (g_count < kMaxCases) {
    g_cases[g_count++] = Registered{id, fn};
  } else {
    ++g_dropped;  // never silent: run_all reports and fails on this
  }
}

int run_all() {
  int failures = 0;
  for (size_t i = 0; i < g_count; ++i) {
    const bool ok = g_cases[i].fn();
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", g_cases[i].id);
    if (!ok) {
      ++failures;
    }
  }
  if (g_dropped > 0) {
    std::fprintf(stderr, "HARNESS ERROR: %zu test(s) exceeded the %zu-case "
                         "capacity and NEVER RAN\n",
                 g_dropped, kMaxCases);
    ++failures;
  }
  std::fflush(stdout);
  return failures == 0 ? 0 : 1;
}

}  // namespace tpms_test

int main() { return tpms_test::run_all(); }
