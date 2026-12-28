#include "geometry/design.hpp"

#include <algorithm>
#include <initializer_list>
#include <optional>

#include "geometry/expression.hpp"

namespace hexkey {

namespace {

constexpr std::int64_t kMaxLength = 100'000;  // 10 m
constexpr std::size_t kMaxPins = 64;

std::string millimetres(std::int64_t units) {
  std::string text = std::to_string(units / 10);
  if (units % 10 != 0) text += "." + std::to_string(units % 10);
  return text + " mm";
}

std::string member(const std::string& where, std::string_view key) {
  return where.empty() ? std::string(key) : where + "." + std::string(key);
}

std::string element(const std::string& where, std::size_t index) {
  return where + "[" + std::to_string(index) + "]";
}

class Loader {
 public:
  Furniture load(const Json& root, const std::vector<Setting>& settings) {
    if (!isObject(root, "",
                  {"format", "name", "description", "units", "parameters", "sizes", "panels",
                   "hardware"})) {
      stop();
    }
    constant(root, "format", "hexkey-design/1");
    constant(root, "units", "0.1 mm");
    furniture_.name = text(root, "", "name", true);
    furniture_.description = text(root, "", "description", false);
    readParameters(root, settings);
    stop();
    readSizes(root);
    stop();
    readPanels(root);
    stop();
    readHardware(root);
    stop();
    checkTogether(root);
    stop();
    for (Panel& panel : furniture_.panels) {
      panel.body = simplify(panel.body);
      panel.solid = simplify(panel.solid);
    }
    return std::move(furniture_);
  }

 private:
  void problem(const Json& at, std::string where, std::string message) {
    problems_.push_back({at.line, std::move(where), std::move(message)});
  }

  /// Later checks rely on earlier ones, so each group of checks ends the reading when it failed.
  void stop() {
    if (!problems_.empty()) throw DesignError{std::move(problems_)};
  }

  bool isObject(const Json& json, const std::string& where,
                std::initializer_list<std::string_view> known) {
    const Json::Object* members = json.object();
    if (members == nullptr) {
      problem(json, where, std::string("must be an object, but it is ") + json.kind());
      return false;
    }
    for (const auto& [key, value] : *members) {
      if (std::find(known.begin(), known.end(), key) != known.end()) continue;
      std::string list;
      for (const std::string_view name : known) {
        list += (list.empty() ? "" : ", ") + std::string(name);
      }
      problem(value, member(where, key), "is not a known name here; expected one of: " + list);
    }
    return true;
  }

  const Json* need(const Json& object, const std::string& where, std::string_view key) {
    const Json* found = object.find(key);
    if (found == nullptr) problem(object, member(where, key), "is missing");
    return found;
  }

  void constant(const Json& root, std::string_view key, std::string_view expected) {
    const Json* found = need(root, "", key);
    if (found == nullptr) return;
    if (found->string() == nullptr || *found->string() != expected) {
      problem(*found, std::string(key), "must be \"" + std::string(expected) + "\"");
    }
  }

  std::string text(const Json& object, const std::string& where, std::string_view key,
                   bool required) {
    const Json* found = required ? need(object, where, key) : object.find(key);
    if (found == nullptr) return {};
    const std::string* value = found->string();
    if (value == nullptr) {
      problem(*found, member(where, key),
              std::string("must be a text, but it is ") + found->kind());
      return {};
    }
    if (required && value->empty()) problem(*found, member(where, key), "must not be empty");
    if (value->size() > 400) problem(*found, member(where, key), "is longer than 400 characters");
    return *value;
  }

  /// Names used in formulas, and in plans to point at panels and hardware.
  std::string identifier(const Json& object, const std::string& where, bool formula) {
    std::string id = text(object, where, "id", true);
    if (id.empty()) return id;
    const auto good = [&](char c) {
      return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == (formula ? '_' : '-');
    };
    if (id[0] < 'a' || id[0] > 'z' || !std::all_of(id.begin(), id.end(), good) || id.size() > 40) {
      problem(*object.find("id"), member(where, "id"),
              std::string("must start with a small letter and contain only a-z, 0-9 and '") +
                  (formula ? "_" : "-") + "', at most 40 characters");
      return {};
    }
    return id;
  }

  std::optional<std::int64_t> number(const Json& json, const std::string& where) {
    if (const std::int64_t* value = json.integer()) return *value;
    if (const std::string* formula = json.string()) {
      try {
        return evaluate(*formula, values_);
      } catch (const ExpressionError& error) {
        problem(json, where, error.message);
        return std::nullopt;
      }
    }
    problem(json, where,
            std::string("must be a whole number or a formula, but it is ") + json.kind());
    return std::nullopt;
  }

  std::optional<Unit> length(const Json& object, const std::string& where, std::string_view key,
                             std::int64_t least) {
    const Json* found = need(object, where, key);
    if (found == nullptr) return std::nullopt;
    const auto value = number(*found, member(where, key));
    if (!value) return std::nullopt;
    if (*value < least || *value > kMaxLength) {
      problem(*found, member(where, key),
              "is " + std::to_string(*value) + ", but must be from " + std::to_string(least) +
                  " to " + std::to_string(kMaxLength));
      return std::nullopt;
    }
    return static_cast<Unit>(*value);
  }

  std::optional<Point> point(const Json& json, const std::string& where) {
    const Json::Array* items = json.array();
    if (items == nullptr || items->size() != 3) {
      problem(json, where, "must be a list of three lengths: right, back, up");
      return std::nullopt;
    }
    Point result{};
    bool good = true;
    for (std::size_t i = 0; i < 3; ++i) {
      const auto value = number((*items)[i], element(where, i));
      if (!value) {
        good = false;
      } else if (*value > kMaxLength || *value < -kMaxLength) {
        problem((*items)[i], element(where, i), "is more than 10 m from the origin");
        good = false;
      } else {
        result[i] = static_cast<Unit>(*value);
      }
    }
    return good ? std::optional(result) : std::nullopt;
  }

  std::optional<Box> box(const Json& json, const std::string& where) {
    const Json* at = need(json, where, "at");
    const Json* size = need(json, where, "size");
    if (at == nullptr || size == nullptr) return std::nullopt;
    const auto corner = point(*at, member(where, "at"));
    const auto extent = point(*size, member(where, "size"));
    if (!corner || !extent) return std::nullopt;
    Box result;
    for (std::size_t i = 0; i < 3; ++i) {
      if ((*extent)[i] <= 0) {
        problem((*size->array())[i], element(member(where, "size"), i),
                "is " + std::to_string((*extent)[i]) + ", but a size must be more than 0");
        return std::nullopt;
      }
      result.lo[i] = (*corner)[i];
      result.hi[i] = (*corner)[i] + (*extent)[i];
    }
    return result;
  }

  const Json::Array& list(const Json& object, const std::string& where, std::string_view key,
                          bool required) {
    static const Json::Array kNone;
    const Json* found = required ? need(object, where, key) : object.find(key);
    if (found == nullptr) return kNone;
    if (found->array() == nullptr) {
      problem(*found, member(where, key),
              std::string("must be a list, but it is ") + found->kind());
      return kNone;
    }
    return *found->array();
  }

  void readParameters(const Json& root, const std::vector<Setting>& settings) {
    const Json::Array& items = list(root, "", "parameters", false);
    for (std::size_t i = 0; i < items.size(); ++i) {
      const std::string where = element("parameters", i);
      const Json& item = items[i];
      if (!isObject(item, where, {"id", "label", "value", "min", "max", "step"})) continue;
      Parameter parameter;
      parameter.id = identifier(item, where, true);
      parameter.label = text(item, where, "label", true);
      const auto value = length(item, where, "value", 0);
      const auto min = length(item, where, "min", 0);
      const auto max = length(item, where, "max", 0);
      const auto step = length(item, where, "step", 1);
      if (parameter.id.empty() || !value || !min || !max || !step) continue;
      parameter.value = *value;
      parameter.min = *min;
      parameter.max = *max;
      parameter.step = *step;
      if (values_.contains(parameter.id)) {
        problem(item, where, "\"" + parameter.id + "\" is used twice");
        continue;
      }
      if (parameter.min > parameter.max) {
        problem(item, where, "min is larger than max");
        continue;
      }
      std::string origin = member(where, "value");
      for (const Setting& setting : settings) {
        if (setting.id != parameter.id) continue;
        parameter.value = setting.value;
        origin = "setting " + setting.id;
      }
      if (parameter.value < parameter.min || parameter.value > parameter.max) {
        problem(item, origin,
                "is " + millimetres(parameter.value) + ", but " + parameter.label +
                    " can only be from " + millimetres(parameter.min) + " to " +
                    millimetres(parameter.max));
      } else if ((parameter.value - parameter.min) % parameter.step != 0) {
        problem(item, origin,
                "is " + millimetres(parameter.value) + ", but " + parameter.label +
                    " changes in steps of " + millimetres(parameter.step) + " from " +
                    millimetres(parameter.min));
      }
      values_[parameter.id] = parameter.value;
      furniture_.parameters.push_back(std::move(parameter));
    }
    for (const Setting& setting : settings) {
      if (problems_.empty() && !values_.contains(setting.id)) {
        problem(root, "setting " + setting.id, "this design has no parameter with that name");
      }
    }
  }

  void readSizes(const Json& root) {
    const Json::Array& items = list(root, "", "sizes", false);
    for (std::size_t i = 0; i < items.size(); ++i) {
      const std::string where = element("sizes", i);
      if (!isObject(items[i], where, {"id", "value"})) continue;
      const std::string id = identifier(items[i], where, true);
      const Json* value = need(items[i], where, "value");
      if (id.empty() || value == nullptr) continue;
      if (values_.contains(id)) {
        problem(items[i], where, "\"" + id + "\" is used twice");
        continue;
      }
      if (const auto result = number(*value, member(where, "value"))) values_[id] = *result;
    }
  }

  void readPanels(const Json& root) {
    const Json::Array& items = list(root, "", "panels", true);
    if (problems_.empty() && (items.empty() || items.size() > kMaxPanels)) {
      problem(*root.find("panels"), "panels",
              "must contain from 1 to " + std::to_string(kMaxPanels) + " panels");
      return;
    }
    for (std::size_t i = 0; i < items.size(); ++i) {
      const std::string where = element("panels", i);
      const Json& item = items[i];
      if (!isObject(item, where, {"id", "name", "at", "size", "cuts", "tongues"})) continue;
      Panel panel;
      panel.id = identifier(item, where, false);
      panel.name = text(item, where, "name", true);
      if (!panel.id.empty() && findPanel(panel.id)) {
        problem(item, where, "\"" + panel.id + "\" is used twice");
      }
      const auto main = box(item, where);
      if (!main) continue;
      panel.body = {*main};
      const std::string cutsAt = member(where, "cuts");
      const Json::Array& cuts = list(item, where, "cuts", false);
      for (std::size_t j = 0; j < cuts.size(); ++j) {
        if (!isObject(cuts[j], element(cutsAt, j), {"at", "size"})) continue;
        const auto cut = box(cuts[j], element(cutsAt, j));
        if (!cut) continue;
        if (!contains({*main}, *cut)) {
          problem(cuts[j], element(cutsAt, j), "reaches outside " + quoted(panel));
          continue;
        }
        panel.body = subtract(panel.body, *cut);
      }
      const std::string tonguesAt = member(where, "tongues");
      const Json::Array& tongues = list(item, where, "tongues", false);
      for (std::size_t j = 0; j < tongues.size(); ++j) {
        if (!isObject(tongues[j], element(tonguesAt, j), {"at", "size"})) continue;
        const auto tongue = box(tongues[j], element(tonguesAt, j));
        if (!tongue) continue;
        if (overlap(*tongue, *main)) {
          problem(tongues[j], element(tonguesAt, j),
                  "overlaps " + quoted(panel) + " itself; a tongue starts at its surface");
          continue;
        }
        unite(panel.body, *tongue);
      }
      if (panel.body.empty()) {
        problem(item, where, "the cuts leave nothing of " + quoted(panel));
        continue;
      }
      if (!isConnected(panel.body)) {
        problem(item, where, quoted(panel) + " falls apart into separate pieces");
        continue;
      }
      panel.solid = panel.body;
      furniture_.panels.push_back(std::move(panel));
    }
  }

  static std::string quoted(const Panel& panel) { return "\"" + panel.id + "\""; }

  std::optional<std::size_t> findPanel(std::string_view id) const {
    for (std::size_t i = 0; i < furniture_.panels.size(); ++i) {
      if (furniture_.panels[i].id == id) return i;
    }
    return std::nullopt;
  }

  std::optional<std::size_t> panelReference(const Json& json, const std::string& where) {
    const std::string* id = json.string();
    if (id == nullptr) {
      problem(json, where, std::string("must be the id of a panel, but it is ") + json.kind());
      return std::nullopt;
    }
    const auto found = findPanel(*id);
    if (!found) problem(json, where, "there is no panel with the id \"" + *id + "\"");
    return found;
  }

  void readHardware(const Json& root) {
    const Json::Array& items = list(root, "", "hardware", false);
    for (std::size_t i = 0; i < items.size(); ++i) {
      const std::string where = element("hardware", i);
      const Json& item = items[i];
      const Json* type = item.find("type");
      const std::string* kind = type != nullptr ? type->string() : nullptr;
      if (item.object() == nullptr || kind == nullptr || (*kind != "dowel" && *kind != "screw")) {
        problem(type != nullptr ? *type : item, member(where, "type"),
                "must be \"dowel\" or \"screw\"");
        continue;
      }
      Hardware hardware;
      hardware.kind = *kind == "dowel" ? HardwareKind::Dowel : HardwareKind::Screw;
      const bool good = hardware.kind == HardwareKind::Dowel ? readDowel(item, where, hardware)
                                                             : readScrew(item, where, hardware);
      if (!good) continue;
      const bool repeated =
          std::any_of(furniture_.hardware.begin(), furniture_.hardware.end(),
                      [&](const Hardware& other) { return other.id == hardware.id; });
      if (repeated || findPanel(hardware.id)) {
        problem(item, where, "\"" + hardware.id + "\" is used twice");
        continue;
      }
      furniture_.hardware.push_back(std::move(hardware));
    }
    if (furniture_.panels.size() + furniture_.hardware.size() > kMaxItems) {
      problem(root, "hardware",
              "panels and hardware groups together must be at most " + std::to_string(kMaxItems));
    }
  }

  std::vector<Point> pins(const Json& item, const std::string& where) {
    std::vector<Point> result;
    const Json::Array& items = list(item, where, "at", true);
    if (problems_.empty() && (items.empty() || items.size() > kMaxPins)) {
      problem(item, member(where, "at"),
              "must contain from 1 to " + std::to_string(kMaxPins) + " positions");
    }
    for (std::size_t i = 0; i < items.size(); ++i) {
      if (const auto at = point(items[i], element(member(where, "at"), i))) result.push_back(*at);
    }
    return result;
  }

  std::optional<Unit> evenLength(const Json& item, const std::string& where, std::string_view key) {
    const auto value = length(item, where, key, 2);
    if (value && *value % 2 != 0) {
      problem(*item.find(key), member(where, key),
              "is " + std::to_string(*value) + ", but must be even, so that its middle is exact");
      return std::nullopt;
    }
    return value;
  }

  static Box bar(const Point& start, Side from, Unit diameter, Unit begin, Unit end) {
    // `begin` and `end` count from `start` in the direction of travel, away from `from`.
    Box result;
    const auto axis = static_cast<std::size_t>(axisOf(from));
    for (std::size_t i = 0; i < 3; ++i) {
      result.lo[i] = start[i] - diameter / 2;
      result.hi[i] = start[i] + diameter / 2;
    }
    const Unit direction = isPositive(from) ? -1 : 1;
    const Unit p = start[axis] + direction * begin;
    const Unit q = start[axis] + direction * end;
    result.lo[axis] = std::min(p, q);
    result.hi[axis] = std::max(p, q);
    return result;
  }

  bool readDowel(const Json& item, const std::string& where, Hardware& hardware) {
    const std::size_t before = problems_.size();
    isObject(item, where, {"id", "type", "name", "joins", "along", "diameter", "length", "at"});
    hardware.id = identifier(item, where, false);
    hardware.name = text(item, where, "name", true);
    const Json::Array& joins = list(item, where, "joins", true);
    if (joins.size() != 2) {
      if (item.find("joins") != nullptr) {
        problem(*item.find("joins"), member(where, "joins"), "must name exactly two panels");
      }
    } else {
      for (std::size_t i = 0; i < 2; ++i) {
        if (const auto panel = panelReference(joins[i], element(member(where, "joins"), i))) {
          hardware.panels[i] = *panel;
        }
      }
    }
    const std::string along = text(item, where, "along", true);
    const std::size_t axis = along == "x" ? 0 : along == "y" ? 1 : along == "z" ? 2 : 3;
    if (axis == 3 && !along.empty()) {
      problem(*item.find("along"), member(where, "along"), "must be \"x\", \"y\" or \"z\"");
    }
    const auto diameter = evenLength(item, where, "diameter");
    const auto size = evenLength(item, where, "length");
    hardware.at = pins(item, where);
    if (problems_.size() != before) return false;
    if (hardware.panels[0] == hardware.panels[1]) {
      problem(item, member(where, "joins"), "must name two different panels");
      return false;
    }
    hardware.diameter = *diameter;
    hardware.length = *size;

    // The first pin tells which panel is on which side. All others must agree.
    const std::string place = member(where, "at");
    for (std::size_t i = 0; i < hardware.at.size(); ++i) {
      const auto negative = static_cast<Side>(2 * axis);
      const Box low = bar(hardware.at[i], negative, *diameter, -*size / 2, 0);
      const Box high = bar(hardware.at[i], negative, *diameter, 0, *size / 2);
      const Panel& first = furniture_.panels[hardware.panels[0]];
      const Panel& second = furniture_.panels[hardware.panels[1]];
      Side side = Side::Left;
      if (contains(first.body, low) && contains(second.body, high)) {
        side = negative;
      } else if (contains(first.body, high) && contains(second.body, low)) {
        side = opposite(negative);
      } else {
        problem((*item.find("at")->array())[i], element(place, i),
                "one half of this dowel must lie inside " + quoted(first) +
                    " and the other inside " + quoted(second));
        continue;
      }
      if (i > 0 && side != hardware.from) {
        problem((*item.find("at")->array())[i], element(place, i),
                "points the other way than the first dowel of this group; use a second group");
        continue;
      }
      hardware.from = side;
      Box whole = low;
      whole.hi[axis] = high.hi[axis];
      hardware.solid.push_back(whole);
    }
    return problems_.size() == before;
  }

  bool readScrew(const Json& item, const std::string& where, Hardware& hardware) {
    const std::size_t before = problems_.size();
    isObject(item, where,
             {"id", "type", "name", "through", "into", "from", "diameter", "length",
              "head_diameter", "head_height", "at"});
    hardware.id = identifier(item, where, false);
    hardware.name = text(item, where, "name", true);
    const std::array<std::string_view, 2> keys{"through", "into"};
    for (std::size_t i = 0; i < 2; ++i) {
      const Json* reference = need(item, where, keys[i]);
      if (reference == nullptr) continue;
      if (const auto panel = panelReference(*reference, member(where, keys[i]))) {
        hardware.panels[i] = *panel;
      }
    }
    const std::string from = text(item, where, "from", true);
    const auto side =
        std::find_if(kSides.begin(), kSides.end(), [&](Side s) { return from == nameOf(s); });
    if (side == kSides.end() && !from.empty()) {
      problem(*item.find("from"), member(where, "from"),
              "must be left, right, front, back, below or above");
    }
    const auto diameter = evenLength(item, where, "diameter");
    const auto size = length(item, where, "length", 2);
    const auto headDiameter = evenLength(item, where, "head_diameter");
    const auto headHeight = length(item, where, "head_height", 1);
    hardware.at = pins(item, where);
    if (problems_.size() != before) return false;
    if (hardware.panels[0] == hardware.panels[1]) {
      problem(item, member(where, "into"), "must name another panel than \"through\"");
    }
    if (*headDiameter < *diameter) {
      problem(item, member(where, "head_diameter"), "is smaller than the screw itself");
    }
    if (*headHeight >= *size) {
      problem(item, member(where, "head_height"), "leaves no screw below the head");
    }
    if (problems_.size() != before) return false;
    hardware.from = *side;
    hardware.diameter = *diameter;
    hardware.length = *size;
    hardware.headDiameter = *headDiameter;
    hardware.headHeight = *headHeight;

    const Panel& through = furniture_.panels[hardware.panels[0]];
    const Panel& into = furniture_.panels[hardware.panels[1]];
    const auto axis = static_cast<std::size_t>(axisOf(hardware.from));
    for (std::size_t i = 0; i < hardware.at.size(); ++i) {
      const Json& place = (*item.find("at")->array())[i];
      const std::string placeName = element(member(where, "at"), i);
      const Box head = bar(hardware.at[i], hardware.from, *headDiameter, 0, *headHeight);
      const Box shaft = bar(hardware.at[i], hardware.from, *diameter, *headHeight, *size);
      Box above = head;
      if (isPositive(hardware.from)) {
        above.lo[axis] = head.hi[axis];
        above.hi[axis] = head.hi[axis] + 1;
      } else {
        above.hi[axis] = head.lo[axis];
        above.lo[axis] = head.lo[axis] - 1;
      }
      if (!contains(through.body, head) || overlap(through.body, Solid{above})) {
        problem(place, placeName,
                "the screw head must sit flush in the " + std::string(nameOf(hardware.from)) +
                    " surface of " + quoted(through));
        continue;
      }
      Solid outside{shaft};
      for (const Box& part : through.body) outside = subtract(outside, part);
      if (outside.empty()) {
        problem(place, placeName, "the screw ends before it reaches " + quoted(into));
        continue;
      }
      if (!std::all_of(outside.begin(), outside.end(),
                       [&](const Box& part) { return contains(into.body, part); })) {
        problem(place, placeName, "the screw comes out of " + quoted(into) + " or crosses a gap");
        continue;
      }
      hardware.solid.push_back(head);
      hardware.solid.push_back(shaft);
    }
    return problems_.size() == before;
  }

  void checkTogether(const Json& root) {
    std::vector<Panel>& panels = furniture_.panels;
    std::vector<Hardware>& hardware = furniture_.hardware;
    const Json::Array& panelItems = *root.find("panels")->array();
    for (std::size_t i = 0; i < panels.size(); ++i) {
      for (std::size_t j = i + 1; j < panels.size(); ++j) {
        if (overlap(panels[i].body, panels[j].body)) {
          problem(panelItems[j], element("panels", j),
                  quoted(panels[j]) + " and " + quoted(panels[i]) + " take up the same space");
        }
      }
    }
    if (!problems_.empty()) return;
    // Every piece of hardware lies inside its two panels, so it cannot run through a third one.
    for (std::size_t h = 0; h < hardware.size(); ++h) {
      const Json& item = (*root.find("hardware")->array())[h];
      const std::string where = element("hardware", h);
      for (std::size_t a = 0; a < hardware[h].solid.size(); ++a) {
        for (std::size_t b = a + 1; b < hardware[h].solid.size(); ++b) {
          if (overlap(hardware[h].solid[a], hardware[h].solid[b])) {
            problem(item, where, "two pieces of \"" + hardware[h].id + "\" overlap");
          }
        }
      }
      for (std::size_t g = 0; g < h; ++g) {
        if (overlap(hardware[h].solid, hardware[g].solid)) {
          problem(item, where, "\"" + hardware[h].id + "\" runs into \"" + hardware[g].id + "\"");
        }
      }
    }
    if (!problems_.empty()) return;
    for (const Hardware& piece : hardware) {
      for (const std::size_t p : piece.panels) {
        for (const Box& hole : piece.solid) panels[p].solid = subtract(panels[p].solid, hole);
      }
    }
    std::vector<bool> reached(panels.size(), false);
    std::vector<std::size_t> open{0};
    reached[0] = true;
    while (!open.empty()) {
      const std::size_t current = open.back();
      open.pop_back();
      for (std::size_t other = 0; other < panels.size(); ++other) {
        if (reached[other] || !touch(panels[current].body, panels[other].body)) continue;
        reached[other] = true;
        open.push_back(other);
      }
    }
    for (std::size_t p = 0; p < panels.size(); ++p) {
      if (panels[p].solid.empty()) {
        problem(panelItems[p], element("panels", p),
                "the holes leave nothing of " + quoted(panels[p]));
      } else if (!reached[p]) {
        problem(panelItems[p], element("panels", p),
                quoted(panels[p]) + " does not touch the rest of the furniture");
      }
    }
  }

  Furniture furniture_;
  Values values_;
  std::vector<Problem> problems_;
};

}  // namespace

Furniture loadDesign(std::string_view text, const std::vector<Setting>& settings) {
  try {
    return Loader().load(parseJson(text), settings);
  } catch (const JsonError& error) {
    throw DesignError{{{error.line, "", error.message}}};
  }
}

}  // namespace hexkey
