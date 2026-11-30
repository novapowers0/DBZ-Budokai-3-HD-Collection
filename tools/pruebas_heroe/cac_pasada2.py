"""Banco y arnés de la segunda pasada. Las imágenes auxiliares no son capturas del juego."""
import argparse
from collections import Counter
import csv
from datetime import datetime
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile

import cac_juez
from cac_inventario_pelo import ROOT, inspeccionar, modelos_amb, vh
from cac_pelo_sonda import ajuste
import numpy as np
from PIL import Image, ImageDraw


PRIORIDAD = (
    (266, 267, 268, 236, 237, 239, 240, 226, 229, 227, 299, 301, 298, 383, 384, 385, 386, 390, 391, 392, 393, 394, 395),
    (416, 417, 418, 419, 420, 421, 423, 424, 425, 426, 427, 428, 429, 438, 439, 440, 441,
     214, 215, 217, 218, 219, 220, 119, 120, 121, 122, 99, 100, 360, 345, 346),
    (75, 76, 80, 81, 82, 410, 411, 405, 406, 445, 446, 447, 328, 400, 401, 339, 325, 334, 110, 307, 516, 534),
)


def guardar(path, data):
    t = path.with_suffix(path.suffix + '.tmp')
    t.write_text(json.dumps(data, ensure_ascii=False, indent=2) + '\n', encoding='utf-8')
    t.replace(path)


def banco(out, fids, blender, revision=''):
    inventario = json.loads((out / 'inventario_ampliado.json').read_text(encoding='utf-8'))['modelos']
    prev = json.loads((out / 'sonda_todos.json').read_text(encoding='utf-8'))
    elegidos = fids or list(dict.fromkeys([f for grupo in PRIORIDAD for f in grupo] + list(map(int, prev)) +
                           [r['fid'] for r in inventario if r.get('triangulos')]))
    suf = '_' + revision if revision else ''
    aux = out / ('aux_pasada2' + suf)
    aux.mkdir(exist_ok=True)
    registro = out / ('sonda_pasada2' + suf + '.json')
    res = json.loads(registro.read_text(encoding='utf-8')) if registro.exists() else {}
    with tempfile.TemporaryDirectory(prefix='cac_pasada2_') as tmp:
        afs = vh.rb.Afs(str(ROOT / 'us/data_cmn.afs'), tmp)
        base = afs.entry(264)
        m = vh.mr.Model(base)
        _, ctr, esc = cac_juez._vistas(m, 150, angulos=())
        ctr[1] += 37 / esc
        for fid in elegidos:
            f = {'cuerpo': 0, 'traje': 0, 'capa1': f'{fid}:pelo'}
            if fid in (516, 534):
                obs = inspeccionar(afs.entry(fid), fid)
                data, info = base, [f"AWG0 leído: {obs['triangulos_awg0']} triángulos; selección de pelo: {obs.get('triangulos_capa', 'indeterminada')}"]
            else:
                data, info = vh.injertar_capas_b3(base, vh.capas_de(f), afs, f)
            row = {'montaje': info}
            if data != base:
                try:
                    imgs, _, _ = cac_juez._vistas(vh.mr.Model(data), 150, ctr, esc * 2.05, angulos=(45, 180))
                    im = Image.new('RGB', (300, 168), (90, 110, 140))
                    for n, img in enumerate(imgs):
                        fg = Image.fromarray(img)
                        im.paste(fg, (n * 150, 18), fg)
                    ImageDraw.Draw(im).text((4, 1), f'FID {fid} / render auxiliar (sin juego)', fill='white')
                    p = aux / f'{fid}.png'
                    im.save(p)
                    row['render_auxiliar'] = p.relative_to(out).as_posix()
                    if blender and fid in (110, 218, 334, 383, 447):
                        row['blender'] = ajuste(blender, m, fid, afs, tmp)
                except Exception as exc:
                    row['incidencia'] = f'{type(exc).__name__}: {exc}'
            res[str(fid)] = row
            guardar(registro, res)
            print(fid, row, flush=True)
    print(Counter('montado' if isinstance(r['montaje'][0], dict) else 'rechazado por la sonda' for r in res.values()))


def correr(out, etiqueta, args, env):
    log = out / f'pasada2_{etiqueta}.log'
    with log.open('xb') as f:
        rc = subprocess.run([sys.executable, '-X', 'utf8', '-B', 'tools/pruebas.py', 'correr', 'rb_a', *args],
                            cwd=ROOT, stdout=f, stderr=subprocess.STDOUT, env=env).returncode
    texto = log.read_text(encoding='utf-8', errors='replace')
    m = re.search(r'evidencia y resultados: ([^\r\n]+)', texto)
    if rc or m is None or 'RESTAURADO y verificado' not in texto:
        raise RuntimeError(f'prueba no aprobada/restaurada: {log} (código {rc})')
    return Path(m[1].strip())


def reparar(out, fids, blender, revision=''):
    from injertar_pelo import injertar_nativo

    suf = '_' + revision if revision else ''
    aux = out / ('aux_pasada2' + suf)
    aux.mkdir(exist_ok=True)
    p = out / ('reparaciones_pasada2' + suf + '.json')
    res = json.loads(p.read_text(encoding='utf-8')) if p.exists() else {}
    with tempfile.TemporaryDirectory(prefix='cac_pasada2_reparar_') as tmp:
        afs = vh.rb.Afs(str(ROOT / 'us/data_cmn.afs'), tmp)
        base = afs.entry(264)
        host = vh.mr.Model(base)
        pos, _ = host.posed()
        z = vh.zonas_ficha(host, pos, pelo_color=True)
        cara = host.tris[np.array([x == 'cara' for x in z]) & ~vh._pelo_recortable(host)]
        centro = pos[np.unique(cara)].mean(0)
        _, ctr, esc = cac_juez._vistas(host, 220, angulos=())
        ctr[1] += 60 / esc
        masque = vh._tris_propios_por_parte(host, {'pelo'})
        from injertar_pelo import triangulos_por_draw
        td = triangulos_por_draw(host)
        for fid in fids:
            try:
                dm, grupos = vh._grupos_accesorio(host, fid, afs, parte='pelo')
                doc = dict(cara=[pos.tolist(), cara.tolist()], centro=centro.tolist(), podar=fid in (110, 447),
                           reparar=[{k: np.asarray(g['ex'][k]).tolist() for k in ('P', 'UV', 'tris')} for g in grupos])
                malla = Path(tmp) / 'blender_malla_temporal.json'
                malla.write_text(json.dumps(doc), encoding='utf-8')
                r = subprocess.run([blender, '-b', '-t', '1', '--factory-startup', '--python-exit-code', '1',
                                    '--python', str(Path(__file__).with_name('blender_ajuste_pelo.py')), '--', str(malla)],
                                   capture_output=True, text=True, errors='replace', timeout=105)
                if r.returncode:
                    raise ValueError((r.stdout + r.stderr).strip()[-1800:])
                cambio = json.loads(next(l.removeprefix('CAJ_AJUSTE:') for l in r.stdout.splitlines() if l.startswith('CAJ_AJUSTE:')))
                data, motivos = base, []
                for g, ex in zip(grupos, cambio['grupos'], strict=True):
                    ex.update(huesos=[int(host.bone('HEAD'))] * len(ex['P']), UV=np.asarray(ex['UV']))
                    data, motivo = injertar_nativo(data, ex, dm.data, g['ddraw'], recorte=g['recorte'],
                                                   rampa_nueva=True, tinte=vh._tinte_capa(None, fid, 'pelo'))
                    motivos.append(motivo)
                if not motivos or any('ventanas_total' not in q for q in motivos):
                    raise ValueError(motivos)
                cap = vh._craneo_capa(host, afs, cambio['grupos'])
                if cap is not None:
                    mi, ex = cap
                    data, motivo = injertar_nativo(data, ex, b'', 0, material_host=mi)
                    if 'ventanas_total' not in motivo:
                        raise ValueError(motivo)
                    motivos.append(motivo)
                data, recorte = vh._recortar_base_capas(data, host, masque, {'pelo'}, td)
                pimg = aux / f'reparado_{fid}.png'
                imgs, _, _ = cac_juez._vistas(vh.mr.Model(data), 220, ctr, esc * 2.2, angulos=(45, 180))
                im = Image.new('RGB', (440, 242), (90, 110, 140))
                for n, img in enumerate(imgs):
                    fg = Image.fromarray(img)
                    im.paste(fg, (n * 220, 22), fg)
                ImageDraw.Draw(im).text((6, 4), f'{fid} | Blender: cierre / ajuste al cráneo / anclaje a HEAD', fill='white')
                im.save(pimg)
                res[str(fid)] = dict(mediciones=cambio['mediciones'], injertos=motivos, recorte=recorte,
                                     render_auxiliar=pimg.relative_to(out).as_posix())
            except (OSError, ValueError, RuntimeError, StopIteration, subprocess.TimeoutExpired) as exc:
                res[str(fid)] = dict(incidencia=str(exc))
            guardar(p, res)
            print(fid, res[str(fid)], flush=True)


def juego(out, fids, solo_creador=False, revision=''):
    env = dict(os.environ, DBZ3_AISLAMIENTO_MODS='1', DBZ3_PRUEBAS_REINTENTO='0',
               DBZ3_AGENTE='I1572_CACPELOS2')
    cabeza = revision.startswith('cabeza')
    path = out / (f'juego_{revision}.json' if cabeza else 'juego_pasada2.json')
    res = json.loads(path.read_text(encoding='utf-8')) if path.exists() else {}
    anterior_juego = out / 'juego_cabeza.json'
    if cabeza and solo_creador and anterior_juego.is_file():
        res = {**json.loads(anterior_juego.read_text(encoding='utf-8')), **res}
    sufijo = '_' + revision if revision else ''
    for fid in fids:
        etiqueta = f'creador_{fid}' + ('_reencuadre' if solo_creador else '') + sufijo
        t = out / f'pasada2_{etiqueta}.toml'
        anterior = res.get(str(fid), {})
        row = {'fid': fid, **({'combate': anterior['combate']} if solo_creador and 'combate' in anterior else {})}
        try:
            with t.open('x', encoding='utf-8') as f:
                print(f'''descripcion = "CaC: pelo nativo FID {fid}"
turbo = false
apartar = ["user_data/dbz3/cac.toml*", "user_data/dbz3/hub_heroe.toml*", "user_data/dbz3/rpg.toml*"]
env = ["DBZ3_TEST_MODO=heroe,0", "DBZ3_HUB_MODE=5", "DBZ3_TEST_HEROE_ABRIR=2", "DBZ3_TEST_PREPARAR_CAMPOS=0", "DBZ3_TEST_PREPARAR_ROSTER=0", "DBZ3_TEST_CAPAS={fid}:0", "DBZ3_TEST_HEROE_CAM=2", "DBZ3_TEST_HEROE_ANIM=0:0", 'DBZ3_TEST_CFG=dbz3_heroe_ui_nueva=true;dbz3_cac_xv2=false;dbz3_cac2_foto=false;dbz3_update_check=false']
pasos = [
  'log "Create abierto .*cuerpo 0, traje 1" 150',
  'log "ficha es .*capa1={fid}:0" 30', 'log "vista previa 3D f_[a-f0-9]+ cargada" 210',
  'esperar 1000', 'captura frente 0.5',
]''', file=f)
            c = correr(out, etiqueta, [str(t)], env)
            row['creador'] = str(c)
            if solo_creador:
                if 'combate' not in row:
                    raise ValueError('Sólo está validado el creador; falta el combate')
                b = Path(row['combate'])
            else:
                dist = 13 if revision == 'cabeza_ajuste' else 11 if cabeza else 16
                cfg = ['DBZ3_TEST_FORMAS_INICIO=5000', 'DBZ3_TEST_FORMAS_PAUSA=4500', 'DBZ3_TEST_BATTLE_ESPERA=12000',
                       f'DBZ3_TEST_VITRINA=8 {dist} 13',
                       'DBZ3_COMBATE_MUNECO=quieto', 'DBZ3_TEST_PREPARAR_CAMPOS=0',
                       'DBZ3_TEST_PREPARAR_ROSTER=0']  # heroe_exportado reconstruye el roster tras exportar
                b = correr(out, f'combate_{fid}{sufijo}', ['heroe_exportado', '--par', 'cuerpo=0', '--par', f'capa1={fid}:pelo',
                           '--par', 'fase=forma', '--par', 'forma_final=4', '--par', 'pelo_solo_final=1',
                           *(x for v in cfg for x in ('--env', v))], env)
                row['combate'] = str(b)
            row.update(cac_juez.prueba_pelo_en_juego(fid, c, b, 4))
            for nombre, f in (('creador', c / 'frente.png'), ('combate', b / 'i1572_ultima.png')):
                row['sha256_png'][nombre] = hashlib.sha256(f.read_bytes()).hexdigest()
                with Image.open(f) as im:
                    assert any(a < b for a, b in im.convert('RGB').getextrema()), f'toma vacía: {f}'
            row['tecnica'] = 'PASS'
        except (OSError, RuntimeError, AssertionError, ValueError, KeyError, SyntaxError) as exc:
            row.update(tecnica='SIN VALIDAR', incidencia=str(exc))
        res[str(fid)] = row
        guardar(path, res)
        print(row, flush=True)
        if not cabeza:
            entrega(out)


def referencia(out, fids):
    aux = out / 'aux_pasada2'
    aux.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='cac_pasada2_referencia_') as tmp:
        afs = vh.rb.Afs(str(ROOT / 'us/data_cmn.afs'), tmp)
        for fid in fids:
            variantes = list(modelos_amb(afs.entry(fid)))
            im = Image.new('RGB', (360, len(variantes) * 202), (90, 110, 140))
            d = ImageDraw.Draw(im)
            for k, (b, o) in enumerate(variantes):
                m = vh.mr.Model(b)
                _, ctr, esc = cac_juez._vistas(m, 180, angulos=())
                h = m.bone('HEAD')
                if h is not None:
                    ctr, esc = m.worlds()[h][:3, 3].copy(), esc * 2.2
                imgs, _, _ = cac_juez._vistas(m, 180, ctr, esc, angulos=(45, 180))
                for n, img in enumerate(imgs):
                    fg = Image.fromarray(img)
                    im.paste(fg, (n * 180, k * 202 + 22), fg)
                d.text((4, k * 202 + 3), f'{fid} | AWG0 original / AZT {o:#x}', fill='white')
            im.save(aux / f'nativo_{fid}.png')


def mosaicos(out):
    """Páginas internas de cribado de los 91 montajes de la primera pasada."""
    prev = json.loads((out / 'sonda_todos.json').read_text(encoding='utf-8'))
    montados = {int(f) for f, r in prev.items() if isinstance(r[0], dict)}
    fids = list(dict.fromkeys([f for grupo in PRIORIDAD for f in grupo if f in montados] + sorted(montados)))
    aux = out / 'aux_pasada2'
    for offset in range(0, len(fids), 24):
        f = fids[offset:offset + 24]
        im = Image.new('RGB', (1200, ((len(f) + 3) // 4) * 168), (34, 48, 63))
        for k, fid in enumerate(f):
            src = aux / f'{fid}.png'
            if src.exists():
                with Image.open(src) as tile:
                    im.paste(tile, (k % 4 * 300, k // 4 * 168))
        im.save(aux / f'cribado_{offset // 24 + 1}.png')


def entrega(out):
    def carga(n):
        p = out / n
        return json.loads(p.read_text(encoding='utf-8')) if p.exists() else {}

    inv = carga('inventario_pasada2.json') or carga('inventario_ampliado.json')
    sonda = carga('sonda_pasada2.json')
    reparaciones, juegos = carga('reparaciones_pasada2.json'), carga('juego_pasada2.json')
    revision = carga('juicio_pasada2.json')
    previo = carga('sonda_todos.json')
    lineas, conteo = [], Counter()
    hora = datetime.now().strftime('%H:%M')
    with (out / 'CIERRE_FIDS_PASADA2.csv').open('w', encoding='utf-8-sig', newline='') as f:
        w = csv.writer(f, delimiter=';')
        w.writerow(['FID', 'Nombre', 'Variante', 'Estado', 'De serie', 'Banco', 'Reparación', 'En juego', 'Motivo'])
        for r in inv['modelos']:
            fid = str(r['fid'])
            j, aux = juegos.get(fid, {}), sonda.get(fid, {})
            rep = reparaciones.get(fid, {}).get('render_auxiliar', '')
            render = aux.get('render_auxiliar', '')
            estado, serie = 'SIN VALIDAR', 'No'
            motivo = 'Falta confirmar en creador y combate con formas' if render else 'Sin candidato confirmado'
            ju = revision.get(fid, {})
            if ju.get('veredicto') == 'HECHO' and j.get('tecnica') == 'PASS' and ju.get('integrado') is True:
                estado, serie, motivo = 'HECHO', 'Sí', ju['motivo']
            elif ju.get('veredicto') == 'BLOQ' and (out / ju['prueba']).is_file():
                estado, motivo = 'BLOQ', ju['motivo'] + ' | ' + ju['prueba']
            elif fid == '307':
                estado, serie, motivo = 'HECHO', 'ON anterior', 'Alta de la primera pasada; LAMINA.png y JUICIO_VISUAL.md'
            elif j.get('incidencia'):
                motivo = 'Prueba rb_a sin validar: ' + j['incidencia']
            elif r.get('tipo') or r.get('error'):
                motivo = r.get('tipo') or r['error']
            elif not render and aux.get('montaje'):
                motivo = str(aux['montaje'][0])
            nro = r.get('nombre') or (r['roster'][0]['nombre'] if r['roster'] else r.get('corpus', {}).get('label'))
            w.writerow([fid, nro, r.get('variante'), estado, serie, render, rep, j.get('tecnica', 'Sin prueba'), motivo])
            if fid in previo or r.get('triangulos') or fid in sonda:
                conteo[estado] += 1
            if estado in ('HECHO', 'BLOQ'):
                lineas.append(f'I1572_CACPELOS2-{fid} {estado} {hora} | {nro or fid}: {motivo}')
    if lineas:
        p = out.parent / 'ESTADO.txt'
        anteriores = p.read_text(encoding='utf-8-sig', errors='replace').splitlines()
        respaldos = {line.split(' ', 1)[0] for line in anteriores if line.startswith('I1572_CACPELOS2-')}
        with p.open('ab') as f:
            f.write(''.join(line + '\n' for line in lineas if line.split(' ', 1)[0] not in respaldos).encode('utf-8'))

    filas = []
    for fid, j in juegos.items():
        cs = [Path(j[k]) / nombre if k in j else None for k, nombre in
              [('creador', 'frente.png'), ('combate', 'i1572_ultima.png')]]
        if any(p is not None and p.is_file() for p in cs):
            visual = revision.get(fid, {}).get('veredicto')
            calif = 'Validado' if visual == 'HECHO' else ('PASS técnico; sin alta visual' if j.get('tecnica') == 'PASS' else 'Sin validar')
            filas.append((f"{fid}  |  Creador / combate en la forma final  ·  {calif}", cs))
    if not filas:
        prev_lamina = carga('LAMINA.json')
        if prev_lamina.get('creador') and prev_lamina.get('combate'):
            filas.append(('307  |  Aprobación anterior · Creador / combate SSJ3',
                          [Path(prev_lamina['creador']) / 'frente.png', Path(prev_lamina['combate']) / 'i1572_ultima.png']))
    aux = []
    for fid in (266, 267, 268, 236, 237, 226, 227, 299, 383, 391, 417, 419, 218, 334, 445, 446, 447, 110):
        a = out / 'aux_pasada2' / f'{fid}.png'
        b = out / 'aux_pasada2' / f'reparado_{fid}.png'
        if a.is_file() or b.is_file():
            aux.append((fid, a, b))
    sep = 82 + len(filas) * 380
    im = Image.new('RGB', (1280, sep + 50 + ((len(aux) + 2) // 3) * 150), (24, 34, 46))
    d = ImageDraw.Draw(im)
    d.text((20, 18), 'Pelos nativos del creador  ·  Pasada 2', fill='white', font_size=24)
    d.text((20, 50), 'Capturas del juego a escala 0,5. Los renders del banco no son pruebas en juego.', fill=(181, 206, 223), font_size=14)
    for i, (rotulo, paths) in enumerate(filas):
        y = 74 + i * 380
        d.rounded_rectangle((12, y, 1268, y + 370), radius=9, fill=(34, 48, 63))
        d.text((24, y + 9), rotulo, fill=(248, 217, 128), font_size=16)
        for k, p in enumerate(paths):
            if p is None or not p.is_file():
                continue
            with Image.open(p) as src:
                tile = src.convert('RGB')
                tile.thumbnail((615, 329), Image.Resampling.LANCZOS)
                im.paste(tile, (24 + k * 616 + (615 - tile.width) // 2, y + 33))
    d.text((20, sep + 4), 'Cribado de malla · Vistas auxiliares (izq.) y ajustes en Blender cuando los hay (dcha.)',
           fill=(181, 206, 223), font_size=17)
    for i, (fid, a, b) in enumerate(aux):
        x, y = 12 + i % 3 * 419, sep + 40 + i // 3 * 150
        d.rounded_rectangle((x, y, x + 414, y + 142), radius=7, fill=(34, 48, 63))
        d.text((x + 8, y + 5), str(fid), fill=(248, 217, 128), font_size=15)
        for k, p in enumerate((a, b)):
            if p.is_file():
                with Image.open(p) as src:
                    tile = src.convert('RGB')
                    tile.thumbnail((197, 112), Image.Resampling.LANCZOS)
                    im.paste(tile, (x + 7 + k * 203, y + 26))
    im.save(out / 'LAMINA_PASADA2.png')
    print('Cierre:', dict(conteo), '| lámina:', len(filas), 'casos en juego y', len(aux), 'pruebas auxiliares')


if __name__ == '__main__':
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('modo', choices=['banco', 'reparar', 'juego', 'creador', 'referencia', 'mosaicos', 'entrega'])
    p.add_argument('salida', type=Path)
    p.add_argument('fids', type=int, nargs='*')
    p.add_argument('--blender')
    p.add_argument('--revision', default='', help='Etiqueta única de la repetición tras un cambio')
    a = p.parse_args()
    if a.revision and not re.fullmatch(r'[a-zA-Z0-9_-]+', a.revision):
        p.error('etiqueta de revisión no válida')
    if a.modo == 'banco':
        banco(a.salida, a.fids, a.blender, a.revision)
    elif a.modo == 'reparar' and a.blender and a.fids:
        reparar(a.salida, a.fids, a.blender, a.revision)
    elif a.modo in ('juego', 'creador') and a.fids:
        juego(a.salida, a.fids, solo_creador=a.modo == 'creador', revision=a.revision)
    elif a.modo == 'referencia' and a.fids:
        referencia(a.salida, a.fids)
    elif a.modo == 'mosaicos':
        mosaicos(a.salida)
    elif a.modo == 'entrega':
        entrega(a.salida)
    else:
        p.error('indica los FID que ya estén cribados visualmente en el banco')
