"""Render model thumbnails in Blender; import the PNGs as ordinary textures."""
from pathlib import Path
import bpy
from mathutils import Vector

ROOT = Path(__file__).resolve().parents[1]
OUTPUT = ROOT / "assets" / "icons"
OUTPUT.mkdir(parents=True, exist_ok=True)
NAMES = ["core", "house", "farm", "gold_mine", "oil_pump", "training_camp", "vehicle_factory", "turret", "wall", "hospital", "harbor", "tank", "gunboat", "builder", "gunner", "oil_rig", "builder_boat"]
scene = bpy.context.scene
scene.render.engine = "BLENDER_WORKBENCH"
scene.render.resolution_x = 384
scene.render.resolution_y = 384
scene.render.resolution_percentage = 100
scene.render.film_transparent = True
scene.render.image_settings.file_format = "PNG"
scene.render.image_settings.color_mode = "RGBA"
scene.display.shading.light = "STUDIO"
scene.display.shading.color_type = "MATERIAL"
scene.display.shading.show_shadows = True
scene.display.shading.show_cavity = True
scene.display.shading.cavity_type = "BOTH"
scene.display.shading.background_type = "WORLD"
scene.view_settings.view_transform = "Standard"
for name in NAMES:
    for obj in list(bpy.data.objects):
        bpy.data.objects.remove(obj, do_unlink=True)
    bpy.ops.import_scene.gltf(filepath=str(ROOT / "assets" / "empires" / name / (name + ".glb")))
    imported = list(scene.objects)
    points = [obj.matrix_world @ Vector(corner) for obj in imported if obj.type == "MESH" for corner in obj.bound_box]
    low = Vector(tuple(min(point[i] for point in points) for i in range(3)))
    high = Vector(tuple(max(point[i] for point in points) for i in range(3)))
    factor = 2.4 / max(high - low)
    center = (high + low) / 2
    root = bpy.data.objects.new("thumbnail_root", None)
    scene.collection.objects.link(root)
    for obj in imported:
        if obj.parent is None:
            obj.parent = root
    root.scale = (factor,) * 3
    root.location = -center * factor
    bpy.ops.object.camera_add(location=(3.8, -5.2, 4))
    camera = bpy.context.object
    camera.rotation_euler = (-camera.location).to_track_quat("-Z", "Y").to_euler()
    camera.data.type = "ORTHO"
    camera.data.ortho_scale = 3.8
    scene.camera = camera
    scene.render.filepath = str(OUTPUT / (name + ".png"))
    bpy.ops.render.render(write_still=True)
