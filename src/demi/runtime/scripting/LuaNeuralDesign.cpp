#include "demi/runtime/scripting/LuaNeuralDesign.h"
extern "C" {
#include <lauxlib.h>
#include <lua.h>
}
#include <stdexcept>

namespace demi::runtime {
namespace {
// Symbolic authoring only: tensor execution belongs to the compute backend.
constexpr const char *source = R"lua(
local Design = {}
local Graph = {}
Graph.__index = Graph

local function name(value, label)
    assert(type(value) == 'string' and value ~= '', label .. ' must be a nonempty string')
    return value
end

local function copy(value, visiting)
    local kind = type(value)
    assert(kind == 'table' or kind == 'string' or kind == 'number' or kind == 'boolean',
           'descriptors contain only serializable values')
    if kind == 'number' then
        assert(value == value and value ~= math.huge and value ~= -math.huge,
               'descriptor numbers must be finite')
    end
    if kind ~= 'table' then
        return value
    end
    visiting = visiting or {}
    assert(not visiting[value], 'descriptor tables must not contain cycles')
    visiting[value] = true
    local result = {}
    for key, child in pairs(value) do
        assert(type(key) == 'string' or (type(key) == 'number' and key >= 1 and key % 1 == 0),
               'descriptor keys must be strings or positive integer indices')
        result[key] = copy(child, visiting)
    end
    visiting[value] = nil
    return result
end

function Design.graph()
    return setmetatable({inputs = {}, nodes = {}, references = {}, next_id = 1}, Graph)
end

function Graph:claim(id)
    name(id, 'reference')
    assert(not self.references[id], 'duplicate graph reference: ' .. id)
    self.references[id] = true
    return id
end

function Graph:input(id, specification)
    assert(type(specification) == 'table', 'input specification must be a table')
    local input = copy(specification)
    input.name = name(id, 'input name')
    name(input.dtype, 'input dtype')
    assert(type(input.shape) == 'table', 'input shape must be a table')
    for _, dimension in ipairs(input.shape) do
        assert(type(dimension) == 'number' and dimension > 0 and dimension % 1 == 0,
               'input dimensions must be positive integers')
    end
    self:claim(id)
    self.inputs[#self.inputs + 1] = input
    return id
end

function Graph:resolve(inputs)
    if type(inputs) == 'string' then
        inputs = {inputs}
    end
    assert(type(inputs) == 'table' and #inputs > 0, 'node inputs must be nonempty')
    local result = {}
    for index, reference in ipairs(inputs) do
        assert(type(reference) == 'string' and self.references[reference],
               'unknown graph reference: ' .. tostring(reference))
        result[index] = reference
    end
    return result
end

function Graph:add(node, inputs, id)
    node.inputs = self:resolve(inputs)
    if id == nil then
        repeat
            id = 'node_' .. self.next_id
            self.next_id = self.next_id + 1
        until not self.references[id]
    end
    node.id = self:claim(id)
    self.nodes[#self.nodes + 1] = node
    return id
end

function Graph:op(operation, inputs, parameters, id)
    return self:add({op = name(operation, 'operation'), params = copy(parameters or {})}, inputs, id)
end

function Graph:layer(module, kwargs, inputs, id)
    return self:add({module = name(module, 'module'), kwargs = copy(kwargs or {})}, inputs, id)
end

function Graph:sequential(inputs, layers)
    assert(type(layers) == 'table', 'sequential layers must be a table')
    local output = inputs
    for _, layer in ipairs(layers) do
        assert(type(layer) == 'table', 'each sequential layer must be a table')
        output = self:layer(layer.module, layer.kwargs, output, layer.id)
    end
    return output
end

function Graph:build(outputs)
    assert(type(outputs) == 'table', 'outputs must be a named table')
    local count = 0
    for output, reference in pairs(outputs) do
        name(output, 'output name')
        assert(type(reference) == 'string' and self.references[reference],
               'unknown graph output: ' .. tostring(reference))
        count = count + 1
    end
    assert(count > 0, 'graph needs at least one output')
    assert(#self.inputs > 0, 'graph needs at least one input')
    return copy({format_version = 1, inputs = self.inputs, nodes = self.nodes, outputs = outputs})
end

return Design
)lua";
} // namespace
void installLuaNeuralDesign(lua_State *state) {
  if (luaL_loadstring(state, source) != LUA_OK ||
      lua_pcall(state, 0, 1, 0) != LUA_OK) {
    const std::string message = lua_tostring(state, -1);
    lua_pop(state, 1);
    throw std::runtime_error(message);
  }
  lua_setglobal(state, "NeuralDesign");
}
} // namespace demi::runtime
