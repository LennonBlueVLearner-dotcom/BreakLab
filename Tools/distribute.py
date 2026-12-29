"""Collect only project inputs and tested game runtime files. Keep caches and local settings out."""
from pathlib import Path
import argparse
import hashlib
import shutil
import zipfile

ROOT = Path(__file__).resolve().parents[1]
PLUGIN = ROOT/'Plugins'/'BurstLite'
DIST = ROOT/'Dist'
SKIP = {'.vs','.git','DerivedDataCache','Intermediate','Saved','__pycache__','.work'}
RUNTIME = ROOT/'Win64'

def files(folder):
    assert folder.is_dir(), folder
    for f in sorted(folder.rglob('*')):
        if f.is_file() and not SKIP.intersection(f.relative_to(folder).parts) and f.suffix not in ('.pyc','.pdb','.log'):
            yield f

def plugin(binary=False):
    yield PLUGIN/'BurstLite.uplugin'
    yield PLUGIN/'README.md'
    yield PLUGIN/'LICENSE'
    yield PLUGIN/'Props.md'
    for sub in ('Source','MaterialSource','Content'):
        yield from files(PLUGIN/sub)
    if binary:
        for name in ['UnrealEditor-BurstLite.dll','UnrealEditor.modules','UnrealEditor.uclasses']:
            yield PLUGIN/'Binaries'/'Win64'/name

def source():
    for name in ('BreakLab.uproject','.gitignore','README.md','LICENSE'):
        yield ROOT/name
    for sub in ('Config','Source','Content','Docs','Tools','Results'):
        yield from files(ROOT/sub)
    yield from plugin()

def install(build):
    assert (build/'BreakLab.exe').is_file() and (build/'BreakLab'/'Content'/'Paks'/'BreakLab-Windows.pak').is_file()
    local = list(files(build))
    # This small manifest belongs to the staged Engine runtime, not a player's saved data.
    manifest = build/'Engine'/'Saved'/'Config'/'Windows'/'Manifest.ini'
    if manifest.exists():
        local.append(manifest)
    n = 0
    for f in local:
        if f.name.startswith('Manifest_'):
            continue
        destination = RUNTIME/f.relative_to(build)
        destination.parent.mkdir(parents=True,exist_ok=True)
        shutil.copy2(f,destination)
        assert f.stat().st_size == destination.stat().st_size
        n += 1
    shutil.copy2(ROOT/'Tools'/'Windowed.cmd',RUNTIME/'Windowed.cmd')
    shutil.copy2(ROOT/'Tools'/'Objects.cmd',RUNTIME/'Objects.cmd')
    shutil.copy2(ROOT/'Docs'/'试玩说明.md',RUNTIME/'试玩说明.md')
    print('Installed',n+3,'files')

def runtime():
    yield from files(RUNTIME)
    manifest=RUNTIME/'Engine'/'Saved'/'Config'/'Windows'/'Manifest.ini'
    if manifest.exists():
        yield manifest

def archive(name,base,top,paths):
    dest = DIST/(name+'.zip')
    entries = {top+'/'+f.relative_to(base).as_posix():f for f in paths}
    assert entries and all(f.is_file() for f in entries.values())
    assert all(not any(b in item for b in ('/Intermediate/', '/BreakLab/Saved/', '.pdb')) for item in entries)
    with zipfile.ZipFile(dest,'w',compression=zipfile.ZIP_DEFLATED,compresslevel=5) as z:
        for item, f in sorted(entries.items()):
            if f.suffix.lower() in ('.png','.mp4','.ucas','.pak'):
                z.write(f,item,zipfile.ZIP_STORED)
            else:
                z.write(f,item)
    with zipfile.ZipFile(dest) as z:
        assert z.testzip() is None
        assert set(z.namelist()) == set(entries)
        assert all(z.getinfo(item).file_size==f.stat().st_size for item,f in entries.items())
    print(dest.name,len(entries),'files',dest.stat().st_size,'bytes')

def publish(which):
    DIST.mkdir(exist_ok=True)
    if which in ('plugin','all'):
        archive('BurstLite-UE59-Win64',PLUGIN,'BurstLite',plugin(True))
        archive('BurstLite-Source',PLUGIN,'BurstLite',plugin())
    if which in ('source','all'):
        archive('BreakLab-Source',ROOT,'BreakLab',source())
    if which in ('game','all'):
        assert (RUNTIME/'BreakLab.exe').is_file()
        archive('BreakLab-Win64',RUNTIME,'BreakLab-Win64',runtime())
    with (DIST/'SHA256SUMS.txt').open('w',encoding='ascii',newline='\n') as out:
        for f in sorted(DIST.glob('*.zip')):
            with f.open('rb') as stream:
                digest=hashlib.file_digest(stream,'sha256').hexdigest()
            out.write(digest+'  '+f.name+'\n')

if __name__=='__main__':
    parser=argparse.ArgumentParser()
    parser.add_argument('--install',type=Path,help='Windows archive directory from UAT')
    parser.add_argument('--zip',choices=['all','source','plugin','game'])
    opts=parser.parse_args()
    if opts.install:
        install(opts.install)
    if opts.zip:
        publish(opts.zip)
    if not (opts.install or opts.zip):
        parser.error('Specify --install or --zip')
