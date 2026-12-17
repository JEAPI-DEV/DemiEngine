local Task = require("learning")
local Body = {}

function Body:on_fixed_update()
    Task.tick()
end

return Body
