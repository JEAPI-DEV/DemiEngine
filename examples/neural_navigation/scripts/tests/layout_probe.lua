-- Numerical native probe: no camera, policy or replacement navigation algorithm.
local Layouts = require("navigation.layouts")
local Task = require("learning")
local Probe = {}

function Probe.configure(context)
    Task.configure({training = true})
end

function Probe.describe()
    return {
        observation_space = {type = "Box", shape = {1}, dtype = "float32", low = 0, high = 1},
        action_space = {type = "Discrete", n = 1}
    }
end

function Probe.reset(seed, options)
    if options.regressions then
        for _, case in ipairs(require("tests.detour_cases")) do
            case.func()
        end
    end
    local stats = {episodes = 0, detour_pairs = 0, selected_detour = 0, detour_unavailable = 0,
        total_edges = 0, total_manhattan = 0, edge_histogram = {}, excess_histogram = {}}
    for episode_seed = options.first_seed or seed, options.last_seed or seed do
        local _, _, path, fallback, pair_mode = Layouts.select(options.pool or "train", episode_seed, options.detour_curriculum)
        assert(not fallback, "Unexpected ordinary endpoint fallback")
        local first, last = path[1], path[#path]
        local manhattan = math.abs(first[1] - last[1]) + math.abs(first[2] - last[2])
        local edges = #path - 1
        local excess = edges - manhattan
        stats.episodes = stats.episodes + 1
        stats.total_edges = stats.total_edges + edges
        stats.total_manhattan = stats.total_manhattan + manhattan
        stats.detour_pairs = stats.detour_pairs + (manhattan <= 4 and excess >= 4 and 1 or 0)
        stats.selected_detour = stats.selected_detour + (pair_mode == "detour" and 1 or 0)
        stats.detour_unavailable = stats.detour_unavailable + (pair_mode == "detour_unavailable" and 1 or 0)
        local edge_key, excess_key = tostring(edges), tostring(excess)
        stats.edge_histogram[edge_key] = (stats.edge_histogram[edge_key] or 0) + 1
        stats.excess_histogram[excess_key] = (stats.excess_histogram[excess_key] or 0) + 1
    end
    Probe.stats = stats
end

function Probe.action(action)
end

function Probe.observe()
    return {observation = {0}, reward = 0, terminated = false, info = Probe.stats}
end

return Probe
