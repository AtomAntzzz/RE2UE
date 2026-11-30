"""Measure how RE4 cha100_21 settles with its head held still after a movement."""
import argparse
import json
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw


def read_group(directory, name):
    # The original RE4 STRANDS v20 has one render group. Include only complete
    # curves in the GPU sample, so arc length includes every segment of each.
    points_file, = directory.glob(name + '.g*.points')
    vertices = np.fromfile(points_file, dtype='<f2').reshape(-1, 4)[:, :3].astype(float)
    curves = np.fromfile(points_file.with_suffix('.curves'), dtype='<u4')
    first = curves & 0xffffff
    last = first + (curves >> 24) - 1
    complete = (first < last) & (last < len(vertices))
    first, last = first[complete], last[complete]
    distances = np.linalg.norm(np.diff(vertices, axis=0), axis=1)
    cumulative = np.r_[0, np.cumsum(distances)]
    return vertices[first], vertices[last] - vertices[first], cumulative[last] - cumulative[first], curves[complete]


def p90(value):
    return float(np.quantile(value, .9))


def measure(directory):
    capture = json.loads((directory / 'capture.json').read_text())
    report, trace = {}, {}
    for mode in ('off', 'on'):
        rest = mode + '-rest'
        _, rest_tips, rest_lengths, curve_order = read_group(directory, rest)
        fixed_roots = read_group(directory, mode + '-hold8')[0]
        previous_tips = rest_tips
        samples = {}
        for frame in (2, 8, 24, 90, 180, 270, 360, 540, 720):
            name = f'{mode}-hold{frame}'
            roots, tips, lengths, curves = read_group(directory, name)
            assert np.array_equal(curves, curve_order), 'Strand order changed in ' + name
            trace[f'{mode}{frame}_root'] = roots.astype('float16')
            trace[f'{mode}{frame}_tip_minus_root'] = tips.astype('float16')
            trace[f'{mode}{frame}_arc_cm'] = lengths.astype('float32')
            image = np.asarray(Image.open(directory / (name + '.png')).convert('RGB'))
            rows, cols = np.nonzero(image.max(axis=2) > 12)
            samples[frame] = {
                't_s': capture['time_seconds'][name] - capture['time_seconds'][rest],
                'strand_count': len(lengths),
                'head_xyz': capture['frames'][name],
                'root_drift_from_frame8_cm_p90': p90(np.linalg.norm(roots - fixed_roots, axis=1)),
                'root_rel_tip_from_rest_cm_p90': p90(np.linalg.norm(tips - rest_tips, axis=1)),
                'root_rel_tip_from_last_sample_cm_p90': p90(np.linalg.norm(tips - previous_tips, axis=1)),
                'median_tip_z_minus_root_cm': float(np.median(tips[:, 2])),
                'arc_ratio_vs_rest_p90': p90(lengths / rest_lengths),
                'arc_length_cm_p90': p90(lengths),
                'hair_pixel_bounds': list(map(int, (cols.min(), rows.min(), cols.max(), rows.max()))),
            }
            previous_tips = tips
        report[mode] = {
            'rest_median_tip_z_minus_root_cm': float(np.median(rest_tips[:, 2])),
            'rest_arc_length_cm_p90': p90(rest_lengths),
            'samples': samples,
        }
    np.savez_compressed(directory / 'settling-strands.npz', **trace)
    (directory / 'settling.json').write_text(json.dumps(report, indent=2))
    labels = [('material-neutral', 'UE default'), ('material-source', 'Imported material'),
              ('off-hold8', 'Physics off, 8'), ('on-hold8', 'Physics on, 8'),
              ('on-hold90', 'Held, 90'), ('on-hold180', 'Held, 180'),
              ('on-hold360', 'Held, 360'), ('on-hold720', 'Held, 720')]
    sheet = Image.new('RGB', (1000, 550), (22, 22, 22))
    draw = ImageDraw.Draw(sheet)
    for i, (name, label) in enumerate(labels):
        x, y = (i % 4) * 250, (i // 4) * 275
        image = Image.open(directory / (name + '.png')).convert('RGB')
        sheet.paste(image.resize((250, 250), Image.Resampling.LANCZOS), (x, y))
        draw.text((x + 7, y + 254), label, fill='white')
    sheet.save(directory / 'settling.jpg', quality=96)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('directory', type=Path)
    measure(parser.parse_args().directory)
