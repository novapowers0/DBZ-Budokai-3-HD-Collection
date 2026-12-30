r"""Cura el registro de dependencias de ninja (.ninja_deps) cuando se queda "envenenado".

  python -X utf8 tools\ninja_sano.py [carpeta_build]            solo mira (no escribe nada)
  python -X utf8 tools\ninja_sano.py [carpeta_build] --reparar  dentro de turno.py src: respalda y repara

El fallo (22/12): dos ninja a la vez escribieron el mismo registro dos veces. Al cargar, ninja corta el archivo justo DESPUES
del registro malo (deberia ser antes), asi que el malo sigue ahi y en cada compilacion se olvida todo lo anotado en la
anterior: rehace los ~150 objetos aunque solo haya cambiado uno. Aqui se quita solo el registro repetido y se conserva lo demas.
Si hay otra incoherencia, se corta ANTES de ella: lo unico que puede pasar es que se recompile de mas, nunca de menos.
compilar.py lo llama antes de cada compilacion; sin danos no toca el archivo (~20 ms).
No uses `ninja -t deps` mientras otro compila: tambien escribe en este archivo.
"""
import os
import shutil
import struct
import sys
import time
from pathlib import Path

CABECERA = b"# ninjadeps\n" + struct.pack("<i", 4)
MAXIMO = (1 << 19) - 1


def examinar(b):
    """(bytes sanos, [avisos]). Mismas reglas de carga que ninja 1.13 (deps_log.cc)."""
    if not b.startswith(CABECERA):
        return None, ["cabecera desconocida: no se toca"]
    p, ids, sal, avisos = len(CABECERA), {}, [CABECERA], []
    while p < len(b):
        if p + 4 > len(b):
            avisos.append(f"cola cortada en {p}")
            break
        n = struct.unpack_from("<I", b, p)[0]
        es_deps, n = n >> 31, n & 0x7FFFFFFF
        r = b[p + 4:p + 4 + n]
        if n > MAXIMO or n % 4 or len(r) != n or n < (12 if es_deps else 8):
            avisos.append(f"registro ilegible en {p}: se corta ahi")
            break
        if es_deps:
            v = struct.unpack(f"<{n // 4}i", r)
            if any(not 0 <= x < len(ids) for x in (v[0], *v[3:])):
                avisos.append(f"dependencias incoherentes en {p}: se corta ahi")
                break
        else:
            ruta, num = r[:-4], ~struct.unpack("<i", r[-4:])[0]
            if ruta in ids and num == ids[ruta]:
                avisos.append(f"registro repetido en {p}: {ruta.rstrip(bytes(1)).decode('utf-8', 'replace')}")
                p += 4 + n
                continue
            if num != len(ids) or ruta in ids:
                avisos.append(f"numero de ruta incoherente en {p}: se corta ahi")
                break
            ids[ruta] = num
        sal.append(b[p:p + 4 + n])
        p += 4 + n
    return b"".join(sal), avisos


def reparar(build, escribir=True):
    """Devuelve los avisos ([] = estaba sano). Llamar solo con el turno de compilar cogido."""
    f = Path(build) / ".ninja_deps"
    if not f.is_file():
        return []
    b = f.read_bytes()
    sano, avisos = examinar(b)
    if not avisos or sano is None or not escribir:
        return avisos
    assert examinar(sano) == (sano, []), "la reparacion no queda sana"
    copia = f.with_name(f".ninja_deps.antes_{time.strftime('%Y%m%d_%H%M%S')}")
    shutil.copy2(f, copia)
    tmp = f.with_name(f".ninja_deps.{os.getpid()}.tmp")
    tmp.write_bytes(sano)
    if f.read_bytes() != b:                 # alguien esta escribiendo: no se toca
        tmp.unlink()
        return avisos + ["NO reparado: otro ninja esta escribiendo"]
    os.replace(tmp, f)
    return avisos + [f"reparado: {len(b)} -> {len(sano)} bytes (copia en {copia.name})"]


def autoprueba():
    def ruta(t, i):
        t = t.encode() + bytes(-len(t) % 4)
        return struct.pack("<I", len(t) + 4) + t + struct.pack("<i", ~i)

    def deps(*v):
        return struct.pack("<I", 4 * len(v) | 1 << 31) + struct.pack(f"<{len(v)}i", *v)
    bueno = CABECERA + ruta("a.obj", 0) + ruta("a.cpp", 1) + deps(0, 5, 0, 1)
    fin = ruta("b.h", 2) + deps(0, 6, 0, 1, 2)
    assert examinar(bueno + fin) == (bueno + fin, [])
    s, a = examinar(bueno + ruta("a.cpp", 1) + fin)          # el caso real
    assert s == bueno + fin and len(a) == 1
    assert examinar(bueno + ruta("z.h", 7) + fin)[0] == bueno          # otro numero: se corta antes
    assert examinar(bueno + deps(0, 6, 0, 9) + fin)[0] == bueno        # id que no existe
    assert examinar(bueno + fin[:-3])[0] == bueno + ruta("b.h", 2)     # cola cortada
    assert examinar(b"otra cosa")[0] is None
    print("ninja_sano autoprueba OK")


if __name__ == "__main__":
    a = sys.argv[1:]
    if a == ["--autoprueba"]:
        sys.exit(autoprueba())
    raiz = Path(__file__).resolve().parent.parent
    d = [x for x in a if not x.startswith("--")] or [raiz / "out/build/win-amd64-dual"]
    t = time.perf_counter()
    r = reparar(d[0], "--reparar" in a)
    print("\n".join(r) if r else "sano", f"({(time.perf_counter() - t) * 1000:.0f} ms)")
