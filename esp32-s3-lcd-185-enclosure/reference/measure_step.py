"""Read-only measurement of the manufacturer STEP assembly using OpenCascade."""
from pathlib import Path
import json
from OCP.STEPCAFControl import STEPCAFControl_Reader
from OCP.TDocStd import TDocStd_Document
from OCP.TCollection import TCollection_ExtendedString
from OCP.TDF import TDF_Label
from OCP.collections import Sequence_TDF_Label as TDF_LabelSequence
from OCP.TDataStd import TDataStd_Name
from OCP.XCAFDoc import XCAFDoc_DocumentTool
from OCP.Bnd import Bnd_Box
from OCP.BRepBndLib import BRepBndLib
from OCP.TopLoc import TopLoc_Location
from OCP.BRepMesh import BRepMesh_IncrementalMesh
from OCP.StlAPI import StlAPI_Writer
from OCP.BRepAdaptor import BRepAdaptor_Surface
from OCP.TopExp import TopExp_Explorer
from OCP.TopAbs import TopAbs_FACE
from OCP.TopoDS import TopoDS
from OCP.GeomAbs import GeomAbs_Cylinder
from OCP.BRepClass3d import BRepClass3d_SolidClassifier
from OCP.gp import gp_Pnt

ROOT = Path(__file__).resolve().parent
STEP = ROOT / 'structure' / 'ESP32-S3-LCD-1_85.stp'

def method(obj, name, *args):
    fn = getattr(obj, name + '_s', None) or getattr(obj, name)
    return fn(*args)

def label_name(label):
    attr = TDataStd_Name()
    if label.FindAttribute(TDataStd_Name.GetID_s(), attr):
        return attr.Get().ToExtString()
    return ''

def bbox(shape):
    box = Bnd_Box()
    BRepBndLib.AddOptimal_s(shape, box, False, False)
    if box.IsVoid():
        return None
    lo, hi = box.CornerMin(), box.CornerMax()
    b = [lo.X(), lo.Y(), lo.Z(), hi.X(), hi.Y(), hi.Z()]
    return {
        'min': [round(v, 5) for v in b[:3]],
        'max': [round(v, 5) for v in b[3:]],
        'size': [round(b[i+3] - b[i], 5) for i in range(3)],
        'center': [round((b[i+3] + b[i]) / 2, 5) for i in range(3)],
    }

doc = TDocStd_Document(TCollection_ExtendedString('measurement'))
reader = STEPCAFControl_Reader()
reader.SetNameMode(True)
status = reader.ReadFile(str(STEP))
assert int(status) == 1, status
assert reader.Transfer(doc)
st = XCAFDoc_DocumentTool.ShapeTool_s(doc.Main())
free = TDF_LabelSequence()
st.GetFreeShapes(free)
rows = []

def visit(label, parent_location, parent_path, depth):
    ref = TDF_Label()
    is_reference = method(st, 'IsReference', label)
    if is_reference:
        method(st, 'GetReferredShape', label, ref)
        location = parent_location.Multiplied(method(st, 'GetLocation', label))
    else:
        ref = label
        location = parent_location
    name = label_name(ref) or label_name(label)
    path = parent_path + [name]
    shape = method(st, 'GetShape', ref).Moved(location)
    row = {'name': name, 'path': '/'.join(path), 'depth': depth, 'bbox_mm': bbox(shape)}
    if name == 'SMTSO-M2-4ET':
        row['cylindrical_faces'] = []
        explorer = TopExp_Explorer(shape, TopAbs_FACE)
        while explorer.More():
            face = method(TopoDS, 'Face', explorer.Current())
            surface = BRepAdaptor_Surface(face)
            if surface.GetType() == GeomAbs_Cylinder:
                cyl = surface.Cylinder()
                axis = cyl.Axis()
                p, direction = axis.Location(), axis.Direction()
                row['cylindrical_faces'].append({
                    'radius_mm': round(cyl.Radius(), 5),
                    'axis_point_mm': [round(p.X(),5),round(p.Y(),5),round(p.Z(),5)],
                    'axis_direction': [round(direction.X(),5),round(direction.Y(),5),round(direction.Z(),5)],
                    'bbox_mm': bbox(face),
                })
            explorer.Next()
        center = row['bbox_mm']['center']
        row['bore_axis_states'] = []
        for z in [-8.99, -8.5, -7.0, -5.5, -4.0, -3.51]:
            classifier = BRepClass3d_SolidClassifier(shape, gp_Pnt(center[0], center[1], z), 1e-6)
            row['bore_axis_states'].append({'z_mm': z, 'state': str(classifier.State())})
    rows.append(row)
    children = TDF_LabelSequence()
    method(st, 'GetComponents', ref, children, False)
    for index in range(1, children.Length()+1):
        visit(children.Value(index), location, path, depth+1)

for index in range(1, free.Length()+1):
    visit(free.Value(index), TopLoc_Location(), [], 0)

result = {
    'source': str(STEP),
    'units': 'mm',
    'variant_warning': 'STEP header and multiple assembly names contain TOUCH although the archive is linked from the non-touch product page. Treat the model as auxiliary until the non-touch dimension drawing and actual hardware are compared.',
    'coordinate_note': 'Original manufacturer STEP coordinates; do not assume axes match the enclosure CAD.',
    'assemblies_and_parts': rows,
}
by_name = {}
for row in rows:
    if row['bbox_mm']:
        by_name.setdefault(row['name'], []).append(row['bbox_mm'])
result['key_features_mm'] = {
    'complete_assembly': by_name['ESP32-S3-TOUCH-LCD-1_85_ASM'][0],
    'lcd_with_flex_tail': by_name['H0185Y005'][0],
    'pcb': by_name['BOARD'][0],
    'm2_standoffs': by_name['SMTSO-M2-4ET'],
    'usb_c_J3_assembly': by_name['J3_ASM'][0],
    'side_key_1': by_name['KEY1_ASM'][0],
    'side_key_2': by_name['KEY2_ASM'][0],
    'side_key_3': by_name['KEY3_ASM'][0],
    'micro_sd_socket': by_name['TF1_ASM'][0],
    'pmma': by_name['ESP32-S3-LCD-1_85INCH-PMMA'][0],
    'm2_bore_note': 'Each SMTSO-M2-4ET part contains coaxial radius-1.0-mm internal cylindrical thread surfaces from z=-8.9 to -3.6, split at 0.4-mm pitch. End chamfers continue to the standoff z=-9 and -3.5 end planes. The actual thread and permissible screw engagement must be verified on hardware; 2-3 mm engagement is a provisional enclosure design choice. STEP does not establish metal composition.',
}
result['comparison_with_nontouch_drawing'] = {
    'drawing_display_outer_diameter_mm': 48.08,
    'drawing_active_diameter_mm': 45.68,
    'drawing_pcb_width_height_mm': [47.86, 49.69],
    'drawing_front_assembly_height_mm': 49.95,
    'step_lcd_max_width_mm': by_name['H0185Y005'][0]['size'][0],
    'step_lcd_total_height_including_flex_mm': by_name['H0185Y005'][0]['size'][1],
    'interpretation': 'LCD width matches 48.08 nominal within 0.004 mm; PCB shape differs by approximately 0.03 mm in width and 0.014 mm in height. The STEP flex tail exceeds the drawing front envelope by approximately 0.53 mm. Hardware fit and variant must be checked physically; the TOUCH labels alone do not establish that this is the wrong mechanical model.',
}
(ROOT/'hardware-measurements.json').write_text(json.dumps(result, indent=2), encoding='utf-8')
for row in rows:
    if row['depth'] <= 2 or any(token in row['name'].upper() for token in ['SMTSO', 'USB', 'TYPE', 'BOARD', 'PMMA', 'H0185']):
        print(row['depth'], row['name'], row['bbox_mm'])
print('Total assembly/part occurrences:', len(rows))
whole = reader.Reader().OneShape()
BRepMesh_IncrementalMesh(whole, 0.12, False, 0.25, True).Perform()
writer = StlAPI_Writer()
writer.ASCIIMode = False
assert writer.Write(whole, str(ROOT/'official-assembly.stl'))
print('Exported official-assembly.stl')
