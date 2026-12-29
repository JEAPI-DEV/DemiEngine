local Hex = require("empires.hex")
local Catalog = require("empires.catalog")
local Construction = require("empires.construction")
local Simulation = {max_players = 6, max_units = 45}

local function integer(value)
    return type(value) == "number" and value == value and value % 1 == 0 and math.abs(value) <= 100000
end

function Simulation.find(state, id)
    for _, object in ipairs(state.objects) do
        if object.id == id then
            return object
        end
    end
end

local function enemy_alive(state, object, candidate)
    return candidate and candidate.hp > 0 and candidate.owner ~= object.owner
        and not state.players[candidate.owner].defeated
end

function Simulation.enemies_by_distance(state, object, range)
    local enemies = {}
    for _, candidate in ipairs(state.objects) do
        local within_range = not range or Hex.distance(object.q, object.r, candidate.q, candidate.r) <= range
        if enemy_alive(state, object, candidate) and within_range then
            enemies[#enemies + 1] = candidate
        end
    end
    local function distance_squared(candidate)
        return (candidate.x - object.x) ^ 2 + (candidate.z - object.z) ^ 2
    end
    table.sort(enemies, function(left, right)
        local left_distance, right_distance = distance_squared(left), distance_squared(right)
        return left_distance < right_distance or (left_distance == right_distance and left.id < right.id)
    end)
    return enemies
end

function Simulation.at(state, q, r, buildings_only)
    for _, object in ipairs(state.objects) do
        if object.hp > 0 and object.q == q and object.r == r then
            if not buildings_only or Catalog[object.kind].building then
                return object
            end
        end
    end
end

local function add(state, map, owner, kind, q, r, progress)
    local x, z = Hex.world(q, r)
    local object = {
        id = state.next_id, owner = owner, kind = kind, q = q, r = r,
        hp = Catalog[kind].hp, progress = progress or 0, cooldown = 0,
        x = x, y = Hex.surface(map, q, r, Catalog[kind].naval), z = z,
    }
    state.next_id = state.next_id + 1
    state.objects[#state.objects + 1] = object
    return object
end

function Simulation.new(seed, count)
    assert(type(count) == "number" and count % 1 == 0 and count >= 2 and count <= Simulation.max_players,
        "Empires matches need two to six players")
    local map = Hex.map(seed)
    local state = {format_version = 1, seed = seed, tick = 0, next_id = 1, objects = {}, players = {}, winner = 0}
    for slot = 1, count do
        state.players[slot] = {name = "Empire " .. slot, gold = 650, defeated = false}
        local spawn = map.spawns[slot]
        add(state, map, slot, "core", spawn[1], spawn[2])
        add(state, map, slot, "builder", spawn[1], spawn[2] + 1)
    end
    return state
end

function Simulation.capacity(state, slot)
    local used, capacity = 0, 5
    for _, object in ipairs(state.objects) do
        if object.owner == slot and object.hp > 0 then
            local entry = Catalog[object.kind]
            if not entry.building then
                used = used + 1
            elseif object.progress == 0 then
                capacity = capacity + (entry.capacity or 0)
                used = used + #(object.queue or {})
            end
        end
    end
    return used, math.min(capacity, Simulation.max_units)
end

function Simulation.building_count(state, slot, kind)
    local count = 0
    for _, object in ipairs(state.objects) do
        if object.owner == slot and object.kind == kind and object.hp > 0 then
            count = count + 1
        end
    end
    return count
end

local function deployment_tile(map, object, entry, blocked)
    for _, direction in ipairs(Hex.directions) do
        local q, r = object.q + direction[1], object.r + direction[2]
        local tile = map.by_key[Hex.key(q, r)]
        local passable = Hex.passable(tile, entry.naval)
        if passable and not blocked[Hex.key(q, r)] then
            return q, r
        end
    end
end

local function blockers(state, slot)
    local blocked = {}
    for _, object in ipairs(state.objects) do
        if object.hp > 0 and Catalog[object.kind].building then
            blocked[Hex.key(object.q, object.r)] = true
        end
    end
    return blocked
end

local function friendly_near(state, slot, q, r, builders_only, naval)
    for _, object in ipairs(state.objects) do
        local constructor = naval and "builder_boat" or "builder"
        local allowed = builders_only and object.kind == constructor
            or (not builders_only and (object.kind == "builder" or object.kind == "builder_boat" or object.kind == "core"))
        if object.owner == slot and object.hp > 0 and allowed then
            if Hex.distance(q, r, object.q, object.r) <= (builders_only and 1 or 4) then
                return true
            end
        end
    end
    return false
end

function Simulation.can_build(state, map, slot, item, q, r)
    local player = state.players[slot]
    local entry = type(item) == "string" and Catalog[item] or nil
    if not player or player.defeated or state.winner ~= 0 then
        return false, "No active empire"
    end
    local command = {q = q, r = r}
    if not entry or not entry.building or not entry.cost or not integer(command.q) or not integer(command.r) then
        return false, "Invalid blueprint"
    end
    if entry.limit and Simulation.building_count(state, slot, item) >= entry.limit then
        return false, entry.name .. " limit reached (" .. entry.limit .. ")"
    end
    local tile = map.by_key[Hex.key(command.q, command.r)]
    if not tile or Hex.water(tile) ~= (entry.naval == true) or tile.kind == "mountain"
        or tile.kind == "forest" or tile.kind == "bridge" or Simulation.at(state, command.q, command.r, true) then
        return false, "Tile is blocked"
    end
    if entry.terrain and tile.kind ~= entry.terrain then
        return false, "Requires " .. entry.terrain .. " deposit"
    end
    if entry.coast then
        local coast = false
        for _, direction in ipairs(Hex.directions) do
            local neighbor = map.by_key[Hex.key(command.q + direction[1], command.r + direction[2])]
            coast = coast or Hex.water(neighbor)
        end
        if not coast then
            return false, "Requires a coastal tile"
        end
    end
    if not friendly_near(state, slot, command.q, command.r, false) then
        return false, "Build within four hexes of your Core or Builder"
    end
    if player.gold < entry.cost then
        return false, "Not enough gold"
    end
    return true, "Valid building site"
end

function Simulation.command(state, map, slot, command)
    local player = state.players[slot]
    if not player or player.defeated or state.winner ~= 0 or type(command) ~= "table" then
        return false, "No active empire"
    end
    local kind = command.kind
    if command.ids ~= nil then
        if type(command.ids) ~= "table" or #command.ids == 0 or #command.ids > 48
            or (kind ~= "move" and kind ~= "attack") then
            return false, "Invalid group order"
        end
        local accepted = 0
        local seen = {}
        for _, id in ipairs(command.ids) do
            if integer(id) and not seen[id] then
                seen[id] = true
                local ok = Simulation.command(state, map, slot, {
                    kind = kind, id = id, q = command.q, r = command.r, target = command.target,
                })
                if ok then
                    accepted = accepted + 1
                end
            end
        end
        return accepted > 0, "Orders accepted: " .. accepted
    end
    local entry = type(command.item) == "string" and Catalog[command.item] or nil
    if kind == "build" then
        local allowed, reason = Simulation.can_build(state, map, slot, command.item, command.q, command.r)
        if not allowed then
            return false, reason
        end
        player.gold = player.gold - entry.cost
        local blueprint = add(state, map, slot, command.item, command.q, command.r, entry.build)
        local assigned = Construction.assign(state, map, blueprint, blockers(state), true)
        return true, assigned and "Blueprint placed; nearby Builders assigned" or "Blueprint waiting for an available Builder"
    end
    local object = integer(command.id) and Simulation.find(state, command.id) or nil
    if not object or object.hp <= 0 or object.owner ~= slot then
        return false, "Select your own unit or building"
    end
    if kind == "train" then
        if not entry or entry.building or entry.producer ~= object.kind or object.progress > 0 then
            return false, "Select the matching completed production building"
        end
        local used, capacity = Simulation.capacity(state, slot)
        if used >= capacity or used >= Simulation.max_units then
            return false, "Build more Houses (maximum " .. Simulation.max_units .. " units, including queued units)"
        end
        if player.gold < entry.cost then
            return false, "Not enough gold"
        end
        object.queue = object.queue or {}
        if #object.queue >= 8 then
            return false, "Production queue is full"
        end
        player.gold = player.gold - entry.cost
        object.queue[#object.queue + 1] = command.item
        if #object.queue == 1 then
            object.training_remaining = entry.training
        end
        return true, entry.name .. " queued at " .. Catalog[object.kind].name
    elseif kind == "stop" then
        if Catalog[object.kind].building then
            return false, "Select a mobile unit"
        end
        object.path = nil
        object.target = nil
        object.move_progress = nil
        Construction.cancel(state, object, true)
        return true, "Unit stopped"
    elseif kind == "construct" then
        local site = integer(command.target) and Simulation.find(state, command.target) or nil
        if not site or site.owner ~= slot or site.hp <= 0 or site.progress <= 0 then
            return false, "Select an unfinished friendly blueprint"
        end
        local allowed = object.kind == (Catalog[site.kind].naval and "builder_boat" or "builder")
        if not allowed or not Construction.assign(state, map, site, blockers(state), true, object) then
            return false, "No reachable free work position"
        end
        return true, "Builder assigned to construction"
    elseif kind == "sell" then
        if object.kind == "core" then
            return false, "The Core cannot be sold"
        end
        object.hp = 0
        player.gold = player.gold + math.floor(Catalog[object.kind].cost / 2)
        for _, item in ipairs(object.queue or {}) do
            player.gold = player.gold + Catalog[item].cost
        end
        object.queue = nil
        return true, "Sold for half price"
    elseif kind == "move" or kind == "attack" then
        local definition = Catalog[object.kind]
        if definition.building or not integer(command.q) or not integer(command.r) then
            return false, "Select a mobile unit and a valid tile"
        end
        local blocked = blockers(state, slot)
        if kind == "attack" then
            local target = integer(command.target) and Simulation.find(state, command.target) or nil
            if not target or target.owner == slot or target.hp <= 0 or not definition.damage then
                return false, "Invalid attack target"
            end
            -- Find a reachable firing tile without allowing movement through a building.
            local best_path
            for _, tile in ipairs(map.tiles) do
                if Hex.distance(tile.q, tile.r, target.q, target.r) <= definition.range then
                    local path = Hex.path(map, object.q, object.r, tile.q, tile.r, blocked, definition.naval)
                    if path and (not best_path or #path < #best_path) then
                        best_path = path
                    end
                end
            end
            if not best_path then
                return false, "No firing position is reachable"
            end
            object.path = best_path
            object.target = target.id
        else
            local path = Hex.path(map, object.q, object.r, command.q, command.r, blocked, definition.naval)
            if not path then
                return false, "No route to that tile"
            end
            object.path = path
            object.target = nil
        end
        object.move_progress = nil
        Construction.cancel(state, object, true)
        return true, "Order accepted"
    end
    return false, "Unknown order"
end

function Simulation.step(state, map)
    if state.winner ~= 0 then
        return
    end
    state.tick = state.tick + 1
    local blocked = blockers(state)
    local damage = {}
    for _, object in ipairs(state.objects) do
        local definition = Catalog[object.kind]
        if object.hp > 0 then
            if object.progress == 0 then
                local player = state.players[object.owner]
                if state.tick % 10 == 0 then
                    player.gold = math.min(100000, player.gold + (definition.income or 0))
                end
                if object.queue and #object.queue > 0 then
                    object.training_remaining = math.max(0, object.training_remaining - 1)
                    if object.training_remaining == 0 then
                        local entry = Catalog[object.queue[1]]
                        local q, r = deployment_tile(map, object, entry, blocked)
                        if q then
                            add(state, map, object.owner, object.queue[1], q, r)
                            table.remove(object.queue, 1)
                            object.training_remaining = object.queue[1] and Catalog[object.queue[1]].training or nil
                        end
                    end
                end
                local moved = false
                if object.path and #object.path > 0 then
                    local next_tile = object.path[1]
                    if blocked[Hex.key(next_tile[1], next_tile[2])] then
                        object.path = nil
                    else
                        if not object.move_progress then
                            object.move_progress = 0
                            object.move_x, object.move_z = object.x, object.z
                            object.move_y = object.y or Hex.surface(map, object.q, object.r, definition.naval)
                        end
                        moved = true
                        object.move_progress = object.move_progress + 1
                        local t = math.min(1, object.move_progress / definition.speed)
                        local target_x, target_z = Hex.world(next_tile[1], next_tile[2])
                        object.x = object.move_x + (target_x - object.move_x) * t
                        object.z = object.move_z + (target_z - object.move_z) * t
                        local target_y = Hex.surface(map, next_tile[1], next_tile[2], definition.naval)
                        object.y = object.move_y + (target_y - object.move_y) * t
                        if t == 1 then
                            table.remove(object.path, 1)
                            object.q, object.r = next_tile[1], next_tile[2]
                            object.move_progress = nil
                        end
                    end
                end
                Construction.update_worker(state, map, object, blocked, moved)
                object.cooldown = math.max(0, object.cooldown - 1)
                if definition.damage and object.cooldown == 0 then
                    local target = Simulation.find(state, object.target)
                    if not enemy_alive(state, object, target) then
                        if object.target then
                            object.path = nil
                            object.move_progress = nil
                        end
                        object.target = nil
                        target = nil
                    end
                    if target and Hex.distance(object.q, object.r, target.q, target.r) > definition.range then
                        -- An explicit attack remains focused on that target. Follow a
                        -- moving target again after reaching the previous firing tile.
                        if state.tick % 5 == 0 and (not object.path or #object.path == 0) then
                            Simulation.command(state, map, object.owner, {
                                kind = "attack", id = object.id, target = target.id, q = target.q, r = target.r,
                            })
                        end
                        target = nil
                    elseif not target then
                        target = Simulation.enemies_by_distance(state, object, definition.range)[1]
                    end
                    if target then
                        damage[target.id] = (damage[target.id] or 0) + definition.damage
                        object.cooldown = 5
                        object.shot = target.id
                        object.shot_tick = state.tick
                    end
                end
                if definition.heal and state.tick % 5 == 0 then
                    for _, ally in ipairs(state.objects) do
                        if ally.owner == object.owner and ally.hp > 0 and Hex.distance(object.q, object.r, ally.q, ally.r) <= 2 then
                            ally.hp = math.min(Catalog[ally.kind].hp, ally.hp + definition.heal)
                        end
                    end
                end
            end
        end
    end
    Construction.advance(state, map, blocked)
    -- Simultaneous damage prevents traversal order from deciding mutual kills.
    for _, object in ipairs(state.objects) do
        object.hp = object.hp - (damage[object.id] or 0)
        if object.kind == "core" and object.hp <= 0 then
            state.players[object.owner].defeated = true
        end
    end
    local survivors, last = 0, 0
    for slot, player in ipairs(state.players) do
        if not player.defeated then
            survivors, last = survivors + 1, slot
        end
    end
    if survivors <= 1 then
        state.winner = survivors == 0 and -1 or last
    end
    local living = {}
    for _, object in ipairs(state.objects) do
        if object.hp > 0 and not state.players[object.owner].defeated then
            living[#living + 1] = object
        end
    end
    state.objects = living
end

-- Human orders stay private; only AI walking intent is exposed for route feedback.
function Simulation.snapshot(state)
    local objects = {}
    for _, object in ipairs(state.objects) do
        objects[#objects + 1] = {
            id = object.id, owner = object.owner, kind = object.kind, q = object.q, r = object.r,
            hp = object.hp, progress = object.progress, shot = object.shot, shot_tick = object.shot_tick,
            x = object.x, y = object.y, z = object.z,
            moving = (object.path ~= nil and #object.path > 0) or object.returning == true or (object.job ~= nil and not object.working),
            working = object.working or nil, work_target = object.job, returning = object.returning or nil,
            queue = object.queue and #object.queue > 0 and object.queue or nil,
            training_remaining = object.training_remaining,
            ai_route = state.players[object.owner].is_ai and Hex.encode_route(object.q, object.r, object.path) or nil,
        }
    end
    return {format_version = 1, seed = state.seed, tick = state.tick, players = state.players, objects = objects, winner = state.winner}
end

return Simulation
