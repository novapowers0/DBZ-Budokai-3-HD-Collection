# -*- coding: utf-8 -*-
r"""KIT2: prepara y comprueba las 2 pruebas del Kit para 1.5.7.2 (sin juego en la parte de construir).

  python tools/kit_prueba_1572.py construir [--salida DIR]   mods kit1572_golpe y kit1572_traje con el codigo del Kit
  python tools/kit_prueba_1572.py instalar COPIA              copia los mods a D:\DBZ3HD\COPIA\mods y monta el roster
  python tools/kit_prueba_1572.py verificar COPIA             (a) lee logs/combate_golpes.csv de la copia: el 0x200 quita vida
Escenarios: docs/14_frentes/escenarios_pruebas/kit1572/*.toml (pruebas.py correr COPIA <toml>).
"""
import argparse
import csv
import os
import shutil
import subprocess
import sys
import tempfile

R = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
H = os.path.join(R, "mod center hd")
BASE = os.environ.get("DBZ3_COPIAS", r"D:\DBZ3HD")
MOD_GOLPE, MOD_TRAJE = "kit1572_golpe", "kit1572_traje"
# Goku 0x200 (punetazo) <- patada 0x217 de Vegeta, re-temporizada a la duracion del original (26) para que el
# contacto caiga cerca de las marcas de golpe del destino (fotogramas 8 y 11)
RECETA = {"destino": {"personaje": 0, "codigo": 0x200}, "fuente": {"personaje": 7, "codigo": 0x217}, "duracion": 26}
TRAJE_FORMAS = [270, 271, 264, 273, 273, 269]   # modelos del juego (los del mod kit11c_goku_traje_distinto)


def _kit():
    sys.path[:0] = [H, os.path.join(R, "awo_tools")]


def construir(salida):
    _kit()
    import biblioteca_anim as ba
    from kit import traje
    os.makedirs(salida, exist_ok=True)
    for m in (MOD_GOLPE, MOD_TRAJE):
        if os.path.exists(os.path.join(salida, m)):
            raise SystemExit("ya existe %s: elige otra --salida (no se borra nada)" % os.path.join(salida, m))
    av = ba.validar_receta(RECETA)
    if any(a.startswith("ERROR") for a in av):
        raise SystemExit("\n".join(av))
    res = ba.aplicar_receta(RECETA, os.path.join(salida, MOD_GOLPE))
    print("golpe:", res["informe"], av)
    traje.escribir(salida, MOD_TRAJE, 0, "Kit 1572", ["juego:%d" % n for n in TRAJE_FORMAS])
    print("traje:", os.path.join(salida, MOD_TRAJE))
    return salida


def instalar(copia):
    dest = os.path.join(BASE, copia)
    if not os.path.isdir(os.path.join(dest, "mods")):
        raise SystemExit("la copia no existe: %s" % dest)
    tmp = tempfile.mkdtemp(prefix="kit1572_")
    construir(tmp)
    for m in (MOD_GOLPE, MOD_TRAJE):
        d = os.path.join(dest, "mods", m)
        if os.path.exists(d):   # nunca borrar: se aparta
            os.makedirs(os.path.join(dest, "mods_respaldo"), exist_ok=True)
            shutil.move(d, os.path.join(dest, "mods_respaldo", "%s_%d" % (m, int(os.path.getmtime(d)))))
        shutil.copytree(os.path.join(tmp, m), d)
    rb = os.path.join(dest, "mod center hd", "roster_build.py")
    rb = rb if os.path.isfile(rb) else os.path.join(H, "roster_build.py")
    r = subprocess.run([sys.executable, rb, "construir", "--mods", os.path.join(dest, "mods")], cwd=dest,
                       capture_output=True, text=True, errors="replace", timeout=900)
    if r.returncode:
        raise SystemExit("roster_build fallo: %s" % (r.stderr or r.stdout)[-400:])
    ros = os.path.join(dest, "mods", "_roster", "roster.toml")
    if MOD_TRAJE not in open(ros, encoding="utf-8", errors="replace").read():
        raise SystemExit("el roster no incluye %s" % MOD_TRAJE)
    print("instalado en", dest)


def verificar(copia, ruta=None):
    """PASS si hay un golpe del lado 1 (Goku) con codigo 200 que baja la vida de la victima."""
    ruta = ruta or os.path.join(BASE, copia, "logs", "combate_golpes.csv")
    if not os.path.isfile(ruta):
        raise SystemExit("FAIL: no existe %s (¿corrio el escenario con DBZ3_COMBATE_SONDA=1?)" % ruta)
    n = 0
    with open(ruta, encoding="utf-8", errors="replace", newline="") as fh:
        for f in csv.DictReader(fh):
            if f["tipo"] == "ventana" or f["atacante"] != "1" or f["codigo"].upper().lstrip("0") != "200":
                continue
            n += 1
            try:
                if float(f["vida_antes"]) > float(f["vida_despues"]):
                    print("PASS: golpe 0x200 quita %.0f de vida (cuadro %s)" % (
                        float(f["vida_antes"]) - float(f["vida_despues"]), f["cuadro"]))
                    return 0
            except ValueError:
                pass
    print("FAIL: %d golpes 0x200 del lado 1, ninguno baja la vida" % n)
    return 1


def _autoprueba():
    d = tempfile.mkdtemp(prefix="kit1572_t_")
    p = os.path.join(d, "g.csv")
    cab = "cuadro,tipo,victima,atacante,id_atacante,codigo,cuadro_anim,props,hr,dano_hr,vida_antes,vida_despues\n"
    open(p, "w").write(cab + "5,golpe,1,1,0,200,8,0000,0,0,3000,2970\n")
    assert verificar("x", p) == 0
    open(p, "w").write(cab + "5,golpe,1,1,0,200,8,0000,0,0,3000,3000\n6,ventana,1,1,0,200,,,,,,\n")
    assert verificar("x", p) == 1
    print("autoprueba OK")


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("accion", choices=["construir", "instalar", "verificar", "autoprueba"])
    ap.add_argument("copia", nargs="?", default="smoke_a")
    ap.add_argument("--salida", default=os.path.join(tempfile.gettempdir(), "kit1572"))
    a = ap.parse_args()
    if a.accion == "construir":
        construir(a.salida)
    elif a.accion == "instalar":
        instalar(a.copia)
    elif a.accion == "autoprueba":
        _autoprueba()
    else:
        sys.exit(verificar(a.copia))
