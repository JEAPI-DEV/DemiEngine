-- Pure camera calculations; the controller applies the pose through engine APIs.
local Hex = require("empires.hex")
local Camera = {}

function Camera.maximum(map)
    return math.max(52, map.overview_size or map.radius * 4.8)
end

function Camera.zoom(map, current, scroll)
    return math.max(14, math.min(Camera.maximum(map), current * math.exp(-scroll * 0.13)))
end

function Camera.pose(map, zoom)
    local overview = math.max(0, math.min(1, (zoom - 32) / (Camera.maximum(map) - 32)))
    overview = overview * overview * (3 - 2 * overview)
    local pitch = math.rad(48 + overview * 40)
    return math.sin(pitch) * 80, math.cos(pitch) * 80, overview
end

function Camera.pan(map, zoom, pan_x, pan_z, dx, dy, viewport_height)
    local eye_height = Camera.pose(map, zoom)
    local units_per_pixel = zoom / math.max(1, viewport_height)
    local x = pan_x - dx * units_per_pixel
    local z = pan_z - dy * units_per_pixel / (eye_height / 80)
    local limit_x = map.radius * math.sqrt(3) * Hex.size
    local limit_z = map.radius * 1.5 * Hex.size
    return math.max(-limit_x, math.min(limit_x, x)), math.max(-limit_z, math.min(limit_z, z))
end

return Camera
