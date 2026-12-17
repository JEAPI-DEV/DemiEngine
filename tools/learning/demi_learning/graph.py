"""Compile project-authored tensor graphs using registered PyTorch modules."""

import copy

import torch
from torch import nn


DTYPES = {"float32": torch.float32, "float64": torch.float64,
          "uint8": torch.uint8, "int64": torch.int64, "int32": torch.int32,
          "bool": torch.bool}


def module_type(name):
    """Resolve a stock module without importing or evaluating project code."""
    if not isinstance(name, str) or name.startswith("_") or "." in name:
        raise ValueError(f"Invalid PyTorch module name: {name!r}")
    candidate = getattr(nn, name, None)
    if not isinstance(candidate, type) or not issubclass(candidate, nn.Module):
        raise ValueError(f"Unknown PyTorch module: {name}")
    return candidate


def module_argument(value):
    """Construct nested stock modules while retaining ordinary argument values."""
    if isinstance(value, dict):
        if "module" in value:
            if set(value) - {"module", "kwargs"}:
                raise ValueError("Nested module descriptors accept only module and kwargs")
            keywords = {key: module_argument(argument)
                        for key, argument in value.get("kwargs", {}).items()}
            return module_type(value["module"])(**keywords)
        return {key: module_argument(argument) for key, argument in value.items()}
    if isinstance(value, list):
        return [module_argument(argument) for argument in value]
    return value


class TensorGraph(nn.Module):
    """A topologically ordered DAG; tuple outputs support recurrent modules."""

    def __init__(self, specification):
        super().__init__()
        self.specification = copy.deepcopy(specification)
        specification = self.specification
        if specification.get("format_version") != 1:
            raise ValueError("Tensor graph requires format_version 1")
        self.input_specs = specification["inputs"]
        for item in self.input_specs:
            if item["shape"] == {}:
                item["shape"] = []
            shape = item["shape"]
            if not isinstance(shape, list) or any(type(size) is not int or size <= 0 for size in shape):
                raise ValueError("Graph input shapes must be arrays of positive dimensions, or empty for a scalar")
            if item["dtype"] not in DTYPES:
                raise ValueError(f"Unknown graph input dtype: {item['dtype']}")
        self.input_names = [item["name"] for item in self.input_specs]
        known = set(self.input_names)
        if len(known) != len(self.input_names):
            raise ValueError("Duplicate graph input")
        self.layers = nn.ModuleDict()
        self.nodes = specification["nodes"]
        for node in self.nodes:
            identifier = node["id"]
            if identifier in known or "." in identifier:
                raise ValueError(f"Invalid or duplicate graph node: {identifier}")
            if not set(node["inputs"]).issubset(known):
                raise ValueError(f"Graph node {identifier} references a missing or later value")
            if "module" in node:
                self.layers[identifier] = module_argument({"module": node["module"], "kwargs": node.get("kwargs", {})})
            elif node.get("op") not in {"permute", "float", "cast", "scale", "concat",
                                         "add", "multiply", "flatten", "select", "reshape",
                                         "mean", "unsqueeze", "squeeze"}:
                raise ValueError(f"Unknown graph operation: {node.get('op')}")
            known.add(identifier)
        self.output_refs = specification["outputs"]
        if not self.output_refs or not set(self.output_refs.values()).issubset(known):
            raise ValueError("Graph output references a missing value")

    def example_inputs(self):
        return {item["name"]: torch.zeros((1, *item["shape"]),
                dtype=DTYPES[item["dtype"]]) for item in self.input_specs}

    def forward(self, inputs):
        values = dict(inputs)
        for node in self.nodes:
            arguments = [values[name] for name in node["inputs"]]
            if "module" in node:
                result = self.layers[node["id"]](*arguments)
            else:
                result = self._operation(node["op"], arguments, node.get("params", {}))
            values[node["id"]] = result
        return {name: values[reference] for name, reference in self.output_refs.items()}

    @staticmethod
    def _operation(operation, arguments, params):
        value = arguments[0]
        if operation == "permute":
            return value.permute(*params["dims"])
        if operation == "float":
            return value.float()
        if operation == "cast":
            return value.to(dtype=DTYPES[params["dtype"]])
        if operation == "scale":
            return value * params.get("factor", 1.0) + params.get("offset", 0.0)
        if operation == "concat":
            return torch.cat(arguments, dim=params.get("dim", 1))
        if operation == "add":
            return value + arguments[1]
        if operation == "multiply":
            return value * arguments[1]
        if operation == "flatten":
            return torch.flatten(value, params.get("start_dim", 1), params.get("end_dim", -1))
        if operation == "select":
            return value[params["index"]]
        if operation == "reshape":
            return value.reshape(*params["shape"])
        if operation == "mean":
            return value.mean(dim=params["dim"], keepdim=params.get("keepdim", False))
        if operation == "unsqueeze":
            return value.unsqueeze(params["dim"])
        if operation == "squeeze":
            return value.squeeze(params["dim"])
        raise ValueError(f"Unknown graph operation: {operation}")
