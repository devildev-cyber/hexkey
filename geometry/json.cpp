#include "geometry/json.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <cstdio>

namespace hexkey {

const Json* Json::find(std::string_view key) const {
  const Object* members = object();
  if (members == nullptr) return nullptr;
  const auto it = std::find_if(members->begin(), members->end(),
                               [&](const auto& member) { return member.first == key; });
  return it == members->end() ? nullptr : &it->second;
}

const char* Json::kind() const {
  switch (value.index()) {
    case 0:
      return "null";
    case 1:
      return "true or false";
    case 2:
      return "a number";
    case 3:
      return "a text";
    case 4:
      return "a list";
    default:
      return "an object";
  }
}

namespace {

constexpr int kMaxDepth = 32;

class Reader {
 public:
  explicit Reader(std::string_view text) : text_(text) {}

  Json document() {
    Json result = value(0);
    space();
    if (at_ < text_.size()) fail("there is more text after the end of the document");
    return result;
  }

 private:
  [[noreturn]] void fail(const std::string& message) const { throw JsonError{line_, message}; }

  char peek() const { return at_ < text_.size() ? text_[at_] : '\0'; }

  void space() {
    while (at_ < text_.size()) {
      const char c = text_[at_];
      if (c == '\n') ++line_;
      if (c != ' ' && c != '\t' && c != '\n' && c != '\r') return;
      ++at_;
    }
  }

  bool take(char c) {
    if (peek() != c) return false;
    ++at_;
    return true;
  }

  Json value(int depth) {
    if (depth > kMaxDepth) fail("the document is nested too deeply");
    space();
    const int line = line_;
    Json result;
    const char c = peek();
    if (c == '{') {
      result = object(depth);
    } else if (c == '[') {
      result = array(depth);
    } else if (c == '"') {
      result = Json(string());
    } else if (c == '-' || (c >= '0' && c <= '9')) {
      result = number();
    } else if (word("true")) {
      result = Json(true);
    } else if (word("false")) {
      result = Json(false);
    } else if (word("null")) {
      result = Json(nullptr);
    } else if (at_ >= text_.size()) {
      fail("the document ends too early");
    } else {
      fail("expected a value here");
    }
    result.line = line;
    return result;
  }

  bool word(std::string_view expected) {
    if (text_.substr(at_, expected.size()) != expected) return false;
    at_ += expected.size();
    return true;
  }

  Json object(int depth) {
    ++at_;
    Json::Object members;
    space();
    if (take('}')) return Json(std::move(members));
    for (;;) {
      space();
      if (peek() != '"') fail("expected a name in double quotes");
      std::string key = string();
      const bool repeated = std::any_of(members.begin(), members.end(),
                                        [&](const auto& member) { return member.first == key; });
      if (repeated) fail("\"" + key + "\" appears twice in the same object");
      space();
      if (!take(':')) fail("expected ':' after \"" + key + "\"");
      members.emplace_back(std::move(key), value(depth + 1));
      space();
      if (take('}')) return Json(std::move(members));
      if (!take(',')) fail("expected ',' or '}'");
    }
  }

  Json array(int depth) {
    ++at_;
    Json::Array items;
    space();
    if (take(']')) return Json(std::move(items));
    for (;;) {
      items.push_back(value(depth + 1));
      space();
      if (take(']')) return Json(std::move(items));
      if (!take(',')) fail("expected ',' or ']'");
    }
  }

  Json number() {
    const std::size_t start = at_;
    take('-');
    while (peek() >= '0' && peek() <= '9') ++at_;
    if (peek() == '.' || peek() == 'e' || peek() == 'E') {
      fail("numbers must be whole; lengths count tenths of a millimetre, so 12.5 mm is 125");
    }
    const std::string_view digits = text_.substr(start, at_ - start);
    const std::size_t first = digits.starts_with('-') ? 1 : 0;
    if (digits.size() > first + 1 && digits[first] == '0') fail("a number cannot start with 0");
    std::int64_t number = 0;
    const auto [end, error] = std::from_chars(digits.data(), digits.data() + digits.size(), number);
    if (error != std::errc{} || end != digits.data() + digits.size()) {
      fail("this number cannot be read");
    }
    return Json(number);
  }

  unsigned hex4() {
    unsigned code = 0;
    const std::string_view digits = text_.substr(at_, 4);
    const auto [end, error] =
        std::from_chars(digits.data(), digits.data() + digits.size(), code, 16);
    if (digits.size() != 4 || error != std::errc{} || end != digits.data() + 4) {
      fail("\\u needs four hexadecimal digits");
    }
    at_ += 4;
    return code;
  }

  static void append(std::string& out, unsigned code) {
    if (code < 0x80) {
      out += static_cast<char>(code);
    } else if (code < 0x800) {
      out += static_cast<char>(0xC0 | (code >> 6));
      out += static_cast<char>(0x80 | (code & 0x3F));
    } else if (code < 0x10000) {
      out += static_cast<char>(0xE0 | (code >> 12));
      out += static_cast<char>(0x80 | ((code >> 6) & 0x3F));
      out += static_cast<char>(0x80 | (code & 0x3F));
    } else {
      out += static_cast<char>(0xF0 | (code >> 18));
      out += static_cast<char>(0x80 | ((code >> 12) & 0x3F));
      out += static_cast<char>(0x80 | ((code >> 6) & 0x3F));
      out += static_cast<char>(0x80 | (code & 0x3F));
    }
  }

  std::string string() {
    ++at_;
    std::string out;
    for (;;) {
      if (at_ >= text_.size()) fail("a text is missing its closing quote");
      const char c = text_[at_++];
      if (c == '"') return out;
      if (static_cast<unsigned char>(c) < 0x20) fail("a text cannot contain a line break or tab");
      if (c != '\\') {
        out += c;
        continue;
      }
      if (at_ >= text_.size()) fail("a text is missing its closing quote");
      switch (text_[at_++]) {
        case '"':
          out += '"';
          break;
        case '\\':
          out += '\\';
          break;
        case '/':
          out += '/';
          break;
        case 'b':
          out += '\b';
          break;
        case 'f':
          out += '\f';
          break;
        case 'n':
          out += '\n';
          break;
        case 'r':
          out += '\r';
          break;
        case 't':
          out += '\t';
          break;
        case 'u': {
          unsigned code = hex4();
          if (code >= 0xD800 && code < 0xDC00 && word("\\u")) {
            const unsigned low = hex4();
            if (low < 0xDC00 || low > 0xDFFF) fail("half of a character pair is missing");
            code = 0x10000 + ((code - 0xD800) << 10) + (low - 0xDC00);
          } else if (code >= 0xD800 && code <= 0xDFFF) {
            fail("half of a character pair is missing");
          }
          append(out, code);
          break;
        }
        default:
          fail("unknown escape after a backslash");
      }
    }
  }

  std::string_view text_;
  std::size_t at_ = 0;
  int line_ = 1;
};

void writeString(std::string& out, const std::string& text) {
  out += '"';
  for (const char c : text) {
    if (c == '"' || c == '\\') {
      out += '\\';
      out += c;
    } else if (static_cast<unsigned char>(c) < 0x20) {
      std::array<char, 8> buffer{};
      std::snprintf(buffer.data(), buffer.size(), "\\u%04x", static_cast<unsigned char>(c));
      out += buffer.data();
    } else {
      out += c;
    }
  }
  out += '"';
}

void write(std::string& out, const Json& json) {
  if (const auto* b = std::get_if<bool>(&json.value)) {
    out += *b ? "true" : "false";
  } else if (const auto* n = json.integer()) {
    out += std::to_string(*n);
  } else if (const auto* s = json.string()) {
    writeString(out, *s);
  } else if (const auto* items = json.array()) {
    out += '[';
    for (std::size_t i = 0; i < items->size(); ++i) {
      if (i > 0) out += ',';
      write(out, (*items)[i]);
    }
    out += ']';
  } else if (const auto* members = json.object()) {
    out += '{';
    for (std::size_t i = 0; i < members->size(); ++i) {
      if (i > 0) out += ',';
      writeString(out, (*members)[i].first);
      out += ':';
      write(out, (*members)[i].second);
    }
    out += '}';
  } else {
    out += "null";
  }
}

}  // namespace

Json parseJson(std::string_view text) {
  return Reader(text).document();
}

std::string writeJson(const Json& json) {
  std::string out;
  write(out, json);
  return out;
}

}  // namespace hexkey
