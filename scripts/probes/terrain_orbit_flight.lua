local Transform3D = require("demi.transform3d")
local Physics = require("demi.physics.query3d")
local Application = require("demi.application")
local Hud = require("demi.hud")
local Profile = require("demi.profile")

-- Automated moving + rotating camera over the Alpine region.
-- Installed into a private project copy by scripts/profile_foliage_orbit.py.
local Flight = {}
local Duration = 30
local Radius = 400
local Height = 35
local AngularSpeed = 0.22

function Flight:on_start()
  Application.set_max_fps(60)
  Hud.set_text("flight_title", "ALPINE MOVING-CAMERA PROFILE")
  Hud.set_text("flight_controls", "Automated orbit · moving and rotating camera")
  self.elapsed = nil
end

function Flight:on_update(dt)
  if self.elapsed == nil then
    if not Physics.raycast(0, 6000, 0, 0, -1, 0, 12000) then
      return
    end
    self.elapsed = 0
  end
  self.elapsed = self.elapsed + dt
  local angle = self.elapsed * AngularSpeed
  local x = Radius * math.sin(angle)
  local z = Radius * (1 - math.cos(angle))
  local hit = Physics.raycast(x, 6000, z, 0, -1, 0, 12000)
  if not hit then
    Profile.scope("Bench.orbit.waiting_collision", function() end)
    return
  end
  local y = hit.point[2] + Height
  Profile.scope("Bench.orbit.moving", function()
    Transform3D.set_position("camera", x, y, z)
    Transform3D.look_at("camera", 0, y - 4, Radius)
    Hud.set_text("flight_position", string.format(
        "orbit %.0f m · X %.0f Z %.0f · %.0f m altitude",
        angle * Radius, x, z, Height))
  end)
  if self.elapsed >= Duration then
    Application.quit()
  end
end

return Flight
