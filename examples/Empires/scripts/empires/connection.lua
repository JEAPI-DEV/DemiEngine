local Tls = require("demi.network.tls.client")
local Network = require("demi.network")
local Snapshots = require("empires.snapshots")
local Connection = {}
Connection.__index = Connection

function Connection.new(receive)
    return setmetatable({receive = receive, refresh = 0, node = nil, connected = false, snapshots = Snapshots.new()}, Connection)
end

function Connection:connect(host, port)
    Tls.disconnect()
    self.connected = false
    self.node = nil
    self.snapshots = Snapshots.new()
    return Tls.connect(host, port, os.getenv("EMPIRE_TRUST") or "certs/server.crt", os.getenv("EMPIRE_SERVER_NAME") or "localhost")
end

function Connection:send(action, fields)
    local request = fields or {}
    request.action = action
    request.node = request.node or self.node
    if not Tls.is_connected() then
        return false
    end
    return Tls.send(Network.encode("request", request))
end

function Connection:update(dt)
    self.refresh = self.refresh + dt
    for _, event in ipairs(Tls.events()) do
        if event.type == "connected" then
            self.connected = true
            Tls.send(Network.encode("directory", {}))
        elseif event.type == "disconnected" then
            self.connected = false
            self.snapshots = Snapshots.new()
            self.receive("disconnected", {message = Tls.error()})
        elseif event.type == "message" then
            local message = Network.decode(event.message)
            if message and type(message.payload) == "table" then
                if message.type == "snapshot_page" then
                    local state, error = Snapshots.accept(self.snapshots, message.payload)
                    if error then
                        self.connected = false
                        self.snapshots = Snapshots.new()
                        Tls.disconnect()
                        self.receive("disconnected", {message = error})
                    elseif state then
                        self.receive("snapshot", state)
                    end
                else
                    if message.type == "joined" or message.type == "left" then
                        self.snapshots = Snapshots.new()
                    end
                    self.receive(message.type, message.payload)
                end
            end
        end
    end
    if self.connected and self.refresh > 1 then
        self.refresh = 0
        Tls.send(Network.encode("directory", {}))
    end
end

function Connection:disconnect()
    self:send("leave")
    Tls.disconnect()
    self.connected = false
    self.snapshots = Snapshots.new()
end

return Connection
