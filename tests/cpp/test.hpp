// A few lines of test support, so that building the tests needs nothing but a compiler.
#pragma once

#include <functional>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

namespace test {

struct Case {
  std::string name;
  std::function<void()> body;
};

inline std::vector<Case>& cases() {
  static std::vector<Case> all;
  return all;
}

struct Add {
  Add(std::string name, std::function<void()> body) {
    cases().push_back({std::move(name), std::move(body)});
  }
};

struct Failure {
  std::string message;
};

template <typename A, typename B>
void equal(const A& actual, const B& expected, const char* what, const char* file, int line) {
  if (actual == expected) return;
  std::ostringstream text;
  text << file << ":" << line << ": " << what << "\n    actual:   " << actual
       << "\n    expected: " << expected;
  throw Failure{text.str()};
}

inline void isTrue(bool good, const char* what, const char* file, int line) {
  if (!good) throw Failure{std::string(file) + ":" + std::to_string(line) + ": " + what};
}

}  // namespace test

#define TEST_JOIN2(a, b) a##b
#define TEST_JOIN(a, b) TEST_JOIN2(a, b)
#define TEST(name)                                                                           \
  static void TEST_JOIN(testBody, __LINE__)();                                               \
  static const test::Add TEST_JOIN(testCase, __LINE__){name, TEST_JOIN(testBody, __LINE__)}; \
  static void TEST_JOIN(testBody, __LINE__)()
#define CHECK(condition) test::isTrue(static_cast<bool>(condition), #condition, __FILE__, __LINE__)
#define CHECK_EQUAL(actual, expected) \
  test::equal((actual), (expected), #actual " == " #expected, __FILE__, __LINE__)
