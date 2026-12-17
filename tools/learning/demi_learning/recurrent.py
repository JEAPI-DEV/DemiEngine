"""Stateful project-authored policies using sb3-contrib's recurrent PPO."""

import copy
import json

import numpy as np
import torch
from torch import nn
from sb3_contrib import RecurrentPPO
from sb3_contrib.common.recurrent.policies import RecurrentMultiInputActorCriticPolicy

from .graph import module_type


class RecurrentGraphPolicy(RecurrentMultiInputActorCriticPolicy):
    """Keep authored integer/image tensors intact before graph preprocessing."""

    def extract_features(self, observations, features_extractor=None):
        if not self.share_features_extractor:
            raise ValueError("RecurrentGraphPolicy requires a shared feature extractor")
        extractor = self.features_extractor if features_extractor is None else features_extractor
        return extractor(observations)


    def get_distribution(self, observations, lstm_states, episode_starts):
        features = self.extract_features(observations, self.pi_features_extractor)
        latent, next_states = self._process_sequence(features, lstm_states, episode_starts, self.lstm_actor)
        latent = self.mlp_extractor.forward_actor(latent)
        return self._get_action_dist_from_latent(latent), next_states

    def predict_values(self, observations, lstm_states, episode_starts):
        features = self.extract_features(observations, self.vf_features_extractor)
        if self.lstm_critic is not None:
            latent, _ = self._process_sequence(features, lstm_states, episode_starts, self.lstm_critic)
        elif self.shared_lstm:
            latent, _ = self._process_sequence(features, lstm_states, episode_starts, self.lstm_actor)
            latent = latent.detach()
        else:
            latent = self.critic(features)
        return self.value_net(self.mlp_extractor.forward_critic(latent))


def create_recurrent_model(env, config, device, seed, features_class):
    algorithm = dict(config["algorithm"])
    algorithm.pop("name", None)
    policy = config.get("policy", {})
    recurrent = dict(policy.get("recurrent", {}))
    allowed = {"lstm_hidden_size", "n_lstm_layers", "shared_lstm", "enable_critic_lstm", "lstm_kwargs"}
    if set(recurrent) - allowed:
        raise ValueError("Unknown recurrent policy settings: " + ", ".join(sorted(set(recurrent) - allowed)))
    # The exported state ABI is [layers, batch, hidden]; projected/bidirectional
    # LSTMs change that ABI and sb3-contrib's rollout state assumptions.
    lstm_kwargs = recurrent.get("lstm_kwargs", {})
    if lstm_kwargs.get("bidirectional", False) or lstm_kwargs.get("proj_size", 0) or lstm_kwargs.get("batch_first", False):
        raise ValueError("Recurrent PPO requires an unprojected, unidirectional, sequence-first LSTM")
    optimizer = config.get("optimizer", {"name": "Adam"})
    optimizer_type = getattr(torch.optim, optimizer["name"], None)
    if not isinstance(optimizer_type, type) or not issubclass(optimizer_type, torch.optim.Optimizer):
        raise ValueError("Unknown PyTorch optimizer")
    return RecurrentPPO(RecurrentGraphPolicy, env, device=device, seed=seed, verbose=1,
        policy_kwargs={"features_extractor_class": features_class,
                       "features_extractor_kwargs": {"graph": config["model"]},
                       "normalize_images": False,
                       "net_arch": {"pi": policy.get("actor", []), "vf": policy.get("critic", [])},
                       "activation_fn": module_type(policy.get("activation", "ReLU")),
                       "optimizer_class": optimizer_type,
                       "optimizer_kwargs": optimizer.get("kwargs", {}), **recurrent}, **algorithm)


class ExportRecurrentPolicy(nn.Module):
    """One inference tick with independent caller-owned actor state per NPC."""

    def __init__(self, policy):
        super().__init__()
        self.graph = copy.deepcopy(policy.features_extractor.graph)
        self.lstm = copy.deepcopy(policy.lstm_actor)
        self.actor = copy.deepcopy(policy.mlp_extractor.policy_net)
        self.action = copy.deepcopy(policy.action_net)

    def forward(self, *inputs):
        observations = dict(zip(self.graph.input_names, inputs[:-3]))
        hidden, cell, episode_start = inputs[-3:]
        keep = (1.0 - episode_start.float()).reshape(1, -1, 1)
        features = self.graph(observations)["features"]
        output, (next_hidden, next_cell) = self.lstm(features.unsqueeze(0), (hidden * keep, cell * keep))
        logits = self.action(self.actor(output.squeeze(0)))
        return logits, next_hidden, next_cell


def export_recurrent(model, output, config):
    import onnx
    import onnxruntime as ort

    module = ExportRecurrentPolicy(model.policy).cpu().eval()
    reserved = {"h_in", "c_in", "episode_start"}
    if reserved.intersection(module.graph.input_names):
        raise ValueError("Recurrent observation names conflict with state inputs")
    for item in module.graph.input_specs:
        if item["dtype"] not in {"float32", "int64", "uint8", "bool"}:
            raise ValueError(f"Native ONNX input {item['name']} uses unsupported dtype {item['dtype']}")
    inputs = module.graph.example_inputs()
    state_shape = (module.lstm.num_layers, 1, module.lstm.hidden_size)
    inputs.update(h_in=torch.zeros(state_shape), c_in=torch.zeros(state_shape), episode_start=torch.ones(1, dtype=torch.bool))
    output_names = ["logits", "h_out", "c_out"]
    axes = {name: {0: "batch"} for name in module.graph.input_names}
    axes.update({name: {1: "batch"} for name in ("h_in", "c_in", "h_out", "c_out")})
    axes.update(episode_start={0: "batch"}, logits={0: "batch"})
    name = config.get("export", {}).get("name", "policy")
    destination = output / f"{name}.onnx"
    torch.onnx.export(module, tuple(inputs.values()), str(destination), input_names=list(inputs),
                      output_names=output_names, dynamic_axes=axes, opset_version=17,
                      dynamo=False, external_data=False)
    onnx.checker.check_model(onnx.load(destination))
    session = ort.InferenceSession(str(destination), providers=["CPUExecutionProvider"])
    # Stateful sequence parity includes a reset of only one of two NPCs. A single
    # zero-state sample cannot detect dropped state or cross-agent contamination.
    rng = np.random.default_rng(912)
    state = [np.zeros((state_shape[0], 2, state_shape[2]), np.float32) for _ in range(2)]
    expected_state = [torch.from_numpy(value.copy()) for value in state]
    for tick in range(6):
        values = {}
        for spec in module.graph.input_specs:
            tensor = inputs[spec["name"]].repeat(2, *([1] * len(spec["shape"])))
            if tensor.is_floating_point():
                tensor = torch.from_numpy(rng.normal(size=tensor.shape).astype(np.float32))
            elif tensor.dtype == torch.uint8:
                tensor = torch.from_numpy(rng.integers(0, 256, tensor.shape, dtype=np.uint8))
            values[spec["name"]] = tensor
        reset = torch.tensor([tick in (0, 3), tick == 0], dtype=torch.bool)
        with torch.no_grad():
            expected = module(*values.values(), *expected_state, reset)
        feed = {key: value.numpy() for key, value in values.items()}
        feed.update(h_in=state[0], c_in=state[1], episode_start=reset.numpy())
        actual = session.run(output_names, feed)
        for observed, reference in zip(actual, expected):
            np.testing.assert_allclose(observed, reference.numpy(), rtol=1e-4, atol=1e-5)
        state = actual[1:]
        expected_state = list(expected[1:])
    contract_inputs = [{**item, "shape": ["batch", *item["shape"]]} for item in module.graph.input_specs]
    contract_inputs.extend([{ "name": key, "dtype": "float32", "shape": [state_shape[0], "batch", state_shape[2]]} for key in ("h_in", "c_in")])
    contract_inputs.append({"name": "episode_start", "dtype": "bool", "shape": ["batch"]})
    contract = {"format_version": 1, "inputs": contract_inputs,
        "outputs": {"logits": {"dtype": "float32", "shape": ["batch", int(model.action_space.n)]},
                    **{key: {"dtype": "float32", "shape": [state_shape[0], "batch", state_shape[2]]} for key in ("h_out", "c_out")}},
        "state": {"h_in": "h_out", "c_in": "c_out", "reset": "episode_start"},
        "environment": config.get("environment", {})}
    (output / f"{name}.contract.json").write_text(json.dumps(contract, indent=2) + "\n")
    return destination
