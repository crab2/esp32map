"""Package only deliverables, excluding the local Python environment and caches."""
from pathlib import Path
import zipfile, json, hashlib
ROOT=Path(__file__).resolve().parent
def make_zip(name,files):
    out=ROOT/name
    with zipfile.ZipFile(out,'w',zipfile.ZIP_DEFLATED,compresslevel=6) as z:
        for p in files:
            z.write(p,p.relative_to(ROOT).as_posix())
    return {'file':name,'bytes':out.stat().st_size,'sha256':hashlib.sha256(out.read_bytes()).hexdigest()}
basic=[ROOT/'README.md',ROOT/'parameters.json',ROOT/'dimension-sheet.svg']
print_files=basic+[ROOT/'model-report.json',ROOT/'geometry-verification.json',ROOT/'reference'/'hardware-measurements.md']+sorted((ROOT/'geometry'/'stl').glob('*.stl'))
design_files=basic+[ROOT/n for n in ('build_enclosure.py','build_drawing.py','render_preview.py','verify_geometry.py','requirements.txt','model-report.json','geometry-verification.json','package_design.py')]
design_files+=sorted((ROOT/'geometry'/'stl').glob('*.stl'))
design_files+=sorted((ROOT/'geometry'/'step').glob('*.step'))
design_files+=sorted((ROOT/'geometry'/'assembly-meshes').glob('*.stl'))
design_files+=sorted((ROOT/'preview').glob('*.png'))
for n in ('official-nontouch-dimensions.jpg','official-board-resources.jpg','hardware-measurements.json','hardware-measurements.md','screen-circle-analysis.json','user-battery-spec.png','user-mount.png'):
    if (ROOT/'reference'/n).exists():design_files.append(ROOT/'reference'/n)
for n in ('official-assembly.stl','measure_step.py'):
    design_files.append(ROOT/'reference'/n)
design_files+=sorted((ROOT/'reference'/'structure').glob('*'))
results=[make_zip('esp32-enclosure-STL.zip',print_files),make_zip('esp32-enclosure-design-pack.zip',design_files)]
(ROOT/'package-manifest.json').write_text(json.dumps(results,indent=2),encoding='utf-8')
print(json.dumps(results,indent=2))
