#!/usr/bin/env python3
"""Pack an offline "which country is this address in" table into res/geoip.bin.

DDM shows the country of the server a download is coming from. It works it out on your PC, from this table:
no address of yours and nothing about what you download is ever sent anywhere.

The data is the `server-country` set from https://github.com/sapics/ip-location-db, published under the Open
Data Commons Public Domain Dedication and Licence (PDDL) 1.0 - public domain, free to use without attribution.
That set is built for locating servers (hosting, CDNs, data centres) rather than people, which is exactly what
a download manager needs.

Run it when you want to refresh the table (it needs the network, the build does not):

    python3 tools/make_geoip.py

What it writes: res/geoip.bin, read by src/core/geoip.cpp. It is raw-deflate (no zlib or gzip header, so
miniz's mz_inflate with -MZ_DEFAULT_WINDOW_BITS reads it), and inside:

    "DDMGEO2"               7 bytes
    u8   v6bits             how many of an IPv6 address's top bits the v6 table keys on (48)
    u16  countries          then, for each: 2 letters, u8 name length, the name in UTF-8
    u32  v4entries, v4 delta bytes, v4 country bytes
    u32  v6entries, v6 delta bytes, v6 country bytes
    v4 deltas               per entry: varint (start - the entry before it)
    v4 countries            per entry: u8 index into the country list (255 = not known)
    v6 deltas, v6 countries the same, keyed on address >> (128 - v6bits)

Addresses and countries are kept apart rather than interleaved: each stream then compresses against its own
kind of data, which is about 100 KB smaller.

Each entry starts where it says and runs until the next one starts, so a lookup is one binary search. Gaps in
the data get an entry of their own marked 255.

Both floors are 1, which keeps every distinction in the data, because folding narrow entries into their
neighbour turns out to be a bad trade. Weighed by address space it looks free, but address space is the wrong
scale: a handful of enormous allocations drown out everything else, and the entries that disappear are the
small, specific ones - a CDN's own range, a hosting block - which are exactly the addresses a download
manager meets. Folding anything below a /24 was measured answering 19.8% of the data's ranges with a
neighbouring country, while reading 0.02% wrong by address space. Raise a floor only against a per-range
measurement.

IPv4 is exact. IPv6 keys on the top 64 bits: about 1.8% of the IPv6 ranges split finer than a /64, and in
those the containing /64's country answers for the whole block. Keying on /48 instead would halve the file
but miss 23% of the ranges, Cloudflare's among them.
"""
import json
import os
import struct
import sys
import urllib.request
import zlib

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, 'res', 'geoip.bin')
CACHE = os.path.join(ROOT, 'out', 'geoip-src')
BASE = 'https://github.com/sapics/ip-location-db/releases/download/latest/'
ISO = 'https://raw.githubusercontent.com/lukes/ISO-3166-Countries-with-Regional-Codes/master/all/all.json'
V6BITS = 64            # how many of an IPv6 address's top bits the table keys on
V4FLOOR = 1            # 1 = keep every distinction the data makes; see the note on folding below
V6FLOOR = 1

# Names people recognise, where the official ISO one is a mouthful or not what anyone says out loud.
NAMES = {
    'AC': 'Ascension Island', 'AN': 'Netherlands Antilles', 'BO': 'Bolivia', 'BN': 'Brunei',
    'BQ': 'Caribbean Netherlands', 'CC': 'Cocos Islands', 'CD': 'DR Congo', 'CG': 'Congo',
    'CI': "Côte d'Ivoire", 'CZ': 'Czechia', 'FK': 'Falkland Islands', 'FM': 'Micronesia',
    'GB': 'United Kingdom', 'GS': 'South Georgia', 'HM': 'Heard & McDonald Islands',
    'IO': 'British Indian Ocean Territory', 'IR': 'Iran', 'KP': 'North Korea', 'KR': 'South Korea',
    'LA': 'Laos', 'MD': 'Moldova', 'MF': 'Saint Martin', 'MK': 'North Macedonia',
    'MP': 'Northern Mariana Islands', 'NL': 'Netherlands', 'PM': 'Saint Pierre & Miquelon',
    'PS': 'Palestine', 'RU': 'Russia', 'SH': 'Saint Helena', 'SX': 'Sint Maarten', 'SY': 'Syria',
    'TA': 'Tristan da Cunha', 'TF': 'French Southern Territories', 'TW': 'Taiwan', 'TZ': 'Tanzania',
    'UM': 'U.S. Minor Outlying Islands', 'US': 'United States', 'VA': 'Vatican City', 'VC': 'Saint Vincent',
    'VE': 'Venezuela', 'VG': 'British Virgin Islands', 'VI': 'U.S. Virgin Islands', 'VN': 'Vietnam',
    'XK': 'Kosovo',
}


def fetch(name, url):
    os.makedirs(CACHE, exist_ok=True)
    path = os.path.join(CACHE, name)
    if os.path.exists(path) and os.path.getsize(path) > 1024:
        print('cached  ', name)
        return path
    print('download', name)
    with urllib.request.urlopen(url, timeout=600) as r, open(path, 'wb') as f:
        while True:
            chunk = r.read(1 << 20)
            if not chunk:
                break
            f.write(chunk)
    return path


def varint(n):
    out = bytearray()
    while True:
        b = n & 0x7F
        n >>= 7
        if n:
            out.append(b | 0x80)
        else:
            out.append(b)
            return bytes(out)


def fold(entries, floor, top):
    """Entries narrower than floor give way to the one before them, until none is left."""
    while True:
        kept, i, dropped = [entries[0]], 1, 0
        while i < len(entries):
            start, cc = entries[i]
            end = entries[i + 1][0] if i + 1 < len(entries) else top
            if end - start < floor:
                i += 1
                dropped += 1
                continue        # too narrow to keep: the entry before it covers this ground now
            if kept[-1][1] == cc:
                i += 1
                continue
            kept.append((start, cc))
            i += 1
        entries = kept
        if not dropped:
            return entries


def table(path, shift):
    """The CSV's rows, sorted, merged, with a 255 entry wherever the data says nothing."""
    rows = []
    with open(path, encoding='utf-8') as f:
        for line in f:
            line = line.rstrip('\n')
            if not line:
                continue
            a, b, cc = line.split(',')
            rows.append((int(a) >> shift, int(b) >> shift, cc))
    rows.sort()
    out, prev = [], -1
    for a, b, cc in rows:
        if a > prev + 1:
            out.append((prev + 1, None))
        out.append((a, cc))
        prev = max(prev, b)
    out.append((prev + 1, None))
    merged = []
    for start, cc in out:
        if merged and merged[-1][1] == cc:
            continue        # the one before already says this
        merged.append((start, cc))
    return merged


def main():
    v4 = fold(table(fetch('server-country-ipv4-num.csv', BASE + 'server-country-ipv4-num.csv'), 0), V4FLOOR, 1 << 32)
    v6 = fold(table(fetch('server-country-ipv6-num.csv', BASE + 'server-country-ipv6-num.csv'), 128 - V6BITS), V6FLOOR, 1 << V6BITS)
    iso = {d['alpha-2']: d['name'] for d in json.load(open(fetch('iso3166.json', ISO), encoding='utf-8'))}

    codes = sorted({cc for start, cc in v4 + v6 if cc})
    index = {cc: i for i, cc in enumerate(codes)}
    if len(codes) > 254:
        sys.exit('more than 254 countries: the one-byte index in the table is not enough')

    body = bytearray(b'DDMGEO2')
    body.append(V6BITS)
    body += struct.pack('<H', len(codes))
    for cc in codes:
        name = NAMES.get(cc) or iso.get(cc) or cc
        raw = name.encode('utf-8')
        if len(raw) > 255:
            sys.exit('country name too long: ' + name)
        body += cc.encode('ascii') + bytes([len(raw)]) + raw

    streams = []
    for entries in (v4, v6):
        deltas, countries, last = bytearray(), bytearray(), 0
        for start, cc in entries:
            deltas += varint(start - last)
            last = start
            countries.append(255 if cc is None else index[cc])
        streams.append((bytes(deltas), bytes(countries)))
    body += struct.pack('<III', len(v4), len(streams[0][0]), len(streams[0][1]))
    body += struct.pack('<III', len(v6), len(streams[1][0]), len(streams[1][1]))
    for deltas, countries in streams:
        body += deltas + countries

    z = zlib.compressobj(9, zlib.DEFLATED, -15)   # raw deflate: what miniz reads with -MZ_DEFAULT_WINDOW_BITS
    packed = z.compress(bytes(body)) + z.flush()
    os.makedirs(os.path.dirname(OUT), exist_ok=True)
    with open(OUT, 'wb') as f:
        f.write(struct.pack('<I', len(body)))   # how much it unpacks to, so the reader allocates once
        f.write(packed)
    print(f'{len(codes)} countries, {len(v4)} IPv4 entries, {len(v6)} IPv6 entries (/{V6BITS} keys)')
    print(f'res/geoip.bin: {len(packed) + 4} bytes on disk, {len(body)} in memory')


if __name__ == '__main__':
    main()
