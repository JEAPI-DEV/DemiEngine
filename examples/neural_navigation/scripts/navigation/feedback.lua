-- Reward bookkeeping owns one pending native fixed tick. Observing twice must
-- not charge time/collision penalties twice or repeat the goal bonus.
local Feedback = {}
Feedback.__index = Feedback
local components = {"progress", "time", "blocked", "stalled", "goal"}

function Feedback.new(weights)
    local self = setmetatable({weights = weights, values = {
        finalized_ticks = 0, blocked_ticks = 0, stalled_ticks = 0,
        away_ticks = 0, no_progress_ticks = 0, goals = 0,
        tick_reward = 0, episode_reward = 0
    }}, Feedback)
    for _, name in ipairs(components) do
        self.values["tick_" .. name] = 0
        self.values["episode_" .. name] = 0
    end
    return self
end

function Feedback:clear_tick()
    self.values.tick_reward = 0
    for _, name in ipairs(components) do
        self.values["tick_" .. name] = 0
    end
end

function Feedback:begin_tick(x, y, potential, vx, vy, dt)
    assert(not self.pending, "Finalize the previous physics tick first")
    assert(dt > 0, "Feedback requires the actual fixed timestep")
    if self.best_potential == nil then
        self.best_potential = potential
    end
    self.pending = {x = x, y = y, potential = potential, vx = vx, vy = vy, dt = dt}
end

function Feedback:finalize(x, y, potential, reached_goal)
    if not self.pending then
        return self.values.tick_reward
    end
    local before = self.pending
    self.pending = nil
    self:clear_tick()
    local values, weights = self.values, self.weights
    local actual_progress = before.potential - potential
    local improvement = self.best_potential - potential
    local new_best = improvement > weights.progress_epsilon
    local progress = 0
    if new_best then
        progress = improvement
        self.best_potential = potential
    end
    local speed = math.sqrt(before.vx^2 + before.vy^2)
    local projected = speed > 0 and ((x - before.x) * before.vx + (y - before.y) * before.vy) / speed or 0
    local blocked = speed > 0 and projected < speed * before.dt * weights.blocked_motion_fraction
    -- Revisited ground is not new progress. Moving away or oscillating must
    -- not reset the stall clock or repeatedly earn the same approach reward.
    if not new_best then
        values.no_progress_ticks = values.no_progress_ticks + 1
    else
        values.no_progress_ticks = 0
    end
    if actual_progress < -weights.progress_epsilon then
        values.away_ticks = values.away_ticks + 1
    end
    local stalled = not new_best and values.no_progress_ticks >= weights.stalled_after_ticks
    values.tick_progress = progress * weights.progress
    values.tick_time = weights.time
    values.tick_blocked = blocked and weights.blocked or 0
    values.tick_stalled = stalled and weights.stalled or 0
    if reached_goal and values.goals == 0 then
        values.tick_goal = weights.goal
        values.goals = 1
    end
    values.blocked_ticks = values.blocked_ticks + (blocked and 1 or 0)
    values.stalled_ticks = values.stalled_ticks + (stalled and 1 or 0)
    values.finalized_ticks = values.finalized_ticks + 1
    for _, name in ipairs(components) do
        local component = values["tick_" .. name]
        values.tick_reward = values.tick_reward + component
        values["episode_" .. name] = values["episode_" .. name] + component
    end
    values.episode_reward = values.episode_reward + values.tick_reward
    return values.tick_reward
end

function Feedback:snapshot()
    local snapshot = {}
    for name, value in pairs(self.values) do
        snapshot[name] = value
    end
    return snapshot
end

return Feedback
