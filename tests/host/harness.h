// Minimal dependency-free test harness for the TPMS host suite.
//
// Each registered case prints exactly one line on stdout:
//   PASS <test_id>   or   FAIL <test_id>
// Failure detail goes to stderr so the acceptance output stays greppable.
#pragma once

#include <cmath>
#include <cstdio>
#include <cstring>

namespace tpms_test {

using Fn = bool (*)();

void add(const char* id, Fn fn);
int run_all();

inline bool check_impl(bool ok, const char* expression, const char* file,
                       int line) {
  if (!ok) {
    std::fprintf(stderr, "  check failed: %s (%s:%d)\n", expression, file, line);
  }
  return ok;
}

inline bool near_impl(double actual, double expected, double tolerance,
                      const char* expression, const char* file, int line) {
  const bool ok = std::fabs(actual - expected) <= tolerance;
  if (!ok) {
    std::fprintf(stderr,
                 "  check failed: %s (actual %.6f, expected %.6f, tol %.6f) "
                 "(%s:%d)\n",
                 expression, actual, expected, tolerance, file, line);
  }
  return ok;
}

inline bool contains_impl(const char* haystack, const char* needle,
                          const char* expression, const char* file, int line) {
  const bool ok = haystack != nullptr && needle != nullptr &&
                  std::strstr(haystack, needle) != nullptr;
  if (!ok) {
    std::fprintf(stderr, "  check failed: %s (missing \"%s\") (%s:%d)\n",
                 expression, needle == nullptr ? "(null)" : needle, file, line);
  }
  return ok;
}

}  // namespace tpms_test

#define TEST_CASE(id, name)                                    \
  static bool name();                                          \
  static const int tpms_reg_##name = (tpms_test::add(id, name), 0); \
  static bool name()

#define CHECK(expression)                                             \
  do {                                                                \
    if (!tpms_test::check_impl((expression), #expression, __FILE__,   \
                               __LINE__)) {                           \
      return false;                                                   \
    }                                                                 \
  } while (0)

#define CHECK_NEAR(actual, expected, tolerance)                         \
  do {                                                                  \
    if (!tpms_test::near_impl((actual), (expected), (tolerance),        \
                              #actual " ~= " #expected, __FILE__,       \
                              __LINE__)) {                              \
      return false;                                                     \
    }                                                                   \
  } while (0)

#define CHECK_CONTAINS(haystack, needle)                                  \
  do {                                                                    \
    if (!tpms_test::contains_impl((haystack), (needle),                   \
                                  #haystack " contains " #needle,         \
                                  __FILE__, __LINE__)) {                  \
      return false;                                                       \
    }                                                                     \
  } while (0)

#define CHECK_NOT_CONTAINS(haystack, needle)                              \
  do {                                                                    \
    if ((haystack) != nullptr && (needle) != nullptr &&                   \
        std::strstr((haystack), (needle)) != nullptr) {                   \
      std::fprintf(stderr, "  check failed: %s must not contain \"%s\" "  \
                           "(%s:%d)\n",                                   \
                   #haystack, (needle), __FILE__, __LINE__);              \
      return false;                                                       \
    }                                                                     \
  } while (0)
