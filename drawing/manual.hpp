// Lays out the assembly manual: a cover, the parts, and one picture for every step.
#pragma once

#include <vector>

#include "drawing/page.hpp"
#include "geometry/design.hpp"
#include "planner/planner.hpp"

namespace hexkey {

/// What to do in one step, in words, seen from where the reader stands.
std::vector<std::string> describeStep(const Furniture& furniture, const Step& step);

/// Panels of the same shape share a letter, because they can be swapped freely.
struct PartKind {
  std::string letter;
  std::vector<std::size_t> panels;
};
std::vector<PartKind> partKinds(const Furniture& furniture);

/// How far the new panel of a step is drawn from its place, along the side it comes from.
Unit drawnDistance(const Furniture& furniture, const std::vector<std::size_t>& placed,
                   std::size_t panel, Side from);

std::vector<Page> drawManual(const Furniture& furniture, const Plan& plan);

}  // namespace hexkey
