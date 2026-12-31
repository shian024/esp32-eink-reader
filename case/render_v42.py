"""Depth-buffered render from V4 solids and a true Y=95 section."""
from build_v42 import *
from PIL import Image, ImageDraw, ImageFont
from functools import lru_cache
pal=dict(front='#d0dce6',back='#92a7bb',glass='#629bdd',flexR='#bf8132',flexL='#bf8132',pcb='#258e74',shield='#8098ac',usb='#51647c',tf='#25334c',tf_holder='#41566c',adapter='#27765e',battery='#f6c454',wires='#9860bd')
for k in keys:
    pal[k]='#e76a4e'
    pal[k+'_cap']='#145568'
    pal[k+'_leads']='#9860bd'
ink='#162f44'
muted='#476079'
bg='#f1f5f8'
def render(scene,w,h,eye,up):
    unit=lambda v:np.array(v)/np.linalg.norm(v)
    z=unit(eye);x=unit(np.cross(up,z));y=np.cross(z,x)
    R=np.array([x,y,z])
    meshes=[]
    for name,p in scene.items():
        mesh=p.to_mesh()
        verts=mesh.vert_properties[:,:3].astype(float)@R.T
        meshes.append((name,verts,mesh.tri_verts))
    vv=np.concatenate([v for _,v,_ in meshes])
    mid=(vv.min(0)+vv.max(0))/2
    scale=min((w-6)/np.ptp(vv[:,0]),(h-6)/np.ptp(vv[:,1]))
    buf=np.full((h,w),-np.inf)
    rgb=np.full((h,w,3),255,dtype=np.uint8)
    for name,v,f in meshes:
        color=np.array(bytes_to_rgb(pal[name]))
        v=(v-mid)*scale
        v[:,:2]+=[w/2,h/2]
        tris=v[f]
        norms=np.cross(tris[:,1]-tris[:,0],tris[:,2]-tris[:,0])
        lo=tris.min(1).astype(int);hi=tris.max(1).astype(int)
        for i in np.flatnonzero(norms[:,2]>1e-8):
            a,b,c=tris[i];n=norms[i]
            x0,y0=lo[i,:2];x1,y1=hi[i,:2]+1
            yy,xx=np.ogrid[y0:y1,x0:x1]
            X=xx+.5-a[0];Y=yy+.5-a[1]
            u=(X*(c[1]-a[1])-Y*(c[0]-a[0]))/n[2]
            t=(Y*(b[0]-a[0])-X*(b[1]-a[1]))/n[2]
            dep=a[2]+u*(b[2]-a[2])+t*(c[2]-a[2])
            patch=buf[y0:y1,x0:x1]
            ok=(u>=-1e-7)&(t>=-1e-7)&(u+t<=1.0000001)&(dep>patch)
            patch[ok]=dep[ok]
            light=.53+.50*max(0,n@unit([-.42,.45,1])/np.linalg.norm(n))
            rgb[y0:y1,x0:x1][ok]=np.clip(light*color,0,255)
    return Image.fromarray(rgb[::-1])
def bytes_to_rgb(s):return list(bytes.fromhex(s[1:]))
@lru_cache(None)
def font(size,bold):
    return ImageFont.truetype('C:/Windows/Fonts/msyh'+('bd' if bold else '')+'.ttc',size*2)
canvas=Image.new('RGB',(3200,2360),bg)
d=ImageDraw.Draw(canvas)
def txt(x,y,s,size=22,col=ink,b=False):
    d.text((2*x,2*y),s,font=font(size,b),fill=col,anchor='lt')
def rect(x,y,w,h,c,r=0):
    d.rounded_rectangle([2*x,2*y,2*(x+w),2*(y+h)],2*r,fill=c)
def panel(x,y,w,h,title):
    rect(x,y,w,h,'white',16)
    txt(x+25,y+22,title,25,ink,True)
def view(scene,x,y,w,h,eye,up):
    canvas.paste(render(scene,2*w,2*h,eye,up),(2*x,2*y))

pal.update(foam='#dcbad8',adapter='#166c65',front='#c3d3e0',back='#849bb1')
for k in keys:pal[k+'_shoe']='#218aa9'
def title(t,sub):
    rect(0,0,1600,1180,bg)
    rect(0,0,1600,112,ink)
    txt(40,25,t,35,'white',True)
    txt(42,77,sub,18,'#c4dbe8')
    txt(1320,44,'尚未实物试装',23,'#ffdb80',True)
def savepic(name):
    canvas.resize((1600,1180),Image.Resampling.LANCZOS).save(OUT/name)
def section(y):
    for k,p in parts.items():
        cs=p.rotate([90,0,0]).slice(y)
        cs=cs ^ m.CrossSection.square([17,14]).translate([97,-14])
        for poly in cs.to_polygons():
            pts=[(2*(798+(x-97)*18),2*(655+(z+13.2)*18)) for x,z in poly]
            d.polygon(pts,fill=pal[k],outline=ink,width=2)
title('ED060KD1-S1    /    V4.2    三侧键装配图','U7    ·    3.5H 侧按微动    ·    机身 112.2 × 158.2 × 13.2 mm，不含外凸键帽')
panel(32,139,705,942,'01    内部布局    /    从背面看，接口朝下')
view({k:p for k,p in parts.items() if k!='back'},57,205,655,785,[0,0,1],[0,-1,0])
txt(60,1002,'电池仓左移 2 mm（按正面方向），主板保留原定位柱。',19,muted)
txt(60,1041,'紫色为线束占位。白排线与黄色排线的完整路径待确认。',19,muted)
panel(760,139,808,407,'02    正面与按键侧')
view(parts,780,193,768,295,[.87,.21,-1],[-1,-.5,0])
txt(785,501,'从顶边到键中心      确认 57 mm      上翻 95 mm      下翻 111 mm',19,muted)
panel(760,566,808,362,'03    确认键剖面    /    从侧面看厚度')
section(57)
txt(1126,651,'蓝绿色支架固定在前盖',23,ink,True)
for i,s in enumerate(['键帽与微动静态间隙 0.30 mm','支架与后盖间隔 0.40 mm','屏幕到后盖最小间隙 1.55 mm','转接板上方净空 3.80 mm']):
    txt(1126,704+i*47,s,20,muted)
panel(760,948,808,133,'04    底边    /    USB-C 和 TF 卡')
view(parts,780,998,765,78,[0,1,0],[0,0,-1])
for n,(k,name) in enumerate([('glass','屏幕'),('battery','电池'),('pcb','主板'),('adapter','转接板'),('OK_shoe','前盖支架'),('OK','微动'),('OK_cap','键帽')]):
    x=58+n*213
    rect(x,1119,23,23,pal[k],5);txt(x+35,1120,name,21,ink,True)
savepic('V42_assembly.png')
title('V4.2    /    侧键安装与后盖','先把屏幕放进前盖，再装键帽和微动支架。后盖负责避让，装好侧键即可试按。')
panel(32,138,930,547,'01    确认键放大图    /    从壳内看')
clip=box(96,46,-1,115,68,15)
def keyview(x,stage):
    scene={'front':front^clip,'OK_cap':parts['OK_cap']}
    if stage:
        for k in ['OK_shoe','OK']:scene[k]=parts[k].translate([-6 if stage==1 else 0,0,0])
    view(scene,x,243,283,320,[-.65,-.6,-1.1] if stage==1 else [-1,-.65,1.1],[0,-1,0])
for i,t in enumerate(['①  键帽从内向外放','②  翻看支架内的微动','③  推到底，试按回弹']):
    keyview(45+i*304,i)
    txt(60+i*304,584,t,19,ink,True)
txt(58,636,'图中省略屏幕和焊线。支架两端粘在前盖槽内，不在键帽或凸点处上胶。',19,muted)
panel(32,706,930,430,'02    单键试装小样    /    四个独立零件')
sample=load(str(OUT/'fit_test_only.stl'))
ordered=sorted(sample.decompose(),key=lambda a:a.bounding_box()[0])
view(dict(zip(['front','back','OK_cap','OK_shoe'],ordered)),55,774,884,248,[.16,-.58,1],[0,1,0])
txt(65,1040,'从左到右依次是前盖侧壁、后盖局部、键帽和微动支架。',20,ink,True)
txt(65,1085,'先试装一颗真实 3.5H 开关，确认不常按、不卡键、合盖后手感不变。',19,muted)
panel(984,138,584,998,'03    后盖外侧    /    保留原装 03')
view({'back':back},1006,215,540,764,[0,0,1],[0,-1,0])
txt(1010,1000,'靠近底边的两个小孔分别对应',19,muted)
txt(1010,1042,'电源拨杆和 03 备用键。',21,ink,True)
txt(1010,1085,'仅恢复开孔，实际按压与唤醒待验证。',19,muted)
savepic('V42_keys.png')


