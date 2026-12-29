"""Encode 30 fps UE screenshots, then check duration and frame count using a full decode."""
import argparse
from pathlib import Path
import re
import shutil
import subprocess

BASE = Path(__file__).resolve().parents[1]
parser = argparse.ArgumentParser()
parser.add_argument('frames',type=Path)
parser.add_argument('--ffmpeg',default=shutil.which('ffmpeg'))
parser.add_argument('--output',type=Path,default=BASE/'Results'/'BreakLab.mp4')
parser.add_argument('--count',type=int,default=540)
args = parser.parse_args()
if args.count < 1:
    parser.error('Expected a positive frame count')
if not args.ffmpeg:
    from imageio_ffmpeg import get_ffmpeg_exe
    args.ffmpeg = get_ffmpeg_exe()
source = args.frames
expected = [f'frame{i:04d}.png' for i in range(args.count)]
assert sorted(p.name for p in source.glob('frame*.png')) == expected
assert all((source/name).stat().st_size > 4096 for name in expected)
args.output.parent.mkdir(parents=True, exist_ok=True)
run = [args.ffmpeg, '-hide_banner', '-nostdin', '-loglevel', 'error', '-xerror']
subprocess.run(run+['-y','-framerate','30','-i',str(source/'frame%04d.png'),
    '-frames:v',str(args.count),'-an','-vf','scale=in_range=full:out_range=tv:out_color_matrix=bt709,format=yuv420p',
    '-c:v','libx264','-threads','6','-crf','16','-preset','medium','-colorspace','bt709',
    '-color_primaries','bt709','-color_trc','bt709','-movflags','+faststart',str(args.output)],check=True)
result = subprocess.run(run+['-progress','pipe:1','-i',str(args.output),'-f','null','-'],
                        check=True,text=True,stdout=subprocess.PIPE).stdout
assert int(re.findall(r'^frame=(\d+)',result,flags=re.M)[-1])==args.count
seconds = int(re.findall(r'^out_time_us=(\d+)',result,flags=re.M)[-1])/1e6
assert abs(seconds-args.count/30.) < .05
print(args.output, args.count, 'frames', seconds, 's',args.output.stat().st_size,'bytes')
