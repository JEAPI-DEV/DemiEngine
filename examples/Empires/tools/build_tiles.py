"""Blender-authored pointy hexes: beveled surface caps over separate stone bodies.

Run with Blender factory startup. GLBs use ordinary AssetImporter; the runtime
positions these authored meshes and never generates hex geometry.
"""
import math
from pathlib import Path

import bpy

ROOT = Path(__file__).resolve().parents[1]
OUTPUT = ROOT / "assets/models/tiles"
PALETTE = {
    "grass": (0.22, 0.62, 0.12, 1), "forest": (0.20, 0.53, 0.11, 1),
    "sand": (0.88, 0.66, 0.32, 1), "snow": (0.40, 0.59, 0.72, 1),
    "snow_forest": (0.40, 0.59, 0.72, 1), "mountain": (0.35, 0.38, 0.38, 1),
    "gold": (0.35, 0.38, 0.36, 1), "farmland": (0.39, 0.32, 0.20, 1),
    "oil": (0.22, 0.27, 0.23, 1), "water": (0.18, 0.40, 0.65, 1),
    "oil_water": (0.18, 0.40, 0.65, 1), "cliff": (0.32, 0.32, 0.28, 1),
    "snow_cliff": (0.29, 0.35, 0.38, 1), "sand_cliff": (0.72, 0.52, 0.29, 1),
    "bridge": (0.37, 0.25, 0.14, 1),
}


def material(name, color):
    value = bpy.data.materials.new(name)
    value.diffuse_color = color
    value.use_nodes = True
    shader = value.node_tree.nodes.get("Principled BSDF")
    shader.inputs["Base Color"].default_value = color
    shader.inputs["Roughness"].default_value = 0.95
    return value


def scaled(color, factor):
    return tuple(min(1, channel * factor) for channel in color[:3]) + (1,)


def hex_rings(name, rings, materials, side_materials):
    vertices, faces, slots = [], [], []
    # Thirty degrees gives x = +/- sqrt(3)/2*r and a point along +/-Y.
    # This matches the axial pointy-top grid after glTF's Z-up to Y-up conversion.
    for radius, height in rings:
        for index in range(6):
            angle = math.pi / 6 + index * math.tau / 6
            vertices.append((math.cos(angle) * radius, math.sin(angle) * radius, height))
    faces.append(tuple(range(6)))
    slots.append(0)
    for ring in range(len(rings) - 1):
        for side in range(6):
            following = (side + 1) % 6
            faces.append((ring * 6 + side, (ring + 1) * 6 + side,
                          (ring + 1) * 6 + following, ring * 6 + following))
            slots.append(side_materials[ring])
    faces.append(tuple(reversed(range((len(rings) - 1) * 6, len(rings) * 6))))
    slots.append(side_materials[-1])
    mesh = bpy.data.meshes.new(name)
    mesh.from_pydata(vertices, [], faces)
    mesh.update()
    obj = bpy.data.objects.new(name, mesh)
    bpy.context.collection.objects.link(obj)
    for surface in materials:
        mesh.materials.append(surface)
    for polygon, slot in zip(mesh.polygons, slots):
        polygon.material_index = slot
    return obj


def tile_body(name, color):
    if name in {"water", "oil_water"}:
        return hex_rings(name, [(1.61, 0), (1.61, -0.035)], [material(name, color)], [0])
    if name.endswith("cliff"):
        return hex_rings(name, [(1.585, 0), (1.585, -1)], [material(name, color)], [0])
    cap = material(name + " surface", color)
    lip = material(name + " bevel highlight", scaled(color, 1.17))
    edge = material(name + " lower cap edge", scaled(color, 0.82))
    if name == "sand":
        # Sand keeps a sandy shore face rather than an exposed rock foundation.
        return hex_rings(name, [(1.56, 0), (1.585, -0.025), (1.585, -0.72)],
                         [cap, lip, edge], [1, 0])
    top = hex_rings(name + " beveled cap", [(1.56, 0), (1.585, -0.025), (1.585, -0.06)],
                    [cap, lip, edge], [1, 2])
    stone_color = PALETTE["snow_cliff"] if name in {"snow", "snow_forest"} else PALETTE["cliff"]
    stone = material(name + " exposed stone", stone_color)
    hex_rings(name + " stone foundation", [(1.585, -0.06), (1.585, -0.72)], [stone], [0])
    return top


def forest(snowy):
    colors = [(0.62, 0.77, 0.84, 1), (0.80, 0.90, 0.95, 1), (0.92, 0.97, 0.99, 1)] if snowy else [
        (0.22, 0.46, 0.10, 1), (0.33, 0.61, 0.14, 1), (0.48, 0.73, 0.22, 1)]
    leaves = [material("Pine canopy " + str(index), color) for index, color in enumerate(colors)]
    trunk = material("Pine trunks", (0.32, 0.19, 0.09, 1))
    positions = [(0, 0)]
    for count, radius, rotation in [(6, 0.89, 0.12), (5, 0.42, 0.5)]:
        for index in range(count):
            angle = index * math.tau / count + rotation
            positions.append((math.cos(angle) * radius, math.sin(angle) * radius))
    for index, (x, y) in enumerate(positions):
        scale = 0.82 + (index * 7 % 6) * 0.075
        bpy.ops.mesh.primitive_cylinder_add(vertices=6, radius=0.045, depth=0.36 * scale,
                                           location=(x, y, 0.18 * scale))
        bpy.context.object.data.materials.append(trunk)
        for layer, (height, radius, depth) in enumerate([(0.42, 0.28, 0.54), (0.68, 0.22, 0.49), (0.89, 0.15, 0.40)]):
            bpy.ops.mesh.primitive_cone_add(vertices=7, radius1=radius * scale, radius2=0, depth=depth * scale,
                                            location=(x, y, height * scale))
            bpy.context.object.data.materials.append(leaves[layer])


def bridge():
    wood = material("Bridge timber", PALETTE["bridge"])
    for index in range(11):
        bpy.ops.mesh.primitive_cube_add(size=1, location=(-1.3 + index * 0.26, 0, -0.07))
        bpy.context.object.scale = (0.245, 1.15, 0.14)
        bpy.context.object.data.materials.append(wood)
    for side in (-1, 1):
        bpy.ops.mesh.primitive_cube_add(size=1, location=(0, side * 0.54, 0.16))
        bpy.context.object.scale = (2.86, 0.065, 0.07)
        bpy.context.object.data.materials.append(wood)
        for x in (-1.25, 0, 1.25):
            bpy.ops.mesh.primitive_cube_add(size=1, location=(x, side * 0.54, 0.08))
            bpy.context.object.scale = (0.075, 0.075, 0.29)
            bpy.context.object.data.materials.append(wood)


def main():
    bpy.context.preferences.filepaths.save_version = 0
    OUTPUT.mkdir(parents=True, exist_ok=True)
    bpy.ops.object.select_all(action="SELECT")
    bpy.ops.object.delete(use_global=False)
    for name, color in PALETTE.items():
        before = set(bpy.data.objects)
        if name == "bridge":
            bridge()
        else:
            tile_body(name, color)
            if name in {"forest", "snow_forest"}:
                forest(name == "snow_forest")
        created = sorted(set(bpy.data.objects) - before, key=lambda obj: obj.name)
        bpy.ops.object.select_all(action="DESELECT")
        for obj in created:
            obj.select_set(True)
        bpy.context.view_layer.objects.active = created[0]
        bpy.ops.object.join()
        bpy.ops.export_scene.gltf(filepath=str(OUTPUT / (name + ".glb")), export_format="GLB",
                                  use_selection=True, export_yup=True, export_animations=False)
    bpy.ops.wm.save_as_mainfile(filepath=str(OUTPUT / "hex_tiles.blend"))


main()
