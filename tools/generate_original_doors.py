#!/usr/bin/env python3
"""Build original door finishes on the team's existing animated door rig.

Standard library only. The new GLBs retain the DoorFrame/Door hierarchy,
animation samples, handles and closed bounds. No third-party textures are used.
"""
from __future__ import annotations

import argparse
import copy
import json
import math
import random
import struct
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
W, H = 208, 500

# A small original 5x7 pixel alphabet, for signs that remain readable in PSX mode.
LETTERS = {
    "A": (14,17,17,31,17,17,17), "B": (30,17,17,30,17,17,30),
    "C": (14,17,16,16,16,17,14), "E": (31,16,16,30,16,16,31),
    "I": (31,4,4,4,4,4,31), "L": (16,16,16,16,16,16,31),
    "M": (17,27,21,21,17,17,17), "N": (17,25,21,19,17,17,17),
    "O": (14,17,17,17,17,17,14), "R": (30,17,17,30,20,18,17),
    "S": (15,16,16,14,1,1,30), "T": (31,4,4,4,4,4,4),
    "U": (17,17,17,17,17,17,14), "V": (17,17,17,17,17,10,4),
    "0": (14,17,19,21,25,17,14), "1": (4,12,4,4,4,4,14),
    "2": (14,17,1,2,4,8,31), "3": (30,1,1,14,1,1,30),
    " ": (0,0,0,0,0,0,0),
}
PALETTES = {
    "laboratorio": {"leaf": (92, 132, 123), "frame": (58, 76, 72), "label": "LAB", "seed": 815},
    "pasillo": {"leaf": (159, 126, 91), "frame": (73, 70, 61), "label": "SECTOR", "seed": 410},
    "servicio": {"leaf": (91, 107, 118), "frame": (48, 57, 64), "label": "SERVEI", "seed": 729},
}


def shade(color, amount):
    return tuple(max(0, min(255, int(v + amount))) for v in color)


class Surface:
    def __init__(self, width, height, base, seed, wood=False):
        self.w, self.h = width, height
        self.rng = random.Random(seed)
        self.data = bytearray(width * height * 3)
        lattice = [[self.rng.randint(-8, 8) for _ in range((width // 12) + 2)]
                   for _ in range((height // 18) + 2)]
        for y in range(height):
            for x in range(width):
                a, b = x / 12, y / 18
                ix, iy = int(a), int(b)
                tx, ty = a-ix, b-iy
                low = (1-ty)*((1-tx)*lattice[iy][ix]+tx*lattice[iy][ix+1]) + ty*((1-tx)*lattice[iy+1][ix]+tx*lattice[iy+1][ix+1])
                grain = 0
                if wood:
                    grain = 5*math.sin(x*.72 + 1.15*math.sin(y*.025)) + 2.5*math.sin(x*2.7 + math.sin(y*.018))
                else:
                    grain = 1.2*math.sin(y*1.9)
                wear = -10 * (y / max(1, height-1))**3
                self.put(x, y, shade(base, low + grain + wear + self.rng.randint(-3, 3)))

    def put(self, x, y, c):
        if 0 <= x < self.w and 0 <= y < self.h:
            i = (y*self.w + x)*3
            self.data[i:i+3] = bytes(c)

    def get(self, x, y):
        i = (y*self.w+x)*3
        return tuple(self.data[i:i+3])

    def rect(self, x0, y0, x1, y1, color, variation=0):
        for y in range(max(0,y0), min(self.h,y1)):
            for x in range(max(0,x0), min(self.w,x1)):
                self.put(x,y,shade(color,self.rng.randint(-variation,variation)) if variation else color)

    def bevel(self, x0, y0, x1, y1, color, thickness=3, inset=False):
        self.rect(x0,y0,x1,y1,color,2)
        light, dark = shade(color, 23), shade(color, -32)
        if inset:
            light,dark=dark,light
        self.rect(x0,y0,x1,y0+thickness,light,2)
        self.rect(x0,y0,x0+thickness,y1,light,2)
        self.rect(x0,y1-thickness,x1,y1,dark,2)
        self.rect(x1-thickness,y0,x1,y1,dark,2)

    def screw(self, x, y):
        self.rect(x-2,y-2,x+3,y+3,(64,66,61))
        self.rect(x-1,y-2,x+2,y,(177,177,160))
        self.rect(x-1,y,x+2,y+1,(38,43,43))

    def text(self, center, top, value, scale, color):
        left = center - ((len(value)*6-1)*scale)//2
        for char in value:
            for y, row in enumerate(LETTERS[char]):
                for x in range(5):
                    if row & (1 << (4-x)):
                        self.rect(left+x*scale,top+y*scale,left+(x+1)*scale,top+(y+1)*scale,color)
            left += 6*scale

    def scuffs(self, count):
        for _ in range(count):
            x=self.rng.randrange(3,self.w-3)
            y=self.rng.randrange(3,self.h-3)
            if self.rng.random()<.54:
                y=self.rng.randrange(int(self.h*.70),self.h-3)
            for dy in range(self.rng.randint(1,6)):
                xx=x+(dy//3)
                yy=min(y+dy,self.h-2)
                self.put(xx,yy,shade(self.get(xx,yy),self.rng.choice((-17,-12,12,19))))

    def png(self):
        def chunk(name, data):
            return struct.pack(">I",len(data))+name+data+struct.pack(">I",zlib.crc32(name+data)&0xffffffff)
        pixels=b"".join(b"\0"+self.data[y*self.w*3:(y+1)*self.w*3] for y in range(self.h))
        return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR",struct.pack(">2I5B",self.w,self.h,8,2,0,0,0))
                + chunk(b"IDAT",zlib.compress(pixels,9)) + chunk(b"IEND",b""))


def face(style):
    p=PALETTES[style]
    c=p["leaf"]
    s=Surface(W,H,c,p["seed"],style=="pasillo")
    # Narrow edge band; aligned with the actual bevel and not a separate collider.
    s.rect(0,0,5,H,shade(c,-25),3)
    s.rect(W-5,0,W,H,shade(c,-31),3)
    s.rect(5,0,W-5,5,shade(c,15),3)
    s.rect(5,H-5,W-5,H,shade(c,-30),3)

    if style=="laboratorio":
        # Opaque inspection panel (no false promise of see-through transparency).
        s.bevel(57,59,151,204,(55,70,69),4,True)
        s.bevel(64,66,144,195,(98,119,118),3,True)
        for y in range(74,190):
            for x in range(70,138):
                glow = 12 * math.exp(-((x-100)/42)**2-((y-112)/68)**2)
                s.put(x,y,shade((51,76,82),glow+s.rng.randint(-4,4)))
        s.rect(70,75,138,78,(110,132,131),3)
        s.rect(70,78,73,190,(79,105,107),2)
        s.bevel(26,248,182,302,(54,83,77),3,False)
        s.text(W//2,260,"LAB",4,(219,225,199))
        s.bevel(13,407,195,486,(83,99,94),3,False)
    elif style=="pasillo":
        # Dark two-panel varnished/timber finish, with a metal kickplate.
        s.bevel(28,27,180,210,(108,84,62),5,True)
        s.bevel(36,35,172,202,(143,112,79),4,False)
        s.bevel(28,228,180,404,(105,80,61),5,True)
        s.bevel(36,236,172,396,(138,107,76),4,False)
        for x in range(42,172,6):
            s.rect(x,40,x+1,198,shade((143,112,79),s.rng.randint(-8,9)),2)
            s.rect(x,241,x+1,391,shade((138,107,76),s.rng.randint(-8,9)),2)
        s.bevel(33,89,175,131,(58,63,59),2)
        s.text(W//2,98,"SECTOR",3,(219,211,183))
        s.bevel(10,435,198,488,(114,115,105),3)
    else:
        # Riveted utility door with a vent-like *painted* recessed panel.
        s.bevel(16,35,192,185,(63,74,79),4,True)
        for y in range(48,175,13):
            s.rect(25,y,183,y+7,(45,53,58),3)
            s.rect(25,y+7,183,y+9,(119,132,134),2)
        s.bevel(30,217,178,264,(47,59,64),3)
        s.text(W//2,229,"SERVEI",3,(221,217,191))
        s.bevel(16,306,192,485,(70,82,88),4,True)
        for y in range(449,475):
            for x in range(23,185):
                color=(153,126,56) if ((x+y)//13)%2 else (44,48,48)
                s.put(x,y,shade(color,s.rng.randint(-4,4)))
    for x in (11,W-12):
        for y in (17,H//2,H-19):
            s.screw(x,y)
    s.scuffs(190)
    return s


def load_glb(path):
    data=path.read_bytes()
    magic,version,length=struct.unpack_from("<4sII",data)
    if magic!=b"glTF" or version!=2 or length!=len(data):
        raise ValueError(f"Invalid GLB: {path}")
    n,kind=struct.unpack_from("<I4s",data,12)
    if kind!=b"JSON": raise ValueError("Missing JSON chunk")
    doc=json.loads(data[20:20+n])
    size,kind=struct.unpack_from("<I4s",data,20+n)
    if kind!=b"BIN\0" or 28+n+size!=len(data): raise ValueError("Invalid binary chunk")
    return doc,data[28+n:]


def write_glb(path, doc, data):
    while len(data)%4: data.append(0)
    doc["buffers"]=[{"byteLength":len(data)}]
    j=json.dumps(doc,separators=(",",":"),ensure_ascii=False).encode()
    j+=b" "*((-len(j))%4)
    path.write_bytes(struct.pack("<4sII",b"glTF",2,28+len(j)+len(data))
                     +struct.pack("<I4s",len(j),b"JSON")+j+struct.pack("<I4s",len(data),b"BIN\0")+data)


def values(doc,data,i,n):
    a=doc["accessors"][i]; v=doc["bufferViews"][a["bufferView"]]
    if a["componentType"]!=5126 or v.get("byteStride",n*4)!=n*4:
        raise ValueError("Unexpected mesh accessor layout")
    start=v.get("byteOffset",0)+a.get("byteOffset",0)
    return list(struct.iter_unpack("<"+"f"*n,data[start:start+a["count"]*n*4]))


def append_view(doc, data, payload, target=None):
    data.extend(b"\0"*((-len(data))%4))
    view={"buffer":0,"byteOffset":len(data),"byteLength":len(payload)}
    if target: view["target"]=target
    i=len(doc["bufferViews"]); doc["bufferViews"].append(view); data.extend(payload)
    return i


def build(base, destination, style):
    original, raw=load_glb(base)
    doc=copy.deepcopy(original)
    # Copy only views referenced by geometry/animation. Discard the previous images,
    # including unused image views, rather than bundling the old textures again.
    used=sorted({a["bufferView"] for a in doc["accessors"]})
    data=bytearray()
    views=doc["bufferViews"]
    doc["bufferViews"]=[]
    remap={}
    for i in used:
        old=views[i]; off=old.get("byteOffset",0)
        if old.get("buffer",0)!=0 or old.get("byteStride"):
            raise ValueError("Unexpected base-door view")
        remap[i]=append_view(doc,data,raw[off:off+old["byteLength"]],old.get("target"))
    for accessor in doc["accessors"]: accessor["bufferView"]=remap[accessor["bufferView"]]
    # The per-face UV remap makes the new signs upright on both sides. The
    # mesh, normal, index and animation accessor *bytes* are unchanged.
    node=next(n for n in doc["nodes"] if n["name"]=="Door")
    primitive=doc["meshes"][node["mesh"]]["primitives"][0]
    attrs=primitive["attributes"]
    pos=values(doc,data,attrs["POSITION"],3)
    norm=values(doc,data,attrs["NORMAL"],3)
    lo=[min(p[i] for p in pos) for i in range(3)]
    hi=[max(p[i] for p in pos) for i in range(3)]
    uv=[]
    for p,n in zip(pos,norm):
        u=(p[0]-lo[0])/(hi[0]-lo[0])
        v=(hi[1]-p[1])/(hi[1]-lo[1])
        if n[2]<-.5: u=1-u
        elif abs(n[2])<.5: u=.012 if p[0]<(lo[0]+hi[0])*.5 else .988
        # Half texel inset prevents wrap at the exact perimeter.
        uv.append((.5/W+u*(1-1/W),.5/H+v*(1-1/H)))
    a=doc["accessors"][attrs["TEXCOORD_0"]]
    view=doc["bufferViews"][a["bufferView"]]
    if a["count"]!=len(uv) or view["byteLength"]!=len(uv)*8:
        raise ValueError("Unexpected base-door UV accessor")
    raw_uv=b"".join(struct.pack("<ff",*p) for p in uv)
    at=view["byteOffset"]+a.get("byteOffset",0)
    data[at:at+len(raw_uv)]=raw_uv
    a["min"]=[min(p[i] for p in uv) for i in range(2)]
    a["max"]=[max(p[i] for p in uv) for i in range(2)]

    p=PALETTES[style]
    images=[face(style).png(),
            Surface(64,64,(153,158,150),p["seed"]+1).png(),
            Surface(64,64,p["frame"],p["seed"]+2).png()]
    doc["images"]=[]
    for i,image in enumerate(images):
        doc["images"].append({"name":f"original_{style}_{i}","mimeType":"image/png",
                              "bufferView":append_view(doc,data,image)})
    # Keep baseColorImageIndex consistent with the production loader.
    doc["samplers"]=[{"magFilter":9728,"minFilter":9984,"wrapS":10497,"wrapT":10497}]
    doc["textures"]=[{"source":i,"sampler":0} for i in range(3)]
    for i,m in enumerate(doc["materials"]):
        tex_index=[1,0,2][i]
        m["pbrMetallicRoughness"]={"baseColorFactor":[1,1,1,1],"metallicFactor":0.0,
                                    "roughnessFactor":.90,"baseColorTexture":{"index":tex_index,"texCoord":0}}
    doc["asset"]["generator"]="EscapeTheUAB original door finish generator"
    destination.parent.mkdir(parents=True,exist_ok=True)
    write_glb(destination,doc,data)


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--asset-root",type=Path,default=ROOT/"assets")
    args=parser.parse_args()
    base=args.asset_root/"animations/Puerta_Lab.glb"
    for style in PALETTES:
        path=base.parent/f"Puerta_{style}_original.glb"
        build(base,path,style)
        print(f"{path.name}: {path.stat().st_size:,} bytes")


if __name__=="__main__":
    main()
