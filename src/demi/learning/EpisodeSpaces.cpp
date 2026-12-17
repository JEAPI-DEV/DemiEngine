#include "demi/learning/EpisodeSpaces.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <string>

namespace demi::learning {
namespace {
using Json = nlohmann::json;

[[noreturn]] void invalid() {
  throw std::invalid_argument(
      "Value does not match its declared episode space.");
}

void box(const Json &value, const Json &shape, std::size_t axis,
         const Json *low, const Json *high, std::string_view dtype) {
  if (axis == shape.size()) {
    if (!value.is_number()) {
      invalid();
    }
    const auto typed = [dtype](const Json &number) {
      const double raw = number.get<double>();
      return dtype == "float32" ? static_cast<double>(static_cast<float>(raw))
                                : raw;
    };
    const double number = typed(value);
    const bool integral = dtype.starts_with("int") || dtype.starts_with("uint");
    if (!std::isfinite(number) || (integral && std::floor(number) != number) ||
        (dtype == "uint8" && (number < 0 || number > 255)) ||
        (dtype == "int32" &&
         (number < -2147483648.0 || number > 2147483647.0)) ||
        (dtype == "int64" && value.is_number_unsigned() &&
         value.get<std::uint64_t>() >
             static_cast<std::uint64_t>(
                 std::numeric_limits<std::int64_t>::max())) ||
        (dtype == "int64" && value.is_number_float() &&
         (number < -9223372036854775808.0 ||
          number >= 9223372036854775808.0)) ||
        (dtype == "float32" &&
         std::abs(number) > std::numeric_limits<float>::max()) ||
        (low && (!low->is_number() || number < typed(*low))) ||
        (high && (!high->is_number() || number > typed(*high)))) {
      invalid();
    }
    return;
  }
  if (!shape[axis].is_number_unsigned() && !shape[axis].is_number_integer()) {
    invalid();
  }
  const auto count = shape[axis].get<std::int64_t>();
  if (count < 0 || !value.is_array() ||
      value.size() != static_cast<std::size_t>(count) ||
      (low && low->is_array() && low->size() != value.size()) ||
      (high && high->is_array() && high->size() != value.size())) {
    invalid();
  }
  for (std::size_t index = 0; index < value.size(); ++index) {
    box(value[index], shape, axis + 1,
        low && low->is_array() ? &(*low)[index] : low,
        high && high->is_array() ? &(*high)[index] : high, dtype);
  }
}
} // namespace

void validateEpisodeValue(const Json &space, const Json &value,
                          const std::string_view ignoredImageKey) {
  std::string type = space.at("type").get<std::string>();
  std::ranges::transform(type, type.begin(), [](unsigned char c) {
    return static_cast<char>(std::tolower(c));
  });
  if (type == "dict") {
    const auto &children = space.at("spaces");
    if (!children.is_object() || !value.is_object()) {
      invalid();
    }
    for (const auto &[name, child] : children.items()) {
      if (name != ignoredImageKey) {
        if (!value.contains(name)) {
          invalid();
        }
        validateEpisodeValue(child, value[name]);
      }
    }
    for (const auto &[name, unused] : value.items()) {
      (void)unused;
      if (!children.contains(name) || name == ignoredImageKey) {
        invalid();
      }
    }
  } else if (type == "discrete") {
    if (!space.at("n").is_number_integer()) {
      invalid();
    }
    const auto count = space.at("n").get<std::int64_t>();
    if (count <= 0 || !value.is_number_integer() ||
        value.get<std::int64_t>() < 0 || value.get<std::int64_t>() >= count) {
      invalid();
    }
  } else if (type == "multidiscrete") {
    const auto &counts = space.at("nvec");
    if (!counts.is_array() || !value.is_array() ||
        counts.size() != value.size()) {
      invalid();
    }
    for (std::size_t index = 0; index < counts.size(); ++index) {
      validateEpisodeValue({{"type", "discrete"}, {"n", counts[index]}},
                           value[index]);
    }
  } else if (type == "box") {
    const auto &shape = space.at("shape");
    if (!shape.is_array()) {
      invalid();
    }
    const auto low = space.find("low");
    const auto high = space.find("high");
    const auto dtype = space.value("dtype", "float32");
    if (dtype != "float32" && dtype != "float64" && dtype != "uint8" &&
        dtype != "int32" && dtype != "int64") {
      throw std::invalid_argument("Unsupported episode Box dtype: " + dtype);
    }
    box(value, shape, 0, low == space.end() ? nullptr : &*low,
        high == space.end() ? nullptr : &*high, dtype);
  } else {
    throw std::invalid_argument("Unsupported episode space: " + type);
  }
}
} // namespace demi::learning
