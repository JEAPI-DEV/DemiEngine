-- Network topology and optimization belong to this game, not the Python runner.
local nn = require("demi.neural.design")
local graph = nn.graph()
local rgb = graph:input("rgb", {dtype = "uint8", shape = {64, 64, 3}})
local proprio = graph:input("proprio", {dtype = "float32", shape = {2}})
rgb = graph:op("permute", rgb, {dims = {0, 3, 1, 2}})
rgb = graph:op("float", rgb)
rgb = graph:op("scale", rgb, {factor = 1 / 255})
local channels = {3, 32, 64, 64}
for index = 1, 3 do
    rgb = graph:layer("Conv2d", {
        in_channels = channels[index], out_channels = channels[index + 1],
        kernel_size = 3, stride = 2
    }, rgb)
    rgb = graph:layer("ReLU", {}, rgb)
end
rgb = graph:layer("Flatten", {}, rgb)
-- Flattening retains position: global pooling would discard where the blue
-- player and green goal are, precisely the information navigation needs.
local features = graph:op("concat", {rgb, proprio}, {dim = 1})

return {
    format_version = 1,
    action_names = {"stop", "right", "up", "left", "down"},
    feedback = {
        progress = 2, time = -0.002, blocked = -0.01, stalled = -0.01, goal = 10,
        blocked_motion_fraction = 0.15, stalled_after_ticks = 30, progress_epsilon = 0.0001
    },
    training = {steps = 32768, seed = 4103, device = "auto"},
    evaluation = {episodes = 64, seed = 200000, disjoint_info_key = "layout_id",
                  diagnostics_info_key = "feedback",
                  context = {map_pool = "validation", training = true, supervision = false, detour_curriculum = false}},
    model = graph:build({features = features}),
    policy = {activation = "ReLU", actor = {256, 128}, critic = {256, 128}},
    algorithm = {
        name = "MaskablePPO", n_steps = 1024, batch_size = 256, n_epochs = 4,
        learning_rate = 0.0001, gamma = 0.99, ent_coef = 0.002
    },
    optimizer = {name = "Adam", kwargs = {}},
    demonstration = {
        on_resume = true, batch_size = 256, learning_rate = 0.0005,
        rounds = {
            {when = "fresh", steps = 65536, policy_probability = 0, epochs = 20},
            {when = "resume", steps = 8192, policy_probability = 0, epochs = 0},
            {steps = 16384, policy_probability = 0.5, epochs = 8},
            {steps = 16384, policy_probability = 1, epochs = 8}
        }
    },
    environment = {
        ticks_per_action = 6, max_steps = 160,
        camera = {entity = "camera", width = 64, height = 64, key = "rgb"},
        context = {training = true, map_pool = "train", detour_curriculum = true}
    },
    export = {name = "navigation", asset_id = "asset://neural_navigation/policy"}
}
