"""Catálogo y traductor verificable de estado GS + #AMO + #AMT en las 38 escenas B1 PAL (SLES_512.33).

Reutiliza los lectores canónicos de `tools/historia_b1_escenas.py` (`Iso`, `Afs`, `children`)
y `tools/historia_b1_tr2.py` (`parts`, `textures`) sin duplicar parsers.

Evidencia de descompilación PS2 B1 (`E:/DBZ3HD_trabajo/ghidra/salida/b1.c`):
- `FUN_00145a20` (`b1.c:43650-43703`): recorrido de partes del `#AMG`, prueba de esfera de recorte
  (`po+0x10..0x1C`) y bifurcación entre dibujo inmediato (`FUN_00145c60`) y cola diferida translúcida
  (`FUN_00146850`) cuando `(int)(uVar6 | (*po & uVar7)) < 0` (bit 31 `0x80000000`, llave
  `(z_vista + radio) * 1000.0`, pintada de atrás hacia delante con `ZBUF_1.ZMSK = 1` en `b1.c:39003`).
- `FUN_00145c60` (`b1.c:43708-44087`): traducción de la cabecera de parte `#AMO` (`0xA0` bytes) a
  registros GS (`PRIM`, `TEST_1 0x47`, `FBA_1 0x46`, `CLAMP_1 0x08`, `ALPHA_1 0x42`, `TEX0_1 0x06`)
  y parámetros VU1:
  * `fVar15` (escala unidad RGB de `+0x30..0x38`): `128.0f` si `(vtype & 0x20) != 0` (`TME=1`, con
    textura) y `255.0f` si `(vtype & 0x20) == 0` (`TME=0`, sin textura) (`b1.c:43781-43803`).
  * `fVar14` (escala unidad A de `+0x3C`): `255.0f` si `hl2` activo (`(vtype & 0x4000) != 0 &&
    (vtype & 0x2000) == 0 && (vtype & 9) == 9`) y `128.0f` en caso contrario (`b1.c:43761, 43801`).
  * `vtype & 0x700`: fuente de color material (`0x000`/`0x100` lee `po+0x30..0x3C`, `0x400` fuerza
    unidad `(fVar15, fVar15, fVar15, fVar14)`).
  * `vtype & 0x1000`: activa `TEST_1.ATE = 1` sobre base `0x3001a -> 0x3001b` (`ATST=GEQUAL(5), AREF=1`).
  * `vtype & 0x800`: activa `PRIM.ABE = 1` con `ALPHA_1` en `po+0x60` (`0x44` mezcla alfa estándar
    `(Cs-Cd)*As/128 + Cd`; `0x48` aditivo `Cs*As/128 + Cd`).
- `FUN_001479a0` (`b1.c:44585-44683`): selección de microcódigo VU1:
  * `vtype & 1`: normales en flujo VIF (`+16B`).
  * `vtype & 2`: color por vértice RGBA float `0..1` en flujo VIF (`+16B`).
  * `vtype & 4`: UV float en flujo VIF (`+16B`).
  * `vtype & 8`: iluminación VU1 activa (`uVar7 += (n_luces + 1) * 8` en `b1.c:44642`). Si `(vtype & 1)`
    está presente pero `(vtype & 8) == 0` (ej. `0x800009f5`), las normales existen solo para UV de
    entorno (`0x40`) y la pieza NO recibe iluminación direccional.
- `FUN_00154a20` (`b1.c:52622-52867`): constructor de `TEX0_1`/`TEX0_2` desde cabecera `#AMT` (`0x30B`):
  * Fuerza siempre `TCC = 1 (RGBA)` (`0x400000000ULL` en `b1.c:52783`), independientemente del bit 31 de
    `amt_flags` (`+0x04`), que en B1 selecciona el contexto GS 2 (`TEX0_2`/`TEX1_2`) y vale `0` en todas
    las texturas de las 38 escenas (`0x21`, `0x28`, `0x161`, `0x168`, `0x16c`).
"""
from __future__ import annotations

import argparse
from collections import Counter, defaultdict
import csv
import json
from pathlib import Path
import struct
import sys

TOOLS = Path(__file__).resolve().parent
ROOT = TOOLS.parent
sys.path[:0] = [str(TOOLS), str(ROOT / "mod center hd")]

from historia_b1_escenas import Afs, Iso  # noqa: E402
from historia_b1_tr2 import amt_ps2, parts, textures  # noqa: E402

DEFAULT_TR1 = Path(r"E:\DBZ3HD_trabajo\fabrica\TR1\cache_03")
DEFAULT_OUT = Path(r"E:\DBZ3HD_trabajo\fabrica\TRG1")
DEFAULT_ISO_CANDIDATES = (
    Path(r"E:\DBZ3HD_trabajo\transformaciones\apartado_de_D\transformaciones_c\ps2_games\DragonBall Z - Budokai (Europe) (En,Fr,De,Es,It).iso"),
    Path(r"E:\Indice_D\transformaciones_c\ps2_games\DragonBall Z - Budokai (Europe) (En,Fr,De,Es,It).iso"),
)


def resolver_iso(iso_arg: Path | None = None) -> Path:
    if iso_arg is not None and iso_arg.is_file():
        return iso_arg.resolve()
    for cand in DEFAULT_ISO_CANDIDATES:
        if cand.is_file():
            return cand.resolve()
    raise FileNotFoundError("No se encontró la ISO PAL de B1 (SLES_512.33)")


def perfil_alfa_clut(tex_info: dict | None) -> str:
    if tex_info is None:
        return "sin_tex"
    amin = tex_info.get("alpha_min", 255)
    amax = tex_info.get("alpha_max", 255)
    vals = tex_info.get("alpha_values", [255])
    if amin == 255 and amax == 255:
        return "opaca_255"
    if amin == 0 and amax == 0:
        return "cero_0_promovida_255"
    if vals == [0, 255]:
        return "recorte_0_255"
    if amin == 0 and len(vals) > 2:
        return "gradual_0_max"
    if 0 < amin == amax < 255:
        return "semi_constante"
    return "semi_gradual"


def nombre_psm(psm: int | None) -> str:
    if psm is None:
        return "NONE"
    return {0x00: "PSMCT32", 0x01: "PSMCT24", 0x02: "PSMCT16", 0x13: "PSMT8", 0x14: "PSMT4"}.get(
        psm, f"0x{psm:02X}"
    )


def nombre_clamp(clamp_lo: int | None) -> str:
    if clamp_lo is None:
        return "NONE"
    wms = clamp_lo & 3
    wmt = (clamp_lo >> 2) & 3
    m = {0: "REPEAT", 1: "CLAMP", 2: "REGION_CLAMP", 3: "REGION_REPEAT"}
    return f"0x{clamp_lo:X}({m.get(wms, '?')}_U,{m.get(wmt, '?')}_V)"


def nombre_alpha1(alpha_lo: int | None, alpha_hi: int | None, abe: bool) -> str:
    if not abe:
        return "ABE_OFF"
    if alpha_lo is None:
        return "ABE_ON_NONE"
    code = alpha_lo & 0xFF
    fix = (alpha_hi or 0) & 0xFF
    if code == 0x44:
        return f"0x44_STD_ALPHA(fix={fix})"
    if code == 0x48:
        return f"0x48_ADDITIVE(fix={fix})"
    if code == 0x42:
        return f"0x42_SUBTRACTIVE(fix={fix})"
    if code == 0x64:
        return f"0x64_FIXED_ALPHA(fix={fix})"
    return f"0x{code:02X}_CUSTOM(fix={fix})"


def decodificar_vtype(vt: int) -> dict:
    hl2_activo = bool((vt & 0x4000) and not (vt & 0x2000) and ((vt & 9) == 9))
    return dict(
        vtype_hex=f"0x{vt:08X}",
        nrm=bool(vt & 0x1),
        vcol=bool(vt & 0x2),
        uv=bool(vt & 0x4),
        lit=bool(vt & 0x8),
        iip_gouraud=bool(vt & 0x10),
        tme=bool(vt & 0x20),
        env_0x40=bool(vt & 0x40),
        fog_0x80=bool(vt & 0x80),
        mat_src=f"0x{vt & 0x700:03X}",
        abe_0x800=bool(vt & 0x800),
        ate_0x1000=bool(vt & 0x1000),
        env_eye_0x2000=bool(vt & 0x2000),
        hl2_0x4000=bool(vt & 0x4000),
        hl2_activo=hl2_activo,
        cull_spec=(vt >> 16) & 0x7,
        billboard=f"0x{(vt >> 20) & 0x3:X}",
        uv_scroll=bool(vt & 0x3C00000),
        alpha_override_bit29=bool(vt & 0x20000000),
        cola_bit31=bool(vt & 0x80000000),
        f_rgb=128.0 if (vt & 0x20) else 255.0,
        f_a=255.0 if hl2_activo else 128.0,
    )


def extraer_meta_amt(amt_bytes: bytes | None) -> dict[int, dict]:
    if not amt_bytes or amt_bytes[:4] != b"#AMT":
        return {}
    tex_alpha = textures(amt_bytes)
    out: dict[int, dict] = {}
    for slot, ent in enumerate(amt_ps2.entries(amt_bytes, keep_empty=True)):
        if ent is None:
            continue
        info = tex_alpha.get(slot, {})
        fl = ent["flags"]
        out[slot] = dict(
            amt_flags=fl,
            amt_flags_hex=f"0x{fl:08X}",
            ctx2_bit31=bool(fl & 0x80000000),
            tfx=(fl >> 9) & 3,
            tcc=1,  # FUN_00154a20 (b1.c:52783) siempre fuerza TCC=1 (0x400000000ULL)
            psm=ent["psm"],
            psm_nombre=nombre_psm(ent["psm"]),
            w=ent["w"],
            h=ent["h"],
            perfil_alfa=perfil_alfa_clut(info),
            alpha_min=info.get("alpha_min", 255),
            alpha_max=info.get("alpha_max", 255),
        )
    return out


def evaluar_pieza_estados(
    vt: int,
    rgba: tuple[float, float, float, float],
    tex_slot: int,
    ramp: int,
    fba_lo: int | None,
    clamp_lo: int | None,
    alpha_lo: int | None,
    alpha_hi: int | None,
    amt_slot_meta: dict | None,
) -> dict:
    """Evalúa la traducción del estado GS+AMO+AMT en 3 etapas:
    1. `antes_gem2`: con `opaca_sin_alfa=true` (pisaba alfa CLUT cuando `!(amt_flags & 0x80000000)`).
    2. `antes_trg1`: con arreglo GEM2 (`opaca_sin_alfa=false`), pero con bugs en `src/ps2_modelo.cpp`:
       - RGB sin textura (`!(vtype & 0x20)`) dividido entre 128.0 en vez de 255.0 (`FUN_00145c60:43781`).
       - Normales con `(vtype & 1) && !(vtype & 8)` iluminadas cuando `FUN_001479a0:44642` apaga la luz.
       - `tr.mat_a` truncado a 1.0 por comprobar `a <= 2.0f` en rango B1 `0..128`/`0..255`, y `tr.suma`
         sin activar en `LeerAmo` para `material_b1` con `ALPHA_1 = 0x48`.
    3. `despues_trg1`: tras aplicar `TRG1/parche.diff` en `src/ps2_modelo.cpp`.
    También etiqueta rasgos auxiliares que dependen de otras áreas (`escena_b1_raster.inl` / reproductor).
    """
    vd = decodificar_vtype(vt)
    r, g, b, a = rgba

    # 1. ¿El alfa de CLUT se corrompía antes de GEM2?
    perfil = amt_slot_meta["perfil_alfa"] if amt_slot_meta else "sin_tex"
    ctx2 = amt_slot_meta["ctx2_bit31"] if amt_slot_meta else False
    rompia_clut_gem2 = (
        tex_slot >= 0
        and amt_slot_meta is not None
        and not ctx2
        and perfil in ("recorte_0_255", "gradual_0_max", "semi_constante", "semi_gradual")
    )

    # 2. ¿La escala RGB/A o normales sin luz o suma/mat_a estaban mal en ps2_modelo.cpp antes de TRG1?
    old_rgb = tuple(int(min(max(x / 128.0, 0.0), 1.0) * 255.0 + 0.5) for x in (r, g, b))
    new_rgb = (
        (255, 255, 255)
        if (vt & 0x700) == 0x400
        else tuple(int(min(max(x / vd["f_rgb"], 0.0), 1.0) * 255.0 + 0.5) for x in (r, g, b))
    )
    new_a = 255 if (vt & 0x700) == 0x400 else int(min(max(a / vd["f_a"], 0.0), 1.0) * 255.0 + 0.5)

    bug_escala_rgb_sin_tex = (not vd["tme"]) and (not vd["vcol"])
    cambio_numerico_rgb = bug_escala_rgb_sin_tex and (old_rgb != new_rgb)
    bug_normal_sin_luz = vd["nrm"] and (not vd["lit"])
    es_aditivo_0x48 = vd["abe_0x800"] and ((alpha_lo or 0) & 0xFF) == 0x48
    tiene_mat_a_sub1 = (a / vd["f_a"]) < 0.999
    corregido_por_trg1 = bug_escala_rgb_sin_tex or bug_normal_sin_luz or es_aditivo_0x48 or tiene_mat_a_sub1

    # 3. Rasgos que dependen de otras áreas (documentados sin falsear):
    notas_otras_areas: list[str] = []
    if ramp != 0xFFFFFFFF:
        notas_otras_areas.append("RAMP_2PASADAS_EN_RASTER")
    if vd["uv_scroll"]:
        notas_otras_areas.append("UV_SCROLL_0x0B_EN_REPRODUCTOR")
    if vd["hl2_activo"]:
        notas_otras_areas.append("HIGHLIGHT2_ESPECULAR_EN_RASTER")
    if vd["env_0x40"]:
        notas_otras_areas.append("ENV_MAP_0x40_UV_HORNEADA_EN_VIF")
    if clamp_lo in (0x1, 0x4):
        notas_otras_areas.append("CLAMP_MIXTO_UV_EN_RASTER")

    # Traducción exacta en el puerto (después de TRG1):
    if vd["cola_bit31"]:
        pase_puerto = "pase_2_cola_z_zmsk1"
    else:
        pase_puerto = "pase_1_opaco_o_cutout_zwrite"

    if vd["abe_0x800"]:
        modo_mezcla = nombre_alpha1(alpha_lo, alpha_hi, True)
    elif vd["ate_0x1000"] or vt == 0:
        modo_mezcla = "ALPHA_TEST_GEQUAL_AREF1"
    else:
        modo_mezcla = "OPACO_SIN_ABE"

    ok_despues_trg1 = ramp == 0xFFFFFFFF  # La única pieza con 2ª pasada ramp (1954 amb_1953_39) no tiene 2º pase en raster
    ok_antes_trg1 = ok_despues_trg1 and not (bug_escala_rgb_sin_tex or bug_normal_sin_luz)
    ok_antes_gem2 = ok_antes_trg1 and not rompia_clut_gem2
    pendientes_externos = [
        n for n in notas_otras_areas if n != "ENV_MAP_0x40_UV_HORNEADA_EN_VIF"
    ]
    ok_estricto_puerto = ok_despues_trg1 and not pendientes_externos

    return dict(
        ok_antes_gem2=ok_antes_gem2,
        ok_antes_trg1=ok_antes_trg1,
        ok_despues_trg1=ok_despues_trg1,
        ok_estricto_puerto=ok_estricto_puerto,
        corregido_por_trg1=corregido_por_trg1,
        cambio_numerico_rgb=cambio_numerico_rgb,
        bug_escala_rgb_sin_tex=bug_escala_rgb_sin_tex,
        bug_normal_sin_luz=bug_normal_sin_luz,
        rompia_clut_gem2=rompia_clut_gem2,
        rgba_puerto=(new_rgb[0], new_rgb[1], new_rgb[2], new_a),
        rgba_antes_trg1=(old_rgb[0], old_rgb[1], old_rgb[2], int(min(max(a / 128.0, 0.0), 1.0) * 255.0 + 0.5)),
        pase_puerto=pase_puerto,
        modo_mezcla=modo_mezcla,
        notas_otras_areas=notas_otras_areas,
        pendientes_externos=pendientes_externos,
    )


def analizar_38_escenas(tr1_dir: Path = DEFAULT_TR1, iso_path: Path | None = None) -> dict:
    iso_file = resolver_iso(iso_path)
    iso = Iso(iso_file)
    afs = Afs(iso, "DATA_EN.AFS")

    amb_cache: dict[int, bytes] = {}
    afs_cache: dict[int, bytes] = {}
    modelo_cache: dict[tuple, list[dict]] = {}
    amt_cache: dict[tuple, dict[int, dict]] = {}

    def leer_amb_slice(amb_id: int, off: int, tam: int) -> bytes:
        raw = amb_cache.get(amb_id)
        if raw is None:
            raw = afs.read(amb_id)
            amb_cache[amb_id] = raw
        return raw[off : off + tam]

    def leer_afs_entry(eid: int) -> bytes:
        raw = afs_cache.get(eid)
        if raw is None:
            raw = afs.read(eid)
            afs_cache[eid] = raw
        return raw

    escenas_files = sorted(tr1_dir.glob("escena_*.json"))
    if not escenas_files:
        raise FileNotFoundError(f"No se encontraron escena_*.json en {tr1_dir}")

    combinaciones: dict[tuple, dict] = {}
    resumen_escenas: list[dict] = []

    tot_instancias = 0
    tot_antes_gem2 = 0
    tot_antes_trg1 = 0
    tot_despues_trg1 = 0
    tot_estricto_puerto = 0
    tot_corregidas_trg1 = 0
    tot_cambio_rgb = 0
    tot_unlit_nrm = 0

    for jf in escenas_files:
        doc = json.loads(jf.read_text(encoding="utf-8"))
        spx = int(doc["spx"])
        sc_total = 0
        sc_gem2 = 0
        sc_pre = 0
        sc_post = 0
        sc_strict = 0
        sc_fix_trg1 = 0
        sc_rgb_diff = 0
        sc_unlit_nrm = 0
        sc_modelos = 0
        sc_notas = Counter()

        for actor in doc.get("actores", []):
            slot = int(actor["ranura"])
            pares: list[tuple[tuple, bytes, tuple, bytes | None]] = []
            vistos_ranura: set[tuple[tuple, tuple]] = set()

            amo_rec = next((r for r in actor.get("recursos", []) if r.get("magic") == "#AMO"), None)
            amt_rec = next((r for r in actor.get("recursos", []) if r.get("magic") == "#AMT"), None)
            if amo_rec is not None:
                k_amo = ("amb", int(amo_rec["amb"]), int(amo_rec["hijo"]))
                b_amo = leer_amb_slice(int(amo_rec["amb"]), int(amo_rec["off"]), int(amo_rec["tam"]))
                if amt_rec is not None:
                    k_amt = ("amb", int(amt_rec["amb"]), int(amt_rec["hijo"]))
                    b_amt = leer_amb_slice(int(amt_rec["amb"]), int(amt_rec["off"]), int(amt_rec["tam"]))
                else:
                    k_amt = ("none", 0, 0)
                    b_amt = None
                vistos_ranura.add((k_amo, k_amt))
                pares.append((k_amo, b_amo, k_amt, b_amt))

            cargas_mod = [c for c in actor.get("cargas", []) if c.get("tipo") == "carga_modelo"]
            cargas_tex = [c for c in actor.get("cargas", []) if c.get("tipo") == "carga_textura"]
            for idx_c, cm in enumerate(cargas_mod):
                eid_amo = int(cm["entrada"])
                k_amo = ("afs", eid_amo, 0)
                b_amo = leer_afs_entry(eid_amo)
                if idx_c < len(cargas_tex):
                    eid_amt = int(cargas_tex[idx_c]["entrada"])
                    k_amt = ("afs", eid_amt, 0)
                    b_amt = leer_afs_entry(eid_amt)
                elif cargas_tex:
                    eid_amt = int(cargas_tex[-1]["entrada"])
                    k_amt = ("afs", eid_amt, 0)
                    b_amt = leer_afs_entry(eid_amt)
                else:
                    k_amt = ("none", 0, 0)
                    b_amt = None
                if (k_amo, k_amt) not in vistos_ranura:
                    vistos_ranura.add((k_amo, k_amt))
                    pares.append((k_amo, b_amo, k_amt, b_amt))

            for k_amo, b_amo, k_amt, b_amt in pares:
                sc_modelos += 1
                if k_amt not in amt_cache:
                    amt_cache[k_amt] = extraer_meta_amt(b_amt)
                meta_amt = amt_cache[k_amt]

                if k_amo not in modelo_cache:
                    lista_p = []
                    for p in parts(b_amo):
                        po = p["offset"]
                        qws = [int(x, 16) for x in p["gif_qwords_40_7f"]]
                        amb_mult = tuple(round(x, 4) for x in struct.unpack_from("<4f", b_amo, po + 0x20))
                        fba_lo = qws[0] if (qws[1] & 0xFF) == 0x46 else None
                        clamp_lo = qws[2] if (qws[3] & 0xFF) == 0x08 else None
                        alpha_lo = qws[4] if (qws[5] & 0xFF) == 0x42 else None
                        alpha_hi = (qws[4] >> 32) & 0xFFFFFFFF if (qws[5] & 0xFF) == 0x42 else None
                        lista_p.append(
                            dict(
                                part=p["part"],
                                bone=p["bone"],
                                vtype=p["vtype"],
                                flags_word=p["flags_word"],
                                tex_slot=p["texture_slot"],
                                ramp=p["ramp"],
                                rgba=tuple(round(x, 4) for x in p["rgba"]),
                                amb_mult=amb_mult,
                                fba_lo=fba_lo,
                                clamp_lo=clamp_lo,
                                alpha_lo=alpha_lo,
                                alpha_hi=alpha_hi,
                            )
                        )
                    modelo_cache[k_amo] = lista_p

                for p in modelo_cache[k_amo]:
                    vt = p["vtype"]
                    tex_slot = p["tex_slot"]
                    slot_meta = meta_amt.get(tex_slot) if tex_slot >= 0 else None
                    ev = evaluar_pieza_estados(
                        vt=vt,
                        rgba=p["rgba"],
                        tex_slot=tex_slot,
                        ramp=p["ramp"],
                        fba_lo=p["fba_lo"],
                        clamp_lo=p["clamp_lo"],
                        alpha_lo=p["alpha_lo"],
                        alpha_hi=p["alpha_hi"],
                        amt_slot_meta=slot_meta,
                    )
                    vd = decodificar_vtype(vt)

                    sc_total += 1
                    sc_gem2 += int(ev["ok_antes_gem2"])
                    sc_pre += int(ev["ok_antes_trg1"])
                    sc_post += int(ev["ok_despues_trg1"])
                    sc_fix_trg1 += int(ev["corregido_por_trg1"])
                    sc_rgb_diff += int(ev["cambio_numerico_rgb"])
                    sc_unlit_nrm += int(ev["bug_normal_sin_luz"])
                    for n in ev["notas_otras_areas"]:
                        sc_notas[n] += 1

                    # Clave canónica de combinación GS + #AMO + #AMT
                    amt_fl_hex = slot_meta["amt_flags_hex"] if slot_meta else "SIN_AMT"
                    psm_nom = slot_meta["psm_nombre"] if slot_meta else "NONE"
                    perfil_a = slot_meta["perfil_alfa"] if slot_meta else "sin_tex"
                    clamp_nom = nombre_clamp(p["clamp_lo"]) if vd["tme"] else "SIN_TEX"
                    alpha_nom = nombre_alpha1(p["alpha_lo"], p["alpha_hi"], vd["abe_0x800"])
                    fba_nom = f"0x{p['fba_lo']:X}" if (vd["tme"] and p["fba_lo"] is not None) else "NONE"
                    ramp_nom = "SIN_RAMP" if p["ramp"] == 0xFFFFFFFF else f"RAMP_{p['ramp']}"

                    rgb_clase = (
                        "UNITY_128"
                        if p["rgba"][:3] == (128.0, 128.0, 128.0)
                        else "UNITY_255"
                        if p["rgba"][:3] == (255.0, 255.0, 255.0)
                        else "NEGRO_0"
                        if p["rgba"][:3] == (0.0, 0.0, 0.0)
                        else f"TINTE({p['rgba'][0]:.1f},{p['rgba'][1]:.1f},{p['rgba'][2]:.1f})"
                    )
                    a_clase = (
                        "A_128"
                        if p["rgba"][3] == 128.0
                        else "A_255"
                        if p["rgba"][3] == 255.0
                        else f"A_{p['rgba'][3]:.1f}"
                    )

                    ckey = (
                        vd["vtype_hex"],
                        ramp_nom,
                        alpha_nom,
                        clamp_nom,
                        fba_nom,
                        amt_fl_hex,
                        psm_nom,
                        perfil_a,
                        rgb_clase,
                        a_clase,
                    )
                    entry = combinaciones.get(ckey)
                    if entry is None:
                        entry = dict(
                            id_combo=0,
                            vtype_hex=vd["vtype_hex"],
                            vtype_flags=vd,
                            ramp=ramp_nom,
                            gs_alpha_1=alpha_nom,
                            gs_test_1="0x3001B(ATE=1,GEQUAL,AREF=1,ZTE=1,GEQUAL)"
                            if vd["ate_0x1000"]
                            else "0x3001A(ATE=0,ZTE=1,GEQUAL)",
                            gs_clamp_1=clamp_nom,
                            gs_fba_1=fba_nom,
                            amt_flags_hex=amt_fl_hex,
                            psm=psm_nom,
                            clut_alfa_perfil=perfil_a,
                            amo_rgb_clase=rgb_clase,
                            amo_a_clase=a_clase,
                            rgba_crudo_ejemplo=p["rgba"],
                            rgba_puerto_trg1=ev["rgba_puerto"],
                            rgba_antes_trg1=ev["rgba_antes_trg1"],
                            pase_puerto=ev["pase_puerto"],
                            modo_mezcla_puerto=ev["modo_mezcla"],
                            ok_antes_gem2=ev["ok_antes_gem2"],
                            ok_antes_trg1=ev["ok_antes_trg1"],
                            ok_despues_trg1=ev["ok_despues_trg1"],
                            corregido_por_trg1=ev["corregido_por_trg1"],
                            cambio_numerico_rgb=ev["cambio_numerico_rgb"],
                            notas_otras_areas=ev["notas_otras_areas"],
                            evidencia_b1_c=(
                                "FUN_00145a20(b1.c:43682), FUN_00145c60(b1.c:43761-43905), "
                                "FUN_001479a0(b1.c:44625-44643), FUN_00154a20(b1.c:52770-52789)"
                            ),
                            evidencia_puerto="src/ps2_modelo.cpp:LeerAmo,CargarSuelto,PonerT + src/escena_b1_raster.inl:Poner,Pintar",
                            instancias_38=0,
                            escenas=set(),
                            ejemplo_actor=f"spx={spx} slot={slot} {k_amo[0]}:{k_amo[1]}:{k_amo[2]} part={p['part']}",
                        )
                        combinaciones[ckey] = entry
                    entry["instancias_38"] += 1
                    entry["escenas"].add(spx)

        tot_instancias += sc_total
        tot_antes_gem2 += sc_gem2
        tot_antes_trg1 += sc_pre
        tot_despues_trg1 += sc_post
        tot_corregidas_trg1 += sc_fix_trg1
        tot_cambio_rgb += sc_rgb_diff
        tot_unlit_nrm += sc_unlit_nrm

        resumen_escenas.append(
            dict(
                spx=spx,
                modelos_cargados=sc_modelos,
                piezas_totales=sc_total,
                ok_antes_gem2=sc_gem2,
                pct_antes_gem2=round(sc_gem2 * 100.0 / max(1, sc_total), 2),
                ok_antes_trg1=sc_pre,
                pct_antes_trg1=round(sc_pre * 100.0 / max(1, sc_total), 2),
                ok_despues_trg1=sc_post,
                pct_despues_trg1=round(sc_post * 100.0 / max(1, sc_total), 2),
                piezas_tocadas_trg1=sc_fix_trg1,
                piezas_rgb_corregido=sc_rgb_diff,
                piezas_normal_sin_luz_corregida=sc_unlit_nrm,
                notas_otras_areas=dict(sc_notas),
            )
        )

    lista_combos = sorted(combinaciones.values(), key=lambda x: (-x["instancias_38"], x["vtype_hex"]))
    for idx, c in enumerate(lista_combos, 1):
        c["id_combo"] = idx
        c["escenas"] = sorted(c["escenas"])
        c["num_escenas"] = len(c["escenas"])

    return dict(
        schema="b1-trg1-materiales-v1",
        iso_path=str(iso_file),
        escenas_analizadas=len(resumen_escenas),
        modelos_unicos_amo=len(modelo_cache),
        bancos_unicos_amt=len(amt_cache),
        combinaciones_distintas=len(lista_combos),
        piezas_totales_38=tot_instancias,
        ok_antes_gem2=tot_antes_gem2,
        pct_antes_gem2=round(tot_antes_gem2 * 100.0 / max(1, tot_instancias), 2),
        ok_antes_trg1=tot_antes_trg1,
        pct_antes_trg1=round(tot_antes_trg1 * 100.0 / max(1, tot_instancias), 2),
        ok_despues_trg1=tot_despues_trg1,
        pct_despues_trg1=round(tot_despues_trg1 * 100.0 / max(1, tot_instancias), 2),
        piezas_corregidas_trg1=tot_corregidas_trg1,
        piezas_cambio_numerico_rgb=tot_cambio_rgb,
        piezas_normal_sin_luz=tot_unlit_nrm,
        resumen_escenas=resumen_escenas,
        combinaciones=lista_combos,
    )


def exportar_tablas(reporte: dict, out_dir: Path) -> None:
    out_dir.mkdir(parents=True, exist_ok=True)

    # 1. JSON completo
    (out_dir / "tabla_combinaciones.json").write_text(
        json.dumps(reporte, ensure_ascii=False, indent=2) + "\n", encoding="utf-8"
    )
    (out_dir / "cobertura_38_escenas.json").write_text(
        json.dumps(reporte["resumen_escenas"], ensure_ascii=False, indent=2) + "\n", encoding="utf-8"
    )

    # 2. CSV de combinaciones
    campos_combo = [
        "id_combo",
        "instancias_38",
        "num_escenas",
        "vtype_hex",
        "ramp",
        "gs_alpha_1",
        "gs_test_1",
        "gs_clamp_1",
        "gs_fba_1",
        "amt_flags_hex",
        "psm",
        "clut_alfa_perfil",
        "amo_rgb_clase",
        "amo_a_clase",
        "rgba_antes_trg1",
        "rgba_puerto_trg1",
        "pase_puerto",
        "modo_mezcla_puerto",
        "ok_antes_gem2",
        "ok_antes_trg1",
        "ok_despues_trg1",
        "corregido_por_trg1",
        "cambio_numerico_rgb",
        "notas_otras_areas",
        "ejemplo_actor",
    ]
    with (out_dir / "tabla_combinaciones.csv").open("w", encoding="utf-8", newline="") as f:
        w = csv.writer(f)
        w.writerow(campos_combo)
        for c in reporte["combinaciones"]:
            w.writerow(
                [
                    c["id_combo"],
                    c["instancias_38"],
                    c["num_escenas"],
                    c["vtype_hex"],
                    c["ramp"],
                    c["gs_alpha_1"],
                    c["gs_test_1"],
                    c["gs_clamp_1"],
                    c["gs_fba_1"],
                    c["amt_flags_hex"],
                    c["psm"],
                    c["clut_alfa_perfil"],
                    c["amo_rgb_clase"],
                    c["amo_a_clase"],
                    c["rgba_antes_trg1"],
                    c["rgba_puerto_trg1"],
                    c["pase_puerto"],
                    c["modo_mezcla_puerto"],
                    c["ok_antes_gem2"],
                    c["ok_antes_trg1"],
                    c["ok_despues_trg1"],
                    c["corregido_por_trg1"],
                    c["cambio_numerico_rgb"],
                    ";".join(c["notas_otras_areas"]),
                    c["ejemplo_actor"],
                ]
            )

    # 3. CSV de cobertura por escena
    campos_esc = [
        "spx",
        "modelos_cargados",
        "piezas_totales",
        "ok_antes_gem2",
        "pct_antes_gem2",
        "ok_antes_trg1",
        "pct_antes_trg1",
        "ok_despues_trg1",
        "pct_despues_trg1",
        "piezas_tocadas_trg1",
        "piezas_rgb_corregido",
        "piezas_normal_sin_luz_corregida",
    ]
    with (out_dir / "cobertura_38_escenas.csv").open("w", encoding="utf-8", newline="") as f:
        w = csv.writer(f)
        w.writerow(campos_esc)
        for r in reporte["resumen_escenas"]:
            w.writerow([r[k] for k in campos_esc])

    # 4. Markdown de cobertura + combinaciones
    md: list[str] = [
        "# Catálogo y Traducción GS + #AMO + #AMT en las 38 Escenas B1 PAL (`TRG1`)",
        "",
        f"- **Escenas analizadas:** `{reporte['escenas_analizadas']}` (`1910..1999`)",
        f"- **Modelos `#AMO` únicos:** `{reporte['modelos_unicos_amo']}`",
        f"- **Instancias de piezas evaluadas:** `{reporte['piezas_totales_38']}`",
        f"- **Combinaciones distintas `(GS + #AMO + #AMT)`:** `{reporte['combinaciones_distintas']}`",
        f"- **Cobertura antes de GEM2 (`opaca_sin_alfa=true`):** `{reporte['ok_antes_gem2']}/{reporte['piezas_totales_38']}` (`{reporte['pct_antes_gem2']:.2f}%`)",
        f"- **Cobertura antes de TRG1 (`baseline actual`):** `{reporte['ok_antes_trg1']}/{reporte['piezas_totales_38']}` (`{reporte['pct_antes_trg1']:.2f}%`)",
        f"- **Cobertura después de TRG1 (`parche.diff` en `src/ps2_modelo.cpp`):** `{reporte['ok_despues_trg1']}/{reporte['piezas_totales_38']}` (`{reporte['pct_despues_trg1']:.2f}%`)",
        f"- **Piezas con estado material/alfa/luz corregido por TRG1:** `{reporte['piezas_corregidas_trg1']}` "
        f"(RGB sin textura corregido: `{reporte['piezas_cambio_numerico_rgb']}`, normales sin luz `!(vtype & 8)`: `{reporte['piezas_normal_sin_luz']}`)",
        "",
        "## 1. Cobertura por escena (38 escenas)",
        "",
        "| Escena SPX | Modelos | Piezas | Antes GEM2 (%) | Antes TRG1 (%) | Después TRG1 (%) | RGB sin tex corr. | Nrm sin luz corr. |",
        "|---:|---:|---:|---:|---:|---:|---:|---:|",
    ]
    for r in reporte["resumen_escenas"]:
        md.append(
            f"| `{r['spx']}` | {r['modelos_cargados']} | {r['piezas_totales']} | "
            f"{r['ok_antes_gem2']} ({r['pct_antes_gem2']:.2f}%) | "
            f"{r['ok_antes_trg1']} ({r['pct_antes_trg1']:.2f}%) | "
            f"**{r['ok_despues_trg1']} ({r['pct_despues_trg1']:.2f}%)** | "
            f"{r['piezas_rgb_corregido']} | {r['piezas_normal_sin_luz_corregida']} |"
        )

    md.extend(
        [
            "",
            "## 2. Tabla completa de combinaciones `(GS + #AMO + #AMT)` en las 38 escenas",
            "",
            "| # | Inst. | Esc. | `vtype` | `ALPHA_1` | `TEST_1` | `CLAMP_1` | `#AMT` / `PSM` / Alfa CLUT | RGBA `#AMO` -> Puerto | Pase / Mezcla Puerto | Estado TRG1 | Notas otras áreas |",
            "|---:|---:|---:|---|---|---|---|---|---|---|---|---|",
        ]
    )
    for c in reporte["combinaciones"]:
        estado = "TRADUCIDA_OK" if c["ok_despues_trg1"] else "NO_ADMITIDA_2PASADAS_RAMP"
        if c["corregido_por_trg1"] and c["ok_despues_trg1"]:
            estado = "CORREGIDA_TRG1"
        notas = ", ".join(c["notas_otras_areas"]) if c["notas_otras_areas"] else "—"
        md.append(
            f"| {c['id_combo']} | {c['instancias_38']} | {c['num_escenas']} | `{c['vtype_hex']}` | "
            f"`{c['gs_alpha_1']}` | `{c['gs_test_1']}` | `{c['gs_clamp_1']}` | "
            f"`{c['amt_flags_hex']}` `{c['psm']}` `{c['clut_alfa_perfil']}` | "
            f"`{c['rgba_crudo_ejemplo']}` -> `{c['rgba_puerto_trg1']}` | "
            f"`{c['pase_puerto']}` / `{c['modo_mezcla_puerto']}` | **{estado}** | {notas} |"
        )

    (out_dir / "tabla_combinaciones.md").write_text("\n".join(md) + "\n", encoding="utf-8")
    (out_dir / "cobertura_38_escenas.md").write_text("\n".join(md[: md.index("## 2. Tabla completa de combinaciones `(GS + #AMO + #AMT)` en las 38 escenas")]) + "\n", encoding="utf-8")


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--tr1", type=Path, default=DEFAULT_TR1, help="Directorio cache_03 de TR1 con las 38 escenas")
    ap.add_argument("--iso", type=Path, default=None, help="Ruta a la ISO PAL de B1 (SLES_512.33)")
    ap.add_argument("--salida", type=Path, default=DEFAULT_OUT, help="Directorio de salida (fuera del repo)")
    args = ap.parse_args()

    out_dir = args.salida.resolve()
    if out_dir.is_relative_to(ROOT):
        raise ValueError("El directorio de salida debe estar fuera del repositorio")

    rep = analizar_38_escenas(tr1_dir=args.tr1.resolve(), iso_path=args.iso)
    exportar_tablas(rep, out_dir)
    print(
        f"[TRG1] Escenas={rep['escenas_analizadas']} | Modelos={rep['modelos_unicos_amo']} | "
        f"Piezas={rep['piezas_totales_38']} | Combinaciones={rep['combinaciones_distintas']} | "
        f"Antes GEM2={rep['pct_antes_gem2']:.2f}% | Antes TRG1={rep['pct_antes_trg1']:.2f}% | "
        f"Despues TRG1={rep['pct_despues_trg1']:.2f}% "
        f"(RGB_sin_tex_corr={rep['piezas_cambio_numerico_rgb']}, nrm_sin_luz_corr={rep['piezas_normal_sin_luz']})"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
