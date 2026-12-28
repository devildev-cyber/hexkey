// Pages made of polygons, lines and text, written as SVG for the screen or as one PDF for print.
#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace hexkey {

/// A place on a page in points (1/72 inch), counted from the top left corner.
struct Spot {
  double x = 0;
  double y = 0;
};

struct Color {
  int red = 0;
  int green = 0;
  int blue = 0;
};

struct Area {
  std::vector<Spot> points;
  Color fill;
  /// An outline in the same colour hides the hairlines that viewers show between neighbours.
  bool seal = false;
};

struct Stroke {
  std::vector<Spot> points;
  double width = 1;
  Color color;
  bool dashed = false;
};

enum class Align : std::uint8_t { Left, Middle, Right };

struct Text {
  Spot at;
  std::string text;
  double size = 10;
  bool bold = false;
  Align align = Align::Left;
  Color color;
};

using Shape = std::variant<Area, Stroke, Text>;

struct Page {
  double width = 595;
  double height = 842;
  /// What the page shows, for people who cannot see it.
  std::string description;
  std::vector<Shape> shapes;
};

/// The width of a text in points, from the standard measurements of Helvetica.
double textWidth(std::string_view text, double size, bool bold);

/// Split a text into lines that fit. A single word that is too long is cut and ends with "...".
std::vector<std::string> wrapText(const std::string& text, double size, bool bold, double width);

std::string toSvg(const Page& page);
std::string toPdf(const std::vector<Page>& pages, const std::string& title);

}  // namespace hexkey
