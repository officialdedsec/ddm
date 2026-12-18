#!/usr/bin/env python3
"""Pack the files DDM carries inside itself, for the Linux build.

On Windows these are RCDATA resources named in res/helpres.rc, which build.sh generates. This writes the same
set into one pack that build-linux.sh turns into an object file with objcopy, and src/platform/linux/winres.cpp
reads them out under the identical names - so src/core and src/ui look resources up the same way on both
platforms and neither needs an #ifdef.

The names must match res/helpres.rc exactly, because that is what the code asks for: HELPTEXT, LANGS_*,
FLAG_*, CFLAG_*, GEOIPDB and so on.

    python3 tools/make_linux_resources.py            # -> out/linux/ddm-resources.pack
"""
import os
import struct
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
RES = os.path.join(ROOT, 'res')
OUT = os.path.join(ROOT, 'out', 'linux', 'ddm-resources.pack')


def resource_name(path, prefix=''):
    """The RCDATA name build.sh would give this file: the stem, upper-cased, dashes to underscores."""
    stem = os.path.splitext(os.path.basename(path))[0]
    return prefix + stem.upper().replace('-', '_')


def collect():
    """Every file, paired with the name the code asks for. Mirrors the generator block in build.sh."""
    items = []

    def add(name, path):
        if os.path.isfile(path):
            items.append((name, path))

    add('HELPTEXT', os.path.join(RES, 'help.txt'))
    add('GEOIPDB', os.path.join(RES, 'geoip.bin'))
    add('SITESJSON', os.path.join(RES, 'sites.json'))

    for folder, prefix in (('lang', 'LANG_'), ('flags', 'FLAG_'), ('cflags', 'CFLAG_'),
                           ('sounds', 'SOUND_'), ('icons', 'ICON_')):
        d = os.path.join(RES, folder)
        if not os.path.isdir(d):
            continue
        for f in sorted(os.listdir(d)):
            p = os.path.join(d, f)
            if os.path.isfile(p):
                add(resource_name(p, prefix), p)

    # Anything else sitting directly in res/ that the Windows build embeds too
    for f in sorted(os.listdir(RES)):
        p = os.path.join(RES, f)
        if not os.path.isfile(p) or f.endswith(('.rc', '.ico', '.manifest')):
            continue
        name = resource_name(p)
        if name not in {n for n, _ in items} and f not in {'help.txt', 'geoip.bin', 'sites.json'}:
            add(name, p)
    return items


def main():
    items = collect()
    if not items:
        sys.exit('no resources found under res/ - run this from the repository')

    # Two passes: the header's size has to be known before the offsets inside it can be written.
    header_len = 7 + 4 + sum(2 + len(name.encode('utf-8')) + 8 for name, _ in items)
    body, offsets = bytearray(), {}
    for name, path in items:
        with open(path, 'rb') as f:
            data = f.read()
        offsets[name] = (header_len + len(body), len(data))
        body += data

    out = bytearray(b'DDMRES1')
    out += struct.pack('<I', len(items))
    for name, _ in items:
        raw = name.encode('utf-8')
        off, size = offsets[name]
        out += struct.pack('<H', len(raw)) + raw + struct.pack('<II', off, size)
    assert len(out) == header_len, 'header size mismatch'
    out += body

    os.makedirs(os.path.dirname(OUT), exist_ok=True)
    with open(OUT, 'wb') as f:
        f.write(out)
    print(f'{len(items)} resources, {len(out)} bytes -> out/linux/ddm-resources.pack')
    for name, path in items[:4]:
        print(f'   {name:16s} {os.path.relpath(path, ROOT)}')
    if len(items) > 4:
        print(f'   ... and {len(items) - 4} more')


if __name__ == '__main__':
    main()
