local Test = require("demi.test")
local Camera = require("demi.camera2d")
local Policy = require("navigation.policy")
local Task = require("learning")
local Random = require("demi.math.random")
local Layouts = require("navigation.layouts")
local Transform = require("demi.transform2d")
local Navigation = require("demi.navigation")
local Feedback = require("navigation.feedback")
local Definition = require("navigation.learning")
local Physics = require("demi.physics.query2d")
local FeedbackCases = require("tests.feedback_cases")
local DetourCases = require("tests.detour_cases")
local CameraCases = require("tests.camera_cases")

local function setup_wall_screenshot()
    Task.configure({external_control = true, map_pool = "test", supervision = false})
    Task.reset(500000, {})
    local layout = {id = "grid8:11.12.14.18.25.26.44.51", seed = -1, cells = {}}
    local grid = assert(Navigation.create_grid(8, 8, 1, -4, -4))
    for _, index in ipairs({11, 12, 14, 18, 25, 26, 44, 51}) do
        local cell = {x = index % 8, y = math.floor(index / 8), index = index}
        layout.cells[#layout.cells + 1] = cell
        assert(grid:set_blocked(cell.x, cell.y, true))
    end
    Layouts.apply(layout)
    Task.layout, Task.grid = layout, grid
    Task.path = grid:path(3, 2, 2, 1, false)
    assert(#Task.path > 0, "Screenshot regression has no route")
    Task.route_column, Task.route_row, Task.route = nil, nil, nil
    Task.feedback = Feedback.new(Definition.feedback)
    Task.map_pool = "screenshot_regression"
    assert(Transform.set_position("goal", -1.5, -2.5))
    assert(Transform.set_position("player", -0.5, -1.875))
    Task.action(0)
end

local function verify_feedback(result)
    local feedback = result.info.feedback
    local tick_sum, episode_sum = 0, 0
    for _, component in ipairs({"progress", "time", "blocked", "stalled", "goal"}) do
        tick_sum = tick_sum + feedback["tick_" .. component]
        episode_sum = episode_sum + feedback["episode_" .. component]
    end
    Test.expect(math.abs(tick_sum - result.reward) < 0.000001,
        "Post-physics reward differs from its tick components")
    Test.expect(math.abs(episode_sum - feedback.episode_reward) < 0.000001,
        "Episode reward differs from its component totals")
    local repeated = Task.observe()
    Test.expect(repeated.reward == result.reward, "Repeated observation changed the reward")
    for name, value in pairs(feedback) do
        Test.expect(repeated.info.feedback[name] == value,
            "Repeated observation charged feedback twice: " .. name)
    end
end

local suite = { tests = {
    {
        name = "Procedural train, validation and test geometries are deterministic, diverse and reachable",
        func = function()
            local original_random_state = Random.state()
            local seen = {}
            local interior_starts = 0
            for _, pool in ipairs({"train", "validation", "test"}) do
                for index = 1, Layouts.pool_sizes[pool] do
                    local layout, grid, path, fallback = Layouts.select(pool, index - 1)
                    local repeated, _, repeated_path = Layouts.select(pool, index - 1)
                    Test.expect(layout.id == repeated.id and #path == #repeated_path,
                        "Layout reset is not deterministic")
                    Test.expect(not seen[layout.id], "Geometry is duplicated across layout pools")
                    seen[layout.id] = true
                    Test.expect(#layout.cells >= 4 and #layout.cells <= 10, "Unexpected blocked-cell count")
                    Test.expect(#path >= 5 and not fallback, "No sampled reachable nontrivial route")
                    for _, point in ipairs(path) do
                        Test.expect(not grid:blocked(point[1], point[2]), "A* crosses a blocked cell")
                    end
                    local start = path[1]
                    if start[1] > 0 and start[1] < 7 and start[2] > 0 and start[2] < 7 then
                        interior_starts = interior_starts + 1
                    end
                end
            end
            Test.expect(interior_starts > 30, "Episode starts do not cover the map interior")
            Test.expect(Random.state() == original_random_state,
                "Layout generation or endpoint sampling changed the game RNG state")
        end,
    },
    {
        name = "Procedural blocked cells are real Box2D obstacles",
        func = function()
            Task.configure({external_control = true, map_pool = "test", supervision = false})
            Task.reset(500000, {})
            local goal = Task.path[#Task.path]
            local contact
            for _, blocked in ipairs(Task.layout.cells) do
                for _, direction in ipairs({{1, 0, 3}, {-1, 0, 1}, {0, 1, 4}, {0, -1, 2}}) do
                    local column, row = blocked.x + direction[1], blocked.y + direction[2]
                    if not Task.grid:blocked(column, row) then
                        local path = Task.grid:path(column, row, goal[1], goal[2], false)
                        if #path >= 4 then
                            contact = {column = column, row = row, direction = direction}
                            break
                        end
                    end
                end
                if contact then
                    break
                end
            end
            Test.expect(contact ~= nil, "No reachable wall-adjacent collision probe cell")
            local x, y = Task.grid:cell_to_world(contact.column, contact.row)
            Test.expect(Transform.set_position("player", x, y), "Could not place collision probe")
            Task.action(contact.direction[3])
            Test.wait(0.8)
            Task.action(0)
            local feedback_result = Task.observe()
            verify_feedback(feedback_result)
            Test.expect(feedback_result.reward < 0, "Blocked motion did not receive negative feedback")
            Test.expect(feedback_result.info.feedback.episode_blocked < 0
                and feedback_result.info.feedback.blocked_ticks > 0,
                "Wall contact did not produce blocked-intent diagnostics")
            local final_x, final_y = Transform.get_position("player")
            local toward = (x - final_x) * contact.direction[1] + (y - final_y) * contact.direction[2]
            Test.expect(toward > 0.05 and toward < 0.4,
                "Player failed to contact the wall or passed through it: " .. toward)
            Task.reset(500000, {})
            Task.configure({})
        end,
    },
    {
        name = "Post-physics goal reward is counted once and observations are idempotent",
        func = function()
            Task.configure({external_control = true, map_pool = "test", supervision = false})
            Task.reset(500000, {})
            local goal_x, goal_y = Transform.get_position("goal")
            Test.expect(Transform.set_position("player", goal_x, goal_y), "Could not set up goal reward probe")
            Test.wait(0.1)
            local first = Task.observe()
            verify_feedback(first)
            Test.expect(first.terminated and first.info.feedback.goals == 1,
                "Post-physics goal was not detected")
            Test.expect(first.info.feedback.episode_goal == 10, "Goal bonus was missing or repeated")
            Test.wait(0.1)
            local later = Task.observe()
            verify_feedback(later)
            Test.expect(later.info.feedback.episode_goal == first.info.feedback.episode_goal,
                "Remaining at the goal earned another success bonus")
            Task.reset(500000, {})
            Task.configure({})
        end,
    },
    {
        name = "Local collision masks reject the screenshot wall and permit escape",
        func = function()
            setup_wall_screenshot()
            Test.expect(Physics.overlap_box(-0.5, -1.86, 0.45, 0.45, "player"),
                "Default box query lost resting-separation tolerance")
            Test.expect(not Physics.overlap_box(-0.5, -1.86, 0.45, 0.45, "player", 0),
                "Exact box query included a separated wall")
            Test.expect(#Physics.overlap_box_all(-0.5, -1.86, 0.45, 0.45, nil, "player") > 0,
                "Default bulk query lost resting-separation tolerance")
            Test.expect(#Physics.overlap_box_all(-0.5, -1.86, 0.45, 0.45, nil, "player", 0) == 0,
                "Exact bulk query included a separated wall")
            for _, tolerance in ipairs({-1, math.huge, 0 / 0}) do
                local single_ok = pcall(Physics.overlap_box, 0, 0, 1, 1, "player", tolerance)
                local bulk_ok = pcall(Physics.overlap_box_all, 0, 0, 1, 1, nil, "player", tolerance)
                Test.expect(not single_ok and not bulk_ok, "Box query accepted an invalid tolerance")
            end
            local mask = Task.action_masks()
            Test.expect(#mask == 5 and mask[1], "Stop must remain a valid action")
            for _, allowed in ipairs(mask) do
                Test.expect(type(allowed) == "boolean", "Collision masks must contain booleans")
            end
            Test.expect(not mask[5], "Down into the screenshot wall was not masked")
            Test.expect(mask[3] and mask[4], "Up/left escape motion was masked at wall contact")
            local observed = Task.observe().info.action_mask
            for index = 1, 5 do
                Test.expect(observed[index] == mask[index], "Observation and runtime masks disagree")
            end
            Task.action(4)
            Test.wait(0.2)
            local contact_mask = Task.action_masks()
            Test.expect(not contact_mask[5] and contact_mask[3] and contact_mask[4],
                "Solver contact suppressed an available escape direction")
            Task.action(0)
            Task.reset(500000, {})
            Task.configure({})
        end,
    },
    {
        name = "Learned masked policy resolves the exact reported wall layout",
        func = function()
            setup_wall_screenshot()
            local traced_events = {}
            local policy = Policy.new({trace = function(event)
                if #traced_events >= 120 then
                    return
                end
                local mask = {}
                for index, allowed in ipairs(event.mask) do
                    mask[index] = allowed and "1" or "0"
                end
                local input_velocity = event.input_velocity or {0, 0}
                traced_events[#traced_events + 1] = string.format("NAV_TRACE,%s,%d,%d,%d,%d,%.5f,%.5f,%.3f,%.3f,%s,%.3f,%.3f",
                    event.stage, event.tick, event.request_tick or -1, event.image_tick or -1,
                    event.action or -1, event.position[1], event.position[2],
                    event.velocity[1], event.velocity[2], table.concat(mask),
                    input_velocity[1], input_velocity[2])
            end})
            for attempt = 1, 1600 do
                if Task.success then
                    break
                end
                local action = policy:update(Task.ticks)
                if action ~= nil then
                    Test.expect(Task.action_masks()[action + 1], "Applied an action blocked by the current scene")
                    Task.action(action)
                end
                Test.wait(0.01)
            end
            Task.action(0)
            policy:close()
            if not Task.success then
                for _, line in ipairs(traced_events) do
                    print(line)
                end
            end
            Test.expect(policy.has_action_mask, "The screenshot regression requires a trained masked model")
            Test.expect(Task.success, "Learned masked policy did not resolve the reported wall layout")
            Task.reset(500000, {})
            Task.configure({})
        end,
    },
    {
        name = "Real camera produces owned RGB observations",
        func = function()
            Test.expect_scene("scene://neural_navigation/main")
            local request, message = Camera.capture("camera", 64, 64)
            Test.expect(request ~= nil, message or "Capture rejected")
            for attempt = 1, 100 do
                if request:done() then
                    break
                end
                Test.wait(0.05)
            end
            Test.expect(request:done(), "Capture timed out")
            local image, message = request:result()
            Test.expect(image ~= nil, message or "No camera image")
            Test.expect(#image:bytes() == 64 * 64 * 3, "RGB byte count differs")
            Test.expect(image:width() == 64 and image:height() == 64, "Wrong image dimensions")
        end,
    },
    {
        name = "Exported policy repeatedly consumes native camera frames",
        func = function()
            -- Run demi learn export --project examples/neural_navigation --install first.
            local policy = Policy.new()
            local decisions = 0
            for attempt = 1, 200 do
                local action = policy:update(attempt * 6)
                if action ~= nil then
                    Test.expect(action >= 0 and action <= 4 and action % 1 == 0,
                        "Policy returned an invalid navigation action")
                    decisions = decisions + 1
                end
                if decisions == 3 then
                    break
                end
                Test.wait(0.05)
            end
            policy:close()
            Test.expect(decisions == 3, "Policy did not produce three actions")
        end,
    },
    {
        name = "Learned policy reaches goals without teacher labels in live play",
        func = function()
            local successes = 0
            Task.configure({external_control = true, map_pool = "test", supervision = false})
            for seed = 500000, 500004 do
                Random.seed(seed)
                Task.reset(seed, {})
                Test.expect(Task.observe().info.expert_action == nil,
                    "Live policy must not receive demonstration labels")
                local policy = Policy.new()
                for attempt = 1, 1600 do
                    if Task.success then
                        successes = successes + 1
                        break
                    end
                    local action = policy:update(Task.ticks)
                    if action ~= nil then
                        Task.action(action)
                    end
                    Test.wait(0.01)
                end
                Task.action(0)
                policy:close()
            end
            Task.configure({})
            print("Live learned navigation goals: " .. successes .. "/5")
            Test.expect(successes >= 4, "Learned live navigation completed only " .. successes .. "/5 goals")
        end,
    },
} }

for _, cases in ipairs({FeedbackCases, DetourCases, CameraCases}) do
    for _, test in ipairs(cases) do
        suite.tests[#suite.tests + 1] = test
    end
end

return suite
