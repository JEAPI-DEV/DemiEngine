-- Balance values are intentionally independent of the reference game's roster.
local Catalog = {
    core = {name = "Core", hp = 1400, damage = 12, range = 3, income = 6, model = "core", building = true},
    house = {name = "House", cost = 100, hp = 260, capacity = 5, build = 15, model = "house", building = true},
    farm = {name = "Farm", cost = 120, hp = 220, income = 12, build = 18, terrain = "farmland", model = "farm", building = true},
    mine = {name = "Gold mine", cost = 180, hp = 320, income = 24, build = 23, terrain = "gold", model = "gold_mine", building = true},
    oil = {name = "Oil pump", cost = 280, hp = 260, income = 28, build = 22, terrain = "farmland", model = "oil_pump", building = true},
    rig = {name = "Oil rig", cost = 600, hp = 600, income = 65, build = 40, terrain = "oil_water", model = "oil_rig", building = true, naval = true},
    camp = {name = "Training camp", cost = 180, hp = 400, build = 25, model = "training_camp", building = true},
    factory = {name = "Vehicle factory", cost = 320, hp = 600, build = 40, model = "vehicle_factory", building = true},
    turret = {name = "Turret", cost = 200, hp = 500, damage = 28, range = 4, build = 25, model = "turret", building = true},
    wall = {name = "Wall", cost = 45, hp = 650, build = 8, model = "wall", building = true},
    hospital = {name = "Hospital", cost = 180, hp = 350, heal = 8, build = 24, model = "hospital", building = true},
    harbor = {name = "Harbor", cost = 220, hp = 450, build = 30, model = "harbor", building = true, coast = true},
    builder = {name = "Builder", cost = 70, hp = 100, speed = 3, training = 25, producer = "core", model = "builder", animated = true},
    gunner = {name = "Gunner", cost = 95, hp = 150, damage = 14, range = 2, speed = 3, training = 30, producer = "camp", model = "gunner", animated = true},
    tank = {name = "Tank", cost = 250, hp = 450, damage = 45, range = 3, speed = 5, training = 60, producer = "factory", model = "tank"},
    boat = {name = "Patrol boat", cost = 220, hp = 320, damage = 26, range = 3, speed = 3, training = 50, producer = "harbor", model = "gunboat", naval = true},
    builder_boat = {name = "Builder boat", cost = 130, hp = 200, speed = 3, training = 35, producer = "harbor", model = "builder_boat", naval = true},
}
Catalog.buildings = { "house", "farm", "mine", "oil", "rig", "camp", "factory", "turret", "wall", "hospital", "harbor" }
Catalog.units = { "builder", "gunner", "tank", "boat", "builder_boat" }
-- User-verified original caps. House is the explicit custom 8/45 override.
-- Caps for types outside the current representative roster are retained here,
-- without exposing build buttons for unimplemented gameplay.
Catalog.build_limits = {
    house = 8, hospital = 2, camp = 5, harbor = 3, factory = 4, helipad = 4,
    anti_tank_mine = 10, naval_mine = 10, wall = 100, gate = 10,
    turret = 16, air_defense = 6, missile_defense = 5,
}
for kind, limit in pairs(Catalog.build_limits) do
    if Catalog[kind] then
        Catalog[kind].limit = limit
    end
end
Catalog.descriptions = {
    core = "Protect this structure. Recruit Builders here.",
    builder = "Walks to land blueprints and builds beside them.",
    gunner = "A single infantry soldier, trained at a military camp.",
    tank = "Armored vehicle. Produced at a factory.",
    boat = "Naval combat unit. Produced at a harbor.",
    builder_boat = "Constructs offshore oil rigs.",
    farm = "Income building. Requires a farmland site.",
    oil = "Higher income on a designated farmland site.",
    mine = "Extracts income from a gold deposit.",
    rig = "Requires offshore oil and a nearby Builder Boat.",
    house = "Adds five population slots. At most eight Houses per empire.",
    camp = "Trains individual infantry soldiers.",
    factory = "Produces armored vehicles.",
    harbor = "Produces patrol boats and Builder Boats.",
    turret = "Automatic defense against nearby enemies.",
    wall = "Blocks movement and protects approaches.",
    hospital = "Restores health to nearby friendly units.",
}
return Catalog
