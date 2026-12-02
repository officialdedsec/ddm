#!/usr/bin/env python3
"""Turn "<todo number>|translation" lines into tools/tr/<code>.txt ("N|…" / "EN|…").

The numbers are the ones tools/i18n_todo.py writes, so a translator can work from todo.txt as it stands.
  python3 tools/i18n_fromtodo.py zh-Hans work/zh-Hans.todo "@code zh-Hans" "@name 简体中文" "@english Chinese (Simplified)"
Existing translations in tools/tr/<code>.txt are kept unless a new line replaces them.
"""
import os, re, sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, 'tools'))


def lines(name):
    p = os.path.join(ROOT, 'tools', name)
    if not os.path.exists(p):
        return []
    return [l for l in open(p, encoding='utf-8').read().split('\n') if l and not l.startswith('#')]


def todo_keys():
    """todo number -> "N" or "EN", exactly as tools/i18n_todo.py numbers them."""
    import importlib.util
    spec = importlib.util.spec_from_file_location('t', os.path.join(ROOT, 'tools', 'i18n_todo.py'))
    skip = None
    src = open(os.path.join(ROOT, 'tools', 'i18n_todo.py'), encoding='utf-8').read()
    ns = {'__file__': os.path.join(ROOT, 'tools', 'i18n_todo.py')}
    exec(src.split('lines = []')[0], ns)          # just the SKIP list, not the file writing
    skip = ns['SKIP']
    base, extra = lines('strings.txt'), lines('strings-extra.txt')
    keys, seen, n = {}, set(), 0
    for table, prefix in ((base, ''), (extra, 'E')):
        for i, l in enumerate(table, 1):
            if l in seen:
                continue
            seen.add(l)
            if any(re.search(r, l) for r in skip):
                continue
            n += 1
            keys[n] = (prefix + str(i), l)
    return keys


def main(code, path, *heads):
    keys = todo_keys()
    out, bad = {}, 0
    old = os.path.join(ROOT, 'tools/tr', code + '.txt')
    oldheads = []
    if os.path.exists(old):
        for l in open(old, encoding='utf-8').read().split('\n'):
            l = l.rstrip('\r')
            if l.startswith('@'):
                oldheads.append(l)
            else:
                m = re.match(r'^(E?\d+)\|(.*)$', l)
                if m:
                    out[m.group(1)] = m.group(2)
    todoheads = []
    for n, l in enumerate(open(path, encoding='utf-8').read().split('\n'), 1):
        l = l.rstrip('\r')
        if not l.strip() or l.startswith('#'):
            continue
        if l.startswith('@'):      # a new language names itself at the top of its own todo file
            todoheads.append(l); continue
        m = re.match(r'^(\d+)\|(.*)$', l)
        if not m:
            print('%s:%d: not "number|text": %s' % (path, n, l[:60])); bad += 1; continue
        num = int(m.group(1))
        if num not in keys:
            print('%s:%d: no todo line %d' % (path, n, num)); bad += 1; continue
        key, en = keys[num]
        to = m.group(2).strip()
        if not to:
            continue
        if en[:1] == ' ' and to[:1] != ' ': to = ' ' + to       # joined onto other text
        if en[-1:] == ' ' and to[-1:] != ' ': to = to + ' '
        for part in set(re.findall(r'\{\d\}', en)):   # the changing parts must survive
            if part not in to:
                print('%s:%d: %s missing from the translation of %r' % (path, n, part, en[:50])); bad += 1
        out[key] = to
    heads = list(heads) or todoheads or oldheads
    with open(old, 'w', encoding='utf-8') as f:
        for h in heads:
            f.write(h + '\n')
        for key in sorted(out, key=lambda k: (k.startswith('E'), int(k.lstrip('E')))):
            f.write('%s|%s\n' % (key, out[key]))
    print('%s: %d translations, %d problems' % (code, len(out), bad))
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main(*sys.argv[1:]))
