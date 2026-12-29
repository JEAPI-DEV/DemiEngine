local Gateway = require("gateway")
local Application = require("demi.application")
local Debug = require("demi.debug")
local Server = {}

local function port(name, fallback)
    local value = tonumber(os.getenv(name) or fallback)
    assert(value and value % 1 == 0 and value > 0 and value <= 65535, "Invalid " .. name)
    return value
end

local function start_gateway()
    local certificate = os.getenv("EMPIRE_CERT") or "certs/server.crt"
    local gateway = Gateway.new({
        id = os.getenv("EMPIRE_NODE_ID") or "standalone",
        name = os.getenv("EMPIRE_NODE_NAME") or "Frontier node",
        port = port("EMPIRE_LOBBY_PORT", 39430),
        certificate = certificate,
        key = os.getenv("EMPIRE_KEY") or "certs/server.key",
        trust = os.getenv("EMPIRE_TRUST") or certificate,
        server_name = os.getenv("EMPIRE_SERVER_NAME") or "localhost",
        mesh_token = os.getenv("EMPIRE_MESH_TOKEN") or "",
        seed_host = os.getenv("EMPIRE_SEED_HOST"),
        seed_port = port("EMPIRE_SEED_PORT", 39430),
    })
    gateway:start()
    return gateway
end

function Server:on_start()
    Application.set_max_fps(60)
    local ok, gateway = pcall(start_gateway)
    if not ok then
        Debug.log("Empires server startup failed: " .. tostring(gateway))
        Application.quit()
        return
    end
    self.gateway = gateway
end

function Server:on_update(dt)
    if self.gateway then
        self.gateway:update(dt)
    end
end

return Server
