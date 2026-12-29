local Application = require("demi.application")
local Input = require("demi.input")
local Hud = require("demi.hud")
local Entity = require("demi.entity")
local Camera = require("demi.camera3d")
local Transform = require("demi.transform3d")
local Hex = require("empires.hex")
local Maps = require("empires.maps")
local CameraRig = require("empires.camera")
local SelectionDrag = require("empires.selection_drag")
local Catalog = require("empires.catalog")
local Simulation = require("empires.simulation")
local Construction = require("empires.construction")
local AI = require("empires.ai")
local View = require("empires.view")
local Connection = require("empires.connection")
local PlayState = require("empires.play_state")
local Client = {}

local function text(id, value)
    Hud.set_text(id, value)
end

local function set_card_unavailable(id, unavailable)
    local brightness = unavailable and 0.35 or 1
    Hud.set_disabled(id, unavailable)
    -- Artwork and prices are separate authored child nodes.
    Hud.set_color(id .. "_icon", brightness, brightness, brightness, 1)
    Hud.set_disabled(id .. "_caption", unavailable)
end

function Client:status(message)
    self.message = message
    text("status", message)
end

function Client:set_lobby(visible)
    self.lobby_visible = visible
    Hud.set_visible("lobby", visible)
    for _, id in ipairs({"brand", "counters", "players_panel", "hint", "minimap", "home", "army", "cancel",
        "build", "status", "selection_panel", "stop", "commands"}) do
        Hud.set_visible(id, not visible)
    end
    Hud.set_visible("build_panel", not visible and self.build_visible == true)
    local active_match = self.local_state or (self.room and self.state)
    text("close_lobby", active_match and "BACK" or "QUIT")
end

function Client:lobby_page(page)
    self.lobby_page_name = page
    Hud.set_visible("solo_content", page == "solo")
    Hud.set_visible("lobby_content", page ~= "solo")
    text("browser_title", page == "servers" and "SERVER NODES / MATCHES" or "CUSTOM MATCHES")
end

function Client:cancel_operation()
    if self.selection_drag then
        SelectionDrag.cancel(self.selection_drag)
    end
    Hud.set_visible("selection_box", false)
    self.build_item = nil
    self.build_pending = false
    self.build_visible = false
    self.selected = nil
    self.army = nil
    Hud.set_visible("build_panel", false)
    self.view:preview(nil)
    self:status("Left click selects and orders. Right click cancels.")
end

function Client:new_solo()
    self:cancel_operation()
    self.connection:disconnect()
    self.room = nil
    self.slot = 1
    self.selected = nil
    self.army = nil
    self:set_map(self.map_seed or 1001)
    self.local_state = Simulation.new(self.map.seed, self.solo_players or 6)
    self.local_state.players[1].name = "You / Azure"
    for slot = 2, #self.local_state.players do
        self.local_state.players[slot].name = "Commander AI " .. slot
        self.local_state.players[slot].is_ai = true
    end
    self.state = self.local_state
    self.view:clear()
    self.view:sync(self.state)
    self:focus_home()
    self:set_lobby(false)
    self:status("Select your Core to recruit Builders. Build Farms on marked plots. Left click orders; right click cancels.")
end

function Client:request(action, fields)
    if not self.connection:send(action, fields) then
        self.build_pending = false
        text("connection_status", "No verified connection. Check host, port and EMPIRE_TRUST.")
        self.connection:disconnect()
    end
end

function Client:receive(kind, payload)
    if kind == "hello" then
        self.connection.node = payload.node
        text("connection_status", "TLS verified / gateway " .. payload.node)
        self:lobby_page("custom")
    elseif kind == "directory" then
        self.directory = payload.nodes or {}
        local found = false
        for _, node in ipairs(self.directory) do
            found = found or node.id == self.connection.node
        end
        if not found and self.directory[1] then
            self.connection.node = self.directory[1].id
        end
        self:draw_rooms()
    elseif kind == "joined" then
        self.room, self.slot, self.host = payload.room, payload.slot, payload.host
        self.local_state = nil
        self.state = nil
        self.view:clear()
        text("room_status", "Joined room " .. self.room .. " / seat " .. self.slot .. ". Host can start when ready.")
    elseif kind == "room" then
        local names = {}
        for _, player in ipairs(payload.players or {}) do
            names[#names + 1] = player.name
        end
        text("room_status", payload.name .. " / " .. table.concat(names, ", ") .. " / Start adds AI to empty seats.")
    elseif kind == "snapshot" then
        if not self.room then
            return
        end
        local first_snapshot = not self.state or self.state.seed ~= payload.seed
        self:set_map(payload.seed)
        self.state = payload
        self.local_state = nil
        if self.lobby_visible then
            self:set_lobby(false)
        end
        self.view:sync(self.state)
        if first_snapshot then
            self:focus_home()
        end
    elseif kind == "order" or kind == "error" then
        if payload.command_kind == "build" then
            self.build_pending = false
            if payload.ok then
                self.build_item = nil
            end
        end
        self:status(payload.message or "Server rejected the request")
        if kind == "error" then
            text("room_status", payload.message or "Request failed")
        end
    elseif kind == "left" or kind == "disconnected" then
        self.room = nil
        self.build_pending = false
        if kind == "disconnected" then
            self.directory = {}
            self.connection.node = nil
            self:draw_rooms()
        end
        if not self.local_state then
            self.state = nil
            self.view:clear()
            self:set_lobby(true)
        end
        text("connection_status", kind == "left" and "Left room" or ("Disconnected: " .. (payload.message or "connection closed")))
    end
end

function Client:draw_rooms()
    Hud.clear_children("room_list")
    local selected
    for _, node in ipairs(self.directory or {}) do
        if node.id == self.connection.node then
            selected = node
            break
        end
    end
    text("node_cycle", "Node: " .. (selected and selected.name or self.connection.node or "connect first"))
    self.room_buttons = {}
    local rooms = selected and selected.rooms or {}
    local page_count = math.max(1, math.ceil(#rooms / 4))
    self.room_page = (self.room_page or 0) % page_count
    Hud.set_visible("room_next", page_count > 1)
    for row = 1, 4 do
        local room = rooms[self.room_page * 4 + row]
        if not room then
            break
        end
        local index = row
        local id = "join_" .. index
        self.room_buttons[id] = room.id
        Hud.create("room_list", {
            id = id, type = "button", at = {0, (index - 1) * 60}, size = {774, 54},
            font = "asset://empires/ui", font_size = 16, background_color = "#292929", text_color = "#ffffff",
            border_color = "#666666", border_width = 1, corner_radius = 6,
            text = (room.private and "[private] " or "") .. room.name .. " / " .. (room.map_name or "Verdant Frontier")
                .. "   " .. room.player_count .. "/6" .. (room.started and "  In progress" or "  JOIN"),
            action = "empires_action", disabled = room.started,
        })
    end
end

function Client:order(command)
    if self.local_state then
        local ok, message = Simulation.command(self.local_state, self.map, self.slot, command)
        self:status(message)
        self.view:sync(self.local_state)
        return ok
    elseif self.room then
        self:request("command", {command = command})
        return true
    end
end

function Client:pick(screen_x, screen_y)
    local mx, my = screen_x, screen_y
    if not mx then
        mx, my = Input.mouse_position()
    end
    local width, height = Input.viewport_size()
    local ray = Camera.screen_ray("camera", mx, my, width, height)
    if not ray or ray.direction[2] >= -0.0001 then
        return
    end
    local q, r, x, z = Hex.pick(self.map, ray)
    return q, r, x, z, mx, my
end

function Client:click(q, r, right, world_x, world_z, screen_x, screen_y)
    if not self.state then
        return
    end
    if right then
        self:cancel_operation()
        return
    end
    if self.build_item then
        if self.build_pending then
            return
        end
        local ok = self:order({kind = "build", item = self.build_item, q = q, r = r})
        if self.local_state and ok then
            self.build_item = nil
            self.view:preview(nil)
        elseif self.room then
            self.build_pending = true
        end
        return
    end
    local objects = {}
    if screen_x then
        local width, height = Input.viewport_size()
        for _, hit in ipairs(self.view:hit_test(screen_x, screen_y, width, height)) do
            local object = Simulation.find(self.state, hit.id)
            if object then
                objects[#objects + 1] = object
            end
        end
    else
        for _, object in ipairs(self.state.objects) do
            if object.q == q and object.r == r then
                objects[#objects + 1] = object
            end
        end
    end
    local selected = Simulation.find(self.state, self.selected)
    local clicked_ally = objects[1] and objects[1].owner == self.slot
    local site = objects[1]
    local constructor = selected and (selected.kind == "builder" or selected.kind == "builder_boat")
    if constructor and site and clicked_ally and site.progress > 0 then
        self:order({kind = "construct", id = selected.id, target = site.id})
        return
    end
    if selected and selected.owner == self.slot and not Catalog[selected.kind].building and not clicked_ally then
        local target
        for _, object in ipairs(objects) do
            if object.owner ~= self.slot then
                target = object
                break
            end
        end
        local ids = self.army or {self.selected}
        local command = {kind = target and "attack" or "move", q = q, r = r, target = target and target.id}
        if #ids > 1 then
            command.ids = ids
        elseif ids[1] then
            command.id = ids[1]
        end
        if (command.ids or command.id) and self:order(command) then
            local x, z = world_x, world_z
            if not x then
                x, z = Hex.world(q, r)
            end
            self.view.feedback:command(x, Hex.surface(self.map, q, r) + 0.1, z)
        end
        return
    end
    self.army = nil
    local index = 1
    for candidate, object in ipairs(objects) do
        if object.id == self.selected then
            index = candidate % #objects + 1
            break
        end
    end
    self.selected = objects[index] and objects[index].id
end

function Client:focus_home()
    if not self.state then
        return
    end
    for _, object in ipairs(self.state.objects) do
        if object.owner == self.slot and object.kind == "core" then
            self.pan_x, self.pan_z = Hex.world(object.q, object.r)
            break
        end
    end
end

-- @HandleAction("empires_action")
function Client:on_action(event)
    -- A HUD release may hide its own panel before gameplay sees that gesture.
    -- Consume that frame's world input as part of handling the HUD action.
    self.hud_action_this_frame = true
    self.ui_touches = self.ui_touches or {}
    for _, touch in ipairs(Input.touches()) do
        if touch.phase == "began" then
            self.ui_touches[touch.id] = true
        end
    end
    local id = event.id
    if id == "solo_seats" then
        self.solo_players = (self.solo_players or 6) % 6 + 2
        text("solo_seats", self.solo_players .. " PLAYERS / empty seats become AI")
    elseif id == "map_next" or id == "solo_map_next" then
        local next_index = (self.map_index or 1) % #Maps.definitions + 1
        self.map_index = next_index
        local definition = Maps.definitions[next_index]
        self.map_seed = definition.seed
        text("map_next", "Map: " .. definition.name .. "  >")
        text("solo_map_next", definition.name .. "  >")
        text("solo_map_description", definition.description)
    elseif id == "solo" then
        self:new_solo()
    elseif id == "lobby_solo" then
        self:lobby_page("solo")
    elseif id == "lobby_custom" then
        self:lobby_page("custom")
    elseif id == "lobby_servers" then
        self:lobby_page("servers")
    elseif id == "room_next" then
        self.room_page = (self.room_page or 0) + 1
        self:draw_rooms()
    elseif id == "lobby_toggle" then
        self:set_lobby(not self.lobby_visible)
    elseif id == "close_lobby" then
        if self.local_state or (self.room and self.state) then
            self:set_lobby(false)
        else
            Application.quit()
        end
    elseif id == "connect" then
        self:cancel_operation()
        self.local_state = nil
        self.state = nil
        self.room = nil
        self.view:clear()
        local port = tonumber(Hud.get_text("server_port"))
        if not port or port % 1 ~= 0 or port < 1 or port > 65535 then
            text("connection_status", "Enter a valid server port")
            return
        end
        local ok = self.connection:connect(Hud.get_text("server_host"), port)
        text("connection_status", ok and "Connecting with certificate verification..." or "TLS setup failed; check EMPIRE_TRUST")
    elseif id == "node_cycle" then
        local nodes = self.directory or {}
        if not self.room then
            for index, node in ipairs(nodes) do
                if node.id == self.connection.node then
                    self.connection.node = nodes[index % #nodes + 1].id
                    self.room_page = 0
                    break
                end
            end
            self:draw_rooms()
        end
    elseif id == "create" then
        self:request("create", {name = Hud.get_text("room_name"), password = Hud.get_text("room_password"),
            player = Hud.get_text("player_name"), map_seed = self.map_seed or 1001})
    elseif self.room_buttons and self.room_buttons[id] then
        self:request("join", {room = self.room_buttons[id], password = Hud.get_text("room_password"), player = Hud.get_text("player_name"), map_seed = self.map_seed or 1001})
    elseif id == "start" then
        self:request("start")
    elseif id == "leave" then
        self:request("leave")
    elseif id == "build" then
        self.build_visible = not self.build_visible
        Hud.set_visible("build_panel", self.build_visible)
    elseif id:match("^build_") and Catalog[id:sub(7)] then
        self.build_item = id:sub(7)
        self.build_visible = false
        Hud.set_visible("build_panel", false)
        self:status("Place " .. Catalog[self.build_item].name .. ". Right click cancels placement.")
    elseif id:match("^train_") then
        self:order({kind = "train", item = id:sub(7), id = self.selected})
    elseif id == "sell" then
        self:order({kind = "sell", id = self.selected})
    elseif id == "stop" and self.state then
        self:order({kind = "stop", id = self.selected})
    elseif id == "cancel" then
        self:cancel_operation()
    elseif id == "help" then
        self:status("Left click selects/orders; left drag selects troops. Right drag pans and cancels. Wheel zooms; H returns home.")
    elseif id == "home" then
        self:focus_home()
    elseif id == "army" and self.state then
        self.army = {}
        for _, object in ipairs(self.state.objects) do
            if object.owner == self.slot and not Catalog[object.kind].building and Catalog[object.kind].damage then
                self.army[#self.army + 1] = object.id
            end
        end
        self.selected = self.army[1]
        self:status("Army selected / left click to move or attack; right click cancels")
    end
end

function Client:draw_minimap()
    Hud.set_image("minimap_image", "asset://empires/minimaps/" .. self.map.seed)
    self.minimap_scale = 84 / (math.sqrt(3) * Hex.size * self.map.radius)
    text("map_title", self.map.name)
end

function Client:set_map(seed)
    if self.map and self.map.seed == seed then
        return
    end
    if self.view then
        self.view:destroy()
    end
    self.map = Hex.map(seed)
    self.view = View.new(self.map)
    self:draw_minimap()
    self.camera_ground = nil
end

function Client:on_start()
    PlayState.active = self
    Application.set_max_fps(60)
    self.map = Hex.map(1001)
    self.view = View.new(self.map)
    self.connection = Connection.new(function(kind, payload)
        self:receive(kind, payload)
    end)
    self.pan_x, self.pan_z, self.zoom, self.target_zoom = -7, 0, 30, 30
    self.selection_drag = SelectionDrag.new()
    self.map_seed, self.map_index = 1001, 1
    self.slot, self.elapsed = 1, 0
    self.message = "Left click selects and orders. Right click cancels."
    self.state = Simulation.new(1001, 2)
    self.view:sync(self.state)
    self:set_lobby(true)
    self:lobby_page("solo")
    if os.getenv("EMPIRE_SOLO") == "1" then
        self:new_solo()
    end
    self:draw_minimap()
end

function Client:update_hud()
    if not self.state or self.lobby_visible then
        return
    end
    local player = self.state.players[self.slot]
    local used, capacity = Simulation.capacity(self.state, self.slot)
    text("match_time", string.format("%02d:%02d", self.state.tick // 300, self.state.tick // 5 % 60))
    text("coins", tostring(player.gold))
    text("population", string.format("%d/%d", used, capacity))
    local income = 0
    for _, piece in ipairs(self.state.objects) do
        if piece.owner == self.slot and piece.progress == 0 then
            income = income + (Catalog[piece.kind].income or 0) * 30
        end
    end
    text("income", "+" .. income .. "/min")
    for index, empire in ipairs(self.state.players) do
        text("player_name_" .. index, empire.name)
        local core_hp = 0
        for _, piece in ipairs(self.state.objects) do
            if piece.owner == index and piece.kind == "core" then
                core_hp = piece.hp
            end
        end
        text("player_score_" .. index, empire.defeated and "Defeated" or ("Core " .. core_hp .. (index == self.slot and " / You" or "")))
        local core = self.state.objects[(index - 1) * 2 + 1]
        if not core or core.owner ~= index or core.kind ~= "core" then
            core = nil
            for _, candidate in ipairs(self.state.objects) do
                if candidate.owner == index and candidate.kind == "core" then
                    core = candidate
                    break
                end
            end
        end
        Hud.set_visible("mini_core_" .. index, core ~= nil and core.hp > 0)
        if core then
            Hud.set_position("mini_core_" .. index, 93 + core.x * self.minimap_scale - 2,
                79 + core.z * self.minimap_scale - 2)
        end
    end
    local canvas_width = Hud.canvas_size()
    Hud.set_position("players_panel", (canvas_width - #self.state.players * 62) / 2, 55)
    for index = 1, Simulation.max_players do
        Hud.set_visible("player_row_" .. index, self.state.players[index] ~= nil)
    end
    local object = Simulation.find(self.state, self.selected)
    Hud.set_visible("selection_panel", object ~= nil)
    Hud.set_visible("stop", object ~= nil and object.owner == self.slot and not Catalog[object.kind].building)
    if object then
        local entry = Catalog[object.kind]
        text("selection", object.owner == self.slot and entry.name or ("Enemy " .. entry.name))
        text("selection_health", string.format("%d/%d", object.hp, entry.hp))
        Hud.set_size("selection_health_fill", math.max(0, 76 * object.hp / entry.hp), 14)
        if self.portrait ~= entry.model then
            Hud.set_image("selection_portrait", "asset://empires/icons/" .. entry.model)
            self.portrait = entry.model
        end
        local description = Catalog.descriptions[object.kind] or ""
        local work_target = object.work_target or object.job
        if object.working and work_target then
            local site = Simulation.find(self.state, work_target)
            if site then
                description = "Building " .. Catalog[site.kind].name .. "."
            end
        end
        local visual = self.view.objects[object.id]
        if visual and visual.stack_count and visual.stack_count > 1 then
            description = description .. "\n" .. visual.stack_count .. " units share this hex."
        end
        if object.progress > 0 then
            local workers = Construction.crew(self.state, object)
            local working = 0
            for _, worker in ipairs(workers) do
                if worker.working then
                    working = working + 1
                end
            end
            if working > 0 then
                description = string.format("Building / %d working / %.1fs", working, object.progress / (5 * working))
            elseif #workers > 0 then
                description = string.format("%d Builders approaching the site.", #workers)
            else
                description = "Waiting for an available Builder."
            end
        end
        text("selection_description", description)
        Hud.set_visible("stat_income_row", entry.income ~= nil)
        Hud.set_visible("stat_attack_row", entry.damage ~= nil)
        Hud.set_visible("stat_range_row", entry.range ~= nil)
        text("stat_income", tostring((entry.income or 0) * 30))
        text("stat_attack", tostring(entry.damage or 0))
        text("stat_range", tostring(entry.range or 0))
    else
        text("selection", "Select a unit or building")
    end
    local production_index = 0
    for _, kind in ipairs(Catalog.units) do
        local entry = Catalog[kind]
        local produces = object and object.owner == self.slot and object.kind == entry.producer
        Hud.set_visible("train_" .. kind, produces == true)
        if produces then
            Hud.set_position("train_" .. kind, production_index * 70, 0)
            production_index = production_index + 1
            set_card_unavailable("train_" .. kind, player.defeated or self.state.winner ~= 0
                or object.progress > 0 or used >= capacity or player.gold < entry.cost or #(object.queue or {}) >= 8)
            local caption = entry.name .. " / " .. entry.cost
            if object.queue and #object.queue > 0 then
                caption = string.format("Queue %d / %.1fs", #object.queue, (object.training_remaining or 0) / 5)
            end
            text("train_" .. kind .. "_caption", caption)
        end
    end
    for _, kind in ipairs(Catalog.buildings) do
        local entry = Catalog[kind]
        local owned = Simulation.building_count(self.state, self.slot, kind)
        local at_limit = entry.limit and owned >= entry.limit
        local unavailable = player.defeated or self.state.winner ~= 0 or player.gold < entry.cost or at_limit
        local card = "build_" .. kind
        set_card_unavailable(card, unavailable)
        Hud.set_visible(card .. "_limit", entry.limit ~= nil)
        if entry.limit then
            text(card .. "_limit", owned .. "/" .. entry.limit)
        end
    end
    Hud.set_visible("sell", object ~= nil and object.owner == self.slot and object.kind ~= "core")
    Hud.set_disabled("sell", not object or object.owner ~= self.slot or object.kind == "core")
    if self.state.winner ~= 0 then
        self:status(self.state.winner == self.slot and "VICTORY / enemy Cores destroyed. Open Lobby for another match." or "DEFEAT / open Lobby to play again.")
    elseif player.defeated then
        self:status("Your Core was destroyed. Spectating the remaining empires.")
    end
end

function Client:select_box(rect)
    local width, height = Input.viewport_size()
    local selected = {}
    for _, object in ipairs(self.state.objects) do
        local visual = self.view.objects[object.id]
        if visual and object.owner == self.slot and object.hp > 0 and not Catalog[object.kind].building then
            local point = Camera.world_to_screen("camera", visual.x,
                visual.y + visual.bounds[2] * (visual.scale or 1) * 0.5, visual.z, width, height)
            if point and point[1] >= rect.left and point[1] <= rect.right
                and point[2] >= rect.top and point[2] <= rect.bottom then
                selected[#selected + 1] = object.id
            end
        end
    end
    table.sort(selected)
    self:cancel_operation()
    self.army = #selected > 0 and selected or nil
    self.selected = selected[1]
    self:status(#selected > 0 and ("Selected " .. #selected .. " troops / click to order") or "No troops in selection")
end

function Client:left_pointer(down, x, y, allowed)
    local width, height = Input.viewport_size()
    local event = SelectionDrag.update(self.selection_drag, down, x, y, allowed, 6 * height / 720)
    Hud.set_visible("selection_box", event ~= nil and event.kind == "drag")
    if not event then
        return
    end
    if event.kind == "drag" then
        local canvas_width, canvas_height = Hud.canvas_size()
        Hud.set_rect("selection_box", event.left / width * canvas_width, event.top / height * canvas_height,
            (event.right - event.left) / width * canvas_width, (event.bottom - event.top) / height * canvas_height)
    elseif event.kind == "box" then
        self:select_box(event)
    else
        local q, r, wx, wz = self:pick(event.x, event.y)
        if q then
            self:click(q, r, false, wx, wz, event.x, event.y)
        end
    end
end

function Client:right_pointer(right, mx, my)
    if right and not self.right_down then
        local active_match = self.state and (self.local_state or self.room)
        if self.lobby_visible and active_match then
            self:set_lobby(false)
        end
        if not self.lobby_visible then
            self:cancel_operation()
            self.hud_action_this_frame = true
        end
    end
    if right and self.right_down and not self.lobby_visible then
        local _, viewport_height = Input.viewport_size()
        self.pan_x, self.pan_z = CameraRig.pan(self.map, self.zoom, self.pan_x, self.pan_z,
            mx - self.right_x, my - self.right_y, viewport_height)
    end
    self.right_x, self.right_y, self.right_down = mx, my, right
end

function Client:on_update(dt)
    self.ui_touches = self.ui_touches or {}
    for _, touch in ipairs(Input.touches()) do
        if touch.phase == "began" then
            self.ui_touches[touch.id] = self.ui_touches[touch.id] or Input.ui_pointer_captured(touch.id)
        end
    end
    self.connection:update(dt)
    local right = Input.mouse_down("right")
    local mx, my = Input.mouse_position()
    self:right_pointer(right, mx, my)
    if self.local_state then
        self.elapsed = self.elapsed + dt
        if self.elapsed >= 0.2 then
            self.elapsed = self.elapsed - 0.2
            for slot = 2, #self.local_state.players do
                AI.update(self.local_state, self.map, slot)
            end
            Simulation.step(self.local_state, self.map)
            self.view:sync(self.local_state)
        end
    end
    if not self.lobby_visible and not self.hud_action_this_frame then
        local speed = dt * (10 + self.zoom * 0.4)
        local limit_x = self.map.radius * math.sqrt(3) * Hex.size
        local limit_z = self.map.radius * 1.5 * Hex.size
        self.pan_x = math.max(-limit_x, math.min(limit_x, self.pan_x + ((Input.key_down("d") and 1 or 0) - (Input.key_down("a") and 1 or 0)) * speed))
        self.pan_z = math.max(-limit_z, math.min(limit_z, self.pan_z + ((Input.key_down("s") and 1 or 0) - (Input.key_down("w") and 1 or 0)) * speed))
        self.target_zoom = CameraRig.zoom(self.map, self.target_zoom
            + ((Input.key_down("e") and 1 or 0) - (Input.key_down("q") and 1 or 0)) * dt * 24, 0)
        if not Input.ui_pointer_captured() then
            local _, scroll = Input.mouse_scroll()
            self.target_zoom = CameraRig.zoom(self.map, self.target_zoom, scroll)
        end
        if Input.key_pressed("h") then
            self:focus_home()
        end
        if Input.key_pressed("b") then
            self:on_action({id = "build"})
        end
        if Input.key_pressed("g") then
            self:on_action({id = "army"})
        end
        if Input.key_pressed("t") then
            self:on_action({id = "army"})
        end
        if Input.key_pressed("x") then
            self:on_action({id = "stop"})
        end
        if Input.key_pressed("escape") or Input.key_pressed("z") then
            self:cancel_operation()
        end
        if not Input.ui_pointer_captured() then
            local q, r, x, z, sx, sy = self:pick()
            if self.build_item and q then
                local allowed = Simulation.can_build(self.state, self.map, self.slot, self.build_item, q, r)
                self.view:preview(q, r, allowed, self.build_item)
            else
                self.view:preview(nil)
            end
        end
    end
    local touches = Input.touches()
    local pointer_allowed = not self.lobby_visible and not self.hud_action_this_frame and not right
    if #touches == 0 then
        self:left_pointer(Input.mouse_down("left"), mx, my, pointer_allowed and not Input.ui_pointer_captured())
    else
        for _, touch in ipairs(touches) do
            if not self.touch_pointer and touch.phase == "began" then
                self.touch_pointer = touch.id
            end
            if touch.id == self.touch_pointer then
                local down = touch.phase ~= "ended" and touch.phase ~= "cancelled"
                self:left_pointer(down, touch.x, touch.y, pointer_allowed
                    and touch.phase ~= "cancelled" and not self.ui_touches[touch.id] and not Input.ui_pointer_captured(touch.id))
                if not down then
                    self.touch_pointer = nil
                end
            end
        end
    end
    self.hud_action_this_frame = false
    for _, touch in ipairs(Input.touches()) do
        if touch.phase == "ended" or touch.phase == "cancelled" then
            self.ui_touches[touch.id] = nil
        end
    end
    self.zoom = self.zoom + (self.target_zoom - self.zoom) * (1 - math.exp(-dt * 12))
    local height, depth = CameraRig.pose(self.map, self.zoom)
    local q, r = Hex.from_world(self.pan_x, self.pan_z)
    local ground = math.max(0, Hex.surface(self.map, q, r))
    self.camera_ground = (self.camera_ground or ground) + (ground - (self.camera_ground or ground)) * (1 - math.exp(-dt * 5))
    Transform.set_position("camera", self.pan_x, self.camera_ground + height, self.pan_z + depth)
    if not self.previous_zoom or math.abs(self.previous_zoom - self.zoom) > 0.0001 then
        Entity.set_field("camera", "Camera3D", "orthographic_size", self.zoom)
        Entity.set_field("camera", "Camera3D", "target_offset", {0, -height, -depth})
        self.previous_zoom = self.zoom
    end
    self.view:update(dt, self.selected, self.army)
    self:update_hud()
end

function Client:on_destroy()
    self.connection:disconnect()
    PlayState.active = nil
end

return Client
