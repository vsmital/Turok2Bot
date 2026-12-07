#!/usr/bin/env python3
"""Snapshot the installed game build into vendor/<buildid>/ and run the static analyses.

    tools/vendor.py ["E:/SteamLibrary/steamapps/common/Turok 2 - Seeds of Evil"]

Writes vendor/<buildid>/: Turok2.exe (copy), build.json, kpf/ (text files from
game.kpf: scripts, defs, map rotations, configs) and analysis/ (strings.tsv,
rtti.tsv, functions.tsv). vendor/current names the newest build.
"""
import hashlib
import json
import os
import re
import shutil
import subprocess
import sys
import zipfile

from pe import PE

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
DEFAULT = 'E:/SteamLibrary/steamapps/common/Turok 2 - Seeds of Evil'
TEXT = re.compile(r'^(scripts|defs|cinemas|localization)/|\.(txt|cfg|def)$', re.I)


def manifest(game):
    apps = os.path.dirname(os.path.dirname(game))
    p = os.path.join(apps, 'appmanifest_405830.acf')
    if not os.path.exists(p):
        return {}
    s = open(p, encoding='utf-8').read()
    return dict(re.findall(r'"(appid|buildid|LastUpdated)"\s+"(\d+)"', s))


def main():
    game = sys.argv[1] if len(sys.argv) > 1 else DEFAULT
    exe = os.path.join(game, 'Turok2.exe')
    m = manifest(game)
    build = m.get('buildid') or hashlib.sha256(open(exe, 'rb').read()).hexdigest()[:12]
    out = os.path.join(ROOT, 'vendor', build)
    os.makedirs(os.path.join(out, 'analysis'), exist_ok=True)
    shutil.copy2(exe, out)
    for f in ('changelog.txt',):
        if os.path.exists(os.path.join(game, f)):
            shutil.copy2(os.path.join(game, f), out)
    pe = PE(os.path.join(out, 'Turok2.exe'))
    info = dict(m, sha256=hashlib.sha256(pe.data).hexdigest(), timestamp='0x%08x' % pe.timestamp,
                codeview=pe.codeview(), source=game)
    json.dump(info, open(os.path.join(out, 'build.json'), 'w'), indent=2)

    with zipfile.ZipFile(os.path.join(game, 'game.kpf')) as z:
        names = [n for n in z.namelist() if TEXT.search(n)]
        for n in names:
            dst = os.path.join(out, 'kpf', n)
            os.makedirs(os.path.dirname(dst), exist_ok=True)
            with open(dst, 'wb') as f:
                f.write(z.read(n))
        with open(os.path.join(out, 'analysis', 'kpf-index.tsv'), 'w', encoding='utf-8') as f:
            for i in z.infolist():
                f.write('%s\t%d\n' % (i.filename, i.file_size))
    for d in ('mprotation',):
        if os.path.isdir(os.path.join(game, d)):
            shutil.copytree(os.path.join(game, d), os.path.join(out, 'kpf', d), dirs_exist_ok=True)

    a = os.path.join(out, 'analysis')
    exe2 = os.path.join(out, 'Turok2.exe')
    py = [sys.executable]
    subprocess.check_call(py + [os.path.join(HERE, 'strings.py'), exe2, '-o', os.path.join(a, 'strings.tsv')])
    subprocess.check_call(py + [os.path.join(HERE, 'rtti.py'), exe2, '-o', os.path.join(a, 'rtti.tsv')])
    with open(os.path.join(a, 'functions.tsv'), 'w') as f:
        for b, e, _ in pe.functions():
            f.write('0x%x\t0x%x\n' % (b, e))
    with open(os.path.join(ROOT, 'vendor', 'current'), 'w') as f:
        f.write(build + '\n')
    print('vendor/%s: %d kpf text files, sha256 %s' % (build, len(names), info['sha256']))


if __name__ == '__main__':
    main()
