from pathlib import Path
import json
import numpy as np
from OCP.STEPControl import STEPControl_Reader
from OCP.TopExp import TopExp_Explorer
from OCP.TopAbs import TopAbs_FACE, TopAbs_EDGE
from OCP.TopoDS import TopoDS
from OCP.BRepAdaptor import BRepAdaptor_Surface, BRepAdaptor_Curve
from OCP.GeomAbs import GeomAbs_Cylinder, GeomAbs_Circle

ROOT=Path(__file__).resolve().parent
r=STEPControl_Reader(); r.ReadFile(str(ROOT/'structure/ESP32-S3-LCD-1_85.stp')); r.TransferRoots(); s=r.OneShape()
circles={}
for kind in [TopAbs_FACE,TopAbs_EDGE]:
    it=TopExp_Explorer(s,kind)
    while it.More():
        if kind==TopAbs_FACE:
            ad=BRepAdaptor_Surface(TopoDS.Face(it.Current()))
            if ad.GetType()==GeomAbs_Cylinder: c=ad.Cylinder()
            else: it.Next(); continue
        else:
            ad=BRepAdaptor_Curve(TopoDS.Edge(it.Current()))
            if ad.GetType()==GeomAbs_Circle: c=ad.Circle()
            else: it.Next(); continue
        radius=c.Radius(); p=c.Location(); ax=c.Axis().Direction()
        if 20<radius<30:
            row={'radius':radius,'center':[p.X(),p.Y(),p.Z()],'axis':[ax.X(),ax.Y(),ax.Z()]}
            circles[json.dumps(row)]=row
        it.Next()
print('EXACT_CIRCLES',json.dumps(list(circles.values()),indent=2))
data=(ROOT/'official-assembly.stl').read_bytes(); n=int.from_bytes(data[80:84],'little')
dtype=np.dtype([('normal','<f4',(3,)),('v','<f4',(3,3)),('attribute','<u2')])
vs=np.frombuffer(data,offset=84,count=n,dtype=dtype)['v'].astype(float).reshape(-1,3)
result={'exact_circles_and_cylinders':list(circles.values()),'mesh_front_planes':[]}
for z in [-0.5,-1.95,-3.25]:
    points=np.unique(vs[np.abs(vs[:,2]-z)<1e-5],axis=0)
    radius=np.linalg.norm(points[:,:2],axis=1)
    row={'z':z,'n':len(points),'radius_min':radius.min(),'radius_max':radius.max(),'maxrad_xy':points[radius.argmax(),:2].tolist()}
    print('PLANE',row)
    result['mesh_front_planes'].append(row)
screen_points=vs[vs[:,2]>-3.51]
screen_radii=np.linalg.norm(screen_points[:,:2],axis=1)
result['max_screen_mesh_radial_extent']={'radius':float(screen_radii.max()),'point':screen_points[screen_radii.argmax()].tolist()}
(ROOT/'screen-circle-analysis.json').write_text(json.dumps(result,indent=2),encoding='utf-8')
