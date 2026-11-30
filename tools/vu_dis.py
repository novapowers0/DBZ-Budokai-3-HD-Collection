"""Desensamblador minimo de microcodigo VU (PS2), upper + lower de 64 bits.

Sale de la tabla publica del set de instrucciones VU (VU User's Manual).
Uso:  python tools/vu_dis.py micro.bin [--base 0x0] [--n N]
      python tools/vu_dis.py --test
Cada par: palabra baja (addr+0) = lower, alta (addr+4) = upper.
Si upper tiene el bit I, el lower es la constante float que va a I.
"""
import struct
import sys

XYZW = 'xyzw'


def _dest(c):
    d = (c >> 21) & 0xF
    return ''.join(XYZW[i] for i in range(4) if d & (8 >> i))


def _vf(n): return 'vf%02d' % n
def _vi(n): return 'vi%02d' % n


def _s(v, bits):
    return v - (1 << bits) if v & (1 << (bits - 1)) else v


# ---------- upper ----------
_UP_BC = {0x00: 'ADD', 0x04: 'SUB', 0x08: 'MADD', 0x0C: 'MSUB',
          0x10: 'MAX', 0x14: 'MINI', 0x18: 'MUL'}
_UP_QI = {0x1C: 'MULq', 0x1D: 'MAXi', 0x1E: 'MULi', 0x1F: 'MINIi',
          0x20: 'ADDq', 0x21: 'MADDq', 0x22: 'ADDi', 0x23: 'MADDi',
          0x24: 'SUBq', 0x25: 'MSUBq', 0x26: 'SUBi', 0x27: 'MSUBi'}
_UP_3 = {0x28: 'ADD', 0x29: 'MADD', 0x2A: 'MUL', 0x2B: 'MAX',
         0x2C: 'SUB', 0x2D: 'MSUB', 0x2E: 'OPMSUB', 0x2F: 'MINI'}
# especiales 0x3C-0x3F: indice = (bits10..6, bits1..0)
_UP_X = {}
for _bc in range(4):
    for _k, _n in ((0, 'ADDA'), (1, 'SUBA'), (2, 'MADDA'), (3, 'MSUBA'), (6, 'MULA')):
        _UP_X[(_k, _bc)] = (_n + XYZW[_bc], 'abc')
    _UP_X[(4, _bc)] = ('ITOF%d' % (0, 4, 12, 15)[_bc], 'ts')
    _UP_X[(5, _bc)] = ('FTOI%d' % (0, 4, 12, 15)[_bc], 'ts')
_UP_X.update({(7, 0): ('MULAq', 'aq'), (7, 1): ('ABS', 'ts'), (7, 2): ('MULAi', 'aq'), (7, 3): ('CLIPw', 'clip'),
              (8, 0): ('ADDAq', 'aq'), (8, 1): ('MADDAq', 'aq'), (8, 2): ('ADDAi', 'aq'), (8, 3): ('MADDAi', 'aq'),
              (9, 0): ('SUBAq', 'aq'), (9, 1): ('MSUBAq', 'aq'), (9, 2): ('SUBAi', 'aq'), (9, 3): ('MSUBAi', 'aq'),
              (10, 0): ('ADDA', 'a3'), (10, 1): ('MADDA', 'a3'), (10, 2): ('MULA', 'a3'),
              (11, 0): ('SUBA', 'a3'), (11, 1): ('MSUBA', 'a3'), (11, 2): ('OPMULA', 'a3'), (11, 3): ('NOP', '')})


def upper(c):
    """Devuelve (texto, flags) de la palabra upper."""
    fl = ''.join(f for b, f in ((31, 'I'), (30, 'E'), (29, 'M'), (28, 'D'), (27, 'T')) if c >> b & 1)
    op, d = c & 0x3F, _dest(c)
    ft, fs, fd = (c >> 16) & 31, (c >> 11) & 31, (c >> 6) & 31
    bc = c & 3
    if op < 0x1C:
        n = _UP_BC[op & 0x3C] + XYZW[bc]
        t = '%s.%s %s, %s, %s%s' % (n, d, _vf(fd), _vf(fs), _vf(ft), XYZW[bc])
    elif op in _UP_QI:
        n = _UP_QI[op]
        t = '%s.%s %s, %s, %s' % (n, d, _vf(fd), _vf(fs), n[-1].upper())
    elif op in _UP_3:
        t = '%s.%s %s, %s, %s' % (_UP_3[op], d, _vf(fd), _vf(fs), _vf(ft))
    elif op >= 0x3C:
        e = _UP_X.get((fd, bc))
        if e is None:
            t = 'UP?%08x' % c
        else:
            n, f = e
            if f == 'abc':
                t = '%s.%s ACC, %s, %s%s' % (n, d, _vf(fs), _vf(ft), XYZW[bc])
            elif f == 'ts':
                t = '%s.%s %s, %s' % (n, d, _vf(ft), _vf(fs))
            elif f == 'aq':
                t = '%s.%s ACC, %s, %s' % (n, d, _vf(fs), n[-1].upper())
            elif f == 'a3':
                t = '%s.%s ACC, %s, %s' % (n, d, _vf(fs), _vf(ft))
            elif f == 'clip':
                t = 'CLIPw.xyz %s, %sw' % (_vf(fs), _vf(ft))
            else:
                t = n
    else:
        t = 'UP?%08x' % c
    return t, fl


# ---------- lower ----------
_LO = {0x00: 'LQ', 0x01: 'SQ', 0x04: 'ILW', 0x05: 'ISW', 0x08: 'IADDIU', 0x09: 'ISUBIU',
       0x10: 'FCEQ', 0x11: 'FCSET', 0x12: 'FCAND', 0x13: 'FCOR', 0x14: 'FSEQ', 0x15: 'FSSET',
       0x16: 'FSAND', 0x17: 'FSOR', 0x18: 'FMEQ', 0x1A: 'FMAND', 0x1B: 'FMOR', 0x1C: 'FCGET',
       0x20: 'B', 0x21: 'BAL', 0x24: 'JR', 0x25: 'JALR', 0x28: 'IBEQ', 0x29: 'IBNE',
       0x2C: 'IBLTZ', 0x2D: 'IBGTZ', 0x2E: 'IBLEZ', 0x2F: 'IBGEZ'}
_LO_S = {0x30: 'IADD', 0x31: 'ISUB', 0x32: 'IADDI', 0x34: 'IAND', 0x35: 'IOR'}
_LO_X = {(12, 0): 'MOVE', (12, 1): 'MR32', (13, 0): 'LQI', (13, 1): 'SQI', (13, 2): 'LQD', (13, 3): 'SQD',
         (14, 0): 'DIV', (14, 1): 'SQRT', (14, 2): 'RSQRT', (14, 3): 'WAITQ',
         (15, 0): 'MTIR', (15, 1): 'MFIR', (15, 2): 'ILWR', (15, 3): 'ISWR',
         (16, 0): 'RNEXT', (16, 1): 'RGET', (16, 2): 'RINIT', (16, 3): 'RXOR',
         (25, 0): 'MFP', (26, 0): 'XTOP', (26, 1): 'XITOP', (27, 0): 'XGKICK',
         (28, 0): 'ESADD', (28, 1): 'ERSADD', (28, 2): 'ELENG', (28, 3): 'ERLENG',
         (29, 0): 'EATANxy', (29, 1): 'EATANxz', (29, 2): 'ESUM', (29, 3): 'ERCPR',
         (30, 0): 'ESQRT', (30, 1): 'ERSQRT', (30, 3): 'WAITP',
         (31, 0): 'ESIN', (31, 1): 'EATAN', (31, 2): 'EEXP'}


def lower(c, pc=0):
    d = _dest(c)
    it, is_, id_ = (c >> 16) & 31, (c >> 11) & 31, (c >> 6) & 31
    fsf, ftf = (c >> 21) & 3, (c >> 23) & 3
    if c >> 25 == 0x40:
        op = c & 0x3F
        if op in _LO_S:
            n = _LO_S[op]
            if n == 'IADDI':
                return 'IADDI %s, %s, %d' % (_vi(it), _vi(is_), _s(id_, 5))
            return '%s %s, %s, %s' % (n, _vi(id_), _vi(is_), _vi(it))
        if op < 0x3C:
            return 'LO?%08x' % c
        n = _LO_X.get((id_, c & 3))
        if n is None:
            return 'LO?%08x' % c
        if n in ('MOVE', 'MR32', 'ESUM', 'ELENG', 'ERLENG', 'ESADD', 'ERSADD', 'EATANxy', 'EATANxz') or n == 'MFP':
            if n in ('MOVE', 'MR32'):
                return 'NOP' if (c & 0x01FFFFFF) == 0x33C and d == '' else '%s.%s %s, %s' % (n, d, _vf(it), _vf(is_))
            if n == 'MFP':
                return 'MFP.%s %s, P' % (d, _vf(it))
            return '%s P, %s' % (n, _vf(is_))
        if n in ('LQI', 'LQD'):
            return '%s.%s %s, (%s%s)' % (n, d, _vf(it), _vi(is_), '++' if n == 'LQI' else '--')
        if n in ('SQI', 'SQD'):
            return '%s.%s %s, (%s%s)' % (n, d, _vf(is_), _vi(it), '++' if n == 'SQI' else '--')
        if n in ('DIV', 'RSQRT'):
            return '%s Q, %s%s, %s%s' % (n, _vf(is_), XYZW[fsf], _vf(it), XYZW[ftf])
        if n == 'SQRT':
            return 'SQRT Q, %s%s' % (_vf(it), XYZW[ftf])
        if n in ('ESQRT', 'ERSQRT', 'ESIN', 'EATAN', 'EEXP', 'ERCPR'):
            return '%s P, %s%s' % (n, _vf(is_), XYZW[fsf])
        if n == 'MTIR':
            return 'MTIR %s, %s%s' % (_vi(it), _vf(is_), XYZW[fsf])
        if n == 'MFIR':
            return 'MFIR.%s %s, %s' % (d, _vf(it), _vi(is_))
        if n in ('ILWR', 'ISWR'):
            return '%s.%s %s, (%s)' % (n, d, _vi(it), _vi(is_))
        if n in ('RNEXT', 'RGET'):
            return '%s.%s %s, R' % (n, d, _vf(it))
        if n in ('RINIT', 'RXOR'):
            return '%s R, %s%s' % (n, _vf(is_), XYZW[fsf])
        if n in ('XTOP', 'XITOP'):
            return '%s %s' % (n, _vi(it))
        if n == 'XGKICK':
            return 'XGKICK %s' % _vi(is_)
        return n
    op = c >> 25
    n = _LO.get(op)
    if n is None:
        return 'LO?%08x' % c
    i11 = _s(c & 0x7FF, 11)
    if n in ('LQ', 'ILW'):
        return '%s.%s %s, %d(%s)' % (n, d, (_vf if n == 'LQ' else _vi)(it), i11, _vi(is_))
    if n == 'SQ':
        return 'SQ.%s %s, %d(%s)' % (d, _vf(is_), i11, _vi(it))
    if n == 'ISW':
        return 'ISW.%s %s, %d(%s)' % (d, _vi(it), i11, _vi(is_))
    if n in ('IADDIU', 'ISUBIU'):
        return '%s %s, %s, 0x%x' % (n, _vi(it), _vi(is_), ((c >> 10) & 0x7800) | (c & 0x7FF))
    if n in ('FCEQ', 'FCSET', 'FCAND', 'FCOR'):
        return '%s %s0x%06x' % (n, '' if n == 'FCSET' else 'vi01, ', c & 0xFFFFFF)
    if n in ('FSEQ', 'FSAND', 'FSOR', 'FSSET'):
        i12 = ((c >> 10) & 0x800) | (c & 0x7FF)
        return ('FSSET 0x%x' % i12) if n == 'FSSET' else '%s %s, 0x%x' % (n, _vi(it), i12)
    if n in ('FMEQ', 'FMAND', 'FMOR'):
        return '%s %s, %s' % (n, _vi(it), _vi(is_))
    if n == 'FCGET':
        return 'FCGET %s' % _vi(it)
    tgt = pc + 8 + i11 * 8
    if n == 'B':
        return 'B 0x%04x' % tgt
    if n == 'BAL':
        return 'BAL %s, 0x%04x' % (_vi(it), tgt)
    if n == 'JR':
        return 'JR %s' % _vi(is_)
    if n == 'JALR':
        return 'JALR %s, %s' % (_vi(it), _vi(is_))
    if n in ('IBEQ', 'IBNE'):
        return '%s %s, %s, 0x%04x' % (n, _vi(it), _vi(is_), tgt)
    return '%s %s, 0x%04x' % (n, _vi(is_), tgt)


def dis(data, base=0):
    """Lista de lineas 'addr: upper | lower' para un bloque de microcodigo."""
    out = []
    for k in range(0, len(data) - 7, 8):
        lo, up = struct.unpack_from('<II', data, k)
        pc = base + k
        u, fl = upper(up)
        if up & 0x80000000:
            l = 'LOI %g (0x%08x)' % (struct.unpack('<f', struct.pack('<I', lo))[0], lo)
        else:
            l = lower(lo, pc)
        out.append('%04x: %-44s | %s%s' % (pc, u, l, (' [%s]' % fl) if fl else ''))
    return out


def _test():
    assert upper(0x000002FF)[0] == 'NOP'
    assert lower(0x8000033C) == 'NOP'
    assert upper(0x000001FF | (0xE << 21))[0].startswith('CLIPw')
    # MULAx.xyzw ACC, vf01, vf02x  -> 0x01E00000|ft2<<16|fs1<<11|(6<<6)|0x3C
    assert upper(0x01E2083C)[0] == 'ADDAx.xyzw ACC, vf01, vf02x'
    assert upper(0x01E209BC)[0] == 'MULAx.xyzw ACC, vf01, vf02x'
    # MADDw.xyz vf03, vf04, vf05w
    assert upper((0xE << 21) | (5 << 16) | (4 << 11) | (3 << 6) | 0x0B)[0] == 'MADDw.xyz vf03, vf04, vf05w'
    assert upper((0xF << 21) | (1 << 16) | (2 << 11) | (3 << 6) | 0x2A)[0] == 'MUL.xyzw vf03, vf02, vf01'
    assert upper(0x8000_02FF)[1] == 'I' and upper(0x4000_02FF)[1] == 'E'
    # LQ.xyzw vf01, 3(vi02)
    assert lower((0x00 << 25) | (0xF << 21) | (1 << 16) | (2 << 11) | 3) == 'LQ.xyzw vf01, 3(vi02)'
    assert lower((0x01 << 25) | (0xF << 21) | (2 << 16) | (1 << 11) | 0x7FF) == 'SQ.xyzw vf01, -1(vi02)'
    assert lower((0x08 << 25) | (1 << 16) | (0 << 11) | 0x10) == 'IADDIU vi01, vi00, 0x10'
    assert lower((0x20 << 25) | 0x7FE, pc=0x10) == 'B 0x0008'
    assert lower((0x40 << 25) | (0x1B << 6) | 0x3C | (5 << 11)) == 'XGKICK vi05'
    assert lower((0x40 << 25) | (0xE << 6) | 0x3C | (1 << 11) | (2 << 16) | (3 << 21) | (1 << 23)) == 'DIV Q, vf01w, vf02y'
    assert lower((0x40 << 25) | (0x1E << 6) | 0x3F) == 'WAITP'
    assert lower((0x40 << 25) | (0x0E << 6) | 0x3F) == 'WAITQ'
    assert lower((0x40 << 25) | (0x1F << 6) | 0x3D | (4 << 11)) == 'EATAN P, vf04x'
    assert lower((0x40 << 25) | (3 << 6) | (2 << 11) | (1 << 16) | 0x30) == 'IADD vi03, vi02, vi01'
    assert dis(struct.pack('<II', 0x3F800000, 0x8000001E | (8 << 21) | (1 << 11) | (2 << 6)))[0].endswith('LOI 1 (0x3f800000) [I]')
    print('vu_dis: autocomprobacion OK')


if __name__ == '__main__':
    a = sys.argv[1:]
    if not a or a[0] == '--test':
        _test()
        sys.exit(0)
    base = int(a[a.index('--base') + 1], 0) if '--base' in a else 0
    data = open(a[0], 'rb').read()
    if '--n' in a:
        data = data[:int(a[a.index('--n') + 1], 0) * 8]
    print('\n'.join(dis(data, base)))
