#include <chrono>
#include <cstdlib>

#include "tests/cpp/support.hpp"
#include "tests/cpp/test.hpp"

// usage: hexkey-tests [--seed N] [--rounds N] [text in the test name]
int main(int argc, char** argv) {
  std::string filter;
  for (int i = 1; i < argc; ++i) {
    const std::string argument = argv[i];
    if (argument == "--seed" && i + 1 < argc) {
      support::seed() = std::strtoull(argv[++i], nullptr, 10);
    } else if (argument == "--rounds" && i + 1 < argc) {
      support::rounds() = std::atoi(argv[++i]);
    } else {
      filter = argument;
    }
  }
  int failed = 0;
  int ran = 0;
  for (const test::Case& one : test::cases()) {
    if (one.name.find(filter) == std::string::npos) continue;
    ++ran;
    const auto start = std::chrono::steady_clock::now();
    try {
      one.body();
      const auto spent = std::chrono::duration_cast<std::chrono::milliseconds>(
          std::chrono::steady_clock::now() - start);
      std::cout << "ok    " << one.name << " (" << spent.count() << " ms)\n";
    } catch (const test::Failure& failure) {
      ++failed;
      std::cout << "FAIL  " << one.name << "\n  " << failure.message << "\n";
    } catch (const std::exception& error) {
      ++failed;
      std::cout << "FAIL  " << one.name << "\n  unexpected error: " << error.what() << "\n";
    }
  }
  std::cout << ran - failed << " of " << ran << " tests passed (seed " << support::seed() << ")\n";
  return failed == 0 && ran > 0 ? 0 : 1;
}
