"""KiCad 9 symbol-library helpers: find a symbol, resolve `extends`, list its pins."""
import re

LIBDIR = '/usr/share/kicad/symbols'


def block_str(text, start):
    """Return the balanced s-expression that starts at text[start]."""
    d = 0
    j = start
    while j < len(text):
        c = text[j]
        if c == '"':
            j += 1
            while text[j] != '"':
                j += 2 if text[j] == '\\' else 1
        elif c == '(':
            d += 1
        elif c == ')':
            d -= 1
            if d == 0:
                return text[start:j + 1]
        j += 1
    raise ValueError('unbalanced s-expression')


_cache = {}


def libtext(lib):
    if lib not in _cache:
        _cache[lib] = open(f'{LIBDIR}/{lib}.kicad_sym').read()
    return _cache[lib]


def find_sym(lib, name):
    t = libtext(lib)
    for tail in ('\n', ' '):
        i = t.find(f'(symbol "{name}"{tail}')
        if i >= 0:
            return block_str(t, i)
    raise KeyError(f'{lib}:{name}')


def props_of(blk):
    out, i = [], 0
    while True:
        i = blk.find('(property "', i)
        if i < 0:
            return out
        b = block_str(blk, i)
        out.append(b)
        i += len(b)


def resolve(lib_id, custom=None):
    """Symbol block named lib_id, with `extends` flattened. custom(name) supplies project symbols."""
    lib, name = lib_id.split(':')
    if custom and lib == 'endo':
        blk = custom(name)
    else:
        blk = find_sym(lib, name)
        m = re.search(r'\(extends "([^"]+)"\)', blk)
        if m:
            parent = find_sym(lib, m.group(1))
            body = parent
            for p in props_of(parent):
                body = body.replace(p, '', 1)
            body = body.replace(f'(symbol "{m.group(1)}_', f'(symbol "{name}_')
            body = body.replace(f'(symbol "{m.group(1)}"', f'(symbol "{name}"' + ''.join(props_of(blk)), 1)
            blk = body
    return blk.replace(f'(symbol "{name}"', f'(symbol "{lib_id}"', 1)


def pins_of(blk):
    pins = []
    for m in re.finditer(r'\(pin (\w+) \w+\s*\(at ([-\d.]+) ([-\d.]+) (\d+)\)\s*\(length ([\d.]+)\)(.*?)'
                         r'\(name "([^"]*)".*?\(number "([^"]*)"', blk, re.S):
        pins.append(dict(type=m.group(1), x=float(m.group(2)), y=float(m.group(3)), ang=int(m.group(4)),
                         name=m.group(7), num=m.group(8)))
    return pins


def lib_prop(blk, key):
    m = re.search(r'\(property "' + key + r'" "([^"]*)"', blk)
    return m.group(1) if m else ''
