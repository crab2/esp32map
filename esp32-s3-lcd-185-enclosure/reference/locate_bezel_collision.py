from pathlib import Path
import json
from OCP.STEPCAFControl import STEPCAFControl_Reader
from OCP.STEPControl import STEPControl_Reader, STEPControl_Writer, STEPControl_AsIs
from OCP.TDocStd import TDocStd_Document
from OCP.TCollection import TCollection_ExtendedString
from OCP.TDF import TDF_Label
from OCP.collections import Sequence_TDF_Label
from OCP.TDataStd import TDataStd_Name
from OCP.XCAFDoc import XCAFDoc_DocumentTool
from OCP.BRepBuilderAPI import BRepBuilderAPI_Transform
from OCP.BRepAlgoAPI import BRepAlgoAPI_Common
from OCP.BRepGProp import BRepGProp
from OCP.GProp import GProp_GProps
from OCP.BRepBndLib import BRepBndLib
from OCP.Bnd import Bnd_Box
from OCP.gp import gp_Trsf, gp_Vec
from OCP.TopExp import TopExp_Explorer
from OCP.TopAbs import TopAbs_SOLID

ROOT=Path(__file__).resolve().parent.parent
doc=TDocStd_Document(TCollection_ExtendedString('collision'))
r=STEPCAFControl_Reader(); r.SetNameMode(True)
r.ReadFile(str(ROOT/'reference/structure/ESP32-S3-LCD-1_85.stp')); r.Transfer(doc)
st=XCAFDoc_DocumentTool.ShapeTool_s(doc.Main())
free=Sequence_TDF_Label(); st.GetFreeShapes(free)
children=Sequence_TDF_Label(); st.GetComponents_s(free.Value(1),children,False)
br=STEPControl_Reader(); br.ReadFile(str(ROOT/'geometry/step/front_bezel.step')); br.TransferRoots(); bezel=br.OneShape()
tr=gp_Trsf(); tr.SetTranslation(gp_Vec(0,0,29.8))
def vol(s):
    p=GProp_GProps(); BRepGProp.VolumeProperties_s(s,p); return abs(p.Mass())
def bbox(s):
    b=Bnd_Box(); BRepBndLib.AddOptimal_s(s,b,False,False)
    if b.IsVoid(): return None
    a,c=b.CornerMin(),b.CornerMax()
    return {'min':[a.X(),a.Y(),a.Z()],'max':[c.X(),c.Y(),c.Z()]}
results=[]
for i in range(1,children.Length()+1):
    label=children.Value(i); ref=TDF_Label(); st.GetReferredShape_s(label,ref)
    attr=TDataStd_Name(); ref.FindAttribute(TDataStd_Name.GetID_s(),attr); name=attr.Get().ToExtString()
    shape=st.GetShape_s(label)
    shape=BRepBuilderAPI_Transform(shape,tr,True).Shape()
    op=BRepAlgoAPI_Common(shape,bezel); op.SetRunParallel(True); op.Build(); common=op.Shape()
    row={'name':name,'volume_mm3':vol(common),'bbox':bbox(common),'solids':[]}
    if row['volume_mm3']>0.001:
        it=TopExp_Explorer(common,TopAbs_SOLID)
        while it.More():
            row['solids'].append({'volume_mm3':vol(it.Current()),'bbox':bbox(it.Current())});it.Next()
        writer=STEPControl_Writer();writer.Transfer(common,STEPControl_AsIs);writer.Write(str(ROOT/'reference'/f'collision-{i}.step'))
    results.append(row); print(json.dumps(row),flush=True)
(ROOT/'reference/bezel-collision.json').write_text(json.dumps(results,indent=2),encoding='utf-8')
