local Entity = require("demi.entity")
local Prefab = require("demi.prefab")
local Transform = require("demi.transform3d")
local Hex = require("empires.hex")
local Catalog = require("empires.catalog")
local Art = require("empires.art")
local Formation = require("empires.formation")
local Camera = require("demi.camera3d")
local Feedback = require("empires.movement_feedback")
local View = {}
View.__index = View
local next_generation = 0
View.colors = {
    {0.15, 0.72, 0.95, 1}, {0.95, 0.29, 0.19, 1}, {0.89, 0.67, 0.13, 1},
    {0.64, 0.35, 0.88, 1}, {0.24, 0.80, 0.38, 1}, {0.95, 0.39, 0.68, 1},
}

local function model(id, asset, position, scale, tint)
    local renderer = {model = "asset://empires/" .. asset}
    if tint then
        renderer.color = tint
        renderer.surface_mode = "transparent"
        renderer.casts_shadows = false
    end
    return Entity.create(id, {components = {
        Transform3D = {position = position, scale = scale or {1, 1, 1}},
        MeshRenderer = renderer,
    }})
end

function View.new(map)
    next_generation = next_generation + 10000
    local self = setmetatable({map = map, objects = {}, beams = {}, props = {}, terrain = {}, generation = next_generation}, View)
    self.feedback = Feedback.new(map, next_generation)
    local terrain_groups = {}
    local function terrain_model(id, asset, position, scale, tint, rotation)
        id = "terrain/" .. map.seed .. "/" .. id
        local resource = id:find("/ore/", 1, true) or id:find("/resource/", 1, true)
        if tint or resource then
            assert(model(id, asset, position, scale, tint), "Could not create terrain " .. id)
            self.terrain[#self.terrain + 1] = id
            return id
        end
        -- Small spatial batches keep culling useful while sharing the imported
        -- model/material setup across repeated terrain and stone columns.
        local key = asset .. "/" .. math.floor(position[1] / 24) .. "/" .. math.floor(position[3] / 24)
        local group = terrain_groups[key]
        if not group then
            group = {asset = asset, transforms = {}}
            terrain_groups[key] = group
        end
        group.transforms[id] = {position = position, scale = scale or {1, 1, 1},
            rotation = {0, rotation or 0, 0}}
        return id
    end
    if not Entity.exists("ocean") then
        assert(Entity.create("ocean", {components = {
            Transform3D = {position = {0, -0.37, 0}, scale = {1000, 0.1, 1000}},
            MeshRenderer = {shape = "cube", color = {0.18, 0.40, 0.65, 1}, casts_shadows = false},
        }}))
    end
    for index, tile in ipairs(map.tiles) do
        local x, z = Hex.world(tile.q, tile.r)
        local y = Hex.surface(map, tile.q, tile.r)
        local asset = tile.kind
        if map.theme == "winter" and asset == "forest" then
            asset = "snow_forest"
        end
        if tile.kind == "bridge" then
            -- Two half-spans meet at the hex center. A diagonal axial route
            -- can change heading here; a single incoming span left visible gaps.
            for side, angle in ipairs({tile.bridge_angle or 0, tile.bridge_exit_angle or tile.bridge_angle or 0}) do
                local offset = side == 1 and -0.7 or 0.7
                terrain_model("bridge/" .. index .. "/" .. side, "tiles/bridge",
                    {x + math.cos(angle) * offset, y, z - math.sin(angle) * offset}, {0.5, 1, 1}, nil, angle)
            end
        elseif not Hex.water(tile) then
            local rotation = tile.kind == "forest" and index % 6 * math.pi / 3 or 0
            terrain_model("hex/" .. index, "tiles/" .. asset, {x, y, z}, nil, nil, rotation)
        elseif tile.shallow then
            terrain_model("shallows/" .. index, "tiles/water", {x, -0.295, z}, nil,
                {1, 1, 1, tile.shallow == 1 and 0.30 or 0.14})
        end
        if y > 0 and tile.kind ~= "bridge" then
            local stone = tile.kind == "sand" and "sand_cliff" or (map.theme == "winter" and "snow_cliff" or "cliff")
            terrain_model("cliff/" .. index, "tiles/" .. stone, {x, y - 0.72, z}, {1, y + 0.08, 1})
        end
        if tile.kind == "mountain" then
            terrain_model("rock/" .. index, "rock", {x, y, z})
        elseif tile.kind == "gold" then
            local id = terrain_model("ore/" .. index, "ore", {x, y, z})
            self.props[Hex.key(tile.q, tile.r)] = {id}
        elseif tile.kind == "farmland" or tile.kind == "oil_water" then
            local id = "resource/" .. index
            id = terrain_model(id, tile.kind == "farmland" and "farmland" or "oil_marker", {x, y + 0.02, z})
            self.props[Hex.key(tile.q, tile.r)] = {id}
        end
    end
    local group_keys = {}
    for key in pairs(terrain_groups) do
        group_keys[#group_keys + 1] = key
    end
    table.sort(group_keys)
    for _, key in ipairs(group_keys) do
        local group = terrain_groups[key]
        local id = "terrain/" .. map.seed .. "/batch/" .. key
        assert(Entity.create(id, {components = {
            Transform3D = {},
            MeshRenderer = {model = "asset://empires/" .. group.asset},
            MeshInstances3D = {transforms = group.transforms},
        }}), "Could not create terrain batch " .. id)
        self.terrain[#self.terrain + 1] = id
    end
    if not Entity.exists("selection") then
        Entity.create("selection", {components = {
            Transform3D = {position = {0, -10, 0}},
            MeshRenderer = {model = "asset://empires/selection_ring", color = {1, 0.88, 0.22, 1}, casts_shadows = false},
        }})
        Entity.create("preview", {components = {
            Transform3D = {position = {0, -10, 0}},
            MeshRenderer = {model = "asset://empires/tiles/snow", color = {0.4, 1, 0.65, 1}},
        }})
    end
    return self
end

function View:sync(state)
    self.feedback:sync(state)
    local alive, occupied = {}, {}
    local formations = Formation.layout(state.objects)
    for _, object in ipairs(state.objects) do
        alive[object.id] = true
        local definition = Catalog[object.kind]
        if definition.building then
            occupied[Hex.key(object.q, object.r)] = true
        end
        local x, z = object.x, object.z
        if not x then
            x, z = Hex.world(object.q, object.r)
        end
        local formation = formations[object.id] or {x = 0, z = 0, scale = 1, count = 1}
        x, z = x + formation.x, z + formation.z
        local y = (object.y or Hex.surface(self.map, object.q, object.r, definition.naval)) + (definition.naval and 0.08 or 0.07)
        local existing = self.objects[object.id]
        if not existing then
            local id = "match/" .. self.generation .. "/piece/" .. object.id
            assert(Prefab.instantiate("prefab://empires/" .. object.kind, {
                id = id, position = {x, y, z},
                overrides = {team = {components = {MeshRenderer = {color = View.colors[object.owner]}}}},
            }), "Could not instantiate " .. object.kind)
            existing = {id = id .. "/root", instance = id, x = x, y = y, z = z, animated = definition.animated}
            self.objects[object.id] = existing
        end
        if existing.tx ~= x or existing.ty ~= y or existing.tz ~= z then
            existing.start_x, existing.start_y, existing.start_z = existing.x, existing.y, existing.z
            existing.elapsed = 0
        end
        existing.tx, existing.ty, existing.tz = x, y, z
        existing.owner = object.owner
        existing.moving = object.moving or (object.path and #object.path > 0) or false
        existing.working = object.working == true
        local work_target = object.work_target or object.job
        local site
        if work_target then
            for _, candidate in ipairs(state.objects) do
                if candidate.id == work_target then
                    site = candidate
                    break
                end
            end
        end
        existing.facing_x = site and site.x or nil
        existing.facing_z = site and site.z or nil
        existing.scale = formation.scale
        existing.stack_count = formation.count
        local art = Art[definition.model] or {scale = 1, offset = {0, 0, 0}}
        existing.bounds = art.size or {0.7, 0.94, 0.7}
        if existing.applied_scale ~= formation.scale then
            local scale = art.scale * formation.scale
            Transform.set_scale(existing.instance .. "/model", scale, scale, scale)
            Transform.set_position(existing.instance .. "/model", art.offset[1] * formation.scale,
                art.offset[2] * formation.scale, art.offset[3] * formation.scale)
            local marker = formation.scale * (definition.animated and 0.42 or 1)
            Transform.set_scale(existing.instance .. "/team", marker, 1, marker)
            existing.applied_scale = formation.scale
        end
        existing.progress = object.progress
        local constructing = object.progress > 0
        if existing.constructing ~= constructing then
            local model_id = existing.instance .. "/model"
            Entity.set_field(model_id, "MeshRenderer", "surface_mode", constructing and "transparent" or "opaque")
            Entity.set_field(model_id, "MeshRenderer", "color", constructing and {0.5, 0.85, 1, 0.35} or {1, 1, 1, 1})
            Entity.set_field(model_id, "MeshRenderer", "casts_shadows", not constructing)
            existing.constructing = constructing
        end
    end
    for _, object in ipairs(state.objects) do
        local existing = self.objects[object.id]
        local target = object.shot and self.objects[object.shot]
        if existing and target and object.shot_tick and object.shot_tick ~= existing.shot_tick
            and state.tick - object.shot_tick <= 1 then
            self:show_shot(object, existing, target)
            existing.shot_tick = object.shot_tick
        end
    end
    for id, object in pairs(self.objects) do
        if not alive[id] then
            Prefab.release(object.instance)
            self.objects[id] = nil
        end
    end
    for key, ids in pairs(self.props) do
        for _, id in ipairs(ids) do
            Entity.set_enabled(id, not occupied[key])
        end
    end
end

function View:hit_test(screen_x, screen_y, width, height)
    local hits = {}
    for id, object in pairs(self.objects) do
        local bounds = object.bounds
        local scale = object.scale or 1
        local angle = object.angle or 0
        local cosine, sine = math.cos(angle), math.sin(angle)
        local left, top = math.huge, math.huge
        local right, bottom = -math.huge, -math.huge
        for _, x_sign in ipairs({-1, 1}) do
            for _, z_sign in ipairs({-1, 1}) do
                for _, y_sign in ipairs({0, 1}) do
                    local x = x_sign * bounds[1] * scale / 2
                    local z = z_sign * bounds[3] * scale / 2
                    local point = Camera.world_to_screen("camera", object.x + x * cosine + z * sine,
                        object.y + y_sign * bounds[2] * scale, object.z + z * cosine - x * sine, width, height)
                    if point then
                        left, right = math.min(left, point[1]), math.max(right, point[1])
                        top, bottom = math.min(top, point[2]), math.max(bottom, point[2])
                    end
                end
            end
        end
        if screen_x >= left and screen_x <= right and screen_y >= top and screen_y <= bottom then
            local dx = (screen_x - (left + right) / 2) / math.max(1, right - left)
            local dy = (screen_y - (top + bottom) / 2) / math.max(1, bottom - top)
            hits[#hits + 1] = {id = id, score = dx * dx + dy * dy}
        end
    end
    table.sort(hits, function(left, right)
        return left.score < right.score or (left.score == right.score and left.id < right.id)
    end)
    return hits
end

function View:show_shot(object, source, target)
    local id = "match/" .. self.generation .. "/beam/" .. object.id
    local core = object.kind == "core"
    local beam = self.beams[id]
    if not beam then
        assert(Entity.create(id, {components = {
            Transform3D = {},
            MeshRenderer = {shape = "cube", color = core and {0.25, 0.95, 1, 1} or {1, 0.8, 0.3, 1},
                surface_mode = "additive", casts_shadows = false},
        }}), "Could not create the shot effect")
        beam = {id = id}
        self.beams[id] = beam
    end
    beam.source = source
    beam.target = target
    beam.core = core
    self:position_beam(beam)
    Entity.set_enabled(id, true)
    beam.remaining = core and 0.32 or 0.1
end

function View:position_beam(beam)
    local source, target, core = beam.source, beam.target, beam.core
    local emitter_height = core and math.max(1.25, source.bounds[2] * 0.75) or 0.65 * (source.scale or 1)
    local start_y = source.y + emitter_height
    local end_y = target.y + 0.5 * (target.scale or 1)
    local dx, dy, dz = target.x - source.x, end_y - start_y, target.z - source.z
    local length = math.sqrt(dx * dx + dy * dy + dz * dz)
    local thickness = core and 0.09 or 0.025
    Transform.set_position(beam.id, (source.x + target.x) / 2, (start_y + end_y) / 2, (source.z + target.z) / 2)
    Transform.set_scale(beam.id, thickness, thickness, math.max(length, 0.01))
    assert(Transform.look_at(beam.id, target.x, end_y, target.z), "Could not aim the shot effect")
end

function View:update(dt, selected, army)
    self.feedback:update(dt)
    local group = {}
    for _, id in ipairs(army or {}) do
        group[id] = true
    end
    for id, object in pairs(self.objects) do
        local highlighted = group[id] == true
        if object.group_selected ~= highlighted then
            Entity.set_field(object.instance .. "/team", "MeshRenderer", "color",
                highlighted and {1, 0.88, 0.22, 1} or View.colors[object.owner])
            object.group_selected = highlighted
        end
        object.elapsed = object.elapsed + dt
        local fraction = math.min(1, object.elapsed / 0.2)
        local previous_x, previous_z = object.x, object.z
        object.x = object.start_x + (object.tx - object.start_x) * fraction
        object.y = object.start_y + (object.ty - object.start_y) * fraction
        object.z = object.start_z + (object.tz - object.start_z) * fraction
        local dx, dz = object.x - previous_x, object.z - previous_z
        if object.animated then
            local moving = dx * dx + dz * dz > 0.000001
            local clip = moving and "Walk" or (object.working and "Build" or "Idle")
            if object.clip ~= clip then
                Entity.set_field(object.instance .. "/model", "AnimationPlayer3D", "clip_name", clip)
                Entity.set_field(object.instance .. "/model", "AnimationPlayer3D", "speed", (moving or object.working) and 1.5 or 1)
                object.clip = clip
            end
        end
        local facing_x, facing_z = dx, dz
        if object.working and object.facing_x then
            facing_x, facing_z = object.facing_x - object.x, object.facing_z - object.z
        end
        if facing_x * facing_x + facing_z * facing_z > 0.000001 then
            local target_angle = math.atan(facing_x, facing_z)
            local angle = object.angle or target_angle
            local difference = (target_angle - angle + math.pi) % (2 * math.pi) - math.pi
            object.angle = angle + difference * math.min(1, dt * 10)
            Transform.set_rotation(object.id, 0, object.angle, 0)
        end
        Transform.set_position(object.id, object.x, object.y, object.z)
    end
    for _, beam in pairs(self.beams) do
        if beam.remaining then
            beam.remaining = beam.remaining - dt
            if beam.remaining <= 0 then
                Entity.set_enabled(beam.id, false)
                beam.remaining = nil
            else
                self:position_beam(beam)
            end
        end
    end
    local selection = selected and self.objects[selected]
    if selection then
        Transform.set_position("selection", selection.x, selection.y - 0.045, selection.z)
        local radius = selection.animated and 0.55 or selection.scale or 1
        Transform.set_scale("selection", radius, 1, radius)
    else
        Transform.set_position("selection", 0, -10, 0)
    end
end

function View:preview(q, r, allowed, kind)
    if q then
        local x, z = Hex.world(q, r)
        local y = Hex.surface(self.map, q, r)
        Transform.set_position("preview", x, y + 0.03, z)
        Transform.set_scale("preview", 0.93, 0.15, 0.93)
        local color = allowed and {0.3, 1, 0.4, 0.45} or {1, 0.2, 0.15, 0.45}
        Entity.set_field("preview", "MeshRenderer", "color", color)
        if self.preview_kind ~= kind and kind then
            if self.preview_instance then
                Prefab.release(self.preview_instance)
            end
            self.preview_serial = (self.preview_serial or 0) + 1
            self.preview_instance = "blueprint_preview/" .. self.preview_serial
            assert(Prefab.instantiate("prefab://empires/" .. kind, {
                id = self.preview_instance, position = {x, y + 0.04, z},
                overrides = {team = {enabled = false}, model = {components = {
                    MeshRenderer = {color = color, surface_mode = "transparent", casts_shadows = false},
                }}},
            }))
            self.preview_kind = kind
        end
        if self.preview_instance then
            Transform.set_position(self.preview_instance .. "/root", x, y + (Catalog[kind].naval and 0.08 or 0.04), z)
            if self.preview_allowed ~= allowed then
                Entity.set_field(self.preview_instance .. "/model", "MeshRenderer", "color", color)
                self.preview_allowed = allowed
            end
        end
    else
        Transform.set_position("preview", 0, -10, 0)
        if self.preview_instance then
            Prefab.release(self.preview_instance)
            self.preview_instance = nil
            self.preview_kind = nil
            self.preview_allowed = nil
        end
    end
end

function View:clear()
    self.feedback:clear()
    self:preview(nil)
    for _, object in pairs(self.objects) do
        Prefab.release(object.instance)
    end
    self.objects = {}
    for _, beam in pairs(self.beams) do
        Entity.destroy(beam.id)
    end
    self.beams = {}
    self.generation = self.generation + 1
end

function View:destroy()
    self:clear()
    Entity.destroy_many(self.terrain)
    Transform.set_position("selection", 0, -10, 0)
end

return View
