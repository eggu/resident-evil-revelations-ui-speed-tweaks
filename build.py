#!/usr/bin/env python3
"""Build and package the ASI without requiring a game installation."""
from pathlib import Path
import hashlib, re, subprocess, zipfile

ROOT = Path(__file__).resolve().parent
VERSION = '1.0.0'
NAME = 'RERev.UISpeedTweaks'


def source_keys(source):
    """(section, key) pairs the ASI reads from the settings file."""
    keys = set(re.findall(r'(?:setting_enabled|decimal_setting|read_number)\(path, L"([^"]+)", L"([^"]+)"', source))
    keys |= {('AnimationSpeed', k) for k in re.findall(r'animation_speed\(path, L"([^"]+)"\)', source)}
    return keys


def ini_keys(text):
    keys, section = set(), None
    for line in map(str.strip, text.splitlines()):
        if line.startswith('['):
            section = line[1:-1]
        elif '=' in line and not line.startswith(';'):
            keys.add((section, line.split('=', 1)[0]))
    return keys


def main():
    source = ROOT / 'src/ui_speed_tweaks.c'
    ini = ROOT / f'{NAME}.ini'
    expected, found = source_keys(source.read_text(encoding='utf-8')), ini_keys(ini.read_text(encoding='utf-8'))
    if expected != found:
        raise SystemExit(f'{ini.name} keys differ from the source: missing {expected - found}, unused {found - expected}')

    build = ROOT / 'build'
    build.mkdir(exist_ok=True)
    asi = build / f'{NAME}.asi'
    subprocess.run(['i686-w64-mingw32-gcc', '-std=c11', '-Wall', '-Wextra', '-Werror', '-O2', '-msse2',
                    '-mfpmath=sse', '-shared', '-nostdlib', '-Wl,--entry,_DllMain@12', '-Wl,--no-insert-timestamp',
                    '-o', str(asi), str(source), '-lkernel32'], check=True)

    dist = ROOT / 'dist'
    dist.mkdir(exist_ok=True)
    archive = dist / f'RERev-UI-Speed-Tweaks-{VERSION}.zip'
    with zipfile.ZipFile(archive, 'w', zipfile.ZIP_DEFLATED) as z:
        for path in (asi, ini, ROOT / 'README.md', ROOT / 'README.ko.md', ROOT / 'LICENSE'):
            # Fixed timestamps keep the archive reproducible.
            z.writestr(zipfile.ZipInfo(path.name, (2026, 1, 1, 0, 0, 0)), path.read_bytes(), zipfile.ZIP_DEFLATED)
    for path in (asi, archive):
        print(hashlib.sha256(path.read_bytes()).hexdigest(), path.relative_to(ROOT))


if __name__ == '__main__':
    main()
