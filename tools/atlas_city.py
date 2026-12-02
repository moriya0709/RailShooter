"""Generate separate, reproducible atlas city assets; originals are left intact."""
import copy
import json
import pathlib
import numpy as np
from PIL import Image

root = pathlib.Path('project/Resource/city')
outdir = root / 'Atlas'
outdir.mkdir(exist_ok=True)
SIZE, CELL, PAD = 4096, 256, 8
PER_ATLAS = (SIZE // CELL) ** 2

for source in [root / f'{name}.gltf' for name in ('city', 'city2', 'city3', 'city4')]:
    g = json.loads(source.read_text())
    raw = (root / g['buffers'][0]['uri']).read_bytes()
    assert len(g['meshes']) == len(g['buffers']) == 1
    # Merging different material properties would change appearance.
    signatures = set()
    for material in g['materials']:
        m = copy.deepcopy(material)
        m.pop('name', None)
        m['pbrMetallicRoughness']['baseColorTexture']['index'] = 0
        signatures.add(json.dumps(m, sort_keys=True))
    assert len(signatures) == 1, f'{source}: material properties differ'
    def read_accessor(index):
        a = g['accessors'][index]
        v = g['bufferViews'][a['bufferView']]
        dtype = {5126:'<f4', 5123:'<u2', 5125:'<u4'}[a['componentType']]
        width = {'SCALAR':1, 'VEC2':2, 'VEC3':3}[a['type']]
        step = np.dtype(dtype).itemsize
        return np.ndarray((a['count'], width), dtype=dtype, buffer=raw,
            offset=v.get('byteOffset',0)+a.get('byteOffset',0),
            strides=(v.get('byteStride', width*step), step)).copy()

    groups = {}
    pages = []
    count = 0
    for prim in g['meshes'][0]['primitives']:
        pos = read_accessor(prim['attributes']['POSITION'])
        normal = read_accessor(prim['attributes']['NORMAL'])
        uv = read_accessor(prim['attributes']['TEXCOORD_0'])
        idx = read_accessor(prim['indices']).reshape(-1).astype('<u4') if 'indices' in prim else np.arange(len(pos), dtype='<u4')
        mat = g['materials'][prim['material']]
        tex = g['textures'][mat['pbrMetallicRoughness']['baseColorTexture']['index']]
        uri = g['images'][tex['source']]['uri']
        # Preserve repeating UVs and their original material as separate draw ranges.
        if uv.min() < -0.0001 or uv.max() > 1.0001:
            key = ('repeat', prim['material'])
        else:
            page, slot = divmod(count, PER_ATLAS)
            if page == len(pages): pages.append(Image.new('RGB', (SIZE,SIZE)))
            x, y = (slot % 16)*CELL, (slot // 16)*CELL
            with Image.open(root / 'Texture' / pathlib.PurePosixPath(uri).name) as im:
                im = im.convert('RGB').resize((CELL-2*PAD,CELL-2*PAD), Image.Resampling.LANCZOS)
                tile = np.asarray(im)
                tile = np.pad(tile, ((PAD,PAD),(PAD,PAD),(0,0)), mode='edge')
                pages[page].paste(Image.fromarray(tile), (x,y))
            uv[:,0] = (x + PAD + uv[:,0]*(CELL-2*PAD)) / SIZE
            uv[:,1] = (y + PAD + uv[:,1]*(CELL-2*PAD)) / SIZE
            key = ('atlas', page)
            count += 1
        groups.setdefault(key, []).append((pos,normal,uv,idx,prim['material']))

    # Emit one primitive per atlas (or repeating material), combining index ranges.
    binary = bytearray()
    views, accessors, primitives, materials, textures, images = [], [], [], [], [], []
    def append_array(array, typ, component, target):
        while len(binary) % 4: binary.append(0)
        offset = len(binary)
        binary.extend(array.tobytes())
        vi = len(views)
        views.append({'buffer':0, 'byteOffset':offset, 'byteLength':array.nbytes, 'target':target})
        a = {'bufferView':vi, 'componentType':component, 'count':len(array), 'type':typ}
        if typ == 'VEC3' and target == 34962:
            a['min'] = array.min(axis=0).tolist(); a['max'] = array.max(axis=0).tolist()
        accessors.append(a)
        return len(accessors)-1
    for key, parts in groups.items():
        arrays = [[],[],[],[]]
        base = 0
        for pos, normal, uv, idx, original_material in parts:
            arrays[0].append(pos); arrays[1].append(normal); arrays[2].append(uv); arrays[3].append(idx + base)
            base += len(pos)
        p,n,u,i = [np.concatenate(a) for a in arrays]
        material = copy.deepcopy(g['materials'][parts[0][4]])
        if key[0] == 'atlas':
            uri = f'Atlas/{source.stem}_atlas{key[1]}.dds'
        else:
            oldtex = g['textures'][material['pbrMetallicRoughness']['baseColorTexture']['index']]
            uri = g['images'][oldtex['source']]['uri']
        images.append({'uri':uri}); textures.append({'source':len(images)-1,'sampler':0})
        material['pbrMetallicRoughness']['baseColorTexture']['index'] = len(textures)-1
        materials.append(material)
        primitives.append({'attributes':{'POSITION':append_array(p,'VEC3',5126,34962), 'NORMAL':append_array(n,'VEC3',5126,34962), 'TEXCOORD_0':append_array(u,'VEC2',5126,34962)}, 'indices':append_array(i,'SCALAR',5125,34963), 'material':len(materials)-1})
    for number, page in enumerate(pages):
        page.save(outdir / f'{source.stem}_atlas{number}.jpg', quality=95, subsampling=0)
    name = source.stem + '_atlas'
    (root / (name+'.bin')).write_bytes(binary)
    g['buffers'] = [{'uri':name+'.bin','byteLength':len(binary)}]
    g['bufferViews'], g['accessors'] = views, accessors
    g['meshes'][0]['primitives'] = primitives
    g['materials'], g['textures'], g['images'] = materials, textures, images
    (root / (name+'.gltf')).write_text(json.dumps(g, separators=(',',':')))
    print(source.name, '->', len(pages), 'atlases,', len(primitives), 'primitives')
