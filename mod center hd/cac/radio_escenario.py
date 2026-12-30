"""Render fijo de un escenario de B3 HD para Radio. Lee la instalación del jugador."""

import argparse
import os
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import escenarios_convertir as ec


# Cámara a pie de pista. Entrada #AMB y encuadre por escenario, sin datos/arte del juego.
CAMARAS = {
    46: ((0.15, 0.21, -0.65), (0.25, 0.10, 0.65)),  # Torneo Mundial
    54: ((-0.18, 0.20, -0.76), (0.15, 0.08, 0.68)),  # Mundo de Kaiyoshin
    60: ((0.05, 0.24, -0.78), (0.15, 0.08, 0.57)),   # Namek
}


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--juego", type=Path, required=True)  # interfaz común del visor
    ap.add_argument("--us", type=Path, required=True, help="Carpeta us o eu montada")
    ap.add_argument("--entrada", type=int, choices=CAMARAS, required=True)
    ap.add_argument("--destino", type=Path, required=True)
    a = ap.parse_args()
    b = ec.entrada_afs(a.us / "data_cmn.afs", a.entrada)
    if b.startswith(b"\x0f\xf5\x12\xee"):
        b = ec.lzx(b, False)
    if not b.startswith(b"#AMB"):
        raise ValueError("Falta el contenedor #AMB del escenario")
    inicio, tam, *_ = ec.hijos_amb(b, ">")[0]
    zdd = b[inicio:inicio + tam]
    if len(zdd) != tam or not zdd.startswith(b"#ZDD"):
        raise ValueError("Falta la geometría #ZDD del escenario")
    imagen = ec.foto_escenario(zdd, 1600, 900, 67, encuadre=CAMARAS[a.entrada])
    a.destino.parent.mkdir(parents=True, exist_ok=True)
    tmp = a.destino.with_name(f"{a.destino.name}.{os.getpid()}.tmp")
    imagen.save(tmp, format="PNG")
    os.replace(tmp, a.destino)
    print(f"Radio: geometría y texturas de data_cmn.afs/{a.entrada} ({tam} B #ZDD)")


if __name__ == "__main__":
    main()
