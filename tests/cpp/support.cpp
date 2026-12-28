#include "tests/cpp/support.hpp"

#include <algorithm>
#include <fstream>
#include <iterator>
#include <numeric>
#include <stdexcept>

#include "geometry/json.hpp"

namespace support {

using namespace hexkey;

std::uint64_t& seed() {
  static std::uint64_t value = 1;
  return value;
}

int& rounds() {
  static int value = 600;
  return value;
}

std::string readFile(const std::string& path) {
  std::ifstream file(path, std::ios::binary);
  if (!file) throw std::runtime_error("cannot read " + path);
  return {std::istreambuf_iterator<char>(file), {}};
}

std::string problemsOf(const std::string& design, const std::vector<Setting>& settings) {
  try {
    loadDesign(design, settings);
    return {};
  } catch (const DesignError& error) {
    std::string text;
    for (const Problem& problem : error.problems) {
      text += std::to_string(problem.line) + "|" + problem.where + "|" + problem.message + "\n";
    }
    return text;
  }
}

namespace {

constexpr int kCell = 200;

struct Grid {
  std::array<int, 3> size{};
  std::vector<int> owner;

  int& at(int x, int y, int z) {
    return owner[static_cast<std::size_t>((x * size[1] + y) * size[2] + z)];
  }
  bool inside(const std::array<int, 3>& c) const {
    return c[0] >= 0 && c[1] >= 0 && c[2] >= 0 && c[0] < size[0] && c[1] < size[1] &&
           c[2] < size[2];
  }
};

Json corner(int x, int y, int z) {
  return Json::Array{x, y, z};
}

std::string assemble(const Json::Array& panels, const Json::Array& hardware) {
  return writeJson(Json::Object{{"format", "hexkey-design/1"},
                                {"name", "Random"},
                                {"units", "0.1 mm"},
                                {"panels", panels},
                                {"hardware", hardware}});
}

}  // namespace

std::string randomDesign(std::mt19937_64& random, int maxPanels, int maxHardware) {
  const auto pick = [&](int from, int to) {
    return static_cast<int>(random() % static_cast<std::uint64_t>(to - from + 1)) + from;
  };
  for (;;) {
    Grid grid;
    for (int& size : grid.size) size = pick(2, 4);
    grid.owner.assign(static_cast<std::size_t>(grid.size[0] * grid.size[1] * grid.size[2]), -1);
    const int panels = pick(2, maxPanels);

    // Let parts grow cell by cell from a seed. Some stay small, some wrap around others.
    std::vector<std::array<int, 3>> cells;
    for (int p = 0; p < panels; ++p) {
      const std::array<int, 3> cell{pick(0, grid.size[0] - 1), pick(0, grid.size[1] - 1),
                                    pick(0, grid.size[2] - 1)};
      grid.at(cell[0], cell[1], cell[2]) = p;
    }
    const int growth = pick(4, 80);
    for (int i = 0; i < growth * 4; ++i) {
      std::array<int, 3> cell{pick(0, grid.size[0] - 1), pick(0, grid.size[1] - 1),
                              pick(0, grid.size[2] - 1)};
      const int owner = grid.at(cell[0], cell[1], cell[2]);
      if (owner < 0) continue;
      cell[static_cast<std::size_t>(pick(0, 2))] += pick(0, 1) * 2 - 1;
      if (grid.inside(cell) && grid.at(cell[0], cell[1], cell[2]) < 0) {
        grid.at(cell[0], cell[1], cell[2]) = owner;
      }
    }

    Json::Array panelJson;
    for (int p = 0; p < panels; ++p) {
      std::array<int, 3> lo{99, 99, 99};
      std::array<int, 3> hi{-1, -1, -1};
      const auto each = [&](auto visit) {
        for (int x = 0; x < grid.size[0]; ++x) {
          for (int y = 0; y < grid.size[1]; ++y) {
            for (int z = 0; z < grid.size[2]; ++z) visit(std::array<int, 3>{x, y, z});
          }
        }
      };
      each([&](std::array<int, 3> c) {
        if (grid.at(c[0], c[1], c[2]) != p) return;
        for (std::size_t i = 0; i < 3; ++i) {
          lo[i] = std::min(lo[i], c[i]);
          hi[i] = std::max(hi[i], c[i]);
        }
      });
      if (hi[0] < 0) continue;  // Another seed took its only cell.
      Json::Array cuts;
      each([&](std::array<int, 3> c) {
        for (std::size_t i = 0; i < 3; ++i) {
          if (c[i] < lo[i] || c[i] > hi[i]) return;
        }
        if (grid.at(c[0], c[1], c[2]) == p) return;
        cuts.emplace_back(Json::Object{{"at", corner(c[0] * kCell, c[1] * kCell, c[2] * kCell)},
                                       {"size", corner(kCell, kCell, kCell)}});
      });
      const std::string id = "part-" + std::to_string(p);
      panelJson.emplace_back(
          Json::Object{{"id", id},
                       {"name", id},
                       {"at", corner(lo[0] * kCell, lo[1] * kCell, lo[2] * kCell)},
                       {"size", corner((hi[0] - lo[0] + 1) * kCell, (hi[1] - lo[1] + 1) * kCell,
                                       (hi[2] - lo[2] + 1) * kCell)},
                       {"cuts", cuts}});
    }
    if (panelJson.size() < 2 || !problemsOf(assemble(panelJson, {})).empty()) continue;

    Json::Array hardware;
    const int wanted = pick(0, maxHardware);
    for (int attempt = 0; attempt < 30 && static_cast<int>(hardware.size()) < wanted; ++attempt) {
      const std::array<int, 3> cell{pick(0, grid.size[0] - 1), pick(0, grid.size[1] - 1),
                                    pick(0, grid.size[2] - 1)};
      const int axis = pick(0, 2);
      const bool forward = pick(0, 1) == 1;
      std::array<int, 3> next = cell;
      next[static_cast<std::size_t>(axis)] += forward ? 1 : -1;
      if (!grid.inside(next)) continue;
      const int a = grid.at(cell[0], cell[1], cell[2]);
      const int b = grid.at(next[0], next[1], next[2]);
      if (a < 0 || b < 0 || a == b) continue;
      std::array<int, 3> at{};
      for (std::size_t i = 0; i < 3; ++i) at[i] = cell[i] * kCell + kCell / 2;
      const auto along = static_cast<std::size_t>(axis);
      const std::string id = "joint-" + std::to_string(hardware.size());
      const std::string first = "part-" + std::to_string(a);
      const std::string second = "part-" + std::to_string(b);
      Json::Object item{{"id", id}, {"name", id}, {"diameter", 40}};
      if (pick(0, 1) == 0) {
        at[along] += forward ? kCell / 2 : -kCell / 2;
        const std::array<const char*, 3> names{"x", "y", "z"};
        item.emplace_back("type", "dowel");
        item.emplace_back("joins", Json::Array{first, second});
        item.emplace_back("along", names[along]);
        item.emplace_back("length", 100);
      } else {
        at[along] += forward ? -kCell / 2 : kCell / 2;
        const std::array<const char*, 6> names{"left", "right", "front", "back", "below", "above"};
        item.emplace_back("type", "screw");
        item.emplace_back("through", first);
        item.emplace_back("into", second);
        item.emplace_back("from", names[2 * along + (forward ? 0 : 1)]);
        item.emplace_back("length", 260);
        item.emplace_back("head_diameter", 80);
        item.emplace_back("head_height", 30);
      }
      item.emplace_back("at", Json::Array{corner(at[0], at[1], at[2])});
      hardware.emplace_back(std::move(item));
      if (!problemsOf(assemble(panelJson, hardware)).empty()) hardware.pop_back();
    }
    return assemble(panelJson, hardware);
  }
}

namespace {

/// Follows the rules in docs/semantics.md literally. It is meant to be easy to check by reading.
class Everything {
 public:
  explicit Everything(const Furniture& furniture)
      : f_(furniture),
        panelIn_(furniture.panels.size(), false),
        hardwareIn_(furniture.hardware.size(), false) {}

  std::optional<Best> run() {
    for (std::size_t p = 0; p < f_.panels.size(); ++p) {
      panelIn_[p] = true;
      go({}, false, false);
      panelIn_[p] = false;
    }
    return best_;
  }

 private:
  bool free(const Solid& moving, Side side) const {
    for (std::size_t p = 0; p < f_.panels.size(); ++p) {
      if (panelIn_[p] && blocks(f_.panels[p].solid, moving, side)) return false;
    }
    for (std::size_t h = 0; h < f_.hardware.size(); ++h) {
      if (hardwareIn_[h] && blocks(f_.hardware[h].solid, moving, side)) return false;
    }
    return true;
  }

  static bool allowed(Side side, bool upsideDown) {
    return side != (upsideDown ? Side::Above : Side::Below);
  }

  /// Screws that can be driven right now, used only to see whether the new panel is held.
  bool screwHolds(std::size_t panel, bool upsideDown) const {
    for (std::size_t h = 0; h < f_.hardware.size(); ++h) {
      const Hardware& piece = f_.hardware[h];
      if (piece.kind != HardwareKind::Screw || hardwareIn_[h]) continue;
      if (piece.panels[0] != panel && piece.panels[1] != panel) continue;
      if (!panelIn_[piece.panels[0]] || !panelIn_[piece.panels[1]]) continue;
      if (allowed(piece.from, upsideDown) && free(piece.solid, piece.from)) return true;
    }
    return false;
  }

  bool dowelHolds(std::size_t panel) const {
    for (std::size_t h = 0; h < f_.hardware.size(); ++h) {
      const Hardware& piece = f_.hardware[h];
      if (piece.kind != HardwareKind::Dowel || !hardwareIn_[h]) continue;
      if ((piece.panels[0] == panel || piece.panels[1] == panel) && panelIn_[piece.panels[0]] &&
          panelIn_[piece.panels[1]]) {
        return true;
      }
    }
    return false;
  }

  bool grooveHolds(std::size_t panel) const {
    for (std::size_t p = 0; p < f_.panels.size(); ++p) {
      if (p == panel || !panelIn_[p]) continue;
      for (const Side side : {Side::Left, Side::Front, Side::Below}) {
        if (blocks(f_.panels[p].solid, f_.panels[panel].solid, side) &&
            blocks(f_.panels[p].solid, f_.panels[panel].solid, opposite(side))) {
          return true;
        }
      }
    }
    return false;
  }

  void go(Best cost, bool upsideDown, bool justTurned) {
    if (best_ && cost >= *best_) return;
    if (cost.turns > 4) return;
    const auto in = [](bool value) { return value; };
    if (!upsideDown && std::all_of(panelIn_.begin(), panelIn_.end(), in) &&
        std::all_of(hardwareIn_.begin(), hardwareIn_.end(), in)) {
      best_ = cost;
      return;
    }
    for (std::size_t h = 0; h < f_.hardware.size(); ++h) {
      if (hardwareIn_[h]) continue;
      const Hardware& piece = f_.hardware[h];
      const bool first = panelIn_[piece.panels[0]];
      const bool second = panelIn_[piece.panels[1]];
      Side side = piece.from;
      if (piece.kind == HardwareKind::Screw) {
        if (!first || !second) continue;
      } else {
        if (first == second) continue;
        if (first) side = opposite(side);
      }
      if (!allowed(side, upsideDown) || !free(piece.solid, side)) continue;
      hardwareIn_[h] = true;
      go(cost, upsideDown, false);
      hardwareIn_[h] = false;
    }
    for (std::size_t p = 0; p < f_.panels.size(); ++p) {
      if (panelIn_[p]) continue;
      bool touches = false;
      for (std::size_t q = 0; q < f_.panels.size(); ++q) {
        touches |= panelIn_[q] && touch(f_.panels[p].body, f_.panels[q].body);
      }
      if (!touches) continue;
      for (const Side side : kSides) {
        if (!allowed(side, upsideDown) || !free(f_.panels[p].solid, side)) continue;
        Best next = cost;
        if (side != (upsideDown ? Side::Below : Side::Above)) ++next.sideways;
        if (upsideDown) ++next.inverted;
        panelIn_[p] = true;
        if (!dowelHolds(p) && !screwHolds(p, upsideDown) && !grooveHolds(p)) ++next.loose;
        go(next, upsideDown, false);
        panelIn_[p] = false;
      }
    }
    if (!justTurned) {
      ++cost.turns;
      go(cost, !upsideDown, true);
    }
  }

  const Furniture& f_;
  std::vector<bool> panelIn_;
  std::vector<bool> hardwareIn_;
  std::optional<Best> best_;
};

}  // namespace

std::optional<Best> tryEverything(const Furniture& furniture) {
  return Everything(furniture).run();
}

Count countOrders(const Furniture& furniture) {
  std::vector<std::size_t> order(furniture.panels.size());
  std::iota(order.begin(), order.end(), std::size_t{0});
  Count count;
  do {
    ++count.all;
    bool moves = true;
    bool touches = true;
    for (std::size_t i = 1; i < order.size(); ++i) {
      const Panel& panel = furniture.panels[order[i]];
      const auto placed = [&](auto test) {
        return std::any_of(order.begin(), order.begin() + static_cast<std::ptrdiff_t>(i),
                           [&](std::size_t p) { return test(furniture.panels[p]); });
      };
      moves &= std::any_of(kSides.begin(), kSides.end(), [&](Side side) {
        return !placed([&](const Panel& p) { return blocks(p.solid, panel.solid, side); });
      });
      touches &= placed([&](const Panel& p) { return touch(p.body, panel.body); });
    }
    count.withoutCollision += moves ? 1 : 0;
    count.valid += moves && touches ? 1 : 0;
  } while (std::next_permutation(order.begin(), order.end()));
  return count;
}

}  // namespace support
