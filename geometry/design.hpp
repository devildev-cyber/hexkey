// A furniture design: read from JSON, sizes worked out, and checked before anything else sees it.
#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "geometry/box.hpp"
#include "geometry/json.hpp"

namespace hexkey {

struct Parameter {
  std::string id;
  std::string label;
  Unit value = 0;
  Unit min = 0;
  Unit max = 0;
  Unit step = 1;
};

struct Panel {
  std::string id;
  std::string name;
  /// The panel without its hardware holes. This is what a person sees.
  Solid body;
  /// The panel with its hardware holes. This is what the planner moves.
  Solid solid;
};

enum class HardwareKind : std::uint8_t { Dowel, Screw };

/// Equal dowels or screws that join the same two panels in the same direction.
struct Hardware {
  std::string id;
  std::string name;
  HardwareKind kind = HardwareKind::Dowel;
  /// Dowel: the two joined panels. Screw: the panel it goes through, then the one it holds.
  std::array<std::size_t, 2> panels{};
  /// Dowel: the side of the first panel. Screw: the side it is driven from.
  Side from = Side::Above;
  Unit diameter = 0;
  Unit length = 0;
  Unit headDiameter = 0;
  Unit headHeight = 0;
  /// Dowel: the middle of each pin. Screw: the centre of the outer face of each head.
  std::vector<Point> at;
  /// Round parts are modelled as square bars of the same width.
  Solid solid;
};

struct Furniture {
  std::string name;
  std::string description;
  std::vector<Parameter> parameters;
  std::vector<Panel> panels;
  std::vector<Hardware> hardware;
};

struct Problem {
  int line = 0;
  /// Where in the document, such as panels[2].size[0].
  std::string where;
  std::string message;
};

struct DesignError {
  std::vector<Problem> problems;
};

inline constexpr std::size_t kMaxPanels = 40;
/// Panels and hardware groups together. The planner stores a state in one 64-bit word.
inline constexpr std::size_t kMaxItems = 62;

struct Setting {
  std::string id;
  Unit value = 0;
};

/// Read a design, with some parameters replaced. Throws DesignError with everything found wrong.
Furniture loadDesign(std::string_view text, const std::vector<Setting>& settings);

}  // namespace hexkey
