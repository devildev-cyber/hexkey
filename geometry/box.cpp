#include "geometry/box.hpp"

#include <algorithm>
#include <cstddef>

namespace hexkey {

const char* nameOf(Side side) {
  switch (side) {
    case Side::Left:
      return "left";
    case Side::Right:
      return "right";
    case Side::Front:
      return "front";
    case Side::Back:
      return "back";
    case Side::Below:
      return "below";
    case Side::Above:
      return "above";
  }
  return "?";
}

bool isEmpty(const Box& box) {
  return box.lo[0] >= box.hi[0] || box.lo[1] >= box.hi[1] || box.lo[2] >= box.hi[2];
}

bool overlap(const Box& a, const Box& b) {
  for (std::size_t i = 0; i < 3; ++i) {
    if (a.hi[i] <= b.lo[i] || b.hi[i] <= a.lo[i]) return false;
  }
  return true;
}

bool overlap(const Solid& a, const Solid& b) {
  return std::any_of(a.begin(), a.end(), [&](const Box& p) {
    return std::any_of(b.begin(), b.end(), [&](const Box& q) { return overlap(p, q); });
  });
}

namespace {

bool touchBoxes(const Box& a, const Box& b) {
  int touching = 0;
  for (std::size_t i = 0; i < 3; ++i) {
    if (a.hi[i] < b.lo[i] || b.hi[i] < a.lo[i]) return false;
    if (a.hi[i] == b.lo[i] || b.hi[i] == a.lo[i]) ++touching;
  }
  return touching == 1;
}

}  // namespace

bool touch(const Solid& a, const Solid& b) {
  return std::any_of(a.begin(), a.end(), [&](const Box& p) {
    return std::any_of(b.begin(), b.end(), [&](const Box& q) { return touchBoxes(p, q); });
  });
}

Box sweep(const Box& box, Side side) {
  Box path = box;
  const auto axis = static_cast<std::size_t>(axisOf(side));
  if (isPositive(side)) {
    path.hi[axis] = kFar;
  } else {
    path.lo[axis] = -kFar;
  }
  return path;
}

bool blocks(const Solid& obstacle, const Solid& moving, Side from) {
  return std::any_of(moving.begin(), moving.end(), [&](const Box& box) {
    const Box path = sweep(box, from);
    return std::any_of(obstacle.begin(), obstacle.end(),
                       [&](const Box& other) { return overlap(path, other); });
  });
}

Solid subtract(const Solid& solid, const Box& tool) {
  Solid rest;
  for (Box box : solid) {
    if (!overlap(box, tool)) {
      rest.push_back(box);
      continue;
    }
    // Slice off everything outside the tool, one axis at a time. What is left lies inside it.
    for (std::size_t i = 0; i < 3; ++i) {
      if (box.lo[i] < tool.lo[i]) {
        Box slice = box;
        slice.hi[i] = tool.lo[i];
        rest.push_back(slice);
        box.lo[i] = tool.lo[i];
      }
      if (box.hi[i] > tool.hi[i]) {
        Box slice = box;
        slice.lo[i] = tool.hi[i];
        rest.push_back(slice);
        box.hi[i] = tool.hi[i];
      }
    }
  }
  return rest;
}

void unite(Solid& solid, const Box& box) {
  Solid fresh{box};
  for (const Box& existing : solid) fresh = subtract(fresh, existing);
  solid.insert(solid.end(), fresh.begin(), fresh.end());
}

Solid simplify(Solid solid) {
  const auto joined = [](const Box& a, const Box& b, Box& result) {
    int differing = -1;
    for (std::size_t i = 0; i < 3; ++i) {
      if (a.lo[i] == b.lo[i] && a.hi[i] == b.hi[i]) continue;
      if (differing >= 0) return false;
      differing = static_cast<int>(i);
    }
    if (differing < 0) return false;
    const auto axis = static_cast<std::size_t>(differing);
    if (a.hi[axis] != b.lo[axis] && b.hi[axis] != a.lo[axis]) return false;
    result = a;
    result.lo[axis] = std::min(a.lo[axis], b.lo[axis]);
    result.hi[axis] = std::max(a.hi[axis], b.hi[axis]);
    return true;
  };
  bool changed = true;
  while (changed) {
    changed = false;
    for (std::size_t i = 0; i < solid.size(); ++i) {
      for (std::size_t j = i + 1; j < solid.size();) {
        Box both;
        if (joined(solid[i], solid[j], both)) {
          solid[i] = both;
          solid.erase(solid.begin() + static_cast<std::ptrdiff_t>(j));
          changed = true;
        } else {
          ++j;
        }
      }
    }
  }
  std::sort(solid.begin(), solid.end(),
            [](const Box& a, const Box& b) { return a.lo != b.lo ? a.lo < b.lo : a.hi < b.hi; });
  return solid;
}

std::int64_t volume(const Solid& solid) {
  std::int64_t total = 0;
  for (const Box& box : solid) {
    std::int64_t size = 1;
    for (std::size_t i = 0; i < 3; ++i) size *= box.hi[i] - box.lo[i];
    total += size;
  }
  return total;
}

bool contains(const Solid& solid, const Box& box) {
  Solid rest{box};
  for (const Box& part : solid) rest = subtract(rest, part);
  return rest.empty();
}

bool isConnected(const Solid& solid) {
  if (solid.empty()) return false;
  std::vector<bool> reached(solid.size(), false);
  std::vector<std::size_t> open{0};
  reached[0] = true;
  std::size_t count = 1;
  while (!open.empty()) {
    const std::size_t current = open.back();
    open.pop_back();
    for (std::size_t other = 0; other < solid.size(); ++other) {
      if (reached[other] || !touchBoxes(solid[current], solid[other])) continue;
      reached[other] = true;
      ++count;
      open.push_back(other);
    }
  }
  return count == solid.size();
}

Box bounds(const Solid& solid) {
  Box all = solid.front();
  for (const Box& box : solid) {
    for (std::size_t i = 0; i < 3; ++i) {
      all.lo[i] = std::min(all.lo[i], box.lo[i]);
      all.hi[i] = std::max(all.hi[i], box.hi[i]);
    }
  }
  return all;
}

Solid moved(const Solid& solid, const Point& by) {
  Solid result = solid;
  for (Box& box : result) {
    for (std::size_t i = 0; i < 3; ++i) {
      box.lo[i] += by[i];
      box.hi[i] += by[i];
    }
  }
  return result;
}

bool sameShape(const Solid& a, const Solid& b) {
  if (volume(a) != volume(b)) return false;
  const Box p = bounds(a);
  const Box q = bounds(b);
  const Solid shifted = moved(b, {p.lo[0] - q.lo[0], p.lo[1] - q.lo[1], p.lo[2] - q.lo[2]});
  return std::all_of(shifted.begin(), shifted.end(),
                     [&](const Box& box) { return contains(a, box); });
}

std::vector<Segment> outline(const Solid& solid) {
  std::array<std::vector<Unit>, 3> grid;
  for (std::size_t i = 0; i < 3; ++i) {
    for (const Box& box : solid) {
      grid[i].push_back(box.lo[i]);
      grid[i].push_back(box.hi[i]);
    }
    std::sort(grid[i].begin(), grid[i].end());
    grid[i].erase(std::unique(grid[i].begin(), grid[i].end()), grid[i].end());
  }
  const std::array<std::size_t, 3> cells{grid[0].size() - 1, grid[1].size() - 1,
                                         grid[2].size() - 1};
  std::vector<bool> full(cells[0] * cells[1] * cells[2], false);
  const auto slot = [&](std::size_t x, std::size_t y, std::size_t z) {
    return (x * cells[1] + y) * cells[2] + z;
  };
  const auto position = [&](std::size_t axis, Unit value) {
    return static_cast<std::size_t>(std::lower_bound(grid[axis].begin(), grid[axis].end(), value) -
                                    grid[axis].begin());
  };
  for (const Box& box : solid) {
    for (std::size_t x = position(0, box.lo[0]); x < position(0, box.hi[0]); ++x) {
      for (std::size_t y = position(1, box.lo[1]); y < position(1, box.hi[1]); ++y) {
        for (std::size_t z = position(2, box.lo[2]); z < position(2, box.hi[2]); ++z) {
          full[slot(x, y, z)] = true;
        }
      }
    }
  }
  // Cell numbers are shifted by one, so that 0 and cells + 1 lie outside the grid.
  const auto isFull = [&](const std::array<std::size_t, 3>& shifted) {
    for (std::size_t i = 0; i < 3; ++i) {
      if (shifted[i] == 0 || shifted[i] > cells[i]) return false;
    }
    return static_cast<bool>(full[slot(shifted[0] - 1, shifted[1] - 1, shifted[2] - 1)]);
  };

  std::vector<Segment> edges;
  for (std::size_t along = 0; along < 3; ++along) {
    const std::size_t u = (along + 1) % 3;
    const std::size_t v = (along + 2) % 3;
    for (std::size_t i = 0; i < grid[u].size(); ++i) {
      for (std::size_t j = 0; j < grid[v].size(); ++j) {
        bool open = false;
        for (std::size_t k = 0; k < cells[along]; ++k) {
          const auto at = [&](std::size_t du, std::size_t dv) {
            std::array<std::size_t, 3> cell{};
            cell[along] = k + 1;
            cell[u] = i + du;
            cell[v] = j + dv;
            return isFull(cell);
          };
          const bool a = at(0, 0);
          const bool d = at(1, 1);
          const int count = int{a} + int{d} + int{at(1, 0)} + int{at(0, 1)};
          const bool isEdge = count == 1 || count == 3 || (count == 2 && a == d);
          if (!isEdge) {
            open = false;
            continue;
          }
          if (open) {
            edges.back().b[along] = grid[along][k + 1];
            continue;
          }
          Segment edge;
          edge.a[u] = edge.b[u] = grid[u][i];
          edge.a[v] = edge.b[v] = grid[v][j];
          edge.a[along] = grid[along][k];
          edge.b[along] = grid[along][k + 1];
          edges.push_back(edge);
          open = true;
        }
      }
    }
  }
  return edges;
}

}  // namespace hexkey
