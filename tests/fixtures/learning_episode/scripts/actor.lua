local Task = require("task")
local Random = require("demi.math.random")
local Application = require("demi.application")
local Actor = {}

function Actor:on_start()
    assert(Task.context.testing, "configure must run before game startup")
    Task.startup_state = Random.state()
    Task.initial = Random.integer(1, 1000000)
    Task.data_path = Application.user_data_path()
    local old = io.open(Task.data_path .. "/episode-marker", "r")
    Task.dirty_storage = old ~= nil
    if old then old:close() end
    local marker = assert(io.open(Task.data_path .. "/episode-marker", "w"))
    marker:write("private episode data")
    marker:close()
end

function Actor:on_fixed_update()
    Task.ticks = Task.ticks + 1
end

return Actor
