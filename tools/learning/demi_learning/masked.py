"""Library MaskablePPO with project graphs and explicit legal-action inputs."""

import json
import numpy as np
import torch
from sb3_contrib import MaskablePPO
from sb3_contrib.common.maskable.policies import MaskableMultiInputActorCriticPolicy

from .exporting import ExportPolicy
from .graph import module_type


def validate_mask(value, actions):
    mask = np.asarray(value)
    if mask.dtype != np.bool_ or mask.shape != (actions,):
        raise ValueError(f"Task info.action_mask must be a boolean array of length {actions}")
    if not mask.any():
        raise ValueError("Task info.action_mask must permit at least one action")
    return mask.copy()


class MaskableGraphPolicy(MaskableMultiInputActorCriticPolicy):
    def extract_features(self, observations, features_extractor=None):
        if not self.share_features_extractor:
            raise ValueError("MaskableGraphPolicy requires shared graph features")
        extractor = self.features_extractor if features_extractor is None else features_extractor
        return extractor(observations)

    def get_distribution(self, observations, action_masks=None):
        features = self.extract_features(observations, self.pi_features_extractor)
        latent = self.mlp_extractor.forward_actor(features)
        distribution = self._get_action_dist_from_latent(latent)
        if action_masks is not None:
            distribution.apply_masking(action_masks)
        return distribution

    def predict_values(self, observations):
        features = self.extract_features(observations, self.vf_features_extractor)
        return self.value_net(self.mlp_extractor.forward_critic(features))


def create_masked_model(env, config, device, seed, features_class):
    algorithm = dict(config["algorithm"])
    algorithm.pop("name", None)
    policy = config.get("policy", {})
    optimizer = config.get("optimizer", {"name": "Adam"})
    optimizer_type = getattr(torch.optim, optimizer["name"], None)
    if not isinstance(optimizer_type, type) or not issubclass(optimizer_type, torch.optim.Optimizer):
        raise ValueError("Unknown PyTorch optimizer")
    return MaskablePPO(MaskableGraphPolicy, env, device=device, seed=seed, verbose=1,
        policy_kwargs={"features_extractor_class": features_class,
            "features_extractor_kwargs": {"graph": config["model"]}, "normalize_images": False,
            "net_arch": {"pi": policy.get("actor", []), "vf": policy.get("critic", [])},
            "activation_fn": module_type(policy.get("activation", "ReLU")),
            "optimizer_class": optimizer_type, "optimizer_kwargs": optimizer.get("kwargs", {})}, **algorithm)


class ExportMaskedPolicy(ExportPolicy):
    def forward(self, *inputs):
        logits = super().forward(*inputs[:-1])
        return torch.where(inputs[-1], logits, -1e8)


def export_masked(model, output, config):
    import onnx
    import onnxruntime as ort

    module = ExportMaskedPolicy(model.policy).cpu().eval()
    if "action_mask" in module.graph.input_names:
        raise ValueError("Graph observation name action_mask conflicts with mask input")
    for item in module.graph.input_specs:
        if item["dtype"] not in {"float32", "int64", "uint8", "bool"}:
            raise ValueError(f"Native ONNX input {item['name']} uses unsupported dtype {item['dtype']}")
    inputs = module.graph.example_inputs()
    actions = int(model.action_space.n)
    inputs["action_mask"] = torch.ones(1, actions, dtype=torch.bool)
    name = config.get("export", {}).get("name", "policy")
    destination = output / f"{name}.onnx"
    torch.onnx.export(module, tuple(inputs.values()), str(destination), input_names=list(inputs),
        output_names=["logits"], dynamic_axes={key: {0: "batch"} for key in [*inputs, "logits"]},
        opset_version=17, dynamo=False, external_data=False)
    onnx.checker.check_model(onnx.load(destination))
    session = ort.InferenceSession(str(destination), providers=["CPUExecutionProvider"])
    for batch in (1, 3):
        values = {key: value.repeat(batch, *([1] * (value.ndim - 1))) for key, value in inputs.items()}
        values["action_mask"][:, -1] = False
        if actions == 1:
            values["action_mask"][:] = True
        with torch.no_grad():
            expected = module(*values.values()).numpy()
        actual = session.run(None, {key: value.numpy() for key, value in values.items()})[0]
        np.testing.assert_allclose(actual, expected, rtol=1e-4, atol=1e-5)
    contract = {"format_version": 1,
        "inputs": [{**item, "shape": ["batch", *item["shape"]]} for item in module.graph.input_specs] +
                  [{"name": "action_mask", "dtype": "bool", "shape": ["batch", actions]}],
        "outputs": {"logits": {"shape": ["batch", actions], "dtype": "float32"}},
        "environment": config.get("environment", {})}
    (output / f"{name}.contract.json").write_text(json.dumps(contract, indent=2) + "\n")
    return destination
