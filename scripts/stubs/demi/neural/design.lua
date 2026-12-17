---@meta
-- Symbolic model authoring. This module does not execute tensor operations.
---@class NeuralGraph
local Graph = {}
---@param name string Stable graph input name.
---@param specification table Input dtype and shape, excluding the batch dimension; {} denotes a scalar.
---@return string reference
function Graph:input(name, specification) end
---@param operation string Backend tensor operation name.
---@param inputs string|string[] Previously declared references.
---@param parameters? table
---@param id? string Stable node ID; generated deterministically when omitted.
---@return string reference
function Graph:op(operation, inputs, parameters, id) end
---@param module string Public torch.nn module name.
---@param kwargs table Constructor keyword arguments, including nested module descriptors.
---@param inputs string|string[] Previously declared references.
---@param id? string
---@return string reference
function Graph:layer(module, kwargs, inputs, id) end
---@param inputs string|string[]
---@param layers table[] Ordered {module, kwargs, id?} descriptors.
---@return string reference
function Graph:sequential(inputs, layers) end
---@param outputs table<string,string> Named output references.
---@return table descriptor Snapshot with format_version, inputs, nodes, outputs.
function Graph:build(outputs) end
local NeuralDesign = {}
---@return NeuralGraph
function NeuralDesign.graph() end
return NeuralDesign
