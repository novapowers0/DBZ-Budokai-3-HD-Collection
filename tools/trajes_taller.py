r"""Taller de trajes sin arte (TRAJES_ALT): de una idea a un zip para Nova's Mods con el mismo camino siempre.

Un traje es una carpeta con traje.toml (solo datos): modelos nativos por forma (`juego:<fid>`), y encima recolor
([[traje.colores]], colores.py), pintura 3D ([[traje.capa]]) y volumen ([[traje.forma]]) de trajes_pintados.py.

  python tools\trajes_taller.py nuevo  CARPETA --personaje 7 --nombre "Vegeta - X"   plantilla con las formas del personaje
  python tools\trajes_taller.py zonas  FID                                           texturas por zona (torso, pantalon...)
  python tools\trajes_taller.py vista  CARPETA [--salida X.png]                      frente/perfil/espalda + cada forma
  python tools\trajes_taller.py comparar CARPETA [--salida X.png]                    nativo vs traje (frente y espalda)
  python tools\trajes_taller.py instalar CARPETA [--copia smoke_a]                   copia el mod y monta el roster
  python tools\trajes_taller.py probar CARPETA [--copia smoke_a] [--seg 150]         combate + todas las formas (pruebas.py)
  python tools\trajes_taller.py empaquetar CARPETA [--destino DIR]                   zip + linea para catalogo.toml (NO sube)

Las vistas usan el data_cmn de la copia opus (o --juego). Temporales en D:\tmp\trajes_taller.
"""
import argparse
import hashlib
import json
import os
import shutil
import subprocess
import sys
import tempfile
import tomllib
import zipfile
from pathlib import Path

R = Path(__file__).resolve().parents[1]
MC = R / "mod center hd"
sys.path[:0] = [str(MC / "cac"), str(MC)]
TMP = Path(os.environ.get("DBZ3_TMP") or r"D:\tmp\trajes_taller")
JUEGO = r"D:\DBZ3HD\opus"


def _vh():
    sys.argv = sys.argv[:1]   # vista_heroe lee argv al importarse en algunos caminos
    import vista_heroe as vh
    return vh


def _afs(juego):
    TMP.mkdir(parents=True, exist_ok=True)
    us = str(Path(juego) / "us") if juego else None
    return _vh().abrir_afs(us, tempfile.mkdtemp(prefix="afs_", dir=TMP), juego)


def _toml(carpeta):
    return tomllib.load(open(Path(carpeta) / "traje.toml", "rb"))["traje"]


def _modelo(afs, c, i):
    """bin de la forma i del traje, como lo monta roster_build (colores por forma + capas + formas)."""
    import colores
    import trajes_pintados as tp
    rel = c["modelos"][i]
    hd = afs.entry(int(str(rel)[6:]))
    regs = [{k: v for k, v in x.items() if k != "modelo"} for x in c.get("colores", []) if x.get("modelo", i) == i]
    if regs:
        hd, _ = colores.recolor_regiones(hd, regs)
    elif "tono" in c:
        hd, _ = colores.retint_modelo(hd, float(c["tono"]))
    if (c.get("capa") or c.get("forma")) and i in c.get("pintura_modelos", range(len(c["modelos"]))):
        hd = tp.traje(hd, c.get("capa", []), c.get("forma", []))
    return hd


def _formas_propias(c):
    """indices de formas con modelo distinto y retocado (las que vale la pena mirar)."""
    vistos, out = set(), []
    for i, rel in enumerate(c["modelos"]):
        toca = (c.get("prenda") and i in c.get("prendas_modelos", range(len(c["modelos"])))) or \
            any(x.get("modelo", i) == i for x in c.get("colores", [])) or \
            ((c.get("capa") or c.get("forma")) and i in c.get("pintura_modelos", range(len(c["modelos"]))))
        if toca and rel not in vistos:
            vistos.add(rel)
            out.append(i)
    return out


def cmd_nuevo(a):
    import roster_build as rb
    d = Path(a.carpeta)
    if (d / "traje.toml").exists():
        sys.exit("ya existe %s" % (d / "traje.toml"))
    row = rb.IDS[a.personaje]
    mpc = int(row.get("models_per_costume") or 1)
    modelos = []
    for donante, forma in row.get("form_models") or [[a.personaje, 0]]:
        dr = rb.IDS.get(donante) or rb.DB.get("form_ids", {}).get(str(donante)) or row
        lista = dr.get("models") or []
        m2 = int(dr.get("models_per_costume") or 1)
        modelos.append("juego:%d" % lista[min(a.traje * m2 + min(forma, m2 - 1), len(lista) - 1)])
    d.mkdir(parents=True, exist_ok=True)
    (d / "traje.toml").write_text('''# %s. Sin arte: retoca los modelos del juego de quien lo instala.
# Formas de %s (una entrada por forma; las de otro ID van tal cual): %s
[traje]
personaje = %d
nombre = "%s"
modelos = [%s]
# pintura_modelos = [0, 1]      # formas que llevan [[traje.capa]]/[[traje.forma]] (por defecto todas)

# [[traje.colores]]             # recolor por textura (colores.py): textura, rango, tono | tono_fijo, sat, val, caja, modelo
# [[traje.capa]]                # pintura 3D (trajes_pintados.py TIPOS): zona, tipo, color, v0/v1, x0/x1, lado...
# [[traje.forma]]               # volumen (trajes_pintados.py FORMAS): holgura, manga, faldon, cuello
''' % (a.nombre, row["name"], row.get("form_models"), a.personaje, a.nombre, ", ".join('"%s"' % m for m in modelos)),
                                encoding="utf-8")
    (d / "manifest.txt").write_text("name=Traje: %s\nversion=1.0\n" % a.nombre, encoding="utf-8")
    print(d / "traje.toml")


def cmd_zonas(a):
    import numpy as np
    import trajes_pintados as tp
    vh = _vh()
    m = vh.mr.Model(_afs(a.juego).entry(a.fid))
    P, _ = m.posed()
    if a.draws:
        from injertar_pelo import triangulos_por_draw
        ids = np.array([d for d, _ in triangulos_por_draw(m)])
        for j, d in enumerate(m.table.draws):
            ts = m.tris[ids == j]
            if not len(ts):
                continue
            pos = P[np.unique(ts)]
            mat = m.mats[d["material"]]
            print("draw %2d %-20s prim %s tex %2d rampa %2d tris %4d   %s .. %s" %
                  (j, d["label"], d["prim"], mat["tex"], mat["shader"], len(ts),
                   pos.min(0).round(2), pos.max(0).round(2)))
        return
    z = tp.zonas(m, P)
    tex = np.array([mm["tex"] for mm in [m.mats[k] for k in m.tri_mat]])
    for k, v in z.items():
        for t in (v if isinstance(v, list) else [v]):
            c = P[m.tris[tex == t]].mean(1)
            print("%-9s tex %2d  %dx%d  tris %4d  y %.1f..%.1f  |x| %.1f" % (k, t, m.tex[t].shape[1], m.tex[t].shape[0],
                                                                          len(c), c[:, 1].min(), c[:, 1].max(), np.abs(c[:, 0]).max()))


def _tiras(afs, c, idx, size=384):
    vh = _vh()
    if "prenda" in c:
        import roster_build as rb
        xv = rb.import_traje_xv2()
        formas = xv.formas_receta(c, rb.IDS[c["personaje"]], rb.IDS, rb.DB.get("form_ids", {}))
        with xv.Fuente() as f:
            cache, out = {}, []
            for i in idx:
                key, nat = rb.preparar_forma_traje(c, None, c["modelos"], i, c["modelos"][i], afs, None,
                                                    c["nombre"], cache, (xv, f) if i in formas else None)
                out.append(vh.tira(vh.mr.Model(cache[key] if key is not None else afs.entry(nat)), size, 4))
            return out
    return [vh.tira(vh.mr.Model(_modelo(afs, c, i)), size, 4) for i in idx]


def cmd_vista(a):
    from PIL import Image
    c = _toml(a.carpeta)
    if a.forma is not None and not 0 <= a.forma < len(c["modelos"]):
        raise SystemExit("índice de forma fuera de la receta")
    afs = _afs(a.juego)
    idx = list(range(len(c["modelos"]))) if a.todas else (_formas_propias(c) or [0])
    if a.forma is not None:
        idx = [a.forma] + [i for i in idx if i != a.forma]
    ts = _tiras(afs, c, idx)
    w = ts[0].width // 4
    partes = [ts[0].crop((k * w, 0, (k + 1) * w, ts[0].height)) for k in (0, 3 if a.perfil == "izquierdo" else 1, 2)] + \
             [t.crop((0, 0, w, t.height)) for t in ts[1:]]
    out = Image.new("RGB", (w * len(partes), ts[0].height), "#c9cfd7")
    for i, p in enumerate(partes):
        out.paste(p, (w * i, 0), p.getchannel("A"))
    dst = a.salida or str(TMP / (Path(a.carpeta).name + "_vista.png"))
    out.save(dst)
    print(dst, "formas", idx)


def cmd_comparar(a):
    from PIL import Image
    vh = _vh()
    c = _toml(a.carpeta)
    afs = _afs(a.juego)
    nat = vh.tira(vh.mr.Model(afs.entry(int(str(c["modelos"][0])[6:]))), 384, 4)
    nue = _tiras(afs, c, [0])[0]
    w = nat.width // 4
    out = Image.new("RGB", (w * 4, nat.height), "white")
    for i, (src, k) in enumerate(((nat, 0), (nat, 2), (nue, 0), (nue, 2))):
        out.paste(src.crop((w * k, 0, w * (k + 1), nat.height)), (w * i, 0))
    dst = a.salida or str(TMP / (Path(a.carpeta).name + "_comparar.png"))
    out.save(dst)
    print(dst, "(nativo frente/espalda | traje frente/espalda)")


def cmd_instalar(a):
    src = Path(a.carpeta)
    dst = Path(r"D:\DBZ3HD") / a.copia / "mods" / src.name
    if dst.exists():
        import time
        respaldo = Path(r"D:\_PARA_BORRAR_CLAUDE") / ("taller_" + a.copia) / ("%s_%d" % (src.name, time.time()))
        respaldo.parent.mkdir(parents=True, exist_ok=True)
        shutil.move(str(dst), str(respaldo))   # nunca se borra: la instalacion anterior se aparta
    shutil.copytree(src, dst)
    r = subprocess.run([sys.executable, str(MC / "roster_build.py"), "construir", "--mods", str(dst.parent)],
                       capture_output=True, text=True, encoding="utf-8", errors="replace")
    lineas = [x for x in r.stdout.splitlines() if src.name in x or "!!" in x or "traje extra" in x and _toml(src)["nombre"] in x]
    print("\n".join(lineas[-6:]) or r.stdout[-800:])
    if r.returncode:
        sys.exit("roster_build fallo (%d): %s" % (r.returncode, r.stderr[-1500:]))
    if _toml(src).get("prenda"):
        roster = dst.parent / "_roster" / "roster.toml"
        if not roster.is_file() or ("(mod %s)" % src.name) not in roster.read_text(encoding="utf-8"):
            sys.exit("el traje no se ha montado; consulta los avisos de arriba")


def cmd_probar(a):
    import roster_build as rb
    c = _toml(a.carpeta)
    cid = int(c["personaje"])
    row = rb.IDS[cid]
    nat = row.get("costumes") or max(1, len(row.get("models") or []) // max(1, int(row.get("models_per_costume") or 1)))
    propias = [i for i in _formas_propias(c) if i > 0]
    if c.get("prenda"):
        propias = [i for i in c.get("prendas_modelos", range(len(c["modelos"]))) if i > 0]
    min_formas = min(len(propias), 3)
    obligatorias = a.formas_obligatorias
    auto = a.auto
    if a.inicio is not None:
        if not 0 < a.inicio < len(c["modelos"]):
            sys.exit("forma inicial fuera de la receta")
        min_formas = 0
    elif c.get("prenda") and propias:
        # Majin de Vegeta (índice 4) no se activa con P+K+G, se prueba aparte.
        cadena = [i for i in propias if not (cid == 7 and i == 4)]
        obligatorias = obligatorias or ",".join(map(str, cadena))
        min_formas = len(cadena)
        auto = True
    cmd = [sys.executable, str(R / "tools" / "pruebas.py"), "correr", a.copia, "cac_traje",
           "--par", "mod=" + Path(a.carpeta).name, "--par", "cid=%d" % cid, "--par", "seg=%d" % a.seg,
           "--par", "trajes_nativos=%d" % nat, "--par", "formas_min=%d" % min_formas,
           "--env", "DBZ3_TEST_FORMAS_FORCE=1"]
    if obligatorias:
        cmd += ["--par", "formas_obligatorias=" + obligatorias]
    if a.inicio is not None:
        cmd += ["--par", f"inicio={a.inicio}"]
    if auto:
        cmd += ["--par", "auto=1"]
    print(" ".join(cmd), flush=True)
    sys.exit(subprocess.run(cmd).returncode)


def cmd_empaquetar(a):
    src = Path(a.carpeta)
    c = _toml(src)
    if "prenda" in c:
        sys.exit("NO: un traje con prendas XV2 es de uso local y no se empaqueta, ni como receta")
    for f in src.rglob("*"):
        if f.suffix.lower() in (".bin", ".amb", ".amo", ".dds", ".png", ".afs"):
            sys.exit("NO: %s es arte (un traje del taller solo lleva datos)" % f)
    dest = Path(a.destino)
    dest.mkdir(parents=True, exist_ok=True)
    z = dest / (src.name + ".zip")
    with zipfile.ZipFile(z, "w", zipfile.ZIP_DEFLATED) as zf:
        for f in sorted(src.rglob("*")):
            if f.is_file():
                zf.write(f, "%s/%s" % (src.name, f.relative_to(src).as_posix()))
    sha = hashlib.sha256(z.read_bytes()).hexdigest()
    print('''[[mod]]
id = "%s"
version = "1.0"
tipo = "traje"
archivo = "mods/nuevos/%s"
size = %d
sha256 = "%s"
nombre_es = "Traje: %s"
descripcion_es = "Traje extra con los modelos de tu propio juego (no trae arte)."''' % (src.name, z.name, z.stat().st_size, sha, c["nombre"]))
    print("# zip en", z, "(subirlo a Nova's Mods y anadir esta entrada a catalogo.toml SOLO con el visto bueno)")


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--juego", default=JUEGO)
    sub = ap.add_subparsers(dest="cmd", required=True)
    s = sub.add_parser("nuevo"); s.add_argument("carpeta"); s.add_argument("--personaje", type=int, required=True)
    s.add_argument("--nombre", required=True); s.add_argument("--traje", type=int, default=0)
    s = sub.add_parser("zonas"); s.add_argument("fid", type=int)
    s.add_argument("--draws", action="store_true", help="mostrar índices de draw y rampas para oculta de XV2")
    for n in ("vista", "comparar"):
        s = sub.add_parser(n); s.add_argument("carpeta"); s.add_argument("--salida")
        if n == "vista":
            s.add_argument("--todas", action="store_true", help="incluye también formas repetidas o de serie")
            s.add_argument("--forma", type=int, help="índice de forma para las tres vistas principales")
            s.add_argument("--perfil", choices=("derecho", "izquierdo"), default="derecho")
    s = sub.add_parser("instalar"); s.add_argument("carpeta"); s.add_argument("--copia", default="smoke_a")
    s = sub.add_parser("probar"); s.add_argument("carpeta"); s.add_argument("--copia", default="smoke_a")
    s.add_argument("--seg", type=int, default=150)
    s.add_argument("--formas-obligatorias", help="índices que deben alcanzarse (separados por coma)")
    s.add_argument("--inicio", "--forma-inicial", type=int, help="forma inicial; comprueba la solicitud en combate")
    s.add_argument("--auto", action="store_true", help="usa la secuencia automática de cambio en pruebas.py")
    s = sub.add_parser("empaquetar"); s.add_argument("carpeta")
    s.add_argument("--destino", default=r"E:\DBZ3HD_trabajo\fabrica\TRAJES_ALT\zips")
    a = ap.parse_args()
    globals()["cmd_" + a.cmd](a)


if __name__ == "__main__":
    main()
