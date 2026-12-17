local Transform = require("demi.transform2d")
local Rigidbody = require("demi.physics.rigidbody2d")
local Entity = require("demi.entity")
local Task = {context = {}, ticks = 0}

function Task.configure(context)
    Task.context = context
end

function Task.describe()
    local children = {
        state = {type = "Box", shape = {4}, dtype = "float32", low = -1000000, high = 1000000}
    }
    if Task.context.rgb then
        children.rgb = {type = "Box", shape = {64, 64, 3}, dtype = "uint8", low = 0, high = 255}
    end
    return {
        observation_space = {type = "Dict", spaces = children},
        action_space = {type = "Discrete", n = 3}
    }
end

function Task.reset(seed, options)
    Task.ticks = 0
    Task.limit = options.limit or 4
    Task.bad_reward = options.bad_reward or false
    assert(Entity.set_enabled("runtime_wall", options.wall_enabled or false))
    assert(Transform.set_position("actor", 0, 0))
    assert(Rigidbody.set_velocity("actor", 0, 0))
end

function Task.action(value)
    assert(Rigidbody.set_velocity("actor", value - 1, 0))
end

function Task.observe()
    local x, y = Transform.get_position("actor")
    return {
        observation = {state = {Task.initial, Task.ticks, x, y}},
        reward = Task.bad_reward and math.huge or 1,
        terminated = Task.ticks >= Task.limit,
        truncated = Task.context.truncated or false,
        info = {startup_state = Task.startup_state, dirty_storage = Task.dirty_storage, data_path = Task.data_path,
                wall_enabled = Entity.is_enabled("runtime_wall")}
    }
end

return Task
