-- Qualify the task's teacher with native Box2D and masks, without camera/GPU work.
local Task = require("learning")
local Probe = {}

function Probe.configure(context)
    Task.configure(context)
end

function Probe.describe()
    return {
        observation_space = {type = "Box", shape = {1}, dtype = "float32", low = 0, high = 1},
        action_space = {type = "Discrete", n = 5}
    }
end

function Probe.reset(seed, options)
    Task.reset(seed, options)
end

function Probe.action(action)
    Task.action(action)
end

function Probe.observe()
    local result = Task.observe()
    result.observation = {0}
    return result
end

return Probe
