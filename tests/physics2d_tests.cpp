#include "demi/runtime/physics/Box2DWorldState.h"
#include "demi/runtime/physics/Physics2D.h"
#include "demi/runtime/physics/RadialRaycast2D.h"
#include "demi/runtime/scene/WorldQueries.h"
#include "demi/runtime/scene/components/EngineComponents.h"

#include <chrono>
#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>

#include <box2d/box2d.h>

namespace {

using namespace demi::runtime;

demi::runtime::Entity makePlatform() {
  demi::runtime::Entity platform;
  platform.id = "platform";
  platform.setComponent<Transform2DComponent>(
      demi::runtime::Transform2DComponent{.position = {0.0F, 0.0F}});
  platform.setComponent<Rigidbody2DComponent>(
      demi::runtime::Rigidbody2DComponent{.bodyType = "static",
                                          .gravityScale = 0.0F});
  platform.setComponent<BoxCollider2DComponent>(
      demi::runtime::BoxCollider2DComponent{.size = {4.0F, 0.45F},
                                            .layer = "platform"});
  return platform;
}

demi::runtime::Entity makePlayer() {
  demi::runtime::Entity player;
  player.id = "player";
  player.setComponent<Transform2DComponent>(
      demi::runtime::Transform2DComponent{.position = {2.1F, 0.7F}});
  player.setComponent<Rigidbody2DComponent>(demi::runtime::Rigidbody2DComponent{
      .bodyType = "dynamic",
      .velocity = {6.0F, -8.0F},
      .gravityScale = 0.0F,
      .bounciness = 0.55F,
  });
  player.setComponent<BoxCollider2DComponent>(
      demi::runtime::BoxCollider2DComponent{.size = {1.0F, 1.0F},
                                            .layer = "player"});
  return player;
}

bool motionCommandsWakeSleepingBodies() {
  for (int command = 0; command < 7; ++command) {
    World world;
    Entity player = makePlayer();
    auto *body = player.component<Rigidbody2DComponent>();
    body->velocity = {};
    body->lockRotation = false;
    player.component<Transform2DComponent>()->position = {};
    world.entities.push_back(std::move(player));
    for (int frame = 0; frame < 120; ++frame) {
      stepPhysics2D(world, 1.0F / 60.0F);
    }
    body = world.entities.front().component<Rigidbody2DComponent>();
    if (body->awake) {
      std::cerr << "Idle native body did not reach natural sleep.\n";
      return false;
    }
    if (!setRigidbodyVelocity(world, "player", {}) ||
        !setRigidbodyVelocityX(world, "player", 0) ||
        !setRigidbodyVelocityY(world, "player", 0) ||
        !setRigidbodyAngularVelocity(world, "player", 0)) {
      return false;
    }
    stepPhysics2D(world, 1.0F / 60.0F);
    if (body->awake) {
      std::cerr << "Zero velocity command spuriously woke a sleeping body.\n";
      return false;
    }
    bool accepted = false;
    switch (command) {
    case 0:
      accepted = setRigidbodyVelocity(world, "player", {2, 0});
      break;
    case 1:
      accepted = setRigidbodyVelocityX(world, "player", 2);
      break;
    case 2:
      accepted = setRigidbodyVelocityY(world, "player", 2);
      break;
    case 3:
      accepted = setRigidbodyAngularVelocity(world, "player", 2);
      break;
    case 4:
      accepted = addRigidbodyImpulse(world, "player", {2, 0});
      break;
    case 5:
      accepted = addRigidbodyForce(world, "player", {20, 0});
      break;
    case 6:
      accepted = addRigidbodyTorque(world, "player", 20);
      break;
    }
    stepPhysics2D(world, 1.0F / 60.0F);
    const auto *transform = world.entities.front().component<Transform2DComponent>();
    const bool moved = std::abs(transform->position.x) > 0.0001F ||
                       std::abs(transform->position.y) > 0.0001F ||
                       std::abs(transform->rotation) > 0.0001F;
    if (!accepted || !body->awake || !moved) {
      std::cerr << "Motion command " << command
                << " was overwritten by stale native sleeping state.\n";
      return false;
    }
  }
  return true;
}

bool capsuleStopsAtPolygonFromAllSides() {
  struct Probe {
    Vec2 start;
    Vec2 step;
    Vec2 expected;
  };
  const Probe probes[] = {
      {{-2.0F, 0.0F}, {0.05F, 0.0F}, {-0.85F, 0.0F}},
      {{2.0F, 0.0F}, {-0.05F, 0.0F}, {0.85F, 0.0F}},
      {{0.0F, -2.0F}, {0.0F, 0.05F}, {0.0F, -0.95F}},
      {{0.0F, 2.0F}, {0.0F, -0.05F}, {0.0F, 0.95F}},
  };

  for (const Probe &probe : probes) {
    World world;
    Entity mover;
    mover.id = "mover";
    mover.setComponent(Transform2DComponent{.position = probe.start});
    mover.setComponent(Rigidbody2DComponent{.bodyType = "kinematic"});
    mover.setComponent(CapsuleCollider2DComponent{.size = {0.7F, 0.9F}});
    world.entities.push_back(std::move(mover));

    Entity obstacle;
    obstacle.id = "polygon";
    obstacle.setComponent(Transform2DComponent{});
    obstacle.setComponent(PolygonCollider2DComponent{
        .points = {
            {-0.5F, -0.5F}, {0.5F, -0.5F}, {0.5F, 0.5F}, {-0.5F, 0.5F}}});
    world.entities.push_back(std::move(obstacle));

    for (int step = 0; step < 80; ++step) {
      if (!moveAndSlideKinematic(world, "mover", probe.step))
        return false;
    }
    const Vec2 position =
        findEntity(world, "mover")->component<Transform2DComponent>()->position;
    if (std::abs(position.x - probe.expected.x) > 0.001F ||
        std::abs(position.y - probe.expected.y) > 0.001F) {
      std::cerr << "Capsule crossed polygon from direction (" << probe.step.x
                << ", " << probe.step.y << "); stopped at (" << position.x
                << ", " << position.y << ").\n";
      return false;
    }
  }
  return true;
}

bool unchangedJointsRetainNativeState() {
  World world;
  constexpr int jointCount = 128;
  constexpr int stepCount = 240;
  for (int index = 0; index < jointCount; ++index) {
    Entity anchor;
    anchor.id = "retained_anchor_" + std::to_string(index);
    anchor.setComponent(
        Transform2DComponent{.position = {0, float(index) * 4}});
    anchor.setComponent(CircleCollider2DComponent{.radius = 0.1F});
    world.entities.push_back(std::move(anchor));
    Entity bob;
    bob.id = "retained_bob_" + std::to_string(index);
    bob.setComponent(Transform2DComponent{.position = {1, float(index) * 4}});
    bob.setComponent(
        Rigidbody2DComponent{.bodyType = "dynamic", .gravityScale = 0});
    bob.setComponent(CircleCollider2DComponent{.radius = 0.1F});
    bob.setComponent(DistanceJoint2DComponent{
        .otherEntity = "retained_anchor_" + std::to_string(index),
        .length = 1});
    world.entities.push_back(std::move(bob));
  }
  stepPhysics2D(world, 1.0F / 60, PhysicsSettings2D{.gravity = {}});
  auto &native = *static_cast<b2World *>(world.box2dState->world);
  for (auto *joint = native.GetJointList(); joint; joint = joint->GetNext()) {
    joint->GetUserData().pointer = 1;
  }
  std::size_t recreated = 0;
  const auto started = std::chrono::steady_clock::now();
  for (int step = 0; step < stepCount; ++step) {
    stepPhysics2D(world, 1.0F / 60, PhysicsSettings2D{.gravity = {}});
    for (auto *joint = native.GetJointList(); joint; joint = joint->GetNext()) {
      if (joint->GetUserData().pointer != 1) {
        ++recreated;
        joint->GetUserData().pointer = 1;
      }
    }
  }
  const auto milliseconds = std::chrono::duration<double, std::milli>(
                                std::chrono::steady_clock::now() - started)
                                .count();
  std::cout << "2D joint retention: " << jointCount << " joints, " << stepCount
            << " steps, " << recreated << " recreated native joints, "
            << milliseconds << " ms CPU workload\n";
  if (native.GetJointCount() != jointCount || recreated != 0) {
    std::cerr << "Unchanged authored joints discarded native solver state.\n";
    return false;
  }
  return true;
}

} // namespace

int main() {
  if (!unchangedJointsRetainNativeState()) {
    return 1;
  }
  if (!motionCommandsWakeSleepingBodies()) {
    return 1;
  }
  demi::runtime::World world;
  world.entities.push_back(makePlayer());
  world.entities.push_back(makePlatform());
  demi::runtime::Entity circle;
  circle.id = "circle";
  circle.setComponent<Transform2DComponent>(
      Transform2DComponent{.position = {6.0F, 0.0F}});
  circle.setComponent<CircleCollider2DComponent>(
      CircleCollider2DComponent{.radius = 0.5F, .layer = "target"});
  world.entities.push_back(std::move(circle));

  demi::runtime::stepPhysics2D(
      world, 1.0F / 60.0F,
      demi::runtime::PhysicsSettings2D{.gravity = {0.0F, 0.0F}});

  const demi::runtime::Entity *player =
      demi::runtime::findEntity(world, "player");
  if (player == nullptr || !player->hasComponent<Transform2DComponent>() ||
      !player->hasComponent<Rigidbody2DComponent>()) {
    std::cerr << "Player was not available after physics step.\n";
    return 1;
  }
  if (!demi::runtime::setRigidbodyContinuous(world, "player", true) ||
      !player->component<Rigidbody2DComponent>()->continuous ||
      !demi::runtime::setRigidbodyContinuous(world, "player", false) ||
      player->component<Rigidbody2DComponent>()->continuous ||
      !demi::runtime::setRigidbodyReportContacts(world, "player", false) ||
      player->component<Rigidbody2DComponent>()->reportContacts ||
      !demi::runtime::setRigidbodyReportContacts(world, "player", true)) {
    std::cerr << "Runtime collision mode switching failed.\n";
    return 1;
  }

  if (player->component<Transform2DComponent>()->position.x < 1.5F) {
    std::cerr << "Right-edge top contact snapped player across platform to x="
              << player->component<Transform2DComponent>()->position.x << ".\n";
    return 1;
  }

  if (player->component<Rigidbody2DComponent>()->velocity.y <= 0.0F) {
    std::cerr << "Expected top contact to bounce upward; velocity.y="
              << player->component<Rigidbody2DComponent>()->velocity.y << ".\n";
    return 1;
  }

  World separatedQueryWorld;
  auto separatedBox = makePlatform();
  separatedBox.component<BoxCollider2DComponent>()->size = {1, 1};
  separatedQueryWorld.entities.push_back(std::move(separatedBox));
  const Vec2 nearCenter{1.05F, 0};
  const Vec2 querySize{1, 1};
  if (!overlapBox(separatedQueryWorld, nearCenter, querySize) ||
      overlapBox(separatedQueryWorld, nearCenter, querySize, {}, 0.0F) ||
      overlapBoxAll(separatedQueryWorld, nearCenter, querySize).size() != 1 ||
      !overlapBoxAll(separatedQueryWorld, nearCenter, querySize, {}, {}, 0.0F).empty()) {
    std::cerr << "Box queries did not distinguish resting tolerance from exact separation.\n";
    return 1;
  }
  for (const auto tolerance : {-1.0F, std::numeric_limits<float>::infinity(),
                                std::numeric_limits<float>::quiet_NaN()}) {
    bool singleRejected = false;
    bool bulkRejected = false;
    try {
      static_cast<void>(overlapBox(separatedQueryWorld, nearCenter, querySize, {}, tolerance));
    } catch (const std::invalid_argument &) {
      singleRejected = true;
    }
    try {
      static_cast<void>(overlapBoxAll(separatedQueryWorld, nearCenter, querySize, {}, {}, tolerance));
    } catch (const std::invalid_argument &) {
      bulkRejected = true;
    }
    if (!singleRejected || !bulkRejected) {
      std::cerr << "Box queries accepted a negative or non-finite distance tolerance.\n";
      return 1;
    }
  }

  if (!demi::runtime::overlapBox(
          world, demi::runtime::Vec2{.x = 0.0F, .y = 0.28F},
          demi::runtime::Vec2{.x = 0.78F, .y = 0.10F}, "player")) {
    std::cerr << "Expected platform probe to tolerate small Box2D resting "
                 "separation.\n";
    return 1;
  }

  if (!demi::runtime::hasContact(
          world, "player",
          demi::runtime::PhysicsContactFilter2D{.layer = "platform",
                                                .normalYMin = 0.5F})) {
    std::cerr << "Expected player to cache an upward platform contact after "
                 "physics step.\n";
    return 1;
  }
  if (!setRigidbodyReportContacts(world, "player", false) ||
      !setRigidbodyReportContacts(world, "platform", false)) {
    std::cerr << "Could not disable contact reporting.\n";
    return 1;
  }
  stepPhysics2D(world, 1.0F / 60.0F,
                PhysicsSettings2D{.gravity = {0.0F, 0.0F}});
  stepPhysics2D(world, 1.0F / 60.0F,
                PhysicsSettings2D{.gravity = {0.0F, 0.0F}});
  if (!world.physicsContacts.empty()) {
    std::cerr << "Opted-out bodies retained reported contacts.\n";
    return 1;
  }

  const auto overlaps = demi::runtime::overlapCircle(
      world, {.x = 6.0F, .y = 0.0F}, 0.1F, "target");
  const auto hit = demi::runtime::raycast2D(
      world, {.x = 3.0F, .y = 0.0F}, {.x = 1.0F, .y = 0.0F}, 10.0F, "target");
  if (overlaps != std::vector<std::string>{"circle"} || !hit ||
      hit->entityId != "circle" || std::abs(hit->distance - 2.5F) > 0.001F ||
      hit->normal.x > -0.99F) {
    std::cerr << "Circle overlap or shape-accurate raycast failed.\n";
    return 1;
  }

  // Opening a gate by disabling its entity must stop every geometric query
  // immediately, and re-enabling it must restore query participation.
  World gateWorld;
  gateWorld.entities.push_back(makePlatform());
  gateWorld.entities.front().enabled = false;
  const auto gateQueriesEmpty = [&] {
    return !overlapBox(gateWorld, {}, {1, 1}) &&
           overlapCircle(gateWorld, {}, 3).empty() &&
           overlapBoxAll(gateWorld, {}, {1, 1}).empty() &&
           overlapCircleAll(gateWorld, {}, 3).empty() &&
           !raycast2D(gateWorld, {-5, 0}, {1, 0}, 10);
  };
  if (!gateQueriesEmpty()) {
    std::cerr << "Disabled gate still participates in a 2D query.\n";
    return 1;
  }
  gateWorld.entities.front().enabled = true;
  if (!overlapBox(gateWorld, {}, {1, 1}) ||
      overlapCircle(gateWorld, {}, 3).size() != 1 ||
      overlapBoxAll(gateWorld, {}, {1, 1}).size() != 1 ||
      overlapCircleAll(gateWorld, {}, 3).size() != 1 ||
      !raycast2D(gateWorld, {-5, 0}, {1, 0}, 10)) {
    std::cerr << "Re-enabled gate did not return to 2D queries.\n";
    return 1;
  }
  gateWorld.entities.front().removeComponent<BoxCollider2DComponent>();
  gateWorld.entities.front().setComponent(CircleCollider2DComponent{
      .radius = 1.0F, .isTrigger = true, .layer = "sensor"});
  if (overlapBox(gateWorld, {}, {1, 1}) ||
      overlapCircle(gateWorld, {}, 3, "sensor").size() != 1 ||
      !raycast2D(gateWorld, {-5, 0}, {1, 0}, 10, "sensor")) {
    std::cerr << "Enabled trigger query semantics changed.\n";
    return 1;
  }
  gateWorld.entities.front().enabled = false;
  if (!gateQueriesEmpty()) {
    std::cerr << "Disabled trigger still participates in a 2D query.\n";
    return 1;
  }

  World rotatedWallWorld;
  Entity rotatedWall;
  rotatedWall.id = "rotated_wall";
  rotatedWall.setComponent(Transform2DComponent{
      .position = {.x = 4.0F, .y = 0.0F}, .rotation = 0.785398163F});
  rotatedWall.setComponent(
      BoxCollider2DComponent{.size = {4.0F, 0.5F}, .layer = "arena_wall"});
  rotatedWallWorld.entities.push_back(std::move(rotatedWall));
  const auto wallHit =
      raycast2D(rotatedWallWorld, {}, {1.0F, 0.0F}, 10.0F, "arena_wall");
  if (!wallHit || wallHit->entityId != "rotated_wall" ||
      std::abs(wallHit->distance - 3.6464466F) > 0.001F ||
      wallHit->normal.x > -0.70F || wallHit->normal.y < 0.70F) {
    std::cerr << "Rotated box raycast did not match the collider shape.\n";
    return 1;
  }

  World transformedColliderWorld;
  Entity transformedBox;
  transformedBox.id = "transformed_box";
  transformedBox.setComponent(
      Transform2DComponent{.position = {.x = 4.0F, .y = 0.0F},
                           .rotation = 1.57079632679F,
                           .scale = {.x = 2.0F, .y = 1.0F}});
  transformedBox.setComponent(
      BoxCollider2DComponent{.size = {2.0F, 1.0F}, .layer = "scaled"});
  transformedColliderWorld.entities.push_back(std::move(transformedBox));
  const auto transformedBoxHit =
      raycast2D(transformedColliderWorld, {.x = 4.0F, .y = -10.0F},
                {0.0F, 1.0F}, 20.0F, "scaled");
  if (!transformedBoxHit ||
      std::abs(transformedBoxHit->distance - 8.0F) > 0.001F) {
    std::cerr << "Rotated, scaled box raycast did not match its world shape.\n";
    return 1;
  }

  Entity transformedCircle;
  transformedCircle.id = "transformed_circle";
  transformedCircle.setComponent(Transform2DComponent{
      .rotation = 1.57079632679F, .scale = {.x = 2.0F, .y = 3.0F}});
  transformedCircle.setComponent(CircleCollider2DComponent{
      .radius = 0.5F, .offset = {1.0F, 0.0F}, .layer = "scaled_circle"});
  transformedColliderWorld.entities.push_back(std::move(transformedCircle));
  const auto transformedCircleHit =
      raycast2D(transformedColliderWorld, {.x = 0.0F, .y = -2.0F}, {0.0F, 1.0F},
                10.0F, "scaled_circle");
  if (!transformedCircleHit ||
      std::abs(transformedCircleHit->distance - 2.5F) > 0.001F ||
      transformedCircleHit->normal.y > -0.99F) {
    std::cerr << "Rotated, scaled circle offset did not match its world "
                 "shape.\n";
    return 1;
  }

  // Native queries must use the same capsule and polygon geometry as fixtures,
  // including their empty bounding-box corners, before any simulation exists.
  World nativeQueryWorld;
  Entity capsuleTarget;
  capsuleTarget.id = "capsule_target";
  capsuleTarget.setComponent(Transform2DComponent{});
  capsuleTarget.setComponent(
      CapsuleCollider2DComponent{.size = {2.0F, 4.0F}, .layer = "capsule"});
  nativeQueryWorld.entities.push_back(std::move(capsuleTarget));
  if (raycast2D(nativeQueryWorld, {0.95F, 1.95F}, {1, 0}, 3, "capsule") ||
      !overlapCircle(nativeQueryWorld, {0.95F, 1.95F}, 0.01F, "capsule")
           .empty() ||
      overlapCircle(nativeQueryWorld, {}, 0.1F, "capsule") !=
          std::vector<std::string>{"capsule_target"}) {
    std::cerr
        << "Capsule queries used bounding boxes or duplicated fixtures.\n";
    return 1;
  }
  const auto capsuleRay =
      raycast2D(nativeQueryWorld, {-3, 1.5F}, {1, 0}, 6, "capsule");
  if (!capsuleRay ||
      std::abs(capsuleRay->distance - (3 - std::sqrt(0.75F))) > 0.001F) {
    std::cerr << "Capsule ray did not hit its rounded cap.\n";
    return 1;
  }
  Entity triangleTarget;
  triangleTarget.id = "triangle_target";
  triangleTarget.setComponent(Transform2DComponent{});
  triangleTarget.setComponent(PolygonCollider2DComponent{
      .points = {{0, 0}, {2, 0}, {0, 2}}, .layer = "triangle"});
  nativeQueryWorld.entities.push_back(std::move(triangleTarget));
  if (raycast2D(nativeQueryWorld, {1.5F, 1.5F}, {1, 0}, 3, "triangle") ||
      !overlapBoxAll(nativeQueryWorld, {1.7F, 1.7F}, {0.1F, 0.1F}, "triangle")
           .empty() ||
      overlapCircleAll(nativeQueryWorld, {0.25F, 0.25F}, 0.1F, "triangle")
              .size() != 1) {
    std::cerr << "Polygon queries did not use native convex geometry.\n";
    return 1;
  }
  Entity edgeTarget;
  edgeTarget.id = "edge_target";
  edgeTarget.setComponent(Transform2DComponent{});
  edgeTarget.setComponent(
      EdgeCollider2DComponent{.points = {{-2, 2}, {2, -2}}, .layer = "edge"});
  nativeQueryWorld.entities.push_back(std::move(edgeTarget));
  const auto edgeRay = raycast2D(nativeQueryWorld, {-3, 1}, {1, 0}, 6, "edge");
  if (!edgeRay || std::abs(edgeRay->distance - 2.0F) > 0.001F) {
    std::cerr << "Edge ray used chain bounds instead of its native segment.\n";
    return 1;
  }

  World parentQueryWorld;
  Entity queryParent;
  queryParent.id = "query_parent";
  queryParent.setComponent(Transform2DComponent{
      .position = {10, 0}, .rotation = 1.57079632679F, .scale = {2, 2}});
  parentQueryWorld.entities.push_back(std::move(queryParent));
  Entity queryChild;
  queryChild.id = "query_child";
  queryChild.setComponent(
      Transform2DComponent{.parent = "query_parent", .position = {1, 0}});
  queryChild.setComponent(
      BoxCollider2DComponent{.size = {1, 1}, .layer = "child"});
  parentQueryWorld.entities.push_back(std::move(queryChild));
  const RadialRaycast2D parentBatch(parentQueryWorld, {10, -3}, 10, "child");
  const auto parentRay = parentBatch.cast({0, 1});
  if (!parentRay || std::abs(parentRay->distance - 4) > 0.001F ||
      parentBatch.silhouetteAngles().size() != 4 ||
      overlapCircle(parentQueryWorld, {10, 2}, 0.1F, "child").size() != 1 ||
      raycast2D(parentQueryWorld, {10, -3}, {0, 1}, 10, "child",
                "query_child")) {
    std::cerr
        << "Queries did not resolve parented native collider transforms.\n";
    return 1;
  }
  parentQueryWorld.entities.front()
      .component<Transform2DComponent>()
      ->position.x = 20;
  if (raycast2D(parentQueryWorld, {10, -3}, {0, 1}, 10, "child") ||
      !raycast2D(parentQueryWorld, {20, -3}, {0, 1}, 10, "child") ||
      !parentBatch.cast({0, 1})) {
    std::cerr << "New queries missed an immediate parent edit or mutated an "
                 "existing batch.\n";
    return 1;
  }
  const auto insideRay =
      raycast2D(parentQueryWorld, {20, 2}, {1, 0}, 5, "child");
  if (!insideRay || insideRay->distance != 0 || insideRay->normal.x != 0 ||
      insideRay->normal.y != 0) {
    std::cerr
        << "A ray originating inside a collider lost its zero-distance hit.\n";
    return 1;
  }

  World wallCollisionWorld;
  Entity movingCircle;
  movingCircle.id = "moving_circle";
  movingCircle.setComponent(Transform2DComponent{});
  movingCircle.setComponent(Rigidbody2DComponent{
      .bodyType = "dynamic",
      .velocity = {6.0F, 0.0F},
      .gravityScale = 0.0F,
  });
  movingCircle.setComponent(CircleCollider2DComponent{.radius = 0.5F});
  wallCollisionWorld.entities.push_back(std::move(movingCircle));
  Entity blockingWall;
  blockingWall.id = "blocking_wall";
  blockingWall.setComponent(
      Transform2DComponent{.position = {.x = 2.0F, .y = 0.0F}});
  blockingWall.setComponent(
      BoxCollider2DComponent{.size = {0.5F, 4.0F}, .layer = "arena_wall"});
  wallCollisionWorld.entities.push_back(std::move(blockingWall));
  for (int step = 0; step < 60; ++step)
    stepPhysics2D(wallCollisionWorld, 1.0F / 60.0F,
                  PhysicsSettings2D{.gravity = {0.0F, 0.0F}});
  const float blockedX = findEntity(wallCollisionWorld, "moving_circle")
                             ->component<Transform2DComponent>()
                             ->position.x;
  if (blockedX > 1.26F) {
    std::cerr << "Dynamic circle passed through a static arena wall: x="
              << blockedX << ".\n";
    return 1;
  }

  // Changing Transform2D.scale after body creation must rebuild the Box2D
  // fixture; otherwise rendering, queries, and contacts describe three
  // different collider sizes.
  Entity *scaledMover = findEntity(wallCollisionWorld, "moving_circle");
  scaledMover->component<Transform2DComponent>()->position = {};
  scaledMover->component<Transform2DComponent>()->scale = {2.0F, 2.0F};
  scaledMover->component<Rigidbody2DComponent>()->velocity = {6.0F, 0.0F};
  for (int step = 0; step < 60; ++step)
    stepPhysics2D(wallCollisionWorld, 1.0F / 60.0F,
                  PhysicsSettings2D{.gravity = {0.0F, 0.0F}});
  const float scaledBlockedX =
      scaledMover->component<Transform2DComponent>()->position.x;
  if (scaledBlockedX > 0.76F) {
    std::cerr << "Runtime scale change did not rebuild the circle fixture: x="
              << scaledBlockedX << ".\n";
    return 1;
  }

  World filtered;
  for (int index = 0; index < 2; ++index) {
    Entity entity;
    entity.id = "filtered_" + std::to_string(index);
    entity.setComponent(Transform2DComponent{});
    entity.setComponent(Rigidbody2DComponent{
        .bodyType = index == 0 ? "dynamic" : "static", .gravityScale = 0.0F});
    entity.setComponent(CircleCollider2DComponent{
        .radius = 1.0F,
        .layer = "filtered",
        .categoryBits = static_cast<std::uint16_t>(1U << index),
        .maskBits = 0});
    filtered.entities.push_back(std::move(entity));
  }
  stepPhysics2D(filtered, 1.0F / 60.0F,
                PhysicsSettings2D{.gravity = {0.0F, 0.0F}});
  if (!filtered.physicsContacts.empty()) {
    std::cerr << "Collider category/mask filtering failed.\n";
    return 1;
  }

  World layerWorld;
  layerWorld.physicsCategoryBits = {
      {"blocked", 0x0001}, {"enabled", 0x0001}, {"targetx", 0x0002}};
  layerWorld.physicsMaskBits = {
      {"blocked", 0x0000}, {"enabled", 0x0002}, {"targetx", 0x0001}};
  for (int index = 0; index < 2; ++index) {
    Entity entity;
    entity.id = "layer_" + std::to_string(index);
    entity.setComponent(Transform2DComponent{});
    if (index == 0)
      entity.setComponent(
          Rigidbody2DComponent{.bodyType = "dynamic", .gravityScale = 0.0F});
    entity.setComponent(CircleCollider2DComponent{
        .radius = 1.0F, .layer = index == 0 ? "blocked" : "targetx"});
    layerWorld.entities.push_back(std::move(entity));
  }
  stepPhysics2D(layerWorld, 1.0F / 60.0F,
                PhysicsSettings2D{.gravity = {0.0F, 0.0F}});
  layerWorld.entities.front().component<CircleCollider2DComponent>()->layer =
      "enabled";
  stepPhysics2D(layerWorld, 1.0F / 60.0F,
                PhysicsSettings2D{.gravity = {0.0F, 0.0F}});
  if (layerWorld.physicsContacts.size() != 2) {
    std::cerr << "Changing between equal-length collider layers did not "
                 "refresh Box2D filters.\n";
    return 1;
  }

  World triggerWorld;
  for (int index = 0; index < 2; ++index) {
    Entity entity;
    entity.id = "trigger_" + std::to_string(index);
    entity.setComponent(Transform2DComponent{});
    if (index == 1)
      entity.setComponent(
          Rigidbody2DComponent{.bodyType = "dynamic", .gravityScale = 0.0F});
    entity.setComponent(
        CircleCollider2DComponent{.radius = 1.0F,
                                  .isTrigger = index == 0,
                                  .layer = index == 0 ? "sensor" : "actor"});
    triggerWorld.entities.push_back(std::move(entity));
  }
  stepPhysics2D(triggerWorld, 1.0F / 60.0F,
                PhysicsSettings2D{.gravity = {0.0F, 0.0F}});
  if (triggerWorld.physicsContacts.size() != 2 ||
      !triggerWorld.physicsContacts.front().isTrigger ||
      triggerWorld.physicsContacts.front().phase != "enter") {
    std::cerr << "Trigger contacts were not exposed.\n";
    return 1;
  }
  stepPhysics2D(triggerWorld, 1.0F / 60.0F,
                PhysicsSettings2D{.gravity = {0.0F, 0.0F}});
  if (triggerWorld.physicsContacts.size() != 2 ||
      triggerWorld.physicsContacts.front().phase != "stay") {
    std::cerr << "Trigger stay phase was not retained.\n";
    return 1;
  }
  triggerWorld.entities.back().component<Transform2DComponent>()->position.x =
      5.0F;
  stepPhysics2D(triggerWorld, 1.0F / 60.0F,
                PhysicsSettings2D{.gravity = {0.0F, 0.0F}});
  if (triggerWorld.physicsContacts.size() != 2 ||
      triggerWorld.physicsContacts.front().phase != "exit") {
    std::cerr << "Trigger exit phase was not synthesized.\n";
    return 1;
  }

  World jointWorld;
  Entity anchor;
  anchor.id = "anchor";
  anchor.setComponent(Transform2DComponent{});
  anchor.setComponent(CircleCollider2DComponent{.radius = 0.1F});
  jointWorld.entities.push_back(std::move(anchor));
  Entity bob;
  bob.id = "bob";
  bob.setComponent(Transform2DComponent{.position = {.x = 3.0F, .y = 0.0F}});
  bob.setComponent(
      Rigidbody2DComponent{.bodyType = "dynamic", .gravityScale = 0.0F});
  bob.setComponent(CircleCollider2DComponent{.radius = 0.1F});
  bob.setComponent(
      DistanceJoint2DComponent{.otherEntity = "anchor", .length = 1.0F});
  jointWorld.entities.push_back(std::move(bob));
  for (int step = 0; step < 30; ++step)
    stepPhysics2D(jointWorld, 1.0F / 60.0F,
                  PhysicsSettings2D{.gravity = {0.0F, 0.0F}});
  if (jointWorld.box2dState == nullptr ||
      static_cast<b2World *>(jointWorld.box2dState->world)->GetJointCount() !=
          1) {
    std::cerr << "Persistent Box2D world accumulated distance joints.\n";
    return 1;
  }
  const float jointDistance =
      jointWorld.entities.back().component<Transform2DComponent>()->position.x;
  if (std::abs(jointDistance - 1.0F) > 0.05F) {
    std::cerr << "Distance joint did not enforce its authored length: "
              << jointDistance << ".\n";
    return 1;
  }

  World landingWorld;
  Entity fallingCircle;
  fallingCircle.id = "falling_circle";
  fallingCircle.setComponent(
      Transform2DComponent{.position = {.x = 0.0F, .y = 2.0F}});
  fallingCircle.setComponent(Rigidbody2DComponent{
      .bodyType = "dynamic", .gravityScale = 1.0F, .bounciness = 0.0F});
  fallingCircle.setComponent(CircleCollider2DComponent{.radius = 0.5F});
  landingWorld.entities.push_back(std::move(fallingCircle));
  Entity landingPlatform;
  landingPlatform.id = "landing_platform";
  landingPlatform.setComponent(Transform2DComponent{});
  landingPlatform.setComponent(BoxCollider2DComponent{.size = {8.0F, 0.5F}});
  landingWorld.entities.push_back(std::move(landingPlatform));
  for (int step = 0; step < 120; ++step)
    stepPhysics2D(landingWorld, 1.0F / 60.0F);
  const Entity *landed = findEntity(landingWorld, "falling_circle");
  const float landedY = landed->component<Transform2DComponent>()->position.y;
  if (std::abs(landedY - 0.75F) > 0.06F ||
      std::abs(landed->component<Rigidbody2DComponent>()->velocity.y) > 0.05F) {
    std::cerr << "Dynamic circle did not settle on the platform: y=" << landedY
              << '\n';
    return 1;
  }

  World projectileWorld;
  Entity projectile;
  projectile.id = "projectile";
  projectile.setComponent(Transform2DComponent{});
  projectile.setComponent(Rigidbody2DComponent{
      .bodyType = "dynamic",
      .velocity = {300.0F, 0.0F},
      .gravityScale = 0.0F,
      .continuous = true,
  });
  projectile.setComponent(CircleCollider2DComponent{.radius = 0.05F});
  projectileWorld.entities.push_back(std::move(projectile));
  Entity thinWall;
  thinWall.id = "thin_wall";
  thinWall.setComponent(
      Transform2DComponent{.position = {.x = 2.0F, .y = 0.0F}});
  thinWall.setComponent(BoxCollider2DComponent{.size = {0.1F, 4.0F}});
  projectileWorld.entities.push_back(std::move(thinWall));
  stepPhysics2D(projectileWorld, 1.0F / 60.0F,
                PhysicsSettings2D{.gravity = {0.0F, 0.0F}});
  if (findEntity(projectileWorld, "projectile")
          ->component<Transform2DComponent>()
          ->position.x > 2.0F) {
    std::cerr << "Continuous fast projectile tunneled through a thin wall.\n";
    return 1;
  }

  World shapeWorld;
  Entity capsule;
  capsule.id = "capsule";
  capsule.setComponent(Transform2DComponent{});
  capsule.setComponent(CapsuleCollider2DComponent{.size = {1.0F, 2.0F}});
  shapeWorld.entities.push_back(std::move(capsule));
  Entity polygon;
  polygon.id = "polygon";
  polygon.setComponent(
      Transform2DComponent{.position = {.x = 3.0F, .y = 0.0F}});
  polygon.setComponent(PolygonCollider2DComponent{
      .points = {{-1.0F, -0.5F}, {1.0F, -0.5F}, {0.0F, 1.0F}}});
  shapeWorld.entities.push_back(std::move(polygon));
  Entity chain;
  chain.id = "chain";
  chain.setComponent(Transform2DComponent{});
  chain.setComponent(EdgeCollider2DComponent{
      .points = {{-2.0F, -2.0F}, {0.0F, -1.0F}, {2.0F, -2.0F}}});
  shapeWorld.entities.push_back(std::move(chain));
  stepPhysics2D(shapeWorld, 1.0F / 60.0F,
                PhysicsSettings2D{.gravity = {0.0F, 0.0F}});
  if (shapeWorld.box2dState == nullptr ||
      static_cast<b2World *>(shapeWorld.box2dState->world)->GetBodyCount() !=
          3) {
    std::cerr << "Capsule, polygon, and edge/chain fixtures were not built.\n";
    return 1;
  }

  World kinematicWorld;
  Entity mover;
  mover.id = "mover";
  mover.setComponent(Transform2DComponent{});
  mover.setComponent(Rigidbody2DComponent{.bodyType = "kinematic"});
  mover.setComponent(BoxCollider2DComponent{.size = {1.0F, 1.0F}});
  kinematicWorld.entities.push_back(std::move(mover));
  Entity slideWall;
  slideWall.id = "slide_wall";
  slideWall.setComponent(
      Transform2DComponent{.position = {.x = 2.0F, .y = 0.0F}});
  slideWall.setComponent(BoxCollider2DComponent{.size = {1.0F, 4.0F}});
  kinematicWorld.entities.push_back(std::move(slideWall));
  const auto applied =
      moveAndSlideKinematic(kinematicWorld, "mover", {3.0F, 0.5F});
  const Vec2 moved = findEntity(kinematicWorld, "mover")
                         ->component<Transform2DComponent>()
                         ->position;
  if (!applied || std::abs(applied->x - 1.0F) > 0.001F ||
      std::abs(applied->y - 0.5F) > 0.001F ||
      std::abs(moved.x - 1.0F) > 0.001F || std::abs(moved.y - 0.5F) > 0.001F) {
    std::cerr << "Kinematic move-and-slide did not stop and preserve tangent "
                 "motion.\n";
    return 1;
  }

  if (!capsuleStopsAtPolygonFromAllSides())
    return 1;

  // A render loop and a fixed physics loop generally run at different rates.
  // At 58 rendered frames against 60 physics ticks, presenting only the latest
  // transform periodically advances two ticks at once. Interpolation must keep
  // constant-velocity motion uniform without changing the simulation pose.
  World presentationWorld;
  Entity presentationMover;
  presentationMover.id = "presentation_mover";
  presentationMover.setComponent(Transform2DComponent{});
  presentationMover.setComponent(Rigidbody2DComponent{
      .bodyType = "dynamic",
      .velocity = {6.0F, 0.0F},
      .gravityScale = 0.0F,
  });
  presentationWorld.entities.push_back(std::move(presentationMover));
  constexpr double fixedStep = 1.0 / 60.0;
  constexpr double renderStep = 1.0 / 58.0;
  double accumulator = 0.0;
  float previousRaw = 0.0F;
  float previousPresented = 0.0F;
  float minimumRawDelta = 1000.0F;
  float maximumRawDelta = -1000.0F;
  float minimumPresentedDelta = 1000.0F;
  float maximumPresentedDelta = -1000.0F;
  for (int frame = 0; frame < 180; ++frame) {
    accumulator += renderStep;
    while (accumulator >= fixedStep) {
      stepPhysics2D(presentationWorld, static_cast<float>(fixedStep),
                    PhysicsSettings2D{.gravity = {0.0F, 0.0F}});
      accumulator -= fixedStep;
    }
    const Entity &renderedEntity = presentationWorld.entities.front();
    const float raw =
        renderedEntity.component<Transform2DComponent>()->position.x;
    const float alpha = static_cast<float>(accumulator / fixedStep);
    const auto presented =
        physicsPresentationPosition2D(presentationWorld, renderedEntity, alpha);
    if (!presented) {
      std::cerr << "Moving physics body did not expose a presentation pose.\n";
      return 1;
    }
    if (frame > 5) {
      minimumRawDelta = std::min(minimumRawDelta, raw - previousRaw);
      maximumRawDelta = std::max(maximumRawDelta, raw - previousRaw);
      minimumPresentedDelta =
          std::min(minimumPresentedDelta, presented->x - previousPresented);
      maximumPresentedDelta =
          std::max(maximumPresentedDelta, presented->x - previousPresented);
    }
    previousRaw = raw;
    previousPresented = presented->x;
  }
  if (maximumRawDelta - minimumRawDelta < 0.05F) {
    std::cerr << "Timing regression did not exercise the two-tick raw jump.\n";
    return 1;
  }
  if (maximumPresentedDelta - minimumPresentedDelta > 0.001F) {
    std::cerr << "Fixed-step presentation remained uneven: delta range "
              << minimumPresentedDelta << " to " << maximumPresentedDelta
              << ".\n";
    return 1;
  }

  // Scripted repositioning is a teleport, not a motion segment to smear across
  // several frames. It must be visible immediately and seed the next step.
  auto *presentationTransform =
      presentationWorld.entities.front().component<Transform2DComponent>();
  presentationTransform->position = {42.0F, 7.0F};
  const auto teleported = physicsPresentationPosition2D(
      presentationWorld, presentationWorld.entities.front(), 0.25F);
  if (!teleported || std::abs(teleported->x - 42.0F) > 0.0001F ||
      std::abs(teleported->y - 7.0F) > 0.0001F) {
    std::cerr << "A scripted teleport was incorrectly interpolated.\n";
    return 1;
  }
  stepPhysics2D(presentationWorld, static_cast<float>(fixedStep),
                PhysicsSettings2D{.gravity = {0.0F, 0.0F}});
  const auto afterTeleport = physicsPresentationPosition2D(
      presentationWorld, presentationWorld.entities.front(), 0.0F);
  if (!afterTeleport || std::abs(afterTeleport->x - 42.0F) > 0.0001F ||
      std::abs(afterTeleport->y - 7.0F) > 0.0001F) {
    std::cerr << "Physics did not reset interpolation at a teleport.\n";
    return 1;
  }

  // Rotation interpolation takes the shortest path across the +/-pi seam.
  presentationTransform->rotation = -3.12413936F;
  presentationWorld.physicsPresentationPoses2D["presentation_mover"] = {
      .previousPosition = presentationTransform->position,
      .currentPosition = presentationTransform->position,
      .previousRotation = 3.12413936F,
      .currentRotation = -3.12413936F,
  };
  const auto seamRotation = physicsPresentationRotation2D(
      presentationWorld, presentationWorld.entities.front(), 0.5F);
  if (!seamRotation ||
      std::abs(std::abs(*seamRotation) - 3.14159265F) > 0.001F) {
    std::cerr << "Rotation interpolation took the long path across pi.\n";
    return 1;
  }

  presentationWorld.entities.clear();
  stepPhysics2D(presentationWorld, static_cast<float>(fixedStep),
                PhysicsSettings2D{.gravity = {0.0F, 0.0F}});
  if (!presentationWorld.physicsPresentationPoses2D.empty()) {
    std::cerr << "Destroyed bodies retained stale presentation poses.\n";
    return 1;
  }

  // Static colliders never move under simulation and must not pay for
  // interpolation entries; moving bodies still receive them.
  World staticPoseWorld;
  Entity staticWall;
  staticWall.id = "static_wall";
  staticWall.setComponent(Transform2DComponent{});
  staticWall.setComponent(BoxCollider2DComponent{.size = {1.0F, 1.0F}});
  staticPoseWorld.entities.push_back(std::move(staticWall));
  Entity dynamicMover;
  dynamicMover.id = "dynamic_mover";
  dynamicMover.setComponent(Transform2DComponent{});
  dynamicMover.setComponent(Rigidbody2DComponent{
      .bodyType = "dynamic", .velocity = {1.0F, 0.0F}, .gravityScale = 0.0F});
  staticPoseWorld.entities.push_back(std::move(dynamicMover));
  stepPhysics2D(staticPoseWorld, static_cast<float>(fixedStep),
                PhysicsSettings2D{.gravity = {0.0F, 0.0F}});
  if (staticPoseWorld.physicsPresentationPoses2D.contains("static_wall") ||
      !staticPoseWorld.physicsPresentationPoses2D.contains("dynamic_mover")) {
    std::cerr << "Static bodies changed presentation pose ownership.\n";
    return 1;
  }

  return 0;
}
