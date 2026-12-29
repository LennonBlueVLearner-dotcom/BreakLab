"""Verify a real-time UE Motion run using its frame log and unedited viewport images."""
import argparse
import csv
import json
from pathlib import Path
import numpy as np
from PIL import Image

ORDER = ['ready', 'contact', 'spray', 'holdA', 'holdB', 'resume', 'land', 'clear']

def measure(folder):
    with (folder/'data.csv').open(encoding='utf-8-sig', newline='') as stream:
        rows = list(csv.DictReader(stream))
    assert len(rows) == 16
    res = {}
    for body in ['Glass', 'Clay']:
        samples = [r for r in rows if r['body'] == body]
        assert [r['phase'] for r in samples] == ORDER
        assert [int(r['visible_batches']) for r in samples] == [1,2,2,2,2,2,2,0]
        age = [float(r['clock_seconds']) for r in samples]
        assert age == sorted(age) and age[3] == age[4] and 0.11 < age[3] < 0.20 and age[-1] >= 2.09
        prev = None
        comparisons = []
        for i, label in enumerate(ORDER):
            with Image.open(folder/(body+'-'+label+'.png')) as im:
                arr = np.asarray(im, dtype=np.int16)
                h,w = arr.shape[:2]
                rgb = arr[h//10:h-h//10,w//5:w-w//5,:3]
                assert rgb.std() > 10, 'empty capture'
                if prev is not None:
                    diff = np.abs(rgb - prev)
                    mae = float(diff.mean())
                    changed = float((diff.max(axis=2)>10).mean())
                    if label == 'holdB':
                        assert mae < 0.8 and changed < .005, (body, label, mae, changed)
                    else:
                        assert mae > 1 and changed > .01, (body, label, mae, changed)
                    comparisons.append(dict(start=ORDER[i-1],end=label,mae=round(mae,5),
                                            fraction_over_10=round(changed,6)))
                prev = rgb
        res[body] = dict(phase=ORDER, seconds=age, comparisons=comparisons)
    return res

if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('input', type=Path, help='UE Motion output directory')
    parser.add_argument('--json', type=Path)
    args = parser.parse_args()
    result = measure(args.input)
    for name, values in result.items():
        print(name, 'OK', values['comparisons'][3], values['comparisons'][4])
    if args.json:
        args.json.parent.mkdir(parents=True, exist_ok=True)
        args.json.write_text(json.dumps(result, indent=2), encoding='utf-8')
