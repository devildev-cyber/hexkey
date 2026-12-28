// A small strict JSON reader that remembers where every value was, and a writer.
#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace hexkey {

struct Json {
  using Array = std::vector<Json>;
  using Object = std::vector<std::pair<std::string, Json>>;

  std::variant<std::nullptr_t, bool, std::int64_t, std::string, Array, Object> value{nullptr};
  int line = 0;

  Json() = default;
  Json(std::nullptr_t) {}
  Json(bool b) : value(b) {}
  Json(int n) : value(std::int64_t{n}) {}
  Json(std::int64_t n) : value(n) {}
  Json(const char* s) : value(std::string(s)) {}
  Json(std::string s) : value(std::move(s)) {}
  Json(Array a) : value(std::move(a)) {}
  Json(Object o) : value(std::move(o)) {}

  const Array* array() const { return std::get_if<Array>(&value); }
  const Object* object() const { return std::get_if<Object>(&value); }
  const std::string* string() const { return std::get_if<std::string>(&value); }
  const std::int64_t* integer() const { return std::get_if<std::int64_t>(&value); }

  /// The value of a key, or null when this is not an object or has no such key.
  const Json* find(std::string_view key) const;
  /// What a person would call this kind of value.
  const char* kind() const;
};

struct JsonError {
  int line;
  std::string message;
};

/// Read one JSON document. Rejects repeated keys, fractions and anything after the document.
Json parseJson(std::string_view text);

std::string writeJson(const Json& json);

}  // namespace hexkey
