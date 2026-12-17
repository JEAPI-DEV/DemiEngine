local Test = require("demi.test")
local Runtime = require("runtime")

local function verify_rows()
    Test.expect(Runtime.provider ~= "cuda" or Runtime.state_device == "cuda",
        "CUDA recurrent state was implicitly copied to CPU")
    Test.expect(Runtime.completed == 64, "Not all 64 NPCs produced an answer")
    Test.expect(Runtime.correct == 64, "Only " .. Runtime.correct .. "/64 NPCs recalled their own cue")
    for index = 1, 64 do
        local row = Runtime.row(index)
        Test.expect(row.id == string.format("memory_npc_%02d", index), "NPC batch row identity changed")
        Test.expect(row.done and row.correct and row.action == row.cue,
            "Incorrect or missing recalled answer for " .. row.id)
    end
end

return {tests = {
    {
        name = "One shared model recalls 64 independent NPC cues after blank observations",
        func = function()
            Test.expect_scene("scene://neural_memory/main")
            Test.wait_until(function() return Runtime.ready and Runtime.finished end, 30)
            verify_rows()
        end,
    },
    {
        name = "Resetting 16 recurrent rows preserves the other 48 NPC memories",
        func = function()
            Runtime.begin_probe(true)
            Test.wait_until(function() return Runtime.finished end, 30)
            Test.expect(Runtime.subset_resets == 16, "The partial episode reset did not run")
            verify_rows()
        end,
    },
    {
        name = "Repeated shared NPC batches remain responsive",
        func = function()
            for round = 1, 20 do
                Runtime.begin_probe(false)
                Test.wait_until(function() return Runtime.finished end, 30)
                verify_rows()
            end
            print("Completed 20 repeated 64-NPC memory groups without blocking the update loop")
        end,
    },
}}
