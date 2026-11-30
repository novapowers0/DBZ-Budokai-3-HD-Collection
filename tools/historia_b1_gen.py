"""TRG2/TRG3 (relevo Sonnet): generador de cache por escena para el reproductor B1 (src/escena_b1_1910.inl).

Generaliza tools/historia_b1_1910.py (que solo hace la 1910 y su cadena titulo/combate): para cualquier SPX de la
historia B1 escribe escena_NNNN.toml + recursos con los modelos ORIGINALES de B1 (sin HD; el HD llega por
historia_b1_retarget.py). No toca nada fuera de --salida (carpeta nueva).
Uso: python -I -B tools/historia_b1_gen.py --iso <iso PAL> --escena 1952 --salida E:/DBZ3HD_trabajo/fabrica/TRG2/cache/escena_1952
Los indices de hijo del AMB (camaras, luces, subtitulos) salen de los datos, no de 55/56/57/58 de la 1910."""
import argparse
from collections import Counter
from functools import lru_cache
import hashlib
import json
from pathlib import Path
import sys

TOOLS = Path(__file__).resolve().parent
ROOT = TOOLS.parent
sys.path.insert(0, str(TOOLS))
import historia_b1_1910 as G
import historia_b1_escenas as base

OPUS = Path('E:/DBZ3HD_trabajo/estudio_b1/opus')


def limpio(e):
    """Evento sin diccionarios ni listas de diccionarios (TOML no los admite en linea con claves JSON)."""
    r = {k: v for k, v in e.items() if not isinstance(v, dict) and not (isinstance(v, list) and any(isinstance(x, dict) for x in v))}
    if r['tipo'] == 'fin_escena' and 'selector' in r:  # el reproductor lee `fundido` (formato Opus); TR1 lo renombro a selector
        r['fundido'] = r['selector']
    return r


def entrelazar(ver_ev, eventos):
    """Los cambios de modelo van en su instante (el lector usa el modelo vigente al leer cada animacion)."""
    out, k = [], 0
    for e in eventos:
        while k < len(ver_ev) and ver_ev[k][0] <= e['t']:
            t, sl, v = ver_ev[k]
            out.append(dict(t=t, tipo='modelo_actor', actor=sl, ver=v)); k += 1
        out.append(limpio(e))
    out += [dict(t=t, tipo='modelo_actor', actor=sl, ver=v) for t, sl, v in ver_ev[k:]]
    return out


def generate(iso_path, spx, out, hd_afs=None):
    for b in (OPUS, ROOT / 'mod center hd', ROOT / 'awo_tools', ROOT / 'tools/b3hd_conv'):
        sys.path.insert(0, str(b))
    import historia_b1_tr1 as T
    from iso import Iso  # noqa: F401 (lo usa spx_a_escena)
    import spx_a_escena as tx  # noqa: F401
    import amt_ps2
    import retarget as rt

    # Traductor TR1: el mismo que mide TRG2 (cobertura 100 %); emite ademas velo, opacidad/sombra, selector de nodo...
    tx, en_afs, jp_afs, elf, _evidence, _ids = T.source(iso_path, OPUS, Path('E:/DBZ3HD_trabajo/ghidra/salida/b1.c'))
    en = lru_cache(maxsize=30)(en_afs.read)
    packages = lru_cache(None)(lambda n: base.children(en(n)))
    voice = lru_cache(None)(lambda n: base.adx_info(jp_afs.read(n, 16)))
    script = en(spx)
    if script[:4] != b'#SPX':
        raise ValueError('La ISO no contiene ese SPX')
    scene = T.generator(tx, packages, voice, elf)(script)
    scene.correr(10000)
    if getattr(scene.m, 'terminada', None) is None:
        raise ValueError('El traductor no alcanzo el fin de la escena')
    audio = {e['adx_jp']: dict(e['audio'], seconds=round(e['audio']['samples'] / e['audio']['sample_rate'], 3))
             for e in scene.ev if e['tipo'] == 'voz'}
    loaded = list(dict.fromkeys(scene.loaded))
    amb_n = loaded[0]

    # Hijos de TODOS los AMB cargados (hay escenas con 2-3). Clave (tipo, ranura, sub); el tipo 0 es un #AMO como el 1.
    children, colisiones = {}, 0
    for amb in loaded:
        for h in packages(amb):
            k = (1 if h['tipo'] == 0 else h['tipo'], h['ranura'], h['sub'])
            colisiones += k in children and k[0] in (1, 2, 3, 4)
            children[k] = (amb, h)

    def child(ty, slot, sub=0):
        amb, h = children[ty, slot, sub]
        return en(amb)[h['off']:h['off'] + h['tam']]

    def at(amb, hijo):
        h = packages(amb)[hijo]
        return en(amb)[h['off']:h['off'] + h['tam']]

    def first(tipo, **kw):
        return next((e for e in scene.ev if e['tipo'] == tipo and all(e.get(k) == v for k, v in kw.items())), None)

    cam0 = first('camara')
    amc_amb, amc_i = cam0['amb'], cam0['hijo']
    luz = {c: first('luz', canal=c) for c in (0, 1)}
    luz[0] = luz[0] or luz[1]
    luz[1] = luz[1] or luz[0]
    if luz[0] is None:  # sin luces en el guion: los dos #AML del AMB de la camara
        aml = [h['hijo'] for h in packages(amc_amb) if h['magic'] == '#AML']
        luz = {0: dict(amb=amc_amb, hijo=aml[0]), 1: dict(amb=amc_amb, hijo=aml[-1])}
    sub0 = first('texto_imagen', sprite=0)
    external = {f: {e['actor']: e['entrada'] for e in scene.ev if e['tipo'] == 'carga_' + f and e['entrada'] is not None}
                for f in ('modelo', 'textura')}
    slots = sorted({s for ty, s, _ in children if ty == 1} | set(external['modelo']))
    amc = at(amc_amb, amc_i)
    shots = [dict(t=e['t'], **G.tracks(amc, e['clip'])) for e in scene.ev if e['tipo'] == 'camara' and e['canal'] == 0]
    voices = [dict(t=e['t'], channel=e['canal'], entry=e['adx_jp'], **audio[e['adx_jp']]) for e in scene.ev if e['tipo'] == 'voz']
    for i, v in enumerate(voices):
        end = voices[i + 1]['t'] if i + 1 < len(voices) else scene.m.reloj
        v['gap_seconds'] = round((end - v['t']) / G.RATE - v['seconds'], 4)

    out.mkdir(parents=True)
    h = hashlib.sha256()
    with iso_path.open('rb') as f:
        for blk in iter(lambda: f.read(8 << 20), b''):
            h.update(blk)
    sub_n = len(amt_ps2.entries(at(sub0['amb'], sub0['hijo']), keep_empty=True)) if sub0 else 0
    summary = dict(schema=1, spx=spx, amb=amb_n, iso_sha256=h.hexdigest(), iso_size=iso_path.stat().st_size,
                   units_per_second=G.RATE, duration_units=round(scene.m.reloj, 1), runtime_verified=False,
                   amc_amb=amc_amb, amc_hijo=amc_i, luz_amb=[luz[0]['amb'], luz[1]['amb']], luz_hijos=[luz[0]['hijo'], luz[1]['hijo']],
                   sub_amb=sub0['amb'] if sub0 else amb_n, sub_hijo=sub0['hijo'] if sub0 else 0, sub_count=sub_n,
                   paquetes=loaded, colisiones_hijos=colisiones)
    # Modelo+textura de cada ranura segun el momento: carga_modelo/carga_textura (entrada de DATA_EN) o hijo del AMB.
    cur, versiones, ver_ev, actors, clips = {}, {}, [], [], []
    for slot in sorted({s for ty, s, _ in children if ty == 1} | set(external['modelo'])):
        cur[slot] = [('c',) if (1, slot, 0) in children else None, ('c',) if (2, slot, 0) in children else None]
    def poner(slot, t):
        m, x = cur[slot]
        if m is None:
            return
        pares = versiones.setdefault(slot, [])
        if (m, x) not in pares:
            pares.append((m, x))
        v = pares.index((m, x))
        if not ver_ev or ver_ev[-1][1:] != (slot, v):
            ver_ev.append((t, slot, v))
    for slot in cur:
        poner(slot, 0.0)
    for e in scene.ev:
        if e['tipo'] in ('carga_modelo', 'carga_textura') and e['entrada'] is not None:
            slot = e['actor']
            cur.setdefault(slot, [None, None])[0 if e['tipo'] == 'carga_modelo' else 1] = ('e', e['entrada'])
            poner(slot, e['t'])
    for slot, pares in versiones.items():
        for v, (m, x) in enumerate(pares):
            model = en(m[1]) if m[0] == 'e' else child(1, slot)
            tex = (en(x[1]) if x[0] == 'e' else child(2, slot)) if x else b''
            name = f'actor_{slot:02}_v{v}'
            (out / (name + '.amo')).write_bytes(model)
            if tex:
                (out / (name + '.amt')).write_bytes(tex)
            bones = rt.esqueleto(model)
            actors.append(dict(slot=slot, ver=v, body=bones[0][0] if bones else '', model=name + '.amo',
                               texture=(name + '.amt') if tex else None))
        for ty, index, sub in sorted(children):
            if index != slot or ty not in (3, 4):
                continue
            ext = 'amm' if ty == 3 else 'amp'
            fn = f'actor_{slot:02}_{sub}.{ext}'
            (out / fn).write_bytes(child(ty, slot, sub))
            clips.append(dict(actor=slot, bank=sub, kind=ext, file=fn, frames=None))
    subtitles = []
    texs = amt_ps2.entries(at(sub0['amb'], sub0['hijo']), keep_empty=True) if sub0 else []
    for e in scene.ev:
        if e['tipo'] == 'texto_imagen' and e['sprite'] == 0:
            if not 0 <= e['imagen'] < len(texs) or texs[e['imagen']] is None:
                raise ValueError(f"Subtitulo fuera de la hoja: {e['imagen']}/{len(texs)}")
            subtitles.append(dict(t=e['t'], image=e['imagen'], draw_argument=e['celda']))
    (out / 'camaras.amc').write_bytes(amc)
    toml = G.toml_records(summary, dict(actores=actors, clips=clips, camaras=shots, voces=voices, subtitulos=subtitles,
                                        eventos=entrelazar(ver_ev, scene.ev)))
    (out / f'escena_{spx}.toml').write_text(toml, encoding='utf-8')
    print(f'{spx}: {len(actors)} actores, {len(shots)} camaras, {len(voices)} voces, {len(subtitles)} subtitulos, '
          f'{len(scene.ev)} eventos; sin traducir {sum(scene.sin.values())}')


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--iso', type=Path, required=True)
    ap.add_argument('--escena', type=int, required=True)
    ap.add_argument('--salida', type=Path, required=True)
    a = ap.parse_args()
    generate(a.iso, a.escena, a.salida)


if __name__ == '__main__':
    main()
