"""Adapt raw native observations to project-authored graph features."""

import torch
from stable_baselines3.common.torch_layers import BaseFeaturesExtractor
from .graph import TensorGraph


class GraphFeatures(BaseFeaturesExtractor):
    def __init__(self, observation_space, graph):
        network = TensorGraph(graph)
        with torch.no_grad():
            features = network(network.example_inputs())["features"]
        if features.ndim != 2:
            raise ValueError("Policy graph features must have shape [batch, features]")
        super().__init__(observation_space, features_dim=features.shape[1])
        self.graph = network

    def forward(self, observations):
        raw = {}
        for spec in self.graph.input_specs:
            value = observations[spec["name"]]
            # SB3 transposes image spaces before the policy sees observations.
            # Restore the authored layout; the graph owns all dtype conversion.
            shape = spec["shape"]
            if not shape:
                # SB3 stores Discrete observations with an extra singleton axis.
                value = value.reshape(-1)
            if len(shape) == 3 and tuple(value.shape[1:]) != tuple(shape):
                value = value.permute(0, 2, 3, 1)
            raw[spec["name"]] = value
        return self.graph(raw)["features"]
