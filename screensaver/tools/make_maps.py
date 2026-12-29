# real maps -> ../maps.bin in 3D-print style (few filament colours, crisp edges)
# Put the 2k maps from https://www.solarsystemscope.com/textures/ (CC BY 4.0) in maps/, named as below.
import numpy as np
from PIL import Image,ImageEnhance,ImageFilter
D='maps/'; rng=np.random.default_rng(1)
def im(n): return Image.open(D+n).convert('RGB').resize((1024,512),Image.LANCZOS)
def printed(g,k,sat,con,mix,blur=1.2):
    g=ImageEnhance.Contrast(ImageEnhance.Color(g.filter(ImageFilter.GaussianBlur(blur))).enhance(sat)).enhance(con)
    q=np.asarray(g.quantize(k,method=Image.Quantize.MEDIANCUT,kmeans=2,dither=Image.Dither.NONE).convert('RGB').filter(ImageFilter.GaussianBlur(.7)),float)
    return np.clip(q*mix+np.asarray(g,float)*(1-mix),0,255)
def level(a,m): return np.clip(a*(m/np.percentile(a.max(2),92)),0,255)
def tint(a,r,g,b,white=0): return np.clip(a*np.array([r,g,b])*(1-white)+np.array([235,240,245])*white,0,255)
earth=np.asarray(ImageEnhance.Color(im('earth_daymap.jpg')).enhance(1.0),float); clouds=np.asarray(im('earth_clouds.jpg').convert('L').filter(ImageFilter.GaussianBlur(1.3)),float)/255
w=np.clip((clouds-.42)/.22,0,1)[...,None]*.85; earth=np.clip(earth*1.2+[4,22,14],0,255)*(1-w)+np.array([245,248,250])*w
M=[level(printed(im('mercury.jpg'),9,1.2,1.35,.6),205),level(tint(printed(im('venus_atmosphere.jpg'),8,.6,1.5,.6),1,.99,.95),238),printed(Image.fromarray(earth.astype('uint8')),16,.95,1.05,.5,.8),
 level(printed(im('mars.jpg'),10,.82,1.2,.55),235),level(tint(printed(im('jupiter.jpg'),14,1.1,1.25,.5,.8),1.06,.98,.86),238),level(tint(printed(im('saturn.jpg'),10,.95,1.45,.5),1.08,.98,.93),236),level(printed(im('uranus.jpg'),6,1.3,1.2,.4),225),level(tint(printed(im('neptune.jpg'),8,.7,1.3,.5),1,1.12,1,.22),215),level(printed(im('sun.jpg'),6,.95,.8,.4,5),255)]
r=Image.open(D+'saturn_ring_alpha.png').convert('RGBA'); print('rings',r.size); a=np.asarray(r,float); a=a[a.shape[0]//2] if a.shape[1]>a.shape[0] else a[:,a.shape[1]//2]
x=np.linspace(0,len(a)-1,1024); ring=np.stack([np.interp(x,range(len(a)),a[:,c]) for c in range(4)],1)
with open('../maps.bin','wb') as f:
    for m in M: f.write(m[:,::-1].round().astype('uint8').tobytes())
    for m in M: f.write(np.asarray(Image.fromarray(m[:,::-1].round().astype('uint8')).resize((256,128),Image.BOX)).tobytes())
    f.write(ring.round().astype('uint8').tobytes())
moonmap=level(printed(im('moon.jpg'),9,.6,1.3,.5),225).round().astype('uint8')
with open('../maps.bin','ab') as f: f.write(np.asarray(Image.fromarray(moonmap[:,::-1]).resize((512,256),Image.BOX)).tobytes())
