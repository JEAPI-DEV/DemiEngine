-- Axial pointy-top coordinates. Direction order also breaks pathfinding ties.
local Hex = { radius = 9, size = 1.6 }
Hex.directions = { {1, 0}, {0, 1}, {-1, 1}, {-1, 0}, {0, -1}, {1, -1} }

function Hex.key(q, r)
    return string.format("%d:%d", q, r)
end

function Hex.water(tile)
    return tile and (tile.kind == "water" or tile.kind == "oil_water")
end

function Hex.passable(tile, naval)
    if not tile then
        return false
    end
    if naval then
        return Hex.water(tile) or tile.kind == "bridge"
    end
    return not Hex.water(tile) and tile.kind ~= "mountain" and tile.kind ~= "forest"
end

-- One byte per neighboring tile keeps AI intent compact in TLS snapshots.
function Hex.encode_route(q, r, path)
    local encoded = {}
    for _, step in ipairs(path or {}) do
        local found
        for index, direction in ipairs(Hex.directions) do
            if step[1] == q + direction[1] and step[2] == r + direction[2] then
                found = tostring(index - 1)
                break
            end
        end
        assert(found, "Route must contain neighboring hexes")
        encoded[#encoded + 1] = found
        q, r = step[1], step[2]
    end
    return #encoded > 0 and table.concat(encoded) or nil
end

function Hex.decode_route(map, q, r, encoded)
    if type(encoded) ~= "string" or #encoded > #map.tiles or encoded:find("[^0-5]") then
        return nil
    end
    local steps = {{q = q, r = r}}
    for index = 1, #encoded do
        local direction = Hex.directions[tonumber(encoded:sub(index, index)) + 1]
        q, r = q + direction[1], r + direction[2]
        if not map.by_key[Hex.key(q, r)] then
            return nil
        end
        steps[#steps + 1] = {q = q, r = r}
    end
    return steps
end

function Hex.distance(aq, ar, bq, br)
    local q, r = aq - bq, ar - br
    return math.max(math.abs(q), math.abs(r), math.abs(q + r))
end

function Hex.world(q, r)
    return math.sqrt(3) * Hex.size * (q + r / 2), 1.5 * Hex.size * r
end

function Hex.round(q, r)
    local x, y, z = math.floor(q + 0.5), math.floor(-q - r + 0.5), math.floor(r + 0.5)
    local dx, dy, dz = math.abs(x - q), math.abs(y + q + r), math.abs(z - r)
    if dx > dy and dx > dz then
        x = -y - z
    elseif dz > dy then
        z = -x - y
    end
    return x, z
end

function Hex.from_world(x, z)
    return Hex.round((math.sqrt(3) * x / 3 - z / 3) / Hex.size, (2 * z / 3) / Hex.size)
end

function Hex.map(seed)
    return require("empires.maps").generate(seed, Hex)
end

function Hex.surface(map, q, r, naval)
    local tile = map.by_key[Hex.key(q, r)]
    if naval or Hex.water(tile) then
        return -0.3
    end
    return tile and (tile.level or 0) * 0.5 or 0
end

function Hex.can_step(map, aq, ar, bq, br, naval)
    local from = map.by_key[Hex.key(aq, ar)]
    local to = map.by_key[Hex.key(bq, br)]
    return from ~= nil and Hex.passable(to, naval)
        and (naval or math.abs((from.level or 0) - (to.level or 0)) <= 1)
end

function Hex.pick(map, ray)
    if not ray or ray.direction[2] >= -0.0001 then
        return
    end
    local nearest, hit_q, hit_r, hit_x, hit_z
    for level = -1, 5 do
        local height = level == -1 and -0.3 or level * 0.5
        local distance = (height - ray.origin[2]) / ray.direction[2]
        if distance >= 0 and (not nearest or distance < nearest) then
            local x = ray.origin[1] + ray.direction[1] * distance
            local z = ray.origin[3] + ray.direction[3] * distance
            local q, r = Hex.from_world(x, z)
            if map.by_key[Hex.key(q, r)] and math.abs(Hex.surface(map, q, r) - height) < 0.001 then
                nearest, hit_q, hit_r, hit_x, hit_z = distance, q, r, x, z
            end
        end
    end
    return hit_q, hit_r, hit_x, hit_z
end

function Hex.path(map, aq, ar, bq, br, blocked, naval)
    local goal = map.by_key[Hex.key(bq, br)]
    if not Hex.passable(goal, naval) then
        return nil
    end
    local start = Hex.key(aq, ar)
    local goal_key = Hex.key(bq, br)
    local queue = { {aq, ar} }
    local previous = { [start] = false }
    local cursor = 1
    while cursor <= #queue do
        local point = queue[cursor]
        cursor = cursor + 1
        local key = Hex.key(point[1], point[2])
        if key == goal_key then
            local path = {}
            while previous[key] do
                table.insert(path, 1, point)
                point = previous[key]
                key = Hex.key(point[1], point[2])
            end
            return path
        end
        for _, direction in ipairs(Hex.directions) do
            local q, r = point[1] + direction[1], point[2] + direction[2]
            local next_key = Hex.key(q, r)
            local tile = map.by_key[next_key]
            local passable = Hex.can_step(map, point[1], point[2], q, r, naval) and not blocked[next_key]
            if passable and previous[next_key] == nil then
                previous[next_key] = point
                queue[#queue + 1] = {q, r}
            end
        end
    end
    return nil
end

return Hex
