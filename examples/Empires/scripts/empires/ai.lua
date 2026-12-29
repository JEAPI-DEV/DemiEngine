local Hex = require("empires.hex")
local Catalog = require("empires.catalog")
local Simulation = require("empires.simulation")
local AI = {}

function AI.update(state, map, slot)
    if state.tick % 20 ~= 0 or state.players[slot].defeated then
        return
    end
    local counts, core, builder, camp = {}, nil, nil, nil
    for _, object in ipairs(state.objects) do
        if object.owner == slot then
            counts[object.kind] = (counts[object.kind] or 0) + 1
            if object.kind == "core" then
                core = object
            elseif object.kind == "builder" then
                builder = object
            elseif object.kind == "camp" and object.progress == 0 then
                camp = object
            end
        end
    end
    if not core then
        return
    end
    for _, object in ipairs(state.objects) do
        if object.owner == slot and object.progress > 0 and builder then
            return
        end
    end
    local wanted
    local used, capacity = Simulation.capacity(state, slot)
    if not counts.camp then
        wanted = "camp"
    elseif (counts.farm or 0) < 2 then
        wanted = "farm"
    elseif (counts.house or 0) < Catalog.house.limit and used >= capacity - 1 then
        wanted = "house"
    end
    if wanted and builder and state.players[slot].gold >= Catalog[wanted].cost then
        for distance = 1, 3 do
            for _, tile in ipairs(map.tiles) do
                local resource_matches = not Catalog[wanted].terrain or tile.kind == Catalog[wanted].terrain
                if Hex.distance(tile.q, tile.r, core.q, core.r) == distance and resource_matches then
                    local ok = Simulation.command(state, map, slot, {kind = "build", item = wanted, q = tile.q, r = tile.r})
                    if ok then
                        return
                    end
                end
            end
        end
    end
    if not builder then
        Simulation.command(state, map, slot, {kind = "train", item = "builder", id = core.id})
    elseif camp then
        Simulation.command(state, map, slot, {kind = "train", item = "gunner", id = camp.id})
    end
    if state.tick >= 600 then
        for _, object in ipairs(state.objects) do
            if object.owner == slot and object.kind == "gunner" and (not object.path or #object.path == 0) then
                for _, target in ipairs(Simulation.enemies_by_distance(state, object)) do
                    local accepted = Simulation.command(state, map, slot, {
                        kind = "attack", id = object.id, target = target.id, q = target.q, r = target.r,
                    })
                    if accepted then
                        break
                    end
                end
            end
        end
    end
end

return AI
