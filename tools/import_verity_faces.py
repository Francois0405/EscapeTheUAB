"""Convert local Verity More Faces GLB to OBJ/MTL/PNG for local testing.

Usage: python tools/import_verity_faces.py ZIP OUTPUT_DIRECTORY
The output is derived from third-party assets: do not commit or distribute it
until the asset's license and attribution requirements are confirmed.
"""
import argparse
import json
from pathlib import Path
import struct
import zipfile

COMPONENTS = {5121: ('B', 1), 5123: ('H', 2), 5125: ('I', 4), 5126: ('f', 4)}
WIDTH = {'SCALAR': 1, 'VEC2': 2, 'VEC3': 3}


def load_glb(data):
    magic, version, length = struct.unpack_from('<4sII', data)
    if magic != b'glTF' or version != 2 or length != len(data):
        raise ValueError('Invalid GLB header')
    chunks = {}
    offset = 12
    while offset < length:
        size, kind = struct.unpack_from('<I4s', data, offset)
        offset += 8
        chunks[kind] = data[offset:offset + size]
        offset += size
    return json.loads(chunks[b'JSON']), chunks[b'BIN\0']


def read_accessor(doc, binary, index):
    a = doc['accessors'][index]
    if 'sparse' in a or a.get('normalized') or 'bufferView' not in a:
        raise ValueError('Unsupported accessor')
    view = doc['bufferViews'][a['bufferView']]
    if view.get('buffer', 0) != 0:
        raise ValueError('External buffers are not supported')
    code, size = COMPONENTS[a['componentType']]
    width = WIDTH[a['type']]
    stride = view.get('byteStride', size * width)
    start = view.get('byteOffset', 0) + a.get('byteOffset', 0)
    fmt = '<' + code * width
    return [struct.unpack_from(fmt, binary, start + i * stride) for i in range(a['count'])]


def convert(zip_path, output):
    with zipfile.ZipFile(zip_path) as z:
        doc, binary = load_glb(z.read('source/VERITYMOREFACES.glb'))
    output.mkdir(parents=True, exist_ok=True)
    nodes = doc['nodes']
    groups = [n for n in nodes if n.get('name') == 'Faces_0.001']
    if len(groups) != 1 or len(groups[0]['children']) != 13:
        raise ValueError('Expected exactly 13 facial variants')
    manifest = []
    for variant_index, root in enumerate(groups[0]['children']):
        parts = []
        def visit(index, translation, scale):
            node = nodes[index]
            if 'matrix' in node or node.get('rotation', [0, 0, 0, 1]) != [0, 0, 0, 1]:
                raise ValueError('Unexpected rotated or matrix node: ' + node.get('name', ''))
            t = node.get('translation', [0, 0, 0]); s = node.get('scale', [1, 1, 1])
            if max(s) - min(s) > 1e-5:
                raise ValueError('Unexpected nonuniform scale')
            pos = [translation[i] + scale * t[i] for i in range(3)]
            current_scale = scale * s[0]
            if 'mesh' in node:
                for prim in doc['meshes'][node['mesh']]['primitives']:
                    if prim.get('mode', 4) != 4:
                        raise ValueError('Expected triangle mesh')
                    attrs = prim['attributes']
                    xyz = read_accessor(doc, binary, attrs['POSITION'])
                    normal = read_accessor(doc, binary, attrs['NORMAL'])
                    uv = read_accessor(doc, binary, attrs['TEXCOORD_0'])
                    vertices = [(pos[0] + current_scale*x, -(pos[2] + current_scale*z), pos[1] + current_scale*y) for x,y,z in xyz]
                    normals = [(x,-z,y) for x,y,z in normal]
                    parts.append((vertices, normals, uv, read_accessor(doc, binary, prim['indices']), prim['material']))
            for child in node.get('children', []): visit(child, pos, current_scale)
        # The root translation lays variants out in a gallery, not on the character.
        for child in nodes[root].get('children', []): visit(child, [0, 0, 0], 1.0)
        if len(parts) != 2: raise ValueError('Expected one face and one body mesh')
        points = [v for part in parts for v in part[0]]
        low = [min(v[i] for v in points) for i in range(3)]
        high = [max(v[i] for v in points) for i in range(3)]
        center = [(low[i]+high[i])/2 for i in range(3)]
        radius = max(high[i]-low[i] for i in range(3))/2
        if radius <= 0: raise ValueError('Empty bounds')
        stem = f'face_{variant_index:02d}'
        obj = [f'mtllib {stem}.mtl']
        mtl = []
        base = 1
        material_names = []
        for part_index, (vertices, normals, uv, indices, mat_index) in enumerate(parts):
            material = doc['materials'][mat_index]
            material_names.append(material.get('name', ''))
            mat_name = f'mat_{part_index}'
            mtl += [f'newmtl {mat_name}', 'Ka 1 1 1', 'Kd 1 1 1', 'Ks 0 0 0', 'Ns 1', 'd 1', 'illum 2']
            texture = material.get('pbrMetallicRoughness', {}).get('baseColorTexture')
            if texture:
                image_index = doc['textures'][texture['index']]['source']
                image = doc['images'][image_index]
                if image.get('mimeType') != 'image/png' or 'bufferView' not in image:
                    raise ValueError('Expected embedded PNG')
                view = doc['bufferViews'][image['bufferView']]
                png = binary[view.get('byteOffset', 0):view.get('byteOffset', 0)+view['byteLength']]
                name = f'image_{image_index:02d}.png'
                (output / name).write_bytes(png)
                mtl.append('map_Kd ' + name)
            obj += [f'o part_{part_index}', f'usemtl {mat_name}']
            obj += ['v %.8g %.8g %.8g' % tuple((v[i]-center[i])/radius for i in range(3)) for v in vertices]
            # glTF texture coordinates use the opposite vertical image convention
            # from the existing OBJ/SOIL path.
            obj += ['vt %.8g %.8g' % (v[0], 1.0-v[1]) for v in uv]
            obj += ['vn %.8g %.8g %.8g' % v for v in normals]
            for i in range(0, len(indices), 3):
                tri = [indices[i+j][0]+base for j in range(3)]
                obj.append('f ' + ' '.join(f'{v}/{v}/{v}' for v in tri))
            base += len(vertices)
        (output / (stem + '.obj')).write_text('\n'.join(obj)+'\n', encoding='utf-8')
        (output / (stem + '.mtl')).write_text('\n'.join(mtl)+'\n', encoding='utf-8')
        manifest.append({'index': variant_index, 'node': nodes[root].get('name'), 'obj': stem+'.obj', 'materials': material_names, 'center': center, 'radius': radius})
    (output / 'manifest.json').write_text(json.dumps(manifest, indent=2)+'\n', encoding='utf-8')
    print(f'Converted {len(manifest)} variants to {output}')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('zip', type=Path)
    parser.add_argument('output', type=Path)
    args = parser.parse_args()
    convert(args.zip, args.output)
