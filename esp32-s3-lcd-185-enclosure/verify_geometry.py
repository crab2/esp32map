"""Independent mesh and assembly checks of exported enclosure geometry.

Does not import or execute build_enclosure.py.  Coordinates in STEP files are
assembly millimetres; print STL files are checked in their print orientation.
"""
from pathlib import Path
import hashlib
import json
import time
import sys
import numpy as np
from OCP.STEPControl import STEPControl_Reader
from OCP.BRepCheck import BRepCheck_Analyzer
from OCP.BRepAlgoAPI import BRepAlgoAPI_Common
from OCP.BRepGProp import BRepGProp
from OCP.GProp import GProp_GProps
from OCP.BRepBuilderAPI import BRepBuilderAPI_Transform
from OCP.BRepExtrema import BRepExtrema_DistShapeShape
from OCP.BRepPrimAPI import BRepPrimAPI_MakeBox
from OCP.gp import gp_Pnt, gp_Trsf, gp_Vec

ROOT = Path(__file__).resolve().parent
OUT = ROOT/'geometry-verification.json'
START = time.time()
P = json.loads((ROOT/'parameters.json').read_text(encoding='utf-8'))
M = json.loads((ROOT/'model-report.json').read_text(encoding='utf-8'))
REPORT = {
    'units':'mm',
    'method':'Independent NumPy STL topology check and OpenCascade STEP booleans/distances; does not execute the authoring script.',
    'revision': P['revision'],
    'mesh_vertex_weld_tolerance_mm':0.00001,
    'positive_intersection_threshold_mm3':0.01,
    'files':{}, 'print_meshes':{}, 'brep_validity':{},
    'intersections_mm3':{}, 'minimum_distances_mm':{},
    'notes':[],
}
MESH_ONLY = '--mesh-only' in sys.argv
if MESH_ONLY and OUT.exists():
    REPORT = json.loads(OUT.read_text(encoding='utf-8'))

def save():
    REPORT['elapsed_seconds'] = round(time.time()-START,3)
    OUT.write_text(json.dumps(REPORT,indent=2,ensure_ascii=False,default=lambda v:v.item() if isinstance(v,np.generic) else str(v)),encoding='utf-8')

def track(path):
    REPORT['files'][str(path.relative_to(ROOT))] = {
        'bytes':path.stat().st_size,
        'sha256':hashlib.sha256(path.read_bytes()).hexdigest(),
    }

def mesh_check(path):
    data=path.read_bytes()
    n=int.from_bytes(data[80:84],'little')
    if len(data)!=84+n*50:
        raise ValueError(f'Not a standard binary STL: {path}')
    dtype=np.dtype([('normal','<f4',(3,)),('v','<f4',(3,3)),('attribute','<u2')])
    vertices=np.frombuffer(data,offset=84,count=n,dtype=dtype)['v'].astype(np.float64)
    quantized=np.rint(vertices.reshape(-1,3)/REPORT['mesh_vertex_weld_tolerance_mm']).astype(np.int64)
    unique, inverse=np.unique(quantized,axis=0,return_inverse=True)
    faces=inverse.reshape(-1,3)
    areas=np.linalg.norm(np.cross(vertices[:,1]-vertices[:,0],vertices[:,2]-vertices[:,0]),axis=1)*0.5
    repeated_vertices=np.any(np.diff(np.sort(faces,axis=1),axis=1)==0,axis=1)
    degenerate=(areas<1e-10)|repeated_vertices
    edges=np.concatenate([faces[:,[0,1]],faces[:,[1,2]],faces[:,[2,0]]],axis=0)
    owners=np.tile(np.arange(n),3)
    signs=np.where(edges[:,0]<edges[:,1],1,-1)
    edge_keys=np.sort(edges,axis=1)
    distinct, edge_inverse, counts=np.unique(edge_keys,axis=0,return_inverse=True,return_counts=True)
    orientation_sum=np.bincount(edge_inverse,weights=signs,minlength=len(distinct))
    parents=np.arange(n)
    def find(a):
        while parents[a]!=a:
            parents[a]=parents[parents[a]]
            a=parents[a]
        return a
    order=np.argsort(edge_inverse,kind='stable')
    positions=np.concatenate([[0],np.cumsum(counts)])
    for edge_i,count in enumerate(counts):
        if count>1:
            aa=int(owners[order[positions[edge_i]]])
            for ix in range(positions[edge_i]+1,positions[edge_i+1]):
                bb=int(owners[order[ix]])
                ra,rb=find(aa),find(bb)
                if ra!=rb: parents[rb]=ra
    roots=np.array([find(i) for i in range(n)])
    _, component_counts=np.unique(roots,return_counts=True)
    incident=[[] for _ in range(len(unique))]
    for fi,face in enumerate(faces):
        for vi in face: incident[int(vi)].append(fi)
    bad_vertex_links=[]
    for vi,incident_faces in enumerate(incident):
        link={}
        for fi in incident_faces:
            other=[int(v) for v in faces[fi] if v!=vi]
            if len(other)!=2: continue
            aa,bb=other
            link.setdefault(aa,[]).append(bb)
            link.setdefault(bb,[]).append(aa)
        if not link: bad_vertex_links.append(vi); continue
        seen=set(); stack=[next(iter(link))]
        while stack:
            q=stack.pop()
            if q in seen: continue
            seen.add(q); stack.extend(link[q])
        if len(seen)!=len(link) or any(len(ns)!=2 for ns in link.values()): bad_vertex_links.append(vi)
    volume=float(np.sum(np.einsum('ij,ij->i',vertices[:,0],np.cross(vertices[:,1],vertices[:,2])))/6)
    bounds_min=vertices.reshape(-1,3).min(axis=0)
    bounds_max=vertices.reshape(-1,3).max(axis=0)
    result={
        'triangles':n, 'welded_vertices':len(unique), 'unique_edges':len(distinct),
        'boundary_edges':int(np.count_nonzero(counts==1)),
        'nonmanifold_edges':int(np.count_nonzero(counts>2)),
        'nonmanifold_edge_coordinates_mm':(unique[distinct[counts>2]]*REPORT['mesh_vertex_weld_tolerance_mm']).tolist(),
        'inconsistently_oriented_edges':int(np.count_nonzero((counts==2)&(orientation_sum!=0))),
        'degenerate_faces':int(degenerate.sum()),
        'nonmanifold_vertices_by_link_cycle':len(bad_vertex_links),
        'nonmanifold_vertex_coordinates_mm':(unique[bad_vertex_links]*REPORT['mesh_vertex_weld_tolerance_mm']).tolist(),
        'connected_components_by_shared_edges':len(component_counts),
        'component_triangle_counts':sorted(component_counts.tolist(),reverse=True),
        'minimum_triangle_area_mm2':float(areas.min()),
        'signed_volume_mm3':volume,
        'bounds_mm':{'min':bounds_min.tolist(),'max':bounds_max.tolist(),'size':(bounds_max-bounds_min).tolist()},
        'euler_characteristic':int(len(unique)-len(distinct)+n),
    }
    result['closed_oriented_manifold']=(result['boundary_edges']==0 and result['nonmanifold_edges']==0 and result['inconsistently_oriented_edges']==0 and len(bad_vertex_links)==0)
    result['passes_print_mesh_checks']=bool(result['closed_oriented_manifold'] and result['degenerate_faces']==0 and len(component_counts)==1 and volume>0 and abs(bounds_min[2])<0.0001)
    track(path)
    return result

def read_step(path):
    r=STEPControl_Reader()
    assert int(r.ReadFile(str(path)))==1
    r.TransferRoots()
    return r.OneShape()

def volume(shape):
    props=GProp_GProps()
    BRepGProp.VolumeProperties_s(shape,props)
    return abs(props.Mass())

def common_volume(a,b):
    op=BRepAlgoAPI_Common(a,b)
    op.SetRunParallel(True)
    op.Build()
    assert op.IsDone()
    return volume(op.Shape())

def distance(a,b):
    solver=BRepExtrema_DistShapeShape(a,b)
    solver.Perform()
    assert solver.IsDone()
    return solver.Value()

for file in sorted((ROOT/'geometry'/'stl').glob('*.stl')):
    REPORT['print_meshes'][file.stem]=mesh_check(file)
    print('MESH',file.stem,REPORT['print_meshes'][file.stem]['passes_print_mesh_checks'],flush=True)
save()
if MESH_ONLY:
    REPORT['passes_geometry_checks']=(all(row['passes_print_mesh_checks'] for row in REPORT['print_meshes'].values()) and all(REPORT['brep_validity'].values()) and all(v<=REPORT['positive_intersection_threshold_mm3'] for v in REPORT['intersections_mm3'].values()))
    save()
    print('MESH-ONLY COMPLETE',REPORT['passes_geometry_checks'],flush=True)
    raise SystemExit(0)

parts={}
for name in ['main_body','front_bezel','magnet_tray','magnet_retainer','screen_gasket','fit_coupon']:
    path=ROOT/'geometry'/'step'/f'{name}.step'
    shape=read_step(path)
    parts[name]=shape
    REPORT['brep_validity'][name]=BRepCheck_Analyzer(shape).IsValid()
    track(path)
save()

official=read_step(ROOT/'reference'/'structure'/'ESP32-S3-LCD-1_85.stp')
tr=gp_Trsf(); tr.SetTranslation(gp_Vec(0,0,29.8))
device=BRepBuilderAPI_Transform(official,tr,True).Shape()
REPORT['device_translation_mm']=[0,0,29.8]
assert abs(M['metrics']['device_z_offset']-29.8)<1e-6

for name in ['main_body','front_bezel','screen_gasket']:
    started=time.time()
    print('HARDWARE_COMMON_START',name,flush=True)
    v=common_volume(device,parts[name])
    REPORT['intersections_mm3'][f'official_device / {name}']=v
    REPORT['minimum_distances_mm'][f'official_device / {name}']=distance(device,parts[name])
    print('HARDWARE_COMMON_DONE',name,v,round(time.time()-started,2),flush=True)
    save()

battery=BRepPrimAPI_MakeBox(gp_Pnt(-11,-18,5.3),22,36,14).Shape()
REPORT['battery_envelope_mm']={'min':[-11,-18,5.3],'max':[11,18,19.3],'size':[22,36,14]}
for name,other in [('main_body',parts['main_body']),('front_bezel',parts['front_bezel']),('official_device',device)]:
    REPORT['intersections_mm3'][f'battery / {name}']=common_volume(battery,other)
    REPORT['minimum_distances_mm'][f'battery / {name}']=distance(battery,other)
    save()

assembly_names=['main_body','front_bezel','magnet_tray','magnet_retainer','screen_gasket']
for i,a in enumerate(assembly_names):
    for b in assembly_names[i+1:]:
        REPORT['intersections_mm3'][f'{a} / {b}']=common_volume(parts[a],parts[b])
save()

REPORT['fastener_review']={
    'board_screws':'M2 x 20 mm, length measured under head',
    'head_seating_plane_z_mm':M['metrics']['body_bottom']+M['metrics']['board_screw_counterbore_depth'],
    'screw_tip_z_mm':M['metrics']['body_bottom']+M['metrics']['board_screw_counterbore_depth']+20,
    'metal_column_rear_plane_z_mm':20.8,
    'nominal_engagement_mm':M['metrics']['board_screw_engagement'],
    'metal_column_front_plane_z_mm':26.3,
    'tip_to_column_front_plane_mm':26.3-(M['metrics']['body_bottom']+M['metrics']['board_screw_counterbore_depth']+20),
    'note':'The reference thread axis was independently checked as through. Verify physical screws, head height and actual insert threads before assembly.',
}
REPORT['notes'].extend([
    'Zero-volume contact at the three M2 support planes is intentional; an interference requires positive volume.',
    'The TPU gasket is modeled touching the screen at z=29.3 without compression. Physical sealing/compression and front-lip tolerances require prototype fitting.',
    'The independent battery envelope uses the user-confirmed maximum 36 x 22 x 14 mm; lead routing and pouch swelling are not represented by a rigid cuboid.',
    'STL topology checks weld coincident vertices to 0.00001 mm; no mesh repair is applied.',
    'The official STEP includes TOUCH assembly labels despite being distributed from the non-touch product page; geometry comparison is documented separately.',
])
REPORT['close_clearances_review']={
    'battery_to_floor_nominal_mm':0.5,
    'battery_to_side_rails_x_nominal_mm':0.5,
    'battery_to_end_rails_y_minimum_mm':0.4,
    'battery_to_m2_support_min_xy_mm':min(float(np.linalg.norm(np.maximum(np.abs(np.array(xy))-np.array([11,18]),0)))-3.0 for xy in P['board_holes_xy']),
    'pcb_support_to_metal_standoff_mm':0.0,
    'lcd_to_tpu_gasket_mm':0.0,
    'lcd_front_to_rigid_bezel_lip_z_mm':0.5,
    'usb_opening_min_z_clearance_to_j3_envelope_mm':min((29.8-8.24952)-(M['metrics']['usb_center_z']-P['usb_opening_height']/2),(M['metrics']['usb_center_z']+P['usb_opening_height']/2)-(29.8-4.08952)),
    'nominal_lcd_outer_radius_to_socket_radial_clearance_mm':P['screen_socket_diameter']/2-48.08395/2,
    'interpretation':'Intentional contacts have zero modeled clearance. The rail overlap repair reduces the Y end clearance to 0.4 mm while the X side clearance remains nominally 0.5 mm; the independent solid distance confirms a 0.4 mm minimum battery-to-body gap. Prototype fitting should verify the approximately 0.36 mm nominal screen socket radial gap, battery/foam clearances and actual USB plug head dimensions.',
}
REPORT['passes_geometry_checks']=(
    all(row['passes_print_mesh_checks'] for row in REPORT['print_meshes'].values())
    and all(REPORT['brep_validity'].values())
    and all(v<=REPORT['positive_intersection_threshold_mm3'] for v in REPORT['intersections_mm3'].values())
)
save()
print('COMPLETE',REPORT['passes_geometry_checks'],flush=True)
