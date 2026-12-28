#include <algorithm>

#include "geometry/box.hpp"
#include "geometry/expression.hpp"
#include "geometry/json.hpp"
#include "tests/cpp/support.hpp"
#include "tests/cpp/test.hpp"

using namespace hexkey;

namespace {

const Box kCube{{0, 0, 0}, {10, 10, 10}};

std::string evaluationError(const std::string& formula, const Values& values = {}) {
  try {
    evaluate(formula, values);
    return {};
  } catch (const ExpressionError& error) {
    return error.message;
  }
}

std::string jsonError(const std::string& text) {
  try {
    parseJson(text);
    return {};
  } catch (const JsonError& error) {
    return std::to_string(error.line) + ": " + error.message;
  }
}

}  // namespace

TEST("boxes that touch do not overlap") {
  const Box beside{{10, 0, 0}, {20, 10, 10}};
  CHECK(!overlap(kCube, beside));
  CHECK(touch({kCube}, {beside}));
  CHECK(overlap(kCube, {{9, 0, 0}, {20, 10, 10}}));
}

TEST("a shared edge or corner is not contact") {
  CHECK(!touch({kCube}, {{{10, 10, 0}, {20, 20, 10}}}));
  CHECK(!touch({kCube}, {{{10, 10, 10}, {20, 20, 20}}}));
}

TEST("sliding along a surface is not a collision, one unit deeper is") {
  const Solid wall{{{10, -50, 0}, {20, 50, 10}}};
  CHECK(!blocks(wall, {kCube}, Side::Front));
  CHECK(blocks(wall, {{{1, 0, 0}, {11, 10, 10}}}, Side::Front));
}

TEST("cutting keeps the volume right and leaves no overlaps") {
  std::mt19937_64 random(support::seed());
  for (int round = 0; round < 200; ++round) {
    Solid solid{{{0, 0, 0}, {30, 30, 30}}};
    std::vector<Box> tools;
    for (int i = 0; i < 4; ++i) {
      Box tool;
      for (std::size_t a = 0; a < 3; ++a) {
        tool.lo[a] = static_cast<Unit>(random() % 30);
        tool.hi[a] = tool.lo[a] + 1 + static_cast<Unit>(random() % 15);
      }
      tools.push_back(tool);
      solid = subtract(solid, tool);
    }
    std::int64_t expected = 0;
    for (Unit x = 0; x < 30; ++x) {
      for (Unit y = 0; y < 30; ++y) {
        for (Unit z = 0; z < 30; ++z) {
          const Box cell{{x, y, z}, {x + 1, y + 1, z + 1}};
          expected += std::none_of(tools.begin(), tools.end(),
                                   [&](const Box& tool) { return overlap(tool, cell); });
        }
      }
    }
    CHECK_EQUAL(volume(solid), expected);
    const Solid simple = simplify(solid);
    CHECK_EQUAL(volume(simple), expected);
    CHECK(simple.size() <= solid.size());
    for (std::size_t i = 0; i < simple.size(); ++i) {
      for (std::size_t j = i + 1; j < simple.size(); ++j) CHECK(!overlap(simple[i], simple[j]));
    }
  }
}

TEST("the outline of a box is twelve edges, however it is cut into boxes") {
  CHECK_EQUAL(outline({kCube}).size(), 12U);
  const Solid halves{{{0, 0, 0}, {4, 10, 10}}, {{4, 0, 0}, {10, 10, 10}}};
  CHECK_EQUAL(outline(halves).size(), 12U);
}

TEST("a notch adds nine edges and splits none that stay straight") {
  // One corner removed: three edges get shorter, nine new ones appear.
  CHECK_EQUAL(outline(subtract({kCube}, {{5, 5, 5}, {10, 10, 10}})).size(), 21U);
}

TEST("the same shape is recognised after a move but not after mirroring") {
  const Solid part = subtract({kCube}, {{0, 0, 0}, {3, 3, 10}});
  const Solid mirrored = subtract({kCube}, {{7, 0, 0}, {10, 3, 10}});
  CHECK(sameShape(part, moved(part, {100, -7, 3})));
  CHECK(!sameShape(part, mirrored));
}

TEST("formulas follow the usual rules and never round") {
  const Values values{{"width", 8000}, {"side", 180}};
  CHECK_EQUAL(evaluate("width - 2 * side", values), 7640);
  CHECK_EQUAL(evaluate("(width - side) / 2 / 5", values), 782);
  CHECK_EQUAL(evaluate("-side + -(3 - 5)", values), -178);
  CHECK_EQUAL(evaluationError("width / 3", values),
              "\"width / 3\": 8000 / 3 is not a whole number");
  CHECK(evaluationError("depth", values).find("not a known size") != std::string::npos);
  CHECK(evaluationError("1 / (side - side)", values).find("zero") != std::string::npos);
  for (const char* bad :
       {"", "1 +", "(1", "1)", "2 2", "a.b", "99999999999999999999", "999999999 * 999999999"}) {
    CHECK(!evaluationError(bad).empty());
  }
  CHECK(!evaluationError(std::string(5000, '(')).empty());
}

TEST("JSON is read strictly and errors name the line") {
  CHECK_EQUAL(jsonError("{\"a\": 1,\n \"a\": 2}"), "2: \"a\" appears twice in the same object");
  CHECK(jsonError("[1.5]").find("whole") != std::string::npos);
  CHECK(jsonError("[1]\n\nx").starts_with("3: "));
  for (const char* bad : {"", "[1,]", "{\"a\":}", "[01]", "\"\\q\"", "\"\n\"", "\"\\ud800\"",
                          "\"\\u12\"", "tru", "[1 2]", "{1:2}", "-", "99999999999999999999"}) {
    CHECK(!jsonError(bad).empty());
  }
  CHECK(!jsonError(std::string(5000, '[')).empty());
}

TEST("JSON survives writing and reading") {
  const std::string text = R"({"a":[1,-2,true,null],"b":"quote \" and \u0007","c":{}})";
  CHECK_EQUAL(writeJson(parseJson(text)), text);
  CHECK_EQUAL(*parseJson("\"\\u00e9\\ud83d\\ude00\"").string(), "\xC3\xA9\xF0\x9F\x98\x80");
}
