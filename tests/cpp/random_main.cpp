// Prints random designs, one per line, for the comparison with the separate checker.
#include <cstdlib>
#include <iostream>

#include "tests/cpp/support.hpp"

int main(int argc, char** argv) {
  if (argc != 3) {
    std::cerr << "usage: hexkey-random SEED COUNT\n";
    return 2;
  }
  std::mt19937_64 random(std::strtoull(argv[1], nullptr, 10));
  for (int i = std::atoi(argv[2]); i > 0; --i) {
    std::cout << support::randomDesign(random, 5, 3) << "\n";
  }
}
