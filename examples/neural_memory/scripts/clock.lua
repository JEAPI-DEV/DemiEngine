local Task = require("learning")
local Clock = {}

function Clock:on_fixed_update()
    if Task.context and Task.context.training then
        Task.tick()
    end
end

return Clock
