package.path = "examples/Empires/scripts/?.lua;" .. package.path
local Hex = require("empires.hex")
local Simulation = require("empires.simulation")
local AI = require("empires.ai")
local Catalog = require("empires.catalog")
local Construction = require("empires.construction")
local map = Hex.map(1001)
local passed = 0
local function test(name, fn)
    fn()
    passed = passed + 1
    print("PASS " .. name)
end

test("Client and server execute identical shared rules", function()
    for _, name in ipairs({"hex", "catalog", "simulation", "ai", "construction", "maps", "snapshots"}) do
        local client = assert(io.open("examples/Empires/scripts/empires/" .. name .. ".lua", "r"))
        local server = assert(io.open("examples/Empires-Server-Node/scripts/empires/" .. name .. ".lua", "r"))
        local client_source = client:read("*a")
        local server_source = server:read("*a")
        client:close()
        server:close()
        assert(client_source == server_source, "Shared module differs: " .. name)
    end
end)

test("Blender tile layout uses reversible pointy axial coordinates", function()
    assert(#map.tiles == 1 + 3 * map.radius * (map.radius + 1))
    for _, tile in ipairs(map.tiles) do
        local x, z = Hex.world(tile.q, tile.r)
        local q, r = Hex.from_world(x, z)
        assert(q == tile.q and r == tile.r)
    end
end)

test("Pathfinding respects coastlines, mountains and blockers", function()
    local blocked = {[Hex.key(-7, 0)] = true}
    local path = assert(Hex.path(map, -8, 0, 8, 0, blocked))
    local q, r = -8, 0
    for _, point in ipairs(path) do
        assert(Hex.distance(q, r, point[1], point[2]) == 1)
        assert(not blocked[Hex.key(point[1], point[2])])
        local tile = map.by_key[Hex.key(point[1], point[2])]
        assert(not Hex.water(tile) and tile.kind ~= "mountain" and tile.kind ~= "forest")
        q, r = point[1], point[2]
    end
    assert(not Hex.path(map, -8, 0, map.radius, 0, {}))
end)

test("Authority, finite coordinates, production and economy cannot be forged", function()
    local state = Simulation.new(1001, 2)
    local before = state.players[1].gold
    assert(not Simulation.command(state, map, 1, {kind = "sell", id = 4}))
    assert(not Simulation.command(state, map, 1, {kind = "build", item = "core", q = 0, r = 0}))
    assert(not Simulation.command(state, map, 1, {kind = "build", item = "farm", q = 0/0, r = 0}))
    assert(not Simulation.command(state, map, 1, {kind = "build", item = "farm", q = math.huge, r = 0}))
    assert(not Simulation.command(state, map, 1, {kind = "build", item = "farm", q = 0, r = 0}))
    assert(not Simulation.command(state, map, 1, {kind = "train", item = "tank", id = 1}))
    assert(state.players[1].gold == before)
end)

test("Blueprints require nearby builders; income comes from completed buildings", function()
    local state = Simulation.new(1001, 2)
    assert(Simulation.command(state, map, 1, {kind = "build", item = "farm", q = -8, r = 2}))
    local farm = state.objects[#state.objects]
    for _ = 1, Catalog.farm.build + 6 do
        Simulation.step(state, map)
    end
    assert(farm.progress == 0)
    local gold = state.players[1].gold
    for _ = 1, 10 do
        Simulation.step(state, map)
    end
    assert(state.players[1].gold == gold + Catalog.core.income + Catalog.farm.income)
    assert(Simulation.command(state, map, 1, {kind = "build", item = "camp", q = -6, r = 0}))
    local camp = state.objects[#state.objects]
    Simulation.step(state, map)
    assert(camp.progress > 0)
    for _ = 1, 60 do
        Simulation.step(state, map)
    end
    assert(camp.progress == 0, "An available Builder automatically reaches and constructs the Camp")
end)

test("Gold and oil deposits enforce building terrain", function()
    local state = Simulation.new(1001, 2)
    assert(not Simulation.command(state, map, 1, {kind = "build", item = "mine", q = -8, r = 2}))
    assert(Simulation.command(state, map, 1, {kind = "build", item = "mine", q = -7, r = 1}))
end)

test("Housing limits training and sold objects cannot receive orders", function()
    local state = Simulation.new(1001, 2)
    state.players[1].gold = 100000
    for _ = 1, 3 do
        assert(Simulation.command(state, map, 1, {kind = "train", item = "builder", id = 1}))
    end
    for _ = 1, Catalog.builder.training do
        Simulation.step(state, map)
    end
    assert(Simulation.command(state, map, 1, {kind = "train", item = "builder", id = 1}))
    assert(not Simulation.command(state, map, 1, {kind = "train", item = "builder", id = 1}))
    assert(Simulation.command(state, map, 1, {kind = "sell", id = 2}))
    assert(not Simulation.command(state, map, 1, {kind = "move", id = 2, q = -7, r = 1}))
end)

test("Core destruction eliminates an empire and resolves a winner", function()
    local state = Simulation.new(1001, 2)
    state.objects[3].hp = 0
    Simulation.step(state, map)
    assert(state.players[2].defeated and state.winner == 1)
end)

test("AI and full simulation replay deterministically", function()
    local left, right = Simulation.new(1001, 2), Simulation.new(1001, 2)
    for _ = 1, 500 do
        AI.update(left, map, 2)
        AI.update(right, map, 2)
        Simulation.step(left, map)
        Simulation.step(right, map)
    end
    assert(left.tick == right.tick and #left.objects == #right.objects)
    for index, object in ipairs(left.objects) do
        local other = right.objects[index]
        assert(object.q == other.q and object.r == other.r and object.hp == other.hp and object.kind == other.kind)
    end
end)
test("Farms, pumps and offshore rigs require their designated resource sites", function()
    local state = Simulation.new(1001, 2)
    assert(not Simulation.command(state, map, 1, {kind = "build", item = "farm", q = -8, r = 1}))
    assert(not Simulation.command(state, map, 1, {kind = "build", item = "oil", q = -8, r = 1}))
    assert(not Simulation.command(state, map, 1, {kind = "build", item = "rig", q = -12, r = 0}))
    assert(state.players[1].gold == 650)
    local oil = assert(map.oil_sites[1])
    assert(not Simulation.command(state, map, 1, {kind = "build", item = "rig", q = oil.q, r = oil.r}),
        "Remote offshore points need naval access")
    -- Place an owned naval-worker fixture at the remote point; ordinary
    -- recruitment is covered separately through real producer queues.
    local x, z = Hex.world(oil.q, oil.r)
    local boat = {id = state.next_id, owner = 1, kind = "builder_boat", q = oil.q, r = oil.r,
        x = x, y = -0.3, z = z, hp = Catalog.builder_boat.hp, progress = 0, cooldown = 0}
    state.next_id = state.next_id + 1
    state.objects[#state.objects + 1] = boat
    assert(Simulation.command(state, map, 1, {kind = "build", item = "rig", q = oil.q, r = oil.r}))
    local rig = state.objects[#state.objects]
    assert(Simulation.command(state, map, 1, {kind = "sell", id = boat.id}))
    for _ = 1, 50 do
        Simulation.step(state, map)
    end
    assert(rig.progress == Catalog.rig.build, "Land Builders cannot construct naval rigs")
end)

test("Recruitment is queued at the producer and never places a unit directly", function()
    local state = Simulation.new(1001, 2)
    assert(not Simulation.command(state, map, 1, {kind = "build", item = "gunner", q = -8, r = 2}))
    assert(not Simulation.command(state, map, 1, {kind = "train", item = "gunner", id = 1}))
    assert(Simulation.command(state, map, 1, {kind = "train", item = "builder", id = 1}))
    assert(#state.objects == 4 and #state.objects[1].queue == 1)
    for _ = 1, Catalog.builder.training - 1 do
        Simulation.step(state, map)
    end
    assert(#state.objects == 4)
    Simulation.step(state, map)
    assert(#state.objects == 5 and state.objects[5].kind == "builder")
end)

test("Movement advances continuously at every fixed tick", function()
    local state = Simulation.new(1001, 2)
    local builder = state.objects[2]
    assert(Simulation.command(state, map, 1, {kind = "move", id = 2, q = -6, r = 1}))
    local start_x, start_z = builder.x, builder.z
    Simulation.step(state, map)
    assert(builder.q == -8 and builder.r == 1, "The next hex has not been reached yet")
    assert(builder.x ~= start_x or builder.z ~= start_z, "The position must change between hex centers")
    local previous_x, previous_z = builder.x, builder.z
    for _ = 1, 20 do
        if not builder.path or #builder.path == 0 then
            break
        end
        Simulation.step(state, map)
        local distance = math.sqrt((builder.x - previous_x) ^ 2 + (builder.z - previous_z) ^ 2)
        assert(distance > 0 and distance < 1.0, "No teleport or pause at a waypoint")
        previous_x, previous_z = builder.x, builder.z
    end
    assert(builder.q == -6 and builder.r == 1)
end)
test("Shared-hex formations preserve separate actors and distinct positions", function()
    local Formation = require("empires.formation")
    for _, count in ipairs({2, 7, 19, 40}) do
        local objects = {}
        for id = 1, count do
            objects[#objects + 1] = {id = id, owner = 1, kind = id % 2 == 0 and "tank" or "gunner", hp = 100, q = 0, r = 0, x = 0, z = 0}
        end
        local layout = Formation.layout(objects)
        for left = 1, count do
            for right = left + 1, count do
                local a, b = layout[left], layout[right]
                assert((a.x - b.x) ^ 2 + (a.z - b.z) ^ 2 > 0.01)
            end
        end
        local reversed = {}
        for index = count, 1, -1 do
            reversed[#reversed + 1] = objects[index]
        end
        local other = Formation.layout(reversed)
        for id = 1, count do
            assert(layout[id].x == other[id].x and layout[id].z == other[id].z)
        end
    end
end)

test("A weak Core laser defeats one or two Gunners, while a larger army can defeat the Core", function()
    for _, attackers in ipairs({1, 2, 4}) do
        local state = Simulation.new(1001, 2)
        state.players[1].gold = 10000
        assert(Simulation.command(state, map, 1, {kind = "build", item = "camp", q = -9, r = 1}))
        local camp = state.objects[#state.objects]
        for _ = 1, 40 do
            Simulation.step(state, map)
        end
        for _ = 1, attackers do
            assert(Simulation.command(state, map, 1, {kind = "train", item = "gunner", id = camp.id}))
        end
        for _ = 1, attackers * Catalog.gunner.training do
            Simulation.step(state, map)
        end
        local enemy_core = state.objects[3]
        -- Arrange a controlled firing-range fixture after real production.
        for _, object in ipairs(state.objects) do
            if object.kind == "gunner" then
                object.q, object.r = 6, 0
                object.x, object.z = Hex.world(6, 0)
            end
        end
        for _ = 1, 350 do
            Simulation.step(state, map)
        end
        if attackers <= 2 then
            assert(enemy_core.hp > 0 and not state.players[2].defeated)
        else
            assert(state.players[2].defeated, "Core defense must not make it invulnerable")
        end
        assert(enemy_core.shot_tick, "The Core emitted authoritative laser attacks")
    end
end)
test("Builders walk to an edge work position; only active work advances construction", function()
    local state = Simulation.new(1001, 2)
    local worker = state.objects[2]
    local start_x, start_z = worker.x, worker.z
    assert(Simulation.command(state, map, 1, {kind = "build", item = "farm", q = -6, r = 1}))
    local site = state.objects[#state.objects]
    assert(worker.job == site.id)
    Simulation.step(state, map)
    assert(worker.x ~= start_x or worker.z ~= start_z)
    assert(site.progress == Catalog.farm.build, "Travel must not construct the blueprint")
    for _ = 1, 30 do
        if worker.working then
            break
        end
        Simulation.step(state, map)
    end
    assert(worker.working and site.progress < Catalog.farm.build)
    local distance = math.sqrt((worker.x - site.x) ^ 2 + (worker.z - site.z) ^ 2)
    assert(math.abs(distance - 1.55) < 0.00001, "Worker must stand at the building edge")
    assert(Simulation.command(state, map, 1, {kind = "stop", id = worker.id}))
    local paused = site.progress
    for _ = 1, 10 do
        Simulation.step(state, map)
    end
    assert(site.progress == paused and not worker.working, "Stopping the worker pauses construction")
    assert(Simulation.command(state, map, 1, {kind = "construct", id = worker.id, target = site.id}))
    for _ = 1, 3 do
        Simulation.step(state, map)
    end
    assert(site.progress < paused, "An explicit construction order resumes work")
    assert(Simulation.command(state, map, 1, {kind = "sell", id = worker.id}))
    local abandoned = site.progress
    for _ = 1, 10 do
        Simulation.step(state, map)
    end
    assert(site.progress == abandoned, "A missing Builder cannot keep constructing")
end)
test("Nearby Builders cooperate from separate positions and only working members add speed", function()
    local function prepare(recruit)
        local state = Simulation.new(1001, 2)
        if recruit then
            assert(Simulation.command(state, map, 1, {kind = "train", item = "builder", id = 1}))
            for _ = 1, Catalog.builder.training do
                Simulation.step(state, map)
            end
        end
        assert(Simulation.command(state, map, 1, {kind = "build", item = "camp", q = -9, r = 1}))
        return state, state.objects[#state.objects]
    end
    local solo, solo_site = prepare(false)
    local team, team_site = prepare(true)
    local workers = Construction.crew(team, team_site)
    assert(#workers == 2, "All nearby idle Builders join automatically")
    local separation = math.sqrt((workers[1].work_x - workers[2].work_x) ^ 2
        + (workers[1].work_z - workers[2].work_z) ^ 2)
    assert(separation > 0.65, "Workers reserve separate hammering positions")
    local ticks, both_working = 0, false
    while team_site.progress > 0 do
        local before = team_site.progress
        Simulation.step(team, map)
        Simulation.step(solo, map)
        ticks = ticks + 1
        assert(ticks < 60, "Construction must finish")
        if workers[1].working and workers[2].working then
            both_working = true
            assert(before - team_site.progress == 2, "Two working Builders contribute twice per tick")
        end
    end
    assert(both_working and solo_site.progress > 0, "Cooperation finishes sooner than one Builder")
    for _, worker in ipairs(workers) do
        assert(not worker.job and not worker.working and worker.returning, "Completion releases the whole crew")
    end

    local state, site = prepare(true)
    workers = Construction.crew(state, site)
    for _ = 1, 20 do
        Simulation.step(state, map)
        if workers[1].working and workers[2].working then
            break
        end
    end
    assert(workers[1].working and workers[2].working)
    assert(#Construction.crew(Simulation.snapshot(state), site) == 2, "The wire snapshot retains the crew")
    assert(Simulation.command(state, map, 1, {kind = "stop", id = workers[1].id}))
    local before = site.progress
    Simulation.step(state, map)
    assert(site.progress == before - 1, "Stopping one Builder leaves the other working")
    assert(Simulation.command(state, map, 1, {kind = "sell", id = workers[2].id}))
    before = site.progress
    for _ = 1, 6 do
        Simulation.step(state, map)
    end
    assert(site.progress == before, "Dead and explicitly stopped Builders contribute nothing")
    assert(Simulation.command(state, map, 1, {kind = "construct", id = workers[1].id, target = site.id}))
    assert(workers[1].job == site.id, "A stopped worker can be explicitly reassigned")
end)

local function combat_fixture()
    local state = Simulation.new(1001, 2)
    local function actor(owner, kind, q, r)
        local x, z = Hex.world(q, r)
        local object = {id = state.next_id, owner = owner, kind = kind, q = q, r = r,
            x = x, z = z, hp = Catalog[kind].hp, progress = 0, cooldown = 0}
        state.next_id = state.next_id + 1
        state.objects[#state.objects + 1] = object
        return object
    end
    local attacker = actor(1, "gunner", -8, 1)
    local building = actor(2, "house", -6, 1)
    local troop = actor(2, "gunner", -7, 1)
    return state, attacker, building, troop, actor
end

test("Automatic attacks select the nearest enemy regardless of actor order or type", function()
    local state, attacker, building, troop = combat_fixture()
    Simulation.step(state, map)
    assert(attacker.shot == troop.id, "A closer troop takes priority over an earlier building")
    attacker.cooldown = 0
    building.x, building.z = Hex.world(-8, 2)
    building.q, building.r = -8, 2
    troop.x, troop.z = Hex.world(-6, 1)
    troop.q, troop.r = -6, 1
    Simulation.step(state, map)
    assert(attacker.shot == building.id, "A closer building takes priority over a troop")
    attacker.cooldown = 0
    troop.q, troop.r, troop.x, troop.z = building.q, building.r, building.x, building.z
    Simulation.step(state, map)
    assert(attacker.shot == building.id, "Equal distances use stable IDs")
end)

test("Player attack orders override proximity and return to automatic targeting when cleared", function()
    local state, attacker, building, troop = combat_fixture()
    assert(Simulation.command(state, map, 1, {
        kind = "attack", id = attacker.id, target = building.id, q = building.q, r = building.r,
    }))
    Simulation.step(state, map)
    assert(attacker.shot == building.id, "The clicked building has priority over the closer troop")
    attacker.cooldown = 0
    assert(Simulation.command(state, map, 1, {kind = "stop", id = attacker.id}))
    Simulation.step(state, map)
    assert(attacker.shot == troop.id, "Stop clears the explicit target")
    assert(Simulation.command(state, map, 1, {
        kind = "attack", id = attacker.id, target = building.id, q = building.q, r = building.r,
    }))
    building.hp = 0
    attacker.cooldown = 0
    Simulation.step(state, map)
    assert(not attacker.target and attacker.shot == troop.id, "A destroyed target restores automatic targeting")
end)

test("AI chooses a nearby reachable opponent instead of always ordering attacks on a Core", function()
    local state, attacker, building, troop = combat_fixture()
    -- Isolate the combat decision from new economy purchases.
    state.players[1].gold = 0
    state.tick = 600
    AI.update(state, map, 1)
    assert(attacker.target == troop.id, "AI's nearest troop target takes priority over the distant Core")
end)

test("Newly trained Builders automatically join ongoing work without stealing busy workers", function()
    local state = Simulation.new(1001, 2)
    state.players[1].gold = 10000
    assert(Simulation.command(state, map, 1, {kind = "build", item = "factory", q = -9, r = 1}))
    local factory = state.objects[#state.objects]
    assert(Simulation.command(state, map, 1, {kind = "train", item = "builder", id = 1}))
    assert(Simulation.command(state, map, 1, {kind = "build", item = "camp", q = -8, r = -1}))
    local camp = state.objects[#state.objects]
    assert(state.objects[2].job == factory.id and #Construction.crew(state, camp) == 0)
    for _ = 1, 30 do
        Simulation.step(state, map)
    end
    assert(factory.progress > 0 and #Construction.crew(state, factory) == 2,
        "A newly available nearby Builder joins the existing crew")
    assert(camp.progress == Catalog.camp.build, "Busy workers keep their current job")
end)

test("An explicit moving target stays focused and gets a new pursuit route", function()
    local state, attacker, building, troop = combat_fixture()
    assert(Simulation.command(state, map, 1, {
        kind = "attack", id = attacker.id, target = troop.id, q = troop.q, r = troop.r,
    }))
    troop.q, troop.r = -5, 1
    troop.x, troop.z = Hex.world(troop.q, troop.r)
    state.tick = 4
    Simulation.step(state, map)
    assert(attacker.target == troop.id and attacker.path and #attacker.path > 0,
        "The soldier follows the selected troop after it leaves range")
    assert(not attacker.shot, "The closer building does not replace an explicit moving target")
end)
test("All map recipes are large, deterministic and offer reachable elevated build ground", function()
    local Maps = require("empires.maps")
    for _, definition in ipairs(Maps.definitions) do
        local terrain = Hex.map(definition.seed)
        local replay = Hex.map(definition.seed)
        assert(#terrain.tiles > 700 and #terrain.tiles == #replay.tiles)
        for index, tile in ipairs(terrain.tiles) do
            local other = replay.tiles[index]
            assert(tile.kind == other.kind and tile.level == other.level and tile.q == other.q and tile.r == other.r)
        end
        local spawn = terrain.spawns[1]
        local queue = {{spawn[1], spawn[2]}}
        local reached = {[Hex.key(spawn[1], spawn[2])] = true}
        local cursor, high_ground = 1, 0
        while cursor <= #queue do
            local point = queue[cursor]
            cursor = cursor + 1
            local tile = terrain.by_key[Hex.key(point[1], point[2])]
            if tile.level >= 2 then
                high_ground = high_ground + 1
            end
            for _, direction in ipairs(Hex.directions) do
                local q, r = point[1] + direction[1], point[2] + direction[2]
                local key = Hex.key(q, r)
                if not reached[key] and Hex.can_step(terrain, point[1], point[2], q, r, false) then
                    reached[key] = true
                    queue[#queue + 1] = {q, r}
                end
            end
        end
        assert(high_ground > 5, "Plateaus need accessible ramp approaches: " .. terrain.name)
        local state = Simulation.new(definition.seed, 6)
        for slot = 1, 6 do
            local core = state.objects[(slot - 1) * 2 + 1]
            assert(core.q == terrain.spawns[slot][1] and core.r == terrain.spawns[slot][2])
            assert(core.y == Hex.surface(terrain, core.q, core.r))
            assert(reached[Hex.key(core.q, core.r)], "Every starting region has a usable land/bridge connection")
        end
    end
end)

test("Units climb one terrace, route around larger cliffs and interpolate their authoritative height", function()
    local terrain = {tiles = {}, by_key = {}}
    for _, position in ipairs({{0, 0, 0}, {1, 0, 1}, {2, 0, 3}, {1, -1, 0}, {2, -1, 1}, {3, -1, 2}, {3, 0, 3}}) do
        local tile = {q = position[1], r = position[2], level = position[3], kind = "grass"}
        terrain.tiles[#terrain.tiles + 1] = tile
        terrain.by_key[Hex.key(tile.q, tile.r)] = tile
    end
    assert(Hex.can_step(terrain, 0, 0, 1, 0, false))
    assert(not Hex.can_step(terrain, 1, 0, 2, 0, false))
    local path = assert(Hex.path(terrain, 0, 0, 2, 0, {}))
    assert(#path > 2, "The route must use the ramp instead of climbing the cliff")
    local state = Simulation.new(1001, 2)
    local worker = state.objects[2]
    worker.q, worker.r, worker.x, worker.y, worker.z = 0, 0, 0, 0, 0
    assert(Simulation.command(state, terrain, 1, {kind = "move", id = worker.id, q = 1, r = 0}))
    Simulation.step(state, terrain)
    assert(worker.y > 0 and worker.y < 0.5, "A climb interpolates between elevations")
    for _ = 1, 2 do
        Simulation.step(state, terrain)
    end
    assert(worker.q == 1 and worker.y == 0.5)
    assert(Simulation.snapshot(state).objects[2].y == 0.5, "Height is carried by the authoritative snapshot")
    local x, z = Hex.world(2, 0)
    local q, r = Hex.pick(terrain, {origin = {x, 12, z}, direction = {0, -1, 0}})
    assert(q == 2 and r == 0, "Picking intersects the elevated tile top")
end)

test("Wheel zoom is bounded and blends the close tactical camera into overhead", function()
    local Camera = require("empires.camera")
    local near = Camera.zoom(map, 30, 100)
    local far = Camera.zoom(map, 30, -100)
    assert(near == 14 and far == Camera.maximum(map))
    assert(Camera.zoom(map, 30, 0.5) < 30 and Camera.zoom(map, 30, -0.5) > 30)
    local close_height, close_depth = Camera.pose(map, near)
    local far_height, far_depth = Camera.pose(map, far)
    assert(far_height > close_height and far_depth < 4 and close_depth > 40)
    local _, middle_depth = Camera.pose(map, (near + far) / 2)
    assert(middle_depth > far_depth and middle_depth < close_depth)
end)
test("Map silhouettes differ and every oil point is separated from land and crossings", function()
    local Maps = require("empires.maps")
    local signatures = {}
    for _, definition in ipairs(Maps.definitions) do
        local terrain = Hex.map(definition.seed)
        assert(#terrain.spawns == 6 and #terrain.oil_sites >= 6)
        local land_keys = {}
        for _, tile in ipairs(terrain.tiles) do
            if not Hex.water(tile) then
                land_keys[#land_keys + 1] = Hex.key(tile.q, tile.r)
            end
        end
        local signature = table.concat(land_keys, ";")
        assert(not signatures[signature], "Maps must not share the same island silhouette")
        signatures[signature] = true
        for _, oil in ipairs(terrain.oil_sites) do
            assert(oil.kind == "oil_water")
            for _, tile in ipairs(terrain.tiles) do
                if not Hex.water(tile) then
                    assert(Hex.distance(oil.q, oil.r, tile.q, tile.r) >= 3,
                        "Oil points belong in open water, away from islands and bridges")
                end
            end
        end
        for left = 1, 6 do
            for right = left + 1, 6 do
                local a, b = terrain.spawns[left], terrain.spawns[right]
                assert(Hex.distance(a[1], a[2], b[1], b[2]) >= 7, "Starting areas must remain distinct")
            end
        end
    end
end)

test("Six-player snapshots assemble atomically with bounded, ordered actor pages", function()
    local Snapshots = require("empires.snapshots")
    local state = Simulation.new(1001, 6)
    state.objects = {}
    for id = 1, Snapshots.max_objects do
        state.objects[id] = {id = id, owner = (id - 1) % 6 + 1, kind = "gunner", hp = 150,
            progress = 0, q = 0, r = 0, x = 0, y = 0, z = 0}
    end
    local pages = Snapshots.pages(Simulation.snapshot(state))
    assert(#pages == math.ceil(Snapshots.max_objects / Snapshots.page_size))
    local assembler = Snapshots.new()
    for index = #pages, 1, -1 do
        assert(#pages[index].objects <= Snapshots.page_size)
        local complete, error = Snapshots.accept(assembler, pages[index])
        assert(error == nil)
        if index > 1 then
            assert(complete == nil, "No partial tick may be published")
            assert(Snapshots.accept(assembler, pages[index]) == nil, "Duplicate pages cannot finish a tick")
        else
            assert(complete and #complete.players == 6 and #complete.objects == Snapshots.max_objects)
            for id, actor in ipairs(complete.objects) do
                assert(actor.id == id, "Actor order follows page order, not arrival order")
            end
        end
    end
    assert(Snapshots.accept(assembler, pages[1]) == nil, "Completed old ticks are ignored")
    local _, error = Snapshots.accept(Snapshots.new(), {format_version = 1, seed = 1001, tick = 1,
        winner = 0, players = state.players, objects = {}, part = 1, parts = 1000})
    assert(error, "Unbounded page counts are rejected")
    pages[2].objects[1].id = pages[1].objects[1].id
    assembler = Snapshots.new()
    for index, page in ipairs(pages) do
        local complete, identity_error = Snapshots.accept(assembler, page)
        assert(complete == nil)
        if index == #pages then
            assert(identity_error, "Duplicate actor identities reject the whole tick")
        end
    end
end)
test("AI routes preserve every path step without publishing human intent", function()
    local state = Simulation.new(1001, 2)
    local builder = Simulation.find(state, 2)
    builder.path = {{builder.q + 1, builder.r}, {builder.q + 1, builder.r + 1}}
    assert(Simulation.snapshot(state).objects[2].ai_route == nil)
    state.players[1].is_ai = true
    local encoded = Simulation.snapshot(state).objects[2].ai_route
    assert(encoded == "01")
    local steps = assert(Hex.decode_route(map, builder.q, builder.r, encoded))
    assert(#steps == 3 and steps[3].q == builder.q + 1 and steps[3].r == builder.r + 1)
    assert(Hex.decode_route(map, builder.q, builder.r, "6") == nil)
    assert(Hex.decode_route(map, builder.q, builder.r, string.rep("0", #map.tiles + 1)) == nil)
    builder.path = nil
    assert(Simulation.snapshot(state).objects[2].ai_route == nil)
end)

test("Long AI intentions create additional bounded pages and retain all route bytes", function()
    local Snapshots = require("empires.snapshots")
    local state = Simulation.new(1001, 6)
    state.objects = {}
    for id = 1, 270 do
        state.objects[id] = {id = id, ai_route = string.rep("0", 5000)}
    end
    local pages = Snapshots.pages(state)
    assert(#pages <= Snapshots.max_pages)
    local assembler = Snapshots.new()
    for index, page in ipairs(pages) do
        assert(#page.objects <= 3)
        local complete, error = Snapshots.accept(assembler, page)
        assert(not error)
        if index == #pages then
            assert(complete and #complete.objects == 270)
            assert(complete.objects[270].ai_route == state.objects[270].ai_route)
        end
    end
end)

test("Population starts at five, each completed House adds five, and eight Houses cap it at forty-five", function()
    local state = Simulation.new(1001, 2)
    state.players[1].gold = 100000
    local used, capacity = Simulation.capacity(state, 1)
    assert(used == 1 and capacity == 5)
    local houses = {}
    -- Isolate capacity and construction-slot accounting from travel time.
    for index = 1, 8 do
        local house = {id = state.next_id, owner = 1, kind = "house", hp = Catalog.house.hp,
            progress = Catalog.house.build, q = 0, r = index, x = 0, y = 0, z = 0, cooldown = 0}
        state.next_id = state.next_id + 1
        state.objects[#state.objects + 1] = house
        houses[index] = house
    end
    assert(Simulation.building_count(state, 1, "house") == 8, "Blueprints reserve building-limit slots")
    local _, unfinished_capacity = Simulation.capacity(state, 1)
    assert(unfinished_capacity == 5, "Unfinished Houses provide no housing")
    local gold = state.players[1].gold
    assert(not Simulation.command(state, map, 1, {kind = "build", item = "house", q = -9, r = 1}))
    assert(state.players[1].gold == gold, "The ninth House is rejected before spending coins")
    for index, house in ipairs(houses) do
        house.progress = 0
        local _, supported = Simulation.capacity(state, 1)
        assert(supported == 5 + index * 5)
    end
    for _ = 1, 44 do
        state.objects[#state.objects + 1] = {id = state.next_id, owner = 1, kind = "gunner", hp = 150,
            progress = 0, q = 0, r = 0, x = 0, y = 0, z = 0, cooldown = 0}
        state.next_id = state.next_id + 1
    end
    used, capacity = Simulation.capacity(state, 1)
    assert(used == 45 and capacity == 45)
    assert(not Simulation.command(state, map, 1, {kind = "train", item = "builder", id = 1}))
    state.objects[#state.objects].hp = 0
    assert(Simulation.command(state, map, 1, {kind = "train", item = "builder", id = 1}))
    assert(not Simulation.command(state, map, 1, {kind = "train", item = "builder", id = 1}),
        "Queued production reserves the last population slot")
    assert(Simulation.command(state, map, 1, {kind = "sell", id = houses[1].id}))
    assert(Simulation.building_count(state, 1, "house") == 7)
    assert(Simulation.command(state, map, 1, {kind = "build", item = "house", q = -9, r = 1}),
        "Selling a House releases its building-limit slot")
end)

test("Raised wooden crossings carry land units while naval units pass underneath at water height", function()
    local terrain = Hex.map(1003)
    local bridge = terrain.by_key[Hex.key(0, 0)]
    assert(bridge.kind == "bridge" and bridge.level == 3)
    assert(Hex.passable(bridge, false) and Hex.passable(bridge, true))
    assert(Hex.surface(terrain, 0, 0) == 1.5 and Hex.surface(terrain, 0, 0, true) == -0.3)
    local path = assert(Hex.path(terrain, 0, -1, 0, 1, {}, true))
    local under_bridge = false
    for _, step in ipairs(path) do
        under_bridge = under_bridge or terrain.by_key[Hex.key(step[1], step[2])].kind == "bridge"
    end
    assert(under_bridge, "The water route crosses beneath the deck")
    local state = Simulation.new(1003, 2)
    local boat = state.objects[2]
    boat.kind, boat.q, boat.r, boat.y = "builder_boat", 0, -1, -0.3
    boat.x, boat.z = Hex.world(boat.q, boat.r)
    assert(Simulation.command(state, terrain, 1, {kind = "move", id = boat.id, q = 0, r = 1}))
    for _ = 1, #path * Catalog.builder_boat.speed do
        Simulation.step(state, terrain)
        assert(boat.y == -0.3, "A passing boat never climbs the bridge deck")
    end
    assert(boat.q == 0 and boat.r == 1)
    assert(not Simulation.command(state, terrain, 1, {kind = "build", item = "house", q = 0, r = 0}),
        "Buildings cannot block a bridge")
end)
test("Verified building caps include blueprints, release destroyed slots and leave income site-limited", function()
    local expected = {house = 8, hospital = 2, camp = 5, harbor = 3, factory = 4, turret = 16, wall = 100}
    for kind, limit in pairs(expected) do
        assert(Catalog[kind].limit == limit)
        local state = Simulation.new(1001, 2)
        state.players[1].gold = 100000
        local reserved = {}
        -- Isolate limit accounting from pathfinding and resource placement.
        for index = 1, limit do
            local blueprint = {id = state.next_id, owner = 1, kind = kind, hp = Catalog[kind].hp,
                progress = 1, q = 0, r = 30 + index, x = 0, y = 0, z = 0, cooldown = 0}
            state.next_id = state.next_id + 1
            state.objects[#state.objects + 1] = blueprint
            reserved[index] = blueprint
        end
        local q, r = -6, 1
        if kind == "harbor" then
            for _, tile in ipairs(map.tiles) do
                if tile.kind == "sand" and tile.level == 0 then
                    for _, direction in ipairs(Hex.directions) do
                        if Hex.water(map.by_key[Hex.key(tile.q + direction[1], tile.r + direction[2])]) then
                            q, r = tile.q, tile.r
                            break
                        end
                    end
                end
            end
            local worker = state.objects[2]
            worker.q, worker.r, worker.y = q, r, Hex.surface(map, q, r)
            worker.x, worker.z = Hex.world(q, r)
        end
        local gold = state.players[1].gold
        local accepted, reason = Simulation.command(state, map, 1, {kind = "build", item = kind, q = q, r = r})
        assert(not accepted and reason:find("limit"), "Blueprints must reserve " .. kind .. " slots")
        assert(state.players[1].gold == gold)
        reserved[1].hp = 0
        assert(Simulation.command(state, map, 1, {kind = "build", item = kind, q = q, r = r}),
            "Removing a " .. kind .. " frees its slot without an unrelated total-building cap")
    end
    for _, kind in ipairs({"farm", "oil", "mine", "rig"}) do
        assert(Catalog[kind].limit == nil and Catalog.build_limits[kind] == nil,
            "Income buildings are constrained by sites, not a count cap")
    end
    local state = Simulation.new(1001, 2)
    state.players[1].gold = 100000
    for index = 1, 40 do
        state.objects[#state.objects + 1] = {id = state.next_id, owner = 1, kind = "farm", hp = 220,
            progress = 0, q = 0, r = 30 + index, x = 0, y = 0, z = 0, cooldown = 0}
        state.next_id = state.next_id + 1
    end
    assert(Simulation.command(state, map, 1, {kind = "build", item = "farm", q = -8, r = 2}))
    assert(Catalog.build_limits.helipad == 4 and Catalog.build_limits.gate == 10
        and Catalog.build_limits.anti_tank_mine == 10 and Catalog.build_limits.naval_mine == 10
        and Catalog.build_limits.air_defense == 6 and Catalog.build_limits.missile_defense == 5,
        "Original caps for future roster entries are retained explicitly")
end)
test("Expanded layouts increase actual land area and starting-region distances", function()
    local Maps = require("empires.maps")
    local previous_land = {[1001] = 894, [1002] = 785, [1003] = 797, [1004] = 685, [1005] = 912}
    for _, definition in ipairs(Maps.definitions) do
        local terrain = Hex.map(definition.seed)
        local land = 0
        for _, tile in ipairs(terrain.tiles) do
            if not Hex.water(tile) then
                land = land + 1
            end
        end
        assert(land >= previous_land[definition.seed] * 2.3, "Enlarge the land, not only the surrounding sea")
    end
    assert(map.spawns[1][1] == -8 and map.spawns[2][1] == 8, "Base separation increases with the layout")
end)

test("Every bridge end joins a land hex at the exact deck elevation", function()
    local Maps = require("empires.maps")
    local spacing = math.sqrt(3) * Hex.size
    for _, definition in ipairs(Maps.definitions) do
        local terrain = Hex.map(definition.seed)
        local landings = 0
        for _, tile in ipairs(terrain.tiles) do
            if tile.kind == "bridge" then
                local x, z = Hex.world(tile.q, tile.r)
                for side, angle in ipairs({tile.bridge_angle, tile.bridge_exit_angle}) do
                    local sign = side == 1 and -1 or 1
                    local q, r = Hex.from_world(x + math.cos(angle) * spacing * sign, z - math.sin(angle) * spacing * sign)
                    local adjacent = assert(terrain.by_key[Hex.key(q, r)])
                    assert(not Hex.water(adjacent), "A rendered half-span must meet another span or land")
                    if adjacent.kind ~= "bridge" then
                        assert(adjacent.bridge_landing and adjacent.level == tile.level,
                            "A traversable one-level step is not a flush bridge landing")
                        landings = landings + 1
                    end
                end
            end
        end
        if definition.shape == "shores" then
            assert(landings == 6, "Three crossings have six flush ends")
        elseif definition.shape == "isles" then
            assert(landings == 12, "Six spokes have twelve flush ends")
        end
    end
end)

test("Selection drags distinguish clicks, boxes, cancelled pointers and HUD-owned presses", function()
    local Drag = require("empires.selection_drag")
    local pointer = Drag.new()
    assert(Drag.update(pointer, true, 10, 10, true, 6) == nil)
    assert(Drag.update(pointer, true, 12, 13, true, 6) == nil)
    assert(Drag.update(pointer, false, 12, 13, true, 6).kind == "click")
    Drag.update(pointer, true, 50, 60, true, 6)
    local active = Drag.update(pointer, true, 20, 10, true, 6)
    assert(active.kind == "drag" and active.left == 20 and active.top == 10 and active.right == 50 and active.bottom == 60)
    assert(Drag.update(pointer, false, 20, 10, true, 6).kind == "box")
    Drag.update(pointer, true, 10, 10, true, 6)
    Drag.cancel(pointer)
    assert(Drag.update(pointer, false, 30, 30, true, 6) == nil)
    Drag.update(pointer, true, 10, 10, false, 6)
    assert(Drag.update(pointer, true, 60, 60, true, 6) == nil)
    assert(Drag.update(pointer, false, 60, 60, true, 6) == nil, "Leaving a HUD control cannot start a world drag")
    local Camera = require("empires.camera")
    local x, z = Camera.pan(map, 30, 0, 0, 100, 50, 1080)
    local half_x, half_z = Camera.pan(map, 30, 0, 0, 50, 25, 1080)
    half_x, half_z = Camera.pan(map, 30, half_x, half_z, 50, 25, 1080)
    assert(x < 0 and z < 0 and math.abs(x - half_x) < 0.00001 and math.abs(z - half_z) < 0.00001)
end)
print("EMPIRES_RULES_OK passed=" .. passed)
