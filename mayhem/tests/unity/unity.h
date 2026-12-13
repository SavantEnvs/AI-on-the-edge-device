// Minimal host stand-in for the Unity test framework, enough to run upstream's own Unity test
// files (code/test/...) unmodified: RUN_TEST plus the assertion macros those files use.
// A failed assertion records the failure and returns from the test function, as Unity's longjmp does.
#pragma once
#include <cstdio>
#include <cstring>

namespace unity_shim {
extern int tests, failures;
extern bool current_failed;
}

#define UNITY_SHIM_FAIL_(msg)                                                                     \
  do {                                                                                            \
    std::printf("%s:%d: FAIL: %s\n", __FILE__, __LINE__, msg);                                    \
    unity_shim::current_failed = true;                                                            \
    return;                                                                                       \
  } while (0)

// Compared in one call, like Unity's UnityAssertEqualString: the arguments are often
// .c_str() of temporaries, which only live until the end of the full expression.
inline bool unity_shim_strings_differ(const char *e, const char *a) {
  if (e && a && std::strcmp(e, a) == 0) return false;
  std::printf("  expected: \"%s\"\n  actual:   \"%s\"\n", e ? e : "(null)", a ? a : "(null)");
  return true;
}
#define TEST_ASSERT_EQUAL_STRING(expected, actual)                                                \
  do {                                                                                            \
    if (unity_shim_strings_differ((expected), (actual))) UNITY_SHIM_FAIL_("strings differ");     \
  } while (0)
#define TEST_ASSERT_TRUE(c) do { if (!(c)) UNITY_SHIM_FAIL_(#c " is false"); } while (0)
#define TEST_ASSERT_FALSE(c) do { if (c) UNITY_SHIM_FAIL_(#c " is true"); } while (0)
#define TEST_ASSERT_EQUAL(e, a) do { if (!((e) == (a))) UNITY_SHIM_FAIL_(#a " != " #e); } while (0)

#define RUN_TEST(fn)                                                                              \
  do {                                                                                            \
    unity_shim::current_failed = false;                                                           \
    ++unity_shim::tests;                                                                          \
    fn();                                                                                         \
    if (unity_shim::current_failed) ++unity_shim::failures;                                       \
    std::printf("%s: %s\n", #fn, unity_shim::current_failed ? "FAIL" : "PASS");                   \
  } while (0)
