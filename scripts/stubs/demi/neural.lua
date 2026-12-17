---@meta

---@class NeuralTensor
local Tensor = {}
---@return string
function Tensor:dtype() end
---@return integer[]
function Tensor:shape() end
---@return string provider
function Tensor:device() end
---@return integer
function Tensor:byte_count() end
---Packed native tensor bytes. Device tensors require explicit readback first.
---@return string
function Tensor:bytes() end
---@return NeuralTensor
function Tensor:readback() end

---@class NeuralModel
local Model = {}
---Named input/output specifications; -1 dimensions are dynamic.
---@return table
function Model:signature() end
---Provider selection is fixed at model asset load; never retried by submit.
---@return table
function Model:execution_info() end
---@param tensor NeuralTensor
---@return NeuralTensor
function Model:upload(tensor) end

---@class NeuralRequest
local Request = {}
---@return boolean
function Request:done() end
---Returns nil,nil while pending. Cancelled or stale epochs return nil,error.
---Recurrent state is explicit: pass returned state tensors in the next inputs.
---@return table<string, NeuralTensor>? outputs
---@return string? error
function Request:result() end
function Request:cancel() end
---@return table tag
function Request:tag() end
---Worker wall time, including backend synchronization; not GPU timestamps.
---Cancellation can complete logically before execution_complete becomes true.
---@return {queue_ms: number, execution_ms: number, execution_complete: boolean}
function Request:timing() end

local Neural = {}
---Immutable owned tensor from packed bytes, with an exact byte-size check.
---@param dtype 'float32'|'int64'|'uint8'|'bool'
---@param shape integer[]
---@param bytes string
---@return NeuralTensor? tensor
---@return string? error
function Neural.tensor(dtype, shape, bytes) end
---Look up a resident NeuralModel asset loaded through demi.assets.
---@param asset_id string
---@return NeuralModel? model
---@return string? error
function Neural.model(asset_id) end
---@return integer
function Neural.epoch() end
---Asynchronous bounded inference; collecting a request cancels unfinished work.
---@param model NeuralModel
---@param inputs table<string, NeuralTensor>
---@param outputs? string[] Named outputs; omitted requests all outputs.
---@param tag? {epoch: integer?, sequence: integer?, label: string?}
---@return NeuralRequest? request
---@return string? error
function Neural.submit(model, inputs, outputs, tag) end
return Neural
