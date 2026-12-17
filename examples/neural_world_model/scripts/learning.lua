local Transform = require("demi.transform2d")
local Rigidbody = require("demi.physics.rigidbody2d")
local Random = require("demi.math.random")
local Learning = require("world.learning")
local Task = {ticks = 0, reward = 0}
local directions = {{0, 0}, {3, 0}, {-3, 0}, {0, 3}, {0, -3}}

function Task.configure(context)
    Task.context = context
end

function Task.describe()
    return {
        observation_space = {type = "Dict", spaces = {
            state = {type = "Box", shape = {4}, dtype = "float32", low = -10, high = 10}
        }},
        action_space = {type = "Discrete", n = 5},
        learning = Learning
    }
end

function Task.reset(seed, options)
    Task.ticks = 0
    Task.reward = 0
    local extent = Task.context and Task.context.reset_extent or 1
    assert(extent > 0 and extent < 4, "Reset extent must stay inside the terminal boundary")
    assert(Transform.set_position("body", Random.range(-extent, extent), Random.range(-extent, extent)))
    assert(Rigidbody.set_velocity("body", 0, 0))
end

function Task.action(action)
    local direction = assert(directions[action + 1])
    assert(Rigidbody.set_velocity("body", direction[1], direction[2]))
end

function Task.tick()
    Task.ticks = Task.ticks + 1
    local x, y = Transform.get_position("body")
    Task.reward = -0.1 * (x * x + y * y)
end

function Task.observe()
    local x, y = Transform.get_position("body")
    local vx, vy = Rigidbody.get_velocity("body")
    return {
        observation = {state = {x, y, vx / 3, vy / 3}},
        reward = Task.reward,
        terminated = math.abs(x) > 4 or math.abs(y) > 4,
        info = {ticks = Task.ticks}
    }
end

return Task
