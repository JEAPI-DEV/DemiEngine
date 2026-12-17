local Transform = require("demi.transform2d")
local Rigidbody = require("demi.physics.rigidbody2d")
local Learning = require("navigation.learning")
local Layouts = require("navigation.layouts")
local Feedback = require("navigation.feedback")
local Entity = require("demi.entity")
local Physics = require("demi.physics.query2d")
local Task = {context = {}, ticks = 0, reward = 0, success = false}
local directions = {{0, 0}, {3, 0}, {0, 3}, {-3, 0}, {0, -3}}

function Task.configure(context)
    assert(context.map_pool == nil or Layouts.pool_sizes[context.map_pool], "Unknown navigation map pool")
    Task.context = context
end

function Task.describe()
    return {
        observation_space = {type = "Dict", spaces = {
            rgb = {type = "Box", shape = {64, 64, 3}, dtype = "uint8", low = 0, high = 255},
            proprio = {type = "Box", shape = {2}, dtype = "float32", low = -2, high = 2}
        }},
        action_space = {type = "Discrete", n = 5},
        learning = Learning
    }
end

local function distance()
    local x, y = Transform.get_position("player")
    local gx, gy = Transform.get_position("goal")
    return math.sqrt((gx - x)^2 + (gy - y)^2)
end

local function current_route()
    local x, y = Transform.get_position("player")
    -- The physical outer walls permit centers slightly beyond the grid extent.
    -- Clamp only lookup coordinates; rewards and alignment use the real body.
    local lookup_x = math.max(-3.999, math.min(3.999, x))
    local lookup_y = math.max(-3.999, math.min(3.999, y))
    local column, row = Task.grid:world_to_cell(lookup_x, lookup_y)
    assert(column and row, "Player position does not resolve to the navigation grid")
    if Task.route_column ~= column or Task.route_row ~= row then
        local goal = Task.path[#Task.path]
        local route, diagnostic = Task.grid:path(column, row, goal[1], goal[2], false)
        assert(#route > 0, diagnostic)
        Task.route = route
        Task.route_column, Task.route_row = column, row
    end
    return Task.route, x, y, column, row
end

local function route_distance()
    local route, x, y = current_route()
    local point = route[2] or route[1]
    local remaining_edges = math.max(0, #route - 2)
    return math.abs(point.world_x - x) + math.abs(point.world_y - y) + remaining_edges
end

local function expert_action()
    if Task.success then
        return 0
    end
    local route, x, y, column, row = current_route()
    local point = route[2] or route[1]
    local center_x, center_y = Task.grid:cell_to_world(column, row)
    if #route == 1 then
        if math.abs(point.world_x - x) > math.abs(point.world_y - y) then
            return point.world_x > x and 1 or 3
        end
        return point.world_y > y and 2 or 4
    end
    -- Align the perpendicular coordinate before a cardinal move. Six fixed
    -- ticks move .3 units, so .16 tolerance prevents center oscillation while
    -- leaving clearance between the player's shape and neighboring walls.
    if point[1] ~= column then
        if math.abs(center_y - y) > 0.16 then
            return center_y > y and 2 or 4
        end
        return point.world_x > x and 1 or 3
    end
    if math.abs(center_x - x) > 0.16 then
        return center_x > x and 1 or 3
    end
    return point.world_y > y and 2 or 4
end

function Task.reset(seed, options)
    Task.ticks = 0
    Task.reward = 0
    Task.success = false
    Task.map_pool = Task.context.map_pool or "train"
    Task.layout, Task.grid, Task.path, Task.layout_fallback, Task.pair_mode =
        Layouts.select(Task.map_pool, seed, Task.context.detour_curriculum)
    Layouts.apply(Task.layout)
    Task.route_column, Task.route_row, Task.route = nil, nil, nil
    local start, goal = Task.path[1], Task.path[#Task.path]
    assert(Transform.set_position("player", start.world_x, start.world_y))
    assert(Transform.set_position("goal", goal.world_x, goal.world_y))
    assert(Rigidbody.set_velocity("player", 0, 0))
    Task.feedback = Feedback.new(Learning.feedback)
    Task.requested_action = 0
end

function Task.action_masks()
    local parent = Entity.parent("player")
    assert(parent == nil or parent == "", "Navigation masks require the authored unparented player")
    local size = assert(Entity.get_config("player", "BoxCollider2D", "size"), "Missing player box size")
    local scale_x, scale_y = Transform.get_scale("player")
    local x, y = Transform.get_position("player")
    -- Exact native overlap plus a small Box2D skin/contact inset permits
    -- parallel escape while already touching a wall. Rotation is locked here.
    assert(math.abs(Transform.get_rotation("player")) < 0.0001, "Navigation player must remain axis aligned")
    local contact_margin = 0.015
    local width = math.abs(size[1] * scale_x) - contact_margin * 2
    local height = math.abs(size[2] * scale_y) - contact_margin * 2
    assert(width > 0 and height > 0, "Player collider is smaller than the contact margin")
    local duration = Learning.environment.ticks_per_action * (Task.fixed_dt or 1 / 60)
    local mask = {true}
    for index = 2, #directions do
        local direction = directions[index]
        -- Axis-aligned walls plus player are wider than a .3-unit decision
        -- step, so an endpoint overlap cannot skip through a wall here.
        mask[index] = not Physics.overlap_box(x + direction[1] * duration,
            y + direction[2] * duration, width, height, "player", 0)
    end
    return mask
end

function Task.action(action)
    local direction = assert(directions[action + 1], "invalid navigation action")
    Task.requested_action = action
    assert(Rigidbody.set_velocity("player", direction[1], direction[2]))
end

function Task.finalize_feedback()
    if not Task.feedback or not Task.feedback.pending then
        return
    end
    local x, y = Transform.get_position("player")
    local reached_goal = distance() < 0.6
    Task.reward = Task.feedback:finalize(x, y, route_distance(), reached_goal)
    Task.success = Task.success or reached_goal
end

function Task.tick(dt)
    Task.fixed_dt = dt
    -- Fixed callbacks precede Box2D. Settle the prior completed physics step,
    -- then capture the next intent; observe() settles the last step in a batch.
    Task.finalize_feedback()
    Task.ticks = Task.ticks + 1
    if Task.success then
        Task.feedback:clear_tick()
        Task.reward = 0
        return
    end
    local x, y = Transform.get_position("player")
    local direction = directions[Task.requested_action + 1]
    Task.feedback:begin_tick(x, y, route_distance(), direction[1], direction[2], dt)
end

local function failure_reason()
    if Task.success or Task.ticks < Learning.environment.max_steps * Learning.environment.ticks_per_action then
        return nil
    end
    local feedback = Task.feedback.values
    if feedback.tick_blocked < 0 then
        return "timeout_blocked"
    end
    if feedback.no_progress_ticks >= Learning.feedback.stalled_after_ticks then
        return "timeout_stalled"
    end
    return "timeout"
end

function Task.observe()
    Task.finalize_feedback()
    local vx, vy = Rigidbody.get_velocity("player")
    return {
        observation = {proprio = {vx / 3, vy / 3}},
        reward = Task.reward,
        terminated = Task.success,
        info = {
            success = Task.success, distance = distance(), ticks = Task.ticks,
            feedback = Task.feedback:snapshot(), failure_reason = failure_reason(),
            action_mask = Task.action_masks(),
            layout_id = Task.layout.id, layout_seed = Task.layout.seed, map_pool = Task.map_pool,
            path_length = #Task.path - 1, layout_fallback = Task.layout_fallback, pair_mode = Task.pair_mode,
            expert_action = Task.context.training and Task.context.supervision ~= false and expert_action() or nil
        }
    }
end

return Task
