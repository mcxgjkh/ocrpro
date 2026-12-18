#include <iostream>

#include "test_framework.hpp"

int main(int argc, char** argv) {
  std::string filter;
  if (argc > 1) filter = argv[1];

  int ran = 0;
  int failed_tests = 0;
  for (const auto& tc : ocrpro::test::registry()) {
    if (!filter.empty() && tc.name.find(filter) == std::string::npos) continue;
    ++ran;
    const int before = ocrpro::test::failure_count();
    std::cout << "[ RUN  ] " << tc.name << "\n";
    try {
      tc.fn();
    } catch (const ocrpro::test::AbortTest&) {
      // Failure already recorded by REQUIRE.
    } catch (const std::exception& e) {
      ocrpro::test::fail("(test)", 0, std::string("uncaught exception: ") + e.what());
    } catch (...) {
      ocrpro::test::fail("(test)", 0, "uncaught unknown exception");
    }
    const bool ok = ocrpro::test::failure_count() == before;
    if (!ok) ++failed_tests;
    std::cout << (ok ? "[  OK  ] " : "[ FAIL ] ") << tc.name << "\n";
  }

  std::cout << "\n" << ran << " tests, " << failed_tests << " failed, "
            << ocrpro::test::failure_count() << " checks failed\n";
  if (ran == 0) {
    std::cerr << "No tests matched filter '" << filter << "'\n";
    return 2;
  }
  return failed_tests == 0 ? 0 : 1;
}
