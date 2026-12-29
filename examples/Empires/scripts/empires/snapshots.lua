-- A complete six-player world can exceed one TLS frame. Pages are bounded and
-- only become a visible state after every page of the same tick has arrived.
local Simulation = require("empires.simulation")
local Maps = require("empires.maps")
local Snapshots = {page_size = 64}
local largest_map = 0
for _, definition in ipairs(Maps.definitions) do
    largest_map = math.max(largest_map, 1 + 3 * definition.radius * (definition.radius + 1))
end
-- At most one structure occupies a tile. The transport bound therefore follows
-- finite map space, independently of individual building balance caps.
Snapshots.max_objects = largest_map + Simulation.max_players * Simulation.max_units
-- A route-heavy actor may start its own page, in addition to the base roster.
Snapshots.max_pages = math.ceil(Snapshots.max_objects / Snapshots.page_size)
    + Simulation.max_players * Simulation.max_units

local function integer(value, minimum, maximum)
    return type(value) == "number" and value % 1 == 0 and value >= minimum and value <= maximum
end

function Snapshots.pages(state)
    assert(#state.objects <= Snapshots.max_objects, "Snapshot exceeds the bounded roster")
    local pages = {}
    local objects, route_bytes = {}, 0
    local function finish_page()
        pages[#pages + 1] = {format_version = state.format_version, seed = state.seed, tick = state.tick,
            winner = state.winner, players = state.players, objects = objects}
        objects, route_bytes = {}, 0
    end
    for _, object in ipairs(state.objects) do
        local size = object.ai_route and #object.ai_route or 0
        assert(size <= largest_map, "AI route exceeds map bounds")
        -- Reserve most of the TLS frame for the existing actor/player fields.
        if #objects >= Snapshots.page_size or route_bytes + size > 16000 then
            finish_page()
        end
        objects[#objects + 1] = object
        route_bytes = route_bytes + size
    end
    if #objects > 0 or #pages == 0 then
        finish_page()
    end
    for index, page in ipairs(pages) do
        page.part, page.parts = index, #pages
    end
    return pages
end

function Snapshots.new()
    return {tick = -1}
end

function Snapshots.accept(assembler, page)
    local valid = type(page) == "table" and page.format_version == 1
        and integer(page.tick, 0, 1000000000) and integer(page.seed, 1, 1000000000)
        and integer(page.parts, 1, Snapshots.max_pages) and integer(page.part, 1, page.parts)
        and integer(page.winner, 0, Simulation.max_players)
        and type(page.players) == "table" and #page.players >= 2 and #page.players <= Simulation.max_players
        and type(page.objects) == "table" and #page.objects <= Snapshots.page_size
    if not valid then
        assembler.pending = nil
        return nil, "Invalid snapshot page"
    end
    if page.tick <= assembler.tick then
        return nil
    end
    local pending = assembler.pending
    if pending and page.tick < pending.tick then
        return nil
    end
    if not pending or pending.tick ~= page.tick then
        pending = {tick = page.tick, seed = page.seed, parts = page.parts, winner = page.winner,
            players = page.players, pages = {}, received = 0, actors = 0}
        assembler.pending = pending
    end
    if pending.seed ~= page.seed or pending.parts ~= page.parts or pending.winner ~= page.winner
        or #pending.players ~= #page.players then
        assembler.pending = nil
        return nil, "Mismatched snapshot pages"
    end
    if pending.pages[page.part] then
        return nil
    end
    if pending.actors + #page.objects > Snapshots.max_objects then
        assembler.pending = nil
        return nil, "Snapshot exceeds the bounded roster"
    end
    for _, object in ipairs(page.objects) do
        local route = type(object) == "table" and object.ai_route
        if route and (type(route) ~= "string" or #route > largest_map or route:find("[^0-5]")) then
            assembler.pending = nil
            return nil, "Invalid AI route"
        end
    end
    pending.actors = pending.actors + #page.objects
    pending.pages[page.part] = page.objects
    pending.received = pending.received + 1
    if pending.received ~= pending.parts then
        return nil
    end
    local objects, seen = {}, {}
    for index = 1, pending.parts do
        for _, object in ipairs(pending.pages[index]) do
            if type(object) ~= "table" or not integer(object.id, 1, 1000000000) or seen[object.id] then
                assembler.pending = nil
                return nil, "Invalid snapshot actor identity"
            end
            seen[object.id] = true
            objects[#objects + 1] = object
        end
    end
    assembler.tick = pending.tick
    assembler.pending = nil
    return {format_version = 1, seed = pending.seed, tick = pending.tick,
        winner = pending.winner, players = pending.players, objects = objects}
end

return Snapshots
