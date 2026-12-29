local Hex = require("empires.hex")
local Catalog = require("empires.catalog")
local Construction = {}

local function find(state, id)
    for _, object in ipairs(state.objects) do
        if object.id == id then
            return object
        end
    end
end

local function constructor_kind(site)
    return Catalog[site.kind].naval and "builder_boat" or "builder"
end

local function active_site(state, worker)
    local site = worker.job and find(state, worker.job)
    if site and site.hp > 0 and site.progress > 0 and site.owner == worker.owner
        and worker.kind == constructor_kind(site) then
        return site
    end
end

function Construction.cancel(state, worker, pause)
    worker.job = nil
    worker.work_slot = nil
    worker.work_x = nil
    worker.work_z = nil
    worker.work_q = nil
    worker.work_r = nil
    worker.working = nil
    worker.point_goal = nil
    worker.returning = nil
    if worker.kind == "builder" or worker.kind == "builder_boat" then
        worker.construction_paused = pause == true
    end
end

function Construction.crew(state, site)
    local workers = {}
    for _, worker in ipairs(state.objects) do
        local target = worker.job or worker.work_target
        if target == site.id and worker.hp > 0 and worker.owner == site.owner then
            workers[#workers + 1] = worker
        end
    end
    return workers
end

local function plan(state, map, worker, site, blocked)
    local reserved = {}
    for _, colleague in ipairs(Construction.crew(state, site)) do
        if colleague.id ~= worker.id then
            reserved[colleague.work_slot] = true
        end
    end
    local slots_per_side = worker.kind == "builder_boat" and 1 or 2
    local shortest, work_q, work_r, work_slot, work_angle
    for side, direction in ipairs(Hex.directions) do
        local q, r = site.q + direction[1], site.r + direction[2]
        local naval = worker.kind == "builder_boat"
        local reachable_edge = Hex.can_step(map, site.q, site.r, q, r, naval)
        local path = reachable_edge and Hex.path(map, worker.q, worker.r, q, r, blocked, naval)
        for position = 1, slots_per_side do
            local slot = (side - 1) * slots_per_side + position
            if not reserved[slot] and path and (not shortest or #path < #shortest) then
                shortest, work_q, work_r, work_slot = path, q, r, slot
                work_angle = slots_per_side == 1 and 0 or (position == 1 and -0.22 or 0.22)
            end
        end
    end
    if not shortest then
        return false
    end
    local center_x, center_z = Hex.world(site.q, site.r)
    local edge_x, edge_z = Hex.world(work_q, work_r)
    local dx, dz = edge_x - center_x, edge_z - center_z
    local length = math.sqrt(dx * dx + dz * dz)
    -- All structures use a normalized 2.25 m footprint. Land workers stand
    -- just outside it; the larger Builder Boat needs a wider berth.
    local radius = worker.kind == "builder_boat" and 2.35 or 1.55
    local cosine, sine = math.cos(work_angle), math.sin(work_angle)
    Construction.cancel(state, worker, false)
    worker.job = site.id
    worker.work_slot = work_slot
    worker.work_q, worker.work_r = work_q, work_r
    worker.work_x = center_x + (dx * cosine - dz * sine) / length * radius
    worker.work_z = center_z + (dx * sine + dz * cosine) / length * radius
    worker.path = shortest
    worker.move_progress = nil
    return true
end

function Construction.assign(state, map, site, blocked, deliberate, preferred)
    if preferred and active_site(state, preferred) == site then
        return true
    end
    local candidates = {}
    for _, worker in ipairs(state.objects) do
        local eligible = worker.owner == site.owner and worker.kind == constructor_kind(site) and worker.hp > 0
        local available = not active_site(state, worker) and (not worker.path or #worker.path == 0)
        if preferred and deliberate and worker.id == preferred.id then
            available = true
        end
        local requested = not preferred or worker.id == preferred.id
        local unpaused = deliberate or not worker.construction_paused
        local nearby = preferred or Hex.distance(worker.q, worker.r, site.q, site.r) <= 4
        if eligible and available and requested and unpaused and nearby then
            candidates[#candidates + 1] = worker
        end
    end
    table.sort(candidates, function(left, right)
        local left_distance = Hex.distance(left.q, left.r, site.q, site.r)
        local right_distance = Hex.distance(right.q, right.r, site.q, site.r)
        return left_distance < right_distance or (left_distance == right_distance and left.id < right.id)
    end)
    local assigned = false
    for _, worker in ipairs(candidates) do
        if plan(state, map, worker, site, blocked) then
            assigned = true
        end
    end
    return assigned
end

local function approach(worker, x, z, distance_per_tick)
    local dx, dz = x - worker.x, z - worker.z
    local distance = math.sqrt(dx * dx + dz * dz)
    if distance <= distance_per_tick then
        worker.x, worker.z = x, z
        return true
    end
    worker.x = worker.x + dx / distance * distance_per_tick
    worker.z = worker.z + dz / distance * distance_per_tick
    return false
end

function Construction.update_worker(state, map, worker, blocked, moved)
    if worker.returning then
        if not moved and approach(worker, worker.point_goal.x, worker.point_goal.z,
            math.sqrt(3) * Hex.size / Catalog[worker.kind].speed) then
            worker.returning = nil
            worker.point_goal = nil
        end
        return
    end
    if not worker.job then
        return
    end
    local site = active_site(state, worker)
    if not site then
        Construction.cancel(state, worker, false)
        worker.path = nil
        return
    end
    worker.working = nil
    if worker.path and #worker.path > 0 then
        return
    end
    local work_cell_blocked = blocked[Hex.key(worker.work_q, worker.work_r)]
    if worker.q ~= worker.work_q or worker.r ~= worker.work_r or work_cell_blocked then
        if not plan(state, map, worker, site, blocked) then
            Construction.cancel(state, worker, false)
        end
        return
    end
    if not moved and approach(worker, worker.work_x, worker.work_z,
        math.sqrt(3) * Hex.size / Catalog[worker.kind].speed) then
        worker.working = true
    end
end

function Construction.advance(state, map, blocked)
    for _, site in ipairs(state.objects) do
        if site.hp > 0 and site.progress > 0 then
            local workers = Construction.crew(state, site)
            local working = 0
            for _, worker in ipairs(workers) do
                if worker.working then
                    working = working + 1
                end
            end
            site.progress = math.max(0, site.progress - working)
            if site.progress == 0 then
                for _, worker in ipairs(workers) do
                    Construction.cancel(state, worker, false)
                    worker.path = nil
                    local x, z = Hex.world(worker.q, worker.r)
                    worker.point_goal = {x = x, z = z}
                    worker.returning = true
                end
            elseif state.tick % 5 == 0 then
                Construction.assign(state, map, site, blocked, false)
            end
        end
    end
end

return Construction
