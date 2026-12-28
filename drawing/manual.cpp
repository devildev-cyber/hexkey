#include "drawing/manual.hpp"

#include <algorithm>
#include <cmath>
#include <map>
#include <tuple>

#include "drawing/scene.hpp"

namespace hexkey {

namespace {

constexpr Color kBlack{20, 20, 24};
constexpr Color kGrey{110, 110, 116};
constexpr Color kPale{205, 205, 210};
constexpr Color kAccent{12, 110, 160};
constexpr double kMargin = 42;
constexpr double kViewHeight = 27;
/// How far screws are drawn from their place, in screw lengths.
constexpr double kScrewDistance = 1.5;

std::string millimetres(Unit units) {
  std::string text = std::to_string(units / 10);
  if (units % 10 != 0) text += "." + std::to_string(units % 10);
  return text;
}

Vector toVector(const Point& p) {
  return {static_cast<double>(p[0]), static_cast<double>(p[1]), static_cast<double>(p[2])};
}

Vector outwards(Side side, double distance) {
  Vector result{};
  result[static_cast<std::size_t>(axisOf(side))] = isPositive(side) ? distance : -distance;
  return result;
}

Vector add(const Vector& a, const Vector& b) {
  return {a[0] + b[0], a[1] + b[1], a[2] + b[2]};
}

/// The side as the reader sees it. The build is turned over front to back.
Side asSeen(Side side, bool upsideDown) {
  return upsideDown && axisOf(side) != 0 ? opposite(side) : side;
}

std::string counted(std::size_t count, const std::string& name) {
  return std::to_string(count) + " × " + name;
}

struct HardwareCount {
  std::string name;
  std::size_t count = 0;
  const Hardware* example = nullptr;
};

/// Equal hardware added up, whichever joint it belongs to.
std::vector<HardwareCount> countHardware(const Furniture& furniture,
                                         const std::vector<std::size_t>& groups) {
  std::vector<HardwareCount> result;
  for (const std::size_t group : groups) {
    const Hardware& piece = furniture.hardware[group];
    const auto same = std::find_if(result.begin(), result.end(), [&](const HardwareCount& other) {
      const Hardware& e = *other.example;
      return std::tie(e.name, e.kind, e.diameter, e.length, e.headDiameter) ==
             std::tie(piece.name, piece.kind, piece.diameter, piece.length, piece.headDiameter);
    });
    if (same == result.end()) {
      result.push_back({piece.name, piece.at.size(), &piece});
    } else {
      same->count += piece.at.size();
    }
  }
  return result;
}

/// A, B, C and so on. I and O are left out because they look like numbers.
std::string letterFor(std::size_t index) {
  constexpr std::string_view kLetters = "ABCDEFGHJKLMNPQRSTUVWXYZ";
  std::string letter(1, kLetters[index % kLetters.size()]);
  const std::size_t round = index / kLetters.size();
  return round == 0 ? letter : letter + std::to_string(round + 1);
}

/// Which hardware is in place, and everything needed to draw the build at one moment.
struct Build {
  std::vector<std::size_t> panels;
  std::vector<std::size_t> hardware;

  bool has(std::size_t panel) const {
    return std::find(panels.begin(), panels.end(), panel) != panels.end();
  }
};

class Artist {
 public:
  explicit Artist(const Furniture& furniture) : f_(furniture) {}

  /// Circles for the holes that are still open, and for the heads of screws that are in.
  std::vector<SolidPart::Mark> marksOn(std::size_t panel, const Build& build) const {
    std::vector<SolidPart::Mark> marks;
    for (std::size_t h = 0; h < f_.hardware.size(); ++h) {
      const Hardware& piece = f_.hardware[h];
      const bool isFirst = piece.panels[0] == panel;
      if (!isFirst && piece.panels[1] != panel) continue;
      const bool in =
          std::find(build.hardware.begin(), build.hardware.end(), h) != build.hardware.end();
      const int axis = axisOf(piece.from);
      if (piece.kind == HardwareKind::Dowel) {
        // A dowel leaves nothing to see once it is in its hole.
        for (const Point& at : piece.at) marks.push_back({at, axis, piece.diameter / 2.0});
        continue;
      }
      if (isFirst) {
        for (const Point& at : piece.at) {
          marks.push_back({at, axis, piece.headDiameter / 2.0});
          if (in) marks.push_back({at, axis, piece.headDiameter / 4.0});
        }
      }
    }
    return marks;
  }

  SolidPart part(std::size_t panel, const Build& build, Role role, const Vector& shift) const {
    return {f_.panels[panel].body, role, shift, marksOn(panel, build)};
  }

  Scene finished(const Build& build) const {
    Scene scene;
    for (const std::size_t panel : build.panels) {
      scene.parts.push_back(part(panel, build, Role::Placed, {}));
    }
    return scene;
  }

  const Furniture& f_;
};

/// The part of a dowel that sticks out of the panel it was pushed into.
Bar stickingOut(const Hardware& dowel, const Point& at, Side towards) {
  Bar bar;
  bar.axis = axisOf(dowel.from);
  bar.start = toVector(at);
  bar.length = dowel.length / 2.0;
  bar.radius = dowel.diameter / 2.0;
  if (!isPositive(towards)) bar.start[static_cast<std::size_t>(bar.axis)] -= bar.length;
  return bar;
}

std::array<Bar, 2> screwBars(const Hardware& screw, const Point& at, const Vector& shift) {
  const auto axis = static_cast<std::size_t>(axisOf(screw.from));
  const bool positive = isPositive(screw.from);
  const Vector face = add(toVector(at), shift);
  Bar head{axisOf(screw.from), face, static_cast<double>(screw.headHeight),
           screw.headDiameter / 2.0, Role::New};
  Bar shaft{axisOf(screw.from), face, static_cast<double>(screw.length - screw.headHeight),
            screw.diameter / 2.0, Role::New};
  if (positive) {
    head.start[axis] -= head.length;
    shaft.start[axis] -= screw.length;
  } else {
    shaft.start[axis] += head.length;
  }
  return {head, shaft};
}

struct Arrow {
  Vector from{};
  Vector to{};
};

struct StepScene {
  Scene scene;
  std::vector<Arrow> arrows;
  Vector tag{};
  bool hasTag = false;
};

class StepArtist {
 public:
  StepArtist(const Furniture& furniture, const Step& step, const Build& before, const Build& after)
      : f_(furniture), step_(step), before_(before), after_(after), artist_(furniture) {}

  StepScene compose() const {
    StepScene result;
    Vector shift{};
    double distance = 0;
    if (step_.hasPanel && !step_.isFirst) {
      distance = drawnDistance(f_, before_.panels, step_.panel, step_.from);
      shift = outwards(step_.from, distance);
    }
    for (const std::size_t panel : before_.panels) {
      result.scene.parts.push_back(artist_.part(panel, before_, Role::Placed, {}));
    }
    if (step_.hasPanel) {
      // Screws of this step are still outside, so their holes are drawn open.
      result.scene.parts.push_back(artist_.part(step_.panel, before_, Role::New, shift));
      const Box box = bounds(f_.panels[step_.panel].body);
      result.tag = add(middleOf(box), shift);
      result.hasTag = true;
      if (!step_.isFirst) result.arrows.push_back(arrowBehind(box, shift));
    }
    for (const std::size_t h : step_.dowels) {
      const Hardware& dowel = f_.hardware[h];
      for (const Point& at : dowel.at) {
        result.scene.bars.push_back(stickingOut(dowel, at, step_.from));
        const Vector base = toVector(at);
        const Vector tip = add(base, outwards(step_.from, dowel.length / 2.0 + 4));
        result.scene.guides.push_back({tip, add(base, outwards(step_.from, distance - 4))});
      }
    }
    for (const std::size_t h : step_.screws) {
      const Hardware& screw = f_.hardware[h];
      const bool throughNew = step_.hasPanel && screw.panels[0] == step_.panel;
      const Vector base = throughNew ? shift : Vector{};
      const double away = screw.length * kScrewDistance;
      const Vector screwShift = add(base, outwards(screw.from, away));
      for (const Point& at : screw.at) {
        for (const Bar& bar : screwBars(screw, at, screwShift)) result.scene.bars.push_back(bar);
        const Vector surface = add(toVector(at), base);
        if (throughNew && screw.from == step_.from) {
          // From the new part to where the screw will hold it.
          const Side inward = opposite(screw.from);
          result.scene.guides.push_back(
              {surface, add(toVector(at), outwards(inward, screw.length))});
        }
        result.scene.guides.push_back({add(surface, outwards(screw.from, away - screw.length - 4)),
                                       add(surface, outwards(screw.from, 4))});
      }
    }
    return result;
  }

 private:
  static Vector middleOf(const Box& box) {
    Vector middle{};
    for (std::size_t i = 0; i < 3; ++i) middle[i] = (box.lo[i] + box.hi[i]) / 2.0;
    return middle;
  }

  Arrow arrowBehind(const Box& box, const Vector& shift) const {
    const auto axis = static_cast<std::size_t>(axisOf(step_.from));
    Vector tip = add(middleOf(box), shift);
    tip[axis] = (isPositive(step_.from) ? box.hi[axis] : box.lo[axis]) + shift[axis];
    const Box all = everything();
    double extent = 0;
    for (std::size_t i = 0; i < 3; ++i) {
      extent = std::max(extent, static_cast<double>(all.hi[i] - all.lo[i]));
    }
    double gap = extent * 0.03;
    for (const std::size_t h : step_.screws) {
      const Hardware& screw = f_.hardware[h];
      if (screw.from != step_.from || screw.panels[0] != step_.panel) continue;
      gap = std::max(gap, screw.length * kScrewDistance + extent * 0.02);
    }
    tip = add(tip, outwards(step_.from, gap));
    return {add(tip, outwards(step_.from, extent * 0.13)), tip};
  }

  Box everything() const {
    Solid all;
    for (const std::size_t panel : after_.panels) all.push_back(bounds(f_.panels[panel].body));
    return bounds(all);
  }

  const Furniture& f_;
  const Step& step_;
  const Build& before_;
  const Build& after_;
  Artist artist_;
};

void drawArrow(const Arrow& arrow, const Camera& camera, const Placement& place, Page& page) {
  const Spot from = place.at(camera.project(arrow.from));
  const Spot to = place.at(camera.project(arrow.to));
  const double length = std::hypot(to.x - from.x, to.y - from.y);
  if (length < 1) return;
  const Spot along{(to.x - from.x) / length, (to.y - from.y) / length};
  const double width = 5;
  const double head = std::min(13.0, length * 0.6);
  const auto at = [&](double forward, double side) {
    return Spot{from.x + along.x * forward - along.y * side,
                from.y + along.y * forward + along.x * side};
  };
  std::vector<Spot> shape{
      at(0, width / 2), at(length - head, width / 2),    at(length - head, width * 1.5),
      at(length, 0),    at(length - head, -width * 1.5), at(length - head, -width / 2),
      at(0, -width / 2)};
  std::vector<Spot> outline = shape;
  outline.push_back(shape.front());
  page.shapes.emplace_back(Stroke{outline, 3, {255, 255, 255}, false});
  page.shapes.emplace_back(Area{std::move(shape), kAccent, false});
}

std::vector<Spot> disc(const Spot& center, double radius) {
  std::vector<Spot> points;
  for (int i = 0; i <= 32; ++i) {
    const double angle = 2 * 3.14159265358979 * i / 32;
    points.push_back({center.x + radius * std::cos(angle), center.y + radius * std::sin(angle)});
  }
  return points;
}

void drawTag(const Spot& center, const std::string& letter, Page& page) {
  const std::vector<Spot> ring = disc(center, 9);
  page.shapes.emplace_back(Area{ring, {255, 255, 255}, false});
  page.shapes.emplace_back(Stroke{ring, 1, kBlack, false});
  page.shapes.emplace_back(Text{{center.x, center.y + 4}, letter, 11, true, Align::Middle, kBlack});
}

void write(Page& page, Spot at, const std::string& text, double size, bool bold = false,
           const Color& color = kBlack, Align align = Align::Left) {
  page.shapes.emplace_back(Text{at, text, size, bold, align, color});
}

void rule(Page& page, Spot from, Spot to, const Color& color = kPale) {
  page.shapes.emplace_back(Stroke{{from, to}, 0.8, color, false});
}

/// Two bent arrows around a bar: turn the whole build over.
void drawTurnSign(const Spot& center, Page& page) {
  constexpr double kRadius = 15;
  for (const double start : {0.35, 0.35 + 3.14159265}) {
    std::vector<Spot> arc;
    for (int i = 0; i <= 14; ++i) {
      const double angle = start + 2.2 * i / 14;
      arc.push_back({center.x + kRadius * std::cos(angle), center.y + kRadius * std::sin(angle)});
    }
    const double end = start + 2.2;
    const Spot tip{center.x + kRadius * std::cos(end + 0.42),
                   center.y + kRadius * std::sin(end + 0.42)};
    const auto corner = [&](double radius) {
      return Spot{center.x + radius * std::cos(end - 0.05),
                  center.y + radius * std::sin(end - 0.05)};
    };
    page.shapes.emplace_back(Stroke{arc, 3, kAccent, false});
    page.shapes.emplace_back(Area{{corner(kRadius - 6), tip, corner(kRadius + 6)}, kAccent, false});
  }
  page.shapes.emplace_back(Area{{{center.x - 6, center.y - 4},
                                 {center.x + 6, center.y - 4},
                                 {center.x + 6, center.y + 4},
                                 {center.x - 6, center.y + 4}},
                                kPale,
                                false});
}

/// A small picture of one dowel or screw, lying on its side.
double drawHardware(const Hardware& piece, const Frame& frame, Page& page) {
  Scene scene;
  Hardware lying = piece;
  lying.from = Side::Left;
  if (piece.kind == HardwareKind::Dowel) {
    scene.bars.push_back(
        {0, {}, static_cast<double>(piece.length), piece.diameter / 2.0, Role::Placed});
  } else {
    for (Bar bar : screwBars(lying, {0, 0, 0}, {})) {
      bar.role = Role::Placed;
      scene.bars.push_back(bar);
    }
  }
  return drawScene(scene, Camera::from(-30, 20, false), frame, {}, page).scale;
}

class ManualWriter {
 public:
  ManualWriter(const Furniture& furniture, const Plan& plan)
      : f_(furniture), plan_(plan), artist_(furniture), kinds_(partKinds(furniture)) {
    for (std::size_t p = 0; p < f_.panels.size(); ++p) complete_.panels.push_back(p);
    for (std::size_t h = 0; h < f_.hardware.size(); ++h) complete_.hardware.push_back(h);
    letters_.resize(f_.panels.size());
    for (const PartKind& kind : kinds_) {
      for (const std::size_t panel : kind.panels) letters_[panel] = kind.letter;
    }
  }

  std::vector<Page> write() {
    cover();
    partsList();
    steps();
    for (std::size_t i = 0; i < pages_.size(); ++i) {
      Page& page = pages_[i];
      if (i == 0) continue;
      const double y = page.height - 26;
      hexkey::write(page, {kMargin, y}, f_.name + ", " + size(), 8, false, kGrey);
      hexkey::write(page, {page.width - kMargin, y},
                    std::to_string(i + 1) + " / " + std::to_string(pages_.size()), 8, false, kGrey,
                    Align::Right);
    }
    return std::move(pages_);
  }

 private:
  std::string size() const {
    Solid all;
    for (const Panel& panel : f_.panels) all.push_back(bounds(panel.body));
    const Box box = bounds(all);
    return millimetres(box.hi[0] - box.lo[0]) + " × " + millimetres(box.hi[1] - box.lo[1]) + " × " +
           millimetres(box.hi[2] - box.lo[2]) + " mm";
  }

  Page& newPage(const std::string& description) {
    pages_.emplace_back();
    pages_.back().description = description;
    return pages_.back();
  }

  void cover() {
    Page& page = newPage("Cover: " + f_.name + ", " + size());
    double y = 92;
    for (const std::string& line : wrapText(f_.name, 34, true, page.width - 2 * kMargin)) {
      hexkey::write(page, {kMargin, y}, line, 34, true);
      y += 38;
    }
    hexkey::write(page, {kMargin, y - 8}, "Assembly manual", 15, false, kGrey);
    y += 14;
    rule(page, {kMargin, y}, {page.width - kMargin, y});
    drawScene(artist_.finished(complete_), Camera::from(33, kViewHeight, false),
              {{kMargin + 20, y + 26}, page.width - 2 * kMargin - 40, 640 - y - 40, 0.2}, {}, page);
    rule(page, {kMargin, 676}, {page.width - kMargin, 676});
    std::size_t pieces = 0;
    bool screws = false;
    for (const Hardware& piece : f_.hardware) {
      pieces += piece.at.size();
      screws |= piece.kind == HardwareKind::Screw;
    }
    const auto count = static_cast<std::size_t>(
        std::count_if(plan_.steps.begin(), plan_.steps.end(),
                      [](const Step& step) { return step.hasPanel || !step.screws.empty(); }));
    const std::array<std::array<std::string, 2>, 4> facts{
        {{size(), "width × depth × height"},
         {std::to_string(f_.panels.size()), "parts"},
         {std::to_string(pieces), "dowels and screws"},
         {std::to_string(count), "steps"}}};
    const std::array<double, 4> columns{0, 215, 300, 440};
    for (std::size_t i = 0; i < facts.size(); ++i) {
      hexkey::write(page, {kMargin + columns[i], 706}, facts[i][0], 15, true);
      hexkey::write(page, {kMargin + columns[i], 721}, facts[i][1], 9, false, kGrey);
    }
    hexkey::write(page, {kMargin, 758},
                  screws ? "You need a screwdriver that fits the screws, and a hammer for dowels "
                           "that sit tight."
                         : "You need a hammer for dowels that sit tight. No screws are used.",
                  10);
    hexkey::write(page, {kMargin, 774},
                  "Lay out all parts and count them before you start. Do not force a part: "
                  "every part slides in freely.",
                  10);
  }

  void partsList() {
    constexpr std::size_t kColumns = 3;
    constexpr double kRow = 150;
    const double width = (595 - 2 * kMargin) / kColumns;
    Page* page = &newPage("Parts and hardware");
    hexkey::write(*page, {kMargin, 62}, "Parts", 20, true);
    double y = 78;
    const auto nextRow = [&](double height, const std::string& title) {
      if (y + height <= 790) return;
      page = &newPage(title);
      hexkey::write(*page, {kMargin, 62}, title, 20, true);
      y = 78;
    };
    for (std::size_t i = 0; i < kinds_.size(); ++i) {
      const std::size_t column = i % kColumns;
      if (column == 0 && i > 0) y += kRow;
      if (column == 0) nextRow(kRow, "Parts, continued");
      const PartKind& kind = kinds_[i];
      const double x = kMargin + static_cast<double>(column) * width;
      const std::size_t example = kind.panels.front();
      Scene scene;
      scene.parts.push_back(artist_.part(example, {}, Role::Placed, {}));
      // Show the side with the most holes in it.
      const auto open = [&](double turn) {
        return visibleMarks(scene, Camera::from(turn, kViewHeight, false));
      };
      const double turn = open(-33) > open(33) + 0.01 ? -33 : 33;
      drawScene(scene, Camera::from(turn, kViewHeight, false),
                {{x + 8, y + 8}, width - 24, 82, 0.05}, {}, *page);
      drawTag({x + 9, y + 108}, kind.letter, *page);
      const std::string count = std::to_string(kind.panels.size()) + " ×";
      hexkey::write(*page, {x + 24, y + 112}, count, 11, true);
      const Box box = bounds(f_.panels[example].body);
      std::array<Unit, 3> sides{box.hi[0] - box.lo[0], box.hi[1] - box.lo[1],
                                box.hi[2] - box.lo[2]};
      std::sort(sides.begin(), sides.end(), std::greater<>());
      hexkey::write(*page, {x + 32 + textWidth(count, 11, true), y + 112},
                    millimetres(sides[0]) + " × " + millimetres(sides[1]) + " × " +
                        millimetres(sides[2]) + " mm",
                    9, false, kGrey);
      std::string names;
      for (const std::size_t panel : kind.panels) {
        names += (names.empty() ? "" : ", ") + f_.panels[panel].name;
      }
      std::vector<std::string> lines = wrapText(names, 9, false, width - 12);
      if (lines.size() > 2) {
        lines.resize(2);
        const std::string others = " and others";
        while (textWidth(lines[1] + others, 9, false) > width - 12) {
          const std::size_t space = lines[1].find_last_of(' ');
          if (space == std::string::npos) break;
          lines[1].resize(space);
        }
        lines[1] += others;
      }
      for (std::size_t k = 0; k < lines.size(); ++k) {
        hexkey::write(*page, {x, y + 129 + 11 * static_cast<double>(k)}, lines[k], 9);
      }
    }
    y += kRow + 14;

    std::vector<std::size_t> all(f_.hardware.size());
    for (std::size_t h = 0; h < all.size(); ++h) all[h] = h;
    const std::vector<HardwareCount> counts = countHardware(f_, all);
    if (counts.empty()) return;
    nextRow(100, "Hardware");
    if (y > 78) {
      rule(*page, {kMargin, y}, {595 - kMargin, y});
      y += 26;
      hexkey::write(*page, {kMargin, y}, "Hardware", 20, true);
      y += 12;
    }
    for (std::size_t i = 0; i < counts.size(); ++i) {
      const std::size_t column = i % kColumns;
      if (column == 0 && i > 0) y += 62;
      if (column == 0) nextRow(62, "Hardware, continued");
      const double x = kMargin + static_cast<double>(column) * width;
      drawHardware(*counts[i].example, {{x, y + 8}, 74, 34, 0.15}, *page);
      hexkey::write(*page, {x + 82, y + 24}, std::to_string(counts[i].count) + " ×", 14, true);
      hexkey::write(*page, {x + 82, y + 38}, counts[i].name, 9);
    }
  }

  void steps() {
    constexpr double kTop = 40;
    constexpr double kHeight = 376;
    Build before;
    int number = 0;
    double turn = 33;
    for (std::size_t i = 0; i < plan_.steps.size(); ++i) {
      const Step& step = plan_.steps[i];
      Build after = before;
      if (step.hasPanel) after.panels.push_back(step.panel);
      after.hardware.insert(after.hardware.end(), step.dowels.begin(), step.dowels.end());
      after.hardware.insert(after.hardware.end(), step.screws.begin(), step.screws.end());
      const std::vector<std::string> words = describeStep(f_, step);
      const std::string label = "Step " + std::to_string(++number);
      const bool top = i % 2 == 0;
      Page& page = top ? newPage(label) : pages_.back();
      page.description += (top ? ": " : ". " + label + ": ");
      for (const std::string& word : words) page.description += word + " ";
      const double y = top ? kTop : kTop + kHeight;
      if (!top) rule(page, {kMargin, y}, {page.width - kMargin, y});
      drawStep(step, before, after, number, words, y, turn, page);
      before = std::move(after);
    }
  }

  /// Prefer to stay with the last view, then to look from the front.
  double chooseView(const StepScene& composed, const Step& step, const Build& before,
                    double last) const {
    // Judge the part at its place, where it is easily hidden, together with the hardware.
    Scene inPlace;
    for (const std::size_t panel : before.panels) {
      inPlace.parts.push_back({f_.panels[panel].body, Role::Placed, {}, {}});
    }
    if (step.hasPanel) {
      inPlace.parts.push_back({f_.panels[step.panel].body, Role::New, {}, {}});
    }
    double best = -1;
    double result = last;
    for (const double turn : {33.0, -33.0, 147.0, -147.0}) {
      const Camera camera = Camera::from(turn, kViewHeight, step.upsideDown);
      double score = visibleShare(composed.scene, camera) + visibleShare(inPlace, camera);
      double facing = 0;
      for (const std::size_t h : step.screws) {
        if (dot(outwards(f_.hardware[h].from, 1), camera.toward) > 0) facing += 1;
      }
      if (!step.screws.empty()) score += facing / static_cast<double>(step.screws.size());
      if (!step.dowels.empty() && dot(outwards(step.from, 1), camera.toward) > 0) score += 0.4;
      if (std::abs(turn) < 90) score += 0.35;
      if (turn == last) score += 0.15;
      if (score > best + 1e-9) {
        best = score;
        result = turn;
      }
    }
    return result;
  }

  void drawStep(const Step& step, const Build& before, const Build& after, int number,
                const std::vector<std::string>& words, double y, double& turn, Page& page) const {
    hexkey::write(page, {kMargin, y + 44}, std::to_string(number), 38, true);
    double textY = y + 30;
    const double textX = kMargin + 58;
    if (step.turn) {
      drawTurnSign({page.width - kMargin - 24, y + 36}, page);
    }
    for (const std::string& word : words) {
      for (const std::string& line : wrapText(word, 10.5, false, 380)) {
        hexkey::write(page, {textX, textY}, line, 10.5);
        textY += 14;
      }
    }
    // The hardware for this step, ready to be counted out.
    std::vector<std::size_t> groups = step.dowels;
    groups.insert(groups.end(), step.screws.begin(), step.screws.end());
    double boxY = std::max(y + 66, textY + 4);
    const std::vector<HardwareCount> counts = countHardware(f_, groups);
    const double frameX = counts.empty() ? kMargin : kMargin + 104;
    for (const HardwareCount& count : counts) {
      page.shapes.emplace_back(Stroke{{{kMargin, boxY},
                                       {kMargin + 92, boxY},
                                       {kMargin + 92, boxY + 58},
                                       {kMargin, boxY + 58},
                                       {kMargin, boxY}},
                                      0.8,
                                      kGrey,
                                      false});
      hexkey::write(page, {kMargin + 8, boxY + 18}, std::to_string(count.count) + " ×", 13, true);
      drawHardware(*count.example, {{kMargin + 34, boxY + 8}, 50, 28, 0.12}, page);
      hexkey::write(page, {kMargin + 8, boxY + 50}, count.name, 8, false, kGrey);
      boxY += 66;
    }

    const StepScene composed = StepArtist(f_, step, before, after).compose();
    turn = chooseView(composed, step, before, turn);
    const Camera camera = Camera::from(turn, kViewHeight, step.upsideDown);
    std::vector<Vector> extra;
    for (const Arrow& arrow : composed.arrows) {
      extra.push_back(arrow.from);
      extra.push_back(arrow.to);
    }
    const double top = std::max(y + 56, textY + 2);
    const Placement place =
        drawScene(composed.scene, camera,
                  {{frameX, top}, page.width - kMargin - frameX, y + 364 - top, 0.12}, extra, page);
    for (const Arrow& arrow : composed.arrows) drawArrow(arrow, camera, place, page);
    if (composed.hasTag) {
      const Frame frame{{frameX, top}, page.width - kMargin - frameX, y + 364 - top};
      placeTag(step, composed, camera, place, frame, page);
    }
    if (std::abs(turn) > 90) {
      hexkey::write(page, {page.width - kMargin, y + 360}, "Seen from behind", 9, true, kAccent,
                    Align::Right);
    }
  }

  /// In the middle of the part, or beside it when the part is drawn too small to carry the tag.
  void placeTag(const Step& step, const StepScene& composed, const Camera& camera,
                const Placement& place, const Frame& frame, Page& page) const {
    const Spot middle = place.at(camera.project(composed.tag));
    const Box box = bounds(f_.panels[step.panel].body);
    double halfWidth = 0;
    double halfHeight = 0;
    for (std::size_t i = 0; i < 3; ++i) {
      Vector half{};
      half[i] = (box.hi[i] - box.lo[i]) / 2.0 * place.scale;
      const Spot reach = camera.project(half);
      halfWidth += std::abs(reach.x);
      halfHeight += std::abs(reach.y);
    }
    // How far a point stays away from the arrows.
    const auto clearance = [&](const Spot& spot) {
      double nearest = 1000;
      for (const Arrow& arrow : composed.arrows) {
        const Spot from = place.at(camera.project(arrow.from));
        const Spot to = place.at(camera.project(arrow.to));
        for (int i = 0; i <= 20; ++i) {
          const double t = i / 20.0;
          nearest = std::min(nearest, std::hypot(from.x + (to.x - from.x) * t - spot.x,
                                                 from.y + (to.y - from.y) * t - spot.y));
        }
      }
      return nearest;
    };
    if (std::min(halfWidth, halfHeight) >= 20) {
      // An arrow that comes towards the reader can end on the middle of the part.
      std::vector<Vector> places{composed.tag};
      for (std::size_t i = 0; i < 3; ++i) {
        for (const double share : {-0.25, 0.25}) {
          places.push_back(composed.tag);
          places.back()[i] += (box.hi[i] - box.lo[i]) * share;
        }
      }
      const auto free = std::find_if(places.begin(), places.end(), [&](const Vector& point) {
        return clearance(place.at(camera.project(point))) >= 20;
      });
      if (free != places.end()) {
        drawTag(place.at(camera.project(*free)), letters_[step.panel], page);
        return;
      }
    }
    Spot best{};
    double bestScore = -1;
    for (const double down : {14.0, 44.0, -44.0, 80.0, -80.0}) {
      for (const double direction : {1.0, -1.0}) {
        const Spot beside{middle.x + direction * (halfWidth + 22), middle.y + down};
        if (beside.x < frame.corner.x + 10 || beside.x > frame.corner.x + frame.width - 10 ||
            beside.y < frame.corner.y + 10 || beside.y > frame.corner.y + frame.height - 10) {
          continue;
        }
        double score = std::min(clearance(beside), 22.0);
        for (int i = 0; i < 20; ++i) {
          const double t = i / 20.0;
          const Spot onLine{middle.x + (beside.x - middle.x) * t,
                            middle.y + (beside.y - middle.y) * t};
          score = std::min(score, clearance(onLine) * 2);
        }
        if (score > bestScore + 0.01) {
          best = beside;
          bestScore = score;
        }
      }
    }
    if (bestScore < 0) best = middle;
    page.shapes.emplace_back(Stroke{{best, middle}, 0.8, kBlack, false});
    drawTag(best, letters_[step.panel], page);
  }

  const Furniture& f_;
  const Plan& plan_;
  Artist artist_;
  std::vector<PartKind> kinds_;
  std::vector<std::string> letters_;
  Build complete_;
  std::vector<Page> pages_;
};

std::string fromSide(Side side) {
  switch (side) {
    case Side::Below:
      return "from below";
    case Side::Above:
      return "from above";
    default:
      return "from the " + std::string(nameOf(side));
  }
}

}  // namespace

std::vector<std::string> describeStep(const Furniture& furniture, const Step& step) {
  std::vector<std::string> words;
  if (step.turn) {
    words.emplace_back(step.upsideDown ? "Turn the build upside down, front to back."
                                       : "Turn the build back onto its feet.");
  }
  for (const HardwareCount& count : countHardware(furniture, step.dowels)) {
    words.push_back("Push in " + counted(count.count, count.name) + ".");
  }
  if (step.hasPanel) {
    std::string letter;
    for (const PartKind& kind : partKinds(furniture)) {
      if (std::find(kind.panels.begin(), kind.panels.end(), step.panel) != kind.panels.end()) {
        letter = kind.letter;
      }
    }
    const std::string name = letter + " (" + furniture.panels[step.panel].name + ")";
    words.push_back(step.isFirst
                        ? "Start with " + name + "."
                        : "Add " + name + " " + fromSide(asSeen(step.from, step.upsideDown)) + ".");
  }
  std::map<Side, std::vector<std::size_t>> bySide;
  for (const std::size_t h : step.screws) {
    bySide[asSeen(furniture.hardware[h].from, step.upsideDown)].push_back(h);
  }
  for (const auto& [side, groups] : bySide) {
    for (const HardwareCount& count : countHardware(furniture, groups)) {
      words.push_back("Drive in " + counted(count.count, count.name) + " " + fromSide(side) + ".");
    }
  }
  if (step.isLoose) words.emplace_back("Nothing holds this part yet. Keep a hand on it.");
  return words;
}

std::vector<PartKind> partKinds(const Furniture& furniture) {
  std::vector<PartKind> kinds;
  for (std::size_t p = 0; p < furniture.panels.size(); ++p) {
    const auto same = std::find_if(kinds.begin(), kinds.end(), [&](const PartKind& kind) {
      return sameShape(furniture.panels[kind.panels.front()].solid, furniture.panels[p].solid);
    });
    if (same != kinds.end()) {
      same->panels.push_back(p);
    } else {
      kinds.push_back({letterFor(kinds.size()), {p}});
    }
  }
  return kinds;
}

Unit drawnDistance(const Furniture& furniture, const std::vector<std::size_t>& placed,
                   std::size_t panel, Side from) {
  const auto axis = static_cast<std::size_t>(axisOf(from));
  const Solid& moving = furniture.panels[panel].body;
  Unit clear = 0;
  Unit extent = 0;
  for (const std::size_t other : placed) {
    const Solid& solid = furniture.panels[other].body;
    const Box all = bounds(solid);
    for (std::size_t i = 0; i < 3; ++i) extent = std::max(extent, all.hi[i] - all.lo[i]);
    for (const Box& a : moving) {
      for (const Box& b : solid) {
        bool faces = true;
        for (std::size_t i = 0; i < 3; ++i) {
          if (i != axis && (a.hi[i] < b.lo[i] || b.hi[i] < a.lo[i])) faces = false;
        }
        if (!faces) continue;
        clear =
            std::max(clear, isPositive(from) ? b.hi[axis] - a.lo[axis] : a.hi[axis] - b.lo[axis]);
      }
    }
  }
  // Far enough to see the gap, but a long part is drawn while it is still sliding in.
  return std::min(clear + 900, std::max(1500, extent * 45 / 100));
}

std::vector<Page> drawManual(const Furniture& furniture, const Plan& plan) {
  return ManualWriter(furniture, plan).write();
}

}  // namespace hexkey
