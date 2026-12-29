-- Authored silhouettes and crossings, with deterministic terrain dressing.
-- u = q + r/2 and v = r keep the layouts readable as top-down map sketches.
local Maps = {}
Maps.definitions = {
    {seed = 1001, name = "Verdant Frontier", radius = 23, theme = "temperate", shape = "frontier",
        description = "An irregular green continent with sheltered bays and raised inland bastions.",
        spawns = {{-5, 0}, {5, 0}, {-7, -11}, {13, -9}, {-16, 10}, {-3, 14}}},
    {seed = 1002, name = "Frostbound Heights", radius = 24, theme = "winter", shape = "crescent",
        description = "A snowy crescent around a sheltered sea, with high passes and two satellite islands.",
        spawns = {{-12, 0}, {12, 0}, {-4, -13}, {15, -12}, {-16, 12}, {3, 12}}},
    {seed = 1003, name = "Twin Shores", radius = 25, theme = "temperate", shape = "shores",
        description = "Two long, irregular islands. Three wooden crossings connect their inland approaches.",
        spawns = {{-11, 0}, {11, 0}, {-5, -12}, {17, -12}, {-17, 12}, {5, 12}}},
    {seed = 1004, name = "Crosswind Isles", radius = 26, theme = "coastal", shape = "isles",
        description = "Six outer islands and a contested central hub, linked by narrow crossings.",
        spawns = {{-15, 0}, {15, 0}, {-2, -15}, {15, -15}, {-15, 15}, {1, 15}}},
    {seed = 1005, name = "Dune Bastion", radius = 24, theme = "desert", shape = "bastion",
        description = "A broad desert plateau above a green coastal delta and a southern outpost.",
        spawns = {{-12, -1}, {12, -1}, {-2, -12}, {13, -12}, {-11, 10}, {1, 13}}},
}

-- Increase land, distances and starting-region spacing together; tile size and
-- unit/building scale stay unchanged. Authored silhouette coordinates remain legible.
for _, definition in ipairs(Maps.definitions) do
    definition.scale = 1.6
    definition.radius = math.ceil(definition.radius * definition.scale)
end

function Maps.definition(seed)
    for _, definition in ipairs(Maps.definitions) do
        if definition.seed == seed then
            return definition
        end
    end
end

local function ellipse(u, v, x, y, width, height)
    return ((u - x) / width) ^ 2 + ((v - y) / height) ^ 2 <= 1
end

local function polygon(u, v, points)
    local inside = false
    local previous = points[#points]
    for _, current in ipairs(points) do
        if (current[2] > v) ~= (previous[2] > v) then
            local crossing = (previous[1] - current[1]) * (v - current[2]) / (previous[2] - current[2]) + current[1]
            if u < crossing then
                inside = not inside
            end
        end
        previous = current
    end
    return inside
end

local frontier = {{-16,-11}, {-9,-17}, {0,-14}, {7,-17}, {15,-11}, {12,-5}, {18,-1},
    {15,5}, {10,6}, {13,13}, {7,18}, {-2,16}, {-7,19}, {-14,12}, {-11,6}, {-18,3}, {-15,-3}, {-20,-6}}
local bastion = {{-17,-10}, {-9,-17}, {2,-16}, {10,-17}, {18,-10}, {16,-2}, {18,3},
    {12,8}, {8,9}, {6,13}, {-1,16}, {-7,12}, {-12,12}, {-16,7}, {-15,2}, {-19,-2}}

local function land(definition, u, v)
    if definition.shape == "frontier" then
        return polygon(u, v, frontier) and not ellipse(u, v, -15, 4, 5, 3)
    elseif definition.shape == "crescent" then
        local outer = ellipse(u, v, 0, 0, 19, 18)
        local bay = ellipse(u, v, 1, 7, 9.5, 11) or (math.abs(u - 1) < 6 and v > 9)
        return (outer and not bay) or ellipse(u, v, 2, 6, 2.8, 2.7) or ellipse(u, v, -2, 20, 2.2, 1.8)
    elseif definition.shape == "shores" then
        local left = ellipse(u,v,-10,-12,4.7,7) or ellipse(u,v,-12,-2,6,9)
            or ellipse(u,v,-10,10,5.5,8) or ellipse(u,v,-13,17,3.8,3)
        local right = ellipse(u,v,10,-12,5.4,7) or ellipse(u,v,11,-1,5.8,9)
            or ellipse(u,v,12,10,6.3,8) or ellipse(u,v,15,16,3.6,4)
        return left or right
    elseif definition.shape == "isles" then
        if ellipse(u, v, 0, 0, 5, 5.5) then
            return true
        end
        for index, spawn in ipairs(definition.spawns) do
            local x, y = spawn[1] + spawn[2] / 2, spawn[2]
            if ellipse(u, v, x, y, 4.5 + index % 2, 5.5)
                or ellipse(u, v, x + (index % 2 == 0 and 3 or -3), y + 2, 2.8, 3) then
                return true
            end
        end
        return false
    end
    return polygon(u, v, bastion)
end

local function level(definition, u, v)
    if definition.shape == "shores" then
        return math.max(0, math.min(4, math.floor((math.abs(u) - 7) / 2)))
    elseif definition.shape == "crescent" then
        return math.max(0, math.min(5, math.floor((math.abs(u) + math.abs(v) - 10) / 2.5)))
    elseif definition.shape == "isles" then
        return math.max(0, math.min(3, math.floor((4 - math.abs(u) - math.abs(v) / 2))))
    elseif definition.shape == "bastion" then
        return v < 4 and math.max(1, math.min(4, math.floor((-v + 8) / 4))) or 0
    end
    return math.max(0, math.min(4, math.floor((-v - 3) / 2)))
end

local function route(map, hex, from, to, bridge)
    local steps = hex.distance(from[1], from[2], to[1], to[2])
    local previous, cells = nil, {}
    for index = 0, steps do
        local t = steps == 0 and 0 or index / steps
        local q, r = hex.round(from[1] + (to[1] - from[1]) * t, from[2] + (to[2] - from[2]) * t)
        local tile = map.by_key[hex.key(q, r)]
        if tile and (bridge or not hex.water(tile)) then
            if hex.water(tile) then
                tile.kind = "bridge"
            elseif tile.kind ~= "bridge" and tile.kind ~= "farmland" and tile.kind ~= "gold" then
                tile.kind = map.theme == "winter" and "snow" or "grass"
            end
            tile.level = tile.kind == "bridge" and 3 or 0
            cells[#cells + 1] = tile
            if tile.kind == "bridge" and previous then
                local x, z = hex.world(q, r)
                local px, pz = hex.world(previous[1], previous[2])
                tile.bridge_angle = -math.atan(z - pz, x - px)
                local next_t = math.min(1, (index + 1) / steps)
                local nq, nr = hex.round(from[1] + (to[1] - from[1]) * next_t, from[2] + (to[2] - from[2]) * next_t)
                local nx, nz = hex.world(nq, nr)
                tile.bridge_exit_angle = -math.atan(nz - z, nx - x)
            end
        end
        previous = {q, r}
    end
    if bridge then
        -- The first land cell at either end is a flush landing at deck height.
        -- Gradual approaches begin behind the landing, never at the water's edge.
        for index, tile in ipairs(cells) do
            if tile.kind == "bridge" then
                for _, adjacent in ipairs({index - 1, index + 1}) do
                    local landing = cells[adjacent]
                    if landing and landing.kind ~= "bridge" then
                        landing.level = tile.level
                        landing.bridge_landing = true
                    end
                end
            end
        end
        for index = 2, #cells do
            cells[index].level = math.max(cells[index].level, cells[index - 1].level - 1)
        end
        for index = #cells - 1, 1, -1 do
            cells[index].level = math.max(cells[index].level, cells[index + 1].level - 1)
        end
    end
end

local function shore_distances(map, hex)
    local queue, distances = {}, {}
    for _, tile in ipairs(map.tiles) do
        if not hex.water(tile) then
            local key = hex.key(tile.q, tile.r)
            distances[key] = 0
            queue[#queue + 1] = tile
        end
    end
    local cursor = 1
    while cursor <= #queue do
        local tile = queue[cursor]
        cursor = cursor + 1
        for _, direction in ipairs(hex.directions) do
            local key = hex.key(tile.q + direction[1], tile.r + direction[2])
            local next_tile = map.by_key[key]
            if next_tile and not distances[key] then
                distances[key] = distances[hex.key(tile.q, tile.r)] + 1
                queue[#queue + 1] = next_tile
            end
        end
    end
    return distances
end

local function place_oil(map, hex)
    local distances = shore_distances(map, hex)
    local candidates = {}
    for _, tile in ipairs(map.tiles) do
        local distance = distances[hex.key(tile.q, tile.r)] or 0
        if hex.water(tile) and distance > 0 and distance <= 2 then
            tile.shallow = distance
        end
        if hex.water(tile) and distance >= 3 and hex.distance(0, 0, tile.q, tile.r) <= map.radius - 2 then
            candidates[#candidates + 1] = tile
        end
    end
    map.oil_sites = {}
    local anchors = {{0,-21}, {18,-12}, {21,0}, {18,12}, {0,21}, {-18,12}, {-21,0}, {-18,-12}, {0,-4}, {0,5}}
    for _, anchor in ipairs(anchors) do
        local best, best_distance
        for _, tile in ipairs(candidates) do
            local separated = true
            for _, site in ipairs(map.oil_sites) do
                if hex.distance(tile.q, tile.r, site.q, site.r) < 5 then
                    separated = false
                end
            end
            local distance = (tile.q + tile.r / 2 - anchor[1] * map.scale) ^ 2 + (tile.r - anchor[2] * map.scale) ^ 2
            if separated and (not best or distance < best_distance) then
                best, best_distance = tile, distance
            end
        end
        if best then
            best.kind = "oil_water"
            map.oil_sites[#map.oil_sites + 1] = best
        end
    end
end

function Maps.generate(seed, hex)
    local definition = assert(Maps.definition(seed), "Unknown Empires map")
    local map = {seed = seed, name = definition.name, radius = definition.radius,
        theme = definition.theme, scale = definition.scale, spawns = {}, tiles = {}, by_key = {}}
    for _, spawn in ipairs(definition.spawns) do
        local q, r = hex.round(spawn[1] * map.scale, spawn[2] * map.scale)
        map.spawns[#map.spawns + 1] = {q, r}
    end
    for r = -map.radius, map.radius do
        for q = -map.radius, map.radius do
            if hex.distance(q, r, 0, 0) <= map.radius then
                local u = q + r / 2
                local is_land = land(definition, u / map.scale, r / map.scale)
                local tile = {q = q, r = r, kind = is_land and (map.theme == "winter" and "snow" or "grass") or "water",
                    level = is_land and level(definition, u / map.scale, r / map.scale) or 0}
                map.tiles[#map.tiles + 1] = tile
                map.by_key[hex.key(q, r)] = tile
            end
        end
    end
    -- Paint a one-tile shore without perturbing the authored silhouette.
    for _, tile in ipairs(map.tiles) do
        if not hex.water(tile) then
            local coast = false
            for _, direction in ipairs(hex.directions) do
                if hex.water(map.by_key[hex.key(tile.q + direction[1], tile.r + direction[2])]) then
                    coast = true
                end
            end
            local u, v = tile.q + tile.r / 2, tile.r
            if coast then
                tile.kind, tile.level = "sand", 0
            elseif map.theme == "desert" and v < 5 * map.scale then
                tile.kind = "sand"
            end
            local woodland = math.sin(u / map.scale * 0.39 + v / map.scale * 0.24) + math.cos(v / map.scale * 0.43 - u / map.scale * 0.17)
            if not coast and woodland > 1.15 and not (map.theme == "desert" and v < 5 * map.scale) then
                tile.kind = "forest"
            elseif not coast and woodland < -1.6 then
                tile.kind = "mountain"
            end
        end
    end
    for index, spawn in ipairs(map.spawns) do
        -- Routes clear existing land only. They never turn a bay into a land bridge.
        local destination = definition.shape == "shores" and {spawn[1], 0} or {0, 0}
        route(map, hex, spawn, destination, false)
        for _, tile in ipairs(map.tiles) do
            if hex.distance(tile.q, tile.r, spawn[1], spawn[2]) <= 2 then
                tile.kind = map.theme == "winter" and "snow" or "grass"
                tile.level = 0
            end
        end
        local sign = index % 2 == 1 and 1 or -1
        local sites = {{0, 2 * sign, "farmland"}, {2 * sign, sign, "farmland"}, {sign, 1, "gold"}}
        for _, resource in ipairs(sites) do
            local tile = map.by_key[hex.key(spawn[1] + resource[1], spawn[2] + resource[2])]
            tile.kind, tile.level = resource[3], 0
        end
        -- A short terrace ramp leads away from each cleared base toward its region.
        local u, v = spawn[1] + spawn[2] / 2, spawn[2]
        local toward_q, toward_r = hex.round(u * 0.75 - v / 2, v * 0.75)
        route(map, hex, spawn, {toward_q, toward_r}, false)
    end
    if definition.shape == "shores" then
        for _, row in ipairs({-8, 0, 8}) do
            local r = math.floor(row * map.scale + 0.5)
            local aq, ar = hex.round(-14 * map.scale - r / 2, r)
            local bq, br = hex.round(14 * map.scale - r / 2, r)
            route(map, hex, {aq, ar}, {bq, br}, true)
        end
    elseif definition.shape == "isles" then
        for _, spawn in ipairs(map.spawns) do
            route(map, hex, spawn, {0, 0}, true)
        end
    end
    place_oil(map, hex)
    local half_width, half_depth = 0, 0
    for _, tile in ipairs(map.tiles) do
        if not hex.water(tile) then
            local x, z = hex.world(tile.q, tile.r)
            half_width = math.max(half_width, math.abs(x) + hex.size)
            half_depth = math.max(half_depth, math.abs(z) + hex.size)
        end
    end
    map.overview_size = math.max(half_depth, half_width / (16 / 9)) * 2.2
    return map
end

return Maps
