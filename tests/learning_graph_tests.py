"""Generic graph, PPO checkpoint, and raw-input ONNX regression probes."""
import tempfile
import copy
from pathlib import Path

import gymnasium as gym
import numpy as np
import torch
from gymnasium import spaces

from demi_learning.backend import GraphFeatures, create_model, export, validate_checkpoint_configuration
from demi_learning.graph import TensorGraph


def graph():
    return {"format_version": 1,
            "inputs": [{"name": "state", "dtype": "float32", "shape": [3]},
                       {"name": "extra", "dtype": "float32", "shape": [2]}],
            "nodes": [{"id": "joined", "op": "concat", "inputs": ["state", "extra"]},
                      {"id": "dense", "module": "Linear", "inputs": ["joined"],
                       "kwargs": {"in_features": 5, "out_features": 8}},
                      {"id": "activation", "module": "Tanh", "inputs": ["dense"]}],
            "outputs": {"features": "activation"}}


class Probe(gym.Env):
    observation_space = spaces.Dict({"state": spaces.Box(-1, 1, (3,), np.float32),
                                     "extra": spaces.Box(-1, 1, (2,), np.float32)})
    action_space = spaces.Discrete(3)

    def reset(self, *, seed=None, options=None):
        super().reset(seed=seed)
        self.steps = 0
        return {"state": np.zeros(3, np.float32), "extra": np.zeros(2, np.float32)}, {}

    def step(self, action):
        self.steps += 1
        return {"state": np.zeros(3, np.float32), "extra": np.zeros(2, np.float32)}, float(action == 1), False, self.steps == 4, {}


def main():
    torch.set_num_threads(1)
    network = TensorGraph(graph())
    assert network(network.example_inputs())["features"].shape == (1, 8)
    lazy_specification = graph()
    lazy_specification["nodes"][1]["module"] = "LazyLinear"
    lazy_specification["nodes"][1]["kwargs"] = {"out_features": 8}
    lazy_network = TensorGraph(lazy_specification)
    assert lazy_network(lazy_network.example_inputs())["features"].shape == (1, 8)
    recurrent = {"format_version": 1,
        "inputs": [{"name": "sequence", "dtype": "float32", "shape": [4, 3]}],
        "nodes": [{"id": "rnn", "module": "GRU", "inputs": ["sequence"],
                   "kwargs": {"input_size": 3, "hidden_size": 5, "batch_first": True}},
                  {"id": "sequence_out", "op": "select", "inputs": ["rnn"], "params": {"index": 0}},
                  {"id": "pooled", "op": "mean", "inputs": ["sequence_out"], "params": {"dim": 1}}],
        "outputs": {"features": "pooled"}}
    rnn = TensorGraph(recurrent)
    assert rnn(rnn.example_inputs())["features"].shape == (1, 5)
    image_graph = {"format_version": 1,
        "inputs": [{"name": "pixels", "dtype": "uint8", "shape": [2, 2, 3]}],
        "nodes": [{"id": "layout", "op": "permute", "inputs": ["pixels"],
                   "params": {"dims": [0, 3, 1, 2]}},
                  {"id": "convert", "op": "float", "inputs": ["layout"]},
                  {"id": "normalize", "op": "scale", "inputs": ["convert"],
                   "params": {"factor": 1 / 255}},
                  {"id": "flat", "module": "Flatten", "inputs": ["normalize"]}],
        "outputs": {"features": "flat"}}
    image_space = spaces.Dict({"pixels": spaces.Box(0, 255, (3, 2, 2), np.uint8)})
    adapter = GraphFeatures(image_space, image_graph)
    pixels = torch.arange(12, dtype=torch.uint8).reshape(1, 2, 2, 3)
    expected = adapter.graph({"pixels": pixels})["features"]
    actual = adapter({"pixels": pixels.permute(0, 3, 1, 2).float()})
    torch.testing.assert_close(actual, expected)
    transformer = {"format_version": 1,
        "inputs": [{"name": "sequence", "dtype": "float32", "shape": [4, 8]}],
        "nodes": [{"id": "attention", "module": "TransformerEncoder", "inputs": ["sequence"],
                   "kwargs": {"num_layers": 2, "encoder_layer": {
                       "module": "TransformerEncoderLayer",
                       "kwargs": {"d_model": 8, "nhead": 2, "batch_first": True,
                                  "dim_feedforward": 16, "dropout": 0}}}},
                  {"id": "pooled", "op": "mean", "inputs": ["attention"], "params": {"dim": 1}}],
        "outputs": {"features": "pooled"}}
    attention = TensorGraph(transformer)
    assert attention(attention.example_inputs())["features"].shape == (1, 8)
    validate_checkpoint_configuration({"model": graph()}, {"model": graph()})
    try:
        validate_checkpoint_configuration({"model": graph()}, {"model": transformer})
        raise AssertionError("Changed checkpoint model was accepted")
    except ValueError:
        pass
    invalid = graph()
    invalid["nodes"][0]["inputs"] = ["missing"]
    try:
        TensorGraph(invalid)
        raise AssertionError("Missing dependency accepted")
    except ValueError:
        pass
    policy_image_graph = copy.deepcopy(image_graph)
    policy_image_graph["inputs"][0]["shape"] = [8, 8, 3]
    class ImageProbe(Probe):
        observation_space = spaces.Dict({"pixels": spaces.Box(0, 255, (8, 8, 3), np.uint8)})

        def reset(self, *, seed=None, options=None):
            super().reset(seed=seed, options=options)
            return {"pixels": np.full((8, 8, 3), 127, np.uint8)}, {}

        def step(self, action):
            self.steps += 1
            return {"pixels": np.full((8, 8, 3), 127, np.uint8)}, 0.0, False, self.steps == 4, {}

    image_config = {"model": policy_image_graph,
        "algorithm": {"name": "PPO", "n_steps": 8, "batch_size": 4, "n_epochs": 1}}
    image_model = create_model(ImageProbe(), image_config, "cpu", 7)
    image_observation, _ = ImageProbe().reset()
    image_tensors, _ = image_model.policy.obs_to_tensor(image_observation)
    assert image_tensors["pixels"].dtype == torch.uint8
    torch.testing.assert_close(image_model.policy.extract_features(image_tensors), torch.full((1, 192), 127 / 255))
    image_model.learn(8)
    with tempfile.TemporaryDirectory() as directory:
        export(image_model, Path(directory), image_config)

    # IDs above float32 precision remain exact through all SB3 policy paths.
    large_id = 2 ** 24 + 1
    identifier_graph = {"format_version": 1,
        "inputs": [{"name": "identifier", "dtype": "int64", "shape": [1]}],
        "nodes": [{"id": "subtract", "op": "scale", "inputs": ["identifier"],
                   "params": {"factor": 1, "offset": -(2 ** 24)}},
                  {"id": "convert", "op": "float", "inputs": ["subtract"]}],
        "outputs": {"features": "convert"}}
    class IdentifierProbe(Probe):
        observation_space = spaces.Dict({"identifier": spaces.Box(0, large_id, (1,), np.int64)})

        def reset(self, *, seed=None, options=None):
            super().reset(seed=seed, options=options)
            return {"identifier": np.array([large_id], np.int64)}, {}

        def step(self, action):
            self.steps += 1
            return {"identifier": np.array([large_id], np.int64)}, 0.0, False, self.steps == 4, {}

    identifier_config = {"model": identifier_graph,
        "algorithm": {"name": "PPO", "n_steps": 8, "batch_size": 4, "n_epochs": 1}}
    identifier_model = create_model(IdentifierProbe(), identifier_config, "cpu", 7)
    observations = {"identifier": torch.tensor([[large_id]], dtype=torch.int64)}
    torch.testing.assert_close(identifier_model.policy.extract_features(observations), torch.ones(1, 1))
    recorded = []
    hook = identifier_model.policy.features_extractor.graph.register_forward_pre_hook(
        lambda module, arguments: recorded.append(arguments[0]["identifier"].clone()))
    identifier_model.policy.get_distribution(observations)
    identifier_model.policy.predict_values(observations)
    identifier_model.learn(8)
    hook.remove()
    assert recorded and all(value.dtype == torch.int64 and torch.all(value == large_id) for value in recorded)

    token_graph = {"format_version": 1,
        "inputs": [{"name": "token", "dtype": "int64", "shape": {}}],
        "nodes": [{"id": "embedding", "module": "Embedding", "inputs": ["token"],
                   "kwargs": {"num_embeddings": 4, "embedding_dim": 8}}],
        "outputs": {"features": "embedding"}}
    class TokenProbe(Probe):
        observation_space = spaces.Dict({"token": spaces.Box(0, 3, (), np.int64)})

        def reset(self, *, seed=None, options=None):
            super().reset(seed=seed, options=options)
            return {"token": np.array(2, np.int64)}, {}

        def step(self, action):
            self.steps += 1
            return {"token": np.array(2, np.int64)}, 0.0, False, self.steps == 4, {}

    token_config = dict(identifier_config, model=token_graph)
    token_model = create_model(TokenProbe(), token_config, "cpu", 7)
    token_model.learn(8)
    with tempfile.TemporaryDirectory() as directory:
        export(token_model, Path(directory), token_config)
    class DiscreteTokenProbe(TokenProbe):
        observation_space = spaces.Dict({"token": spaces.Discrete(4)})

    discrete_model = create_model(DiscreteTokenProbe(), token_config, "cpu", 7)
    discrete_model.learn(8)
    assert token_graph["inputs"][0]["shape"] == {}  # Constructor owns its normalized copy.
    config = {"model": graph(), "algorithm": {"name": "PPO", "n_steps": 8, "batch_size": 4, "n_epochs": 1},
              "policy": {"actor": [7], "critic": [9], "activation": "Tanh"}}
    env = Probe()
    model = create_model(env, config, "cpu", 7)
    model.learn(8)
    with tempfile.TemporaryDirectory() as directory:
        output = Path(directory)
        model.save(output / "checkpoint")
        restored = type(model).load(output / "checkpoint", env=env)
        assert restored.num_timesteps == 8
        restored.learn(8, reset_num_timesteps=False)
        assert restored.num_timesteps == 16
        original_specs = restored.policy.features_extractor.graph.input_specs
        unsupported_specs = [dict(item) for item in original_specs]
        unsupported_specs[0]["dtype"] = "float64"
        restored.policy.features_extractor.graph.input_specs = unsupported_specs
        try:
            export(restored, output, config)
            raise AssertionError("Native unsupported input dtype was exported")
        except ValueError as error:
            assert "unsupported dtype float64" in str(error)
        restored.policy.features_extractor.graph.input_specs = original_specs
        export(restored, output, config)
        assert (output / "policy.onnx").is_file()
        # Recurrent modules are graph nodes; temporal inputs remain explicit.
        import onnxruntime as ort
        path = output / "recurrent.onnx"
        torch.onnx.export(rnn, (rnn.example_inputs(), {}), str(path),
                          input_names=["sequence"], output_names=["features"],
                          dynamo=False, opset_version=17)
        actual = ort.InferenceSession(str(path)).run(None, {"sequence": np.zeros((1, 4, 3), np.float32)})[0]
        np.testing.assert_allclose(actual, rnn(rnn.example_inputs())["features"].detach().numpy(), atol=1e-6)
    print("Generic graph, recurrent export, PPO checkpoint and ONNX parity passed")


if __name__ == "__main__":
    main()
