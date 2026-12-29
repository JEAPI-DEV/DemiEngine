"""Original miniature troops and map props. Run with Blender factory startup."""
import math
from pathlib import Path
import bpy

ROOT = Path(__file__).resolve().parents[1] / "assets" / "models" / "props"
ROOT.mkdir(parents=True, exist_ok=True)
bpy.context.preferences.filepaths.save_version = 0
bpy.ops.object.select_all(action="SELECT")
bpy.ops.object.delete(use_global=False)


def material(name, color):
    value = bpy.data.materials.new(name)
    value.diffuse_color = (*color, 1)
    value.use_nodes = True
    shader = value.node_tree.nodes.get("Principled BSDF")
    shader.inputs["Base Color"].default_value = (*color, 1)
    shader.inputs["Roughness"].default_value = 0.9
    return value


GREEN = material("uniform", (0.12, 0.25, 0.10))
SKIN = material("face", (0.72, 0.50, 0.30))
DARK = material("boots_and_equipment", (0.055, 0.07, 0.065))
YELLOW = material("hard_hat", (0.95, 0.54, 0.05))
SHIRT = material("work_shirt", (0.84, 0.82, 0.70))
VEST = material("safety_vest", (0.95, 0.69, 0.12))
LEATHER = material("belt_and_pouches", (0.30, 0.20, 0.10))
TRUNK = material("bark", (0.24, 0.12, 0.055))
LEAVES = material("pine", (0.08, 0.24, 0.09))
ROCK = material("slate", (0.30, 0.34, 0.37))
ORE = material("ore", (0.90, 0.61, 0.06))


def box(name, position, size, surface):
    bpy.ops.mesh.primitive_cube_add(size=1, location=position)
    obj = bpy.context.object
    obj.name = name
    obj.scale = size
    bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)
    bevel = obj.modifiers.new("Miniature edge highlights", "BEVEL")
    bevel.width = min(size) * 0.12
    bevel.segments = 2
    bpy.ops.object.modifier_apply(modifier=bevel.name)
    obj.data.materials.append(surface)
    return obj


def cone(name, position, radius, depth, surface, vertices=6):
    bpy.ops.mesh.primitive_cone_add(vertices=vertices, radius1=radius, radius2=0, depth=depth, location=position)
    obj = bpy.context.object
    obj.name = name
    obj.data.materials.append(surface)
    return obj


def export(name, build):
    before = set(bpy.data.objects)
    build()
    objects = set(bpy.data.objects) - before
    bpy.ops.object.select_all(action="DESELECT")
    for obj in objects:
        obj.select_set(True)
    animated = any(obj.type == "ARMATURE" for obj in objects)
    bpy.ops.export_scene.gltf(filepath=str(ROOT / (name + ".glb")), export_format="GLB",
                              use_selection=True, export_animations=animated,
                              export_animation_mode="NLA_TRACKS")


def person(x, y, builder=False):
    uniform = SHIRT if builder else GREEN
    for dx in [-0.10, 0.10]:
        box("leg", (x + dx, y, 0.20), (0.14, 0.17, 0.29), DARK if builder else GREEN)
        box("boot", (x + dx, y - 0.025, 0.055), (0.15, 0.23, 0.11), DARK)
    box("jacket", (x, y, 0.43), (0.40, 0.22, 0.36), uniform)
    box("vest", (x, y - 0.125, 0.46), (0.30, 0.045, 0.26), VEST if builder else DARK)
    box("belt", (x, y - 0.01, 0.29), (0.42, 0.25, 0.05), LEATHER)
    box("backpack", (x, y + 0.17, 0.46), (0.25, 0.12, 0.25), LEATHER if builder else GREEN)
    box("face", (x, y, 0.72), (0.25, 0.24, 0.24), SKIN)
    for dx in [-0.065, 0.065]:
        box("eye", (x + dx, y - 0.123, 0.75), (0.025, 0.01, 0.025), DARK)
    bpy.ops.mesh.primitive_uv_sphere_add(segments=12, ring_count=6, radius=1, location=(x, y, 0.86))
    bpy.context.object.name = "helmet"
    bpy.context.object.scale = (0.17, 0.16, 0.13)
    bpy.context.object.data.materials.append(YELLOW if builder else GREEN)
    box("helmet_brim", (x, y - 0.045, 0.83), (0.37, 0.37, 0.035), YELLOW if builder else GREEN)
    for dx in [-0.26, 0.26]:
        box("arm", (x + dx, y - 0.02, 0.45), (0.12, 0.17, 0.34), uniform)
        box("glove", (x + dx, y - 0.03, 0.29), (0.13, 0.18, 0.09), LEATHER)
    if builder:
        box("tool_handle", (x + 0.22, y - 0.22, 0.45), (0.06, 0.42, 0.06), TRUNK)
        box("tool_head", (x + 0.22, y - 0.43, 0.45), (0.24, 0.12, 0.12), DARK)
    else:
        box("rifle", (x + 0.22, y - 0.22, 0.45), (0.08, 0.55, 0.10), DARK)


def troops(positions, builder=False):
    before = set(bpy.data.objects)
    for x, y in positions:
        person(x, y, builder)
    pieces = sorted(set(bpy.data.objects) - before, key=lambda obj: obj.name)
    bpy.ops.object.armature_add(enter_editmode=True)
    rig = bpy.context.object
    rig.name = "BuilderRig" if builder else "SquadRig"
    root = rig.data.edit_bones[0]
    root.name = "root"
    root.head, root.tail = (0, 0, 0), (0, 0, 0.2)
    for index, (x, y) in enumerate(positions):
        body = rig.data.edit_bones.new("body_" + str(index))
        body.head, body.tail = (x, y, 0.4), (x, y, 0.8)
        body.parent = root
        for side, offset in [("L", -1), ("R", 1)]:
            for limb, dx, top, bottom in [("leg", 0.1, 0.27, 0.02), ("arm", 0.26, 0.58, 0.28)]:
                bone = rig.data.edit_bones.new(limb + side + "_" + str(index))
                bone.head, bone.tail = (x + dx * offset, y, top), (x + dx * offset, y, bottom)
                bone.parent = body
    bpy.ops.object.mode_set(mode="OBJECT")
    for obj in pieces:
        index = min(range(len(positions)), key=lambda candidate: (obj.location.x - positions[candidate][0]) ** 2 + (obj.location.y - positions[candidate][1]) ** 2)
        center_x = positions[index][0]
        side = "L" if obj.location.x < center_x else "R"
        bone = "body_" + str(index)
        if obj.name.startswith(("boot", "leg")):
            bone = "leg" + side + "_" + str(index)
        elif obj.name.startswith(("arm", "glove", "tool", "rifle")):
            bone = "arm" + side + "_" + str(index)
        group = obj.vertex_groups.new(name=bone)
        group.add(list(range(len(obj.data.vertices))), 1.0, "REPLACE")
    bpy.ops.object.select_all(action="DESELECT")
    for obj in pieces:
        obj.select_set(True)
    bpy.context.view_layer.objects.active = pieces[0]
    bpy.ops.object.join()
    mesh = bpy.context.object
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    mesh.parent = rig
    modifier = mesh.modifiers.new("Toy soldier skeleton", "ARMATURE")
    modifier.object = rig
    rig.animation_data_create()
    clips = ["Idle", "Walk", "Build"] if builder else ["Idle", "Walk"]
    for clip in clips:
        action = bpy.data.actions.new(clip)
        rig.animation_data.action = action
        for frame in [1, 7, 13, 19, 25]:
            phase = (frame - 1) / 24 * math.tau
            for bone in rig.pose.bones:
                bone.rotation_mode = "XYZ"
                swing = 0.0
                if clip == "Walk" and bone.name.startswith(("leg", "arm")):
                    sign = -1 if "L_" in bone.name else 1
                    sign *= -1 if bone.name.startswith("arm") else 1
                    swing = sign * math.sin(phase) * (0.65 if bone.name.startswith("leg") else 0.4)
                elif clip == "Build" and bone.name.startswith("armR"):
                    swing = -1.0 + math.sin(phase) * 0.45
                elif clip == "Build" and bone.name.startswith("armL"):
                    swing = -0.65 + math.sin(phase) * 0.1
                bone.rotation_euler = (swing, 0, 0)
                if bone.name.startswith("body"):
                    bone.rotation_euler.z = math.sin(phase) * (0.025 if clip == "Walk" else 0.008)
                bone.keyframe_insert(data_path="rotation_euler", frame=frame, group=bone.name)
        track = rig.animation_data.nla_tracks.new()
        track.name = clip
        track.strips.new(clip, 1, action)
        rig.animation_data.action = None
    bpy.context.scene.frame_start = 1
    bpy.context.scene.frame_end = 25
    bpy.context.scene.frame_set(1)


export("builder", lambda: troops([(0, 0)], True))
export("gunner", lambda: troops([(0, 0)]))


def tree():
    box("trunk", (0, 0, 0.42), (0.17, 0.17, 0.84), TRUNK)
    for height, radius in [(0.8, 0.7), (1.25, 0.55), (1.65, 0.37)]:
        cone("needles", (0, 0, height), radius, 1.0, LEAVES)


export("tree", tree)
def mountain():
    for index, (x, y, height, radius) in enumerate([(0, 0, 1.2, 0.75), (-0.65, 0.1, 0.7, 0.55), (0.65, -0.15, 0.85, 0.5)]):
        bpy.ops.mesh.primitive_ico_sphere_add(subdivisions=1, radius=1, location=(x, y, height * 0.6))
        obj = bpy.context.object
        obj.name = "Weathered crag " + str(index)
        obj.scale = (radius, radius, height)
        obj.data.materials.append(ROCK)


export("rock", mountain)
def gold_seams():
    vein = material("Exposed gold seams", (1.0, 0.72, 0.05))
    shader = vein.node_tree.nodes.get("Principled BSDF")
    shader.inputs["Emission Color"].default_value = (1, 0.65, 0.015, 1)
    shader.inputs["Emission Strength"].default_value = 0.45
    for index in range(6):
        angle = index * math.tau / 6 + 0.2
        length = 0.65 + (index % 3) * 0.13
        seam = box("gold seam", (math.cos(angle) * length / 2, math.sin(angle) * length / 2, 0.014),
                   (length, 0.045, 0.025), vein)
        seam.rotation_euler.z = angle
        fork_angle = angle + (0.65 if index % 2 == 0 else -0.65)
        fork = box("gold seam fork", (math.cos(angle) * length * 0.65, math.sin(angle) * length * 0.65, 0.016),
                   (0.34, 0.035, 0.028), vein)
        fork.rotation_euler.z = fork_angle


export("ore", gold_seams)
export("farmland", lambda: [box("crop_row", (x, 0, 0.055), (0.10, 1.6, 0.11), ORE) for x in [-0.7, -0.35, 0, 0.35, 0.7]])


def oil_marker():
    oil = material("Offshore oil point", (0.015, 0.035, 0.045))
    bpy.ops.mesh.primitive_torus_add(major_segments=24, minor_segments=6, major_radius=0.36, minor_radius=0.025, location=(0, 0, 0.01))
    bpy.context.object.data.materials.append(oil)
    bpy.ops.mesh.primitive_cylinder_add(vertices=24, radius=0.35, depth=0.025)
    bpy.context.object.data.materials.append(oil)


export("oil_marker", oil_marker)


def selection_ring():
    bpy.ops.mesh.primitive_torus_add(major_segments=24, minor_segments=4,
                                    major_radius=1.1, minor_radius=0.025)
    bpy.context.object.data.materials.append(material("Selection ring", (1, 1, 1)))


export("selection_ring", selection_ring)
bpy.ops.wm.save_as_mainfile(filepath=str(ROOT / "miniatures.blend"))
