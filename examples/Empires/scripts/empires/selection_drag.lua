-- A left press is a click until it moves past a small screen-space threshold.
-- HUD-owned presses remain ignored until release, even if the HUD later hides.
local Drag = {}

function Drag.new()
    return {}
end

function Drag.cancel(pointer)
    if pointer.active then
        pointer.active.ignored = true
    end
end

function Drag.update(pointer, down, x, y, allowed, threshold)
    local active = pointer.active
    if down and not active then
        pointer.active = {start_x = x, start_y = y, x = x, y = y, ignored = not allowed}
        return nil
    end
    if not active then
        return nil
    end
    active.x, active.y = x, y
    if not allowed then
        active.ignored = true
    end
    local distance_squared = (x - active.start_x) ^ 2 + (y - active.start_y) ^ 2
    active.dragging = active.dragging or distance_squared >= threshold * threshold
    if not down then
        pointer.active = nil
        if active.ignored then
            return nil
        end
        return {kind = active.dragging and "box" or "click", x = x, y = y,
            left = math.min(active.start_x, x), top = math.min(active.start_y, y),
            right = math.max(active.start_x, x), bottom = math.max(active.start_y, y)}
    end
    if not active.ignored and active.dragging then
        return {kind = "drag", left = math.min(active.start_x, x), top = math.min(active.start_y, y),
            right = math.max(active.start_x, x), bottom = math.max(active.start_y, y)}
    end
end

return Drag
