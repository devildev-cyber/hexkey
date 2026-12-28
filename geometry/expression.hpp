// Whole-number formulas such as "width - 2 * side", used in place of a length.
#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <string_view>

namespace hexkey {

using Values = std::map<std::string, std::int64_t, std::less<>>;

struct ExpressionError {
  std::string message;
};

/// Compute a formula. A division that leaves a remainder is an error, never rounded.
std::int64_t evaluate(std::string_view formula, const Values& values);

}  // namespace hexkey
