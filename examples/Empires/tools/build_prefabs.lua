-- Run from repository root with Lua 5.4 after prepare_art.py.
package.path = "examples/Empires/scripts/?.lua;" .. package.path
local Catalog = require("empires.catalog")
local Art = require("empires.art")
local function vector(v)
    return string.format("[%.8f, %.8f, %.8f]", v[1], v[2], v[3])
end
for kind, entry in pairs(Catalog) do
    if type(entry) == "table" and entry.model then
        local art = Art[entry.model] or {scale = 1, offset = {0, 0, 0}}
        local file = assert(io.open("examples/Empires/prefabs/empires/" .. kind .. ".prefab.json", "w"))
        local animation = entry.animated and ',\n            "AnimationPlayer3D": { "clip_name": "Idle" }' or ''
        local marker_scale = entry.animated and "[0.42, 1, 0.42]" or "[1, 1, 1]"
        file:write(string.format([[{
  "format_version": 1,
  "id": "prefab://empires/%s",
  "entities": [
    {
      "id": "root",
      "components": { "Transform3D": {} },
      "children": [
        {
          "id": "model",
          "components": {
            "Transform3D": { "position": %s, "scale": %s },
            "MeshRenderer": { "model": "asset://empires/%s" }%s
          }
        },
        {
          "id": "team",
          "components": {
            "Transform3D": { "position": [0, -0.035, 0], "scale": %s },
            "MeshRenderer": { "model": "asset://empires/selection_ring", "color": [0.15, 0.72, 0.95, 1], "casts_shadows": false }
          }
        }
      ]
    }
  ]
}
]], kind, vector(art.offset), vector({art.scale, art.scale, art.scale}), entry.model, animation, marker_scale))
        file:close()
    end
end
