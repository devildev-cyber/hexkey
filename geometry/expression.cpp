#include "geometry/expression.hpp"

#include <cctype>
#include <charconv>

namespace hexkey {

namespace {

constexpr std::int64_t kLimit = 1'000'000'000;
constexpr int kMaxDepth = 32;

class Parser {
 public:
  Parser(std::string_view text, const Values& values) : text_(text), values_(values) {}

  std::int64_t run() {
    const std::int64_t result = sum(0);
    if (peek() != '\0') fail(std::string("unexpected '") + peek() + "'");
    return result;
  }

 private:
  [[noreturn]] void fail(const std::string& why) const {
    throw ExpressionError{"\"" + std::string(text_) + "\": " + why};
  }

  char peek() {
    while (at_ < text_.size() && text_[at_] == ' ') ++at_;
    return at_ < text_.size() ? text_[at_] : '\0';
  }

  std::int64_t checked(std::int64_t value) const {
    if (value > kLimit || value < -kLimit) fail("the result is too large");
    return value;
  }

  std::int64_t sum(int depth) {
    std::int64_t total = product(depth);
    for (;;) {
      if (peek() == '+') {
        ++at_;
        total = checked(total + product(depth));
      } else if (peek() == '-') {
        ++at_;
        total = checked(total - product(depth));
      } else {
        return total;
      }
    }
  }

  std::int64_t product(int depth) {
    std::int64_t total = atom(depth);
    for (;;) {
      if (peek() == '*') {
        ++at_;
        total = checked(total * atom(depth));
      } else if (peek() == '/') {
        ++at_;
        const std::int64_t by = atom(depth);
        if (by == 0) fail("division by zero");
        if (total % by != 0) {
          fail(std::to_string(total) + " / " + std::to_string(by) + " is not a whole number");
        }
        total /= by;
      } else {
        return total;
      }
    }
  }

  std::int64_t atom(int depth) {
    if (depth > kMaxDepth) fail("too many brackets");
    const char c = peek();
    if (c == '-') {
      ++at_;
      return -atom(depth + 1);
    }
    if (c == '(') {
      ++at_;
      const std::int64_t inner = sum(depth + 1);
      if (peek() != ')') fail("a closing bracket is missing");
      ++at_;
      return inner;
    }
    const std::size_t start = at_;
    if (std::isdigit(static_cast<unsigned char>(c)) != 0) {
      while (at_ < text_.size() && std::isdigit(static_cast<unsigned char>(text_[at_])) != 0) ++at_;
      std::int64_t number = 0;
      const auto [end, error] = std::from_chars(text_.data() + start, text_.data() + at_, number);
      if (error != std::errc{} || end != text_.data() + at_) fail("a number is too large");
      return checked(number);
    }
    if (c >= 'a' && c <= 'z') {
      while (at_ < text_.size() &&
             (std::isalnum(static_cast<unsigned char>(text_[at_])) != 0 || text_[at_] == '_')) {
        ++at_;
      }
      const std::string_view name = text_.substr(start, at_ - start);
      const auto it = values_.find(name);
      if (it == values_.end()) fail("\"" + std::string(name) + "\" is not a known size");
      return it->second;
    }
    if (c == '\0') fail("the formula ends too early");
    fail(std::string("unexpected '") + c + "'");
  }

  std::string_view text_;
  const Values& values_;
  std::size_t at_ = 0;
};

}  // namespace

std::int64_t evaluate(std::string_view formula, const Values& values) {
  return Parser(formula, values).run();
}

}  // namespace hexkey
