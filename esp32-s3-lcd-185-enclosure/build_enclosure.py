"""Parametric millimetre CAD, OpenCascade 8.0.1.

Run .venv/Scripts/python.exe build_enclosure.py.  Edits belong in parameters.json.
Hardware coordinates come from the Waveshare supplied STEP; its header says
TOUCH even though it is distributed from the non-touch product page.
All generated enclosure parts are original geometry, not a modified board model.
"""
from pathlib import Path
import json, math
from OCP.gp import gp_Pnt, gp_Dir, gp_Ax1, gp_Ax2, gp_Trsf, gp_Vec
from OCP.BRepPrimAPI import BRepPrimAPI_MakeCylinder, BRepPrimAPI_MakeBox, BRepPrimAPI_MakeCone, BRepPrimAPI_MakeRevol
from OCP.BRepBuilderAPI import BRepBuilderAPI_MakePolygon, BRepBuilderAPI_MakeFace, BRepBuilderAPI_Transform
from OCP.BRepAlgoAPI import BRepAlgoAPI_Cut, BRepAlgoAPI_Fuse, BRepAlgoAPI_Common
from OCP.BRepCheck import BRepCheck_Analyzer
from OCP.BRepMesh import BRepMesh_IncrementalMesh
from OCP.BRepGProp import BRepGProp
from OCP.GProp import GProp_GProps
from OCP.Bnd import Bnd_Box
from OCP.BRepBndLib import BRepBndLib
from OCP.StlAPI import StlAPI_Writer
from OCP.STEPControl import STEPControl_Writer, STEPControl_AsIs
from OCP.TopExp import TopExp_Explorer
from OCP.TopAbs import TopAbs_SOLID

ROOT = Path(__file__).resolve().parent
P = json.loads((ROOT / 'parameters.json').read_text(encoding='utf-8'))
OUT = ROOT / 'geometry'
for sub in ('stl', 'step', 'assembly-meshes'):
    (OUT / sub).mkdir(parents=True, exist_ok=True)

def cylinder(r, z0, h, x=0, y=0, direction=(0,0,1)):
    return BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(x,y,z0), gp_Dir(*direction)), r, h).Shape()

def box(x0,y0,z0,dx,dy,dz):
    return BRepPrimAPI_MakeBox(gp_Pnt(x0,y0,z0),dx,dy,dz).Shape()

def revolve(profile):
    poly = BRepBuilderAPI_MakePolygon()
    for r,z in profile:
        poly.Add(gp_Pnt(r,0,z))
    poly.Close()
    face = BRepBuilderAPI_MakeFace(poly.Wire()).Face()
    return BRepPrimAPI_MakeRevol(face,gp_Ax1(gp_Pnt(0,0,0),gp_Dir(0,0,1))).Shape()

def boolean(a,b,op):
    obj = op(a,b)
    obj.Build()
    if not obj.IsDone():
        raise RuntimeError('Boolean failed')
    return obj.Shape()

def cut(a,b): return boolean(a,b,BRepAlgoAPI_Cut)
def fuse(a,b): return boolean(a,b,BRepAlgoAPI_Fuse)
def common(a,b): return boolean(a,b,BRepAlgoAPI_Common)

def translate(s,x=0,y=0,z=0):
    t=gp_Trsf(); t.SetTranslation(gp_Vec(x,y,z))
    return BRepBuilderAPI_Transform(s,t,True).Shape()

def flip_front_for_print(s, top_z):
    t=gp_Trsf(); t.SetRotation(gp_Ax1(gp_Pnt(0,0,0),gp_Dir(1,0,0)), math.pi)
    return translate(BRepBuilderAPI_Transform(s,t,True).Shape(), z=top_z)

def annulus(ro,ri,z,h):
    return cut(cylinder(ro,z,h),cylinder(ri,z-0.1,h+0.2))

def polar(r,a):
    t=math.radians(a); return r*math.cos(t), r*math.sin(t)

def countersink(shape,x,y,z,up=True):
    # 90-degree flat head. Head dimensions remain printer/fastener dependent.
    rr=P['case_screw_clearance']/2; rh=P['case_screw_head_diameter']/2
    hh=rh-rr
    if up:
        cone=BRepPrimAPI_MakeCone(gp_Ax2(gp_Pnt(x,y,z-hh),gp_Dir(0,0,1)),rr,rh,hh+0.001).Shape()
    else:
        cone=BRepPrimAPI_MakeCone(gp_Ax2(gp_Pnt(x,y,z),gp_Dir(0,0,1)),rh,rr,hh+0.001).Shape()
    return cut(shape,cone)

def volume(s):
    props=GProp_GProps(); BRepGProp.VolumeProperties_s(s,props); return props.Mass()

def bounds(s):
    b=Bnd_Box(); BRepBndLib.AddOptimal_s(s,b)
    lo,hi=b.CornerMin(),b.CornerMax()
    return {'min':[lo.X(),lo.Y(),lo.Z()], 'max':[hi.X(),hi.Y(),hi.Z()],
            'size':[hi.X()-lo.X(),hi.Y()-lo.Y(),hi.Z()-lo.Z()]}

def solid_count(s):
    it=TopExp_Explorer(s,TopAbs_SOLID); n=0
    while it.More(): n+=1; it.Next()
    return n

def export_stl(s,path):
    BRepMesh_IncrementalMesh(s,0.035,False,0.12,True).Perform()
    writer=StlAPI_Writer(); writer.ASCIIMode=False
    if not writer.Write(s,str(path)):
        raise RuntimeError('STL write failed: '+str(path))

def export_step(shapes,path):
    writer=STEPControl_Writer()
    for s in shapes: writer.Transfer(s,STEPControl_AsIs)
    code=writer.Write(str(path))
    if int(code)!=1: raise RuntimeError('STEP write failed: '+str(code))

R=P['case_diameter']/2
Ri=R-P['wall']
tray_top=P['magnet_skin']+P['magnet_pocket_depth']
body_bottom=tray_top+P['magnet_retainer_thickness']
floor_top=body_bottom+P['floor']
board_support_top=floor_top+P['battery_thickness_max']+P['battery_vertical_allowance']
device_z_offset=board_support_top-P['board_column_rear_z_in_reference']
display_front=device_z_offset+P['display_front_z_in_reference']
case_top=display_front+P['screen_gasket_thickness']+P['front_lip_thickness']
body_top=case_top-P['bezel_thickness']
assert P['magnet_pocket_depth']>=P['magnet_thickness']+0.1
assert P['magnet_pitch_radius']+P['magnet_pocket_diameter']/2<R-2
assert P['front_window_diameter']>45.68
screw_xy=[polar(P['case_screw_radius'],a) for a in (45,135,225,315)]
magnet_xy=[polar(P['magnet_pitch_radius'],P['magnet_start_degrees']+360*i/P['magnet_positions']) for i in range(P['magnet_positions'])]
for x,y in magnet_xy:
    for sx,sy in screw_xy:
        assert math.hypot(x-sx,y-sy)>(P['magnet_pocket_diameter']+P['case_screw_head_diameter'])/2+0.3

# Main enclosure: floor, thin circular wall, screw towers, board supports.
outer=revolve([(0,body_bottom),(R-0.6,body_bottom),(R,body_bottom+0.6),
               (R,body_top-0.5),(R-0.5,body_top),(0,body_top)])
body=cut(outer,cylinder(Ri,floor_top,body_top-floor_top+1))
for x,y in screw_xy:
    tower=common(cylinder(3.0,body_bottom,body_top-body_bottom,x,y),outer)
    body=fuse(body,tower)
    body=cut(body,cylinder(P['insert_bore_diameter']/2,body_bottom-0.1,P['insert_length']+0.1,x,y))
    body=cut(body,cylinder(P['insert_bore_diameter']/2,body_top-P['insert_length'],P['insert_length']+0.1,x,y))
for x,y in P['board_holes_xy']:
    body=fuse(body,cylinder(3.0,floor_top-0.05,board_support_top-floor_top+0.05,x,y))
    body=cut(body,cylinder(1.15,body_bottom-0.1,board_support_top-body_bottom+0.2,x,y))
    body=cut(body,cylinder(2.2,body_bottom-0.1,P['board_screw_counterbore_depth']+0.1,x,y))

# Battery footprint 36 x 22 max; shallow rails, thin strap beneath floor.
bw=P['battery_width_max']; bl=P['battery_length_max']; bc=P['battery_xy_clearance_each_side']
railx=bw/2+bc; raily=bl/2+bc
for side in (-1,1):
    x=side*railx-(0.8 if side<0 else 0)
    for ya,yb in ((-raily,-2.2),(2.2,raily)):
        body=fuse(body,box(x,ya,floor_top-0.03,0.8,yb-ya,1.23))
    # Overlap each longitudinal rail at its corner; line-only joins are non-manifold.
    ystart=(-raily-0.8) if side<0 else (raily-0.1)
    body=fuse(body,box(-railx-0.8,ystart,floor_top-0.03,2*railx+1.6,0.9,1.23))
for x in (-13.5,13.5):
    body=cut(body,box(x-0.75,-1.7,body_bottom-0.1,1.5,3.4,P['floor']+0.2))
body=cut(body,box(-14.3,-1.8,body_bottom-0.05,28.6,3.6,1.05))

# USB straight plug tunnel points towards -Y. Card slot stays inside.
usb_z=device_z_offset+P['usb_z_in_reference']
body=cut(body,box(P['usb_x']-P['usb_opening_width']/2,-R-2,usb_z-P['usb_opening_height']/2,
                  P['usb_opening_width'],R-19,P['usb_opening_height']))
button_z=device_z_offset+P['button_z_in_reference']
for a in P['button_angles_degrees']:
    x,y=polar(20,a); dx,dy=polar(1,a)
    body=cut(body,cylinder(P['button_probe_diameter']/2,button_z,R-18,x,y,(dx,dy,0)))

# Integral lanyard eye on -X, opposite service buttons. Its bottom is on bed.
lug=fuse(box(-36,-4.5,body_bottom,5,9,8),cylinder(4.5,body_bottom,8,-36,0))
lug=cut(lug,cylinder(1.7,body_bottom-0.1,8.2,-36.5,0))
body=fuse(body,lug)

# Front bezel: front face down for printing; internal locating lip is notched.
bezel=revolve([(0,body_top),(R,body_top),(R,case_top-0.8),(R-0.8,case_top),(0,case_top)])
bezel=cut(bezel,cylinder(P['front_window_diameter']/2,body_top-2,6))
bezel=cut(bezel,cylinder(P['screen_socket_diameter']/2,body_top-0.1,P['bezel_thickness']-P['front_lip_thickness']+0.1))
# The LCD has broad non-circular lower shoulders, not just a narrow FPC tail.
# Preserve the optical aperture and enlarge only the hidden rear-side pocket.
bezel=cut(bezel,cylinder(P['screen_socket_diameter']/2,body_top-0.1,
                         P['bezel_thickness']-P['front_lip_thickness']+0.1,
                         y=-P['screen_lower_clearance_shift']))
bezel=cut(bezel,box(-P['screen_fpc_relief_width']/2,-28.0,body_top-0.1,
                   P['screen_fpc_relief_width'],7.0,P['bezel_thickness']-P['front_lip_thickness']+0.1))
lip=annulus(Ri-0.3,Ri-1.8,body_top-1.2,1.3)
for x,y in screw_xy: lip=cut(lip,cylinder(3.4,body_top-1.3,1.6,x,y))
bezel=fuse(bezel,lip)
for x,y in screw_xy:
    bezel=cut(bezel,cylinder(P['case_screw_clearance']/2,body_top-1.5,5,x,y))
    bezel=countersink(bezel,x,y,case_top,True)

# Rear cassette: 24 small disc pockets. Flat lid physically captures magnets.
tray=revolve([(0,0),(R-0.6,0),(R,0.6),(R,tray_top),(0,tray_top)])
for x,y in magnet_xy:
    tray=cut(tray,cylinder(P['magnet_pocket_diameter']/2,P['magnet_skin'],P['magnet_pocket_depth']+0.1,x,y))
for x,y in screw_xy:
    tray=cut(tray,cylinder(P['case_screw_clearance']/2,-0.1,tray_top+0.2,x,y))
    tray=countersink(tray,x,y,0,False)
retainer=cylinder(R-0.25,tray_top,P['magnet_retainer_thickness'])
for x,y in screw_xy:
    retainer=cut(retainer,cylinder(P['case_screw_clearance']/2,tray_top-0.1,P['magnet_retainer_thickness']+0.2,x,y))
gasket=annulus(24.0,P['front_window_diameter']/2,display_front,P['screen_gasket_thickness'])

# Four tolerance trials: left-to-right diameters engraved in companion SVG.
coupon=box(0,0,0,48,14,tray_top)
for x,d in zip((7,18,29,40),(5.2,5.35,5.5,5.65)):
    coupon=cut(coupon,cylinder(d/2,P['magnet_skin'],P['magnet_pocket_depth']+0.1,x,7))

parts={'main_body':body,'front_bezel':bezel,'magnet_tray':tray,
       'magnet_retainer':retainer,'screen_gasket':gasket,'fit_coupon':coupon}
print_parts={'main_body':translate(body,z=-body_bottom),
             'front_bezel':flip_front_for_print(bezel,case_top),
             'magnet_tray':tray,'magnet_retainer':translate(retainer,z=-tray_top),
             'screen_gasket':translate(gasket,z=-display_front),'fit_coupon':coupon}
report={'revision':P['revision'],'units':'mm',
        'metrics':{'diameter':2*R,'height':case_top,'body_bottom':body_bottom,
                   'floor_top':floor_top,'body_top':body_top,'device_z_offset':device_z_offset,
                   'board_support_top':board_support_top,'display_front':display_front,
                   'tray_top':tray_top,'battery_max':[bl,bw,P['battery_thickness_max']],
                   'board_screw_length':P['board_screw_length'],
                   'board_screw_counterbore_depth':P['board_screw_counterbore_depth'],
                   'board_screw_engagement':P['board_screw_length']-(board_support_top-(body_bottom+P['board_screw_counterbore_depth'])),
                   'battery_floor_with_foam':floor_top+0.5,'button_probe_z':button_z,'usb_center_z':usb_z},
        'magnet_centers_xy':magnet_xy,'case_screw_centers_xy':screw_xy,
        'parts':{},'checks':{},'assumptions':[
            'The magnet pitch radius is a design parameter; MTM01 ring location has not been measured.',
            '24 pockets are optional installation positions; actual magnet quantity is unconfirmed.',
            'Official STEP header says TOUCH; verify real board with fit prototype.',
            'Battery dimensions use user-confirmed maximum image envelope 36x22x14 mm.',
            'Not physically printed, waterproof-tested, or ride-retention-tested.'
        ]}
for name,s in parts.items():
    valid=BRepCheck_Analyzer(s).IsValid(); n=solid_count(s); vol=volume(s)
    if not valid or n!=1 or vol<=0:
        raise RuntimeError(f'{name}: invalid solid valid={valid}, solids={n}, volume={vol}')
    export_stl(print_parts[name],OUT/'stl'/f'{name}.stl')
    export_step([s],OUT/'step'/f'{name}.step')
    export_stl(s,OUT/'assembly-meshes'/f'{name}.stl')
    report['parts'][name]={'valid_brep':valid,'solids':n,'volume_mm3':round(vol,3),
                          'assembly_bounds':bounds(s),'print_bounds':bounds(print_parts[name])}
    print(f'Exported {name}, {vol:.1f} mm3',flush=True)

# Analytic solid overlap checks for assembled printed parts.
main_names=['main_body','front_bezel','magnet_tray','magnet_retainer','screen_gasket']
overlaps={}
for i,a in enumerate(main_names):
    for b in main_names[i+1:]:
        v=abs(volume(common(parts[a],parts[b])))
        overlaps[a+' / '+b]=round(v,6)
        if v>0.01: raise RuntimeError(f'Assembly collision {a}/{b}: {v}')
report['checks']['part_pair_intersection_mm3']=overlaps

# Battery and lead/plug clearance envelopes, deliberately not printed solids.
battery=box(-bw/2,-bl/2,floor_top+0.5,bw,bl,P['battery_thickness_max'])
plug=box(-5,raily+0.8,floor_top+0.5,10,8,7)
for name,s in (('battery_envelope',battery),('lead_plug_envelope',plug)):
    v=abs(volume(common(s,body)))
    report['checks'][name+'_body_collision_mm3']=round(v,6)
    if v>0.01: raise RuntimeError(name+' intersects enclosure')
    export_stl(s,OUT/'assembly-meshes'/f'{name}.stl')
export_step([parts[n] for n in main_names],OUT/'step'/'enclosure_assembly.step')
(ROOT/'model-report.json').write_text(json.dumps(report,indent=2,ensure_ascii=False),encoding='utf-8')
print(json.dumps(report['metrics'],ensure_ascii=False),flush=True)
