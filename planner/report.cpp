#include "planner/report.hpp"

#include <algorithm>
#include <utility>

namespace hexkey {

namespace {

const std::string& itemId(const Furniture& furniture, std::size_t item) {
  const std::size_t panels = furniture.panels.size();
  return item < panels ? furniture.panels[item].id : furniture.hardware[item - panels].id;
}

const std::string& itemName(const Furniture& furniture, std::size_t item) {
  const std::size_t panels = furniture.panels.size();
  return item < panels ? furniture.panels[item].name : furniture.hardware[item - panels].name;
}

Json pointToJson(const Point& p) {
  return Json::Array{p[0], p[1], p[2]};
}

std::string joinNames(const std::vector<std::string>& names) {
  const bool hasComma = std::any_of(names.begin(), names.end(), [](const std::string& name) {
    return name.find(',') != std::string::npos;
  });
  std::string text;
  for (std::size_t i = 0; i < names.size(); ++i) {
    if (i > 0) text += i + 1 == names.size() ? " and " : hasComma ? "; " : ", ";
    text += names[i];
  }
  return text;
}

const char* outcomeName(Outcome outcome) {
  switch (outcome) {
    case Outcome::Found:
      return "found";
    case Outcome::Impossible:
      return "impossible";
    case Outcome::GaveUp:
      return "gave-up";
  }
  return "?";
}

}  // namespace

Json planToJson(const Furniture& furniture, const Plan& plan) {
  Json::Object parameters;
  for (const Parameter& parameter : furniture.parameters) {
    parameters.emplace_back(parameter.id, parameter.value);
  }
  Json::Array steps;
  for (const Step& step : plan.steps) {
    Json::Array dowels;
    for (const std::size_t h : step.dowels) dowels.emplace_back(furniture.hardware[h].id);
    Json::Array screws;
    for (const std::size_t h : step.screws) screws.emplace_back(furniture.hardware[h].id);
    Json::Object json{{"turn", step.turn}, {"upside_down", step.upsideDown}, {"dowels", dowels}};
    json.emplace_back("panel",
                      step.hasPanel ? Json(furniture.panels[step.panel].id) : Json(nullptr));
    json.emplace_back("from",
                      step.hasPanel && !step.isFirst ? Json(nameOf(step.from)) : Json(nullptr));
    json.emplace_back("screws", screws);
    json.emplace_back("loose", step.isLoose);
    steps.emplace_back(std::move(json));
  }
  Json::Array locked;
  for (const std::size_t panel : plan.locked) locked.emplace_back(furniture.panels[panel].id);
  Json::Array obstacles;
  for (const Obstacle& obstacle : plan.obstacles) {
    Json::Array items;
    for (const std::size_t item : obstacle.items) items.emplace_back(itemId(furniture, item));
    obstacles.emplace_back(Json::Object{{"panel", furniture.panels[obstacle.panel].id},
                                        {"from", nameOf(obstacle.side)},
                                        {"blocked_by", items}});
  }
  return Json::Object{{"format", "hexkey-plan/1"},
                      {"design", furniture.name},
                      {"parameters", parameters},
                      {"outcome", outcomeName(plan.outcome)},
                      {"message", describeOutcome(furniture, plan)},
                      {"proven_best", plan.provenBest},
                      {"loose", plan.loose},
                      {"turns", plan.turns},
                      {"states", static_cast<std::int64_t>(plan.states)},
                      {"steps", steps},
                      {"locked", locked},
                      {"obstacles", obstacles}};
}

Plan planFromJson(const Furniture& furniture, const Json& json) {
  const auto need = [](const Json& object, std::string_view key) -> const Json& {
    const Json* found = object.find(key);
    if (found == nullptr) throw PlanError{"the plan has no \"" + std::string(key) + "\""};
    return *found;
  };
  const auto flag = [&](const Json& object, std::string_view key) {
    const bool* value = std::get_if<bool>(&need(object, key).value);
    if (value == nullptr) {
      throw PlanError{"\"" + std::string(key) + "\" in the plan must be true or false"};
    }
    return *value;
  };
  const auto items = [&](const Json& object, std::string_view key) -> const Json::Array& {
    const Json::Array* list = need(object, key).array();
    if (list == nullptr) throw PlanError{"\"" + std::string(key) + "\" in the plan is not a list"};
    return *list;
  };
  const auto index = [](const auto& all, const Json& id) {
    for (std::size_t i = 0; id.string() != nullptr && i < all.size(); ++i) {
      if (all[i].id == *id.string()) return i;
    }
    throw PlanError{"the plan names a part that this design does not have"};
  };
  for (const Parameter& parameter : furniture.parameters) {
    const std::int64_t* value = need(need(json, "parameters"), parameter.id).integer();
    if (value == nullptr || *value != parameter.value) {
      throw PlanError{"the plan was made for another " + parameter.label};
    }
  }
  const std::string* outcome = need(json, "outcome").string();
  if (outcome == nullptr || *outcome != "found") throw PlanError{"the plan contains no order"};
  Plan plan;
  plan.outcome = Outcome::Found;
  plan.provenBest = flag(json, "proven_best");
  for (const Json& entry : items(json, "steps")) {
    Step step;
    step.turn = flag(entry, "turn");
    step.upsideDown = flag(entry, "upside_down");
    step.isLoose = flag(entry, "loose");
    for (const Json& id : items(entry, "dowels")) {
      step.dowels.push_back(index(furniture.hardware, id));
    }
    for (const Json& id : items(entry, "screws")) {
      step.screws.push_back(index(furniture.hardware, id));
    }
    const Json& panel = need(entry, "panel");
    if (panel.string() != nullptr) {
      step.hasPanel = true;
      step.isFirst = plan.steps.empty();
      step.panel = index(furniture.panels, panel);
      if (!step.isFirst) {
        const std::string* from = need(entry, "from").string();
        const auto side = std::find_if(kSides.begin(), kSides.end(), [&](Side s) {
          return from != nullptr && *from == nameOf(s);
        });
        if (side == kSides.end()) throw PlanError{"the plan names an unknown side"};
        step.from = *side;
      }
    }
    plan.steps.push_back(std::move(step));
  }
  return plan;
}

Json sceneToJson(const Furniture& furniture) {
  const auto solidToJson = [](const Solid& solid) {
    Json::Array boxes;
    for (const Box& box : solid) {
      boxes.emplace_back(
          Json::Array{box.lo[0], box.lo[1], box.lo[2], box.hi[0], box.hi[1], box.hi[2]});
    }
    return boxes;
  };
  Json::Array parameters;
  for (const Parameter& p : furniture.parameters) {
    parameters.emplace_back(Json::Object{{"id", p.id},
                                         {"label", p.label},
                                         {"value", p.value},
                                         {"min", p.min},
                                         {"max", p.max},
                                         {"step", p.step}});
  }
  Json::Array panels;
  for (const Panel& panel : furniture.panels) {
    Json::Array edges;
    for (const Segment& edge : outline(panel.body)) {
      edges.emplace_back(
          Json::Array{edge.a[0], edge.a[1], edge.a[2], edge.b[0], edge.b[1], edge.b[2]});
    }
    panels.emplace_back(Json::Object{{"id", panel.id},
                                     {"name", panel.name},
                                     {"boxes", solidToJson(panel.body)},
                                     {"edges", edges}});
  }
  Json::Array hardware;
  for (const Hardware& piece : furniture.hardware) {
    Json::Array at;
    for (const Point& p : piece.at) at.emplace_back(pointToJson(p));
    Json::Object json{{"id", piece.id},
                      {"name", piece.name},
                      {"type", piece.kind == HardwareKind::Dowel ? "dowel" : "screw"},
                      {"panels", Json::Array{furniture.panels[piece.panels[0]].id,
                                             furniture.panels[piece.panels[1]].id}},
                      {"from", nameOf(piece.from)},
                      {"diameter", piece.diameter},
                      {"length", piece.length},
                      {"at", at}};
    if (piece.kind == HardwareKind::Screw) {
      json.emplace_back("head_diameter", piece.headDiameter);
      json.emplace_back("head_height", piece.headHeight);
    }
    hardware.emplace_back(std::move(json));
  }
  return Json::Object{{"format", "hexkey-scene/1"},
                      {"name", furniture.name},
                      {"description", furniture.description},
                      {"parameters", parameters},
                      {"panels", panels},
                      {"hardware", hardware}};
}

std::string describeOutcome(const Furniture& furniture, const Plan& plan) {
  switch (plan.outcome) {
    case Outcome::Found:
      return plan.provenBest
                 ? "An order was found, and no better one exists by Hexkey's rules."
                 : "An order was found, but the search stopped early. A better one may exist.";
    case Outcome::GaveUp:
      return "The search stopped before it found an order. One may still exist.";
    case Outcome::Impossible:
      break;
  }
  if (plan.locked.empty()) {
    return "No order works: at some point a part would have to float without touching the build.";
  }
  std::vector<std::string> names;
  for (const std::size_t panel : plan.locked) names.push_back(itemName(furniture, panel));
  return "No order works when parts are added one at a time in straight lines. These parts lock "
         "each other, so none of them can be the last one in: " +
         joinNames(names) + ".";
}

}  // namespace hexkey
