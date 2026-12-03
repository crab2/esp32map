"""Create a millimetre-scaled A4 SVG from the same enclosure parameters."""
from pathlib import Path
import json, math, html
ROOT=Path(__file__).resolve().parent
p=json.loads((ROOT/'parameters.json').read_text(encoding='utf-8'))
r=json.loads((ROOT/'model-report.json').read_text(encoding='utf-8'))
m=r['metrics']
s=['<svg xmlns="http://www.w3.org/2000/svg" width="297mm" height="210mm" viewBox="0 0 297 210">',
'''<defs><marker id="a" markerWidth="4" markerHeight="4" refX="2" refY="2" orient="auto-start-reverse"><path d="M4 0 L0 2 L4 4" fill="none" stroke="#334155" stroke-width=".4"/></marker></defs>
<style>text{font-family:'Microsoft YaHei','Noto Sans CJK SC',sans-serif;fill:#142735} .part{fill:#edf1f3;stroke:#182d3e;stroke-width:.35} .thin{fill:none;stroke:#728190;stroke-width:.22} .dim{fill:none;stroke:#334155;stroke-width:.22;marker-start:url(#a);marker-end:url(#a)}</style>
<rect width="297" height="210" fill="white"/>
<rect x="6" y="6" width="285" height="198" fill="none" stroke="#142735" stroke-width=".4"/>''']
def text(x,y,t,size=3.2,anchor='start',color=None):
    s.append(f'<text x="{x}" y="{y}" font-size="{size}" text-anchor="{anchor}"'+(f' style="fill:{color}"' if color else '')+'>'+html.escape(t)+'</text>')
def circle(x,y,rad,fill='white',stroke='#182d3e',sw=.3):
    s.append(f'<circle cx="{x}" cy="{y}" r="{rad}" fill="{fill}" stroke="{stroke}" stroke-width="{sw}"/>')
def rect(x,y,w,h,fill='#edf1f3',stroke='#182d3e'):
    s.append(f'<rect x="{x}" y="{y}" width="{w}" height="{h}" fill="{fill}" stroke="{stroke}" stroke-width=".25"/>')
def line(x1,y1,x2,y2,cl='thin'):
    s.append(f'<path class="{cl}" d="M{x1},{y1} L{x2},{y2}"/>')
text(12,16,'ESP32-S3-LCD-1.85  磁吸电池外壳',6)
text(285,15,'REV A / 2026-10-28 / mm',3.2,'end')
text(12,23,'试装图 · 主体 Ø68 × 30.8 · 电池最大包络 36×22×14 · 20 mm 为支架球头尺寸',3.1)

# Front view.
cx,cy=49,68
circle(cx,cy,34,'#e7ecef')
circle(cx,cy,23.2,'#112c3a')
circle(cx,cy,22.84,'#173f49','#22a3aa',.15)
for x,y in r['case_screw_centers_xy']:
    circle(cx+x,cy-y,2.5,'white'); circle(cx+x,cy-y,1.4,'none')
rect(cx-40.5,cy-4.5,7,9)
circle(cx-36.5,cy,1.7)
line(cx-34,31,cx+34,31,'dim')
line(cx-34,30,cx-34,36);line(cx+34,30,cx+34,36)
text(cx,29,'Ø68',3.3,'middle')
text(cx,109,'A  正面 / 开窗 Ø46.4',3.4,'middle')
text(cx,115,'屏座 Ø48.8＋下侧让位；显示区 Ø45.68',2.8,'middle')

# Magnet tray, seen from inside, not an exposed magnet contact surface.
cx,cy=145,68
circle(cx,cy,34,'#edf1f3')
circle(cx,cy,26,'none','#8fa5b3',.16)
for i,(x,y) in enumerate(r['magnet_centers_xy']):
    circle(cx+x,cy-y,2.75,'#d6e3e8')
for x,y in r['case_screw_centers_xy']:
    circle(cx+x,cy-y,1.4)
text(cx,109,'B  磁铁托盘内侧',3.4,'middle')
text(cx,115,'24 × Ø5.5 孔，深 1.2；底皮 0.6',3,'middle')
text(cx,121,'磁铁 Ø5×1；阵列节圆 Ø52（待支架试配）',2.7,'middle')

# Dimensioned schematic section; simplified device / battery envelopes.
cx,base=241,91
hh=m['height']; top=base-hh
rect(cx-34,top,68,hh,'#dbe2e7')
rect(cx-31.6,top+3,63.2,hh-3-m['floor_top'],'white')
rect(cx-34,base-1.8,68,1.8,'#8397a8')
rect(cx-33.75,base-2.6,67.5,.8,'#f1c45c')
rect(cx-24.04,base-m['display_front'],48.08,2.75,'#173f49')
rect(cx-23.95,base-(m['device_z_offset']-3.4),47.9,1.6,'#397b77')
rect(cx-11,base-(m['floor_top']+.5+14),22,14,'#f3c065')
line(cx+37,top,cx+37,base,'dim')
line(cx+34,top,cx+39,top);line(cx+34,base,cx+39,base)
text(cx+40,(top+base)/2,str(round(hh,1)),3.0)
text(cx,109,'C  装配示意截面',3.4,'middle')
text(cx,115,'电池包络：36(Y) × 22(X) × 14(Z)',2.9,'middle')
text(cx,121,'USB 朝 -Y，三个按键探孔朝 +X',2.8,'middle')
line(12,128,285,128)
text(12,136,'装配要点',3.8)
notes=[
 '1  磁铁从托盘内侧装入，0.8 mm 压盖机械封闭；不要先把全部磁铁粘死。',
 '2  先将磁铁直接放在实际支架上核对极性与位置，再测试隔 0.6 mm 打印底皮后的保持力。',
 '3  板卡：3×M2×20；前框/后盖：各4×M2.5×6沉头；8×M2.5热熔螺母（外径3.4、长4，先试孔）。',
 '4  电池用0.5 mm绝缘软垫与薄绑带固定；XH2.54转MX1.25，插头/转接线空间需实际试配。',
 '5  磁孔试片从左至右为 Ø5.20 / Ø5.35 / Ø5.50 / Ø5.65；先打试片校准，不要整体缩放 STL。',
 '6  开发板STEP头标TOUCH：先核对真实非触控板、排线及M2柱。侧孔开放，未做防水或骑行保持验证。'
]
for i,n in enumerate(notes):text(12,144+i*7,n,3)
line(12,186,285,186)
text(12,194,'装配与尺寸示意，非量产公差图。SVG 使用 mm 单位，A4 横向按 100% 打印。',3)
text(285,200,'源参数：parameters.json',2.8,'end')
s.append('</svg>')
(ROOT/'dimension-sheet.svg').write_text('\n'.join(s),encoding='utf-8')
print('Saved dimension-sheet.svg')
