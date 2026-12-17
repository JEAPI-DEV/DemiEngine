local Camera = require("demi.camera2d")
local Entity = require("demi.entity")
local Task = require("learning")
local Test = require("demi.test")

local function capture()
    local request, message = Camera.capture("camera", 64, 64)
    assert(request, message or "Camera capture rejected")
    for attempt = 1, 100 do
        if request:done() then
            break
        end
        Test.wait(0.05)
    end
    assert(request:done(), "Camera obstacle visibility capture timed out")
    local image, error_message = request:result()
    assert(image, error_message or "Camera obstacle visibility capture failed")
    return image
end

local function check_obstacles(image)
    local bytes = image:bytes()
    local half_height = assert(Entity.get_config("camera", "Camera2D", "orthographic_size"))
    local half_width = half_height * image:width() / image:height()
    local color = assert(Entity.get_config("map_wall_01", "Sprite", "color"))
    local occupied = {}
    for _, cell in ipairs(Task.layout.cells) do
        occupied[cell.index] = true
    end
    for row = 0, 7 do
        for column = 0, 7 do
            local world_x, world_y = Task.grid:cell_to_world(column, row)
            local pixel_x = math.floor((world_x + half_width) / (half_width * 2) * image:width())
            local pixel_y = math.floor((half_height - world_y) / (half_height * 2) * image:height())
            local wall_pixels = 0
            for offset_y = -1, 1 do
                for offset_x = -1, 1 do
                    local index = ((pixel_y + offset_y) * image:width() + pixel_x + offset_x) * 3 + 1
                    local red, green, blue = string.byte(bytes, index, index + 2)
                    if math.abs(red - color[1] * 255) < 5
                        and math.abs(green - color[2] * 255) < 5
                        and math.abs(blue - color[3] * 255) < 5 then
                        wall_pixels = wall_pixels + 1
                    end
                end
            end
            local is_wall = occupied[row * 8 + column] or false
            assert(is_wall and wall_pixels >= 5 or not is_wall and wall_pixels == 0,
                string.format("Camera obstacle mismatch layout=%s cell=(%d,%d) expected_wall=%s brown_pixels=%d/9",
                    Task.layout.id, column, row, tostring(is_wall), wall_pixels))
        end
    end
end

return {
    {
        name = "Camera observations include dynamically enabled obstacles across layout resets",
        func = function()
            Task.configure({external_control = true, map_pool = "test", supervision = false})
            for _, seed in ipairs({500000, 500001, 500000}) do
                Task.reset(seed, {})
                Task.action(0)
                Test.wait(0.05)
                check_obstacles(capture())
            end
            Task.reset(500000, {})
            Task.configure({})
        end,
    },
}
