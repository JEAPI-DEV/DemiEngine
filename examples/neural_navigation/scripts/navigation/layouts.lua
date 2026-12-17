local Navigation = require("demi.navigation")
local Random = require("demi.math.random")
local Entity = require("demi.entity")
local Transform = require("demi.transform2d")
local Layouts = {width = 8, height = 8, wall_slots = 10, pool_sizes = {train = 128, validation = 32, test = 32}}
local pools

local function with_seed(seed, callback)
    local previous = Random.state()
    Random.seed(seed)
    local results = table.pack(pcall(callback))
    assert(Random.restore(previous), "Could not restore the game RNG state")
    if not results[1] then
        error(results[2], 0)
    end
    return table.unpack(results, 2, results.n)
end

local function candidate(seed)
    return with_seed(seed, function()
        local count = Random.integer(4, 10)
        local occupied = {}
        local cells = {}
        while #cells < count do
            local x, y = Random.integer(1, 6), Random.integer(1, 6)
            local index = y * Layouts.width + x
            if not occupied[index] then
                occupied[index] = true
                cells[#cells + 1] = {x = x, y = y, index = index}
            end
        end
        table.sort(cells, function(left, right) return left.index < right.index end)
        local indices = {}
        for index, cell in ipairs(cells) do
            indices[index] = tostring(cell.index)
        end
        -- Canonical occupied-cell identity is collision-free for this fixed grid,
        -- unlike merely labeling different reset seeds as unseen geometry.
        return {seed = seed, cells = cells, id = "grid8:" .. table.concat(indices, ".")}
    end)
end

local function ensure_pools()
    if pools then
        return
    end
    pools = {train = {}, validation = {}, test = {}}
    local seen = {}
    local seed = 71001
    for _, name in ipairs({"train", "validation", "test"}) do
        while #pools[name] < Layouts.pool_sizes[name] do
            local layout = candidate(seed)
            seed = seed + 1
            if not seen[layout.id] then
                seen[layout.id] = true
                pools[name][#pools[name] + 1] = layout
            end
        end
    end
end

function Layouts.at(pool, index)
    ensure_pools()
    return assert(assert(pools[pool], "Unknown layout pool")[index], "Unknown layout index")
end

local function grid_for(layout)
    local grid = assert(Navigation.create_grid(Layouts.width, Layouts.height, 1, -4, -4))
    for _, cell in ipairs(layout.cells) do
        assert(grid:set_blocked(cell.x, cell.y, true))
    end
    return grid
end

local function detour_paths(layout, grid)
    if layout.detour_paths then
        return layout.detour_paths
    end
    local paths = {}
    -- At most 2016 unordered endpoint pairs on this fixed 64-cell grid.
    -- Filtering by local Manhattan distance happens before native A* work.
    for first = 0, Layouts.width * Layouts.height - 1 do
        local start_x, start_y = first % Layouts.width, math.floor(first / Layouts.width)
        if not grid:blocked(start_x, start_y) then
            for last = first + 1, Layouts.width * Layouts.height - 1 do
                local goal_x, goal_y = last % Layouts.width, math.floor(last / Layouts.width)
                local manhattan = math.abs(start_x - goal_x) + math.abs(start_y - goal_y)
                if manhattan <= 4 and not grid:blocked(goal_x, goal_y) then
                    local path = grid:path(start_x, start_y, goal_x, goal_y, false)
                    if #path - 1 >= manhattan + 4 then
                        paths[#paths + 1] = path
                    end
                end
            end
        end
    end
    layout.detour_paths = paths
    return paths
end

function Layouts.select(pool, episode_seed, detour_curriculum)
    local size = assert(Layouts.pool_sizes[pool], "Unknown layout pool")
    local layout = Layouts.at(pool, episode_seed % size + 1)
    local grid = grid_for(layout)
    local pair_mode = "ordinary"
    -- Flip the parity on every full pool traversal: a fixed layout must not
    -- permanently receive only ordinary or only curriculum endpoint pairs.
    local detour_requested = pool == "train" and detour_curriculum
        and (episode_seed + math.floor(episode_seed / size)) % 2 == 0
    if detour_requested then
        local paths = detour_paths(layout, grid)
        if #paths > 0 then
            local path = with_seed(episode_seed + 37011, function()
                local selected = paths[Random.integer(1, #paths)]
                if Random.integer(0, 1) == 0 then
                    return selected
                end
                local reversed = {}
                for index = #selected, 1, -1 do
                    reversed[#reversed + 1] = selected[index]
                end
                return reversed
            end)
            return layout, grid, path, false, "detour"
        end
        pair_mode = "detour_unavailable"
    end
    local sampled_path = with_seed(episode_seed + 17011, function()
        for attempt = 1, 64 do
            local start_x, start_y = Random.integer(0, 7), Random.integer(0, 7)
            local goal_x, goal_y = Random.integer(0, 7), Random.integer(0, 7)
            if not grid:blocked(start_x, start_y) and not grid:blocked(goal_x, goal_y) then
                local path = grid:path(start_x, start_y, goal_x, goal_y, false)
                if #path >= 5 then
                    return path
                end
            end
        end
    end)
    if sampled_path then
        return layout, grid, sampled_path, false, pair_mode
    end

    -- Geometry keeps a clear outer ring, so a bounded sampling failure still
    -- has a known reachable route. Report this fallback instead of hiding it.
    local path, diagnostic = grid:path(0, 0, 7, 7, false)
    assert(#path >= 5, diagnostic)
    return layout, grid, path, true, pair_mode
end

function Layouts.apply(layout)
    for index = 1, Layouts.wall_slots do
        local id = string.format("map_wall_%02d", index)
        local cell = layout.cells[index]
        if cell then
            assert(Transform.set_position(id, cell.x - 3.5, cell.y - 3.5))
        end
        assert(Entity.set_enabled(id, cell ~= nil))
    end
end

return Layouts
