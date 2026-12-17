---@meta
-- Native module: require("demi.camera2d"). Annotations only.

---@class CameraImage2D
local Image = {}
---Contiguous HWC RGB8, top-left origin; binary-safe string, exactly width*height*3 bytes.
---@return string pixels
function Image:bytes() end
---@return integer
function Image:width() end
---@return integer
function Image:height() end
---Fixed simulation tick actually rendered, rather than request or GPU completion time.
---@return integer
function Image:tick() end

---@class CameraCapture2DRequest
local Request = {}
---@return boolean complete Includes failure and cancellation.
function Request:done() end
---Returns nil,nil while pending. Completed images remain readable while referenced.
---@return CameraImage2D|nil image
---@return string|nil error
function Request:result() end
---Cancels delivery; an already queued GPU read may finish before the host accepts another capture.
function Request:cancel() end

---@class Camera2DService
local Camera2D = {}
---Queues a world-only capture on the existing graphics host; HUD and debug are excluded.
---Fog remains visible. Numeric headless hosts return nil,error. Only one request may be pending per host.
---Dropping the request cancels it on collection. Camera must be enabled with a resolvable Transform2D.
---@param entity_id string
---@param width? integer Default 64. Positive, at most 65535 and within device limits.
---@param height? integer Default 64. Positive, at most 65535 and within device limits.
---@return CameraCapture2DRequest|nil request
---@return string|nil error
function Camera2D.capture(entity_id, width, height) end

return Camera2D
