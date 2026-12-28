// Solid parts seen from one direction, turned into areas and visible lines.
#pragma once

#include <optional>
#include <vector>

#include "drawing/page.hpp"
#include "geometry/box.hpp"

namespace hexkey {

using Vector = std::array<double, 3>;

double dot(const Vector& a, const Vector& b);

/// A viewing direction without perspective, so that equal parts are drawn equally large.
struct Camera {
  Vector right{};
  Vector up{};
  /// From the furniture towards the viewer.
  Vector toward{};

  /// `turn` is in degrees: 0 is straight from the front, positive looks from the right.
  static Camera from(double turn, double height, bool upsideDown);

  Spot project(const Vector& point) const;
};

enum class Role : std::uint8_t {
  Placed,
  New,
};

struct SolidPart {
  Solid solid;
  Role role = Role::Placed;
  Vector shift{};
  /// Circles on the surface: open holes and screw heads.
  struct Mark {
    Point center{};
    int axis = 0;
    double radius = 0;
  };
  std::vector<Mark> marks;
};

/// A round bar along one axis.
struct Bar {
  int axis = 0;
  Vector start{};
  double length = 0;
  double radius = 0;
  Role role = Role::New;
};

struct Guide {
  Vector a{};
  Vector b{};
};

struct Line {
  Vector a{};
  Vector b{};
};

struct Scene {
  std::vector<SolidPart> parts;
  std::vector<Bar> bars;
  std::vector<Guide> guides;
};

struct Frame {
  Spot corner;
  double width = 0;
  double height = 0;
  /// Points per unit of 0.1 mm at most, so that small things are not blown up.
  double maxScale = 1;
};

/// How a scene was placed on the page.
struct Placement {
  double scale = 1;
  Spot origin;
  Spot at(const Spot& projected) const {
    return {origin.x + projected.x * scale, origin.y + projected.y * scale};
  }
};

/// The parts of a line that nothing hides, as pairs of positions from 0 to 1.
std::vector<std::array<double, 2>> visibleParts(const Line& line, const Scene& scene,
                                                const Camera& camera,
                                                std::optional<std::size_t> ownBar = std::nullopt);

/// The visible share of all lines of the new parts, from 0 to 1.
double visibleShare(const Scene& scene, const Camera& camera);

/// How many of the circles on the parts can be seen, counting partly hidden ones as a fraction.
double visibleMarks(const Scene& scene, const Camera& camera);

/// Draw into a frame. `extra` are further points that must fit, such as the ends of arrows.
Placement drawScene(const Scene& scene, const Camera& camera, const Frame& frame,
                    const std::vector<Vector>& extra, Page& page);

}  // namespace hexkey
