#include <cstdio>
#include <cstring>
#include <format>
#include <string>

/* std::format with integers, strings and floating-point values. It must
 * fit in the tiny model. Prints ALL PASSED. */

static int failures;

/* Compare a result with the expected text.
 *   got   the text that std::format made
 *   want  the expected text */
static void expect(const std::string &got, const char *want) {
  if (got != want) {
    std::printf("FAIL: got <%s>, want <%s>\n", got.c_str(), want);
    failures++;
  }
}

int main() {
  expect(std::format("{} {:>5} {:x} {:<4}|", 42, "ab", 255u, 'c'), "42    ab ff c   |");
  expect(std::format("{:+06d} {:#b}", -17, 5), "-00017 0b101");
  expect(std::format("{} {} {}", 1.5, 0.1, -2.0f), "1.5 0.1 -2");
  expect(std::format("{:.3f} {:e} {:g}", 3.14159, 1234.5, 1e-5), "3.142 1.234500e+03 1e-05");
  expect(std::format("{:a}", 1.0), "1p+0");
  /* Without Unicode support, the width of a string is its length in
   * bytes. Code page 437 text, such as 0x82 (e acute), counts as 1. */
  expect(std::format("[{:4}]", "\x82t"), "[\x82t  ]");
  if (failures == 0)
    std::puts("ALL PASSED");
  return failures != 0;
}
