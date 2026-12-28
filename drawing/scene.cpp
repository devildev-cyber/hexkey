#include "drawing/scene.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>

namespace hexkey {

namespace {

constexpr int kCorners = 28;
/// Solids that hide lines are this much smaller, in units, so that a line on a surface stays
/// visible.
constexpr double kSkin = 0.25;

Vector add(const Vector& a, const Vector& b, double times = 1) {
  return {a[0] + b[0] * times, a[1] + b[1] * times, a[2] + b[2] * times};
}

Vector toVector(const Point& p) {
  return {static_cast<double>(p[0]), static_cast<double>(p[1]), static_cast<double>(p[2])};
}

/// All points p with dot(normal, p) <= limit, for every plane.
struct Plane {
  Vector normal;
  double limit;
};

struct Hull {
  std::vector<Plane> planes;
  Vector low{};
  Vector high{};
};

Hull hullOf(const Vector& low, const Vector& high) {
  Hull hull;
  for (std::size_t i = 0; i < 3; ++i) {
    Vector normal{};
    normal[i] = 1;
    hull.planes.push_back({normal, high[i] - kSkin});
    normal[i] = -1;
    hull.planes.push_back({normal, -(low[i] + kSkin)});
  }
  hull.low = low;
  hull.high = high;
  return hull;
}

std::array<std::size_t, 2> across(int axis) {
  return {static_cast<std::size_t>((axis + 1) % 3), static_cast<std::size_t>((axis + 2) % 3)};
}

Hull hullOf(const Bar& bar) {
  Vector low = bar.start;
  Vector high = bar.start;
  const auto axis = static_cast<std::size_t>(bar.axis);
  const auto [u, v] = across(bar.axis);
  high[axis] += bar.length;
  for (const std::size_t i : {u, v}) {
    low[i] -= bar.radius;
    high[i] += bar.radius;
  }
  Hull hull;
  Vector normal{};
  normal[axis] = 1;
  hull.planes.push_back({normal, high[axis] - kSkin});
  normal[axis] = -1;
  hull.planes.push_back({normal, -(low[axis] + kSkin)});
  for (int i = 0; i < 12; ++i) {
    const double angle = i * std::numbers::pi / 6;
    normal = {};
    normal[u] = std::cos(angle);
    normal[v] = std::sin(angle);
    hull.planes.push_back({normal, dot(normal, bar.start) + bar.radius - kSkin});
  }
  hull.low = low;
  hull.high = high;
  return hull;
}

/// The positions t on the line for which the way towards the viewer runs through the hull.
///
/// Points on such a way are a + t * (b - a) + s * toward. The hull limits t and s by straight
/// lines, so the answer is a convex polygon in t and s, and its extent in t is the hidden part.
std::optional<std::array<double, 2>> hiddenPart(const Line& line, const Vector& toward,
                                                const Hull& hull, double reach) {
  std::vector<Spot> polygon{{0, 0}, {1, 0}, {1, reach}, {0, reach}};
  const Vector along = add(line.b, line.a, -1);
  std::vector<Spot> next;
  for (const Plane& plane : hull.planes) {
    const double perT = dot(plane.normal, along);
    const double perS = dot(plane.normal, toward);
    const double rest = plane.limit - dot(plane.normal, line.a);
    const auto inside = [&](const Spot& p) { return rest - perT * p.x - perS * p.y; };
    next.clear();
    for (std::size_t i = 0; i < polygon.size(); ++i) {
      const Spot& p = polygon[i];
      const Spot& q = polygon[(i + 1) % polygon.size()];
      const double a = inside(p);
      const double b = inside(q);
      if (a >= 0) next.push_back(p);
      if ((a > 0 && b < 0) || (a < 0 && b > 0)) {
        const double share = a / (a - b);
        next.push_back({p.x + (q.x - p.x) * share, p.y + (q.y - p.y) * share});
      }
    }
    polygon.swap(next);
    if (polygon.size() < 3) return std::nullopt;
  }
  const auto [first, last] = std::minmax_element(
      polygon.begin(), polygon.end(), [](const Spot& a, const Spot& b) { return a.x < b.x; });
  return std::array{first->x, last->x};
}

std::vector<Hull> hullsOf(const Scene& scene) {
  std::vector<Hull> hulls;
  for (const Bar& bar : scene.bars) hulls.push_back(hullOf(bar));
  for (const SolidPart& part : scene.parts) {
    for (const Box& box : part.solid) {
      hulls.push_back(hullOf(add(toVector(box.lo), part.shift), add(toVector(box.hi), part.shift)));
    }
  }
  return hulls;
}

std::vector<std::array<double, 2>> visibleAmong(const Line& line, const std::vector<Hull>& hulls,
                                                const Camera& camera,
                                                std::optional<std::size_t> own) {
  constexpr double kReach = 4'000'000;
  std::vector<std::array<double, 2>> hidden;
  for (std::size_t i = 0; i < hulls.size(); ++i) {
    if (own && *own == i) continue;
    if (const auto part = hiddenPart(line, camera.toward, hulls[i], kReach)) {
      hidden.push_back(*part);
    }
  }
  std::sort(hidden.begin(), hidden.end());
  std::vector<std::array<double, 2>> visible;
  const Vector along = add(line.b, line.a, -1);
  // Two solids that touch leave a gap of twice the skin between them. It is not a real one.
  const double gap = 6 * kSkin / std::max(1.0, std::sqrt(dot(along, along)));
  double at = 0;
  for (const auto& [from, to] : hidden) {
    if (from > at + gap) visible.push_back({at, from});
    at = std::max(at, to);
  }
  if (at < 1 - gap) visible.push_back({at, 1});
  return visible;
}

Vector pointOn(const Line& line, double t) {
  return add(line.a, add(line.b, line.a, -1), t);
}

std::vector<Vector> circle(const Vector& center, int axis, double radius) {
  const auto [u, v] = across(axis);
  std::vector<Vector> points;
  for (int i = 0; i <= kCorners; ++i) {
    const double angle = 2 * std::numbers::pi * i / kCorners;
    Vector point = center;
    point[u] += radius * std::cos(angle);
    point[v] += radius * std::sin(angle);
    points.push_back(point);
  }
  return points;
}

struct DrawnLine {
  Line line;
  Role role;
  std::optional<std::size_t> ownBar;
  bool fine = false;
};

std::vector<DrawnLine> linesOf(const Scene& scene, const Camera& camera) {
  std::vector<DrawnLine> lines;
  for (const SolidPart& part : scene.parts) {
    for (const Segment& edge : outline(part.solid)) {
      lines.push_back({{add(toVector(edge.a), part.shift), add(toVector(edge.b), part.shift)},
                       part.role,
                       std::nullopt});
    }
    for (const SolidPart::Mark& mark : part.marks) {
      const auto ring = circle(add(toVector(mark.center), part.shift), mark.axis, mark.radius);
      for (std::size_t i = 0; i + 1 < ring.size(); ++i) {
        lines.push_back({{ring[i], ring[i + 1]}, part.role, std::nullopt, true});
      }
    }
  }
  for (std::size_t i = 0; i < scene.bars.size(); ++i) {
    const Bar& bar = scene.bars[i];
    const auto axis = static_cast<std::size_t>(bar.axis);
    const auto [u, v] = across(bar.axis);
    const bool startFaces = camera.toward[axis] < 0;
    Vector end = bar.start;
    end[axis] += bar.length;
    const auto nearRing = circle(startFaces ? bar.start : end, bar.axis, bar.radius);
    const auto farRing = circle(startFaces ? end : bar.start, bar.axis, bar.radius);
    for (std::size_t k = 0; k + 1 < nearRing.size(); ++k) {
      lines.push_back({{nearRing[k], nearRing[k + 1]}, bar.role, i, true});
      // Of the far end, only the half that faces the viewer is not hidden by the bar itself.
      const Vector middle = add(add(farRing[k], farRing[k + 1]), bar.start, -2);
      if (middle[u] * camera.toward[u] + middle[v] * camera.toward[v] >= 0) {
        lines.push_back({{farRing[k], farRing[k + 1]}, bar.role, i, true});
      }
    }
    const double flat = std::hypot(camera.toward[u], camera.toward[v]);
    if (flat < 1e-9) continue;
    for (const double sign : {-1.0, 1.0}) {
      Vector from = bar.start;
      from[u] += sign * bar.radius * -camera.toward[v] / flat;
      from[v] += sign * bar.radius * camera.toward[u] / flat;
      Vector to = from;
      to[axis] += bar.length;
      lines.push_back({{from, to}, bar.role, i, true});
    }
  }
  return lines;
}

/// One thing that is filled with colour as a whole: a box or a bar.
struct Piece {
  Vector low{};
  Vector high{};
  Role role = Role::Placed;
  std::optional<Bar> bar;
};

/// True when the pictures of the two boxes share an area.
bool picturesOverlap(const Piece& a, const Piece& b, const Camera& camera) {
  // Two projected boxes are apart exactly when one of the three edge directions separates them.
  for (std::size_t axis = 0; axis < 3; ++axis) {
    Vector unit{};
    unit[axis] = 1;
    const Spot edge = camera.project(unit);
    const Vector normal =
        add({camera.right[0] * -edge.y, camera.right[1] * -edge.y, camera.right[2] * -edge.y},
            camera.up, -edge.x);
    const auto range = [&](const Piece& piece) {
      double low = 0;
      double high = 0;
      for (std::size_t i = 0; i < 3; ++i) {
        const double p = normal[i] * piece.low[i];
        const double q = normal[i] * piece.high[i];
        low += std::min(p, q);
        high += std::max(p, q);
      }
      return std::array{low, high};
    };
    const auto p = range(a);
    const auto q = range(b);
    constexpr double kEpsilon = 1e-6;
    if (p[1] <= q[0] + kEpsilon || q[1] <= p[0] + kEpsilon) return false;
  }
  return true;
}

/// True when `back` can never cover `front`, although their pictures overlap.
bool isBehind(const Piece& back, const Piece& front, const Camera& camera) {
  bool behind = false;
  for (std::size_t i = 0; i < 3; ++i) {
    const bool lower = back.high[i] <= front.low[i] + 1e-6;
    const bool higher = back.low[i] >= front.high[i] - 1e-6;
    if (camera.toward[i] > 0 ? lower : higher) behind = true;
    if (camera.toward[i] > 0 ? higher : lower) return false;
  }
  return behind;
}

/// Sort from back to front. Boxes can cover each other in a circle, and then one of them is cut in
/// two.
std::vector<Piece> backToFront(std::vector<Piece> pieces, const Camera& camera) {
  constexpr int kMaxCuts = 400;
  for (int cuts = 0;; ++cuts) {
    std::vector<std::vector<std::size_t>> inFront(pieces.size());
    std::vector<int> waiting(pieces.size(), 0);
    for (std::size_t a = 0; a < pieces.size(); ++a) {
      for (std::size_t b = 0; b < pieces.size(); ++b) {
        if (a == b || !isBehind(pieces[a], pieces[b], camera)) continue;
        if (!picturesOverlap(pieces[a], pieces[b], camera)) continue;
        inFront[a].push_back(b);
        ++waiting[b];
      }
    }
    std::vector<Piece> sorted;
    std::vector<std::size_t> ready;
    for (std::size_t i = pieces.size(); i-- > 0;) {
      if (waiting[i] == 0) ready.push_back(i);
    }
    while (!ready.empty()) {
      const std::size_t current = ready.back();
      ready.pop_back();
      waiting[current] = -1;
      sorted.push_back(pieces[current]);
      for (const std::size_t next : inFront[current]) {
        if (--waiting[next] == 0) ready.push_back(next);
      }
    }
    if (sorted.size() == pieces.size()) return sorted;
    std::size_t longest = pieces.size();
    std::size_t axis = 0;
    double length = 0;
    for (std::size_t i = 0; i < pieces.size(); ++i) {
      if (waiting[i] <= 0 || pieces[i].bar) continue;
      for (std::size_t k = 0; k < 3; ++k) {
        if (pieces[i].high[k] - pieces[i].low[k] <= length) continue;
        length = pieces[i].high[k] - pieces[i].low[k];
        longest = i;
        axis = k;
      }
    }
    if (longest == pieces.size() || cuts == kMaxCuts) {
      for (std::size_t i = 0; i < pieces.size(); ++i) {
        if (waiting[i] > 0) sorted.push_back(pieces[i]);
      }
      return sorted;
    }
    Piece half = pieces[longest];
    const double middle = (half.low[axis] + half.high[axis]) / 2;
    half.low[axis] = middle;
    pieces[longest].high[axis] = middle;
    pieces.push_back(half);
  }
}

/// Lighter for surfaces that face up in the picture, darker for those that face right.
Color shade(Role role, const Vector& normal, const Camera& camera) {
  const double light = 0.55 * std::max(0.0, dot(normal, camera.up)) +
                       0.25 * std::max(0.0, -dot(normal, camera.right)) +
                       0.2 * std::max(0.0, dot(normal, camera.toward));
  const double t = std::clamp(light / 0.55, 0.0, 1.0);
  const auto mix = [&](int dark, int bright) {
    return static_cast<int>(std::lround(dark + (bright - dark) * t));
  };
  switch (role) {
    case Role::Placed:
      return {mix(226, 252), mix(226, 252), mix(228, 252)};
    case Role::New:
      return {mix(150, 214), mix(198, 236), mix(222, 247)};
  }
  return {255, 255, 255};
}

void fill(const Piece& piece, const Camera& camera, const Placement& place, Page& page) {
  const auto spots = [&](const std::vector<Vector>& points) {
    std::vector<Spot> result;
    for (const Vector& point : points) result.push_back(place.at(camera.project(point)));
    return result;
  };
  if (piece.bar) {
    const Bar& bar = *piece.bar;
    const auto axis = static_cast<std::size_t>(bar.axis);
    const auto [u, v] = across(bar.axis);
    Vector end = bar.start;
    end[axis] += bar.length;
    Vector side{};
    const double flat = std::hypot(camera.toward[u], camera.toward[v]);
    if (flat > 1e-9) {
      side[u] = bar.radius * -camera.toward[v] / flat;
      side[v] = bar.radius * camera.toward[u] / flat;
    }
    const Vector outward = add(camera.toward, camera.up);
    const Color color = shade(bar.role, outward, camera);
    const bool startFaces = camera.toward[axis] < 0;
    page.shapes.emplace_back(
        Area{spots(circle(startFaces ? end : bar.start, bar.axis, bar.radius)), color, true});
    page.shapes.emplace_back(Area{
        spots({add(bar.start, side), add(end, side), add(end, side, -1), add(bar.start, side, -1)}),
        color, true});
    page.shapes.emplace_back(
        Area{spots(circle(startFaces ? bar.start : end, bar.axis, bar.radius)), color, true});
    return;
  }
  for (std::size_t axis = 0; axis < 3; ++axis) {
    const bool high = camera.toward[axis] > 0;
    const auto [u, v] = across(static_cast<int>(axis));
    std::vector<Vector> corners(4, piece.low);
    for (std::size_t i = 0; i < 4; ++i) {
      corners[i][axis] = high ? piece.high[axis] : piece.low[axis];
      corners[i][u] = i == 1 || i == 2 ? piece.high[u] : piece.low[u];
      corners[i][v] = i >= 2 ? piece.high[v] : piece.low[v];
    }
    Vector normal{};
    normal[axis] = high ? 1 : -1;
    page.shapes.emplace_back(Area{spots(corners), shade(piece.role, normal, camera), true});
  }
}

}  // namespace

double dot(const Vector& a, const Vector& b) {
  return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

Camera Camera::from(double turn, double height, bool upsideDown) {
  const double a = turn * std::numbers::pi / 180;
  const double h = height * std::numbers::pi / 180;
  Camera camera;
  camera.toward = {std::sin(a) * std::cos(h), -std::cos(a) * std::cos(h), std::sin(h)};
  camera.right = {std::cos(a), std::sin(a), 0};
  camera.up = {-std::sin(h) * std::sin(a), std::sin(h) * std::cos(a), std::cos(h)};
  if (upsideDown) {
    // The furniture is turned over front to back, so that its left side stays on the left.
    for (Vector* vector : {&camera.toward, &camera.right, &camera.up}) {
      (*vector)[1] = -(*vector)[1];
      (*vector)[2] = -(*vector)[2];
    }
  }
  return camera;
}

Spot Camera::project(const Vector& point) const {
  return {dot(point, right), -dot(point, up)};
}

std::vector<std::array<double, 2>> visibleParts(const Line& line, const Scene& scene,
                                                const Camera& camera,
                                                std::optional<std::size_t> ownBar) {
  return visibleAmong(line, hullsOf(scene), camera, ownBar);
}

double visibleShare(const Scene& scene, const Camera& camera) {
  const std::vector<Hull> hulls = hullsOf(scene);
  double total = 0;
  double visible = 0;
  for (const DrawnLine& drawn : linesOf(scene, camera)) {
    if (drawn.role != Role::New || drawn.fine) continue;
    const Vector along = add(drawn.line.b, drawn.line.a, -1);
    const double length = std::sqrt(dot(along, along));
    total += length;
    for (const auto& [from, to] : visibleAmong(drawn.line, hulls, camera, drawn.ownBar)) {
      visible += (to - from) * length;
    }
  }
  return total > 0 ? visible / total : 0;
}

double visibleMarks(const Scene& scene, const Camera& camera) {
  const std::vector<Hull> hulls = hullsOf(scene);
  double visible = 0;
  for (const DrawnLine& drawn : linesOf(scene, camera)) {
    if (!drawn.fine || drawn.ownBar) continue;
    for (const auto& [from, to] : visibleAmong(drawn.line, hulls, camera, std::nullopt)) {
      visible += (to - from) / kCorners;
    }
  }
  return visible;
}

Placement drawScene(const Scene& scene, const Camera& camera, const Frame& frame,
                    const std::vector<Vector>& extra, Page& page) {
  std::vector<Piece> pieces;
  for (const SolidPart& part : scene.parts) {
    for (const Box& box : part.solid) {
      pieces.push_back({add(toVector(box.lo), part.shift), add(toVector(box.hi), part.shift),
                        part.role, std::nullopt});
    }
  }
  for (const Bar& bar : scene.bars) {
    const Hull hull = hullOf(bar);
    pieces.push_back({hull.low, hull.high, bar.role, bar});
  }

  constexpr double kHuge = std::numeric_limits<double>::max();
  Spot low{kHuge, kHuge};
  Spot high{-kHuge, -kHuge};
  const auto include = [&](const Vector& point) {
    const Spot spot = camera.project(point);
    low = {std::min(low.x, spot.x), std::min(low.y, spot.y)};
    high = {std::max(high.x, spot.x), std::max(high.y, spot.y)};
  };
  for (const Piece& piece : pieces) {
    for (unsigned corner = 0; corner < 8; ++corner) {
      include({(corner & 1U) != 0 ? piece.high[0] : piece.low[0],
               (corner & 2U) != 0 ? piece.high[1] : piece.low[1],
               (corner & 4U) != 0 ? piece.high[2] : piece.low[2]});
    }
  }
  for (const Vector& point : extra) include(point);

  Placement place;
  place.scale = std::min({frame.width / std::max(1.0, high.x - low.x),
                          frame.height / std::max(1.0, high.y - low.y), frame.maxScale});
  place.origin = {frame.corner.x + frame.width / 2 - (low.x + high.x) / 2 * place.scale,
                  frame.corner.y + frame.height / 2 - (low.y + high.y) / 2 * place.scale};

  for (const Piece& piece : backToFront(std::move(pieces), camera)) {
    fill(piece, camera, place, page);
  }

  const std::vector<Hull> hulls = hullsOf(scene);
  const auto draw = [&](const Line& line, std::optional<std::size_t> own, double width,
                        const Color& color, bool dashed) {
    for (const auto& [from, to] : visibleAmong(line, hulls, camera, own)) {
      page.shapes.emplace_back(Stroke{{place.at(camera.project(pointOn(line, from))),
                                       place.at(camera.project(pointOn(line, to)))},
                                      width,
                                      color,
                                      dashed});
    }
  };
  for (const Role role : {Role::Placed, Role::New}) {
    for (const DrawnLine& drawn : linesOf(scene, camera)) {
      if (drawn.role != role) continue;
      const bool isNew = role == Role::New;
      const double width = (isNew ? 1.1 : 0.7) * (drawn.fine ? 0.6 : 1.0);
      draw(drawn.line, drawn.ownBar, width, isNew ? Color{12, 52, 74} : Color{96, 96, 100}, false);
    }
  }
  for (const Guide& guide : scene.guides) {
    draw({guide.a, guide.b}, std::nullopt, 0.6, {12, 110, 160}, true);
  }
  return place;
}

}  // namespace hexkey
