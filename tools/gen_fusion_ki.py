"""Overlay the audited fusion/ki sites without modifying the native codegen.

Numbers in REAL_KI are 1-based occurrences of lfs +6104 within that routine.
Other occurrences are the actual capacity, denominators, or native refill caps.
The layout checks make a changed codegen fail rather than silently omit a hook.
"""
import re
import sys
from pathlib import Path

REAL_KI = (
    # US, EU, number of maximum reads, reads of current ki masquerading as maximum
    ('820BAAB0', '820BAA40', 2, (1,)),
    ('820F8788', '820F8888', 2, (1,)),
    ('821024A8', '821025A8', 2, (2,)),      # HUD capacity (first) stays intact
    ('8210A8C0', '8210A9C0', 2, (1,)),      # AI ratio
    ('8210B8D8', '8210B9D8', 2, (1,)),
    ('82110838', '82110938', 3, (1,)),      # shared getter; clamps still use real maximum
    ('82116FA0', '821170A0', 1, (1,)),
    ('82119360', '82119460', 1, (1,)),
    ('821194E0', '821195E0', 1, (1,)),
    ('82119878', '82119978', 2, (1, 2)),
    ('82119EA0', '82119FA0', 4, (2, 3)),
    ('8211E090', '8211E198', 1, (1,)),
    ('8213C950', '8213CA58', 1, (1,)),
    ('8213D0D8', '8213D1E0', 1, (1,)),
    ('8213EA28', '8213EB28', 3, (1, 3)),
    ('82140BF8', '82140CF8', 4, (1, 2, 3, 4)),
)
PAIR = {
    'start': ('821153D0', '821154D0'),
    'potara': ('8211E520', '8211E658'),
    'timer': ('82118DE0', '82118EE0'),
    'passive': ('82119EA0', '82119FA0'),
    'return': ('82119258', '82119358'),
    'hud': ('821024A8', '821025A8'),
    'spent': ('82115518', '82115618'),
    'store1': ('82109638', '82109738'),
    'store2': ('8211DAF0', '8211DBF8'),
}
FN = re.compile(r'^DEFINE_REX_FUNC\((?:dbz3eu_)?sub_([0-9A-F]{8})\) \{.*?^\}', re.M | re.S)
CALL = 'dbz3::fusion::ki::'


def one(body, needle, new):
    if body.count(needle) != 1:
        raise ValueError(f'expected exactly one {needle!r}')
    return body.replace(needle, new)


def instrument(body, addr, hooks, reads, eu):
    def before(needle, code):
        nonlocal body
        body = one(body, needle, code + '\n' + needle)

    def after(needle, code):
        nonlocal body
        body = one(body, needle, needle + '\n' + code)

    active = CALL + 'Active(base, ctx.'
    if addr in reads:
        expected, selected = reads[addr]
        # Match the C++ load as well as the expected disassembly comment.
        read = re.compile(r'(// lfs f\d+,6104\((r\d+)\)\n(?:\s*ctx.fpscr.disableFlushMode\(\);\n)?\s*temp.u32 = REX_LOAD_U32\(ctx\.\2\.u32 \+ )6104(\);)')
        matches = list(read.finditer(body))
        if len(matches) != expected:
            raise ValueError(f'{len(matches)} loads of ki max; expected {expected}')
        for index in reversed(selected):
            m = matches[index - 1]
            body = body[:m.start()] + m[1] + f'({active}{m[2]}.u32) ? 6100u : 6104u)' + m[3] + body[m.end():]
    if addr == hooks['start']:
        after('\tREX_FUNC_PROLOGUE();', f'\t{CALL}Start(base, ctx.r3.u32, ctx.r4.u32, ctx.r5.u32);')
    if addr == hooks['potara']:
        before(f'\t// bl 0x{"82115548" if eu else "82115478"}',
               f'\t{CALL}PreparaPotara(base, ctx.r3.u32, ctx.r4.u32);')
    if addr == hooks['timer']:
        end = '82119054' if eu else '82118F54'
        # The entry and positive-clock test are original. For exhaustion take the original
        # store/expiry sequence, with its zero and hyper variables seeded as in the native path.
        before('\t// lwz r6,7412(r3)', f'''\tswitch ({CALL}Timer(base, ctx.r8.u32)) {{
\t  case 1: goto loc_{end};
\t  case 2:
\t    ctx.r4.s64 = int8_t(REX_LOAD_U8(ctx.r8.u32 + 8208));
\t    ctx.f0.f64 = ctx.f9.f64;
\t    goto fusion_ki_expired;
\t}}''')
        before('\t// stfs f0,6720(r8)', 'fusion_ki_expired:')
    if addr == hooks['passive']:
        # Preserve Hyper, effect 112 and the full-ki cooldown; only skip convergence.
        converge = '8211A1C4' if eu else '8211A0C4'
        end = '8211A310' if eu else '8211A210'
        after(f'loc_{converge}:', f'\tif ({active}r31.u32)) goto loc_{end};')
    if addr == hooks['return']:
        check = '82119398' if eu else '82119298'
        valid = '821193C0' if eu else '821192C0'
        after(f'loc_{check}:', f'\tif ({active}r30.u32)) goto loc_{valid};')
    if addr == hooks['hud']:
        before('\t// lwz r11,6728(r31)', '\t// The HUD uses a negative return form to omit the timer bar.')
        body = one(body, 'REX_LOAD_U32(ctx.r31.u32 + 6728);',
                   f'{active}r31.u32) ? 0xFFFFFFFFu : REX_LOAD_U32(ctx.r31.u32 + 6728);')
    if addr == hooks['spent']:
        # Hyper normally exempts technique costs, and +8202 can refill X+6100 on spend.
        # Keep the original exemptions when there is no managed fusion.
        hyper = '8211566C' if eu else '8211556C'
        refill = '821157D4' if eu else '821156D4'
        before('\t// lbz r11,8208(r3)', f'\tif ({active}r3.u32)) goto loc_{hyper};')
        before('\t// lbz r11,8202(r31)', f'\tif ({active}r31.u32)) goto loc_{refill};')
    if addr in {hooks['spent'], hooks['store1'], hooks['store2']}:
        store = '\tREX_STORE_U32(ctx.r31.u32 + 6100, temp.u32);'
        expect = 6 if addr == hooks['spent'] else 1
        if body.count(store) != expect:
            raise ValueError('unexpected ki store layout')
        body = body.replace(store, store + f'\n\t{CALL}Spent(base, ctx.r31.u32);')
    return body


def generate(source, out, eu):
    hooks = {k: v[eu] for k, v in PAIR.items()}
    reads = {v[eu]: v[2:] for v in REAL_KI}
    expected = set(reads) | set(hooks.values())
    found = set()
    changes = []
    for path in sorted(source.glob('*_recomp.*.cpp')):
        original = path.read_text(encoding='utf-8')

        def replace(m):
            addr = m[1]
            if addr not in expected:
                return m[0]
            if addr in found:
                raise ValueError(f'multiple implementations of {addr}')
            found.add(addr)
            try:
                return instrument(m[0], addr, hooks, reads, eu)
            except ValueError as e:
                raise ValueError(f'{path.name}: {addr}: {e}') from e

        text = FN.sub(replace, original)
        if text != original:
            changes.append((path.name, '#include "fusion_ki.h"\n' + text))
    if found != expected:
        raise ValueError(f'missing regional fusion sites: {sorted(expected - found)}')
    out.mkdir(parents=True, exist_ok=True)
    for name, text in changes:
        p = out / name
        if not p.exists() or p.read_text(encoding='utf-8') != text:
            p.write_text(text, encoding='utf-8')
    print(';'.join(name for name, _ in changes))


if __name__ == '__main__':
    generate(Path(sys.argv[1]), Path(sys.argv[2]), int(sys.argv[3]))
