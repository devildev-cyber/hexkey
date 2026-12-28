// Finds an order in which every part can be put in place with one straight movement.
#pragma once

#include <chrono>
#include <cstdint>
#include <vector>

#include "geometry/design.hpp"

namespace hexkey {

struct Limits {
  std::size_t states = 400'000;
  std::chrono::milliseconds time{10'000};
};

enum class Outcome : std::uint8_t {
  Found,
  /// Proved: no order exists for single parts moving in straight lines.
  Impossible,
  /// The search reached a limit. An order may or may not exist.
  GaveUp,
};

struct Step {
  /// The build is turned over before this step. A last step without parts only turns it back.
  bool turn = false;
  /// During this step the build stands upside down.
  bool upsideDown = false;
  /// Dowels pushed into the build first, from the side the panel will come from.
  std::vector<std::size_t> dowels;
  bool hasPanel = false;
  bool isFirst = false;
  std::size_t panel = 0;
  Side from = Side::Above;
  std::vector<std::size_t> screws;
  /// Nothing holds the new part yet: no dowel, no screw and no groove.
  bool isLoose = false;
};

/// Why one part cannot leave a group of parts that lock each other, looking at one side.
struct Obstacle {
  std::size_t panel = 0;
  Side side = Side::Above;
  /// Panels and hardware in the way, as item numbers: panels first, then hardware.
  std::vector<std::size_t> items;
};

struct Plan {
  Outcome outcome = Outcome::GaveUp;
  std::vector<Step> steps;
  /// True when no better order exists by the rules in docs/semantics.md.
  bool provenBest = false;
  int loose = 0;
  int turns = 0;
  int sideways = 0;
  int inverted = 0;
  std::size_t states = 0;
  /// Impossible only: a smallest group of panels that lock each other. Empty when the parts could
  /// all move, but some part would have to float without touching the build.
  std::vector<std::size_t> locked;
  std::vector<Obstacle> obstacles;
};

Plan planAssembly(const Furniture& furniture, const Limits& limits);

}  // namespace hexkey
