local Task = require("learning")
local Input = require("demi.input")
local Random = require("demi.math.random")
local Actor = {}

function Actor:on_start()
    if not Task.context.training then
        Task.reset(Random.integer(1, 2147483647), {})
    end
end

function Actor:on_update()
    Task.finalize_feedback()
    if Task.context.training or Task.context.external_control then
        return
    end
    if Input.key_pressed("r") then
        if self.policy then
            self.policy:close()
            self.policy = nil
        end
        Task.reset(Random.integer(1, 2147483647), {})
    end
    if Task.success then
        Task.action(0)
        if self.policy then
            self.policy:close()
            self.policy = nil
        end
        return
    end
    if Input.key_pressed("p") and not self.policy then
        local Policy = require("navigation.policy")
        self.policy = Policy.new()
    end
    if self.policy then
        local action = self.policy:update(Task.ticks)
        if action then
            Task.action(action)
        end
    else
        local action = 0
        if Input.key_down("d") then
            action = 1
        elseif Input.key_down("w") then
            action = 2
        elseif Input.key_down("a") then
            action = 3
        elseif Input.key_down("s") then
            action = 4
        end
        Task.action(action)
    end
end

function Actor:on_fixed_update(dt)
    Task.tick(dt)
    if Task.success and not Task.context.training then
        Task.action(0)
    end
end

function Actor:on_destroy()
    if self.policy then
        self.policy:close()
    end
end

return Actor
