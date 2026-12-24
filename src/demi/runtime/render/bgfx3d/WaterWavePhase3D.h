#pragma once

#include "demi/runtime/scene/model/SceneTypes.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

namespace demi::runtime::render {
// Match the two fixed ripple directions/frequencies in fs_demi_water.sc.
// Reduce the patch offset in double precision before interpolation: evaluating
// trigonometry at a 240 km terrain coordinate loses visible phase precision.
inline std::array<float, 2> waterWavePhaseOffsets3D(Vec2 origin,
                                                    float wavelength) {
  const double period = 2 * std::numbers::pi_v<double>;
  const double frequency = period / std::max(double(wavelength), .0001);
  return {float(std::remainder(double(origin.x) * frequency, period)),
          float(std::remainder((double(origin.x) * .6 + double(origin.y) * .8) *
                                   frequency * 1.73,
                               period))};
}
} // namespace demi::runtime::render
