local Layouts = require("navigation.layouts")
local Random = require("demi.math.random")

local function same_path(left, right)
    assert(#left == #right, "Endpoint curriculum changed an ordinary route length")
    for index, point in ipairs(left) do
        assert(point[1] == right[index][1] and point[2] == right[index][2],
            "Endpoint curriculum changed an ordinary route")
    end
end

return {
    {
        name = "Detour curriculum preserves evaluation geometry, endpoints and RNG state",
        func = function()
            local state = Random.state()
            for _, pool in ipairs({"validation", "test"}) do
                for seed = 8203, 8330 do
                    local original, _, path, fallback = Layouts.select(pool, seed)
                    local repeated, _, curriculum_path, curriculum_fallback, mode = Layouts.select(pool, seed, true)
                    assert(original.id == repeated.id and fallback == curriculum_fallback,
                        "Training curriculum changed evaluation geometry or fallback behavior")
                    assert(mode == "ordinary", "Training curriculum entered an evaluation pool")
                    same_path(path, curriculum_path)
                end
            end
            assert(Random.state() == state, "Endpoint selection mutated the game RNG")
        end,
    },
    {
        name = "Training detour pairs are deterministic, local, reachable and use the original geometry",
        func = function()
            local detours, unavailable, ordinary = 0, 0, 0
            for seed = 8203, 8458 do
                local original, _, original_path = Layouts.select("train", seed)
                local layout, grid, path, fallback, mode = Layouts.select("train", seed, true)
                assert(layout.id == original.id, "Curriculum replaced the seed's original geometry")
                assert(not fallback, "Curriculum required a fallback route")
                local repeated, _, repeated_path, _, repeated_mode = Layouts.select("train", seed, true)
                assert(repeated.id == layout.id and repeated_mode == mode, "Curriculum is nondeterministic")
                same_path(path, repeated_path)
                if mode == "detour" then
                    detours = detours + 1
                    local first, last = path[1], path[#path]
                    local manhattan = math.abs(first[1] - last[1]) + math.abs(first[2] - last[2])
                    assert(manhattan <= 4 and #path - 1 >= manhattan + 4,
                        "Detour pair does not require a substantial local obstacle detour")
                    local checked = grid:path(first[1], first[2], last[1], last[2], false)
                    assert(#checked == #path, "Detour route is not a native shortest path")
                    for _, point in ipairs(path) do
                        assert(not grid:blocked(point[1], point[2]), "Detour path crosses an obstacle")
                    end
                else
                    assert(mode == "ordinary" or mode == "detour_unavailable", "Unknown endpoint pair mode")
                    ordinary = ordinary + (mode == "ordinary" and 1 or 0)
                    unavailable = unavailable + (mode == "detour_unavailable" and 1 or 0)
                    same_path(original_path, path)
                end
            end
            assert(ordinary == 128 and detours + unavailable == 128,
                "Half of resets must request detours, flipping each geometry on the next pool traversal")
            assert(detours > 60 and unavailable > 0, "Curriculum lost broad detour coverage or missing-pair diagnostics")
        end,
    },
}
