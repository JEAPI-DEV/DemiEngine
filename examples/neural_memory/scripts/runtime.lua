local Assets = require("demi.assets")
local Neural = require("demi.neural")
local Sprite = require("demi.sprite2d")
local Task = require("learning")

local Runtime = {count = 64, ticks = 0, sequence = 0, completed = 0, correct = 0}
local asset_id = "asset://neural_memory/policy"
local rows = {}
local request
local model
local load
local hidden
local cell
local next_tick = 0
local decisions = 0
local reset_subset = false

local function checked(value, message)
    assert(value, message)
    return value
end

local function set_color(row, r, g, b)
    checked(Sprite.set_color(row.id, r, g, b, 1), "Missing memory NPC " .. row.id)
end

function Runtime.begin_probe(with_subset_reset)
    assert(model and not request, "Wait for the current memory batch to finish")
    Runtime.completed = 0
    Runtime.correct = 0
    Runtime.subset_resets = 0
    decisions = 0
    reset_subset = with_subset_reset
    for index, row in ipairs(rows) do
        row.cue = index % 2
        row.step = 0
        row.reset = true
        row.done = false
        row.correct = false
        row.action = nil
        set_color(row, 0.25, 0.3, 0.4)
    end
    Runtime.finished = false
end

function Runtime.row(index)
    return rows[index]
end

local function prepare_model()
    if not load then
        load = checked(Assets.load(asset_id))
    end
    local progress = Assets.progress(load)
    assert(progress.stage ~= "failed", progress.error)
    if not Assets.is_ready(load) then
        return false
    end
    model = checked(Neural.model(asset_id))
    local layers
    local width
    for _, input in ipairs(model:signature().inputs) do
        if input.name == "h_in" then
            layers, width = input.shape[1], input.shape[3]
        end
    end
    assert(layers and layers > 0 and width and width > 0, "Missing recurrent state signature")
    local zeros = string.rep("\0", layers * Runtime.count * width * 4)
    hidden = checked(model:upload(checked(Neural.tensor("float32", {layers, Runtime.count, width}, zeros))))
    cell = checked(model:upload(checked(Neural.tensor("float32", {layers, Runtime.count, width}, zeros))))
    Runtime.provider = model:execution_info().actual_provider
    Runtime.state_device = hidden:device()
    print("Memory inference provider: " .. Runtime.provider .. "; recurrent state device: " .. Runtime.state_device)
    Runtime.ready = true
    Runtime.begin_probe(false)
    return true
end

local function consume_result()
    if not request or not request:done() then
        return
    end
    local outputs = checked(request:result())
    request = nil
    -- State remains opaque GPU storage, in stable [layers, NPC row, hidden] order.
    hidden, cell = outputs.h_out, outputs.c_out
    Runtime.state_device = hidden:device()
    local logits = checked(outputs.logits:readback()):bytes()
    for index, row in ipairs(rows) do
        if not row.done then
            if row.step == 7 then
                local first, second = string.unpack("ff", logits, (index - 1) * 8 + 1)
                row.action = second > first and 1 or 0
                row.correct = row.action == row.cue
                row.done = true
                Runtime.completed = Runtime.completed + 1
                if row.correct then
                    Runtime.correct = Runtime.correct + 1
                    set_color(row, 0.15, 0.85, 0.35)
                else
                    set_color(row, 0.95, 0.15, 0.15)
                end
            else
                row.step = row.step + 1
                set_color(row, 0.3, 0.4, 0.55)
            end
        end
    end
    decisions = decisions + 1
    if reset_subset and decisions == 3 then
        -- Reset only these rows in the existing device state. Other NPCs must
        -- remember their original cues through the same blank observation delay.
        for index = 1, 16 do
            local row = rows[index]
            row.cue = 1 - row.cue
            row.step = 0
            row.reset = true
        end
        Runtime.subset_resets = 16
    end
    Runtime.finished = Runtime.completed == Runtime.count
end

local function submit_batch()
    local signal = {}
    local resets = {}
    for index, row in ipairs(rows) do
        -- The target is present only at cue time. Blank observations never
        -- contain the answer, row number, phase clock or desired action.
        local visible_cue = row.step == 0 and (row.cue * 2 - 1) or 0
        local answer_request = row.step == 7 and 1 or 0
        signal[index] = string.pack("ff", visible_cue, answer_request)
        resets[index] = row.reset and "\1" or "\0"
        row.reset = false
        if row.step == 0 and not row.done then
            if row.cue == 0 then
                set_color(row, 0.25, 0.5, 1)
            else
                set_color(row, 1, 0.65, 0.15)
            end
        end
    end
    Runtime.sequence = Runtime.sequence + 1
    request = checked(Neural.submit(model, {
        signal = checked(Neural.tensor("float32", {Runtime.count, 2}, table.concat(signal))),
        h_in = hidden,
        c_in = cell,
        episode_start = checked(Neural.tensor("bool", {Runtime.count}, table.concat(resets)))
    }, {"logits", "h_out", "c_out"}, {epoch = Neural.epoch(), sequence = Runtime.sequence, label = "memory-npcs"}))
    next_tick = Runtime.ticks + 6
end

function Runtime:on_create()
    for index = 1, Runtime.count do
        rows[index] = {id = string.format("memory_npc_%02d", index)}
    end
end

function Runtime:on_fixed_update()
    if Task.context and Task.context.training then
        return
    end
    Runtime.ticks = Runtime.ticks + 1
    if not model and not prepare_model() then
        return
    end
    consume_result()
    if not request and not Runtime.finished and Runtime.ticks >= next_tick then
        submit_batch()
    end
end

function Runtime:on_destroy()
    -- Cancellation belongs to the whole stable group, never one arbitrary row.
    if request then
        request:cancel()
        request = nil
    end
    if load then
        Assets.cancel(load)
        load = nil
    end
    hidden, cell, model = nil, nil, nil
    if Runtime.ready then
        Assets.unload(asset_id)
    end
end

return Runtime
