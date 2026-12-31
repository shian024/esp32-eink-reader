"""V4.2 | mm, +Y down from top, +Z toward rear. python -B build_v42.py"""
from pathlib import Path
from itertools import combinations, product
import numpy as np
import manifold3d as m
from build_v3_case import load_stl_manifold as load, save_stl_manifold as save
ROOT=Path(__file__).resolve().parent
OUT=ROOT/'V42'
OUT.mkdir(exist_ok=True)
def box(x,y,z,X,Y,Z):
    return m.Manifold.cube([X-x,Y-y,Z-z]).translate([x,y,z])
def union(items):
    return m.Manifold.batch_boolean(list(items),m.OpType.Add)
def flip(a):
    return a.rotate([180,0,0]).translate([5.1,158.1,13.2])
def local(a):
    return a.translate([-5.1,-158.1,-13.2]).rotate([180,0,0])
front=load(str(ROOT/'02_ergo_front_v3.stl'))
back=flip(load(str(ROOT/'01_ergo_back_v3.stl')))
# Rebuild battery frame at -2 X, with its original cable break.
back-=box(12.7,19.1,8.55,99.5,73.9,11.2)
rib=box(10.9,19.3,8.7,97.3,73.7,11.4)-box(12.5,20.9,8.5,95.7,72.1,11.6)
back+=rib-box(17.1,71.8,8,29.1,74,12)
# Keep 03 (nearest slider); fill 01 and 02 only.
back+=box(17.2,137.9,12.2,20.8,148.5,13.2)
back-=box(65.8,152.7,5.8,67.95,155.7,8.05)
back-=box(3.7,8.9,-1,109,156.1,4.55)
for x,y,X,Y in [(2.6,94,6.6,128),(105.6,124,110.3,148)]:
    back-=box(x,y,0,X,Y,5.35)
# Full insertion path for the panel. Open reliefs to the rear to admit flex tails.
front-=box(4.1,9.35,1,108.1,155.65,15)
front-=box(2.9,94,1.05,5.8,127,15)
front-=box(106,124,1,110,147,15)
front-=box(21.6,154.8,7,32.4,159,14)
# Extend top surface of lid over widened assembly openings. Keep original perimeter screws.
for x,y,X,Y in [(4.38,10.5,6.8,154.7),(5.8,9.63,106.4,11.5),
                 (105.6,10.5,107.82,124),(3.18,94.28,6.8,126.72),
                 (106.1,124.28,109.72,146.72)]:
    back+=box(x,y,11.55,X,Y,13.2)
for dx,dy in product([-.24,0,.24],repeat=2):
    if dx or dy:front-=back.translate([dx,dy,0])
front-=box(107.9,146.7,4.2,108.95,155.45,15)
keys={'OK':57,'PREV':95,'NEXT':111}
parts={}
for key,y in keys.items():
    def slot(x,half,z,X,Z):return box(x,y-half,z,X,y+half,Z)
    front-=slot(106.7,4.55,5.95,114,10.05)
    back-=slot(100.6,8.1,2,108.8,11.2)
    # Separate front-only keyed carrier. Insert horizontally after glass and cap.
    shoe=slot(101.05,6.5,9.85,105.1,10.8)+slot(101.05,4.45,6.75,102.5,10.2)
    for sign in [-1,1]:
        def side(a,b,x,z,X,Z):
            u,v=sorted([y+sign*a,y+sign*b])
            return box(x,u,z,X,v,Z)
        front-=side(5.6,7.85,107.9,6.5,109.55,11.1)
        shoe+=side(4.25,7.55,101.85,6.65,105.1,10.8)
        shoe+=side(5.9,7.55,104.5,6.5,109.55,10.8)
    parts[key+'_shoe']=shoe
    x=102.5
    sw=slot(x,3.5,6.25,x+2.45,9.75)+slot(x+2.45,1.5,7.25,106,8.75)
    sw+=slot(x,3.9,6.25,x+2.45,7.15)
    for sign in [-1,1]:
        sw+=m.Manifold.cylinder(.85,.30,.30,24).translate([x+1.45,y+sign*1.15,5.45])
        sw+=box(x,y+sign*2.1-.30,5.4,x+.7,y+sign*2.1+.30,6.3)
    parts[key]=sw
    parts[key+'_cap']=slot(106.3,5.35,5.3,108.1,10.7)+slot(108,4.25,6.25,113.35,9.75)
    parts[key+'_leads']=box(99.3,y-4,4.1,105,y+4,5.35)
def panel_parts(w,h):
    l,r=56.1-w/2,56.1+w/2
    return dict(glass=box(l,82.5-h/2,1,r,82.5+h/2,3),
                flexL=box(l-1.3,97.5,1.5,l,124.5,3.8),
                flexR=box(r,127.5,1.5,r+2,144.5,3.8))
parts.update(front=front,back=back,**panel_parts(102,144),
    battery=box(13.165,21.615,5.18,95.035,71.385,11),
    pcb=box(16.6,110.1,6.1,66.6,155.2,7.7),
    shield=box(33,130,7.7,51,148,10.9),usb=box(22.5,149,7.7,31.5,156.5,10.9),
    tf=box(53.5,146,4.1,64.5,159.2,5.6),
    foam=box(71,129,3,85,151,4.2),adapter=box(69.1,127.5,4.2,87.1,152.5,7.4),
    wires=box(98.7,53,4.25,101.1,115,6.45)+box(55,100,4.25,101,102.4,6.45)+box(55,101,4.25,57.4,107,6.45),
    tf_holder=box(52.8,140,4.1,65.2,146,6.1))
def cable(k):return k=='wires' or k.endswith('_leads')
def check(a,b):return abs((a^b).volume())
log=[]
def report(*args):
    log.append(' '.join(map(str,args)))
    print(log[-1])
def export(name,a,count=1):
    report(name,a.status(),len(a.decompose()),'solids',round(a.volume()/1000,2),'cm3')
    assert a.status()==m.Error.NoError and len(a.decompose())==count
    save(a,str(OUT/name))
    r=load(str(OUT/name))
    assert len(r.decompose())==count and abs(r.volume()-a.volume())<.1
    v=np.frombuffer((OUT/name).read_bytes()[84:],dtype=np.dtype([('n','3f'),('v','(3,3)f'),('a','u2')]))['v']
    assert np.all(np.linalg.norm(np.cross(v[:,1]-v[:,0],v[:,2]-v[:,0]),axis=1)>0)
    _,t=np.unique(v.reshape(-1,3),axis=0,return_inverse=True)
    t=t.reshape(-1,3)
    e=np.concatenate([t[:,[0,1]],t[:,[1,2]],t[:,[2,0]]])
    assert np.all(np.unique(np.sort(e,axis=1),axis=0,return_counts=True)[1]==2)
    report('STL triangles and edge counts: pass')

def clear(a,b,label):
    v=check(a,b)
    if v>1e-5:raise ValueError((label,v,(a^b).bounding_box()))
def verify():
    report('V4.2 / 3.5H / dimensions mm / overlap threshold 1e-5 mm3')
    for w,h in [(102,144),(103.2,145.5)]:
        current={**parts,**panel_parts(w,h)}
        count=0
        for i,j in combinations(current,2):
            if cable(i) and cable(j):continue
            clear(current[i],current[j],(i,j))
            count+=1
        report('Static pairs',w,h,count,'PASS')
        for k,g in panel_parts(w,h).items():
            x,y,z,X,Y,Z=g.bounding_box()
            clear(front,box(x,y,z,X,Y,16),'glass insertion '+k)
            gap=g.min_gap(back,5)
            report(k,'to rear shell',round(gap,3))
            assert gap>=1.5
    for k,j in [('OK','battery'),('wires','battery'),('wires','back'),('OK_shoe','back'),('adapter','pcb'),('adapter','back')]:
        report(k,j,'minimum 3D gap',round(parts[k].min_gap(parts[j],10),3))
    x,y,z,X,Y,Z=parts['adapter'].bounding_box()
    ceiling=(back^box(x,y,0,X,Y,16)).bounding_box()[2]
    report('Adapter upward gap',round(ceiling-Z,3))
    assert ceiling-Z>1.5
    clear(back,box(17.55,132.25,11.9,20.45,136.15,14),'03 opening')
    assert check(back,box(17.6,138.3,12.3,20.4,142.1,13))>7
    report('03 access open at X19 Y134.2, nearest slider')
    original=load(str(ROOT/'01_thick_back.stl'))
    def posts(s):
        return sorted(tuple(map(float,np.round((p.min(0)+p.max(0))/2,3))) for p in s.slice(5.49).to_polygons()
                      if np.allclose(np.ptp(p,axis=0),[2,2],atol=.02))
    assert posts(original)==posts(local(back)) and len(posts(original))==3
    report('Original mounting posts unchanged',posts(original))
    lidkeys={'pcb','shield','usb','tf_holder','back','battery'}
    lid=union(current[k] for k in sorted(lidkeys))
    fixed=union(p for k,p in current.items() if k not in lidkeys and k!='tf')
    # Full press sweep of the cap only, button plunger compliance not assumed for shell.
    swept=[]
    for k,y in keys.items():
        cap,sw,shoe=[parts[k+suffix] for suffix in ('_cap','','_shoe')]
        gap=cap.min_gap(sw,1)
        assert abs(gap-.3)<1e-4
        sweep=cap+cap.translate([-.6,0,0])
        clear(sweep,front+shoe,'cap sweep '+k)
        swept.append(sweep)
        # Seat caps and loaded carriers from inside before closing.
        for dx in np.linspace(-6,0,25):
            clear(cap.translate([dx,0,0]),front,'cap insertion')
            clear((shoe+sw).translate([dx,0,0]),front+cap,'carrier insertion')
        report(k,'front insert path pass, rest gap',round(gap,3),'cap vs housing travel 0.60 pass')
    fixed+=union(swept)
    path=box(53.5,146,4.1,64.5,174,5.6)
    for dx,dy in product([-.2,0,.2],repeat=2):
        clear(path.translate([dx,dy,0]),fixed,'TF feed')
        for z in np.arange(0,11.01,.25):
            clear(fixed,lid.translate([dx,dy,z]),('lid',dx,dy,z))
        report('Loaded lid dx dy',dx,dy,'45 positions including seated PASS')
    clear(path,lid,'TF feed in lid')
    report('TF feed PASS. Remove card for opening and closing.')
    report('Excludes full routed FFC/FPC, actual solder and glue, spring response, screws and manufacturing tolerances.')
def output():
    export('front.stl',front)
    export('back.stl',local(back))
    cap=parts['OK_cap'].translate([-106.3,-57,-8]).rotate([0,-90,0]).translate([2.7,5.35,0])
    shoe=parts['OK_shoe'].rotate([180,0,0]).translate([-101.05,64.55,10.8])
    export('caps_x3.stl',union(cap.translate([i*9,0,0]) for i in range(3)),3)
    export('front_carriers_x3.stl',union(shoe.translate([i*12,0,0]) for i in range(3)),3)
    clip=box(96,46,-1,115,68,15)
    export('fit_test_only.stl',union([(front^clip).translate([-108,-46,0]),
        (back^clip).rotate([180,0,0]).translate([-88,68,13.2]),cap.translate([23,0,0]),shoe.translate([32,0,0])]),4)
if __name__=='__main__':
    output()
    verify()
    (OUT/'checks.txt').write_text('\n'.join(log),encoding='utf8')
