local Transform = require("demi.transform3d")
local Rigidbody = require("demi.physics.rigidbody3d")
local Task = {}

function Task.describe()
    return {
        observation_space = {type = "Dict", spaces = {
            position = {type = "Box", shape = {3}, dtype = "float32", low = -1000, high = 1000},
            velocity = {type = "Box", shape = {3}, dtype = "float32", low = -100, high = 100}
        }},
        action_space = {type = "Box", shape = {3}, dtype = "float32", low = -10, high = 10}
    }
end

function Task.reset(seed, options)
    assert(Transform.set_position("actor", 0, 0, 0))
    assert(Rigidbody.set_velocity("actor", 0, 0, 0))
end

function Task.action(action)
    assert(Rigidbody.set_velocity("actor", action[1], action[2], action[3]))
end

function Task.observe()
    -- Read the native synchronized body/transform. No Lua integration or
    -- artificial position update substitutes for the engine's Jolt simulation.
    return {
        observation = {
            position = {Transform.get_position("actor")},
            velocity = {Rigidbody.get_velocity("actor")}
        },
        reward = 0,
        terminated = false,
        info = {}
    }
end

return Task
