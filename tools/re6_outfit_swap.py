"""Dress one female costume's body in another's: the receiver's body archive with the donor's body model files.

All female bodies share one skeleton (same ids, offsets and parents for the core bones; checked 2026-11-27 over every
female costume), so the donor's MOD moves with the receiver's motions. Swapped: the body MOD, MRL (and its _n texture
variants), rCnsTinyChain (CTC) and CCL, renamed to the receiver's body path, plus every texture the donor MRLs name.
Kept: everything else of the receiver (motion soft files, effects, sounds) and the receiver's head and hand archives.
Only costumes whose body textures are in the body archive (no uPlTex texture set) are handled.

    python3 tools/re6_outfit_swap.py <game DX9 folder> uPl05SherryOmake00 uPl06AdaOmake00 <out folder> [--graft-neck]

--graft-neck: also graft the receiver body's neck skin into the swapped body (re6_neck_graft.py), for a receiver whose
lower neck is part of its body (Sherry EX1, Helena EX1) wearing a donor whose lower neck is part of its head (Ada EX1).
"""
import os
import struct
import sys
import zlib

from re6_model import MOD_TYPE, MRL_TYPE, TEX_TYPE, mod_material_hashes
from re6_neck_graft import clear_collar, graft, neck_points

BODY_TYPES = {MOD_TYPE, MRL_TYPE, 0x535d969f, 0x0026e7ff}  # model, material, chain (CTC), CCL
DATA_START, ROW = 0x8000, 80


def read_arc(path):
    d = open(path, 'rb').read()
    if d[:4] != b'ARC\0' or struct.unpack_from('<H', d, 4)[0] != 7:
        raise ValueError('not an ARC 7 file: ' + path)
    out = []
    for i in range(struct.unpack_from('<H', d, 6)[0]):
        o = 8 + i * ROW
        name = d[o:o + 64].split(b'\0')[0].decode('latin1')
        t, packed, size, off = struct.unpack_from('<IIII', d, o + 64)
        out.append({'path': name, 'type': t, 'size': size, 'data': d[off:off + packed]})
    return out


def write_arc(path, entries):
    head = 8 + len(entries) * ROW
    if head > DATA_START:
        raise ValueError('too many entries: %d' % len(entries))
    out = bytearray(DATA_START)
    out[:8] = b'ARC\0' + struct.pack('<HH', 7, len(entries))
    off = DATA_START
    for i, e in enumerate(entries):
        name = e['path'].encode('latin1')
        if len(name) > 63:
            raise ValueError('path too long: ' + e['path'])
        o = 8 + i * ROW
        out[o:o + len(name)] = name
        struct.pack_into('<IIII', out, o + 64, e['type'], len(e['data']), e['size'], off)
        off += len(e['data'])
    with open(path, 'wb') as f:
        f.write(out)
        for e in entries:
            f.write(e['data'])


def unpack(e):
    return zlib.decompress(e['data'])


def mrl_textures(d):
    texs, tex_at = struct.unpack_from('<I', d, 12)[0], struct.unpack_from('<I', d, 20)[0]
    return [d[tex_at + i * 76 + 12:tex_at + i * 76 + 76].split(b'\0')[0].decode('latin1') for i in range(texs)]


def mrl_hashes(d):
    mats, mat_at = struct.unpack_from('<I', d, 8)[0], struct.unpack_from('<I', d, 24)[0]
    return {struct.unpack_from('<I', d, mat_at + i * 60 + 4)[0] for i in range(mats)}


def body_path(entries):
    """The archive's own player model: the largest one (a mod may carry another, as outfit.h body_path)."""
    models = [e for e in entries if e['type'] == MOD_TYPE and '\\model\\pl' in e['path']]
    if not models:
        raise ValueError('no body model')
    return max(models, key=lambda e: e['size'] & 0x1fffffff)['path']


def variant_of(path, body):
    """'' for the body path, '_n' for a texture variant MRL of it, None otherwise."""
    low, b = path.lower(), body.lower()
    if low == b:
        return ''
    if low.startswith(b + '_') and low[len(b) + 1:].isdigit():
        return low[len(b):]
    return None


def set_archives(dx9, entries):
    """[(file name, entries)] of the texture sets holding a body material variant of this body archive's model
    (uPlTexNNNN_n.arc with plNNNN_n), in set order. Costumes whose bodies keep their materials at home have none."""
    body = body_path(entries)
    number = body.split('\\')[-1][2:]
    out = []
    for f in sorted(os.listdir(dx9)):
        if f.lower().startswith('upltex' + number.lower() + '_') and f.lower().endswith('.arc'):
            es = read_arc(os.path.join(dx9, f))
            if any(e['type'] == MRL_TYPE and variant_of(e['path'], body) for e in es):
                out.append((f[:-4], es))
    return out


def real_mrl(e):
    """An MRL with materials: costumes with texture sets keep a 28-byte stub in their body and head archives."""
    return e is not None and len(unpack(e)) > 0x20 and mrl_hashes(unpack(e))


def head_material(dx9, head):
    """The head model's MRL entry: its own, else (a costume with texture sets) the first set variant, plNNNN_n in
    uPlTexNNN0_n (Sherry's heads pl0503 in uPlTex0500_n)."""
    hpath = body_path(head)
    own = next((e for e in head if e['type'] == MRL_TYPE and e['path'] == hpath), None)
    if real_mrl(own):
        return own
    number = hpath.split('\\')[-1][2:]
    for f in sorted(os.listdir(dx9)):
        if f.lower().startswith('upltex' + number[:3].lower() + '0_') and f.lower().endswith('.arc'):
            for e in read_arc(os.path.join(dx9, f)):
                if e['type'] == MRL_TYPE and variant_of(e['path'], hpath) and real_mrl(e):
                    return e
    raise ValueError('no material file for ' + hpath)


def chain_paths(entries):
    """type -> path of the body's chain (CTC) and CCL files: named after the model, except Sherry Snow's (pl0500)."""
    return {e['type']: e['path'] for e in entries if e['type'] in (0x535d969f, 0x0026e7ff) and '\\model\\pl' in e['path']}


def is_body_file(e, body, chains):
    v = variant_of(e['path'], body)
    return e['type'] in BODY_TYPES and (v is not None or chains.get(e['type']) == e['path'])


def swap(receiver, donor, donor_sets=(), receiver_sets=()):
    """(the receiver's body archive entries with the donor's body, {set archive name: its entries with the donor's
    material variant}). The donor's material variants and textures come from its body archive, then its texture sets."""
    rbody, dbody = body_path(receiver), body_path(donor)
    rchains, dchains = chain_paths(receiver), chain_paths(donor)
    if 0x0026e7ff not in rchains and 0x535d969f in rchains:  # the game has a CCL beside its chain
        rchains[0x0026e7ff] = rchains[0x535d969f]
    donor_body = {}
    for e in donor:
        if is_body_file(e, dbody, dchains):
            donor_body[(e['type'], variant_of(e['path'], dbody) or '')] = e
    for _name, es in donor_sets:
        for e in es:
            v = variant_of(e['path'], dbody)
            if e['type'] == MRL_TYPE and v and (MRL_TYPE, v) not in donor_body:
                donor_body[(MRL_TYPE, v)] = e
    donor_tex = {e['path'].lower(): e for e in donor if e['type'] == TEX_TYPE}
    for _name, es in donor_sets:
        for e in es:
            if e['type'] == TEX_TYPE and e['path'].lower() not in donor_tex:
                donor_tex[e['path'].lower()] = e
    used = set(mod_material_hashes(unpack(donor_body[(MOD_TYPE, '')])))  # Sherry EX1's pl0590_1 lacks some of pl0590's

    def covers(d):
        return d is not None and used <= mrl_hashes(unpack(d))
    # the donor's base material: its own, else (a stub, texture sets) its first covering set variant
    base = donor_body[(MRL_TYPE, '')]
    if not covers(base):
        base = next((d for (t, v), d in sorted(donor_body.items(), key=lambda kv: kv[0][1]) if t == MRL_TYPE and v and covers(d)), base)
        donor_body[(MRL_TYPE, '')] = base

    def variant(v):  # the donor's material for a receiver variant: its own when it covers the model, else its base
        d = donor_body.get((MRL_TYPE, v))
        return d if covers(d) else base
    have = {(e['type'], e['path'].lower()) for e in receiver}
    out, inserted = [], False
    for e in receiver:
        if not is_body_file(e, rbody, rchains):
            out.append(e)
            continue
        if not inserted:  # textures, then the donor's base body files, where the receiver's body began
            inserted = True
            for t in sorted({p.lower() for (t, vv), d in donor_body.items() if t == MRL_TYPE for p in mrl_textures(unpack(d))}):
                if (TEX_TYPE, t) not in have and t in donor_tex:
                    out.append(donor_tex[t])
            for (t, vv), d in donor_body.items():
                if vv == '':
                    out.append(dict(d, path=rchains.get(t, rbody) if t != MRL_TYPE and t != MOD_TYPE else rbody))
        v = variant_of(e['path'], rbody)
        if v and e['type'] == MRL_TYPE:
            out.append(dict(variant(v), path=e['path']))
    sets = {}
    for name, es in receiver_sets:
        sets[name] = [dict(variant(variant_of(e['path'], rbody)), path=e['path'])
                      if e['type'] == MRL_TYPE and variant_of(e['path'], rbody) else e for e in es]
    return out, sets


def check(archives, receiver, pool):
    """Every material the body model names exists in every body MRL, and every texture a body MRL names is in the
    composed archives (or missing from every source archive too)."""
    rbody = body_path(receiver)
    names = {e['path'].lower() for es in archives.values() for e in es if e['type'] == TEX_TYPE}
    known = {e['path'].lower() for e in pool if e['type'] == TEX_TYPE}
    mod = next(e for es in archives.values() for e in es if e['type'] == MOD_TYPE and e['path'] == rbody)
    used = set(mod_material_hashes(unpack(mod)))
    problems = []
    for name, es in archives.items():
        for e in es:
            if e['type'] == MRL_TYPE and variant_of(e['path'], rbody) is not None:
                d = unpack(e)
                if not used <= mrl_hashes(d):
                    problems.append('%s: %s lacks materials of the model' % (name, e['path']))
                for t in mrl_textures(d):
                    if t.lower() not in names and t.lower() in known:
                        problems.append('%s: %s: %s not in the archives' % (name, e['path'], t))
        assert len(es) <= (DATA_START - 8) // ROW
    return problems


# Lowest y of the grafted neck skin per receiver character, checked by offline renders in turned and raised head poses:
# Sherry's neck needs everything from 136 to stay closed; Helena's skin below 140.5 is her low-cut chest and shows through
# Ada EX1's dress.
NECK_CUT = {5: 136.0, 1: 140.5}


def graft_neck(archives, body_name, receiver, cut, head, receiver_sets, head_mrl_entry):
    """`archives` (name -> entries) with the receiver body's neck skin grafted into the swapped body model and every
    body MRL (body archive and texture sets), and the donor's collar eased out where the receiver's neck (head and
    graft) is thicker. Returns (archives, triangles, push)."""
    rbody = body_path(receiver)
    recv_mod = unpack(next(e for e in receiver if e['type'] == MOD_TYPE and e['path'] == rbody))
    recv_mrl = next(e for e in receiver if e['type'] == MRL_TYPE and e['path'] == rbody)
    if not real_mrl(recv_mrl):  # a stub: the first texture set's variant names the materials
        recv_mrl = next(e for _n, es in receiver_sets for e in es if e['type'] == MRL_TYPE and variant_of(e['path'], rbody))
    recv_mrl = unpack(recv_mrl)
    mod_entry = next(e for e in archives[body_name] if e['type'] == MOD_TYPE and e['path'] == rbody)
    mrls = {(name, e['path']): unpack(e) for name, es in archives.items() for e in es
            if e['type'] == MRL_TYPE and variant_of(e['path'], rbody) is not None}
    mod, new_mrls, triangles, keep = graft(unpack(mod_entry), mrls, recv_mod, recv_mrl, y_min=cut, skin_mrl=mrls[(body_name, rbody)])
    head_model = next(e for e in head if e['type'] == MOD_TYPE and '\\model\\pl' in e['path'])
    head_mod = unpack(head_model)
    head_mrl = unpack(head_mrl_entry)
    grafted = {i for i in keep if i >= len(mod_material_hashes(unpack(mod_entry)))}
    mod, pushed = clear_collar(mod, neck_points(head_mod, head_mrl, mod, grafted), keep)

    def packed(e, data):
        return dict(e, data=zlib.compress(data, 9), size=(e['size'] & 0xe0000000) | len(data))
    result = {}
    for name, es in archives.items():
        out = []
        for e in es:
            if e is mod_entry:
                e = packed(e, mod)
            elif e['type'] == MRL_TYPE and (name, e['path']) in new_mrls:
                e = packed(e, new_mrls[(name, e['path'])])
            out.append(e)
        result[name] = out
    return result, triangles, pushed


def build(dx9, receiver_name, donor_name, cut=None):
    """{archive name: entries}: the receiver's body archive with the donor's body, and the receiver's texture sets
    with the donor's material variants; with `cut`, the receiver's neck skin from that height up is grafted in
    (graft_neck). Returns (archives, problems, note)."""
    receiver = read_arc(os.path.join(dx9, receiver_name + '.arc'))
    donor = read_arc(os.path.join(dx9, donor_name + '.arc'))
    if any(e['path'].lower().startswith(body_path(receiver).lower() + '_') for e in receiver if e['type'] == MOD_TYPE):
        raise ValueError('unexpected body model variants')
    receiver_sets, donor_sets = set_archives(dx9, receiver), set_archives(dx9, donor)
    body, sets = swap(receiver, donor, donor_sets, receiver_sets)
    archives = dict(sets, **{receiver_name: body})
    note = 'body %s from %s' % (body_path(receiver), body_path(donor))
    if sets:
        note += '; texture sets %s' % ', '.join(sorted(sets))
    if cut is not None:
        head = read_arc(os.path.join(dx9, receiver_name[:5] + 'Head' + receiver_name[5:] + '.arc'))
        archives, triangles, pushed = graft_neck(archives, receiver_name, receiver, cut, head, receiver_sets, head_material(dx9, head))
        note += '; neck: %d triangles from y %.1f, collar pushed out up to %.2f' % (triangles, cut, pushed)
    pool = receiver + donor + [e for _n, es in receiver_sets + donor_sets for e in es]
    problems = check(archives, receiver, pool)
    return archives, problems, note


def main(dx9, receiver_name, donor_name, out_dir, neck=False):
    archives, problems, note = build(dx9, receiver_name, donor_name, NECK_CUT.get(int(receiver_name[3:5]), 136.0) if neck else None)
    for p in problems:
        print('problem:', p)
    if problems:
        return 1
    os.makedirs(out_dir, exist_ok=True)
    for name, out in archives.items():
        path = os.path.join(out_dir, name + '.arc')
        write_arc(path, out)
        again = read_arc(path)
        assert [(e['path'], e['type']) for e in again] == [(e['path'], e['type']) for e in out] and all(unpack(e) is not None for e in again)
        print('%s: %d entries' % (path, len(out)))
    print(note)
    return 0


if __name__ == '__main__':
    args = [a for a in sys.argv[1:] if a != '--graft-neck']
    if len(args) != 4:
        sys.exit(__doc__)
    sys.exit(main(*args, neck='--graft-neck' in sys.argv))
