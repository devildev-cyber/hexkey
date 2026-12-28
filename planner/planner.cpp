#include "planner/planner.hpp"

#include <algorithm>
#include <bit>
#include <limits>
#include <queue>
#include <tuple>
#include <unordered_map>
#include <unordered_set>

namespace hexkey {

namespace {

using Set = std::uint64_t;

constexpr Set one(std::size_t item) {
  return Set{1} << item;
}
constexpr Set kUpsideDown = Set{1} << 63;

template <typename Visit>
void forEach(Set set, Visit visit) {
  for (; set != 0; set &= set - 1) visit(static_cast<std::size_t>(std::countr_zero(set)));
}

/// Everything the search asks about the furniture, worked out once.
class Relations {
 public:
  explicit Relations(const Furniture& furniture)
      : panels(furniture.panels.size()), items(panels + furniture.hardware.size()) {
    std::vector<const Solid*> solids;
    for (const Panel& panel : furniture.panels) solids.push_back(&panel.solid);
    for (const Hardware& hardware : furniture.hardware) solids.push_back(&hardware.solid);
    inTheWay.resize(items);
    touching.resize(panels, 0);
    for (std::size_t a = 0; a < items; ++a) {
      for (std::size_t b = 0; b < items; ++b) {
        if (a == b) continue;
        for (const Side side : kSides) {
          if (blocks(*solids[b], *solids[a], side)) inTheWay[a][index(side)] |= one(b);
        }
        if (a < panels && b < panels && touch(furniture.panels[a].body, furniture.panels[b].body)) {
          touching[a] |= one(b);
        }
      }
    }
    for (std::size_t h = 0; h < furniture.hardware.size(); ++h) {
      const Hardware& hardware = furniture.hardware[h];
      const bool dowel = hardware.kind == HardwareKind::Dowel;
      joints.push_back({panels + h, dowel, hardware.panels, hardware.from});
      (dowel ? dowels : screws) |= one(panels + h);
    }
    allPanels = one(panels) - 1;
  }

  struct Joint {
    std::size_t item;
    bool dowel;
    std::array<std::size_t, 2> panels;
    Side from;

    Set both() const { return one(panels[0]) | one(panels[1]); }
    /// The side a dowel comes from when `last` is the panel still to be added.
    Side dowelSide(std::size_t last) const { return last == panels[0] ? from : opposite(from); }
  };

  static std::size_t index(Side side) { return static_cast<std::size_t>(side); }

  std::size_t panels;
  std::size_t items;
  /// inTheWay[a][side]: the items that stop item a on its way in from that side.
  std::vector<std::array<Set, 6>> inTheWay;
  std::vector<Set> touching;
  std::vector<Joint> joints;
  Set dowels = 0;
  Set screws = 0;
  Set allPanels = 0;
};

bool suits(Side side, bool upsideDown) {
  return side != (upsideDown ? Side::Above : Side::Below);
}
bool fromTop(Side side, bool upsideDown) {
  return side == (upsideDown ? Side::Below : Side::Above);
}

/// Sides in order of preference while the build stands upright or upside down.
std::array<Side, 6> preferred(bool upsideDown) {
  const Side top = upsideDown ? Side::Below : Side::Above;
  return {top, Side::Front, Side::Right, Side::Left, Side::Back, opposite(top)};
}

/// The dowels that a new panel needs in the build, and whether they can be pushed in from `side`.
struct Preparation {
  bool possible = false;
  Set dowels = 0;
};

Preparation prepare(const Relations& r, Set placed, std::size_t panel, Side side) {
  Preparation result;
  for (const Relations::Joint& joint : r.joints) {
    if (!joint.dowel || (joint.both() & one(panel)) == 0) continue;
    if ((joint.both() & ~one(panel) & placed) == 0) continue;
    if (joint.dowelSide(panel) != side) return {};
    if ((r.inTheWay[joint.item][Relations::index(side)] & placed) != 0) return {};
    result.dowels |= one(joint.item);
  }
  result.possible = (r.inTheWay[panel][Relations::index(side)] & (placed | result.dowels)) == 0;
  return result;
}

/// All hardware that belongs between the given panels.
Set hardwareWithin(const Relations& r, Set panels) {
  Set result = 0;
  for (const Relations::Joint& joint : r.joints) {
    if ((joint.both() & ~panels) == 0) result |= one(joint.item);
  }
  return result;
}

/// Could `panel` be the last one added to the finished group `panels`, with all its hardware?
bool canBeLast(const Relations& r, Set panels, std::size_t panel) {
  const Set rest = panels & ~one(panel);
  const Set hardware = hardwareWithin(r, panels);
  const Set own = hardware & ~hardwareWithin(r, rest);
  bool free = true;
  for (const Relations::Joint& joint : r.joints) {
    if (joint.dowel || (own & one(joint.item)) == 0) continue;
    if ((r.inTheWay[joint.item][Relations::index(joint.from)] & (panels | hardware)) != 0) {
      free = false;
    }
  }
  if (!free) return false;
  const Set placed = rest | (hardware & ~own);
  return std::any_of(kSides.begin(), kSides.end(),
                     [&](Side side) { return prepare(r, placed, panel, side).possible; });
}

/// Take parts off while any part can leave. Fewer parts never block more, so the order of removal
/// does not matter, and what is left when nothing moves is locked for certain.
Set lockedPart(const Relations& r, Set panels) {
  bool moved = true;
  while (moved && std::popcount(panels) > 1) {
    moved = false;
    forEach(panels, [&](std::size_t panel) {
      if (std::popcount(panels) <= 1 || !canBeLast(r, panels, panel)) return;
      panels &= ~one(panel);
      moved = true;
    });
  }
  return std::popcount(panels) > 1 ? panels : 0;
}

class Clock {
 public:
  explicit Clock(const Limits& limits)
      : limits_(limits), end_(std::chrono::steady_clock::now() + limits.time) {}

  bool expired(std::size_t states) {
    if (states >= limits_.states) return true;
    if (states % 256 == 0 && std::chrono::steady_clock::now() > end_) late_ = true;
    return late_;
  }

 private:
  Limits limits_;
  std::chrono::steady_clock::time_point end_;
  bool late_ = false;
};

/// Look for any order, last panel first. Finds one quickly when parts are not trapped by the rule
/// that every new part must touch the build.
class AnyOrder {
 public:
  AnyOrder(const Relations& relations, Clock& clock) : r_(relations), clock_(clock) {}

  bool search(Set panels) {
    if (std::popcount(panels) == 1) {
      sequence.push_back(static_cast<std::size_t>(std::countr_zero(panels)));
      return true;
    }
    if (failed_.contains(panels) || stopped) return false;
    if (clock_.expired(states++)) {
      stopped = true;
      return false;
    }
    // Trying parts that leave the rest in one piece first almost never needs to go back.
    for (const bool keepsTogether : {true, false}) {
      for (std::size_t panel = r_.panels; panel-- > 0;) {
        const Set rest = panels & ~one(panel);
        if (rest == panels || (r_.touching[panel] & rest) == 0) continue;
        if (together(rest) != keepsTogether || !canBeLast(r_, panels, panel)) continue;
        if (search(rest)) {
          sequence.push_back(panel);
          return true;
        }
        if (stopped) return false;
      }
    }
    failed_.insert(panels);
    return false;
  }

  std::size_t states = 0;
  bool stopped = false;
  /// The order found, first panel first.
  std::vector<std::size_t> sequence;

 private:
  bool together(Set panels) const {
    Set reached = panels & (~panels + 1);
    for (Set open = reached; open != 0;) {
      const auto panel = static_cast<std::size_t>(std::countr_zero(open));
      open &= open - 1;
      const Set fresh = r_.touching[panel] & panels & ~reached;
      reached |= fresh;
      open |= fresh;
    }
    return reached == panels;
  }

  const Relations& r_;
  Clock& clock_;
  std::unordered_set<Set> failed_;
};

/// Orders are compared by these numbers, the first one that differs decides.
struct Cost {
  int loose = 0;
  int turns = 0;
  int sideways = 0;
  int inverted = 0;
  friend auto operator<=>(const Cost&, const Cost&) = default;
};

constexpr int kMany = 1'000'000;
constexpr std::size_t kNoPanel = 64;

struct Arrival {
  Set previous = 0;
  std::size_t panel = kNoPanel;  // kNoPanel: the build was turned over
  Side from = Side::Above;
  Cost cost;
  bool loose = false;
  bool done = false;
};

/// Look for the best order. A state is the set of parts in place and which way up the build stands;
/// how it was reached does not matter for what can follow, so each state is examined once.
class BestOrder {
 public:
  BestOrder(const Relations& relations, Clock& clock) : r_(relations), clock_(clock) {}

  /// Ignore everything that costs more than an order that is already known.
  void neverWorseThan(const Cost& cost) { ceiling_ = cost; }
  /// Consider only this order of panels, and look for the best sides and turns.
  void follow(const std::vector<std::size_t>& sequence) { sequence_ = &sequence; }

  bool search() {
    for (std::size_t panel = 0; panel < r_.panels; ++panel) {
      if (sequence_ != nullptr && sequence_->front() != panel) continue;
      offer(one(panel), {0, panel, Side::Above, {}, false, false});
    }
    while (!open_.empty()) {
      const auto [cost, number, state] = open_.top();
      open_.pop();
      Arrival& arrival = seen_.at(state);
      if (arrival.done) continue;
      arrival.done = true;
      if (state == (one(r_.items) - 1)) {
        goal = state;
        return true;
      }
      if (clock_.expired(states++)) {
        stopped = true;
        return false;
      }
      expand(state, cost);
    }
    return false;
  }

  std::vector<Step> steps() const {
    std::vector<Set> path;
    for (Set state = goal; state != 0; state = seen_.at(state).previous) path.push_back(state);
    std::reverse(path.begin(), path.end());
    return describe(path);
  }

  Cost cost() const { return seen_.at(goal).cost; }

  std::size_t states = 0;
  bool stopped = false;
  Set goal = 0;

 private:
  using Entry = std::tuple<Cost, std::size_t, Set>;

  void offer(Set state, const Arrival& arrival) {
    if (arrival.cost > ceiling_) return;
    const auto [it, fresh] = seen_.try_emplace(state, arrival);
    if (!fresh) {
      if (it->second.done || it->second.cost <= arrival.cost) return;
      it->second = arrival;
    }
    open_.emplace(arrival.cost, number_++, state);
  }

  /// Drive every screw that can be reached. Waiting never helps: parts are only added, and a screw
  /// lies inside the two panels it joins, so it can never be in the way of another part.
  Set withScrews(Set state) const {
    const bool upsideDown = (state & kUpsideDown) != 0;
    const Set placed = state & ~kUpsideDown;
    Set added = 0;
    for (const Relations::Joint& joint : r_.joints) {
      if (joint.dowel || (placed & one(joint.item)) != 0) continue;
      if ((joint.both() & ~placed) != 0 || !suits(joint.from, upsideDown)) continue;
      if ((r_.inTheWay[joint.item][Relations::index(joint.from)] & placed) != 0) continue;
      added |= one(joint.item);
    }
    return state | added;
  }

  /// Held by new hardware, or by a groove: one placed part that stops it on two opposite sides.
  bool isHeld(std::size_t panel, Set before, Set after) const {
    const Set added = after & ~before;
    for (const Relations::Joint& joint : r_.joints) {
      if ((added & one(joint.item)) != 0 && (joint.both() & one(panel)) != 0) return true;
    }
    const auto& way = r_.inTheWay[panel];
    for (std::size_t axis = 0; axis < 3; ++axis) {
      if ((way[2 * axis] & way[2 * axis + 1] & before & r_.allPanels) != 0) return true;
    }
    return false;
  }

  void expand(Set state, const Cost& cost) {
    const bool upsideDown = (state & kUpsideDown) != 0;
    const Set placed = state & ~kUpsideDown;
    const auto count = static_cast<std::size_t>(std::popcount(placed & r_.allPanels));
    for (std::size_t panel = 0; panel < r_.panels; ++panel) {
      if (sequence_ != nullptr && (count >= r_.panels || (*sequence_)[count] != panel)) continue;
      if ((placed & one(panel)) != 0 || (r_.touching[panel] & placed) == 0) continue;
      for (const Side side : preferred(upsideDown)) {
        if (!suits(side, upsideDown)) continue;
        const Preparation ready = prepare(r_, placed, panel, side);
        if (!ready.possible) continue;
        Cost next = cost;
        if (!fromTop(side, upsideDown)) ++next.sideways;
        const Set result = withScrews(state | ready.dowels | one(panel));
        const bool loose = !isHeld(panel, placed, result);
        if (loose) ++next.loose;
        if (upsideDown) ++next.inverted;
        offer(result, {state, panel, side, next, loose, false});
      }
    }
    Cost turned = cost;
    ++turned.turns;
    offer(withScrews(state ^ kUpsideDown), {state, kNoPanel, Side::Above, turned, false, false});
  }

  std::vector<Step> describe(const std::vector<Set>& path) const {
    std::vector<Step> result;
    bool turned = false;
    Set before = 0;
    for (const Set state : path) {
      const Arrival& arrival = seen_.at(state);
      const Set added = (state & ~kUpsideDown) & ~(before & ~kUpsideDown);
      Step step;
      step.upsideDown = (state & kUpsideDown) != 0;
      forEach(added & r_.dowels, [&](std::size_t i) { step.dowels.push_back(i - r_.panels); });
      forEach(added & r_.screws, [&](std::size_t i) { step.screws.push_back(i - r_.panels); });
      if (arrival.panel == kNoPanel) {
        turned = true;
        if (step.screws.empty() && state != goal) {
          before = state;
          continue;  // The next step shows the turn together with its part.
        }
      } else {
        step.hasPanel = true;
        step.isFirst = before == 0;
        step.panel = arrival.panel;
        step.from = arrival.from;
        step.isLoose = arrival.loose;
      }
      step.turn = turned;
      turned = false;
      before = state;
      result.push_back(std::move(step));
    }
    return result;
  }

  const Relations& r_;
  Clock& clock_;
  std::unordered_map<Set, Arrival> seen_;
  std::priority_queue<Entry, std::vector<Entry>, std::greater<>> open_;
  std::size_t number_ = 0;
  Cost ceiling_{kMany, kMany, kMany, kMany};
  const std::vector<std::size_t>* sequence_ = nullptr;
};

/// Start from a known order and move one panel at a time while that makes the order better.
class Improver {
 public:
  Improver(const Relations& relations, Clock& clock) : r_(relations), clock_(clock) {}

  bool start(const std::vector<std::size_t>& sequence) { return consider(sequence); }

  void improve() {
    bool better = true;
    while (better && tries_ < kTries) {
      better = false;
      for (std::size_t from = 0; from < r_.panels && !better; ++from) {
        for (std::size_t to = 0; to < r_.panels && !better; ++to) {
          if (from == to) continue;
          std::vector<std::size_t> changed = sequence_;
          const std::size_t panel = changed[from];
          changed.erase(changed.begin() + static_cast<std::ptrdiff_t>(from));
          changed.insert(changed.begin() + static_cast<std::ptrdiff_t>(to), panel);
          better = consider(changed);
        }
      }
    }
  }

  const std::vector<Step>& steps() const { return steps_; }
  const Cost& cost() const { return cost_; }

 private:
  static constexpr int kTries = 4000;

  bool consider(const std::vector<std::size_t>& sequence) {
    ++tries_;
    BestOrder order(r_, clock_);
    order.follow(sequence);
    order.neverWorseThan(cost_);
    if (!order.search() || !(order.cost() < cost_)) return false;
    cost_ = order.cost();
    steps_ = order.steps();
    sequence_ = sequence;
    return true;
  }

  const Relations& r_;
  Clock& clock_;
  int tries_ = 0;
  Cost cost_{kMany, kMany, kMany, kMany};
  std::vector<Step> steps_;
  std::vector<std::size_t> sequence_;
};

void explain(const Relations& r, Set locked, Plan& plan) {
  // Leave out every panel that is not needed for the lock.
  bool smaller = true;
  while (smaller) {
    smaller = false;
    forEach(locked, [&](std::size_t panel) {
      if (smaller) return;
      const Set rest = lockedPart(r, locked & ~one(panel));
      if (rest == 0) return;
      locked = rest;
      smaller = true;
    });
  }
  const Set hardware = hardwareWithin(r, locked);
  forEach(locked, [&](std::size_t panel) {
    plan.locked.push_back(panel);
    for (const Side side : kSides) {
      Obstacle obstacle{panel, side, {}};
      forEach(r.inTheWay[panel][Relations::index(side)] & (locked | (hardware & r.dowels)),
              [&](std::size_t item) { obstacle.items.push_back(item); });
      plan.obstacles.push_back(std::move(obstacle));
    }
  });
}

}  // namespace

Plan planAssembly(const Furniture& furniture, const Limits& limits) {
  Plan plan;
  const Relations relations(furniture);

  // Whether parts can move at all is quick to decide, whatever the limits are.
  const Set locked = lockedPart(relations, relations.allPanels);
  if (locked != 0) {
    plan.outcome = Outcome::Impossible;
    explain(relations, locked, plan);
    return plan;
  }

  Clock clock(limits);
  AnyOrder any(relations, clock);
  const bool exists = any.search(relations.allPanels);
  plan.states = any.states;
  if (!exists) {
    plan.outcome = any.stopped ? Outcome::GaveUp : Outcome::Impossible;
    return plan;
  }

  // A known order first: it is the answer if time runs out, and it keeps the full search small.
  // It is short work, so it has its own limits and is found even when the main ones are tiny.
  Clock patient({std::numeric_limits<std::size_t>::max(), std::chrono::milliseconds{2'000}});
  Improver improver(relations, patient);
  if (!improver.start(any.sequence)) return plan;
  improver.improve();
  plan.outcome = Outcome::Found;

  BestOrder best(relations, clock);
  best.neverWorseThan(improver.cost());
  const bool complete = best.search();
  plan.states += best.states;
  plan.provenBest = complete;
  const Cost cost = complete ? best.cost() : improver.cost();
  plan.steps = complete ? best.steps() : improver.steps();
  plan.loose = cost.loose;
  plan.turns = cost.turns;
  plan.sideways = cost.sideways;
  plan.inverted = cost.inverted;
  return plan;
}

}  // namespace hexkey
