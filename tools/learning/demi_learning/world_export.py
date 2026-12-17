"""Explicit-state, explicit-noise RSSM inference export and round-trip checks."""

import copy
import json

import numpy as np
import torch
from torch import nn


class Step(nn.Module):
    def __init__(self, model, observe):
        super().__init__()
        self.model = model
        self.observe_step = observe

    def forward(self, state, belief, action, noise, *observations):
        state, belief, _, _ = self.model.transition(state, belief, action, noise)
        if self.observe_step:
            is_first, *observations = observations
            belief = torch.where(is_first, torch.zeros_like(belief), belief)
            values = dict(zip(self.model.encoder.input_names, observations))
            state, belief, _, _ = self.model.observe(values, state, belief, noise)
        prediction, reward, logits = self.model.predict(state, belief)
        return state, belief, prediction, reward, logits.sigmoid()


def export(model, output, config):
    import onnx
    import onnxruntime as ort

    model = copy.deepcopy(model).cpu().eval()
    for specification in model.encoder.input_specs:
        if specification['dtype'] not in {'float32', 'int64', 'uint8', 'bool'}:
            raise ValueError('Native world-model inputs require float32, int64, uint8 or bool')
    state, belief = model.initial(1, 'cpu')
    shared = {'state': state, 'belief': belief,
              'action': torch.zeros(1, model.action_dim), 'noise': torch.zeros_like(state)}
    destinations = {}
    for label, observe in (('observe', True), ('imagine', False)):
        inputs = dict(shared)
        if observe:
            inputs['is_first'] = torch.zeros(1, 1, dtype=torch.bool)
            inputs.update({'observation_' + key: value
                           for key, value in model.encoder.example_inputs().items()})
        module = Step(model, observe)
        destination = output / f"{config['export'].get('name', 'world')}_{label}.onnx"
        output_names = ['next_state', 'next_belief', 'prediction', 'reward', 'continuation']
        torch.onnx.export(module, tuple(inputs.values()), str(destination),
                          input_names=list(inputs), output_names=output_names,
                          dynamic_axes={name: {0: 'batch'} for name in [*inputs, *output_names]},
                          opset_version=17, dynamo=False, external_data=False)
        onnx.checker.check_model(onnx.load(destination))
        session = ort.InferenceSession(str(destination), providers=['CPUExecutionProvider'])
        # Check two independent NPC rows through the exported dynamic batch.
        inputs = {key: value.repeat(2, *([1] * (value.ndim - 1)))
                  for key, value in inputs.items()}
        # Check nonzero recurrent state, actions and caller-supplied stochastic noise.
        for key in ('state', 'belief', 'noise'):
            inputs[key] = torch.randn_like(inputs[key]) * 0.2
        inputs['action'][:, 0] = 1.0
        if observe:
            inputs['is_first'][0] = True
        for name in model.encoder.input_names if observe else []:
            key = 'observation_' + name
            if inputs[key].is_floating_point():
                inputs[key] = torch.randn_like(inputs[key])
            elif inputs[key].dtype == torch.uint8:
                inputs[key] = torch.randint(256, inputs[key].shape, dtype=torch.uint8)
        with torch.no_grad():
            expected = module(*inputs.values())
        if observe:
            inputs['is_first'][0] = False
            with torch.no_grad():
                without_reset = module(*inputs.values())
            for reset_value, ordinary_value in zip(expected, without_reset):
                torch.testing.assert_close(reset_value[1], ordinary_value[1])
            inputs['is_first'][0] = True
        actual = session.run(None, {key: value.numpy() for key, value in inputs.items()})
        for reference, value in zip(expected, actual):
            np.testing.assert_allclose(value, reference.numpy(), rtol=1e-4, atol=1e-5)
        for row in range(2):
            independent = session.run(None, {key: value[row:row + 1].numpy()
                                             for key, value in inputs.items()})
            for batched_value, independent_value in zip(actual, independent):
                np.testing.assert_allclose(batched_value[row:row + 1], independent_value,
                                           rtol=1e-4, atol=1e-5)
        # A second step verifies returned state can be fed into the next call.
        inputs['state'] = expected[0]
        inputs['belief'] = expected[1]
        if observe:
            inputs['is_first'].fill_(False)
        with torch.no_grad():
            expected = module(*inputs.values())
        actual = session.run(None, {key: value.numpy() for key, value in inputs.items()})
        for reference, value in zip(expected, actual):
            np.testing.assert_allclose(value, reference.numpy(), rtol=1e-4, atol=1e-5)
        contract = {'format_version': 1, 'step': label,
                    'inputs': {key: {'shape': ['batch', *value.shape[1:]], 'dtype': str(value.dtype).removeprefix('torch.')}
                               for key, value in inputs.items()},
                    'outputs': {key: {'shape': ['batch', *value.shape[1:]], 'dtype': 'float32'}
                                for key, value in zip(output_names, expected)},
                    'semantics': 'action advances previous state; observe corrects using resulting observation; noise=0 selects means; initialize state/belief to zeros; observe is_first=true assimilates reset observation at zero belief',
                    'targets': model.targets}
        destination.with_suffix('.contract.json').write_text(json.dumps(contract, indent=2) + '\n')
        destinations[label] = destination
    return destinations
