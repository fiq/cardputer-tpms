#include "harness.h"

namespace tpms_test {
namespace {
struct Registered {
  const char* id;
  Fn fn;
};
Registered g_cases[64];
size_t g_count = 0;
}  // namespace

void add(const char* id, Fn fn) {
  if (g_count < sizeof(g_cases) / sizeof(g_cases[0])) {
    g_cases[g_count++] = Registered{id, fn};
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
  std::fflush(stdout);
  return failures == 0 ? 0 : 1;
}

}  // namespace tpms_test

int main() { return tpms_test::run_all(); }
