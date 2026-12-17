local Assets = require("demi.assets")
local Neural = require("demi.neural")
local Test = require("demi.test")
local Definition = require("world.learning")
local Task = require("learning")

local function tensor(values)
    local bytes = {}
    for index, value in ipairs(values) do
        bytes[index] = string.pack("f", value)
    end
    return assert(Neural.tensor("float32", {1, #values}, table.concat(bytes)))
end

local function zeros(count)
    local values = {}
    for index = 1, count do
        values[index] = 0
    end
    return tensor(values)
end

local function complete(request)
    for attempt = 1, 200 do
        if request:done() then
            break
        end
        Test.wait(0.01)
    end
    Test.expect(request:done(), "World-model inference timed out")
    return assert(request:result())
end

local function load(asset)
    local request = assert(Assets.load(asset))
    for attempt = 1, 200 do
        local progress = Assets.progress(request)
        Test.expect(progress.stage ~= "failed", progress.error or "Model loading failed")
        if Assets.is_ready(request) then
            return assert(Neural.model(asset))
        end
        Test.wait(0.01)
    end
    error("World-model loading timed out")
end

return {tests = {{
    name = "Observe and imagine chain caller-owned recurrent state in native inference",
    func = function()
        local observe = load(Definition.export.observe_asset_id)
        local imagine = load(Definition.export.imagine_asset_id)
        local rssm = Definition.world_model.rssm
        local inputs = {
            state = zeros(rssm.state_dim), belief = zeros(rssm.hidden_dim),
            noise = zeros(rssm.state_dim), action = tensor({0, 0, 0, 0, 0}),
            is_first = assert(Neural.tensor("bool", {1, 1}, string.char(1))),
            observation_state = tensor(Task.observe().observation.state)
        }
        local execution = observe:execution_info()
        print("World-model inference provider: " .. execution.actual_provider)
        local observed = complete(assert(Neural.submit(observe, inputs)))
        if execution.actual_provider == "cuda" and execution.resident_tensors then
            Test.expect(observed.next_state:device() == "cuda", "Posterior state must remain on CUDA")
            Test.expect(observed.next_belief:device() == "cuda", "Recurrent belief must remain on CUDA")
        end
        local imagined = complete(assert(Neural.submit(imagine, {
            state = observed.next_state, belief = observed.next_belief,
            noise = inputs.noise, action = tensor({0, 1, 0, 0, 0})
        })))
        local prediction = assert(imagined.prediction:readback()):bytes()
        Test.expect(#prediction == 16, "Prediction must contain four float32 state values")
        for index = 0, 3 do
            local value = string.unpack("f", prediction, index * 4 + 1)
            Test.expect(value == value and math.abs(value) < math.huge, "Non-finite prediction")
        end
        local continuation = string.unpack("f", assert(imagined.continuation:readback()):bytes())
        Test.expect(continuation >= 0 and continuation <= 1, "Invalid continuation probability")
        -- Imagined plans must never advance the actual observed posterior.
        -- Correct the retained real state after applying the real action.
        Task.action(1)
        Test.wait(0.1)
        inputs.state = observed.next_state
        inputs.belief = observed.next_belief
        inputs.action = tensor({0, 1, 0, 0, 0})
        inputs.observation_state = tensor(Task.observe().observation.state)
        inputs.is_first = assert(Neural.tensor("bool", {1, 1}, string.char(0)))
        local corrected = complete(assert(Neural.submit(observe, inputs)))
        Test.expect(corrected.next_state ~= nil and corrected.next_belief ~= nil,
            "Observe must return independently owned recurrent state")
        if execution.actual_provider == "cuda" and execution.resident_tensors then
            Test.expect(corrected.next_state:device() == "cuda", "Corrected state must remain on CUDA")
        end
        Task.action(0)
        Assets.unload(Definition.export.observe_asset_id)
        Assets.unload(Definition.export.imagine_asset_id)
    end
}}}
