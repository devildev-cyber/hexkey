#include "drawing/page.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>

namespace hexkey {

namespace {

// Widths of the characters 32 to 126 in thousandths of the text size.
constexpr std::array<int, 95> kRegular{
    278, 278, 355, 556, 556, 889, 667, 191, 333, 333, 389, 584, 278, 333,  278, 278, 556, 556, 556,
    556, 556, 556, 556, 556, 556, 556, 278, 278, 584, 584, 584, 556, 1015, 667, 667, 722, 722, 667,
    611, 778, 722, 278, 500, 667, 556, 833, 722, 778, 667, 778, 722, 667,  611, 722, 667, 944, 667,
    667, 611, 278, 278, 278, 469, 556, 333, 556, 556, 500, 556, 556, 278,  556, 556, 222, 222, 500,
    222, 833, 556, 556, 556, 556, 333, 500, 278, 556, 500, 722, 500, 500,  500, 334, 260, 334, 584};
constexpr std::array<int, 95> kBold{
    278, 333, 474, 556, 556, 889, 722, 238, 333, 333, 389, 584, 278, 333, 278, 278, 556, 556, 556,
    556, 556, 556, 556, 556, 556, 556, 333, 333, 584, 584, 584, 611, 975, 722, 722, 722, 722, 667,
    611, 778, 722, 278, 556, 722, 611, 833, 722, 778, 667, 778, 722, 667, 611, 722, 667, 944, 667,
    667, 611, 333, 278, 333, 584, 556, 333, 556, 611, 556, 611, 556, 333, 611, 611, 278, 278, 556,
    278, 889, 611, 611, 611, 611, 389, 556, 333, 611, 556, 778, 556, 556, 500, 389, 280, 389, 584};

/// The characters of a UTF-8 text. Broken bytes become question marks.
std::vector<char32_t> characters(std::string_view text) {
  std::vector<char32_t> result;
  for (std::size_t i = 0; i < text.size();) {
    const auto first = static_cast<unsigned char>(text[i]);
    const std::size_t size = first < 0x80 ? 1 : first >= 0xF0 ? 4 : first >= 0xE0 ? 3 : 2;
    char32_t code = size == 1 ? first : first & (0xFFU >> (size + 1));
    bool good = (first < 0x80 || first >= 0xC2) && first <= 0xF4 && i + size <= text.size();
    for (std::size_t k = 1; good && k < size; ++k) {
      const auto next = static_cast<unsigned char>(text[i + k]);
      good = (next & 0xC0) == 0x80;
      code = (code << 6) | (next & 0x3FU);
    }
    result.push_back(good ? code : U'?');
    i += good ? size : 1;
  }
  return result;
}

int characterWidth(char32_t code, bool bold) {
  if (code >= 32 && code <= 126) return (bold ? kBold : kRegular)[code - 32];
  if (code == 0xD7) return 584;  // the multiplication sign
  return bold ? 611 : 556;
}

std::string number(double value) {
  std::array<char, 32> buffer{};
  std::snprintf(buffer.data(), buffer.size(), "%.2f", value);
  std::string text = buffer.data();
  while (text.back() == '0') text.pop_back();
  if (text.back() == '.') text.pop_back();
  return text == "-0" ? "0" : text;
}

std::string hexColor(const Color& color) {
  std::array<char, 16> buffer{};
  std::snprintf(buffer.data(), buffer.size(), "#%02x%02x%02x", static_cast<unsigned>(color.red),
                static_cast<unsigned>(color.green), static_cast<unsigned>(color.blue));
  return buffer.data();
}

std::string escapeXml(std::string_view text) {
  std::string result;
  for (const char c : text) {
    switch (c) {
      case '&':
        result += "&amp;";
        break;
      case '<':
        result += "&lt;";
        break;
      case '>':
        result += "&gt;";
        break;
      case '"':
        result += "&quot;";
        break;
      default:
        result += static_cast<unsigned char>(c) < 0x20 ? ' ' : c;
    }
  }
  return result;
}

std::string pathOf(const std::vector<Spot>& points) {
  std::string path;
  for (std::size_t i = 0; i < points.size(); ++i) {
    path += (i == 0 ? "M" : "L") + number(points[i].x) + " " + number(points[i].y);
  }
  return path;
}

class SvgWriter {
 public:
  std::string out;

  void operator()(const Area& area) {
    out += "<path d=\"" + pathOf(area.points) + "Z\" fill=\"" + hexColor(area.fill) + "\"";
    if (area.seal) out += " stroke=\"" + hexColor(area.fill) + "\" stroke-width=\"0.4\"";
    out += "/>";
  }

  void operator()(const Stroke& stroke) {
    out += "<path d=\"" + pathOf(stroke.points) + "\" fill=\"none\" stroke=\"" +
           hexColor(stroke.color) + "\" stroke-width=\"" + number(stroke.width) + "\"";
    if (stroke.dashed) out += " stroke-dasharray=\"3 2.5\"";
    out += "/>";
  }

  void operator()(const Text& text) {
    constexpr std::array<const char*, 3> kAnchors{"start", "middle", "end"};
    out += "<text x=\"" + number(text.at.x) + "\" y=\"" + number(text.at.y) + "\" font-size=\"" +
           number(text.size) + "\" text-anchor=\"" +
           kAnchors[static_cast<std::size_t>(text.align)] + "\" fill=\"" + hexColor(text.color) +
           "\"";
    if (text.bold) out += " font-weight=\"bold\"";
    out += ">" + escapeXml(text.text) + "</text>";
  }
};

std::string pdfColor(const Color& color, const char* command) {
  return number(color.red / 255.0) + " " + number(color.green / 255.0) + " " +
         number(color.blue / 255.0) + " " + command + "\n";
}

/// Text for a PDF string in the WinAnsi encoding, which covers Western European languages.
std::string pdfString(std::string_view text) {
  std::string result = "(";
  for (const char32_t code : characters(text)) {
    if (code == '(' || code == ')' || code == '\\') {
      result += '\\';
      result += static_cast<char>(code);
    } else if (code >= 32 && code <= 126) {
      result += static_cast<char>(code);
    } else if (code >= 0xA0 && code <= 0xFF) {
      std::array<char, 8> buffer{};
      std::snprintf(buffer.data(), buffer.size(), "\\%03o", static_cast<unsigned>(code));
      result += buffer.data();
    } else {
      result += '?';
    }
  }
  return result + ")";
}

class PdfWriter {
 public:
  explicit PdfWriter(double height) : height_(height) {}
  std::string out;

  void operator()(const Area& area) {
    out += pdfColor(area.fill, "rg");
    if (area.seal) out += pdfColor(area.fill, "RG") + "0.4 w [] 0 d\n";
    path(area.points);
    out += area.seal ? "b\n" : "h f\n";
  }

  void operator()(const Stroke& stroke) {
    out += pdfColor(stroke.color, "RG") + number(stroke.width) + " w " +
           (stroke.dashed ? "[3 2.5]" : "[]") + " 0 d\n";
    path(stroke.points);
    out += "S\n";
  }

  void operator()(const Text& text) {
    const double width = textWidth(text.text, text.size, text.bold);
    const double x = text.at.x - width * static_cast<double>(text.align) / 2;
    out += pdfColor(text.color, "rg") + "BT /" + (text.bold ? "B" : "R") + " " + number(text.size) +
           " Tf " + number(x) + " " + number(height_ - text.at.y) + " Td " + pdfString(text.text) +
           " Tj ET\n";
  }

 private:
  void path(const std::vector<Spot>& points) {
    for (std::size_t i = 0; i < points.size(); ++i) {
      out += number(points[i].x) + " " + number(height_ - points[i].y) + (i == 0 ? " m " : " l ");
    }
  }

  double height_;
};

}  // namespace

double textWidth(std::string_view text, double size, bool bold) {
  double total = 0;
  for (const char32_t code : characters(text)) total += characterWidth(code, bold);
  return total * size / 1000;
}

std::vector<std::string> wrapText(const std::string& text, double size, bool bold, double width) {
  std::vector<std::string> lines;
  std::string line;
  std::size_t at = 0;
  while (at < text.size()) {
    const std::size_t space = std::min(text.find(' ', at), text.size());
    std::string word = text.substr(at, space - at);
    at = space + 1;
    if (word.empty()) continue;
    const std::string longer = line.empty() ? word : line + " " + word;
    if (textWidth(longer, size, bold) <= width) {
      line = longer;
      continue;
    }
    if (!line.empty()) lines.push_back(line);
    if (textWidth(word, size, bold) > width) {
      while (!word.empty() && textWidth(word + "...", size, bold) > width) {
        // Remove one whole character, which can take several bytes.
        unsigned char removed = 0;
        do {
          removed = static_cast<unsigned char>(word.back());
          word.pop_back();
        } while (!word.empty() && (removed & 0xC0) == 0x80);
      }
      word += "...";
    }
    line = word;
  }
  if (!line.empty()) lines.push_back(line);
  return lines;
}

std::string toSvg(const Page& page) {
  SvgWriter writer;
  writer.out = "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 " + number(page.width) +
               " " + number(page.height) + "\" role=\"img\" aria-label=\"" +
               escapeXml(page.description) +
               "\" font-family=\"Helvetica, Arial, 'Liberation Sans', sans-serif\" "
               "stroke-linecap=\"round\" stroke-linejoin=\"round\">";
  writer(Area{{{0, 0}, {page.width, 0}, {page.width, page.height}, {0, page.height}},
              {255, 255, 255},
              false});
  for (const Shape& shape : page.shapes) std::visit(writer, shape);
  return writer.out + "</svg>";
}

std::string toPdf(const std::vector<Page>& pages, const std::string& title) {
  std::string file = "%PDF-1.4\n%\xE2\xE3\xCF\xD3\n";
  std::vector<std::size_t> offsets;
  const auto object = [&](const std::string& content) {
    offsets.push_back(file.size());
    file += std::to_string(offsets.size()) + " 0 obj\n" + content + "\nendobj\n";
  };
  // Objects 1 to 5 are fixed. Each page then takes two: the page and its drawing.
  std::string kids;
  for (std::size_t i = 0; i < pages.size(); ++i) kids += std::to_string(6 + 2 * i) + " 0 R ";
  object("<< /Type /Catalog /Pages 2 0 R >>");
  object("<< /Type /Pages /Count " + std::to_string(pages.size()) + " /Kids [" + kids + "] >>");
  for (const char* font : {"Helvetica", "Helvetica-Bold"}) {
    object(std::string("<< /Type /Font /Subtype /Type1 /BaseFont /") + font +
           " /Encoding /WinAnsiEncoding >>");
  }
  object("<< /Title " + pdfString(title) + " /Producer (Hexkey) >>");
  for (std::size_t i = 0; i < pages.size(); ++i) {
    PdfWriter writer(pages[i].height);
    writer.out = "1 J 1 j\n";
    for (const Shape& shape : pages[i].shapes) std::visit(writer, shape);
    object("<< /Type /Page /Parent 2 0 R /MediaBox [0 0 " + number(pages[i].width) + " " +
           number(pages[i].height) + "] /Resources << /Font << /R 3 0 R /B 4 0 R >> >> /Contents " +
           std::to_string(7 + 2 * i) + " 0 R >>");
    object("<< /Length " + std::to_string(writer.out.size()) + " >>\nstream\n" + writer.out +
           "endstream");
  }
  const std::size_t table = file.size();
  file += "xref\n0 " + std::to_string(offsets.size() + 1) + "\n0000000000 65535 f \n";
  for (const std::size_t offset : offsets) {
    std::array<char, 32> line{};
    std::snprintf(line.data(), line.size(), "%010zu 00000 n \n", offset);
    file += line.data();
  }
  return file + "trailer\n<< /Size " + std::to_string(offsets.size() + 1) +
         " /Root 1 0 R /Info 5 0 R >>\nstartxref\n" + std::to_string(table) + "\n%%EOF\n";
}

}  // namespace hexkey
