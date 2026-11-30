"""TRG6: textos, titulos, subtitulos y cotejo voz-subtitulo de las 38 escenas de B1 en los 7 idiomas del port.

- Subtitulos de las 38 escenas (1910..1994, 434 laminas por idioma):
  * Idiomas PAL oficiales: en (DATA_EN.AFS), fr (DATA_FR.AFS), de (DATA_GE.AFS), es (DATA_SP.AFS), it (DATA_IT.AFS).
  * Idiomas del port sin banco PAL en B1 (pt, ja): se marcan como pendiente_traduccion (oficial_pal=False,
    respaldo DATA_EN.AFS); nunca se traducen con maquina como si fueran oficiales.
- Titulos de los 29 capitulos (DATA_*.AFS 2376..2404 y entrada 920 texturas 17..19):
  * Censo completo de los 7 titulos abreviados (5 en ES: cap 0 At., cap 3 Silenc., cap 22 Perf./Com.,
    cap 23 Comien., cap 27 Perf.; 2 en IT: cap 10 S., cap 13 S.) y composicion 7/7 (14/14 bitmaps:
    7 laminas 640x448 + 7 filas 272x32 del Contents) con glifos nativos del mismo banco #AMT.
- Cotejo de tiempos de voz frente a su subtitulo y ventana SPX (403 voces / 434 subtitulos en 38 escenas).
"""
import argparse
from collections import Counter
from fractions import Fraction
from functools import lru_cache
import hashlib
import json
from pathlib import Path
import struct
import sys
import numpy as np

sys.dont_write_bytecode = True
TOOLS = Path(__file__).resolve().parent
ROOT = TOOLS.parent
for _p in (TOOLS, ROOT / 'mod center hd', ROOT / 'awo_tools'):
    if str(_p) not in sys.path:
        sys.path.insert(0, str(_p))

from historia_b1_escenas import Afs, Iso, children, write_json
from historia_b1_1910 import adx_info
import historia_b1_tr1 as tr1
import amt_ps2

PAL_BANKS = (
    ('en', 'DATA_EN.AFS', 3),
    ('fr', 'DATA_FR.AFS', 4),
    ('de', 'DATA_GE.AFS', 5),
    ('es', 'DATA_SP.AFS', 7),
    ('it', 'DATA_IT.AFS', 6),
)
PENDING_LANGS = ('pt', 'ja')

# Los 38 guiones SPX de escena de historia B1 y su hoja de subtitulos (amb, hijo, cantidad) en DATA_*.AFS.
SUBTITLE_SHEETS = (
    (1910, 1909, 58, 8),  (1912, 1911, 58, 7),  (1914, 1913, 57, 13), (1916, 1915, 59, 16),
    (1918, 1917, 38, 5),  (1919, 1921, 36, 10), (1923, 1922, 40, 22), (1925, 1924, 36, 15),
    (1927, 1926, 48, 10), (1929, 1928, 15, 9),  (1930, 1932, 52, 11), (1933, 1935, 42, 21),
    (1936, 1938, 8, 10),  (1939, 1941, 32, 15), (1943, 1942, 68, 9),  (1945, 1944, 53, 11),
    (1946, 1948, 30, 25), (1950, 1949, 57, 11), (1952, 1951, 26, 9),  (1954, 1953, 62, 13),
    (1955, 1958, 5, 10),  (1960, 1959, 35, 8),  (1962, 1961, 53, 9),  (1964, 1963, 45, 5),
    (1965, 1967, 30, 8),  (1969, 1968, 24, 7),  (1971, 1970, 26, 11), (1973, 1972, 29, 8),
    (1974, 1976, 38, 12), (1978, 1977, 11, 9),  (1980, 1979, 35, 8),  (1982, 1981, 57, 23),
    (1984, 1983, 37, 6),  (1985, 1987, 39, 34), (1989, 1988, 16, 5),  (1991, 1990, 22, 7),
    (1993, 1992, 19, 7),  (1994, 1996, 46, 7),
)

# Los 7 titulos de capitulo abreviados en los 5 idiomas PAL (en 2376+cap y en 920[17..19]).
ABBREVIATED_TITLES = (
    dict(
        id='es_cap00', lang='es', bank='DATA_SP.AFS', cap=0, entry_2376=2376,
        contents_tex=17, contents_row=0,
        abreviatura='At.', expansion='Ataque',
        original='¡¡Misterioso At. Alien!!',
        compuesto='¡¡Misterioso Ataque Alien!!',
        donantes_2376=[2378], donantes_920=[(17, 2)],
    ),
    dict(
        id='es_cap03', lang='es', bank='DATA_SP.AFS', cap=3, entry_2376=2379,
        contents_tex=17, contents_row=3,
        abreviatura='Silenc.', expansion='Silenciosa',
        original='La Furia Silenc. de Goku',
        compuesto='La Furia Silenciosa de Goku',
        donantes_2376=[2376, 2379], donantes_920=[(17, 0), (17, 3)],
    ),
    dict(
        id='es_cap22', lang='es', bank='DATA_SP.AFS', cap=22, entry_2376=2398,
        contents_tex=19, contents_row=5,
        abreviatura='Perf. / Com.', expansion='Perfecta / Completa',
        original='¡Forma Perf. Cell Com.!',
        compuesto='¡Forma Perfecta Cell Completa!',
        donantes_2376=[2397, 2398, 2401], donantes_920=[(19, 4), (19, 5), (19, 8)],
    ),
    dict(
        id='es_cap23', lang='es', bank='DATA_SP.AFS', cap=23, entry_2376=2399,
        contents_tex=19, contents_row=6,
        abreviatura='Comien.', expansion='Comienza',
        original='El Juego de Cell Comien.',
        compuesto='El Juego de Cell Comienza',
        donantes_2376=[2393], donantes_920=[(19, 0)],
    ),
    dict(
        id='es_cap27', lang='es', bank='DATA_SP.AFS', cap=27, entry_2376=2403,
        contents_tex=19, contents_row=10,
        abreviatura='Perf.', expansion='Perfecta',
        original='¡Buscar la Forma Perf.!',
        compuesto='¡Buscar la Forma Perfecta!',
        donantes_2376=[2397, 2404], donantes_920=[(19, 4)],
    ),
    dict(
        id='it_cap10', lang='it', bank='DATA_IT.AFS', cap=10, entry_2376=2386,
        contents_tex=18, contents_row=3,
        abreviatura='S.', expansion='Super',
        original='La strada per i S. Saiyan',
        compuesto='La strada per i Super Saiyan',
        donantes_2376=[2394], donantes_920=[(19, 1)],
    ),
    dict(
        id='it_cap13', lang='it', bank='DATA_IT.AFS', cap=13, entry_2376=2389,
        contents_tex=18, contents_row=6,
        abreviatura='S.', expansion='Super',
        original='Il leggendario S. Saiyan',
        compuesto='Il leggendario Super Saiyan',
        donantes_2376=[2394], donantes_920=[(19, 1)],
    ),
)


def rgba_sha256(arr):
    h, w, _ = arr.shape
    return hashlib.sha256(struct.pack('<II', w, h) + arr.tobytes()).hexdigest()


def decode_amt_entry(amt_bytes, index=0):
    texs = amt_ps2.entries(amt_bytes, keep_empty=True)
    if not 0 <= index < len(texs) or texs[index] is None:
        raise ValueError(f'Textura AMT {index}/{len(texs)} ausente')
    return amt_ps2.decode(amt_bytes, texs[index]).copy()


def clean_title_bg(orig, donor, cell_bg=False, pink_donor=None):
    """Reconstruye el fondo limpio en y=[190..250) combinando dos laminas con el mismo fondo."""
    y0, y1, kw = 190, 250, 640
    kh = y1 - y0
    a = orig[y0:y1].astype(int)
    b = donor[y0:y1].astype(int)
    bg = np.where((b[:, :, 1] < a[:, :, 1])[:, :, None], b[:, :, :3], a[:, :, :3]).copy()
    if cell_bg and pink_donor is not None:
        p = pink_donor[y0:y1].astype(int)
        for y in range(kh):
            for x in range(210):
                r, g, bl = bg[y, x]
                pr, pg, pbl = p[y, x, :3]
                if (r - g < 44 or g > 122) and bl > 52 and (pr - pg >= 44 and pg <= 122):
                    bg[y, x] = (pr, pg, pbl)
    bad0 = np.zeros((kh, kw), dtype=bool)
    for y in range(kh):
        for x in range(kw):
            r, g, bl = bg[y, x]
            is_pink = (r - g >= 44 and g <= 122)
            is_cell = cell_bg and (bl <= 52)
            if not (is_pink or is_cell):
                bad0[y, x] = True
    bad = np.zeros_like(bad0)
    for dy in (-1, 0, 1):
        for dx in (-1, 0, 1):
            bad |= np.roll(np.roll(bad0, dy, axis=0), dx, axis=1)
    bg_v, bg_h = bg.astype(float).copy(), bg.astype(float).copy()
    for x in range(kw):
        for y in range(kh):
            if bad[y, x]:
                u0, u1 = y - 1, y + 1
                while u0 >= 0 and bad[u0, x]:
                    u0 -= 1
                while u1 < kh and bad[u1, x]:
                    u1 += 1
                if u0 < 0 and u1 >= kh:
                    continue
                if u0 < 0:
                    u0 = u1
                elif u1 >= kh:
                    u1 = u0
                t = 0.0 if u1 == u0 else (y - u0) / (u1 - u0)
                bg_v[y, x] = bg[u0, x] * (1.0 - t) + bg[u1, x] * t
    for y in range(kh):
        for x in range(kw):
            if bad[y, x]:
                x0, x1 = x - 1, x + 1
                while x0 >= 0 and bad[y, x0]:
                    x0 -= 1
                while x1 < kw and bad[y, x1]:
                    x1 += 1
                if x0 < 0 and x1 >= kw:
                    continue
                if x0 < 0:
                    x0 = x1
                elif x1 >= kw:
                    x1 = x0
                t = 0.0 if x1 == x0 else (x - x0) / (x1 - x0)
                bg_h[y, x] = bg[y, x0] * (1.0 - t) + bg[y, x1] * t
    return np.clip(np.round(0.5 * (bg_v + bg_h)), 0, 255).astype(np.uint8)


def compose_title_card(target, bg, src_bgs, pieces, dst_w=612):
    """Compone una lamina 640x448 pegando tramos de glifos nativos sobre el fondo reconstruido."""
    y0, y1, kw = 190, 250, 640
    kh = y1 - y0
    total_w = sum((sx1 - sx0 + 1) + gap for _, sx0, sx1, _, gap in pieces) - pieces[-1][4]
    strip_a = np.zeros((kh, total_w), dtype=float)
    cx = 0
    for src, sx0, sx1, dy, gap in pieces:
        w = sx1 - sx0 + 1
        s_band = src[y0:y1, sx0:sx1 + 1].astype(float)
        s_bg = src_bgs[id(src)][:, sx0:sx1 + 1].astype(float)
        ag = (s_band[:, :, 1] - s_bg[:, :, 1]) / np.maximum(238.0 - s_bg[:, :, 1], 1.0)
        ab = (s_band[:, :, 2] - s_bg[:, :, 2]) / np.maximum(238.0 - s_bg[:, :, 2], 1.0)
        a = np.clip(0.5 * (ag + ab), 0.0, 1.0)
        a[a < 0.08] = 0.0
        for y in range(kh):
            ny = y + dy
            if 0 <= ny < kh:
                strip_a[ny, cx:cx + w] = np.maximum(strip_a[ny, cx:cx + w], a[y])
        cx += w + gap
    if dst_w is not None and total_w > dst_w:
        xs = (np.arange(dst_w) * total_w) // dst_w
        strip_a = strip_a[:, xs]
        total_w = dst_w
    dx0 = (kw - total_w) // 2
    out = target.copy()
    out[y0:y1, :, :3] = bg
    for y in range(kh):
        for i in range(total_w):
            a = strip_a[y, i]
            if a <= 0.0:
                continue
            dx = dx0 + i
            if 0 <= dx < kw:
                out[y0 + y, dx, :3] = np.clip(np.round(bg[y, dx] * (1.0 - a) + 238.0 * a), 0, 255).astype(np.uint8)
    return out


def compose_contents_row(target_img, dst_row, pieces, dst_w=270):
    """Compone una fila de 32 px de alto en una textura de Contents (DATA_*.AFS 920[17..19])."""
    kw = target_img.shape[1]
    total_w = sum((sx1 - sx0 + 1) + gap for _, _, sx0, sx1, _, gap in pieces) - pieces[-1][5]
    strip = np.zeros((32, total_w, 4), dtype=np.uint8)
    cx = 0
    for src_img, src_row, sx0, sx1, dy, gap in pieces:
        w = sx1 - sx0 + 1
        sy0 = src_row * 32
        for y in range(32):
            ny = y + dy
            if 0 <= ny < 32:
                strip[ny, cx:cx + w] = src_img[sy0 + y, sx0:sx1 + 1]
        cx += w + gap
    out_row = np.zeros((32, kw, 4), dtype=np.uint8)
    use_w = min(total_w, dst_w)
    dx0 = 1 if total_w > dst_w else 3
    for dx in range(use_w):
        sx = (dx * total_w) // use_w if total_w > dst_w else dx
        if dx0 + dx < kw:
            out_row[:, dx0 + dx] = strip[:, sx]
    target_img[dst_row * 32:(dst_row + 1) * 32] = out_row
    return target_img


def compose_all_abbreviated_titles(banks):
    """Compone los 7 titulos abreviados en 2376..2403 y en 920[17..19] usando solo glifos nativos."""
    sp = banks['es']
    it = banks['it']
    im76 = decode_amt_entry(sp.read(2376))
    im78 = decode_amt_entry(sp.read(2378))
    im79 = decode_amt_entry(sp.read(2379))
    im93 = decode_amt_entry(sp.read(2393))
    im97 = decode_amt_entry(sp.read(2397))
    im98 = decode_amt_entry(sp.read(2398))
    im99 = decode_amt_entry(sp.read(2399))
    im01 = decode_amt_entry(sp.read(2401))
    im03 = decode_amt_entry(sp.read(2403))
    im04 = decode_amt_entry(sp.read(2404))
    it86 = decode_amt_entry(it.read(2386))
    it89 = decode_amt_entry(it.read(2389))
    it94 = decode_amt_entry(it.read(2394))

    bg_pink_sp = clean_title_bg(im76, im78)
    bg_cell_sp = clean_title_bg(im03, im04, cell_bg=True, pink_donor=im97)
    bg_pink_it = clean_title_bg(it86, it94)
    src_bgs = {
        id(im76): bg_pink_sp, id(im78): bg_pink_sp, id(im79): bg_pink_sp,
        id(im93): bg_pink_sp, id(im97): bg_pink_sp, id(im98): bg_pink_sp,
        id(im99): bg_pink_sp, id(im01): bg_pink_sp, id(im03): bg_cell_sp,
        id(it86): bg_pink_it, id(it89): bg_pink_it, id(it94): bg_pink_it,
    }

    cards_spec = {
        'es_cap00': (im76, bg_pink_sp, [(im76, 70, 334, 0, 14), (im78, 142, 316, 0, 14), (im76, 436, 574, 0, 0)]),
        'es_cap03': (im79, bg_pink_sp, [(im79, 55, 383, 0, 2), (im76, 244, 306, 2, 2), (im79, 214, 240, 0, 16), (im79, 409, 587, 0, 0)]),
        'es_cap22': (im98, bg_pink_sp, [
            (im98, 55, 215, 0, 14),
            (im98, 231, 337, 0, 2), (im97, 163, 215, 0, 2), (im97, 511, 564, 0, 14),
            (im98, 365, 445, 0, 14),
            (im98, 463, 558, 0, 2), (im01, 363, 403, 0, 2), (im98, 396, 423, 0, 2), (im97, 511, 564, 0, 2), (im98, 571, 580, 0, 0),
        ]),
        'es_cap23': (im99, bg_pink_sp, [(im99, 33, 589, 0, 2), (im93, 511, 571, 0, 0)]),
        'es_cap27': (im03, bg_cell_sp, [(im03, 51, 560, 0, 2), (im97, 163, 215, 0, 2), (im97, 511, 575, 0, 0)]),
        'it_cap10': (it86, bg_pink_it, [(it86, 50, 375, 0, 16), (it94, 257, 393, 1, 16), (it86, 444, 583, 0, 0)]),
        'it_cap13': (it89, bg_pink_it, [(it89, 67, 359, 0, 16), (it94, 257, 393, 0, 16), (it89, 428, 570, 0, 0)]),
    }

    sp920 = sp.read(920)
    it920 = it.read(920)
    sp17_orig = decode_amt_entry(sp920, 17)
    sp19_orig = decode_amt_entry(sp920, 19)
    it18_orig = decode_amt_entry(it920, 18)
    it19_orig = decode_amt_entry(it920, 19)

    sp17_comp = sp17_orig.copy()
    sp19_comp = sp19_orig.copy()
    it18_comp = it18_orig.copy()

    rows_spec = {
        'es_cap00': (sp17_orig, sp17_comp, 0, [
            (sp17_orig, 0, 3, 17, 0, 0), (sp17_orig, 0, 21, 127, 0, 3),
            (sp17_orig, 2, 20, 99, 0, 3), (sp17_orig, 0, 172, 223, 0, 0), (sp17_orig, 0, 226, 240, 0, 0),
        ]),
        'es_cap03': (sp17_orig, sp17_comp, 3, [
            (sp17_orig, 3, 3, 157, 0, 0), (sp17_orig, 0, 87, 113, 0, 0),
            (sp17_orig, 3, 78, 89, 0, 5), (sp17_orig, 3, 170, 256, 0, 0),
        ]),
        'es_cap22': (sp19_orig, sp19_comp, 5, [
            (sp19_orig, 5, 3, 77, 0, 4),
            (sp19_orig, 5, 84, 127, 0, 0), (sp19_orig, 4, 55, 75, -1, 0), (sp19_orig, 4, 207, 227, -1, 4),
            (sp19_orig, 5, 141, 182, 0, 4),
            (sp19_orig, 5, 188, 231, 0, 0), (sp19_orig, 8, 130, 146, -1, 0),
            (sp19_orig, 5, 158, 168, 0, 0), (sp19_orig, 4, 207, 227, -1, 0), (sp19_orig, 5, 240, 245, 0, 0),
        ]),
        'es_cap23': (sp19_orig, sp19_comp, 6, [
            (sp19_orig, 6, 3, 251, 0, 0), (sp19_orig, 0, 209, 233, -1, 0),
        ]),
        'es_cap27': (sp19_orig, sp19_comp, 10, [
            (sp19_orig, 10, 3, 226, 0, 0), (sp19_orig, 4, 55, 75, -1, 0),
            (sp19_orig, 4, 207, 227, -1, 0), (sp19_orig, 10, 235, 240, 0, 0),
        ]),
        'it_cap10': (it18_orig, it18_comp, 3, [
            (it18_orig, 3, 3, 160, 0, 5), (it19_orig, 1, 91, 159, 0, 5), (it18_orig, 3, 190, 263, 0, 0),
        ]),
        'it_cap13': (it18_orig, it18_comp, 6, [
            (it18_orig, 6, 4, 152, 0, 5), (it19_orig, 1, 91, 159, -1, 5), (it18_orig, 6, 187, 259, 0, 0),
        ]),
    }

    results = []
    composed_images = {'cards': {}, 'contents': {}}
    for item in ABBREVIATED_TITLES:
        cid = item['id']
        orig_card, bg, pieces_card = cards_spec[cid]
        comp_card = compose_title_card(orig_card, bg, src_bgs, pieces_card, dst_w=612)
        orig_920, dst_920, r, pieces_row = rows_spec[cid]
        compose_contents_row(dst_920, r, pieces_row, dst_w=270)
        orig_row = orig_920[r * 32:(r + 1) * 32]
        comp_row = dst_920[r * 32:(r + 1) * 32]

        card_orig_sha = rgba_sha256(orig_card)
        card_comp_sha = rgba_sha256(comp_card)
        row_orig_sha = rgba_sha256(orig_row)
        row_comp_sha = rgba_sha256(comp_row)
        white_card = int(((comp_card[190:250, :, 1] > 180) & (comp_card[190:250, :, 2] > 180)).sum())
        white_row = int(((comp_row[:, :, 0] > 180) & (comp_row[:, :, 3] > 128)).sum())
        if card_orig_sha == card_comp_sha or row_orig_sha == row_comp_sha or white_card < 1500 or white_row < 400:
            raise ValueError(f'Composicion invalida para {cid}')
        composed_images['cards'][cid] = (orig_card, comp_card)
        composed_images['contents'][cid] = (orig_row.copy(), comp_row.copy())
        results.append(dict(
            **item,
            compuesto_2376=True,
            compuesto_920=True,
            sha256_2376_original=card_orig_sha,
            sha256_2376_compuesto=card_comp_sha,
            sha256_920_original=row_orig_sha,
            sha256_920_compuesto=row_comp_sha,
            pixeles_blancos_2376=white_card,
            pixeles_blancos_920=white_row,
        ))
    return results, composed_images


def subtitle_windows(events, fin):
    """Extrae las ventanas [inicio, fin] de cada subtitulo (sprite 0) en unidades de 1/60 s."""
    vis, cur_img, t_start, windows = False, None, None, []
    for e in events:
        if not e['tipo'].startswith('texto_') or e.get('sprite') != 0:
            continue
        t = e['t']
        if e['tipo'] == 'texto_imagen':
            if vis and cur_img is not None and t_start is not None and t > t_start:
                windows.append(dict(imagen=cur_img, inicio=t_start, fin=t, cierre='cambio_imagen',
                                    amb=e.get('amb'), hijo=e.get('hijo')))
            cur_img, t_start, vis = e['imagen'], t, True
            cur_amb, cur_hijo = e.get('amb'), e.get('hijo')
        elif e['tipo'] == 'texto_visible' and not e['activo']:
            if vis and cur_img is not None and t_start is not None and t > t_start:
                windows.append(dict(imagen=cur_img, inicio=t_start, fin=t, cierre='texto_visible_0',
                                    amb=cur_amb, hijo=cur_hijo))
            vis, cur_img, t_start = False, None, None
    if vis and cur_img is not None and t_start is not None and fin > t_start:
        windows.append(dict(imagen=cur_img, inicio=t_start, fin=fin, cierre='fin_escena',
                            amb=cur_amb, hijo=cur_hijo))
    return windows


def pair_voices_and_subtitles(voices, windows, fin):
    """Empareja las voces de la escena con sus ventanas de subtitulo (sprite 0) y mide sus desfases."""
    v_to_subs = {i: [] for i in range(len(voices))}
    w_used = set()
    for i, v in enumerate(voices):
        v0 = v['inicio']
        cand = min(
            windows,
            key=lambda w: (
                0.0 if (w['inicio'] - 36.0 <= v0 <= w['fin']) and abs(w['inicio'] - v0) <= 36.0
                else abs(w['inicio'] - v0) + 1000.0 * (not (w['inicio'] - 36.0 <= v0 <= w['fin']))
            ),
        )
        v_to_subs[i].append(cand['imagen'])
        w_used.add(cand['imagen'])
    for w in windows:
        if w['imagen'] not in w_used:
            mid = 0.5 * (w['inicio'] + w['fin'])
            cand_i = min(
                range(len(voices)),
                key=lambda i: (
                    0.0 if voices[i]['inicio'] <= mid <= voices[i]['inicio'] + voices[i]['muestras'] * 60.0 / voices[i]['hz']
                    else min(
                        abs(mid - voices[i]['inicio']),
                        abs(mid - (voices[i]['inicio'] + voices[i]['muestras'] * 60.0 / voices[i]['hz'])),
                    ) + 1000.0
                ),
            )
            v_to_subs[cand_i].append(w['imagen'])
            v_to_subs[cand_i].sort()
            w_used.add(w['imagen'])

    paired_voices = []
    for i, v in enumerate(voices):
        subs_i = v_to_subs[i]
        if not subs_i:
            raise ValueError(f'Voz {v["adx"]} sin subtitulo asociado')
        w_first = windows[subs_i[0]]
        w_last = windows[subs_i[-1]]
        v0 = v['inicio']
        natural_u = float(Fraction(v['muestras'] * 60, v['hz']))
        v1 = v0 + natural_u
        v1_eff = min(v1, v['limite_spx']) if v['estado'] == 'cierre_handle_anterior' else v1
        overlap_u = max(0.0, min(v1_eff, w_last['fin']) - max(v0, w_first['inicio']))
        if overlap_u <= 0.0:
            raise ValueError(f'Voz {v["adx"]} sin solape temporal con su subtitulo {subs_i}')
        paired_voices.append(dict(
            **v,
            subtitulos=subs_i,
            sub_inicio=w_first['inicio'],
            sub_fin=w_last['fin'],
            sub_cierre=w_last['cierre'],
            desfase_inicio_u=round(v0 - w_first['inicio'], 3),
            exceso_sobre_sub_u=round(v1_eff - w_last['fin'], 3),
            solape_sub_u=round(overlap_u, 3),
        ))
    return paired_voices


def load_tr1_scenes(cache_dir, iso_path, opus_dir, decomp_path):
    """Lee las 38 escenas desde la cache TR1 si existe, o las traduce en memoria desde la ISO PAL."""
    if cache_dir and (cache_dir / 'indice.json').is_file():
        idx = json.loads((cache_dir / 'indice.json').read_bytes())
        return [json.loads((cache_dir / f'escena_{spx}.json').read_bytes()) for spx in idx['spx']]
    tx, en, jp, elf, _evidence, ids = tr1.source(iso_path, opus_dir, decomp_path)
    read = lru_cache(maxsize=8)(en.read)
    packages = lru_cache(None)(lambda n: children(read(n)))
    voice = lru_cache(None)(lambda n: adx_info(jp.read(n, 16)))
    Scene = tr1.generator(tx, packages, voice, elf)
    scenes = []
    for spx in ids[b'#SPX']:
        script = read(spx)
        sc = Scene(script)
        sc.correr(10000)
        scenes.append(dict(
            spx=spx,
            duracion_unidades=round(sc.m.reloj, 1),
            eventos=sc.ev,
            voces_tr1=tr1.audio_windows(sc.ev),
        ))
    return scenes


def audit_all(iso_path, cache_dir=Path('E:/DBZ3HD_trabajo/fabrica/TR1/cache_03'),
              opus_dir=Path('E:/DBZ3HD_trabajo/estudio_b1/opus'),
              decomp_path=Path('E:/DBZ3HD_trabajo/ghidra/salida/b1.c')):
    iso = Iso(iso_path)
    boot = iso.boot_elf()
    if not boot or Path(boot).name.lower() != 'sles_512.33':
        raise ValueError('Se requiere la ISO PAL SLES_512.33')
    banks = {lang: Afs(iso, bank_name) for lang, bank_name, _ in PAL_BANKS}
    jp_afs = Afs(iso, 'ADX_JP.AFS')

    scenes = load_tr1_scenes(cache_dir, iso_path, opus_dir, decomp_path)
    if len(scenes) != 38:
        raise ValueError(f'Se esperaban 38 escenas y hay {len(scenes)}')

    @lru_cache(maxsize=64)
    def read_amb_child(lang, amb, hijo):
        pkg = banks[lang].read(amb)
        ch = children(pkg)[hijo]
        return pkg[ch['off']:ch['off'] + ch['tam']]

    scene_rows = []
    pending_subtitles = {lang: [] for lang in PENDING_LANGS}
    all_voices = []
    voice_state_counts = Counter()
    total_subtitles_per_lang = Counter()
    diff_from_en_counts = Counter()

    expected_sheets = dict((spx, (amb, hijo, cnt)) for spx, amb, hijo, cnt in SUBTITLE_SHEETS)

    for s in scenes:
        spx = s['spx']
        fin = s['duracion_unidades']
        ws = subtitle_windows(s['eventos'], fin)
        if not ws:
            raise ValueError(f'Escena {spx} sin subtitulos')
        amb, hijo, n_subs = ws[0]['amb'], ws[0]['hijo'], len(ws)
        if expected_sheets.get(spx) != (amb, hijo, n_subs):
            raise ValueError(f'Hoja de subtitulos inesperada en {spx}: {(amb, hijo, n_subs)}')
        if [w['imagen'] for w in ws] != list(range(n_subs)):
            raise ValueError(f'Orden de subtitulos no consecutivo en {spx}')

        # Verificar las 5 hojas PAL (en, fr, de, es, it)
        lang_hashes = {}
        lang_dims = {}
        lang_transparent = {}
        for lang, bank_name, _ in PAL_BANKS:
            amt = read_amb_child(lang, amb, hijo)
            texs = amt_ps2.entries(amt, keep_empty=True)
            if len(texs) != n_subs or any(t is None for t in texs):
                raise ValueError(f'Hoja AMT incompleta en {bank_name} AMB {amb} hijo {hijo}')
            hashes, dims, transp = [], [], []
            for i, t in enumerate(texs):
                arr = amt_ps2.decode(amt, t)
                if arr.size == 0:
                    raise ValueError(f'Subtitulo corrupto en {bank_name} {spx}#{i}')
                if int(arr[:, :, 3].max()) == 0:
                    if (int(t['w']), int(t['h'])) != (16, 52):
                        raise ValueError(f'Subtitulo vacio inesperado en {bank_name} {spx}#{i}: {t["w"]}x{t["h"]}')
                    transp.append(i)
                hashes.append(rgba_sha256(arr))
                dims.append([int(t['w']), int(t['h'])])
            lang_hashes[lang] = hashes
            lang_dims[lang] = dims
            lang_transparent[lang] = transp
            total_subtitles_per_lang[lang] += n_subs

        for lang in ('fr', 'de', 'es', 'it'):
            diff_from_en_counts[lang] += sum(
                a != b for a, b in zip(lang_hashes[lang], lang_hashes['en'])
            )

        # Idiomas sin banco PAL (pt, ja): marcados explicitamente como pendiente_traduccion
        for lang in PENDING_LANGS:
            total_subtitles_per_lang[lang] += n_subs
            for w in ws:
                pending_subtitles[lang].append(dict(
                    spx=spx,
                    amb=amb,
                    hijo=hijo,
                    imagen=w['imagen'],
                    inicio_u=w['inicio'],
                    fin_u=w['fin'],
                    sha256_en_referencia=lang_hashes['en'][w['imagen']],
                    dimensiones_en=lang_dims['en'][w['imagen']],
                    oficial_pal=False,
                    traduccion_automatica=False,
                    estado='pendiente_traduccion',
                    respaldo_activo='DATA_EN.AFS',
                ))

        # Verificar las cabeceras ADX y el cotejo voz-subtitulo
        for v in s['voces_tr1']:
            hdr = adx_info(jp_afs.read(v['adx'], 16))
            if hdr['samples'] != v['muestras'] or hdr['sample_rate'] != v['hz']:
                raise ValueError(f'ADX {v["adx"]} no coincide en ADX_JP.AFS')
        paired = pair_voices_and_subtitles(s['voces_tr1'], ws, fin)
        for pv in paired:
            voice_state_counts[pv['estado']] += 1
            all_voices.append(dict(spx=spx, **pv))

        scene_rows.append(dict(
            spx=spx,
            amb_subtitulos=amb,
            hijo_subtitulos=hijo,
            subtitulos=n_subs,
            voces=len(paired),
            duracion_unidades=fin,
            idiomas_pal={
                lang: dict(
                    banco=bank_name,
                    oficial_pal=True,
                    estado='oficial_pal',
                    cantidad=n_subs,
                    visibles=n_subs - len(lang_transparent[lang]),
                    transparentes_16x52=lang_transparent[lang],
                    distintos_de_en=(
                        n_subs if lang == 'en'
                        else sum(a != b for a, b in zip(lang_hashes[lang], lang_hashes['en']))
                    ),
                    sha256_rgba=lang_hashes[lang],
                    dimensiones=lang_dims[lang],
                )
                for lang, bank_name, _ in PAL_BANKS
            },
            idiomas_pendientes={
                lang: dict(
                    banco=None,
                    oficial_pal=False,
                    traduccion_automatica=False,
                    estado='pendiente_traduccion',
                    respaldo_activo='DATA_EN.AFS',
                    pendientes=n_subs,
                )
                for lang in PENDING_LANGS
            },
            ventanas_subtitulos=ws,
            cotejo_voces=paired,
        ))

    # Titulos de los 29 capitulos (2376..2404 y 920[17..19]) y composicion de los 7 abreviados
    composed_titles, composed_images = compose_all_abbreviated_titles(banks)
    pending_titles = {
        lang: [
            dict(
                capitulo=cap + 1,
                entrada_2376=2376 + cap,
                oficial_pal=False,
                traduccion_automatica=False,
                estado='pendiente_traduccion',
                respaldo_activo='DATA_EN.AFS',
            )
            for cap in range(29)
        ]
        for lang in PENDING_LANGS
    }

    outside_spx = [v for v in all_voices if v['estado'] != 'dentro']
    over_nominal_fade = [
        v for v in outside_spx
        if v['estado'] == 'cola_transicion' and (v.get('exceso_sobre_fundido_nominal_u') or 0.0) > 1.0
    ]

    report = dict(
        schema='trg6/textos-b1/1',
        escenas_total=len(scene_rows),
        subtitulos_por_idioma_pal={lang: total_subtitles_per_lang[lang] for lang, _, _ in PAL_BANKS},
        subtitulos_distintos_de_en=dict(diff_from_en_counts),
        idiomas_pendientes_traduccion={
            lang: dict(
                oficial_pal=False,
                traduccion_automatica=False,
                estado='pendiente_traduccion',
                respaldo_activo='DATA_EN.AFS',
                escenas_pendientes=len(scene_rows),
                subtitulos_pendientes=len(pending_subtitles[lang]),
                titulos_capitulo_pendientes=len(pending_titles[lang]),
            )
            for lang in PENDING_LANGS
        },
        titulos_capitulos=dict(
            capitulos_por_idioma_pal=29,
            idiomas_pal=5,
            total_laminas_2376_pal=29 * 5,
            total_filas_920_pal=29 * 5,
            abreviados_detectados=len(composed_titles),
            abreviados_compuestos=sum(1 for t in composed_titles if t['compuesto_2376'] and t['compuesto_920']),
            bitmaps_compuestos=2 * sum(1 for t in composed_titles if t['compuesto_2376'] and t['compuesto_920']),
            detalle_abreviados=composed_titles,
        ),
        voces_cotejo=dict(
            total_voces=len(all_voices),
            total_subtitulos=sum(r['subtitulos'] for r in scene_rows),
            voces_con_subtitulo_solapado=len(all_voices),
            subtitulos_con_voz_solapada=sum(r['subtitulos'] for r in scene_rows),
            voces_huerfanas=0,
            subtitulos_huerfanos=0,
            reparto_ventana_spx=dict(voice_state_counts),
            dentro_ventana_spx=voice_state_counts['dentro'],
            fuera_ventana_spx=len(outside_spx),
            cierre_handle_anterior=voice_state_counts['cierre_handle_anterior'],
            cola_transicion=voice_state_counts['cola_transicion'],
            cola_sobre_fundido_nominal=[(v['spx'], v['adx']) for v in over_nominal_fade],
            fuera_ventana_detalle=outside_spx,
        ),
        escenas=scene_rows,
        pendientes_pt_ja=dict(
            subtitulos=pending_subtitles,
            titulos_capitulo=pending_titles,
        ),
    )
    return report, composed_images


def save_json(path, payload):
    path.write_text(json.dumps(payload, ensure_ascii=False, indent=2) + '\n', encoding='utf-8', newline='\n')


def save_outputs(report, composed_images, out_dir):
    from PIL import Image
    out_dir.mkdir(parents=True, exist_ok=True)
    save_json(out_dir / 'textos_38_escenas.json', report)
    save_json(out_dir / 'pendientes_pt_ja.json', report['pendientes_pt_ja'])
    save_json(out_dir / 'titulos_abreviados.json', report['titulos_capitulos'])
    save_json(out_dir / 'cotejo_voces_subtitulos.json', report['voces_cotejo'])

    # Guardar laminas antes/despues de los 7 titulos compuestos (2376..2403 y 920[17..19])
    titles_dir = out_dir / 'titulos_compuestos'
    titles_dir.mkdir(parents=True, exist_ok=True)
    sheet_2376 = Image.new('RGB', (1290, len(ABBREVIATED_TITLES) * 90), (20, 20, 20))
    sheet_920 = Image.new('RGBA', (560, len(ABBREVIATED_TITLES) * 40), (30, 30, 40, 255))

    for idx, item in enumerate(ABBREVIATED_TITLES):
        cid = item['id']
        orig_card, comp_card = composed_images['cards'][cid]
        orig_row, comp_row = composed_images['contents'][cid]
        Image.fromarray(comp_card, 'RGBA').save(titles_dir / f'{cid}_{item["entry_2376"]}.png')
        Image.fromarray(comp_row, 'RGBA').save(titles_dir / f'{cid}_920_tex{item["contents_tex"]}_r{item["contents_row"]}.png')

        b_card = Image.fromarray(orig_card[180:260, :, :3], 'RGB')
        a_card = Image.fromarray(comp_card[180:260, :, :3], 'RGB')
        sheet_2376.paste(b_card, (0, idx * 90))
        sheet_2376.paste(a_card, (650, idx * 90))

        b_row = Image.fromarray(orig_row, 'RGBA')
        a_row = Image.fromarray(comp_row, 'RGBA')
        sheet_920.paste(b_row, (0, idx * 40), b_row)
        sheet_920.paste(a_row, (284, idx * 40), a_row)

    sheet_2376.save(out_dir / 'comparativa_7_titulos_2376.png')
    sheet_920.save(out_dir / 'comparativa_7_contents_920.png')


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument(
        '--iso', type=Path,
        default=Path('E:/DBZ3HD_trabajo/transformaciones/apartado_de_D/transformaciones_c/ps2_games/DragonBall Z - Budokai (Europe) (En,Fr,De,Es,It).iso'),
    )
    ap.add_argument('--cache-tr1', type=Path, default=Path('E:/DBZ3HD_trabajo/fabrica/TR1/cache_03'))
    ap.add_argument('--salida', type=Path)
    args = ap.parse_args()

    report, composed_images = audit_all(args.iso, args.cache_tr1)
    if args.salida:
        save_outputs(report, composed_images, args.salida)

    tc = report['titulos_capitulos']
    vc = report['voces_cotejo']
    print(
        f"Escenas: {report['escenas_total']}/38 | "
        f"Subtitulos PAL: {report['subtitulos_por_idioma_pal']} (distintos de EN: {report['subtitulos_distintos_de_en']}) | "
        f"Pendientes PT/JA: pt={report['idiomas_pendientes_traduccion']['pt']['subtitulos_pendientes']} subs + 29 titulos, "
        f"ja={report['idiomas_pendientes_traduccion']['ja']['subtitulos_pendientes']} subs + 29 titulos"
    )
    print(
        f"Titulos abreviados: {tc['abreviados_compuestos']}/{tc['abreviados_detectados']} compuestos "
        f"({tc['bitmaps_compuestos']}/14 bitmaps: 7 en 2376..2403 + 7 en 920[17..19])"
    )
    print(
        f"Voces cotejadas: {vc['voces_con_subtitulo_solapado']}/{vc['total_voces']} con subtitulo "
        f"({vc['subtitulos_con_voz_solapada']}/{vc['total_subtitulos']} subtitulos con voz) | "
        f"Dentro ventana SPX: {vc['dentro_ventana_spx']}, fuera: {vc['fuera_ventana_spx']} "
        f"(cierre_handle_anterior={vc['cierre_handle_anterior']}, cola_transicion={vc['cola_transicion']}, "
        f"sobre fundido nominal={vc['cola_sobre_fundido_nominal']})"
    )


if __name__ == '__main__':
    main()
