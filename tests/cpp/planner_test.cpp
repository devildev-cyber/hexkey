#include "planner/planner.hpp"

#include <algorithm>
#include <map>

#include "planner/report.hpp"
#include "tests/cpp/support.hpp"
#include "tests/cpp/test.hpp"

using namespace hexkey;

namespace {

const std::string kSource = HEXKEY_SOURCE;

Furniture sample(const std::string& name, const std::vector<Setting>& settings = {}) {
  return loadDesign(support::readFile(kSource + "/samples/" + name + ".json"), settings);
}

std::string panelBoxes(const std::string& id, const std::string& body) {
  return R"({"id":")" + id + R"(","name":")" + id + "\"," + body + "}";
}

std::string design(const std::vector<std::string>& panels) {
  std::string text = R"({"format":"hexkey-design/1","name":"Test","units":"0.1 mm","panels":[)";
  for (std::size_t i = 0; i < panels.size(); ++i) text += (i > 0 ? "," : "") + panels[i];
  return text + "]}";
}

}  // namespace

TEST("the first cabinet has 32 valid orders out of 720") {
  const Furniture cabinet =
      loadDesign(support::readFile(kSource + "/tests/designs/cabinet.json"), {});
  const support::Count count = support::countOrders(cabinet);
  CHECK_EQUAL(count.all, 720);
  CHECK_EQUAL(count.withoutCollision, 40);
  CHECK_EQUAL(count.valid, 32);
  const Plan plan = planAssembly(cabinet, {});
  CHECK(plan.outcome == Outcome::Found);
  CHECK(plan.provenBest);
}

TEST("samples plan as intended") {
  for (const char* name : {"bench", "bookcase", "cube-shelf"}) {
    const Plan plan = planAssembly(sample(name), {});
    CHECK(plan.outcome == Outcome::Found);
    CHECK(plan.provenBest);
    CHECK_EQUAL(plan.turns, 0);
    CHECK_EQUAL(plan.loose, 0);
  }
}

TEST("the box is turned over for its feet, which come last, and turned back") {
  const Furniture box = sample("storage-box");
  const Plan plan = planAssembly(box, {});
  CHECK(plan.provenBest);
  CHECK_EQUAL(plan.turns, 2);
  CHECK_EQUAL(plan.inverted, 4);
  CHECK(!plan.steps.back().hasPanel);
  CHECK(plan.steps.back().turn);
  const auto place = [&](const std::string& id) {
    return std::find_if(
               plan.steps.begin(), plan.steps.end(),
               [&](const Step& step) { return step.hasPanel && box.panels[step.panel].id == id; }) -
           plan.steps.begin();
  };
  const auto lastWall =
      std::max({place("front-wall"), place("back-wall"), place("left-wall"), place("right-wall")});
  CHECK(place("floor") < lastWall);
}

TEST("the dowelled table is proved impossible, and the top is not part of the reason") {
  const Furniture table = sample("dowelled-table");
  const Plan plan = planAssembly(table, {});
  CHECK(plan.outcome == Outcome::Impossible);
  CHECK_EQUAL(plan.locked.size(), 8U);
  for (const std::size_t panel : plan.locked) CHECK(table.panels[panel].id != "top");
  for (const Obstacle& obstacle : plan.obstacles) CHECK(!obstacle.items.empty());
}

TEST("impossible does not depend on the limits, giving up does") {
  const Limits none{0, std::chrono::milliseconds{0}};
  CHECK(planAssembly(sample("dowelled-table"), none).outcome == Outcome::Impossible);
  const Plan stopped = planAssembly(sample("bookcase"), none);
  CHECK(stopped.outcome == Outcome::GaveUp);
  CHECK(stopped.steps.empty());
  CHECK(!stopped.provenBest);
}

TEST("a search that stops early keeps its order and does not call it the best") {
  const Plan plan = planAssembly(sample("bookcase"), {20, std::chrono::milliseconds{10'000}});
  CHECK(plan.outcome == Outcome::Found);
  CHECK(!plan.provenBest);
  CHECK_EQUAL(plan.steps.size(), 9U);
}

TEST("a part that nothing holds is marked as loose") {
  const Plan plan =
      planAssembly(loadDesign(design({panelBoxes("base", R"("at":[0,0,0],"size":[100,100,10])"),
                                      panelBoxes("block", R"("at":[0,0,10],"size":[10,10,10])")}),
                              {}),
                   {});
  CHECK_EQUAL(plan.loose, 1);
  CHECK(plan.steps.back().isLoose);
}

TEST("a part trapped inside another is impossible") {
  // The shell is one piece around the core, open nowhere.
  const Furniture trapped =
      loadDesign(design({panelBoxes("shell", R"("at":[0,0,0],"size":[30,30,30],
                                     "cuts":[{"at":[10,10,10],"size":[10,10,10]}])"),
                         panelBoxes("core", R"("at":[10,10,10],"size":[10,10,10])")}),
                 {});
  const Plan plan = planAssembly(trapped, {});
  CHECK(plan.outcome == Outcome::Impossible);
  CHECK_EQUAL(plan.locked.size(), 2U);
}

TEST("random designs: same answer and same cost as trying everything") {
  std::mt19937_64 random(support::seed());
  std::map<Outcome, int> outcomes;
  int withTurns = 0;
  int withLoose = 0;
  const int rounds = support::rounds();
  for (int round = 0; round < rounds; ++round) {
    const std::string text = support::randomDesign(random, 5, 3);
    const Furniture furniture = loadDesign(text, {});
    const Plan plan = planAssembly(furniture, {});
    const auto best = support::tryEverything(furniture);
    ++outcomes[plan.outcome];
    const auto fail = [&](const std::string& what) {
      throw test::Failure{what + " in round " + std::to_string(round) + ":\n" + text};
    };
    if (plan.outcome == Outcome::GaveUp) fail("gave up");
    if ((plan.outcome == Outcome::Found) != best.has_value()) fail("different answers");
    if (!best) continue;
    const support::Best mine{plan.loose, plan.turns, plan.sideways, plan.inverted};
    if (!plan.provenBest || mine != *best) {
      fail("cost " + std::to_string(mine.loose) + "/" + std::to_string(mine.turns) + "/" +
           std::to_string(mine.sideways) + "/" + std::to_string(mine.inverted) + ", but " +
           std::to_string(best->loose) + "/" + std::to_string(best->turns) + "/" +
           std::to_string(best->sideways) + "/" + std::to_string(best->inverted) + " is possible");
    }
    withTurns += best->turns > 0 ? 1 : 0;
    withLoose += best->loose > 0 ? 1 : 0;
  }
  std::cout << "      " << outcomes[Outcome::Found] << " possible, "
            << outcomes[Outcome::Impossible] << " impossible, " << withTurns << " with turns, "
            << withLoose << " with loose parts\n";
  // The comparison means little when one kind of design is missing.
  CHECK(outcomes[Outcome::Impossible] > rounds / 50);
  CHECK(outcomes[Outcome::Found] > rounds / 4);
  CHECK(withTurns > rounds / 50);
}

TEST("a design with many independent parts still gets an answer in time") {
  std::vector<std::string> panels{panelBoxes("base", R"("at":[0,0,0],"size":[2000,100,10])")};
  for (int i = 0; i < 39; ++i) {
    panels.push_back(panelBoxes("block-" + std::to_string(i), "\"at\":[" + std::to_string(i * 50) +
                                                                  R"(,0,10],"size":[40,40,40])"));
  }
  const auto start = std::chrono::steady_clock::now();
  const Plan plan =
      planAssembly(loadDesign(design(panels), {}), {50'000, std::chrono::milliseconds{3'000}});
  CHECK(plan.outcome == Outcome::Found);
  CHECK_EQUAL(plan.steps.size(), 40U);
  CHECK(std::chrono::steady_clock::now() - start < std::chrono::seconds{30});
}

TEST("the same design always gives the same plan") {
  const Furniture furniture = sample("storage-box");
  const auto text = [&] { return writeJson(planToJson(furniture, planAssembly(furniture, {}))); };
  CHECK_EQUAL(text(), text());
}
