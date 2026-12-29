-- A TLS seed/leaf hub. Only authenticated node connections may route identities.
local TlsServer = require("demi.network.tls.server")
local TlsClient = require("demi.network.tls.client")
local Network = require("demi.network")
local Crypto = require("demi.network.crypto")
local Debug = require("demi.debug")
local Lobbies = require("lobbies")
local Gateway = {}
Gateway.__index = Gateway

local function valid_id(value)
    return type(value) == "string" and #value > 0 and #value <= 32 and value:match("^[%w_-]+$") ~= nil
end

local function packet(kind, payload)
    return Network.encode(kind, payload)
end

function Gateway.new(config)
    assert(valid_id(config.id), "EMPIRE_NODE_ID must contain only letters, numbers, underscores or hyphens")
    if config.seed_host then
        assert(#config.mesh_token >= 16, "Federation requires EMPIRE_MESH_TOKEN (at least 16 characters)")
    end
    local self = setmetatable({
        config = config, clients = {}, origins = {}, nodes = {}, serial = 0,
        elapsed = 0, report_elapsed = 0, reconnect_elapsed = 5, seed_ready = false,
    }, Gateway)
    self.lobbies = Lobbies.new(function(origin, kind, payload)
        self:deliver(origin, kind, payload)
    end)
    return self
end

function Gateway:start()
    assert(TlsServer.listen(self.config.port, self.config.certificate, self.config.key, 64), TlsServer.error())
    Debug.log("EMPIRES_TLS_READY node=" .. self.config.id .. " port=" .. self.config.port)
end

function Gateway:send(client, kind, payload)
    if not TlsServer.send(client, packet(kind, payload)) then
        TlsServer.disconnect(client)
    end
end

function Gateway:upstream(kind, payload)
    if self.seed_ready then
        if TlsClient.send(packet(kind, payload)) then
            return true
        end
        self.seed_ready = false
        TlsClient.disconnect()
    end
    return false
end

function Gateway:deliver(origin, kind, payload)
    local client = self.origins[origin]
    if client then
        self:send(client, kind, payload)
        return
    end
    local node_id = type(origin) == "string" and origin:match("^([^/]+)/")
    local node = node_id and self.nodes[node_id]
    if node then
        self:send(node.client, "mesh_reply", {origin = origin, kind = kind, data = payload})
    elseif self.config.seed_host then
        self:upstream("mesh_reply", {origin = origin, kind = kind, data = payload})
    end
end

function Gateway:directory()
    local nodes = {{id = self.config.id, name = self.config.name, rooms = self.lobbies:list()}}
    for id, node in pairs(self.nodes) do
        nodes[#nodes + 1] = {id = id, name = node.name, rooms = node.rooms or {}}
    end
    table.sort(nodes, function(a, b) return a.id < b.id end)
    return {nodes = nodes}
end

function Gateway:route(origin, destination, request)
    if destination == self.config.id then
        self.lobbies:request(origin, request)
    elseif self.nodes[destination] then
        self:send(self.nodes[destination].client, "mesh_request", {origin = origin, destination = destination, request = request})
    elseif self.config.seed_host then
        if not self:upstream("mesh_request", {origin = origin, destination = destination, request = request}) then
            self:deliver(origin, "error", {message = "Seed node unavailable"})
        end
    else
        self:deliver(origin, "error", {message = "Destination node is offline"})
    end
end

function Gateway:drop_origin(origin)
    self.lobbies:leave(origin)
    for _, node in pairs(self.nodes) do
        node.origins[origin] = nil
        self:send(node.client, "mesh_drop", {origin = origin})
    end
    if self.config.seed_host then
        self:upstream("mesh_drop", {origin = origin})
    end
end

function Gateway:receive(client, message)
    local connection = self.clients[client]
    if not connection or type(message) ~= "table" or type(message.payload) ~= "table" then
        return
    end
    local kind, payload = message.type, message.payload
    if kind == "node_register" and not connection.node then
        local token = self.config.mesh_token
        local node_count = 0
        for _ in pairs(self.nodes) do
            node_count = node_count + 1
        end
        local allowed = not self.config.seed_host and #token >= 16 and valid_id(payload.id)
            and node_count < 7
            and payload.id ~= self.config.id and self.nodes[payload.id] == nil
            and type(payload.token) == "string" and Crypto.secure_equals(token, payload.token)
            and type(payload.name) == "string" and #payload.name <= 48
        if not allowed then
            TlsServer.disconnect(client)
            return
        end
        self.lobbies:leave(connection.origin)
        connection.node = payload.id
        self.nodes[payload.id] = {client = client, name = payload.name, rooms = {}, origins = {}}
        self:send(client, "node_welcome", {id = self.config.id})
        Debug.log("EMPIRES_NODE_REGISTERED " .. payload.id)
        return
    end
    if connection.node then
        local id = connection.node
        local valid_origin = type(payload.origin) == "string" and #payload.origin <= 64
            and payload.origin:sub(1, #id + 1) == id .. "/"
        if kind == "node_report" and type(payload.rooms) == "table" and #payload.rooms <= 16 then
            self.nodes[id].rooms = payload.rooms
        elseif kind == "mesh_request" and valid_origin and type(payload.request) == "table" then
            self.nodes[id].origins[payload.origin] = true
            self:route(payload.origin, payload.destination, payload.request)
        elseif kind == "mesh_directory" and valid_origin then
            self:deliver(payload.origin, "directory", self:directory())
        elseif kind == "mesh_reply" and type(payload.origin) == "string" then
            -- Replies are accepted only from the node currently serving this identity.
            local target_client = self.origins[payload.origin]
            local target = target_client and self.clients[target_client]
            if target and target.destination == id then
                self:deliver(payload.origin, payload.kind, payload.data)
            else
                local target_node = payload.origin:match("^([^/]+)/")
                if target_node and self.nodes[target_node] and target_node ~= id then
                    self:send(self.nodes[target_node].client, "mesh_reply", payload)
                end
            end
        elseif kind == "mesh_drop" and valid_origin then
            self:drop_origin(payload.origin)
        end
        return
    end
    if kind == "directory" then
        if not self.config.seed_host or not self:upstream("mesh_directory", {origin = connection.origin}) then
            self:send(client, "directory", self:directory())
        end
    elseif kind == "request" and type(payload.action) == "string" then
        local destination = payload.node or connection.destination or self.config.id
        if not valid_id(destination) then
            return
        end
        if payload.action == "create" or payload.action == "join" then
            self:drop_origin(connection.origin)
            connection.destination = destination
        elseif connection.destination and destination ~= connection.destination then
            self:send(client, "error", {message = "Leave the current room before changing nodes"})
            return
        end
        self:route(connection.origin, destination, payload)
    end
end

function Gateway:seed_event(event)
    if event.type == "connected" then
        TlsClient.send(packet("node_register", {id = self.config.id, name = self.config.name, token = self.config.mesh_token}))
    elseif event.type == "disconnected" then
        self.seed_ready = false
        -- Routed humans cannot remain ghosts after their gateway disappears.
        local remote = {}
        for origin in pairs(self.lobbies.membership) do
            if not self.origins[origin] then
                remote[#remote + 1] = origin
            end
        end
        for _, origin in ipairs(remote) do
            self.lobbies:leave(origin)
        end
        for client, connection in pairs(self.clients) do
            if connection.destination and connection.destination ~= self.config.id then
                self:send(client, "left", {})
                self:send(client, "error", {message = "Seed connection lost"})
                connection.destination = nil
            end
        end
    elseif event.type == "message" then
        local message = Network.decode(event.message)
        if not message or type(message.payload) ~= "table" then
            return
        end
        local payload = message.payload
        if message.type == "node_welcome" then
            self.seed_ready = true
            Debug.log("EMPIRES_SEED_CONNECTED " .. tostring(payload.id))
        elseif self.seed_ready and message.type == "mesh_request" and type(payload.request) == "table" then
            if payload.destination == self.config.id then
                self.lobbies:request(payload.origin, payload.request)
            end
        elseif self.seed_ready and message.type == "mesh_reply" then
            local client = self.origins[payload.origin]
            if client then
                self:send(client, payload.kind, payload.data)
            end
        elseif self.seed_ready and message.type == "mesh_drop" then
            self.lobbies:leave(payload.origin)
        end
    end
end

function Gateway:update(dt)
    self.elapsed = self.elapsed + dt
    self.report_elapsed = self.report_elapsed + dt
    self.reconnect_elapsed = self.reconnect_elapsed + dt
    if self.config.seed_host then
        if not TlsClient.is_connected() and self.reconnect_elapsed >= 5 then
            self.reconnect_elapsed = 0
            TlsClient.connect(self.config.seed_host, self.config.seed_port, self.config.trust, self.config.server_name)
        end
        for _, event in ipairs(TlsClient.events()) do
            self:seed_event(event)
        end
    end
    for _, event in ipairs(TlsServer.events()) do
        if event.type == "connected" then
            self.serial = self.serial + 1
            local origin = self.config.id .. "/" .. self.serial
            self.clients[event.client_id] = {origin = origin, budget = 32}
            self.origins[origin] = event.client_id
            self:send(event.client_id, "hello", {node = self.config.id, encrypted = true})
        elseif event.type == "disconnected" then
            local connection = self.clients[event.client_id]
            if connection then
                self:drop_origin(connection.origin)
                self.origins[connection.origin] = nil
                if connection.node then
                    local node = self.nodes[connection.node]
                    self.nodes[connection.node] = nil
                    local prefix = connection.node .. "/"
                    local origins = {}
                    for origin in pairs(self.lobbies.membership) do
                        if origin:sub(1, #prefix) == prefix then
                            origins[#origins + 1] = origin
                        end
                    end
                    for origin in pairs(node and node.origins or {}) do
                        origins[#origins + 1] = origin
                    end
                    for _, origin in ipairs(origins) do
                        self:drop_origin(origin)
                    end
                    for client, other in pairs(self.clients) do
                        if other.destination == connection.node then
                            self:send(client, "left", {})
                            self:send(client, "error", {message = "Game node disconnected"})
                            other.destination = nil
                        end
                    end
                end
                self.clients[event.client_id] = nil
            end
        elseif event.type == "message" then
            local connection = self.clients[event.client_id]
            if connection then
                connection.budget = connection.budget - 1
                local maximum = connection.node and 60000 or 4096
                if connection.budget < 0 or #event.message > maximum then
                    TlsServer.disconnect(event.client_id)
                else
                    self:receive(event.client_id, Network.decode(event.message))
                end
            end
        end
    end
    for _, connection in pairs(self.clients) do
        connection.budget = math.min(connection.node and 1024 or 32, connection.budget + dt * (connection.node and 512 or 16))
    end
    if self.report_elapsed >= 0.5 then
        self.report_elapsed = 0
        self:upstream("node_report", {rooms = self.lobbies:list()})
    end
    if self.elapsed >= 0.2 then
        self.elapsed = self.elapsed - 0.2
        self.lobbies:step()
    end
end

return Gateway
