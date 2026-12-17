-- Architecture, reconstruction target scales and all training choices belong
-- to the project. The worker supplies the established TorchRL RSSM algorithm.
local nn = require("demi.neural.design")
local state_dim = 16
local hidden_dim = 64
local feature_dim = state_dim + hidden_dim

local encoder = nn.graph()
local observation = encoder:input("state", {dtype = "float32", shape = {4}})
local embedding = encoder:layer("Linear", {in_features = 4, out_features = 64}, observation)
embedding = encoder:layer("ELU", {}, embedding)
embedding = encoder:layer("Linear", {in_features = 64, out_features = 32}, embedding)

local function head(output, dimensions)
    local graph = nn.graph()
    local features = graph:input("features", {dtype = "float32", shape = {feature_dim}})
    features = graph:layer("Linear", {in_features = feature_dim, out_features = 64}, features)
    features = graph:layer("ELU", {}, features)
    features = graph:layer("Linear", {in_features = 64, out_features = dimensions}, features)
    return graph:build({[output] = features})
end

return {
    format_version = 1,
    algorithm = {name = "DreamerWorldModel"},
    training = {
        steps = 8192, updates = 2000, sequence_length = 16, batch_size = 32,
        seed = 4103, device = "auto", max_grad_norm = 100
    },
    evaluation = {episodes = 12, seed = 200000, context_steps = 5, horizons = {1, 5, 10}},
    environment = {ticks_per_action = 6, max_steps = 80, context = {training = true}},
    optimizer = {name = "Adam", kwargs = {lr = 0.001}},
    world_model = {
        action_dim = 5, discrete_actions = true,
        rssm = {state_dim = state_dim, hidden_dim = hidden_dim, scale_lb = 0.1},
        encoder = encoder:build({embedding = embedding}),
        decoder = head("prediction", 4), reward = head("reward", 1),
        continuation = head("logits", 1),
        targets = {{name = "state", scale = 1}},
        loss = {lambda_kl = 0.1, lambda_reco = 1, lambda_reward = 1, free_nats = 0.1},
        continuation_weight = 1
    },
    export = {
        name = "world", observe_asset_id = "asset://neural_world_model/observe",
        imagine_asset_id = "asset://neural_world_model/imagine"
    }
}
