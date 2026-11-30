"""Verificador sin juego del paso 6 (textos e idiomas de la historia B1), TRG1-F2.

Comprueba contra la ISO PAL del jugador lo mismo que lee el juego (src/pasarela_misiones.cpp):
  1. LeerArteContents: DATA_<idioma>.AFS entrada 920 (#AMT) con >=50 texturas; las de titulos (17..19) de 272 px de ancho y 32 px por capitulo (224/320/384).
  2. PrepLaminasB1: DATA_<idioma>.AFS entrada 2376+cap = 1 textura 640x448 para los 29 capitulos.
  3. Subtitulos del prologo (AMB 1909, hijo 58): 8 texturas, en los 5 idiomas PAL.
  4. BancoPal() de src/escena_b1_1910.inl: guest 3=GE, 4=FR, 5=SP, 6=IT, resto (1 en, 2 ja, pt) = DATA_EN.AFS.
  5. Auditoria completa de historia_b1_textos.py (38 escenas, 434 subtitulos x 5 idiomas, 7/7 titulos abreviados).
Uso: python -B tools/verificar_historia_b1_textos.py [--iso RUTA] [--rapido]   (sale 0 si todo cuadra)
"""
import argparse
import re
import sys
from pathlib import Path

sys.dont_write_bytecode = True
TOOLS = Path(__file__).resolve().parent
ROOT = TOOLS.parent
for _p in (TOOLS, ROOT / 'mod center hd', ROOT / 'awo_tools'):
    if str(_p) not in sys.path:
        sys.path.insert(0, str(_p))

import amt_ps2  # noqa: E402
import historia_b1_textos as tx  # noqa: E402
from historia_b1_escenas import Afs, Iso, children  # noqa: E402

ISO = Path('E:/DBZ3HD_trabajo/transformaciones/apartado_de_D/transformaciones_c/ps2_games/'
           'DragonBall Z - Budokai (Europe) (En,Fr,De,Es,It).iso')
FALLOS = []


def check(ok, msg):
    if not ok:
        FALLOS.append(msg)
        print('FALLO:', msg)
    return ok


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--iso', type=Path, default=ISO)
    ap.add_argument('--rapido', action='store_true', help='sin la auditoria completa de 38 escenas (28 s)')
    a = ap.parse_args()

    iso = Iso(a.iso)
    # 4. mapa de idiomas del juego (fuente C++)
    src = (ROOT / 'src' / 'escena_b1_1910.inl').read_bytes().decode('latin-1')
    m = re.search(r'const char\* BancoPal\(int idioma\) \{(.*?)\n\}', src, re.S)
    mapa = dict((int(n), b) for n, b in re.findall(r'case (\d+): return "(DATA_\w+\.AFS)"', m.group(1))) if m else {}
    check(mapa == {3: 'DATA_GE.AFS', 4: 'DATA_FR.AFS', 5: 'DATA_SP.AFS', 6: 'DATA_IT.AFS'},
          f'BancoPal inesperado: {mapa}')
    check('default: return "DATA_EN.AFS"' in (m.group(1) if m else ''), 'BancoPal sin respaldo DATA_EN.AFS')

    n_titulos = n_sub = 0
    for lang, banco, _ in tx.PAL_BANKS:
        afs = Afs(iso, banco)
        # 1. Contents
        amt = afs.read(920)
        texs = amt_ps2.entries(amt, keep_empty=True)
        check(len(texs) >= 50, f'{banco}: 920 trae {len(texs)} texturas (<50)')
        for k, alto in ((17, 224), (18, 320), (19, 384)):   # 7, 10 y 12 filas de 32 px (una por capitulo de la saga)
            im = amt_ps2.decode(amt, texs[k]) if k < len(texs) and texs[k] is not None else None
            check(im is not None and im.shape[:2] == (alto, 272), f'{banco}: 920[{k}] no es 272x{alto}')
        # 2. titulos de capitulo
        for cap in range(29):
            t = afs.read(2376 + cap)
            es = amt_ps2.entries(t, keep_empty=True)
            ok = len(es) == 1 and es[0] is not None and amt_ps2.decode(t, es[0]).shape[:2] == (448, 640)
            check(ok, f'{banco}: titulo del capitulo {cap + 1} (entrada {2376 + cap}) no es 1 textura 640x448')
            n_titulos += ok
        # 3. subtitulos del prologo de Saiyan 1
        pkg = afs.read(1909)
        ch = children(pkg)[58]
        sub = pkg[ch['off']:ch['off'] + ch['tam']]
        es = amt_ps2.entries(sub, keep_empty=True)
        ok = len(es) >= 8 and all(e is not None for e in es[:8])
        check(ok, f'{banco}: AMB 1909 hijo 58 trae {len(es)} texturas (<8)')
        n_sub += ok

    print(f'Titulos de capitulo: {n_titulos}/{29 * len(tx.PAL_BANKS)} | prologos: {n_sub}/{len(tx.PAL_BANKS)}')
    print('Idiomas del jugador: en/ja/pt -> DATA_EN.AFS; de, fr, es, it -> su banco PAL (pt y ja SIN traduccion oficial en B1).')

    if not a.rapido:
        rep, _ = tx.audit_all(a.iso, Path('E:/DBZ3HD_trabajo/fabrica/TR1/cache_03'))
        check(rep['escenas_total'] == 38, 'la auditoria no cubre las 38 escenas')
        check(all(v == 434 for v in rep['subtitulos_por_idioma_pal'].values()), 'subtitulos != 434 en algun idioma PAL')
        tc = rep['titulos_capitulos']
        check(tc['abreviados_compuestos'] == tc['abreviados_detectados'] == 7, 'titulos abreviados no 7/7')
        print(f"Auditoria: {rep['escenas_total']} escenas, subtitulos {dict(rep['subtitulos_por_idioma_pal'])}, "
              f"abreviados {tc['abreviados_compuestos']}/{tc['abreviados_detectados']}")

    print('RESULTADO:', 'OK' if not FALLOS else f'{len(FALLOS)} FALLOS')
    return 0 if not FALLOS else 1


if __name__ == '__main__':
    sys.exit(main())
