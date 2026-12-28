// Random furniture and a slow, simple planner to compare with.
#pragma once

#include <cstdint>
#include <optional>
#include <random>
#include <string>

#include "geometry/design.hpp"

namespace support {

std::uint64_t& seed();
/// How many random designs to compare.
int& rounds();

std::string readFile(const std::string& path);

/// The messages of a design that should be refused, one per line. Empty when it is accepted.
std::string problemsOf(const std::string& design,
                       const std::vector<hexkey::Setting>& settings = {});

/// A random design with interlocking parts, dowels and screws, as the text of a design file.
std::string randomDesign(std::mt19937_64& random, int maxPanels, int maxHardware);

struct Best {
  int loose = 0;
  int turns = 0;
  int sideways = 0;
  int inverted = 0;
  friend auto operator<=>(const Best&, const Best&) = default;
};

/// Tries every order of panels, dowels and screws, one item at a time, without remembering
/// anything.
std::optional<Best> tryEverything(const hexkey::Furniture& furniture);

/// Counts orders of panels in which each part can move in and touches the build. No hardware.
struct Count {
  int all = 0;
  int withoutCollision = 0;
  int valid = 0;
};
Count countOrders(const hexkey::Furniture& furniture);

}  // namespace support
