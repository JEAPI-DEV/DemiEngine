local Entity = require("demi.entity")
local Transform = require("demi.transform3d")
local Mesh = require("demi.mesh.procedural")
local Hex = require("empires.hex")
local Catalog = require("empires.catalog")
local Feedback = {}
Feedback.__index = Feedback

function Feedback.new(map, generation)
    local base = "feedback/" .. generation
    return setmetatable({map = map, base = base, prefix = base .. "/0", revision = 0,
        commands = 0, routes = {}}, Feedback)
end

function Feedback:command(x, y, z)
    if self.marker then
        Entity.destroy(self.marker.id)
    end
    self.commands = self.commands + 1
    local id = self.prefix .. "/destination/" .. self.commands
    assert(Entity.create(id, {components = {
        Transform3D = {},
        MeshRenderer = {shape = "sphere", color = {0.06, 0.62, 1, 1}, casts_shadows = false},
    }}))
    Transform.set_position(id, x, y, z)
    Transform.set_scale(id, 0.7, 0.035, 0.7)
    self.marker = {id = id, remaining = 1.1}
end

function Feedback:update(dt)
    if not self.marker then
        return
    end
    self.marker.remaining = self.marker.remaining - dt
    if self.marker.remaining <= 0 then
        Entity.destroy(self.marker.id)
        self.marker = nil
        return
    end
    local radius = 0.7 + (1.1 - self.marker.remaining) * 0.4
    Transform.set_scale(self.marker.id, radius, 0.035, radius)
end

local function add_segment(builder, ax, ay, az, bx, by, bz)
    local dx, dz = bx - ax, bz - az
    local length = math.sqrt(dx * dx + dz * dz)
    if length < 0.001 then
        return
    end
    local px, pz = dz / length * 0.045, -dx / length * 0.045
    builder:add_quad(0, 1, 0,
        ax - px, ay, az - pz, 0, 0,
        bx - px, by, bz - pz, 0, 1,
        bx + px, by, bz + pz, 1, 1,
        ax + px, ay, az + pz, 1, 0)
end

function Feedback:route(object, encoded)
    local id = self.prefix .. "/route/" .. object.id
    local previous = self.routes[id]
    if previous and previous.encoded == encoded and previous.q == object.q and previous.r == object.r
        and previous.x == object.x and previous.y == object.y and previous.z == object.z
        and Entity.exists(id) then
        return id
    end
    local steps = Hex.decode_route(self.map, object.q, object.r, encoded)
    if not steps or #steps < 2 then
        return nil
    end
    -- One ribbon per actor, updated only when its simulation position/route
    -- changes, avoids both per-frame uploads and an entity for every step.
    if not Entity.exists(id) then
        assert(Entity.create(id, {components = {Transform3D = {}, MeshRenderer = {}}}))
    end
    local builder = Mesh.create((#steps - 1) * 6)
    local ax, az = object.x, object.z
    if not ax then
        ax, az = Hex.world(object.q, object.r)
    end
    local naval = Catalog[object.kind].naval
    local ay = (object.y or Hex.surface(self.map, object.q, object.r, naval)) + 0.13
    for index = 2, #steps do
        local step = steps[index]
        local bx, bz = Hex.world(step.q, step.r)
        local by = Hex.surface(self.map, step.q, step.r, naval) + 0.13
        add_segment(builder, ax, ay, az, bx, by, bz)
        ax, ay, az = bx, by, bz
    end
    assert(Mesh.apply(id, builder))
    Entity.set_field(id, "MeshRenderer", "color", {0.13, 1, 0.2, 1})
    Entity.set_field(id, "MeshRenderer", "casts_shadows", false)
    self.routes[id] = {encoded = encoded, q = object.q, r = object.r,
        x = object.x, y = object.y, z = object.z}
    return id
end

function Feedback:sync(state)
    local alive = {}
    for _, object in ipairs(state.objects) do
        local player = state.players[object.owner]
        local encoded
        if player and player.is_ai then
            encoded = object.ai_route or Hex.encode_route(object.q, object.r, object.path)
        end
        if encoded and not Catalog[object.kind].building then
            local id = self:route(object, encoded)
            if id then
                alive[id] = true
            end
        end
    end
    for id in pairs(self.routes) do
        if not alive[id] then
            Entity.destroy(id)
            self.routes[id] = nil
        end
    end
end

function Feedback:clear()
    for id in pairs(self.routes) do
        Entity.destroy(id)
    end
    self.routes = {}
    if self.marker then
        Entity.destroy(self.marker.id)
        self.marker = nil
    end
    -- Destruction is deferred until the runtime drains mutations. A reset and
    -- resync in one frame must not recreate an ID queued for destruction.
    self.revision = self.revision + 1
    self.prefix = self.base .. "/" .. self.revision
end

return Feedback
