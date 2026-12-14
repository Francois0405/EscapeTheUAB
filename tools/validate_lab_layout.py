#!/usr/bin/env python3
"""Regression checks for the calibrated laboratory layout (no Blender required).

Pure geometry check: OBJ bounds, transformed static colliders, support surfaces,
and a conservative 2D route for the player capsule. No game/physics execution.
"""
import itertools
import json
import math
from collections import deque
from pathlib import Path


SCENE = Path(__file__).resolve().parents[1] / 'assets/scenes/aula_informatica_calibrada.json'
ROOM = (-8.0, 7.673, -6.85, 6.85)
FLOOR = -3.05
FLOOR_FURNITURE = ('redesign_lab_camilla_01',
 'redesign_lab_camilla_02',
 'redesign_lab_mesa_clinica',
 'redesign_lab_mesa_clinica_2',
 'banco_lateral_fregadero',
 'redesign_lab_banco_humedo',
 'papelera_lab_norte',
 'banco_muestras_sur',
 'redesign_lab_armario_aux',
 'banco_investigacion_norte',
 'mesa_laboratorio',
 'armario_laboratorio',
 'redesign_lab_isla_analisis',
 'redesign_lab_silla_analisis',
 'isla_central_laboratorio',
 'silla_isla_central',
 'redesign_lab_silla_ordenador',
 'armario_lateral_este',
 'armario_lateral_oeste',
 'redesign_lab_estanteria',
 'redesign_lab_estanteria_material',
 'redesign_lab_caja_documentos',
 'redesign_lab_caja_material',
 'redesign_lab_mesa_auxiliar',
 'redesign_lab_taburete_aux',
 'banco_embalaje_sur')
SUPPORT = {'redesign_lab_mesa_clinica': ('redesign_lab_kit_clinico', 'redesign_lab_lampara_clinica'),
 'redesign_lab_mesa_clinica_2': ('redesign_lab_kit_clinico_2',),
 'redesign_lab_banco_humedo': ('redesign_lab_reactivos_humedo',
                               'redesign_lab_placa_calefactora',
                               'redesign_lab_gradilla_humedo'),
 'banco_muestras_sur': ('centrifuga_muestras_sur',
                        'bascula_muestras_sur',
                        'frasco_muestras_sur',
                        'redesign_lab_gradilla_muestras'),
 'banco_investigacion_norte': ('analizador_investigacion_norte',
                               'redesign_lab_reactivos_norte',
                               'redesign_lab_kit_norte'),
 'mesa_laboratorio': ('microscopio_laboratorio',
                      'detalle_tubos_mesa',
                      'redesign_lab_gradilla_norte'),
 'redesign_lab_isla_analisis': ('redesign_lab_analizador_digital',
                                'redesign_lab_gradilla_analisis',
                                'redesign_lab_bandeja_analisis'),
 'isla_central_laboratorio': ('terminal_isla_central',
                              'redesign_lab_teclado',
                              'redesign_lab_raton',
                              'cable_isla',
                              'redesign_lab_monitor',
                              'redesign_lab_portatil'),
 'redesign_lab_mesa_auxiliar': ('redesign_lab_cuadernos',
                                'redesign_lab_radio',
                                'redesign_lab_kit_documentos')}

# Native axes are determined from the meshes, not inferred from filenames.
Y_UP = ('redesign_lab_camilla_01', 'redesign_lab_camilla_02', 'redesign_lab_armario_aux',
        'armario_lateral_este', 'redesign_lab_mesa_auxiliar', 'redesign_lab_taburete_aux',
        'silla_isla_central', 'terminal_isla_central', 'cable_isla')
FRONT = {
    'armario_laboratorio': ((1,0,0),(0,-1,0)),
    'armario_lateral_oeste': ((1,0,0),(1,0,0)),
    'redesign_lab_armario_aux': ((0,0,-1),(0,-1,0)),
    'armario_lateral_este': ((0,0,-1),(-1,0,0)),
    'banco_lateral_fregadero': ((0,1,0),(1,0,0)),
    'redesign_lab_silla_analisis': ((0,1,0),(0,1,0)),
    'redesign_lab_silla_ordenador': ((0,1,0),(0,1,0)),
    'redesign_lab_portatil': ((0,1,0),(0,-1,0)),
    'redesign_lab_monitor': ((0,1,0),(0,-1,0)),
}
SHELF_PROPS = {
    'redesign_lab_estante_libros_1': .74,
    'redesign_lab_estante_caja_1': .26,
    'redesign_lab_estante_kit_1': 1.22,
    'redesign_lab_estante_libros_2': 1.22,
    'redesign_lab_estante_caja_2': .26,
}


def transform(obj, point):
    x, y, z = (v * s for v, s in zip(point, obj['scale']))
    a, b, c = map(math.radians, obj['rotation'])
    y, z = y * math.cos(a) - z * math.sin(a), y * math.sin(a) + z * math.cos(a)
    x, z = x * math.cos(b) + z * math.sin(b), -x * math.sin(b) + z * math.cos(b)
    x, y = x * math.cos(c) - y * math.sin(c), x * math.sin(c) + y * math.cos(c)
    return tuple(v + p for v, p in zip((x, y, z), obj['position']))


def bounds(points):
    columns = tuple(zip(*points))
    return tuple(map(min, columns)), tuple(map(max, columns))


def mesh_bounds(obj):
    with (SCENE.parent / obj['model']).open(encoding='utf-8') as file:
        return bounds(transform(obj, tuple(map(float, line.split()[1:4])))
                      for line in file if line.startswith('v '))


def collider_bounds(obj):
    p = obj['physics']
    return bounds(transform(obj, tuple(a + b * sign for a, b, sign in
                                      zip(p['offset'], p['halfSize'], signs)))
                  for signs in itertools.product((-1, 1), repeat=3))


def overlap(a, b, tolerance=.015):
    return all(min(a[1][i], b[1][i]) - max(a[0][i], b[0][i]) > tolerance for i in range(3))


def main():
    data = json.loads(SCENE.read_text(encoding='utf-8'))
    objects = {o['id']: o for o in data['objects']}
    assert len(objects) == len(data['objects']), 'Duplicate scene object IDs'
    def direction(id, native, expected):
        origin = transform(objects[id], (0,0,0))
        v = tuple(a-b for a,b in zip(transform(objects[id], native), origin))
        length = math.sqrt(sum(x*x for x in v))
        assert length > 0 and sum(a*b for a,b in zip(v, expected))/length > .999, (id, 'incorrect orientation')
    for id in set(FLOOR_FURNITURE) | set(Y_UP):
        direction(id, (0,1,0) if id in Y_UP or id == 'redesign_lab_caja_material' else (0,0,1), (0,0,1))
    for id, (native, expected) in FRONT.items():
        direction(id, native, expected)
    boxes = {id: mesh_bounds(objects[id]) for id in FLOOR_FURNITURE}
    for id, (lo, hi) in boxes.items():
        assert abs(lo[2] - FLOOR) < .02, (id, 'floor contact', lo[2])
        assert ROOM[0] <= lo[0] and hi[0] <= ROOM[1] and ROOM[2] <= lo[1] and hi[1] <= ROOM[3], (id, 'wall intrusion', lo, hi)
        obj = objects[id]
        if 'physics' in obj:
            coll = collider_bounds(obj)
            assert all(abs(coll[i][j] - (lo, hi)[i][j]) < .02 for i in range(2) for j in range(3)), (id, 'collider does not match mesh')
    # Servers have pre-existing physics and are excluded from floor contact checks.
    route_boxes = dict(boxes)
    for id in ('obj_servers_1_copy', 'obj_servers_1'):
        route_boxes[id] = collider_bounds(objects[id])
    for id, other in itertools.combinations(route_boxes, 2):
        if id.startswith('obj_servers') and other.startswith('obj_servers'):
            continue
        assert not overlap(route_boxes[id], route_boxes[other]), (id, other, 'overlapping furniture')
    for table, props in SUPPORT.items():
        lo, hi = boxes[table]
        prop_bounds = {id: mesh_bounds(objects[id]) for id in props}
        for id, (p, q) in prop_bounds.items():
            assert abs(p[2] - hi[2]) < .02, (id, 'floating or sinking', p[2], hi[2])
            assert all(lo[i] <= p[i] and q[i] <= hi[i] for i in range(2)), (id, 'overhang')
        for a, b in itertools.combinations(prop_bounds, 2):
            assert not overlap(prop_bounds[a], prop_bounds[b]), (a, b, 'overlapping props')

    # Three actual shelf boards, with a margin from the side pillars and back wall.
    shelf = objects['redesign_lab_estanteria_material']
    shelf_boxes = {id: mesh_bounds(objects[id]) for id in SHELF_PROPS}
    for id, (lo, hi) in shelf_boxes.items():
        z = SHELF_PROPS[id]
        expected = transform(shelf, (0,0,z))[2]
        assert abs(lo[2] - expected) < .02, (id, 'shelf contact')
        a = transform(shelf, (-.34,-.16,z))
        b = transform(shelf, (.34,.16,z+.42))
        assert all(a[i] <= lo[i] and hi[i] <= b[i] for i in range(3)), (id, 'outside usable shelf space')
    for a,b in itertools.combinations(shelf_boxes, 2):
        assert not overlap(shelf_boxes[a], shelf_boxes[b]), (a,b,'overlapping shelf props')

    # Conservative rectangular expansion by the capsule radius (.25 m) + margin.
    radius, step = .30, .10
    x0, x1, y0, y1 = ROOM
    cols, rows = int((x1-x0-2*radius)/step)+1, int((y1-y0-2*radius)/step)+1
    def position(cell):
        return x0+radius+cell[0]*step, y0+radius+cell[1]*step
    def cell(x, y):
        return round((x-x0-radius)/step), round((y-y0-radius)/step)
    def free(c):
        if not (0 <= c[0] < cols and 0 <= c[1] < rows):
            return False
        x, y = position(c)
        return not any(lo[0]-radius <= x <= hi[0]+radius and lo[1]-radius <= y <= hi[1]+radius
                       for lo, hi in route_boxes.values())
    targets = {'north-west door': (-7.65, 3.9), 'south-west door': (-7.65, -3.88),
               'east door': (7.30, 0), 'puzzle approach': (5.1, -2.35),
               'clinical beds': (-4.9, 4.65), 'wet bench': (-4.55, -2.35),
               'sample bench': (-3.65, 0.35), 'research wall': (2.6, 5.2),
               'analysis island': (1.65, 3.35), 'central island': (5.5, 2.05),
               'sink': (-6.85, -.3), 'storage': (-2.75, -5.65)}
    start = cell(*targets['north-west door'])
    assert free(start), 'Entrance is blocked'
    visited, queue = {start}, deque([start])
    while queue:
        x, y = queue.popleft()
        for n in ((x+1,y),(x-1,y),(x,y+1),(x,y-1)):
            if n not in visited and free(n):
                visited.add(n)
                queue.append(n)
    for name, xy in targets.items():
        assert cell(*xy) in visited, (name, 'inaccessible')
    print(f'PASS: {len(boxes)} furniture footprints, {sum(map(len, SUPPORT.values())) + len(SHELF_PROPS)} supported props, {len(targets)} connected access points')


if __name__ == '__main__':
    main()
