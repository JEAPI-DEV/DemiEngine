"""ONNX publication and parity checks for project-authored policies."""

import copy
import json
import shutil
import subprocess

import numpy as np
import torch
from torch import nn


class ExportPolicy(nn.Module):
    def __init__(self, policy):
        super().__init__()
        self.graph = copy.deepcopy(policy.features_extractor.graph)
        self.actor = copy.deepcopy(policy.mlp_extractor.policy_net)
        self.action = copy.deepcopy(policy.action_net)

    def forward(self, *inputs):
        features = self.graph(dict(zip(self.graph.input_names, inputs)))["features"]
        return self.action(self.actor(features))



def export(model, output, config):
    import onnx
    import onnxruntime as ort

    module = ExportPolicy(model.policy).cpu().eval()
    for item in module.graph.input_specs:
        if item["dtype"] not in {"float32", "int64", "uint8", "bool"}:
            raise ValueError(f"Native ONNX input {item['name']} uses unsupported dtype {item['dtype']}; use float32, int64, uint8 or bool")
    inputs = module.graph.example_inputs()
    name = config.get("export", {}).get("name", "policy")
    destination = output / f"{name}.onnx"
    torch.onnx.export(module, tuple(inputs.values()), str(destination),
                      input_names=list(inputs), output_names=["logits"],
                      dynamic_axes={key: {0: "batch"} for key in (*inputs, "logits")},
                      opset_version=17, dynamo=False, external_data=False)
    graph = onnx.load(destination)
    onnx.checker.check_model(graph)
    session = ort.InferenceSession(str(destination), providers=["CPUExecutionProvider"])
    rng = np.random.default_rng(912)
    for key, tensor in inputs.items():
        if tensor.dtype == torch.uint8:
            inputs[key] = torch.from_numpy(rng.integers(0, 256, tensor.shape, dtype=np.uint8))
        elif tensor.is_floating_point():
            inputs[key] = torch.randn_like(tensor)
        else:
            # Keep integer inputs at the graph's valid zero probe (e.g. token IDs).
            inputs[key] = tensor
    with torch.no_grad():
        expected = module(*inputs.values()).numpy()
    if expected.dtype != np.float32:
        raise ValueError("Native policy logits must use float32")
    actual = session.run(None, {key: value.numpy() for key, value in inputs.items()})[0]
    np.testing.assert_allclose(actual, expected, rtol=1e-4, atol=1e-5)
    # Qualify both the exported dynamic shape and independent rows, not just
    # the one-row tracing sample.
    batch = {key: torch.cat((value, value), dim=0) for key, value in inputs.items()}
    with torch.no_grad():
        expected_batch = module(*batch.values()).numpy()
    actual_batch = session.run(None, {key: value.numpy() for key, value in batch.items()})[0]
    np.testing.assert_allclose(actual_batch, expected_batch, rtol=1e-4, atol=1e-5)
    contract = {"format_version": 1,
                "inputs": [{**item, "shape": ["batch", *item["shape"]]}
                           for item in module.graph.input_specs],
                "outputs": {"logits": {"shape": ["batch", *expected.shape[1:]], "dtype": "float32"}},
                "environment": config.get("environment", {})}
    (output / f"{name}.contract.json").write_text(json.dumps(contract, indent=2) + "\n")
    return destination



def install(executable, project, source, asset_id):
    """Use the shared asset importer; retain an existing manifest's identity."""
    for manifest in (project / "assets").rglob("*.asset.json"):
        document = json.loads(manifest.read_text())
        if document.get("id") == asset_id:
            target = manifest.parent / document["source"]
            shutil.copyfile(source, target)
            subprocess.run([str(executable), "asset", "reimport", str(manifest)], check=True)
            return
    subprocess.run([str(executable), "asset", "import", str(source),
                    "--project", str(project), "--id", asset_id], check=True)

