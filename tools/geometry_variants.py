#!/usr/bin/env python3
"""Variantes de geometria (_v3_lossless / _v3_quality / _v3_quality_2 / _optimizado).

  python tools/geometry_variants.py report [--assets assets] [--json salida.json]
      Compara cada variante con su original (solo lectura).
  python tools/geometry_variants.py apply-lossless [--assets assets] [--write]
      Sustituye el original por su _v3_lossless SOLO si triangulos, UV, normales, posiciones (1e-6), orden de
      o/g/usemtl y materiales son identicos. Sin --write solo informa.
  python tools/geometry_variants.py apply-approved <aprobadas.json> [--assets assets] [--write]
      Sustituye por variantes quality/optimizado listadas EXPLICITAMENTE en el JSON (lista de rutas relativas a
      assets). Nunca sustituye nada que no este listado. Nunca borra la variante.
Los originales se recuperan con git. No abre ventanas ni herramientas graficas.
"""
import argparse, collections, json, os, re, shutil, sys


R=6
def parse(path):
    v=[];vt=[];vn=[];faces=[];mtl=None;mat=None;groups=set()
    with open(path,errors='replace') as f:
        for l in f:
            p=l.split()
            if not p: continue
            t=p[0]
            if t=='v': v.append(tuple(round(float(x),R) for x in p[1:4]))
            elif t=='vt': vt.append(tuple(round(float(x),R) for x in p[1:3]))
            elif t=='vn': vn.append(tuple(round(float(x),R) for x in p[1:4]))
            elif t=='mtllib': mtl=l.split(None,1)[1].strip()
            elif t=='usemtl': mat=l.split(None,1)[1].strip()
            elif t=='f':
                c=[]
                for tok in p[1:]:
                    a=(tok.split('/')+['',''])[:3]
                    def idx(s,n): 
                        if not s: return None
                        i=int(s); return i-1 if i>0 else n+i
                    c.append((v[idx(a[0],len(v))], vt[idx(a[1],len(vt))] if a[1] else None, vn[idx(a[2],len(vn))] if a[2] else None))
                # fan triangulate
                for i in range(1,len(c)-1):
                    tri=(c[0],c[i],c[i+1])
                    k=min(range(3),key=lambda j:repr(tri[j]))
                    tri=tri[k:]+tri[:k]
                    faces.append((mat,tri))
    return mtl,collections.Counter(faces),len(v)
def mtl_props(path,mtlname):
    if not mtlname: return None
    m=os.path.join(os.path.dirname(path),mtlname)
    if not os.path.exists(m): return 'MISSING:'+mtlname
    out={};cur=None
    for l in open(m,errors='replace'):
        p=l.split(None,1)
        if not p: continue
        if p[0]=='newmtl': cur=p[1].strip();out[cur]=[]
        elif cur and not p[0].startswith('#'): out[cur].append(l.strip())
    return {k:sorted(v) for k,v in out.items()}
def compare(a,b):
    ma,fa,na=parse(a);mb,fb,nb=parse(b)
    geo=fa==fb
    pa=mtl_props(a,ma);pb=mtl_props(b,mb)
    return dict(geo=geo,tris_a=sum(fa.values()),tris_b=sum(fb.values()),verts_a=na,verts_b=nb,
        mtl_equal=(pa==pb),mtl_a=ma,mtl_b=mb,mtl_missing=isinstance(pb,str) or isinstance(pa,str))


VARIANT = re.compile(r"(.*?)(_v3_lossless|_v3_quality_2|_v3_quality|_optimizado)\.obj$")


def find_variants(root):
    found = []
    for d, _, files in os.walk(root):
        for f in sorted(files):
            m = VARIANT.match(f)
            if not m:
                continue
            base = os.path.join(d, m.group(1) + ".obj")
            found.append((os.path.join(d, f), base if os.path.exists(base) else None, m.group(2)))
    return sorted(found)


def tri_count(path):
    n = 0
    for line in open(path, errors="replace"):
        t = line.split()
        if t and t[0] == "f":
            n += len(t) - 2
    return n


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("cmd", choices=("report", "apply-lossless", "apply-approved"))
    ap.add_argument("approved", nargs="?")
    ap.add_argument("--assets", default="assets")
    ap.add_argument("--json")
    ap.add_argument("--write", action="store_true")
    a = ap.parse_args()
    variants = find_variants(os.path.join(a.assets, "models"))
    if a.cmd == "report":
        rows = []
        for p, b, kind in variants:
            r = compare(b, p) if b else None
            rows.append({"variant": p.replace("\\", "/"), "kind": kind, "base": b and b.replace("\\", "/"),
                         "identical": bool(r and r["geo"] and r["mtl_equal"]),
                         "tris_base": tri_count(b) if b else None, "tris_variant": tri_count(p)})
        for r in rows:
            print(f"{r['kind']:15} identical={str(r['identical']):5} {r['tris_base']}->{r['tris_variant']}  {r['variant']}")
        if a.json:
            json.dump(rows, open(a.json, "w"), indent=1)
        return 0
    changed = 0
    if a.cmd == "apply-lossless":
        for p, b, kind in variants:
            if kind != "_v3_lossless" or not b:
                continue
            r = compare(b, p)
            if r["geo"] and r["mtl_equal"] and not r["mtl_missing"]:
                same = open(p, "rb").read() == open(b, "rb").read()
                if not same:
                    print(("reemplaza " if a.write else "reemplazaria ") + b)
                    changed += 1
                    if a.write:
                        shutil.copyfile(p, b)
    else:
        approved = json.load(open(a.approved))
        for rel in approved:
            p = os.path.join(a.assets, rel)
            m = VARIANT.match(os.path.basename(p))
            if not m or m.group(2) == "_v3_lossless" or not os.path.exists(p):
                print("ignorada (no es quality/optimizado existente): " + rel)
                continue
            b = os.path.join(os.path.dirname(p), m.group(1) + ".obj")
            r = compare(b, p) if os.path.exists(b) else None
            if r is None or r["mtl_missing"] or not r["mtl_equal"]:
                print("ignorada (sin original o materiales distintos): " + rel)
                continue
            print(("reemplaza " if a.write else "reemplazaria ") + b + " <- " + os.path.basename(p))
            changed += 1
            if a.write:
                shutil.copyfile(p, b)
    print(f"{changed} archivo(s) {'modificados' if a.write else 'a modificar (usa --write)'}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
