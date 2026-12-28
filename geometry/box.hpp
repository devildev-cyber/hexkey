// Exact solids made of axis-aligned boxes. Every coordinate is a whole number of tenths of a
// millimetre.
#pragma once

#include <array>
#include <cstdint>
#include <vector>

namespace hexkey {

using Unit = std::int32_t;
using Point = std::array<Unit, 3>;

/// Farther away than any furniture. A part that travels this far has left the build.
inline constexpr Unit kFar = 1'000'000;

struct Box {
  Point lo{};
  Point hi{};
  friend bool operator==(const Box&, const Box&) = default;
};

/// Boxes that do not overlap each other. They may touch.
using Solid = std::vector<Box>;

struct Segment {
  Point a{};
  Point b{};
  friend bool operator==(const Segment&, const Segment&) = default;
};

/// The side a part arrives from. x runs from left to right, y from front to back, z from below to
/// above.
enum class Side : std::uint8_t { Left, Right, Front, Back, Below, Above };

inline constexpr std::array<Side, 6> kSides{Side::Left, Side::Right, Side::Front,
                                            Side::Back, Side::Below, Side::Above};

constexpr int axisOf(Side side) {
  return static_cast<int>(side) / 2;
}
constexpr bool isPositive(Side side) {
  return static_cast<int>(side) % 2 == 1;
}
constexpr Side opposite(Side side) {
  return static_cast<Side>(static_cast<int>(side) + (isPositive(side) ? -1 : 1));
}
const char* nameOf(Side side);

bool isEmpty(const Box& box);

/// True when the boxes share volume. Boxes that only touch do not overlap.
bool overlap(const Box& a, const Box& b);
bool overlap(const Solid& a, const Solid& b);

/// True when the solids share an area of surface. An edge or a corner is not enough.
bool touch(const Solid& a, const Solid& b);

/// The space a box passes through on its way from `side` to its place, including the place itself.
Box sweep(const Box& box, Side side);
bool blocks(const Solid& obstacle, const Solid& moving, Side from);

Solid subtract(const Solid& solid, const Box& tool);
/// Add a box, keeping the result free of overlaps.
void unite(Solid& solid, const Box& box);
/// Join neighbouring boxes where the result is again a box.
Solid simplify(Solid solid);

std::int64_t volume(const Solid& solid);
bool contains(const Solid& solid, const Box& box);
bool isConnected(const Solid& solid);
Box bounds(const Solid& solid);
Solid moved(const Solid& solid, const Point& by);
bool sameShape(const Solid& a, const Solid& b);

/// The edges a person would draw: where the surface bends, without the seams between boxes.
std::vector<Segment> outline(const Solid& solid);

}  // namespace hexkey
