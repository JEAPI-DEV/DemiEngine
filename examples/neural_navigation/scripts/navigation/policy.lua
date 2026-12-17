local Assets = require("demi.assets")
local Camera = require("demi.camera2d")
local Neural = require("demi.neural")
local Rigidbody = require("demi.physics.rigidbody2d")
local Definition = require("navigation.learning")
local Task = require("learning")
local Transform = require("demi.transform2d")
local Policy = {}
Policy.__index = Policy

local function checked(value, error_message)
    assert(value, error_message)
    return value
end

function Policy.new(options)
    local self = setmetatable({}, Policy)
    self.trace = options and options.trace
    self.next_capture_tick = 0
    self.decision_ticks = Definition.environment.ticks_per_action
    self.asset_id = Definition.export.asset_id
    self.load = checked(Assets.load(self.asset_id))
    return self
end

local function image_tensor(image)
    -- Conversion/normalization belongs to the ONNX graph and selected provider.
    return checked(Neural.tensor("uint8", {1, image:height(), image:width(), 3}, image:bytes()))
end

function Policy:trace_event(stage, tick, action)
    if not self.trace then
        return
    end
    self.trace({
        stage = stage, tick = tick, action = action, image_tick = self.image_tick,
        request_tick = self.request_tick, position = {Transform.get_position("player")},
        velocity = {Rigidbody.get_velocity("player")}, mask = Task.action_masks(),
        input_velocity = self.input_velocity, input_mask = self.input_mask
    })
end

function Policy:update(tick)
    assert(not self.closed, "Navigation policy is closed")
    if not self.model then
        local progress = Assets.progress(self.load)
        assert(progress.stage ~= "failed", progress.error)
        if not Assets.is_ready(self.load) then
            return nil
        end
        self.model = checked(Neural.model(self.asset_id))
        local signature = self.model:signature()
        for _, input in ipairs(signature.inputs) do
            if input.name == "action_mask" then
                checked(input.dtype == "bool" and #input.shape == 2
                    and (input.shape[1] == 1 or input.shape[1] == -1) and input.shape[2] == 5,
                    "Navigation mask input must be bool [batch, 5]")
                self.has_action_mask = true
            end
            if input.name == "rgb" then
                checked(input.dtype == "uint8" and #input.shape == 4
                    and (input.shape[1] == 1 or input.shape[1] == -1) and input.shape[4] == 3,
                    "Navigation policy requires batched RGB8 input")
                self.image_height, self.image_width = input.shape[2], input.shape[3]
            end
        end
        for _, output in ipairs(signature.outputs) do
            if output.name == "logits" then
                checked(output.dtype == "float32" and #output.shape == 2
                    and (output.shape[1] == 1 or output.shape[1] == -1) and output.shape[2] == 5,
                    "Navigation policy requires five batched float32 action scores")
                self.action_count = output.shape[2]
            end
        end
        checked(self.image_width and self.image_height and self.action_count
            and self.image_width > 0 and self.image_height > 0 and self.action_count > 0,
            "Navigation policy needs concrete image dimensions and action count")
        checked(self.has_action_mask,
            "Navigation requires a masked policy with bool action_mask [batch, 5]; export/install the current model")
        local execution = self.model:execution_info()
        print("Navigation inference provider: " .. execution.actual_provider)
        if execution.cpu_fallback then
            print("Navigation CPU fallback: " .. execution.fallback_reason)
        end
    end
    if self.inference then
        if not self.inference:done() then
            return nil
        end
        local outputs = checked(self.inference:result())
        self.inference = nil
        local tensor = checked(outputs.logits:readback())
        local bytes = tensor:bytes()
        local current_mask = Task.action_masks()
        local best_action, best_value = 0, -math.huge
        for action = 0, self.action_count - 1 do
            local value = string.unpack("f", bytes, action * 4 + 1)
            if current_mask[action + 1] and value > best_value then
                best_action, best_value = action, value
            end
        end
        self:trace_event("decision", tick, best_action)
        return best_action
    end
    if self.capture then
        if not self.capture:done() then
            return nil
        end
        local image = checked(self.capture:result())
        self.capture = nil
        self.image_tick = image:tick()
        local vx, vy = Rigidbody.get_velocity("player")
        local proprio = checked(Neural.tensor("float32", {1, 2}, string.pack("ff", vx / 3, vy / 3)))
        local inputs = {rgb = image_tensor(image), proprio = proprio}
        local mask = Task.action_masks()
        self.input_velocity = {vx, vy}
        self.input_mask = mask
        local bytes = {}
        for index, allowed in ipairs(mask) do
            bytes[index] = allowed and "\1" or "\0"
        end
        inputs.action_mask = checked(Neural.tensor("bool", {1, 5}, table.concat(bytes)))
        self:trace_event("submit", tick)
        self.inference = checked(Neural.submit(self.model, inputs,
            {"logits"}, {epoch = Neural.epoch(), sequence = image:tick()}))
        return nil
    end
    if tick >= self.next_capture_tick then
        self.next_capture_tick = tick + self.decision_ticks
        self.request_tick = tick
        self.image_tick = nil
        self.input_velocity = nil
        self.input_mask = nil
        self:trace_event("capture", tick)
        self.capture = checked(Camera.capture("camera", self.image_width, self.image_height))
    end
    return nil
end

function Policy:close()
    if self.closed then
        return
    end
    self.closed = true
    if self.load then
        Assets.cancel(self.load)
        self.load = nil
    end
    if self.capture then
        self.capture:cancel()
        self.capture = nil
    end
    if self.inference then
        self.inference:cancel()
        self.inference = nil
    end
    self.model = nil
    Assets.unload(self.asset_id)
end

return Policy
