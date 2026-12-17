-- Scene script instances are loaded independently. Requiring the domain module
-- gives the controller and E2E tests the same stable NPC group in this Lua VM.
local Runtime = require("runtime")
local Profile = require("demi.profile")
local Controller = {}

function Controller:on_create()
    Runtime:on_create()
end

local function update_runtime()
    Runtime:on_fixed_update()
end

function Controller:on_fixed_update()
    local phase = "Bench.neural_memory.loading"
    if Runtime.ready then
        phase = Runtime.finished and "Bench.neural_memory.idle" or "Bench.neural_memory.active"
    end
    assert(Profile.scope(phase, update_runtime), "Memory runtime update failed")
end

function Controller:on_destroy()
    Runtime:on_destroy()
end

return Controller
