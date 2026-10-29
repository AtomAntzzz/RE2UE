"""Development-only, out-of-process reference data. No reference code is shipped."""
import json
import struct
import sys
from pathlib import Path

repo = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(repo / '.superpowers/python'))
import numpy as np
import matplotlib
matplotlib.use('Agg')
import matplotlib.pyplot as plt
from mpl_toolkits.mplot3d.art3d import Poly3DCollection
import texture2ddecoder

source = Path(json.loads((repo/'scripts/Test.local.json').read_text())['source_root']) / 'natives/stm'
sys.path.insert(0, sys.argv[1])
from modules.mesh.file_re_mesh import readREMesh
from modules.mesh.re_mesh_parse import ParsedREMesh

out = repo / '.superpowers/reference'
out.mkdir(parents=True, exist_ok=True)
samples = ['environment/props/sm8x/sm82/sm82_025/sm82_025_00', 'character/wp/wp05/009/wp05_009']
fig = plt.figure(figsize=(14, 10))
report = []
for sample_index, logical in enumerate(samples):
    parsed = ParsedREMesh()
    parsed.ParseREMesh(readREMesh(str(source / (logical+'.mesh.240423143'))))
    vertices, faces, subs = [], [], []
    for group in parsed.mainMeshLODList[0].visconGroupList:
        for sub in group.subMeshList:
            base = len(vertices)
            vertices.extend(sub.vertexPosList)
            faces.extend([[int(i)+base for i in f] for f in sub.faceList])
            subs.append({'material':sub.materialIndex, 'vertices':sub.vertexPosList,
                         'normals':sub.normalList, 'uv':sub.uvList, 'faces':sub.faceList})
    bones = [] if parsed.skeleton is None else [
        {'name':b.boneName, 'parent':b.parentIndex, 'local':b.localMatrix.matrix}
        for b in parsed.skeleton.boneList]
    (out/f'mesh{sample_index}.json').write_text(json.dumps({'submeshes':subs, 'bones':bones}))
    v, f = np.asarray(vertices), np.asarray(faces)
    # Reference Blender import rotates +90 degrees around X: (x,-z,y).
    # UE +X forward/+Y right uses (-BlenderY,BlenderX,BlenderZ): (z,x,y).
    ue = v[:, [2,0,1]] * 100
    normals = np.concatenate([np.asarray(s['normals']) for s in subs])
    cross = np.cross(v[f[:,1]]-v[f[:,0]], v[f[:,2]]-v[f[:,0]])
    dots = np.sum(cross*normals[f[:,0]], axis=1)
    report.append({'sample':logical, 'source_bounds':[v.min(0).tolist(),v.max(0).tolist()],
                   'ue_bounds_cm':[ue.min(0).tolist(),ue.max(0).tolist()],
                   'cross_dot_normal_positive':int((dots>1e-10).sum()),
                   'cross_dot_normal_negative':int((dots< -1e-10).sum()),'bones':bones})
    for column, (coords, labels, title) in enumerate([
        (v, ('RE +X','RE +Y (up)','RE +Z'), 'Source metres'),
        (ue, ('UE +X (forward)','UE +Y (right)','UE +Z (up)'), 'UE centimetres')]):
        ax = fig.add_subplot(2,2,1+sample_index*2+column, projection='3d')
        ax.add_collection3d(Poly3DCollection(coords[f], facecolors='#7eb6cc', edgecolors='none', alpha=1))
        lo,hi=coords.min(0),coords.max(0); mid=(hi+lo)/2; radius=max(hi-lo)*.56
        ax.set(xlim=(mid[0]-radius,mid[0]+radius),ylim=(mid[1]-radius,mid[1]+radius),zlim=(mid[2]-radius,mid[2]+radius),xlabel=labels[0],ylabel=labels[1],zlabel=labels[2],title=logical.split('/')[-1]+' / '+title)
        ax.set_box_aspect((1,1,1)); ax.view_init(elev=20,azim=-45)
fig.tight_layout(); fig.savefig(out/'coordinate-reference.png',dpi=150)
(out/'coordinate-reference.json').write_text(json.dumps(report,indent=2))
block = (repo/'.superpowers/sdd/2026-10-29-re2ue-first-pass/sample.bc7').read_bytes()
(out/'bc7.bgra').write_bytes(texture2ddecoder.decode_bc7(block,512,1024))
print('Prepared independent mesh, coordinate and BC7 references:',out)
