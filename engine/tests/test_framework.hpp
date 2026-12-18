#pragma once

#include <cmath>
#include <exception>
#include <functional>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

namespace ocrpro::test {

struct TestCase {
  std::string name;
  std::function<void()> fn;
};

inline std::vector<TestCase>& registry() {
  static std::vector<TestCase> tests;
  return tests;
}

inline int& failure_count() {
  static int failures = 0;
  return failures;
}

struct Registrar {
  Registrar(const char* name, std::function<void()> fn) {
    registry().push_back({name, std::move(fn)});
  }
};

struct AbortTest : std::exception {};

template <typename T>
void print_value(std::ostream& os, const T& value) {
  if constexpr (requires { os << value; }) {
    os << value;
  } else {
    os << "<value>";
  }
}

inline void fail(const char* file, int line, const std::string& msg) {
  ++failure_count();
  std::cerr << "    FAIL " << file << ":" << line << " -> " << msg << "\n";
}

}  // namespace ocrpro::test

#define OCRPRO_TEST(name)                                                           \
  static void name();                                                               \
  static ::ocrpro::test::Registrar name##_registrar(#name, name);                   \
  static void name()

#define CHECK(cond)                                                                 \
  do {                                                                              \
    if (!(cond)) {                                                                  \
      ::ocrpro::test::fail(__FILE__, __LINE__, #cond);                              \
    }                                                                               \
  } while (0)

#define CHECK_MSG(cond, msg)                                                        \
  do {                                                                              \
    if (!(cond)) {                                                                  \
      std::ostringstream _oss;                                                      \
      _oss << (msg);                                                                \
      ::ocrpro::test::fail(__FILE__, __LINE__, _oss.str());                         \
    }                                                                               \
  } while (0)

#define REQUIRE(cond)                                                               \
  do {                                                                              \
    if (!(cond)) {                                                                  \
      ::ocrpro::test::fail(__FILE__, __LINE__, #cond);                              \
      throw ::ocrpro::test::AbortTest();                                            \
    }                                                                               \
  } while (0)

#define CHECK_EQ(a, b)                                                              \
  do {                                                                              \
    const auto& _a = (a);                                                           \
    const auto& _b = (b);                                                           \
    if (!(_a == _b)) {                                                              \
      std::ostringstream _oss;                                                      \
      _oss << #a << " == " << #b << " (got ["; ::ocrpro::test::print_value(_oss, _a); _oss << "] vs ["; ::ocrpro::test::print_value(_oss, _b); _oss << "])";      \
      ::ocrpro::test::fail(__FILE__, __LINE__, _oss.str());                         \
    }                                                                               \
  } while (0)

#define CHECK_NEAR(a, b, eps)                                                       \
  do {                                                                              \
    const double _a = static_cast<double>(a);                                       \
    const double _b = static_cast<double>(b);                                       \
    if (!(std::abs(_a - _b) <= (eps))) {                                            \
      std::ostringstream _oss;                                                      \
      _oss << #a << " ~= " << #b << " (got " << _a << " vs " << _b << ")";          \
      ::ocrpro::test::fail(__FILE__, __LINE__, _oss.str());                         \
    }                                                                               \
  } while (0)
