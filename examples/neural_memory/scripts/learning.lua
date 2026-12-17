local Random = require("demi.math.random")
local nn = require("demi.neural.design")
local graph = nn.graph()
local signal = graph:input("signal", {dtype = "float32", shape = {2}})
local features = graph:layer("Linear", {in_features = 2, out_features = 16}, signal)
features = graph:layer("Tanh", {}, features)

local Task = {context = {}}
local delay = 7

function Task.configure(context)
    Task.context = context
end

function Task.describe()
    return {
        observation_space = {type = "Dict", spaces = {
            signal = {type = "Box", shape = {2}, dtype = "float32", low = -1, high = 1}
        }},
        action_space = {type = "Discrete", n = 2},
        learning = {
            format_version = 1,
            training = {steps = 32768, seed = 4103, device = "auto"},
            evaluation = {episodes = 100, seed = 200000, ablate_memory = true},
            model = graph:build({features = features}),
            policy = {
                actor = {16}, critic = {16}, activation = "Tanh",
                recurrent = {lstm_hidden_size = 32, n_lstm_layers = 2}
            },
            algorithm = {
                name = "RecurrentPPO", n_steps = 128, batch_size = 64,
                n_epochs = 8, learning_rate = 0.001, gamma = 0.99,
                ent_coef = 0.01
            },
            optimizer = {name = "Adam", kwargs = {}},
            environment = {ticks_per_action = 1, max_steps = delay + 1,
                           context = {training = true}},
            export = {name = "memory", asset_id = "asset://neural_memory/policy"}
        }
    }
end

function Task.reset(seed, options)
    Task.cue = Random.integer(0, 1)
    Task.steps = 0
    Task.reward = 0
    Task.success = false
end

function Task.action(action)
    -- Actions during the blank delay cannot affect observations or the answer.
    if Task.steps == delay then
        Task.success = action == Task.cue
        Task.reward = Task.success and 1 or -1
    end
end

function Task.tick()
    Task.steps = Task.steps + 1
end

function Task.observe()
    -- Only the first frame reveals the cue. Both tasks have exactly the same
    -- subsequent observations, including the final answer request. Neither the
    -- target nor the clock is leaked into policy inputs during the blank delay.
    local visible_cue = Task.steps == 0 and (Task.cue * 2 - 1) or 0
    local answer_request = Task.steps == delay and 1 or 0
    return {
        observation = {signal = {visible_cue, answer_request}},
        reward = Task.reward,
        terminated = Task.steps > delay,
        info = {success = Task.success}
    }
end

return Task
