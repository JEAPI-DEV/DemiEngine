#include "demi/runtime/ui/UiLayoutEngine.h"
#include "demi/runtime/scene/WorldQueries.h"
#include "demi/runtime/scene/components/EngineComponents.h"
#include "demi/runtime/scene/RuntimePrefabService.h"
#include "demi/runtime/scripting/LuaScriptHost.h"

#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <nlohmann/json.hpp>
#include <ranges>
#include <utility>

namespace {

using namespace demi::runtime;

bool writeFile(const std::filesystem::path &path, const char *contents) {
  std::filesystem::create_directories(path.parent_path());
  std::ofstream output(path);
  if (!output) {
    return false;
  }
  output << contents;
  return true;
}

bool initializePendingEntities(LuaScriptHost &host, World &world,
                               const std::filesystem::path &projectDirectory) {
  if (!writeFile(projectDirectory / "demi.project.json",
                 R"json({"format_version":1,"id":"project://lua_scripting_tests"})json")) {
    return false;
  }
  if (!writeFile(projectDirectory / "prefabs/pending_probe.prefab.json",
                 R"json({
    "format_version": 1,
    "id": "prefab://pending_probe",
    "entities": [{
      "id": "root", "name": "Pending prefab name",
      "components": {"Transform3D": {}, "Rigidbody3D": {"mass": 3.0}}
    }]
  })json")) {
    return false;
  }
  Entity committed;
  committed.id = "pending_replacement_probe";
  committed.setComponent<Transform2DComponent>(
      Transform2DComponent{.position = {1.0F, 2.0F}});
  world.entities.push_back(committed);
  // Model one gameplay callback: create, configure and capture before the
  // host's lifecycle boundary flushes commands into the committed world.
  const auto callback = [&]() {
    Entity replacement = committed;
    if (!host.replaceEntity(std::move(replacement)) ||
        !host.setEntityPosition(committed.id, 40.0F, 50.0F)) {
      return false;
    }
    Entity created;
    created.id = "pending_direct_probe";
    created.name = "Pending direct name";
    created.setComponent<Transform2DComponent>({});
    created.setComponent<SpriteComponent>({});
    if (!host.createEntity(std::move(created)) ||
        !host.setEntityPosition("pending_direct_probe", 12.0F, 34.0F) ||
        !host.setEntitySpriteColor("pending_direct_probe",
                                   {0.25F, 0.5F, 0.75F, 1.0F}) ||
        !host.setSpriteFlip("pending_direct_probe", true, false) ||
        !host.setSpriteSize("pending_direct_probe", 4.0F, 5.0F) ||
        !host.setSpriteLayer("pending_direct_probe", "foreground") ||
        !host.setSpriteSortingOrder("pending_direct_probe", 7) ||
        !host.setSpriteMaterial("pending_direct_probe",
                                "asset://materials/probe")) {
      return false;
    }
    const auto instance = host.instantiatePrefab(
        "prefab://pending_probe", {.id = "pending_prefab_probe"});
    const std::string root = "pending_prefab_probe/root";
    if (!instance || !host.setEntityPosition3D(root, 7.0F, 8.0F, 9.0F)) {
      return false;
    }
    const LuaScriptHost &reader = host;
    if (reader.findEntityId(root) != root ||
        reader.findEntityId("pending_direct_probe") != "pending_direct_probe" ||
        reader.findEntityId("Pending prefab name") ||
        reader.findEntityId("Pending direct name") ||
        !reader.entityExists(root)) {
      // Only exact pending IDs participate; names stay committed-world queries.
      return false;
    }
    const auto directPosition = reader.entityPosition("pending_direct_probe");
    const auto prefabPosition = reader.entityPosition3D(root);
    const auto replacementPosition = reader.entityPosition(committed.id);
    const auto directState =
        reader.captureEntityReplicatedState("pending_direct_probe");
    const auto prefabState = reader.captureEntityReplicatedState(root);
    NetworkContract contract;
    contract.replicatedPrefabs["probe"].fields["Transform3D.position"] = {};
    const auto declaredState = reader.captureEntityReplicatedState(
        root, contract, "probe", NetworkActor::All);
    if (!replacementPosition || replacementPosition->x != 40.0F ||
        findEntity(world, committed.id)
                ->component<Transform2DComponent>()
                ->position.x != 1.0F ||
        !directPosition || directPosition->x != 12.0F || !prefabPosition ||
        prefabPosition->z != 9.0F || !directState || !prefabState ||
        !declaredState) {
      return false;
    }
    const auto direct = nlohmann::json::parse(*directState);
    const auto prefab = nlohmann::json::parse(*prefabState);
    const auto declared = nlohmann::json::parse(*declaredState);
    if (direct["Transform2D"]["position"] !=
            nlohmann::json::array({12.0F, 34.0F}) ||
        direct["Sprite"]["flip_x"] != true ||
        direct["Sprite"]["color"][0] != 0.25F ||
        prefab["Transform3D"]["position"] !=
            nlohmann::json::array({7.0F, 8.0F, 9.0F}) ||
        declared["Transform3D"]["position"] !=
            prefab["Transform3D"]["position"]) {
      return false;
    }
    const auto pendingBody = reader.rigidbodyState3D(root);
    const auto pendingForward = reader.entityForward3D(root);
    return pendingBody && pendingBody->mass == 3.0F &&
           pendingForward.has_value() &&
           findEntity(world, root) == nullptr &&
           findEntity(world, "pending_direct_probe") == nullptr;
  };
  return callback();
}
} // namespace

int main() {
  namespace runtime = demi::runtime;

  const std::filesystem::path projectDirectory =
      std::filesystem::temp_directory_path() / "demi_lua_scripting_tests";
  std::error_code error;
  std::filesystem::remove_all(projectDirectory, error);
  std::filesystem::create_directories(projectDirectory / "scripts", error);
  if (error) {
    std::cerr << "Failed to create Lua test project directory.\n";
    return 1;
  }

  // Save persistence writes through XDG user-data paths, so redirect them at
  // the per-run temporary directory. Without this, a run poisons the real
  // home directory and later runs preload the stale "test" save slot.
#if defined(_WIN32)
  const std::filesystem::path storageRoot =
      projectDirectory / "storage" / "data";
  _putenv_s("XDG_DATA_HOME", storageRoot.string().c_str());
  _putenv_s("XDG_CACHE_HOME",
            (projectDirectory / "storage" / "cache").string().c_str());
#else
  const std::filesystem::path storageRoot =
      projectDirectory / "storage" / "data";
  setenv("XDG_DATA_HOME", storageRoot.c_str(), 1);
  setenv("XDG_CACHE_HOME", (projectDirectory / "storage" / "cache").c_str(),
         1);
#endif

  if (!writeFile(projectDirectory / "scripts" / "probe.lua", R"lua(
local Input = require("demi.input")
local Application = require("demi.application")
local ProceduralMesh = require("demi.mesh.procedural")
local Entity = require("demi.entity")
local Sprite2D = require("demi.sprite2d")
local Transform2D = require("demi.transform2d")
local Transform3D = require("demi.transform3d")
local Prefab = require("demi.prefab")
local Http = require("demi.network.http")
local Random = require("demi.math.random")
local Events = require("demi.events")
local Hud = require("demi.hud")
local Query2D = require("demi.physics.query2d")
local Fog = require("demi.visibility.fog2d")
local Text = require("demi.text")
local Save = require("demi.save")
local Cutscene = require("demi.cutscene")
local Network = require("demi.network")

local Probe = {}
function Probe:on_start()
  local scroll_x, scroll_y = Input.mouse_scroll()
  assert(scroll_x == 1.25 and scroll_y == -0.5)
  local repeated_x, repeated_y = Input.mouse_scroll()
  assert(repeated_x == scroll_x and repeated_y == scroll_y)
  local instance = Prefab.instantiate("prefab://pending_probe", {id = "pending_lua_prefab"})
  local root = "pending_lua_prefab/root"
  if instance and Entity.exists(root) and Entity.find(root) == root and
      Transform3D.set_position(root, 10, 20, 30) then
    Save.set_string("test", "pending_prefab_configured", "passed")
  end
  require("action_module")
  Random.seed(1234)
  local exact_random_state = Random.state()
  if type(exact_random_state) == "string" and Random.restore(exact_random_state) then
    Save.set_string("test", "random_state", "exact")
  end
  Save.write("profile", { name = "Ada", coins = 7 }, 1)
  Save.register_migration(1, 2, function(state)
    state.level = 3
    return state
  end)
  local profile = Save.read("profile")
  if profile and profile.name == "Ada" and profile.coins == 7 and profile.level == 3 and Save.version("profile") == 2 then
    Save.set_string("test", "profile", "migrated")
  end
  local structured_ok = Save.write_state("campaign", {
    game = { score = 42 },
    selected_entities = { player = "ent_player" },
    prefab_instances = { enemy = "prefab://enemy" },
    lua = { quest = { stage = 2 } },
  }, { autosave = true, sequence = 7, reason = "checkpoint" })
  local campaign = Save.read_state("campaign")
  local metadata = Save.metadata("campaign")
  if structured_ok and campaign and campaign.game.score == 42 and metadata and metadata.autosave and metadata.sequence == 7 then
    Save.set_string("test", "structured_save", "passed")
  end
  Cutscene.play("cutscene://intro")
  if Cutscene.is_playing() and Cutscene.active() == "cutscene://intro" then
    Save.set_string("test", "cutscene", "playing")
  end
  Cutscene.pause()
  if not Cutscene.is_playing() then
    Save.set_string("test", "cutscene_paused", "true")
  end
  Cutscene.resume()
  Cutscene.skip()
  Events.subscribe("ui_submit", function(event)
    Save.set_string("test", "ui_submit_event", event.type .. ":" .. event.id .. ":" .. event.source)
  end)
  Events.emit("test.script_event", { value = "script" })
  Events.emit("test.module_event", { value = "module" })
  if Hud.set_text("button_start", "GO") then
    Save.set_string("test", "button_label", "updated")
  end
  for _, node in ipairs(Hud.accessibility_snapshot()) do
    if node.id == "button_start" and node.role == "button" and node.label == "GO" then
      Save.set_string("test", "accessibility_snapshot", "passed")
    end
  end
  local virtual, virtual_error = Hud.virtual_layout({10, 30, 20, 40})
  if virtual and virtual_error == "" then
    local first, count, leading, total = virtual:visible_range(10, 30, 0)
    local changed, change_error = virtual:set_extent(1, 25)
    local second_offset, offset_error = virtual:item_offset(2)
    if first == 2 and count == 1 and leading == 10 and total == 100
        and changed and change_error == "" and second_offset == 25
        and offset_error == "" and virtual:item_count() == 4
        and virtual:total_extent() == 115 then
      Save.set_string("test", "variable_virtual_layout", "passed")
    end
  end
  if Hud.set_font_size("hud_probe", 44.0) then
    Save.set_string("test", "hud_font_size", "updated")
  end
  if Hud.set_font("hud_probe", "asset://fonts/probe") then
    Save.set_string("test", "hud_font", "updated")
  end
  if Hud.set_position("hud_image", 18.0, 24.0) and Hud.set_image_animation_frame("hud_image", "asset://animations/test", 3) and Hud.set_size("button_start", 40.0, 90.0) and Hud.set_opacity("button_start", 0.25) then
    Save.set_string("test", "hud_animation_properties", "updated")
  end
  local canvas_width, canvas_height = Hud.canvas_size()
  if canvas_width == 100 and canvas_height == 100 then
    Save.set_string("test", "hud_canvas_size", "updated")
  end
  local dynamic, dynamic_error = Hud.create("", {
    id = "runtime_row", type = "button", text = "Runtime",
    action = "inspect:runtime", width = 30, height = 12,
  })
  local styled, styled_error = Hud.create("", {
    id="styled_hud", type="panel", size={80,40}, background_color="#336699",
    corner_radius=7, border_width=2, children={{id="styled_child",type="label",text="Styled",at={4,4},size={60,20}}},
  })
  local rejected = Hud.create("", {id="rejected_hud",type="container",children={{id="styled_child",type="label"}}})
  if styled and styled_error == "" and not rejected and not Hud.find("rejected_hud") then
    Save.set_string("test", "hud_tree", "passed")
  end
  local clusters = Text.grapheme_count("Aé")
  local prefix = Text.grapheme_slice("Aé", 2, 1)
  local layout = Text.layout("one two three", 30, 10, 2)
  if dynamic and dynamic_error == "" and clusters == 2 and prefix == "é"
      and layout.valid_utf8 and layout.grapheme_count == 13 then
    local clone, clone_error = Hud.clone(dynamic, "runtime_row_copy")
    local moved, move_error = Hud.reparent(dynamic, "button_start")
    local removed, remove_error = Hud.remove(clone)
    if clone_error == "" and moved and move_error == "" and removed
        and remove_error == "" and #Hud.children("button_start") == 1 then
      Save.set_string("test", "dynamic_hud", "passed")
    end
  end
  Entity.create("ent_tinted_sprite", {
    components = {
      Transform2D = {
        position = { 0.0, 0.0 },
      },
      Sprite = {
        texture = "asset://sprites/test",
        color = { 0.10, 0.20, 0.30, 0.40 },
      },
    },
  })
  if Entity.find("ent_tinted_sprite") == "ent_tinted_sprite" and
      Transform2D.set_position("ent_tinted_sprite", 3.0, 4.0) and
      Sprite2D.set_color("ent_tinted_sprite", 0.45, 0.55, 0.65, 0.75) and
      Sprite2D.set_size("ent_tinted_sprite", 2.5, 0.5) then
    Save.set_string("test", "sprite_color", "updated")
  end
  Entity.create("ent_pending_mesh", {
    components = {
      Transform3D = {
        position = { 2.0, 3.0, 4.0 },
      },
    },
  })
  local pending_mesh = ProceduralMesh.create(3)
  pending_mesh:add_vertex(0.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0)
  pending_mesh:add_vertex(1.0, 0.0, 0.0, 0.0, 1.0, 0.0, 1.0, 0.0)
  pending_mesh:add_vertex(0.0, 0.0, 1.0, 0.0, 1.0, 0.0, 0.0, 1.0)
  if ProceduralMesh.apply("ent_pending_mesh", pending_mesh, {
      material = "asset://materials/test",
      render_layer = "world",
    }) then
    Save.set_string("test", "pending_mesh", "attached")
  end
  local voxel_tiles = {
    [1] = { side = 0, top = 1, bottom = 1 },
  }
  local isolated_voxel = ProceduralMesh.create(0)
  isolated_voxel:add_voxel_blocks(
    { { x = 0, y = 0, z = 0, block = 1 } },
    { [5] = true },
    voxel_tiles,
    2,
    4
  )
  local adjacent_voxels = ProceduralMesh.create(0)
  adjacent_voxels:add_voxel_blocks(
    {
      { x = 0, y = 0, z = 0, block = 1 },
      { x = 1, y = 0, z = 0, block = 1 },
      "malformed",
    },
    { [5] = true, [6] = true, [7] = false },
    voxel_tiles,
    2,
    4
  )
  local invalid_voxels = ProceduralMesh.create(0)
  invalid_voxels:add_voxel_blocks(
    { { x = 0, y = 0, z = 0, block = 1 } },
    { [5] = true },
    voxel_tiles,
    0,
    -1
  )
  local heightfield = ProceduralMesh.create(0)
  heightfield:add_voxel_heightfield(
    {
      [1] = 0, [2] = 0, [3] = 0, [4] = 0,
      [5] = 0, [6] = 1, [7] = 1, [8] = 0,
      [9] = 0, [10] = 0, [11] = 0, [12] = 0,
      [13] = 0, [14] = 0, [15] = 0, [16] = 0,
    },
    { [6] = 1, [7] = 1 },
    { [6] = 1, [7] = 1 },
    { [6] = 1, [7] = 1 },
    {},
    voxel_tiles,
    2,
    2,
    0,
    2,
    1
  )
  local invalid_heightfield = ProceduralMesh.create(0)
  invalid_heightfield:add_voxel_heightfield({}, {}, {}, {}, {}, voxel_tiles,
    0, 0, 0, 0, 0)
  if isolated_voxel:vertex_count() == 36
      and adjacent_voxels:vertex_count() == 60
      and invalid_voxels:vertex_count() == 0
      and heightfield:vertex_count() == 48
      and invalid_heightfield:vertex_count() == 0 then
    Save.set_string("test", "voxel_mesh_visibility", "passed")
  end
  Entity.create("ent_iso_parent", {
    components = {
      IsoTransform = { tile = { 1.0, 2.0 }, height = 0.5 },
    },
  })
  Entity.create("ent_iso_created", {
    components = {
      IsoTransform = {
        parent = "ent_iso_parent",
        tile = { 4.0, 7.0 },
        height = 0.25,
        footprint = { 2.0, 1.0 },
      },
      Buildable = {
        asset = "asset://buildings/test",
        blocks_movement = true,
      },
    },
  })
  Entity.create("ent_dynamic_script", {
    enabled = false,
    components = {
      LuaScript = { module = "script://scripts/dynamic_probe.lua" },
    },
  })
  local roundtrip = Network.decode(Network.encode("color_probe", {
    color = { 0.45, 0.55, 0.65, 0.75 },
  }))
  if roundtrip ~= nil and roundtrip.payload.color[1] == 0.45 and roundtrip.payload.color[4] == 0.75 then
    Save.set_string("test", "network_array_roundtrip", "passed")
  end
  if Application.platform() == "linux" then
    Save.set_string("test", "runtime_platform", "linux")
  end
  local http_probe, http_error = Http.get("ftp://example.invalid/probe")
  if http_probe == nil and type(http_error) == "string" and #http_error > 0 then
    Save.set_string("test", "network_http_probe", "passed")
  end
  local invalid, invalid_error = Http.request({url = "https://example.invalid", json = {}, body = "duplicate"})
  if invalid == nil and type(invalid_error) == "string" then
    Save.set_string("test", "http_options_probe", "passed")
  end
  Application.set_max_fps(144)
  if Application.max_fps() == 144 then
    Save.set_number("test", "max_fps", 144)
  end
end
-- @HandleAction("test.annotated")
function Probe:handle_annotated_action(event)
  local rays = {{1, 0, 20}, {0, 1, 0}, {-1, 0, 20}}
  local hits, issue = Query2D.raycast_batch(0, 0, rays)
  assert(hits and not issue and #hits == 3 and hits[2] == false)
  for index, ray in ipairs(rays) do
    local single = Query2D.raycast(0, 0, ray[1], ray[2], ray[3])
    assert((hits[index] ~= false) == (single ~= nil))
    if single then assert(hits[index].entity_id == single.entity_id and hits[index].distance == single.distance) end
  end
  local bad, error = Query2D.raycast_batch(0, 0, {{1, 0, -1}})
  assert(bad == nil and type(error) == "string")
  bad, error = Query2D.raycast_batch(0, 0, {invalid = {1, 0, 1}})
  assert(bad == nil and type(error) == "string")
  assert(#assert(Query2D.raycast_batch(0, 0, {})) == 0)
  assert(Fog.configure(12, 12, 1, -0.5, -0.5, 0.02, 0.03, 0.05, 0.4))
  Fog.reveal(2, 2)
  assert(Fog.update(2, 2, 8, 1.2, "wall"))
  assert(not Fog.update(2, 2, -1, 1.2, "wall"))
  Fog.clear()
  Save.set_string("test", "annotated_action", event.action .. ":" .. event.id)
  assert(Hud.clear_children("styled_hud"))
  for index = 1, 512 do
    assert(Hud.create("styled_hud", {
      id = "action_child_" .. index, type = "label", text = tostring(index),
    }))
  end
end
-- @HandleAction("test.annotated")
function Probe:observe_action_after_hud_rebuild(event)
  Save.set_string("test", "action_after_hud_rebuild", event.action .. ":" .. event.id)
end
-- @OnEvent("test.script_event")
function Probe:handle_script_event(event)
  Save.set_string("test", "script_event", event.value)
end
-- @OnEvent("physics_collision_enter")
function Probe:handle_physics_event(event)
  Save.set_string("test", "physics_event",
    event.entity_id .. ":" .. event.other_entity_id .. ":" .. event.phase)
end
function Probe:on_update(dt)
  if Input.ui_pointer_captured() then
    Save.set_string("test", "ui_pointer_capture", "captured")
  end
  if Input.key_down("space") then
    Save.set_string("test", "space", "down")
  else
    Save.set_string("test", "space", "up")
  end
  if Input.key_pressed("escape") then
    Save.set_string("test", "escape_pressed", "pressed")
  else
    Save.set_string("test", "escape_pressed", "released")
  end
end
return Probe
)lua")) {
    std::cerr << "Failed to write probe.lua.\n";
    return 1;
  }

  if (!writeFile(projectDirectory / "scripts" / "dynamic_probe.lua", R"lua(
local Save = require("demi.save")

local DynamicProbe = {}
function DynamicProbe:on_create()
  Save.set_string("test", "dynamic_create", "called")
end
function DynamicProbe:on_start()
  Save.set_string("test", "dynamic_start", "called")
end
function DynamicProbe:on_destroy()
  Save.set_string("test", "dynamic_destroy", "called")
end
return DynamicProbe
)lua")) {
    std::cerr << "Failed to write dynamic lifecycle Lua script.\n";
    return 1;
  }

  if (!writeFile(projectDirectory / "scripts" / "action_module.lua", R"lua(
local Save = require("demi.save")

local ActionModule = {}
-- @HandleAction("test.module")
function ActionModule.handle_action(event)
  Save.set_string("test", "module_action", event.action .. ":" .. event.id)
end
-- @OnEvent("test.module_event")
function ActionModule.handle_event(event)
  Save.set_string("test", "module_event", event.value)
end
return ActionModule
)lua")) {
    std::cerr << "Failed to write action_module.lua.\n";
    return 1;
  }

  if (!writeFile(projectDirectory / "scripts" / "button.lua", R"lua(
local Save = require("demi.save")

local Button = {}
function Button:on_ui_event(event)
  if event.type == "submit" then
    Save.set_string("test", "clicked", event.id)
  end
end
function Button:on_ui_submit(event)
  Save.set_string("test", "ui_submit_callback", event.type .. ":" .. event.id)
end
return Button
)lua")) {
    std::cerr << "Failed to write button.lua.\n";
    return 1;
  }

  if (!writeFile(projectDirectory / "scripts" / "prop_probe.lua", R"lua(
local Save = require("demi.save")

local PropProbe = {}
PropProbe.property_schema = {
  enabled = { type = "boolean", default = false },
  speed = { type = "number", default = 6.0, minimum = 0.0, maximum = 20.0 },
  tags = { type = "array", default = {} },
  spawn = { type = "object", default = {} },
  lives = { type = "integer", default = 3 },
  role = { type = "enum", values = { "runner", "builder" }, default = "runner" },
  target = { type = "entity", default = "" }
}
function PropProbe:on_start()
  local Entity = require("demi.entity")
  if self.entity_id == "ent_prop" and self.speed == 12.5 and self.enabled == true and self.tags[1] == "runner" and self.spawn.x == 3.0 and self.lives == 3 and math.type(self.lives) == "integer" and self.role == "runner" and self.target == "ent_prop" and Entity.exists(self.target) then
    Save.set_string("test", "script_properties", "generic")
  end
end
return PropProbe
)lua")) {
    std::cerr << "Failed to write prop_probe.lua.\n";
    return 1;
  }

  runtime::ProjectData project;
  project.projectDirectory = projectDirectory;
  project.scriptEntry = "script://scripts/probe.lua";
  project.scriptModules = {"action_module"};

  runtime::World world;
  world.hudCanvasSize = runtime::Vec2{.x = 100.0F, .y = 100.0F};
  world.ui.canvasSize = runtime::Vec2{.x = 100.0F, .y = 100.0F};
  runtime::Entity propEntity;
  propEntity.id = "ent_prop";
  propEntity.name = "Property Probe";
  propEntity.setComponent<LuaScriptComponent>(runtime::LuaScriptComponent{
      .module = "script://scripts/prop_probe.lua",
      .propertiesJson =
          R"json({ "enabled": true, "speed": 12.5, "tags": ["runner"], "spawn": { "x": 3.0, "y": 4.0 }, "target": "ent_prop" })json",
  });
  world.entities.push_back(std::move(propEntity));
  runtime::ui::UiNode buttonStart;
  buttonStart.id = "button_start";
  buttonStart.type = "button";
  buttonStart.text = "START";
  buttonStart.layout.position = runtime::Vec2{.x = 0.0F, .y = 0.0F};
  buttonStart.layout.size = runtime::Vec2{.x = 45.0F, .y = 100.0F};
  buttonStart.script = "script://scripts/button.lua";
  buttonStart.action = "test.annotated";
  buttonStart.focusable = true;
  world.ui.nodes.push_back(buttonStart);
  runtime::ui::UiNode hudImage;
  hudImage.id = "hud_image";
  hudImage.type = "image";
  hudImage.layout.position = runtime::Vec2{.x = 0.0F, .y = 0.0F};
  hudImage.layout.size = runtime::Vec2{.x = 8.0F, .y = 8.0F};
  world.ui.nodes.push_back(hudImage);
  runtime::ui::UiNode hudProbeNode;
  hudProbeNode.id = "hud_probe";
  hudProbeNode.type = "label";
  hudProbeNode.text = "probe";
  hudProbeNode.layout.position = runtime::Vec2{.x = 8.0F, .y = 12.0F};
  hudProbeNode.fontSize = 16.0F;
  world.ui.nodes.push_back(hudProbeNode);
  runtime::ui::UiNode buttonModule;
  buttonModule.id = "button_module";
  buttonModule.type = "button";
  buttonModule.text = "MODULE";
  buttonModule.layout.position = runtime::Vec2{.x = 55.0F, .y = 0.0F};
  buttonModule.layout.size = runtime::Vec2{.x = 45.0F, .y = 100.0F};
  buttonModule.action = "test.module";
  buttonModule.focusable = true;
  world.ui.nodes.push_back(buttonModule);
  runtime::Entity mover3D;
  mover3D.id = "ent_3d_mover";
  mover3D.name = "3D Mover";
  mover3D.setComponent<Transform3DComponent>(runtime::Transform3DComponent{
      .position = runtime::Vec3{.x = 0.0F, .y = 0.5F, .z = 0.0F}});
  mover3D.setComponent<BoxCollider3DComponent>(runtime::BoxCollider3DComponent{
      .size = runtime::Vec3{.x = 1.0F, .y = 1.0F, .z = 1.0F}});
  mover3D.setComponent<Rigidbody3DComponent>(runtime::Rigidbody3DComponent{
      .bodyType = "dynamic", .useGravity = false});
  world.entities.push_back(std::move(mover3D));
  runtime::Entity wall3D;
  wall3D.id = "ent_3d_wall";
  wall3D.name = "3D Wall";
  wall3D.setComponent<Transform3DComponent>(runtime::Transform3DComponent{
      .position = runtime::Vec3{.x = 1.25F, .y = 0.5F, .z = 0.0F}});
  wall3D.setComponent<BoxCollider3DComponent>(runtime::BoxCollider3DComponent{
      .size = runtime::Vec3{.x = 1.0F, .y = 1.0F, .z = 1.0F}});
  wall3D.setComponent<Rigidbody3DComponent>(
      runtime::Rigidbody3DComponent{.bodyType = "static", .useGravity = false});
  world.entities.push_back(std::move(wall3D));
  runtime::Entity sphere3D;
  sphere3D.id = "ent_3d_sphere";
  sphere3D.name = "3D Sphere";
  sphere3D.setComponent<Transform3DComponent>(runtime::Transform3DComponent{
      .position = runtime::Vec3{.x = -1.25F, .y = 0.5F, .z = 0.0F}});
  sphere3D.setComponent<SphereCollider3DComponent>(
      runtime::SphereCollider3DComponent{.radius = 0.5F});
  sphere3D.setComponent<Rigidbody3DComponent>(
      runtime::Rigidbody3DComponent{.bodyType = "static", .useGravity = false});
  world.entities.push_back(std::move(sphere3D));
  runtime::Entity child3D;
  child3D.id = "ent_3d_child";
  child3D.name = "3D Child";
  child3D.setComponent<Transform3DComponent>(runtime::Transform3DComponent{
      .parent = "ent_3d_mover",
      .position = runtime::Vec3{.x = 0.0F, .y = 2.0F, .z = 0.0F}});
  world.entities.push_back(std::move(child3D));
  runtime::Entity parent2D;
  parent2D.id = "ent_2d_parent";
  parent2D.name = "2D Parent";
  parent2D.setComponent<Transform2DComponent>(runtime::Transform2DComponent{
      .position = runtime::Vec2{.x = 3.0F, .y = 4.0F}});
  world.entities.push_back(std::move(parent2D));
  runtime::Entity child2D;
  child2D.id = "ent_2d_child";
  child2D.name = "2D Child";
  child2D.setComponent<Transform2DComponent>(runtime::Transform2DComponent{
      .parent = "ent_2d_parent",
      .position = runtime::Vec2{.x = 1.0F, .y = 2.0F}});
  world.entities.push_back(std::move(child2D));

  runtime::InputState input;
  input.mousePosition = runtime::Vec2{.x = 25.0F, .y = 50.0F};
  input.mouseScroll = runtime::Vec2{.x = 1.25F, .y = -0.5F};

  // The composition root owns the prefab service and injects it; the host no
  // longer constructs one, so a test that exercises prefab instantiation has to
  // supply the same shared service the application would.
  runtime::RuntimePrefabService prefabService;
  prefabService.configure(project.projectDirectory);
  runtime::LuaScriptHost host;
  host.setPrefabService(&prefabService);
  std::string luaError;
  if (!host.initialize(world, input, nullptr, luaError)) {
    std::cerr << "Lua host failed to initialize: " << luaError << '\n';
    return 1;
  }
  if (!host.loadWorldScripts(project, world, luaError)) {
    std::cerr << "Lua scripts failed to load: " << luaError << '\n';
    return 1;
  }

  host.setViewport(100, 100);
  if (!initializePendingEntities(host, world, projectDirectory)) {
    std::cerr
        << "Pending direct-ID configuration or replication capture failed.\n";
    return 1;
  }
  host.start();
  if (host.saveString("test", "pending_prefab_configured") != "passed") {
    std::cerr
        << "Lua prefab initialization failed within one lifecycle callback.\n";
    return 1;
  }
  const auto *configured = findEntity(world, "pending_direct_probe");
  const auto *sprite =
      configured ? configured->component<SpriteComponent>() : nullptr;
  if (!sprite || sprite->size.x != 4.0F || sprite->layer != "foreground" ||
      sprite->sortingOrder != 7 ||
      sprite->material != "asset://materials/probe" ||
      !findEntity(world, "pending_prefab_probe/root")) {
    std::cerr
        << "Pending entity configuration did not survive command commit.\n";
    return 1;
  }
  host.setTimeScale(0.5F);
  host.beginFrame(0.2F);
  host.advanceFixedTime(1.0F / 60.0F);
  if (std::abs(host.deltaTime() - 0.1F) > 0.0001F ||
      std::abs(host.unscaledDeltaTime() - 0.2F) > 0.0001F ||
      std::abs(host.gameTime() - 0.1) > 0.0001 || host.fixedTime() <= 0.0 ||
      host.frameCount() != 1) {
    std::cerr << "Scaled and unscaled runtime clocks diverged.\n";
    return 1;
  }
  host.setPaused(true);
  host.beginFrame(0.25F);
  if (host.deltaTime() != 0.0F || host.unscaledDeltaTime() != 0.25F ||
      host.frameCount() != 2) {
    std::cerr << "Paused runtime clock did not preserve unscaled time.\n";
    return 1;
  }
  host.setPaused(false);
  host.setApplicationFocused(false);
  host.setApplicationSuspended(true);
  if (host.applicationFocused() || !host.applicationSuspended()) {
    std::cerr << "Application focus/suspend state was not retained.\n";
    return 1;
  }
  host.setApplicationFocused(true);
  host.setApplicationSuspended(false);
  if (host.saveString("test", "dynamic_create").has_value() ||
      !host.setEntityEnabled("ent_dynamic_script", true)) {
    std::cerr << "Disabled dynamic LuaScript started before being enabled.\n";
    return 1;
  }
  host.update(0.0F);
  if (host.saveString("test", "dynamic_create") != "called" ||
      host.saveString("test", "dynamic_start") != "called") {
    std::cerr
        << "Dynamically created LuaScript missed create/start lifecycle.\n";
    return 1;
  }
  if (!host.removeEntityComponent("ent_dynamic_script", "LuaScript")) {
    std::cerr << "Dynamic LuaScript removal was not queued.\n";
    return 1;
  }
  host.update(0.0F);
  if (host.saveString("test", "dynamic_destroy") != "called" ||
      host.hasEntityComponent("ent_dynamic_script", "LuaScript")) {
    std::cerr << "Dynamically removed LuaScript missed destroy lifecycle.\n";
    return 1;
  }
  if (host.saveString("test", "profile") != "migrated") {
    std::cerr
        << "Save.read/write migration hook did not migrate profile data.\n";
    return 1;
  }
  if (host.saveString("test", "structured_save") != "passed") {
    std::cerr << "Structured game-state Lua save did not round-trip.\n";
    return 1;
  }
  if (host.saveString("test", "random_state") != "exact") {
    std::cerr << "Lua deterministic random state was not string-safe.\n";
    return 1;
  }
  if (host.saveString("test", "cutscene") != "playing" ||
      host.saveString("test", "cutscene_paused") != "true") {
    std::cerr
        << "Cutscene Lua API did not report expected state transitions.\n";
    return 1;
  }
  if (host.saveNumber("test", "max_fps").value_or(0.0F) != 144.0F) {
    std::cerr << "Runtime max FPS Lua API did not persist expected value.\n";
    return 1;
  }
  if (host.saveString("test", "script_properties") != "generic") {
    std::cerr << "Generic LuaScript properties were not copied into Lua script "
                 "fields.\n";
    return 1;
  }
  const auto buttonStartNode = std::ranges::find_if(
      world.ui.nodes, [](const runtime::ui::UiNode &element) {
        return element.id == "button_start";
      });
  if (host.saveString("test", "button_label") != "updated" ||
      buttonStartNode == world.ui.nodes.end() ||
      buttonStartNode->text != "GO") {
    std::cerr << "Hud.set_text did not update the HUD button label.\n";
    return 1;
  }
  if (host.saveString("test", "accessibility_snapshot") != "passed") {
    std::cerr
        << "Hud.accessibility_snapshot did not expose live UI semantics.\n";
    return 1;
  }
  if (host.saveString("test", "variable_virtual_layout") != "passed") {
    std::cerr << "Hud.virtual_layout did not expose persistent variable-height "
                 "virtualization.\n";
    return 1;
  }
  const auto hudProbe = std::ranges::find_if(
      world.ui.nodes, [](const runtime::ui::UiNode &element) {
        return element.id == "hud_probe";
      });
  if (host.saveString("test", "hud_font_size") != "updated" ||
      hudProbe == world.ui.nodes.end() || hudProbe->fontSize != 44.0F) {
    std::cerr << "Hud.set_font_size did not update the HUD font size.\n";
    return 1;
  }
  if (host.saveString("test", "hud_font") != "updated" ||
      hudProbe == world.ui.nodes.end() ||
      hudProbe->font != "asset://fonts/probe") {
    std::cerr << "Hud.set_font did not update the HUD font.\n";
    return 1;
  }
  if (host.saveString("test", "hud_animation_properties") != "updated" ||
      buttonStartNode == world.ui.nodes.end() ||
      buttonStartNode->layout.size.x != 40.0F ||
      buttonStartNode->layout.size.y != 90.0F ||
      buttonStartNode->resolved.width != 40.0F ||
      buttonStartNode->resolved.height != 90.0F ||
      buttonStartNode->color.a != 0.25F ||
      buttonStartNode->hoverColor.a != 0.25F ||
      buttonStartNode->textColor.a != 0.25F) {
    std::cerr << "HUD animation property setters did not update the expected "
                 "elements.\n";
    return 1;
  }
  if (host.saveString("test", "hud_canvas_size") != "updated") {
    std::cerr << "Hud.canvas_size did not expose authored canvas dimensions.\n";
    return 1;
  }
  if (host.saveString("test", "dynamic_hud") != "passed" ||
      !host.hudNodeHandle("runtime_row") ||
      host.hudNodeHandle("runtime_row_copy")) {
    std::cerr << "Dynamic HUD or Unicode Text Lua APIs failed.\n";
    return 1;
  }
  const auto styled =
      std::ranges::find(world.ui.nodes, "styled_hud", &ui::UiNode::id);
  if (host.saveString("test", "hud_tree") != "passed" ||
      styled == world.ui.nodes.end() || styled->cornerRadius != 7 ||
      styled->borderWidth != 2 ||
      std::abs(styled->backgroundColor.r - 0.2F) > 0.001F ||
      !host.hudNodeHandle("styled_child")) {
    std::cerr << "Declarative HUD tree creation lost styling or atomicity.\n";
    return 1;
  }
  ui::UiLayoutEngine{}.ensure(world.ui, world.ui.canvasSize);
  const auto hudImageNode = std::ranges::find_if(
      world.ui.nodes, [](const runtime::ui::UiNode &element) {
        return element.id == "hud_image";
      });
  if (hudImageNode == world.ui.nodes.end() ||
      hudImageNode->resolved.x != 18.0F || hudImageNode->resolved.y != 24.0F ||
      hudImageNode->animation != "asset://animations/test" ||
      hudImageNode->animationFrame != 3) {
    std::cerr << "HUD geometry mutation did not refresh resolved layout.\n";
    return 1;
  }
  const auto stableLayoutRevision = world.ui.layoutRevision();
  host.setViewport(100, 100);
  if (!host.setHudRect("hud_image", 18, 24, hudImageNode->layout.size.x,
                       hudImageNode->layout.size.y) ||
      world.ui.layoutRevision() != stableLayoutRevision) {
    std::cerr << "Unchanged HUD geometry or viewport rebuilt cached layout.\n";
    return 1;
  }
  for (int position = 19; position <= 118; ++position) {
    if (!host.setHudPosition("hud_image", static_cast<float>(position), 25) ||
        !host.setHudSize("hud_image", 31, 32)) {
      std::cerr << "HUD geometry setter failed.\n";
      return 1;
    }
  }
  if (world.ui.layoutRevision() != stableLayoutRevision) {
    std::cerr << "HUD setters eagerly recomputed layout inside a mutation batch.\n";
    return 1;
  }
  static_cast<void>(host.hudAccessibilitySnapshot());
  if (hudImageNode->resolved.x != 118 || hudImageNode->resolved.width != 31 ||
      world.ui.layoutRevision() != stableLayoutRevision + 1) {
    std::cerr << "HUD geometry consumer did not resolve the complete mutation batch.\n";
    return 1;
  }
  const runtime::Entity *tintedSprite =
      runtime::findEntity(world, "ent_tinted_sprite");
  if (host.saveString("test", "sprite_color") != "updated" ||
      tintedSprite == nullptr ||
      !tintedSprite->hasComponent<SpriteComponent>() ||
      tintedSprite->component<SpriteComponent>()->color.r != 0.45F ||
      tintedSprite->component<SpriteComponent>()->color.g != 0.55F ||
      tintedSprite->component<SpriteComponent>()->color.b != 0.65F ||
      tintedSprite->component<SpriteComponent>()->color.a != 0.75F ||
      tintedSprite->component<SpriteComponent>()->size.x != 2.5F ||
      tintedSprite->component<SpriteComponent>()->size.y != 0.5F) {
    std::cerr
        << "Sprite color Lua API did not create and update a tinted sprite.\n";
    return 1;
  }
  const runtime::Entity *pendingMesh =
      runtime::findEntity(world, "ent_pending_mesh");
  const auto *pendingMeshRenderer =
      pendingMesh == nullptr
          ? nullptr
          : pendingMesh->component<runtime::MeshRendererComponent>();
  if (host.saveString("test", "pending_mesh") != "attached" ||
      pendingMeshRenderer == nullptr ||
      pendingMeshRenderer->vertices.size() != 3 ||
      pendingMeshRenderer->normals.size() != 3 ||
      pendingMeshRenderer->uvs.size() != 3 ||
      pendingMeshRenderer->material != "asset://materials/test" ||
      pendingMeshRenderer->renderLayer != "world" ||
      !pendingMeshRenderer->hasBounds ||
      pendingMeshRenderer->boundsMax.x != 1.0F ||
      pendingMeshRenderer->boundsMax.z != 1.0F) {
    std::cerr << "ProceduralMesh.apply did not configure a same-frame pending "
                 "entity.\n";
    return 1;
  }
  if (host.saveString("test", "voxel_mesh_visibility") != "passed") {
    std::cerr << "Procedural voxel meshing did not preserve exposed-face, "
                 "adjacency, or malformed-input behavior.\n";
    return 1;
  }
  const runtime::Entity *isoCreated =
      runtime::findEntity(world, "ent_iso_created");
  const runtime::IsoTransformComponent resolvedIso =
      isoCreated == nullptr ? runtime::IsoTransformComponent{}
                            : runtime::worldIsoTransform(world, *isoCreated);
  if (isoCreated == nullptr ||
      !isoCreated->hasComponent<IsoTransformComponent>() ||
      !isoCreated->hasComponent<BuildableComponent>() ||
      isoCreated->component<IsoTransformComponent>()->tile.x != 4.0F ||
      isoCreated->component<IsoTransformComponent>()->tile.y != 7.0F ||
      isoCreated->component<IsoTransformComponent>()->parent !=
          "ent_iso_parent" ||
      resolvedIso.tile.x != 5.0F || resolvedIso.tile.y != 9.0F ||
      resolvedIso.height != 0.75F ||
      isoCreated->component<IsoTransformComponent>()->footprint.x != 2.0F ||
      !isoCreated->component<BuildableComponent>()->blocksMovement) {
    std::cerr << "Entity.create did not delegate authored isometric "
                 "components to the component registry.\n";
    return 1;
  }
  if (host.saveString("test", "network_array_roundtrip") != "passed") {
    std::cerr << "Network Lua message encoding did not preserve array-style "
                 "tables.\n";
    return 1;
  }
  if (host.saveString("test", "network_http_probe") != "passed") {
    std::cerr << "HTTP Lua API did not reject an unsupported URL scheme.\n";
    return 1;
  }
  if (host.saveString("test", "http_options_probe") != "passed") {
    std::cerr
        << "HTTP Lua API did not reject conflicting request body options.\n";
    return 1;
  }
  if (host.saveString("test", "script_event") != "script") {
    std::cerr << "Script @OnEvent did not handle emitted event.\n";
    return 1;
  }
  if (host.saveString("test", "module_event") != "module") {
    std::cerr
        << "Project-listed module @OnEvent did not handle emitted event.\n";
    return 1;
  }
  if (!host.setEntityPosition3D("ent_3d_mover", 1.0F, 0.5F, 0.0F)) {
    std::cerr << "Transform3D.set_position failed for test mover.\n";
    return 1;
  }
  const std::optional<runtime::Vec3> moved3D =
      host.entityPosition3D("ent_3d_mover");
  if (!moved3D.has_value() || moved3D->x != 1.0F) {
    std::cerr << "Transform3D.set_position did not directly author the "
                 "requested transform.\n";
    return 1;
  }
  if (!host.setEntityPosition3D("ent_3d_mover", -1.0F, 0.5F, 0.0F)) {
    std::cerr << "Transform3D.set_position failed for sphere test mover.\n";
    return 1;
  }
  const std::optional<runtime::Vec3> sphereBlocked3D =
      host.entityPosition3D("ent_3d_mover");
  if (!sphereBlocked3D.has_value() || sphereBlocked3D->x != -1.0F) {
    std::cerr << "Transform3D.set_position retained legacy collision "
                 "resolution.\n";
    return 1;
  }
  if (!host.setRigidbodyVelocity3D("ent_3d_mover", 2.0F, 0.0F, 0.0F) ||
      !host.getRigidbodyVelocity3D("ent_3d_mover") ||
      host.getRigidbodyVelocity3D("ent_3d_mover")->x != 2.0F) {
    std::cerr << "Public Rigidbody3D velocity service failed.\n";
    return 1;
  }
  const runtime::Entity *child = runtime::findEntity(world, "ent_3d_child");
  if (child == nullptr || runtime::worldPosition3D(world, *child).y != 2.5F) {
    std::cerr << "Transform3D parent world position did not include parent "
                 "transform.\n";
    return 1;
  }
  const runtime::Entity *child2DLookup =
      runtime::findEntity(world, "ent_2d_child");
  if (child2DLookup == nullptr ||
      runtime::worldPosition2D(world, *child2DLookup).x != 4.0F ||
      runtime::worldPosition2D(world, *child2DLookup).y != 6.0F) {
    std::cerr << "Transform2D parent world position did not include parent "
                 "transform.\n";
    return 1;
  }
  world.physicsContacts.push_back({.entityId = "probe",
                                   .otherEntityId = "floor",
                                   .phase = "enter"});
  host.update(1.0F / 60.0F);
  world.physicsContacts.clear();
  if (host.saveString("test", "physics_event") != "probe:floor:enter") {
    std::cerr << "Subscribed physics event was skipped by Lua dispatch.\n";
    return 1;
  }
  if (host.saveString("test", "space") != "up") {
    std::cerr << "Input.key_down returned true for an unpressed key.\n";
    return 1;
  }
  input.keysPressed.insert("escape");
  host.update(1.0F / 60.0F);
  if (host.saveString("test", "escape_pressed") != "pressed") {
    std::cerr << "Input.key_pressed did not report a pressed key.\n";
    return 1;
  }
  input.keysPressed.clear();
  host.update(1.0F / 60.0F);
  if (host.saveString("test", "escape_pressed") != "released") {
    std::cerr << "Input.key_pressed stayed true after the press frame.\n";
    return 1;
  }

  input.mouseButtonsDown.insert("left");
  host.update(1.0F / 60.0F);
  if (host.saveString("test", "clicked") != "button_start") {
    std::cerr << "HUD button click did not reach Lua on_ui_event.\n";
    return 1;
  }
  if (host.saveString("test", "ui_submit_event") !=
          "submit:button_start:mouse" ||
      host.saveString("test", "ui_submit_callback") != "submit:button_start") {
    std::cerr << "Typed UI submit event did not reach Lua callbacks.\n";
    return 1;
  }
  if (host.saveString("test", "ui_pointer_capture") != "captured") {
    std::cerr
        << "Input.ui_pointer_captured did not expose HUD click ownership.\n";
    return 1;
  }
  if (host.saveString("test", "annotated_action") !=
      "test.annotated:button_start") {
    std::cerr << "@HandleAction did not dispatch to annotated Lua function.\n";
    return 1;
  }

  if (host.saveString("test", "action_after_hud_rebuild") !=
          "test.annotated:button_start" ||
      host.hudText("action_child_512") != "512") {
    std::cerr << "HUD rebuild invalidated the remaining action callbacks.\n";
    return 1;
  }

  input.mouseButtonsDown.clear();
  host.update(1.0F / 60.0F);
  input.mousePosition = runtime::Vec2{.x = 75.0F, .y = 50.0F};
  input.mouseButtonsDown.insert("left");
  host.update(1.0F / 60.0F);
  if (host.saveString("test", "module_action") != "test.module:button_module") {
    std::cerr << "Project-listed Lua module @HandleAction did not dispatch.\n";
    return 1;
  }

  // The Lua service index must observe structural edits made outside the VM.
  WorldCommandBuffer lookupCommands;
  Entity lookupProbe;
  lookupProbe.id = "lookup_probe";
  lookupProbe.setComponent<Transform3DComponent>(Transform3DComponent{});
  if (!lookupCommands.create(world, std::move(lookupProbe)))
    return 1;
  (void)lookupCommands.flush(world);
  if (!host.setEntityPosition3D("lookup_probe", 4, 5, 6) ||
      host.entityPosition3D("lookup_probe")->y != 5) {
    std::cerr << "Lua lookup missed appended entity\n";
    return 1;
  }
  Entity replacement;
  replacement.id = "lookup_probe";
  replacement.setComponent<Transform2DComponent>(Transform2DComponent{});
  if (!lookupCommands.create(world, std::move(replacement), true))
    return 1;
  (void)lookupCommands.flush(world);
  if (host.setEntityPosition3D("lookup_probe", 1, 2, 3) ||
      !host.setEntityPosition("lookup_probe", 7, 8)) {
    std::cerr << "Lua lookup retained replaced component storage\n";
    return 1;
  }
  if (!lookupCommands.destroy(world, "lookup_probe"))
    return 1;
  (void)lookupCommands.flush(world);
  if (host.entityPosition("lookup_probe")) {
    std::cerr << "Lua lookup retained destroyed entity\n";
    return 1;
  }

  host.destroy();
  std::filesystem::remove_all(projectDirectory, error);
  return 0;
}
