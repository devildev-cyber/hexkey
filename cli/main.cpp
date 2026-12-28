// hexkey-core: reads a design, plans its assembly and writes the results as files.
#include <charconv>
#include <cstdio>
#include <exception>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
#include <string_view>
#include <vector>

#include "drawing/manual.hpp"
#include "geometry/design.hpp"
#include "planner/planner.hpp"
#include "planner/report.hpp"

namespace {

using namespace hexkey;

constexpr int kFound = 0;
constexpr int kUsage = 2;
constexpr int kBadDesign = 3;
constexpr int kImpossible = 4;
constexpr int kGaveUp = 5;
constexpr std::size_t kMaxFile = 1'000'000;

constexpr const char* kHelp = R"(usage: hexkey-core COMMAND DESIGN [options]

commands:
  check   check the design and print nothing when it is good
  scene   write the parts as boxes and outlines (JSON)
  plan    find an assembly order (JSON)
  manual  draw the manual for a plan as PDF, or as a JSON list of SVG pages

DESIGN is a file, or - to read standard input.

options:
  --set NAME=VALUE     change a parameter, in tenths of a millimetre
  --max-states N       stop looking for a better order after N states
  --time-limit MS      stop looking for a better order after MS milliseconds
  --plan FILE          manual: the plan to draw
  --svg yes            manual: write SVG pages instead of a PDF
  --output FILE        write to FILE instead of standard output

exit status: 0 good, 2 wrong usage, 3 design has problems, 4 impossible, 5 gave up
)";

struct Options {
  std::string command;
  std::string design;
  std::vector<Setting> settings;
  Limits limits;
  std::string output;
  std::string plan;
  bool svg = false;
};

struct UsageError {
  std::string message;
};

template <typename Number>
Number parseNumber(std::string_view text, std::string_view option) {
  Number value{};
  const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
  if (error != std::errc{} || end != text.data() + text.size() || value < 0) {
    throw UsageError{std::string(option) + ": \"" + std::string(text) + "\" is not a whole number"};
  }
  return value;
}

Options parseOptions(const std::vector<std::string>& arguments) {
  Options options;
  std::vector<std::string> plain;
  for (std::size_t i = 0; i < arguments.size(); ++i) {
    const std::string& argument = arguments[i];
    if (!argument.starts_with("--")) {
      plain.push_back(argument);
      continue;
    }
    if (i + 1 >= arguments.size()) throw UsageError{argument + " needs a value"};
    const std::string& value = arguments[++i];
    if (argument == "--set") {
      const std::size_t split = value.find('=');
      if (split == std::string::npos) throw UsageError{"--set needs NAME=VALUE"};
      options.settings.push_back(
          {value.substr(0, split), parseNumber<Unit>(value.substr(split + 1), "--set")});
    } else if (argument == "--max-states") {
      options.limits.states = parseNumber<std::size_t>(value, argument);
    } else if (argument == "--time-limit") {
      options.limits.time = std::chrono::milliseconds{parseNumber<int>(value, argument)};
    } else if (argument == "--plan") {
      options.plan = value;
    } else if (argument == "--svg") {
      if (value != "yes" && value != "no") throw UsageError{"--svg needs yes or no"};
      options.svg = value == "yes";
    } else if (argument == "--output") {
      options.output = value;
    } else {
      throw UsageError{"unknown option " + argument};
    }
  }
  if (plain.size() != 2) throw UsageError{"expected a command and a design"};
  options.command = plain[0];
  options.design = plain[1];
  return options;
}

std::string readAll(const std::string& path) {
  std::string text;
  if (path == "-") {
    text.assign(std::istreambuf_iterator<char>(std::cin), {});
  } else {
    std::ifstream file(path, std::ios::binary);
    if (!file) throw UsageError{"cannot read " + path};
    text.assign(std::istreambuf_iterator<char>(file), {});
  }
  if (text.size() > kMaxFile) throw UsageError{path + " is larger than 1 MB"};
  return text;
}

void writeAll(const std::string& path, const std::string& content) {
  if (path.empty()) {
    std::cout << content;
    std::cout.flush();
    if (!std::cout) throw UsageError{"cannot write the result"};
    return;
  }
  std::ofstream file(path, std::ios::binary);
  file << content;
  file.close();
  if (!file) throw UsageError{"cannot write " + path};
}

int exitCode(Outcome outcome) {
  switch (outcome) {
    case Outcome::Found:
      return kFound;
    case Outcome::Impossible:
      return kImpossible;
    case Outcome::GaveUp:
      return kGaveUp;
  }
  return kGaveUp;
}

int run(const Options& options) {
  if (options.command != "check" && options.command != "scene" && options.command != "plan" &&
      options.command != "manual") {
    throw UsageError{"unknown command " + options.command};
  }
  const Furniture furniture = loadDesign(readAll(options.design), options.settings);
  if (options.command == "check") return kFound;
  if (options.command == "scene") {
    writeAll(options.output, writeJson(sceneToJson(furniture)) + "\n");
    return kFound;
  }
  if (options.command == "manual") {
    if (options.plan.empty()) throw UsageError{"manual needs --plan FILE"};
    const std::vector<Page> pages =
        drawManual(furniture, planFromJson(furniture, parseJson(readAll(options.plan))));
    if (!options.svg) {
      writeAll(options.output, toPdf(pages, furniture.name));
      return kFound;
    }
    Json::Array drawings;
    for (const Page& page : pages) drawings.emplace_back(toSvg(page));
    writeAll(options.output, writeJson(drawings) + "\n");
    return kFound;
  }
  const Plan plan = planAssembly(furniture, options.limits);
  writeAll(options.output, writeJson(planToJson(furniture, plan)) + "\n");
  return exitCode(plan.outcome);
}

}  // namespace

int main(int argc, char** argv) {
  const std::vector<std::string> arguments(argv + 1, argv + argc);
  if (arguments.empty() || arguments[0] == "--help") {
    std::cout << kHelp;
    return arguments.empty() ? kUsage : kFound;
  }
  try {
    return run(parseOptions(arguments));
  } catch (const UsageError& error) {
    std::cerr << "hexkey-core: " << error.message << "\n";
    return kUsage;
  } catch (const PlanError& error) {
    std::cerr << "hexkey-core: " << error.message << "\n";
    return kUsage;
  } catch (const JsonError& error) {
    std::cerr << "hexkey-core: line " << error.line << " of the plan: " << error.message << "\n";
    return kUsage;
  } catch (const DesignError& error) {
    for (const Problem& problem : error.problems) {
      std::cerr << "line " << problem.line << ": ";
      if (!problem.where.empty()) std::cerr << problem.where << ": ";
      std::cerr << problem.message << "\n";
    }
    return kBadDesign;
  } catch (const std::exception& error) {
    std::cerr << "hexkey-core: " << error.what() << "\n";
    return 1;
  }
}
