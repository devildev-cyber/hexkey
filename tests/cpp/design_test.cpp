#include "geometry/design.hpp"

#include "tests/cpp/support.hpp"
#include "tests/cpp/test.hpp"

using namespace hexkey;
using support::problemsOf;

namespace {

const std::string kSource = HEXKEY_SOURCE;

std::string design(const std::string& panels, const std::string& rest = "") {
  return "{\"format\":\"hexkey-design/1\",\"name\":\"Test\",\"units\":\"0.1 mm\"," + rest +
         "\"panels\":[" + panels + "]}";
}

// Two boards side by side. The second one stands on the right of the first.
const std::string kLeft = R"({"id":"left","name":"L","at":[0,0,0],"size":[200,1000,1000]})";
const std::string kRight = R"({"id":"right","name":"R","at":[200,0,0],"size":[1000,1000,200]})";

std::string dowel(const std::string& at, const std::string& along = "x",
                  const std::string& length = "200") {
  return R"("hardware":[{"id":"d","type":"dowel","name":"D","joins":["left","right"],"along":")" +
         along + R"(","diameter":80,"length":)" + length + R"(,"at":[)" + at + "]}],";
}

std::string screw(const std::string& at, const std::string& from = "left",
                  const std::string& length = "500") {
  return R"("hardware":[{"id":"s","type":"screw","name":"S","through":"left","into":"right","from":")" +
         from + R"(","diameter":60,"head_diameter":100,"head_height":40,"length":)" + length +
         R"(,"at":[)" + at + "]}],";
}

void refuses(const std::string& text, const std::string& where, const std::string& message) {
  const std::string problems = problemsOf(text);
  if (problems.find("|" + where + "|") == std::string::npos ||
      problems.find(message) == std::string::npos) {
    throw test::Failure{"expected a problem at " + where + " with \"" + message + "\", got:\n" +
                        problems};
  }
}

}  // namespace

TEST("every sample can be read") {
  for (const char* name : {"bench", "bookcase", "cube-shelf", "dowelled-table", "storage-box"}) {
    const std::string text = support::readFile(kSource + "/samples/" + name + ".json");
    CHECK_EQUAL(problemsOf(text), "");
  }
}

TEST("every sample can be read at both ends of every size") {
  for (const char* name : {"bench", "bookcase", "cube-shelf", "dowelled-table", "storage-box"}) {
    const std::string text = support::readFile(kSource + "/samples/" + name + ".json");
    for (const Parameter& parameter : loadDesign(text, {}).parameters) {
      const Unit highest =
          parameter.min + (parameter.max - parameter.min) / parameter.step * parameter.step;
      for (const Unit value : {parameter.min, parameter.min + parameter.step, highest}) {
        CHECK_EQUAL(problemsOf(text, {{parameter.id, value}}), "");
      }
    }
  }
}

TEST("sizes outside the allowed range or between steps are refused") {
  const std::string text = support::readFile(kSource + "/samples/bookcase.json");
  CHECK(problemsOf(text, {{"width", 100}}).find("can only be from 400 mm to 1200 mm") !=
        std::string::npos);
  CHECK(problemsOf(text, {{"height", 10010}}).find("steps of 4 mm") != std::string::npos);
  CHECK(problemsOf(text, {{"colour", 1}}).find("no parameter") != std::string::npos);
}

TEST("good hardware is accepted and drills both panels") {
  const Furniture dowelled = loadDesign(design(kLeft + "," + kRight, dowel("[200,500,100]")), {});
  CHECK_EQUAL(volume(dowelled.panels[0].body) - volume(dowelled.panels[0].solid), 80 * 80 * 100);
  CHECK_EQUAL(volume(dowelled.panels[1].body) - volume(dowelled.panels[1].solid), 80 * 80 * 100);
  CHECK(dowelled.hardware[0].from == Side::Left);
  const Furniture screwed = loadDesign(design(kLeft + "," + kRight, screw("[0,500,100]")), {});
  CHECK_EQUAL(volume(screwed.panels[0].body) - volume(screwed.panels[0].solid),
              100 * 100 * 40 + 60 * 60 * 160);
  CHECK_EQUAL(volume(screwed.panels[1].body) - volume(screwed.panels[1].solid), 60 * 60 * 300);
}

TEST("structure errors say where and what was expected") {
  refuses("[]", "", "must be an object");
  refuses(design(R"({"id":"a","name":"A","at":[0,0,0],"size":[1,1,1],"colour":"red"})"),
          "panels[0].colour", "expected one of: id, name, at, size, cuts, tongues");
  refuses(design(R"({"name":"A","at":[0,0,0],"size":[1,1,1]})"), "panels[0].id", "is missing");
  refuses(design(R"({"id":"A b","name":"A","at":[0,0,0],"size":[1,1,1]})"), "panels[0].id",
          "small letter");
  refuses(design(R"({"id":"a","name":"A","at":[0,0],"size":[1,1,1]})"), "panels[0].at",
          "three lengths");
  refuses(design(R"({"id":"a","name":"A","at":[0,0,0],"size":[1,0,1]})"), "panels[0].size[1]",
          "more than 0");
  refuses(design(R"({"id":"a","name":"A","at":[0,0,0],"size":[1,"w",1]})"), "panels[0].size[1]",
          "not a known size");
  refuses(design(R"({"id":"a","name":"A","at":[0,0,0],"size":[1,true,1]})"), "panels[0].size[1]",
          "true or false");
  refuses(design(""), "panels", "from 1 to 40");
  refuses(R"({"format":"hexkey-design/2","name":"x","units":"mm","panels":[]})", "format",
          "hexkey-design/1");
}

TEST("all structure errors of one group are reported together") {
  const std::string problems =
      problemsOf(design(R"({"id":"a","name":"","at":[0,0,"x"],"size":[1,1,0]})"));
  CHECK(problems.find("panels[0].name") != std::string::npos);
  CHECK(problems.find("panels[0].at[2]") != std::string::npos);
}

TEST("impossible shapes are refused") {
  refuses(design(kLeft + "," + R"({"id":"b","name":"B","at":[199,0,0],"size":[9,9,9]})"),
          "panels[1]", "take up the same space");
  refuses(design(kLeft + "," + R"({"id":"b","name":"B","at":[201,0,0],"size":[9,9,9]})"),
          "panels[1]", "does not touch");
  refuses(design(kLeft + "," + kLeft), "panels[1]", "used twice");
  refuses(design(R"({"id":"a","name":"A","at":[0,0,0],"size":[9,9,9],
                     "cuts":[{"at":[3,0,0],"size":[3,9,9]}]})"),
          "panels[0]", "falls apart");
  refuses(design(R"({"id":"a","name":"A","at":[0,0,0],"size":[9,9,9],
                     "cuts":[{"at":[0,0,0],"size":[9,9,9]}]})"),
          "panels[0]", "leave nothing");
  refuses(design(R"({"id":"a","name":"A","at":[0,0,0],"size":[9,9,9],
                     "cuts":[{"at":[0,0,0],"size":[10,9,9]}]})"),
          "panels[0].cuts[0]", "reaches outside");
  refuses(design(R"({"id":"a","name":"A","at":[0,0,0],"size":[9,9,9],
                     "tongues":[{"at":[8,0,0],"size":[9,9,9]}]})"),
          "panels[0].tongues[0]", "overlaps");
}

TEST("dowels must lie half in each panel") {
  const std::string both = kLeft + "," + kRight;
  refuses(design(both, dowel("[190,500,100]")), "hardware[0].at[0]", "one half of this dowel");
  refuses(design(both, dowel("[200,500,170]")), "hardware[0].at[0]", "one half of this dowel");
  refuses(design(both, dowel("[200,500,100]", "y")), "hardware[0].at[0]", "one half");
  refuses(design(both, dowel("[200,500,100]", "x", "201")), "hardware[0].length", "even");
  refuses(design(both, dowel("[200,500,100],[200,510,100]")), "hardware[0]", "overlap");
}

TEST("screws must sit flush, reach the second panel and stay inside it") {
  const std::string both = kLeft + "," + kRight;
  refuses(design(both, screw("[10,500,100]")), "hardware[0].at[0]", "sit flush");
  refuses(design(both, screw("[0,500,100]", "above")), "hardware[0].at[0]", "sit flush");
  refuses(design(both, screw("[0,500,100]", "left", "150")), "hardware[0].at[0]", "before");
  refuses(design(both, screw("[0,500,100]", "left", "1500")), "hardware[0].at[0]", "comes out");
  refuses(design(both, screw("[0,500,100]", "sideways")), "hardware[0].from", "must be left");
}

TEST("a screw cannot cross a third panel on its way") {
  const std::string thin = R"({"id":"thin","name":"T","at":[200,0,0],"size":[100,1000,200]})";
  const std::string right = R"({"id":"right","name":"R","at":[300,0,0],"size":[900,1000,200]})";
  refuses(design(kLeft + "," + thin + "," + right, screw("[0,500,100]")), "hardware[0].at[0]",
          "crosses a gap");
}

TEST("random designs are accepted by the loader") {
  std::mt19937_64 random(support::seed());
  std::size_t hardware = 0;
  for (int i = 0; i < 100; ++i) {
    hardware += loadDesign(support::randomDesign(random, 6, 3), {}).hardware.size();
  }
  CHECK(hardware > 50);
}
