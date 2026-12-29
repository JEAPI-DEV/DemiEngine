local Hex = require("empires.hex")
local Catalog = require("empires.catalog")
local Formation = {}

local function slots(count)
    local result = {}
    local radius = 0
    while #result < count do
        for r = -radius, radius do
            for q = -radius, radius do
                if Hex.distance(q, r, 0, 0) == radius then
                    result[#result + 1] = {q = q, r = r}
                end
            end
        end
        radius = radius + 1
    end
    return result, math.max(1, radius - 1)
end

-- Formation offsets are presentation only. Every actor keeps its own server
-- identity, path, health, production cost and attack. Arrival never merges units.
function Formation.layout(objects)
    local buckets = {}
    for _, object in ipairs(objects) do
        local assigned = object.job or object.work_target or object.returning
        if object.hp > 0 and not Catalog[object.kind].building and not assigned then
            local q, r = object.q, object.r
            if object.x then
                q, r = Hex.from_world(object.x, object.z)
            end
            local key = Hex.key(q, r)
            buckets[key] = buckets[key] or {}
            buckets[key][#buckets[key] + 1] = object
        end
    end
    local result = {}
    for _, bucket in pairs(buckets) do
        table.sort(bucket, function(left, right)
            return left.id < right.id
        end)
        local points, rings = slots(#bucket)
        local spacing = math.min(0.9, 1.15 / rings)
        local center_q, center_r = 0, 0
        for index = 1, #bucket do
            center_q = center_q + points[index].q / #bucket
            center_r = center_r + points[index].r / #bucket
        end
        for index, object in ipairs(bucket) do
            local point = points[index]
            local width = Catalog[object.kind].animated and 0.65 or 2.25
            local scale = #bucket == 1 and 1 or math.min(1, spacing * 0.84 / width)
            result[object.id] = {
                x = spacing * (point.q - center_q + (point.r - center_r) / 2),
                z = spacing * math.sqrt(3) / 2 * (point.r - center_r),
                scale = scale,
                count = #bucket,
            }
        end
    end
    return result
end

return Formation
