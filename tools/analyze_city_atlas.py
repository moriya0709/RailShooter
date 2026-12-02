import json, pathlib, struct
import numpy as np
from PIL import Image

root = pathlib.Path('project/Resource/city')
for path in sorted(root.glob('city*.gltf')):
    g = json.loads(path.read_text())
    data = (root / g['buffers'][0]['uri']).read_bytes()
    outside = 0
    ranges = []
    for prim in g['meshes'][0]['primitives']:
        a = g['accessors'][prim['attributes']['TEXCOORD_0']]
        v = g['bufferViews'][a['bufferView']]
        assert a['componentType'] == 5126 and a['type'] == 'VEC2'
        arr = np.ndarray((a['count'], 2), dtype='<f4', buffer=data, offset=v.get('byteOffset', 0)+a.get('byteOffset', 0), strides=(v.get('byteStride', 8), 4))
        lo, hi = float(arr.min()), float(arr.max())
        if lo < -0.0001 or hi > 1.0001: outside += 1
        ranges.append((lo,hi))
    print(path.name, 'primitives', len(ranges), 'outside', outside, 'range', min(x[0] for x in ranges), max(x[1] for x in ranges))
