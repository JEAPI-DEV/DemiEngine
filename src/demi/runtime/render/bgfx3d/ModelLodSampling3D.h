#pragma once

#include "demi/runtime/geometry/MeshDeformation3D.h"
#include "demi/runtime/render/bgfx3d/SceneVisibility3D.h"
#include "demi/runtime/scene/components/3dcomponents/AnimationPlayer3DComponent.h"
#include "demi/runtime/scene/components/3dcomponents/Dentable3DComponent.h"
#include "demi/runtime/scene/components/3dcomponents/MeshRendererComponent.h"
#include "demi/runtime/scene/components/3dcomponents/SurfaceRelief3DComponent.h"
#include "demi/runtime/scene/model/Entity.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <optional>
#include <string>

namespace demi::runtime::render {

inline std::uint16_t effectiveModelLodPixelHeight3D(
    const BgfxCameraFrame3D &camera,
    std::optional<std::uint16_t> authoredTargetHeight = std::nullopt) {
  if (authoredTargetHeight) {
    return *authoredTargetHeight;
  }
  if (camera.viewportHeight == 0 || !std::isfinite(camera.camera.renderScale)) {
    return 0;
  }
  const float height =
      camera.viewportHeight * std::clamp(camera.camera.renderScale, 0.25F, 2.F);
  return static_cast<std::uint16_t>(
      std::clamp(std::lround(height), 1L, static_cast<long>(UINT16_MAX)));
}

// This equates sampling footprints, not geometric or alpha-coverage errors.
// Authored LOD distance thresholds carry no maximum-deviation guarantee.
inline float shadowModelLodDistanceFloor3D(float worldUnitsPerShadowTexel,
                                           const BgfxCameraFrame3D &mainCamera,
                                           std::uint16_t effectivePixelHeight) {
  if (!mainCamera.camera.perspective || effectivePixelHeight == 0 ||
      !std::isfinite(worldUnitsPerShadowTexel) ||
      worldUnitsPerShadowTexel <= 0 || !std::isfinite(mainCamera.camera.fov) ||
      mainCamera.camera.fov <= 0 || mainCamera.camera.fov >= 180) {
    return 0;
  }
  const float tangent =
      std::tan(mainCamera.camera.fov * std::numbers::pi_v<float> / 360.F);
  const float floor =
      worldUnitsPerShadowTexel * effectivePixelHeight / (2.F * tangent);
  return std::isfinite(floor) ? floor : 0;
}

inline float staticShadowModelLodFloor3D(const VisibleMesh3D &draw,
                                         const BgfxCameraFrame3D &frame,
                                         bool shadowPass) {
  if (!shadowPass || !(frame.shadowModelLodDistanceFloor > 0)) {
    return 0;
  }
  const auto *mesh = draw.preparedSource
                         ? draw.preparedSource->mesh
                         : draw.entity->component<MeshRendererComponent>();
  if (mesh == nullptr || mesh->model.empty() || !mesh->vertices.empty()) {
    return 0;
  }
  if (const auto *source = draw.preparedSource) {
    if (source->animation || source->dentable || source->relief ||
        !source->dents.empty()) {
      return 0;
    }
  } else if (draw.entity->hasComponent<AnimationPlayer3DComponent>() ||
             draw.entity->hasComponent<Dentable3DComponent>() ||
             draw.entity->hasComponent<SurfaceRelief3DComponent>() ||
             !entityMeshDents3D(*draw.entity).empty()) {
    return 0;
  }
  return frame.shadowModelLodDistanceFloor;
}

struct ModelLodGeometrySelection3D {
  const std::string *model = nullptr;
  // Optional outgoing LOD kept visible during the short transition after a
  // switch. `blend` is the primary model's coverage in [0, 1]; the outgoing
  // model receives 1 - blend with a complementary screen-space dither mask.
  const std::string *blendModel = nullptr;
  bool isCulled = false;
  int level = 0;
  float blend = 0.0F;
};

// A persistent low-model stream can own only the settled cohort. Shadows
// switch discretely and may reach that model through their sampling floor.
inline float settledLowModelDistance3D(const MeshRendererComponent &mesh,
                                        bool shadowPass, float shadowDistanceFloor = 0) {
  if (shadowPass) {
    const bool floorSelectsLow = std::isfinite(shadowDistanceFloor) && shadowDistanceFloor > 0 &&
                                shadowDistanceFloor >= mesh.lowLodDistance;
    return floorSelectsLow ? 0.F : mesh.lowLodDistance;
  }
  return mesh.lowLodDistance + mesh.lowLodDistance * .15F;
}

inline ModelLodGeometrySelection3D
selectModelLodGeometry3D(const MeshRendererComponent &mesh, Vec3 position,
                         Vec3 camera, bool preserveHigh,
                         float shadowDistanceFloor = 0) {
  const float x = position.x - camera.x;
  const float y = position.y - camera.y;
  const float z = position.z - camera.z;
  const float actualSquaredDistance = x * x + y * y + z * z;
  // Sampling resolution must never change authored distance culling.
  if (mesh.cullDistance > 0 &&
      actualSquaredDistance >= mesh.cullDistance * mesh.cullDistance) {
    return {.model = &mesh.model, .isCulled = true};
  }
  ModelLodGeometrySelection3D selected{.model = &mesh.model};
  if (preserveHigh) {
    return selected;
  }
  float detailSquaredDistance = actualSquaredDistance;
  if (std::isfinite(shadowDistanceFloor) && shadowDistanceFloor > 0) {
    detailSquaredDistance = std::max(detailSquaredDistance,
                                     shadowDistanceFloor * shadowDistanceFloor);
  }
  const auto reached = [&](float threshold) {
    return threshold > 0 && detailSquaredDistance >= threshold * threshold;
  };
  if (!mesh.lowLodModel.empty() && reached(mesh.lowLodDistance)) {
    selected = {.model = &mesh.lowLodModel, .level = 2};
  } else if (!mesh.mediumLodModel.empty() && reached(mesh.mediumLodDistance)) {
    selected = {.model = &mesh.mediumLodModel, .level = 1};
  }
  if (selected.level == 0 || shadowDistanceFloor > 0.0F) {
    return selected;
  }
  // Crossfade over a short distance band after each switch so the geometric
  // change is a dithered dissolve rather than a visible pop.
  const float distance = std::sqrt(actualSquaredDistance);
  const float threshold = selected.level == 2 ? mesh.lowLodDistance
                                               : mesh.mediumLodDistance;
  float band = threshold * 0.15F;
  if (selected.level == 1 && !mesh.lowLodModel.empty() &&
      mesh.lowLodDistance > threshold) {
    band = std::min(band, (mesh.lowLodDistance - threshold) * 0.5F);
  }
  if (band <= 0.0F || distance >= threshold + band) {
    return selected;
  }
  const std::string *outgoing = &mesh.model;
  if (selected.level == 2 && !mesh.mediumLodModel.empty() &&
      mesh.mediumLodDistance > 0.0F &&
      mesh.mediumLodDistance < mesh.lowLodDistance) {
    outgoing = &mesh.mediumLodModel;
  }
  if (outgoing->empty() || *outgoing == *selected.model) {
    return selected;
  }
  selected.blendModel = outgoing;
  selected.blend = std::clamp((distance - threshold) / band, 0.0F, 1.0F);
  return selected;
}

} // namespace demi::runtime::render
