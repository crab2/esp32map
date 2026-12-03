"""Render real enclosure STL geometry in Blender; run with Blender --background --python.

All input STL coordinates are millimetres. This script only creates preview artifacts.
"""
from pathlib import Path
import json
import math
import sys
import bpy
from mathutils import Vector

ROOT = Path(__file__).resolve().parent
OUT = ROOT / "preview"
OUT.mkdir(exist_ok=True)
MM = 0.001
CAPTION_FONT = None


def load_json(path):
    return json.loads(path.read_text(encoding="utf-8")) if path.exists() else {}


PARAMS = load_json(ROOT / "parameters.json")
REPORT = load_json(ROOT / "model-report.json")


def recursive_find(data, names, default=None):
    if isinstance(data, dict):
        for name in names:
            if name in data:
                return data[name]
        for value in data.values():
            found = recursive_find(value, names, None)
            if found is not None:
                return found
    return default


def number(names, default):
    value = recursive_find(REPORT, names, None)
    if value is None:
        value = recursive_find(PARAMS, names, default)
    return float(value)


DEVICE_Z = number(["device_z_offset", "device_z_offset_mm"], 29.8)
CASE_H = number(["case_height", "case_height_mm", "total_height", "overall_height_mm"], DEVICE_Z + 1)
MAG_R = number(["magnet_pitch_radius", "magnet_circle_radius", "magnet_pitch_radius_mm"], 26)
MAG_COUNT = int(number(["magnet_count", "magnet_pocket_count", "magnet_positions"], 24))
MAG_PHASE = number(["magnet_phase_deg", "magnet_start_angle_deg", "magnet_start_degrees"], 7.5)
MAG_T = number(["magnet_thickness", "magnet_t", "magnet_thickness_mm"], 1)
MAG_FLOOR = number(["magnet_skin", "magnet_floor", "magnet_skin_mm"], 0.6)


def material(name, rgb, metallic=0.0, roughness=0.5):
    mat = bpy.data.materials.new(name)
    mat.diffuse_color = (*rgb, 1)
    mat.use_nodes = True
    bsdf = mat.node_tree.nodes.get("Principled BSDF")
    bsdf.inputs["Base Color"].default_value = (*rgb, 1)
    bsdf.inputs["Metallic"].default_value = metallic
    bsdf.inputs["Roughness"].default_value = roughness
    if name == "Caption graphite":
        mat.node_tree.nodes.remove(bsdf)
        emission = mat.node_tree.nodes.new("ShaderNodeEmission")
        emission.inputs["Color"].default_value = (0.025, 0.04, 0.05, 1)
        emission.inputs["Strength"].default_value = 1
        output = mat.node_tree.nodes.get("Material Output")
        mat.node_tree.links.new(emission.outputs["Emission"], output.inputs["Surface"])
    return mat


def mesh_file(name):
    candidates = [ROOT / "geometry" / "assembly-meshes" / (name + ".stl"),
                  ROOT / "assembly-meshes" / (name + ".stl")]
    for path in candidates:
        if path.exists():
            return path
    raise FileNotFoundError(candidates[0])


def import_stl(path, name, mat, offset=(0, 0, 0)):
    bpy.ops.wm.stl_import(filepath=str(path))
    obj = bpy.context.object
    obj.name = name
    obj.scale = (MM, MM, MM)
    obj.location = Vector(offset) * MM
    obj.data.materials.clear()
    obj.data.materials.append(mat)
    return obj


def cylinder(name, radius, depth, location, mat, vertices=96):
    bpy.ops.mesh.primitive_cylinder_add(vertices=vertices, radius=radius * MM,
                                      depth=depth * MM, location=Vector(location) * MM)
    obj = bpy.context.object
    obj.name = name
    obj.data.materials.append(mat)
    for face in obj.data.polygons:
        face.use_smooth = len(face.vertices) == 4
    return obj


def rounded_box(name, size, location, mat, bevel=0.5):
    bpy.ops.mesh.primitive_cube_add(size=1, location=Vector(location) * MM)
    obj = bpy.context.object
    obj.name = name
    obj.dimensions = Vector(size) * MM
    bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)
    obj.data.materials.append(mat)
    mod = obj.modifiers.new("soft edges", "BEVEL")
    mod.width = bevel * MM
    mod.segments = 3
    obj.modifiers.new("weighted normals", "WEIGHTED_NORMAL")
    return obj


def aim(obj, point):
    obj.rotation_euler = (Vector(point) - obj.location).to_track_quat("-Z", "Y").to_euler()


def camera(position, target, ortho):
    data = bpy.data.cameras.new("Camera")
    data.type = "ORTHO"
    data.ortho_scale = ortho * MM
    data.clip_start = 0.001
    data.clip_end = 10
    obj = bpy.data.objects.new("Camera", data)
    bpy.context.collection.objects.link(obj)
    obj.location = Vector(position) * MM
    aim(obj, Vector(target) * MM)
    bpy.context.scene.camera = obj
    return obj


def camera_text(cam, text, x, y, size, mat):
    global CAPTION_FONT
    if CAPTION_FONT is None:
        for path in [Path("C:/Windows/Fonts/Dengb.ttf"), Path("C:/Windows/Fonts/Deng.ttf"), Path("C:/Windows/Fonts/msyh.ttc")]:
            if path.exists():
                CAPTION_FONT = bpy.data.fonts.load(str(path))
                try:
                    CAPTION_FONT.pack()
                except AttributeError:
                    pass
                break
    data = bpy.data.curves.new("Caption", "FONT")
    data.body = text
    if CAPTION_FONT is not None:
        data.font = CAPTION_FONT
    data.size = size * MM
    data.align_x = "LEFT"
    data.space_character = 1.05
    obj = bpy.data.objects.new(text, data)
    bpy.context.collection.objects.link(obj)
    obj.parent = cam
    obj.location = (x * MM, y * MM, -35 * MM)
    data.materials.append(mat)
    return obj


def setup_scene():
    bpy.ops.object.select_all(action="SELECT")
    bpy.ops.object.delete(use_global=False)
    scene = bpy.context.scene
    bpy.context.preferences.filepaths.save_version = 0
    scene.render.engine = "CYCLES"
    scene.cycles.samples = 40
    scene.cycles.use_denoising = True
    scene.render.resolution_x = 1500
    scene.render.resolution_y = 1150
    scene.render.resolution_percentage = 100
    scene.render.image_settings.file_format = "PNG"
    scene.render.film_transparent = False
    scene.world.color = (0.75, 0.75, 0.75)
    scene.view_settings.view_transform = "AgX"
    scene.unit_settings.system = "METRIC"
    scene.unit_settings.length_unit = "MILLIMETERS"
    world = scene.world
    world.use_nodes = True
    world.node_tree.nodes["Background"].inputs["Color"].default_value = (0.82, 0.85, 0.9, 1)
    world.node_tree.nodes["Background"].inputs["Strength"].default_value = 0.35
    floor = material("Warm studio background", (0.87, 0.89, 0.91), roughness=0.8)
    bpy.ops.mesh.primitive_plane_add(size=0.8, location=(0, 0, -0.003))
    bpy.context.object.name = "Studio floor"
    bpy.context.object.data.materials.append(floor)
    for name, location, power, size in [
        ("Key softbox", (-0.12, -0.09, 0.22), 0.8, 0.16),
        ("Fill softbox", (0.14, -0.01, 0.14), 0.45, 0.13),
        ("Rim softbox", (-0.04, 0.15, 0.20), 0.6, 0.12),
    ]:
        data = bpy.data.lights.new(name, "AREA")
        data.energy = power
        data.shape = "DISK"
        data.size = size
        obj = bpy.data.objects.new(name, data)
        bpy.context.collection.objects.link(obj)
        obj.location = location
        aim(obj, (0, 0, 0.015))
    return scene


def add_screen(offset, black, border):
    # Actual display face is Z=-0.5 in the official reference assembly.
    base = (offset[0], offset[1], DEVICE_Z - 0.5 + offset[2])
    cylinder("LCD black border (illustration)", 23.95, 0.04,
             (base[0], base[1], base[2] + 0.03), border)
    cylinder("LCD dark face (illustration)", 22.84, 0.05,
             (base[0], base[1], base[2] + 0.06), black)


def render_front():
    scene = setup_scene()
    body = material("Graphite polymer", (0.055, 0.073, 0.09), roughness=0.44)
    orange = material("Burnt orange front bezel", (0.89, 0.22, 0.045), roughness=0.4)
    cap = material("Graphite magnetic cassette", (0.085, 0.105, 0.12), roughness=0.45)
    tpu = material("Soft gasket", (0.025, 0.03, 0.032), roughness=0.85)
    pcb = material("Board reference", (0.035, 0.12, 0.16), roughness=0.46)
    black = material("Dark LCD face", (0.012, 0.035, 0.041), metallic=0.2, roughness=0.22)
    border = material("LCD border", (0.008, 0.01, 0.012), roughness=0.3)
    text_mat = material("Caption graphite", (0.06, 0.09, 0.11), roughness=1)
    for name, mat in [("main_body", body), ("front_bezel", orange),
                      ("magnet_tray", cap), ("magnet_retainer", cap), ("screen_gasket", tpu)]:
        import_stl(mesh_file(name), name, mat)
    import_stl(ROOT / "reference" / "official-assembly.stl", "Official board reference", pcb,
               (0, 0, DEVICE_Z))
    add_screen((0, 0, 0), black, border)
    cam = camera((105, -142, 110), (0, 0, CASE_H * 0.48), 109)
    camera_text(cam, "ESP32-S3-LCD-1.85", -49, 35, 3.1, text_mat)
    camera_text(cam, "磁吸外壳 · 尺寸试装版", -49, 30.5, 2.0, text_mat)
    camera_text(cam, "基于真实 CAD 几何；屏幕为外观示意", -49, -38, 1.65, text_mat)
    scene.render.filepath = str(OUT / "front-3quarter.png")
    bpy.ops.wm.save_as_mainfile(filepath=str(OUT / "enclosure-assembly.blend"))
    bpy.ops.render.render(write_still=True)


def render_exploded():
    scene = setup_scene()
    body = material("Graphite polymer", (0.055, 0.073, 0.09), roughness=0.44)
    orange = material("Burnt orange front bezel", (0.89, 0.22, 0.045), roughness=0.4)
    silver = material("Cassette inner face", (0.46, 0.52, 0.56), metallic=0.18, roughness=0.4)
    magnet_mat = material("Sample nickel magnets", (0.50, 0.55, 0.57), metallic=0.75, roughness=0.3)
    gasket = material("Soft gasket", (0.025, 0.03, 0.032), roughness=0.85)
    board_mat = material("Official board reference", (0.025, 0.13, 0.19), roughness=0.45)
    battery_mat = material("Battery envelope (illustration)", (0.62, 0.44, 0.16), metallic=0.28, roughness=0.48)
    black = material("Dark LCD face", (0.012, 0.035, 0.041), metallic=0.2, roughness=0.22)
    border = material("LCD border", (0.008, 0.01, 0.012), roughness=0.3)
    text_mat = material("Caption graphite", (0.06, 0.09, 0.11), roughness=1)
    tray_offset = (-69, -6, 0)
    lid_offset = (69, -6, 0)
    import_stl(mesh_file("main_body"), "Main body", body)
    if (ROOT / "geometry" / "assembly-meshes" / "battery_envelope.stl").exists():
        import_stl(mesh_file("battery_envelope"), "Maximum battery envelope - illustration", battery_mat)
    import_stl(mesh_file("front_bezel"), "Lifted front bezel", orange, (0, 0, 42))
    import_stl(mesh_file("screen_gasket"), "Lifted gasket", gasket, (0, 0, 35))
    import_stl(mesh_file("magnet_tray"), "Magnet tray - inner pockets visible", silver, tray_offset)
    import_stl(mesh_file("magnet_retainer"), "Magnet retaining lid", silver, lid_offset)
    import_stl(ROOT / "reference" / "official-assembly.stl", "Lifted official board", board_mat,
               (0, 0, DEVICE_Z + 21))
    add_screen((0, 0, 21), black, border)
    # Only four loose sample magnets are pictured; pocket count is not installed quantity.
    for index in range(min(4, MAG_COUNT)):
        angle = math.radians(MAG_PHASE + index * 360 / MAG_COUNT)
        cylinder("Loose sample magnet %d" % (index + 1), 2.5, MAG_T,
                 (tray_offset[0] + MAG_R * math.cos(angle),
                  tray_offset[1] + MAG_R * math.sin(angle), MAG_FLOOR + MAG_T / 2 + 8),
                 magnet_mat, vertices=48)
    cam = camera((180, -255, 215), (0, 0, CASE_H * 0.68), 230)
    camera_text(cam, "外壳结构 · 爆炸图", -106, 76, 5.2, text_mat)
    camera_text(cam, "磁铁托盘（内侧）", -103, -73, 2.8, text_mat)
    camera_text(cam, "主壳、板卡与电池仓", -18, -73, 2.8, text_mat)
    camera_text(cam, "磁铁压盖", 64, -73, 2.8, text_mat)
    camera_text(cam, "预留 24 孔 / 适配 Ø5 × 1 mm 磁铁 / 图中 4 颗仅作示意，安装数量待确认",
                -106, -80, 2.2, text_mat)
    camera_text(cam, "电池按最大尺寸包络示意，非实际外观", -106, -85, 2.0, text_mat)
    scene.render.filepath = str(OUT / "exploded-rear.png")
    bpy.ops.wm.save_as_mainfile(filepath=str(OUT / "enclosure-exploded.blend"))
    bpy.ops.render.render(write_still=True)


if "--only-exploded" not in sys.argv:
    render_front()
render_exploded()
print("PREVIEWS_COMPLETE", OUT)
