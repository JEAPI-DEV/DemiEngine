local Crypto = require("demi.network.crypto")
local Data = require("demi.data")
local Hex = require("empires.hex")
local Maps = require("empires.maps")
local Simulation = require("empires.simulation")
local Snapshots = require("empires.snapshots")
local AI = require("empires.ai")
local Lobbies = {}
Lobbies.__index = Lobbies

local function text(value, maximum)
    return type(value) == "string" and #value <= maximum and not value:find("[%c]")
end

function Lobbies.new(send)
    return setmetatable({ rooms = {}, membership = {}, next_room = 1, send = send }, Lobbies)
end

function Lobbies:summary(room)
    local names = Data.array()
    for slot = 1, Simulation.max_players do
        local member = room.members[slot]
        if member then
            names[#names + 1] = {slot = slot, name = member.name}
        end
    end
    return {id = room.id, name = room.name, map_seed = room.seed, map_name = Maps.definition(room.seed).name,
        players = names, started = room.state ~= nil, private = room.password ~= nil}
end

function Lobbies:list()
    local result = Data.array()
    for _, room in pairs(self.rooms) do
        local summary = self:summary(room)
        summary.player_count = #summary.players
        summary.players = nil
        result[#result + 1] = summary
    end
    table.sort(result, function(a, b) return a.id < b.id end)
    return result
end

function Lobbies:broadcast(room, kind, payload)
    if kind == "snapshot" then
        for _, page in ipairs(Snapshots.pages(payload)) do
            page.objects = Data.array(page.objects)
            for _, member in pairs(room.members) do
                self.send(member.origin, "snapshot_page", page)
            end
        end
        return
    end
    for _, member in pairs(room.members) do
        self.send(member.origin, kind, payload)
    end
end

function Lobbies:leave(origin)
    local room = self.rooms[self.membership[origin]]
    self.membership[origin] = nil
    if not room then
        return
    end
    for slot, member in pairs(room.members) do
        if member.origin == origin then
            room.members[slot] = nil
            if room.state then
                -- Disconnected seats become AI; ownership cannot be reclaimed by another client.
                room.bots[slot] = true
                room.state.players[slot].is_ai = true
                room.state.players[slot].name = member.name .. " (AI)"
            end
        end
    end
    if next(room.members) == nil then
        self.rooms[room.id] = nil
    else
        if room.host == origin then
            for slot = 1, Simulation.max_players do
                if room.members[slot] then
                    room.host = room.members[slot].origin
                    break
                end
            end
        end
        self:broadcast(room, "room", self:summary(room))
    end
end

function Lobbies:request(origin, request)
    local action = request.action
    if action == "leave" then
        self:leave(origin)
        self.send(origin, "left", {})
        return
    end
    if action == "create" then
        local seed = request.map_seed == nil and 1001 or request.map_seed
        if not Maps.definition(seed) then
            self.send(origin, "error", {message = "Choose an available map"})
            return
        end
        if not text(request.name, 32) or request.name == "" or not text(request.password or "", 64) then
            self.send(origin, "error", {message = "Use a room name up to 32 characters"})
            return
        end
        local count = 0
        for _ in pairs(self.rooms) do
            count = count + 1
        end
        if count >= 16 then
            self.send(origin, "error", {message = "Node room limit reached"})
            return
        end
        self:leave(origin)
        local id = tostring(self.next_room)
        self.next_room = self.next_room + 1
        local salt = Crypto.random_token(16)
        local password
        if request.password and request.password ~= "" then
            password = Crypto.password_hash(request.password, salt)
        end
        self.rooms[id] = {id = id, name = request.name, seed = seed, salt = salt, password = password, members = {}, bots = {}, host = origin}
        request.room = id
    end
    if action == "join" or action == "create" then
        local room = self.rooms[request.room]
        if not room or room.state or not text(request.player or "", 24) then
            self.send(origin, "error", {message = "Room unavailable or invalid player name"})
            return
        end
        if room.password then
            if not text(request.password or "", 64) or not Crypto.secure_equals(room.password, Crypto.password_hash(request.password or "", room.salt)) then
                self.send(origin, "error", {message = "Incorrect password"})
                return
            end
        end
        local slot
        for candidate = 1, Simulation.max_players do
            if not room.members[candidate] then
                slot = candidate
                break
            end
        end
        if not slot then
            self.send(origin, "error", {message = "Room is full"})
            return
        end
        if action ~= "create" then
            self:leave(origin)
        end
        room.members[slot] = {origin = origin, name = request.player ~= "" and request.player or "Commander"}
        self.membership[origin] = room.id
        self.send(origin, "joined", {room = room.id, slot = slot, host = room.host == origin})
        self:broadcast(room, "room", self:summary(room))
        return
    end
    local room = self.rooms[self.membership[origin]]
    if not room then
        self.send(origin, "error", {message = "Join a room first"})
        return
    end
    if action == "start" then
        if room.host ~= origin or room.state then
            self.send(origin, "error", {message = "Only the room host may start"})
            return
        end
        local count = Simulation.max_players
        room.map = Hex.map(room.seed)
        room.state = Simulation.new(room.seed, count)
        for slot = 1, count do
            local member = room.members[slot]
            room.bots[slot] = member == nil
            room.state.players[slot].is_ai = member == nil
            room.state.players[slot].name = member and member.name or "Frontier AI"
        end
        self:broadcast(room, "snapshot", Simulation.snapshot(room.state))
    elseif action == "command" and room.state then
        local slot
        for candidate, member in pairs(room.members) do
            if member.origin == origin then
                slot = candidate
                break
            end
        end
        local ok, message = Simulation.command(room.state, room.map, slot, request.command)
        self.send(origin, "order", {ok = ok, message = message,
            command_kind = type(request.command) == "table" and request.command.kind or nil})
    end
end

function Lobbies:step()
    for _, room in pairs(self.rooms) do
        if room.state then
            for slot = 1, #room.state.players do
                local enabled = room.bots[slot]
                if enabled then
                    AI.update(room.state, room.map, slot)
                end
            end
            Simulation.step(room.state, room.map)
            self:broadcast(room, "snapshot", Simulation.snapshot(room.state))
        end
    end
end

return Lobbies
