// Results as JSON for other programs, and as sentences for people.
#pragma once

#include <string>

#include "geometry/design.hpp"
#include "geometry/json.hpp"
#include "planner/planner.hpp"

namespace hexkey {

/// The plan by itself: everything the checker needs, and nothing about how it was found.
Json planToJson(const Furniture& furniture, const Plan& plan);

struct PlanError {
  std::string message;
};

/// Read a plan back. Throws PlanError when it does not belong to this furniture.
Plan planFromJson(const Furniture& furniture, const Json& json);

/// The furniture as boxes and outlines, for a 3D view.
Json sceneToJson(const Furniture& furniture);

/// A short explanation of the outcome.
std::string describeOutcome(const Furniture& furniture, const Plan& plan);

}  // namespace hexkey
