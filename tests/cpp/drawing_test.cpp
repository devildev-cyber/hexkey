#include <algorithm>
#include <cmath>
#include <limits>

#include "drawing/manual.hpp"
#include "drawing/scene.hpp"
#include "tests/cpp/support.hpp"
#include "tests/cpp/test.hpp"

using namespace hexkey;

namespace {

const std::string kSource = HEXKEY_SOURCE;
constexpr double kNever = std::numeric_limits<double>::max();

/// How far one has to go from the point towards the viewer to enter the box, or kNever.
/// A way of less than "shortest" through the box does not count.
double entry(const Vector& point, const Vector& toward, const Box& box, double shortest = 1.5) {
  double from = 0;
  double to = kNever;
  for (std::size_t i = 0; i < 3; ++i) {
    const double a = (box.lo[i] - point[i]) / toward[i];
    const double b = (box.hi[i] - point[i]) / toward[i];
    from = std::max(from, std::min(a, b));
    to = std::min(to, std::max(a, b));
  }
  return to - from > shortest ? from : kNever;
}

Vector between(const Line& line, double t) {
  Vector point{};
  for (std::size_t i = 0; i < 3; ++i) point[i] = line.a[i] + (line.b[i] - line.a[i]) * t;
  return point;
}

struct RandomScene {
  Scene scene;
  std::vector<Box> boxes;
  std::vector<Role> roles;
};

RandomScene randomScene(std::mt19937_64& random, int count) {
  const auto pick = [&](int from, int to) {
    return static_cast<Unit>(random() % static_cast<std::uint64_t>(to - from + 1)) + from;
  };
  RandomScene result;
  while (static_cast<int>(result.boxes.size()) < count) {
    Box box;
    for (std::size_t i = 0; i < 3; ++i) {
      box.lo[i] = pick(0, 18) * 50;
      box.hi[i] = box.lo[i] + pick(1, 12) * 50;
    }
    if (std::any_of(result.boxes.begin(), result.boxes.end(),
                    [&](const Box& other) { return overlap(box, other); })) {
      continue;
    }
    result.boxes.push_back(box);
    result.roles.push_back(pick(0, 1) == 0 ? Role::Placed : Role::New);
    result.scene.parts.push_back({{box}, result.roles.back(), {}, {}});
  }
  return result;
}

bool isInside(const std::vector<Spot>& polygon, const Spot& p) {
  bool inside = false;
  for (std::size_t i = 0, j = polygon.size() - 1; i < polygon.size(); j = i++) {
    const Spot& a = polygon[i];
    const Spot& b = polygon[j];
    if ((a.y > p.y) != (b.y > p.y) && p.x < (b.x - a.x) * (p.y - a.y) / (b.y - a.y) + a.x) {
      inside = !inside;
    }
  }
  return inside;
}

Furniture sample(const std::string& name, const std::vector<Setting>& settings) {
  return loadDesign(support::readFile(kSource + "/samples/" + name + ".json"), settings);
}

struct TextBox {
  double left, top, right, bottom;
  std::string text;
};

void checkLayout(const Page& page) {
  std::vector<TextBox> texts;
  const auto onPage = [&](const Spot& spot) {
    return spot.x >= 20 && spot.y >= 10 && spot.x <= page.width - 20 && spot.y <= page.height - 10;
  };
  for (const Shape& shape : page.shapes) {
    if (const auto* area = std::get_if<Area>(&shape)) {
      CHECK(std::all_of(area->points.begin(), area->points.end(), onPage));
    } else if (const auto* stroke = std::get_if<Stroke>(&shape)) {
      CHECK(std::all_of(stroke->points.begin(), stroke->points.end(), onPage));
    } else {
      const Text& text = std::get<Text>(shape);
      const double width = textWidth(text.text, text.size, text.bold);
      const double left = text.at.x - width * static_cast<double>(text.align) / 2;
      const TextBox box{left, text.at.y - text.size * 0.7, left + width, text.at.y, text.text};
      CHECK(onPage({box.left, box.top}) && onPage({box.right, box.bottom}));
      if (box.left < 41 || box.right > page.width - 41) {
        throw test::Failure{page.description + "\n  \"" + box.text + "\" is in the margin"};
      }
      for (const TextBox& other : texts) {
        const bool apart = box.right + 3 <= other.left || other.right + 3 <= box.left ||
                           box.bottom <= other.top || other.bottom <= box.top;
        if (!apart) {
          throw test::Failure{page.description + "\n  \"" + box.text + "\" covers \"" + other.text +
                              "\""};
        }
      }
      texts.push_back(box);
      if (text.align != Align::Middle) continue;
      for (const Shape& other : page.shapes) {
        const auto* arrow = std::get_if<Area>(&other);
        if (arrow == nullptr || arrow->points.size() != 7 || arrow->seal) continue;
        for (const Spot& corner : arrow->points) {
          if (std::hypot(corner.x - text.at.x, corner.y - text.at.y + 4) < 9) {
            throw test::Failure{page.description + "\n  the arrow touches tag " + text.text};
          }
        }
      }
    }
  }
}

}  // namespace

TEST("the camera looks along three perpendicular directions") {
  for (const double turn : {33.0, -33.0, 147.0, -147.0}) {
    for (const bool upsideDown : {false, true}) {
      const Camera camera = Camera::from(turn, 27, upsideDown);
      CHECK(std::abs(dot(camera.right, camera.up)) < 1e-9);
      CHECK(std::abs(dot(camera.right, camera.toward)) < 1e-9);
      CHECK(std::abs(dot(camera.up, camera.toward)) < 1e-9);
      CHECK(std::abs(dot(camera.up, camera.up) - 1) < 1e-9);
      // What is above in the furniture is above in the picture, unless it stands upside down.
      CHECK((camera.project({0, 0, 1}).y < 0) != upsideDown);
      // Turning over keeps left and right.
      const Camera upright = Camera::from(turn, 27, false);
      CHECK((camera.project({1, 0, 0}).x > 0) == (upright.project({1, 0, 0}).x > 0));
    }
  }
}

TEST("hidden lines agree with looking along single rays") {
  std::mt19937_64 random(support::seed());
  int hiddenPoints = 0;
  int visiblePoints = 0;
  for (int round = 0; round < 60; ++round) {
    const RandomScene random_ = randomScene(random, 7);
    const Camera camera = Camera::from(round % 2 == 0 ? 33 : -147, 27, round % 3 == 0);
    for (const Box& box : random_.boxes) {
      for (const Segment& edge : outline({box})) {
        Line line;
        for (std::size_t i = 0; i < 3; ++i) {
          line.a[i] = edge.a[i];
          line.b[i] = edge.b[i];
        }
        const auto visible = visibleParts(line, random_.scene, camera);
        for (double t = 0.03; t < 1; t += 0.0437) {
          const bool shown = std::any_of(visible.begin(), visible.end(),
                                         [&](const auto& v) { return v[0] <= t && t <= v[1]; });
          const Vector point = between(line, t);
          const bool covered = std::any_of(
              random_.boxes.begin(), random_.boxes.end(),
              [&](const Box& other) { return entry(point, camera.toward, other) != kNever; });
          // Close to where a line disappears, the two may differ by a hair.
          const bool nearEnd = std::any_of(visible.begin(), visible.end(), [&](const auto& v) {
            return std::abs(v[0] - t) < 0.02 || std::abs(v[1] - t) < 0.02;
          });
          // So may they where the way only cuts off a corner of a box.
          const bool grazing =
              !covered &&
              std::any_of(random_.boxes.begin(), random_.boxes.end(), [&](const Box& other) {
                return entry(point, camera.toward, other, 1e-9) != kNever;
              });
          if (nearEnd || grazing) continue;
          CHECK_EQUAL(shown, !covered);
          ++(covered ? hiddenPoints : visiblePoints);
        }
      }
    }
  }
  CHECK(hiddenPoints > 1000);
  CHECK(visiblePoints > 1000);
}

TEST("areas are painted so that the nearest part ends up on top") {
  std::mt19937_64 random(support::seed());
  int compared = 0;
  for (int round = 0; round < 80; ++round) {
    const RandomScene random_ = randomScene(random, 9);
    const Camera camera = Camera::from(round % 2 == 0 ? -33 : 147, 27, round % 3 == 0);
    Page page;
    const Placement place = drawScene(random_.scene, camera, {{0, 0}, 500, 500, 10}, {}, page);
    for (int i = 0; i < 60; ++i) {
      const Spot spot{static_cast<double>(random() % 5000) / 10,
                      static_cast<double>(random() % 5000) / 10};
      // A point far behind everything that is drawn at this spot.
      const double x = (spot.x - place.origin.x) / place.scale;
      const double y = -(spot.y - place.origin.y) / place.scale;
      Vector start{};
      for (std::size_t k = 0; k < 3; ++k) {
        start[k] = camera.right[k] * x + camera.up[k] * y - camera.toward[k] * 1e5;
      }
      double nearest = -1;
      Role expected = Role::Placed;
      bool grazing = false;
      for (std::size_t b = 0; b < random_.boxes.size(); ++b) {
        const double depth = entry(start, camera.toward, random_.boxes[b]);
        Box larger = random_.boxes[b];
        for (std::size_t k = 0; k < 3; ++k) {
          larger.lo[k] -= 8;
          larger.hi[k] += 8;
        }
        grazing |= depth == kNever && entry(start, camera.toward, larger) != kNever;
        if (depth == kNever || depth < nearest) continue;
        nearest = depth;
        expected = random_.roles[b];
      }
      if (nearest < 0 || grazing) continue;
      const Area* top = nullptr;
      for (const Shape& shape : page.shapes) {
        const auto* area = std::get_if<Area>(&shape);
        if (area != nullptr && isInside(area->points, spot)) top = area;
      }
      CHECK(top != nullptr);
      const bool isNew = top->fill.blue - top->fill.red > 20;
      CHECK_EQUAL(isNew, expected == Role::New);
      ++compared;
    }
  }
  CHECK(compared > 500);
}

TEST("manuals of all samples stay on the page and no text covers another") {
  for (const char* name : {"bench", "bookcase", "cube-shelf", "storage-box"}) {
    std::vector<std::vector<Setting>> all{{}};
    for (const Parameter& parameter : sample(name, {}).parameters) {
      all.push_back({{parameter.id, parameter.min}});
      all.push_back({{parameter.id, parameter.max}});
    }
    for (const std::vector<Setting>& settings : all) {
      const Furniture furniture = sample(name, settings);
      const Plan plan = planAssembly(furniture, {});
      const std::vector<Page> pages = drawManual(furniture, plan);
      CHECK_EQUAL(pages.size(), 2 + (plan.steps.size() + 1) / 2);
      for (const Page& page : pages) checkLayout(page);
    }
  }
}

TEST("random furniture can be drawn") {
  std::mt19937_64 random(support::seed());
  for (int i = 0; i < 60; ++i) {
    const Furniture furniture = loadDesign(support::randomDesign(random, 6, 4), {});
    const Plan plan = planAssembly(furniture, {});
    if (plan.outcome != Outcome::Found) continue;
    for (const Page& page : drawManual(furniture, plan)) {
      checkLayout(page);
      CHECK(!toSvg(page).empty());
    }
  }
}

TEST("every part and every piece of hardware appears in the steps once") {
  const Furniture furniture = sample("bookcase", {});
  const Plan plan = planAssembly(furniture, {});
  std::string words;
  for (const Step& step : plan.steps) {
    for (const std::string& line : describeStep(furniture, step)) words += line + "\n";
  }
  for (const Panel& panel : furniture.panels) {
    const std::string name = "(" + panel.name + ")";
    CHECK(words.find(name) != std::string::npos);
    CHECK_EQUAL(words.find(name), words.rfind(name));
  }
  CHECK(words.find("Push in 10 × Dowel 8 × 30 mm.") != std::string::npos);
}

TEST("steps are described from where the reader stands") {
  const Furniture furniture = sample("storage-box", {});
  const Plan plan = planAssembly(furniture, {});
  const auto foot = std::find_if(plan.steps.begin(), plan.steps.end(),
                                 [](const Step& step) { return step.upsideDown; });
  CHECK(foot != plan.steps.end());
  const std::vector<std::string> words = describeStep(furniture, *foot);
  CHECK_EQUAL(words.front(), "Turn the build upside down, front to back.");
  CHECK(words[1].ends_with("from above."));
  CHECK_EQUAL(describeStep(furniture, plan.steps.back()).front(),
              "Turn the build back onto its feet.");
}

TEST("equal parts share a letter, mirrored parts do not") {
  const std::vector<PartKind> kinds = partKinds(sample("bookcase", {}));
  CHECK_EQUAL(kinds.size(), 6U);
  CHECK_EQUAL(kinds[3].panels.size(), 4U);
  CHECK_EQUAL(kinds[0].panels.size(), 1U);
}

TEST("long and unusual names do not break a page") {
  std::string text = support::readFile(kSource + "/samples/bench.json");
  const auto replace = [&](const std::string& from, const std::string& to) {
    text.replace(text.find(from), from.size(), to);
  };
  replace("\"Hallway bench\"",
          "\"Bänk <för> hallen & \\\"trappan\\\" (med hylla) som alla i familjen tycker om\"");
  replace("\"Shoe shelf\"", "\"Schuhablagebodenverstärkungsplattenhalterungsabdeckung\"");
  const Furniture furniture = loadDesign(text, {});
  const std::vector<Page> pages = drawManual(furniture, planAssembly(furniture, {}));
  for (const Page& page : pages) checkLayout(page);
  const std::string svg = toSvg(pages.front());
  CHECK(svg.find("<för>") == std::string::npos);
  CHECK(svg.find("&lt;för&gt;") != std::string::npos);
}

TEST("many equal parts fit into the parts list") {
  std::string panels = R"({"id":"side","name":"Side","at":[0,0,0],"size":[180,3000,12000]})";
  for (int i = 0; i < 24; ++i) {
    panels += R"(,{"id":"shelf-)" + std::to_string(i) + R"(","name":"Adjustable shelf )" +
              std::to_string(i) + R"(","at":[180,0,)" + std::to_string(i * 480) +
              R"(],"size":[11955,3005,180]})";
  }
  const Furniture furniture =
      loadDesign(R"({"format":"hexkey-design/1","name":"Rack","description":"","units":"0.1 mm",)"
                 R"("parameters":[],"sizes":[],"hardware":[],"panels":[)" +
                     panels + "]}",
                 {});
  Limits limits;
  limits.states = 1000;
  const std::vector<Page> pages = drawManual(furniture, planAssembly(furniture, limits));
  for (const Page& page : pages) checkLayout(page);
  const std::string svg = toSvg(pages[1]);
  CHECK(svg.find("24 ×") != std::string::npos);
  CHECK(svg.find("and others") != std::string::npos);
}

TEST("texts are wrapped to the width and whole characters are cut") {
  for (const std::string& line : wrapText("one two three four five six", 10, false, 50)) {
    CHECK(textWidth(line, 10, false) <= 50);
  }
  const auto cut = wrapText("ööööööööööööööööööööö", 10, false, 60);
  CHECK_EQUAL(cut.size(), 1U);
  CHECK(cut[0].ends_with("ö..."));
  CHECK(wrapText("", 10, false, 50).empty());
}
