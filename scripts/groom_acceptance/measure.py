"""Compare fixed-camera materials and matched poses, in centimetres from UE GPU strand readbacks."""
import argparse
import json
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw


def read_strands(directory, name):
    roots, tips, topology = [], [], []
    for file in sorted(directory.glob(name + '.g*.points')):
        # UE FPackedHairVertex has three half-floats followed by two bytes of attributes.
        vertices = np.fromfile(file, dtype='<f2').reshape(-1, 4)[:, :3].astype('float64')
        curves = np.fromfile(file.with_suffix('.curves'), dtype='<u4')
        first = curves & 0xffffff
        last = first + (curves >> 24) - 1
        good = (first < last) & (last < len(vertices))
        topology.append((file.suffixes[-2], curves[good].tobytes()))
        roots.append(vertices[first[good]])
        tips.append(vertices[last[good]])
    if not roots:
        raise ValueError(f'Missing readback for {directory / name}')
    return np.concatenate(roots), np.concatenate(tips), topology


def measure(directory):
    frames = json.loads((directory / 'capture.json').read_text())['frames']
    images = [np.array(Image.open(directory / (name+'.png')).convert('RGB'), dtype=float)
              for name in ('material-neutral', 'material-source', 'material-repeat')]
    distance = lambda a,b: np.max(np.abs(a-b), axis=2)
    changed = distance(images[0], images[1])
    repeat = distance(images[1], images[2])
    report = {'material_change_pixels_gt_12': int((changed > 12).sum()), 'repeat_change_pixels_gt_12': int((repeat > 12).sum())}
    report['material_change_exceeds_repeat'] = report['material_change_pixels_gt_12'] > report['repeat_change_pixels_gt_12'] * 3 + 50
    samples = {}
    gpu_trace = {}
    rest_topology = None
    for mode in ('off','on'):
        r0,t0,curves = read_strands(directory, mode+'-rest')
        if rest_topology is None:
            rest_topology = curves
        assert curves == rest_topology, 'Compared modes must sample identical curves'
        gpu_trace[mode+'_rest_root'] = r0.astype('float16')
        gpu_trace[mode+'_rest_tip'] = t0.astype('float16')
        by_frame = {}
        for n in (2,8,24,90):
            name = mode+'-hold'+str(n)
            root,tip,frame_curves = read_strands(directory, name)
            assert frame_curves == rest_topology, 'Curve order changed at '+name
            gpu_trace[mode+'_hold'+str(n)+'_root'] = root.astype('float16')
            gpu_trace[mode+'_hold'+str(n)+'_tip'] = tip.astype('float16')
            displacement = np.linalg.norm((tip-root)-(t0-r0), axis=1)
            by_frame[n] = dict(render_strands=len(root), head_xyz=frames[name],
                               tip_relative_to_root_p50_cm=float(np.median(displacement)),
                               tip_relative_to_root_p90_cm=float(np.quantile(displacement,.90)))
            samples[mode,n] = (root,tip)
        report[mode] = by_frame
    # At frames 8 and 90 the head remains still. Local strand positions
    # subtract the common GPU origin; subtracting the root also removes translation.
    for mode in ('off','on'):
        a, b = samples[mode,8], samples[mode,90]
        residual = np.linalg.norm((b[1]-b[0])-(a[1]-a[0]), axis=1)
        report[mode+'_held_head_motion_cm'] = float(np.linalg.norm(np.array(frames[mode+'-hold8']) - frames[mode+'-hold90']))
        report[mode+'_held_root_motion_max_cm'] = float(np.linalg.norm(b[0]-a[0], axis=1).max())
        report[mode+'_held_tip_motion_p90_cm'] = float(np.quantile(residual,.9))
    report['resolved_dynamic_motion'] = (max(report[k+'_held_head_motion_cm'] for k in ('off','on')) < .02
                                         and report['on_held_tip_motion_p90_cm'] > .02 + 3*report['off_held_tip_motion_p90_cm'])
    np.savez_compressed(directory/'render-strands.npz', **gpu_trace)
    (directory/'measurement.json').write_text(json.dumps(report, indent=2))
    labels = [('material-neutral','UE default hair'),('material-source','Imported material'),('off-hold8','Physics off - held pose'),('on-hold8','Physics on - held pose')]
    sheet = Image.new('RGB',(960,264),(28,28,28))
    draw = ImageDraw.Draw(sheet)
    for i,(name,label) in enumerate(labels):
        image=Image.open(directory/(name+'.png')).convert('RGB').resize((240,240),Image.Resampling.LANCZOS)
        sheet.paste(image,(i*240,0)); draw.text((i*240+6,246),label,fill='white')
    sheet.save(directory/'comparison.jpg',quality=94)
    return report


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('directory', type=Path)
    report = measure(parser.parse_args().directory)
    print(json.dumps(report, indent=2))
    raise SystemExit(0 if report['material_change_exceeds_repeat'] and report['resolved_dynamic_motion'] else 1)
