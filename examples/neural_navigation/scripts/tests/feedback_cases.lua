local Feedback = require("navigation.feedback")
local weights = {
    progress = 2, time = -0.002, blocked = -0.01, stalled = -0.01, goal = 10,
    blocked_motion_fraction = 0.15, stalled_after_ticks = 30, progress_epsilon = 0.0001
}

local function near(actual, expected, description)
    assert(math.abs(actual - expected) < 0.0000001, description)
end

local function tick(feedback, before_potential, after_potential, reached_goal)
    local velocity = after_potential <= before_potential and 3 or -3
    feedback:begin_tick(0, 0, before_potential, velocity, 0, 1 / 60)
    return feedback:finalize(velocity / 60, 0, after_potential, reached_goal or false)
end


return {
    {
        name = "Repeated forward/back movement cannot renew progress credit or avoid stalling",
        func = function()
            local cycling = Feedback.new(weights)
            for index = 1, 120 do
                if index % 2 == 1 then
                    tick(cycling, 5, 4.95)
                else
                    tick(cycling, 4.95, 5)
                end
            end
            local cycle = cycling:snapshot()
            near(cycle.episode_progress, 0.1, "Returning over the same ground repeated progress credit")
            assert(cycle.away_ticks == 60, "Away-motion diagnostics lost actual signed movement")
            assert(cycle.no_progress_ticks == 119, "Oscillation reset the no-progress clock")
            assert(cycle.stalled_ticks == 90, "Oscillation avoided the stall penalty")
            assert(cycle.episode_reward < 0, "Repeated movement cycle earned a positive total return")
            local repeated = cycling:finalize(0, 0, 4.95, false)
            near(repeated, cycle.tick_reward, "Repeated finalization changed the reward")
            for key, value in pairs(cycle) do
                assert(cycling:snapshot()[key] == value, "Repeated finalization changed accounting: " .. key)
            end

            -- Advancing beyond the prior best clears the stall clock and earns exactly the
            -- novel distance. Retreating and approaching that same best earn nothing extra.
            tick(cycling, 5, 4.9)
            local advancing = cycling:snapshot()
            assert(advancing.no_progress_ticks == 0 and advancing.tick_stalled == 0,
                "Genuine novel progress failed to clear the stall clock")
            near(advancing.tick_progress, 0.1, "Novel progress was not rewarded exactly once")
            tick(cycling, 4.9, 5)
            tick(cycling, 5, 4.9)
            near(cycling:snapshot().episode_progress, 0.2, "Reapproaching the best earned another reward")
            assert(cycling:snapshot().no_progress_ticks == 2, "Retreat/reapproach reset stalled progress")
        end,
    },
    {
        name = "Moving away cannot reset the stall clock",
        func = function()
            local retreating = Feedback.new(weights)
            for index = 1, 40 do
                tick(retreating, 5 + (index - 1) * 0.05, 5 + index * 0.05)
            end
            assert(retreating:snapshot().no_progress_ticks == 40, "Sustained retreat reset stalled progress")
            assert(retreating:snapshot().stalled_ticks == 11, "Sustained retreat avoided stall penalties")
            near(retreating:snapshot().episode_progress, 0, "Moving away earned progress")
        end,
    },
    {
        name = "Subthreshold jitter cannot reset stalled progress",
        func = function()
            local tiny = Feedback.new(weights)
            for index = 1, 40 do
                tick(tiny, 5, 5 - weights.progress_epsilon / 2)
            end
            assert(tiny:snapshot().no_progress_ticks == 40, "Subthreshold jitter reset stalled progress")
            near(tiny:snapshot().episode_progress, 0, "Subthreshold revisits earned progress")
            local accumulating = Feedback.new(weights)
            for index = 1, 3 do
                local before = 5 - (index - 1) * weights.progress_epsilon * 0.4
                local after = 5 - index * weights.progress_epsilon * 0.4
                tick(accumulating, before, after)
            end
            assert(accumulating:snapshot().no_progress_ticks == 0,
                "Cumulative genuine progress failed to cross the epsilon threshold")
            near(accumulating:snapshot().episode_progress, weights.progress_epsilon * 1.2 * weights.progress,
                "Accumulated new progress was not credited exactly once")
        end,
    },
    {
        name = "Goal feedback remains once-only and observations remain idempotent",
        func = function()
            local goal = Feedback.new(weights)
            tick(goal, 0.2, 0, true)
            tick(goal, 0, 0, true)
            assert(goal:snapshot().goals == 1, "Goal count repeated")
            near(goal:snapshot().episode_goal, 10, "Goal bonus repeated")
            local before = goal:snapshot()
            local reward = goal:finalize(0, 0, 0, true)
            near(reward, before.tick_reward, "Repeated goal observation changed reward")
            assert(goal:snapshot().finalized_ticks == 2, "Repeated observation finalized another tick")
        end,
    },
}
