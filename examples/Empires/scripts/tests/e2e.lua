local Test = require("demi.test")
local Hud = require("demi.hud")
local Entity = require("demi.entity")
local Camera = require("demi.camera3d")
local Input = require("demi.input")
local PlayState = require("empires.play_state")
local Hex = require("empires.hex")
local Catalog = require("empires.catalog")
local CameraRig = require("empires.camera")
local Simulation = require("empires.simulation")
local Construction = require("empires.construction")
local Network = require("demi.network")
local Snapshots = require("empires.snapshots")
local Debug = require("demi.debug")

local function active()
    return assert(PlayState.active, "Client started")
end

local function tap_tile(q, r)
    local x, z = Hex.world(q, r)
    local width, height = Input.viewport_size()
    local point = Camera.world_to_screen("camera", x, Hex.surface(active().map, q, r), z, width, height)
    Test.expect(point ~= nil, "Tile projects into the camera")
    local picked_q, picked_r = active():pick(point[1], point[2])
    Test.expect(picked_q == q and picked_r == r, "Camera picking round trip")
    local canvas_width, canvas_height = Hud.canvas_size()
    Test.tap(point[1] / width * canvas_width, point[2] / height * canvas_height)
    Test.wait(0.15)
end

local function tap_object(id)
    local object = active().view.objects[id]
    local width, height = Input.viewport_size()
    local point = Camera.world_to_screen("camera", object.x,
        object.y + object.bounds[2] * (object.scale or 1) * 0.5, object.z, width, height)
    local canvas_width, canvas_height = Hud.canvas_size()
    Test.tap(point[1] / width * canvas_width, point[2] / height * canvas_height)
    Test.wait(0.15)
end

local function find(kind)
    for _, object in ipairs(active().state.objects) do
        if object.owner == 1 and object.kind == kind then
            return object
        end
    end
end

local function count(kind)
    local result = 0
    for _, object in ipairs(active().state.objects) do
        if object.owner == 1 and object.kind == kind then
            result = result + 1
        end
    end
    return result
end

local tests = {
    {name = "Solo lobby launches a real 3D hex map with nested model prefabs", func = function()
        Test.expect_scene("scene://empires/main")
        Hud.set_visible("test_banner", true)
        Test.touch("solo")
        Test.wait(0.3)
        Test.expect(not active().lobby_visible and active().local_state ~= nil, "Solo is active")
        Test.expect(#active().state.players == 6, "Solo defaults to six empires")
        Test.expect(Entity.exists(active().view.terrain[1]), "Imported Blender hex exists")
        local id = active().view.objects[1].instance
        Test.expect(Entity.exists(id .. "/root") and Entity.exists(id .. "/model") and Entity.exists(id .. "/team"), "Prefab creates every child")
        Test.expect(Entity.parent(id .. "/model") == id .. "/root", "Model uses the composed hierarchy")
    end},
    {name = "World picking selects the Core and recruits through the real HUD", func = function()
        tap_tile(-8, 0)
        Test.expect(active().selected == 1, "Core selected through camera picking")
        Test.touch("train_builder")
        Test.expect(count("builder") == 1, "Recruiting queues a Builder instead of placing it")
        Test.wait_until(function() return count("builder") == 2 end, 12)
    end},
    {name = "Builders cooperate beside a placed income building with imported Build animations", func = function()
        Test.touch("build")
        Test.touch("build_farm")
        tap_tile(-8, 2)
        Test.expect(find("farm") ~= nil, "Farm blueprint placed")
        Test.expect(find("farm").q == -8 and find("farm").r == 2, "HUD tap cannot place a blueprint behind its card")
        Test.wait_until(function()
            local site = find("farm")
            local workers = Construction.crew(active().state, site)
            if #workers ~= 2 then
                return false
            end
            for _, worker in ipairs(workers) do
                local model = active().view.objects[worker.id].instance .. "/model"
                if not worker.working or Entity.get_config(model, "AnimationPlayer3D", "clip_name") ~= "Build" then
                    return false
                end
            end
            return true
        end, 8)
        local site = find("farm")
        local worker = Construction.crew(active().state, site)[1]
        local colleague = Construction.crew(active().state, site)[2]
        local distance = math.sqrt((worker.x - site.x) ^ 2 + (worker.z - site.z) ^ 2)
        Test.expect(distance < 1.7, "The Builder works next to the placed structure")
        local separation = math.sqrt((worker.x - colleague.x) ^ 2 + (worker.z - colleague.z) ^ 2)
        Test.expect(separation > 0.65, "Cooperating Builders occupy separate visible work positions")
        if os.getenv("EMPIRE_CAPTURE") == "1" then
            tap_object(worker.id)
            Debug.log("EMPIRES_CAPTURE_BUILD")
            Test.wait(1.0)
        end
        Test.wait_until(function() return find("farm").progress == 0 end, 12)
        local id = active().view.objects[find("farm").id].instance
        Test.expect(Entity.exists(id .. "/model"), "Supplied Farm GLB is instantiated")
    end},
    {name = "Production building trains single Gunners and ownership checks remain authoritative", func = function()
        Test.touch("build")
        Test.touch("build_camp")
        Test.expect(find("camp") == nil, "Choosing a card must not place a blueprint in the world")
        tap_tile(-9, 1)
        Test.expect(find("camp") ~= nil, "Training camp blueprint placed")
        Test.wait_until(function() return find("camp").progress == 0 end, 12)
        tap_tile(-9, 1)
        Test.expect(active().selected == find("camp").id, "Camp selected")
        Test.touch("train_gunner")
        Test.expect(count("gunner") == 0, "A Camp produces squads over time")
        Test.wait_until(function() return count("gunner") == 1 end, 12)
        local gold = active().state.players[1].gold
        local ok = Simulation.command(active().state, active().map, 1, {kind = "sell", id = 4})
        Test.expect(not ok and active().state.players[1].gold == gold, "Enemy ownership is enforced")
    end},
    {name = "Units travel continuously and switch between imported Walk and Idle clips", func = function()
        tap_object(2)
        Test.expect(active().selected == 2, "Builder selected")
        local builder = Simulation.find(active().state, 2)
        local before_x, before_z = builder.x, builder.z
        tap_tile(-6, 1)
        Test.expect(active().view.feedback.marker ~= nil, "Accepted move shows a blue destination")
        Test.expect(Entity.exists(active().view.feedback.marker.id), "Destination is a rendered scene object")
        Test.wait(0.25)
        Test.expect(builder.x ~= before_x or builder.z ~= before_z, "Builder moves between hex centers")
        local model = active().view.objects[2].instance .. "/model"
        Test.expect(Entity.get_config(model, "AnimationPlayer3D", "clip_name") == "Walk", "Imported walking clip is active")
        Test.wait_until(function() return not builder.path or #builder.path == 0 end, 8)
        Test.wait(0.3)
        Test.expect(Entity.get_config(model, "AnimationPlayer3D", "clip_name") == "Idle", "Idle clip resumes after arrival")
    end},
    {name = "AI movement renders green intentions and retires completed paths", func = function()
        local client = active()
        local actor = Simulation.find(client.state, 4)
        local original_path = actor.path
        local original_ai = client.state.players[actor.owner].is_ai
        client.state.players[actor.owner].is_ai = true
        local destination
        for _, direction in ipairs(Hex.directions) do
            local q, r = actor.q + direction[1], actor.r + direction[2]
            if Hex.can_step(client.map, actor.q, actor.r, q, r, false) then
                destination = {q, r}
                break
            end
        end
        Test.expect(destination ~= nil, "AI has a legal adjacent step")
        actor.path = {destination}
        client.view:sync(client.state)
        local id = client.view.feedback.prefix .. "/route/" .. actor.id
        Test.expect(Entity.exists(id), "AI intention has a real procedural ribbon")
        client.view.feedback:clear()
        client.view:sync(client.state)
        local replacement = client.view.feedback.prefix .. "/route/" .. actor.id
        Test.expect(replacement ~= id, "A same-frame reset uses fresh feedback identities")
        id = replacement
        Test.wait(0.03)
        Test.expect(Entity.exists(id), "The replacement survives deferred destruction")
        actor.path = nil
        client.state.players[actor.owner].is_ai = false
        client.view:sync(client.state)
        Test.wait(0.03)
        Test.expect(not Entity.exists(id), "Finished intention is removed")
        actor.path = original_path
        client.state.players[actor.owner].is_ai = original_ai
    end},
    {name = "Left drag selects a group without orders and right drag cancels then pans", func = function()
        local width, height = Input.viewport_size()
        local left, top, right, bottom = math.huge, math.huge, -math.huge, -math.huge
        local expected = 0
        for _, object in ipairs(active().state.objects) do
            local visual = active().view.objects[object.id]
            if object.owner == 1 and not Catalog[object.kind].building then
                local point = Camera.world_to_screen("camera", visual.x,
                    visual.y + visual.bounds[2] * (visual.scale or 1) / 2, visual.z, width, height)
                left, top = math.min(left, point[1] - 25), math.min(top, point[2] - 25)
                right, bottom = math.max(right, point[1] + 25), math.max(bottom, point[2] + 25)
                expected = expected + 1
            end
        end
        local original_order, issued = active().order, 0
        active().order = function(self, command)
            issued = issued + 1
            return original_order(self, command)
        end
        local cw, ch = Hud.canvas_size()
        if os.getenv("EMPIRE_CAPTURE") == "1" then
            Debug.log("EMPIRES_CAPTURE_BOX_SELECTION")
        end
        Test.swipe_xy(left / width * cw, top / height * ch, right / width * cw, bottom / height * ch, 1.5)
        active().order = original_order
        Test.wait(0.15)
        Test.expect(active().army and #active().army == expected and expected >= 3, "The drag selected every enclosed friendly troop")
        Test.expect(issued == 0, "A selection drag cannot issue move, attack or build orders")
        for _, id in ipairs(active().army) do
            local color = Entity.get_config(active().view.objects[id].instance .. "/team", "MeshRenderer", "color")
            Test.expect(color[1] > 0.99 and color[2] > 0.85 and color[3] < 0.3,
                "Every selected troop has visible group highlighting")
        end
        if os.getenv("EMPIRE_CAPTURE") == "1" then
            Debug.log("EMPIRES_CAPTURE_GROUP")
            Test.wait(1)
        end
        local before_x, before_z = active().pan_x, active().pan_z
        active():right_pointer(true, width / 2, height / 2)
        active():right_pointer(true, width / 2 + 120, height / 2 + 70)
        active():right_pointer(false, width / 2 + 120, height / 2 + 70)
        Test.expect(active().selected == nil and active().army == nil, "Right press cancels selection")
        Test.expect(active().pan_x < before_x and active().pan_z < before_z, "Holding and dragging right pans the camera")
        active():focus_home()
        Test.wait(0.3)
    end},
    {name = "Cancel resets selection, placement and the categorized Build menu together", func = function()
        Test.touch("build")
        Test.touch("build_farm")
        Test.expect(active().build_item == "farm", "Placement mode is active")
        Test.touch("cancel")
        Test.expect(active().selected == nil and active().build_item == nil and not active().build_visible,
            "The shared cancel operation leaves no active selection or placement")
        Test.expect(active().view.preview_instance == nil, "Placement preview is released")
    end},
    {name = "A produced enemy triggers the Core visible defensive laser", func = function()
        Hud.set_text("test_banner", "TEST: enemy laser-defense fixture")
        local state = active().local_state
        local enemy
        local camp
        for _, object in ipairs(state.objects) do
            if object.owner == 2 and object.kind == "camp" and object.progress == 0 then
                camp = object
            end
        end
        Test.expect(camp ~= nil, "AI has constructed a Camp")
        -- Supply a controlled production fixture without depending on the AI's
        -- economic build-order timing or placing a soldier directly.
        state.players[2].gold = math.max(state.players[2].gold, 95)
        local queued = Simulation.command(state, active().map, 2, {kind = "train", item = "gunner", id = camp.id})
        Test.expect(queued or #(camp.queue or {}) > 0, "Enemy soldier is produced at its Camp")
        Test.wait_until(function()
            for _, object in ipairs(state.objects) do
                if object.owner == 2 and object.kind == "gunner" then
                    enemy = object
                    return true
                end
            end
        end, 12)
        -- Arrange a firing-range fixture after normal AI production.
        enemy.q, enemy.r = -6, 0
        enemy.x, enemy.z = Hex.world(-6, 0)
        enemy.path = nil
        enemy.move_progress = nil
        Test.wait_until(function()
            for _, beam in pairs(active().view.beams) do
                if beam.id:match("/beam/1$") and beam.remaining and Entity.is_enabled(beam.id) then
                    return true
                end
            end
        end, 8)
        Test.expect(Simulation.find(state, 1).hp > 0, "One soldier cannot destroy the defended Core")
        if os.getenv("EMPIRE_CAPTURE") == "1" then
            Debug.log("EMPIRES_CAPTURE_LASER")
            Test.wait(5.0)
        end
    end},
    {name = "The complete six-player state crosses bounded TLS pages and publishes atomically", func = function()
        local state = Simulation.new(1001, 6)
        state.objects = {}
        for id = 1, Snapshots.max_objects do
            local unit = id <= Simulation.max_units * 6
            state.objects[#state.objects + 1] = {
                id = id, owner = (id - 1) % 6 + 1, kind = unit and "gunner" or "turret",
                q = -12, r = 9, x = -24.123456789, y = 2.123456789, z = 24.123456789,
                hp = 1400, progress = 0, path = {{1, 0}}, shot = 99999, shot_tick = 999999,
            }
        end
        local snapshot = Simulation.snapshot(state)
        -- Exercise the route-heavy wire bound as well as the maximum roster.
        for id = 1, Simulation.max_units * Simulation.max_players do
            snapshot.objects[id].ai_route = string.rep("0", 5000)
        end
        local pages = Snapshots.pages(snapshot)
        local assembler = Snapshots.new()
        for index, page in ipairs(pages) do
            local encoded = Network.encode("snapshot_page", page)
            local routed = Network.encode("mesh_reply", {origin = "gateway/123", kind = "snapshot_page", data = page})
            Test.expect(#encoded < 60000 and #routed < 60000, "Direct and routed pages fit TLS bounds")
            local decoded = Network.decode(encoded)
            local complete, error = Snapshots.accept(assembler, decoded.payload)
            Test.expect(error == nil, "A real JSON round trip preserves the snapshot page")
            if index < #pages then
                Test.expect(complete == nil, "An incomplete world must not become visible")
            else
                Test.expect(complete and #complete.objects == Snapshots.max_objects,
                    "Every actor is present in the completed six-player world")
                Test.expect(complete.objects[1].ai_route == snapshot.objects[1].ai_route,
                    "Long AI intent survives the real JSON/page round trip")
            end
        end
    end},
    {name = "Map selection rebuilds elevated terrain and zoom blends into a pickable overhead view", func = function()
        Hud.set_text("test_banner", "TEST: terrain / camera qualification")
        for _, seed in ipairs({1002, 1003, 1004, 1005, 1001}) do
            Test.touch("lobby_toggle")
            Test.touch("lobby_solo")
            Test.touch("solo_map_next")
            Test.touch("solo")
            Test.wait(0.5)
            Test.expect(active().state.seed == seed and active().map.seed == seed, "Selected map identity reaches gameplay")
            Test.expect(Entity.exists(active().view.terrain[1]), "Replacement terrain is live")
            Test.expect(#active().map.tiles > 700, "The selected map is larger than the original probe")
            active().target_zoom = CameraRig.maximum(active().map)
            active().pan_x, active().pan_z = 0, 0
            Test.wait(0.8)
            local offset = Entity.get_config("camera", "Camera3D", "target_offset")
            Test.expect(math.abs(offset[3]) < 4, "Zoomed-out camera is nearly overhead")
            local tile
            for _, candidate in ipairs(active().map.tiles) do
                if candidate.level >= 2 and Hex.passable(candidate, false) then
                    tile = candidate
                    break
                end
            end
            Test.expect(tile ~= nil, "Useful elevated terrain exists")
            local x, z = Hex.world(tile.q, tile.r)
            local width, height = Input.viewport_size()
            local point = Camera.world_to_screen("camera", x, Hex.surface(active().map, tile.q, tile.r), z, width, height)
            local q, r = active():pick(point[1], point[2])
            Test.expect(q == tile.q and r == tile.r, "Raised tile picking matches its visible surface")
            if seed == 1002 then
                -- A bounded ramp fixture checks native presentation as well as
                -- the pure path/height tests, without a long cross-map walk.
                local from, destination
                for _, candidate in ipairs(active().map.tiles) do
                    if Hex.passable(candidate, false) then
                        for _, direction in ipairs(Hex.directions) do
                            local next_tile = active().map.by_key[Hex.key(candidate.q + direction[1], candidate.r + direction[2])]
                            if next_tile and Hex.passable(next_tile, false) and next_tile.level == candidate.level + 1 then
                                from, destination = candidate, next_tile
                                break
                            end
                        end
                    end
                    if from then
                        break
                    end
                end
                Test.expect(from ~= nil, "The authored map has a usable terrace step")
                local worker = Simulation.find(active().local_state, 2)
                worker.q, worker.r = from.q, from.r
                worker.x, worker.z = Hex.world(worker.q, worker.r)
                worker.y = Hex.surface(active().map, worker.q, worker.r)
                local start_y, end_y = worker.y, Hex.surface(active().map, destination.q, destination.r)
                active().view:sync(active().state)
                Test.wait(0.3)
                local accepted = Simulation.command(active().local_state, active().map, 1,
                    {kind = "move", id = worker.id, q = destination.q, r = destination.r})
                Test.expect(accepted, "An adjacent terrace is reachable")
                Test.wait(0.25)
                local visual = active().view.objects[worker.id]
                Test.expect(visual.y > start_y + 0.07 and visual.y < end_y + 0.07, "Rendered height interpolates uphill")
                Test.wait_until(function() return worker.q == destination.q and worker.r == destination.r end, 3)
                Test.wait(0.3)
                Test.expect(math.abs(visual.y - end_y - 0.07) < 0.01, "The model rests on the raised surface")
            end
            if os.getenv("EMPIRE_CAPTURE") == "1" then
                Debug.log("EMPIRES_CAPTURE_MAP_" .. seed)
                Test.wait(2)
                if seed == 1002 then
                    active().pan_x, active().pan_z = Hex.world(tile.q, tile.r)
                    active().target_zoom = 24
                    Test.wait(0.8)
                    Debug.log("EMPIRES_CAPTURE_TERRAIN")
                    Test.wait(2)
                end
                if seed == 1003 then
                    local west, east
                    for _, candidate in ipairs(active().map.tiles) do
                        if candidate.kind == "bridge" and candidate.r == 0 then
                            if not west or candidate.q < west.q then
                                west = candidate
                            end
                            if not east or candidate.q > east.q then
                                east = candidate
                            end
                        end
                    end
                    for index, edge in ipairs({west, east}) do
                        local angle = index == 1 and edge.bridge_angle or edge.bridge_exit_angle
                        local sign = index == 1 and -1 or 1
                        local x, z = Hex.world(edge.q, edge.r)
                        local spacing = math.sqrt(3) * Hex.size
                        local q, r = Hex.from_world(x + math.cos(angle) * spacing * sign, z - math.sin(angle) * spacing * sign)
                        Test.expect(Hex.surface(active().map, q, r) == Hex.surface(active().map, edge.q, edge.r),
                            "The landing and deck have the same surface height")
                        local lx, lz = Hex.world(q, r)
                        active().pan_x, active().pan_z = (x + lx) / 2, (z + lz) / 2
                        active().target_zoom = 14
                        Test.wait(0.8)
                        Debug.log(index == 1 and "EMPIRES_CAPTURE_LANDING_WEST" or "EMPIRES_CAPTURE_LANDING_EAST")
                        Test.wait(2)
                    end
                elseif seed == 1004 then
                    for _, candidate in ipairs(active().map.tiles) do
                        if candidate.bridge_landing then
                            active().pan_x, active().pan_z = Hex.world(candidate.q, candidate.r)
                            break
                        end
                    end
                    active().target_zoom = 20
                    Test.wait(0.8)
                    Debug.log("EMPIRES_CAPTURE_BRIDGE")
                    Test.wait(2)
                end
            end
        end
        active().target_zoom = 30
        active():focus_home()
        Test.wait(0.8)
    end},
}

if os.getenv("EMPIRE_E2E_PORT") then
    tests[#tests + 1] = {name = "Native lobby connects, creates and starts an encrypted server match", func = function()
        Test.touch("lobby_toggle")
        Hud.set_text("server_port", os.getenv("EMPIRE_E2E_PORT"))
        Test.touch("connect")
        Test.wait_until(function() return active().connection.connected and active().directory and #active().directory > 0 end, 12)
        Test.touch("create")
        Test.wait_until(function() return active().room ~= nil end, 12)
        Test.touch("start")
        Test.wait_until(function() return active().state and not active().local_state and active().state.tick > 0 end, 12)
        Test.expect(not active().lobby_visible, "Server snapshot opens the game")
    end}
end
return {tests = tests}
