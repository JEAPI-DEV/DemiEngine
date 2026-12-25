local Transform3D = require("demi.transform3d")
local Physics = require("demi.physics.query3d")
local Application = require("demi.application")
local Hud = require("demi.hud")
local Profile = require("demi.profile")
local Input = require("demi.input")

-- Automated moving + rotating camera over the Alpine region.
-- Installed into a private project copy by scripts/profile_foliage_orbit.py.
local Flight = {}
local Duration = 30
local WaitForProfiler = false
local TurnInPlace = false
local TurnSeconds = 2
local PauseSeconds = 2
local Radius = 400
local Height = 35
local AngularSpeed = 0.22

function Flight:on_start()
  Application.set_max_fps(60)
  Hud.set_text("flight_title", "ALPINE MOVING-CAMERA PROFILE")
  Hud.set_text("flight_controls", "Automated orbit · moving and rotating camera")
  self.elapsed = nil
  self.started = not WaitForProfiler
end

function Flight:on_update(dt)
  if self.elapsed == nil then
    if not Physics.raycast(0, 6000, 0, 0, -1, 0, 12000) then
      return
    end
    self.elapsed = 0
  end
  if not self.started then
    local ground = Physics.raycast(0, 6000, 0, 0, -1, 0, 12000)
    if ground then
      local y = ground.point[2] + Height
      Transform3D.set_position("camera", 0, y, 0)
      Transform3D.look_at("camera", 0, y - 4, Radius)
    end
    if not Input.key_pressed("f10") then
      Profile.scope("Bench.orbit.warming", function() end)
      return
    end
    self.started = true
    Profile.scope("Bench.orbit.measurement_start", function() end)
  else
    self.elapsed = self.elapsed + dt
  end
  local angle = self.elapsed * AngularSpeed
  local x = Radius * math.sin(angle)
  local z = Radius * (1 - math.cos(angle))
  local targetX = 0
  local targetZ = Radius
  if TurnInPlace then
    local cycle = TurnSeconds + PauseSeconds
    local phase = self.elapsed % cycle
    angle = math.min(phase / TurnSeconds, 1) * 2 * math.pi
    x = 0
    z = 0
    targetX = Radius * math.sin(angle)
    targetZ = Radius * math.cos(angle)
    Profile.scope(phase < TurnSeconds and "Bench.turn.active" or "Bench.turn.rest", function() end)
    Profile.scope("Bench.turn.pass." .. tostring(math.floor(self.elapsed / cycle) + 1), function() end)
  end
  local hit = Physics.raycast(x, 6000, z, 0, -1, 0, 12000)
  if not hit then
    Profile.scope("Bench.orbit.waiting_collision", function() end)
    return
  end
  local y = hit.point[2] + Height
  Profile.scope("Bench.orbit.moving", function()
    Transform3D.set_position("camera", x, y, z)
    Transform3D.look_at("camera", targetX, y - 4, targetZ)
    Hud.set_text("flight_position", string.format(
        "orbit %.0f m · X %.0f Z %.0f · %.0f m altitude",
        angle * Radius, x, z, Height))
  end)
  if self.elapsed >= Duration then
    Application.quit()
  end
end

return Flight
