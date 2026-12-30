"""Montaje privado de Another Road. Sólo la transacción del kit publica las entradas."""
from __future__ import annotations

import hashlib
import subprocess
import tempfile
from pathlib import Path
import struct
import tomllib

import capsulas

MOD = "ar_trunks20"
MODELOS = ["modelos/0.amb", "modelos/1.amb", "modelos/1.amb"]
# Edición verificada. El actor 8 usa el banco sin corrección de altura del portador.
MODELO_SHA = (
    "526987b3371fdb1431e6fc60c1dffb8e26986b8597d625372db0bc1c90927451",
    "ab585a309a1349df95947c3eddd3279256efbe03d344775ea054f121f9d1490f",
)
MOV = "combate/"
FUENTES = {
    MOV + "heroes.sdb": "8dfcb0eefd209dec8c8bae06ddfef230510b79087849649423a03a588d324ba5",
    MOV + "heroes.sdg": "2f60ec0f56703b7f6e8aa83c3af2f812730479d65bba2e72dbc111cb233251bf",
    MOV + "xml_camara.bin": "248b030e8dad4c525a1511693f11ee33640ee51c1ee9b1f069771e68108ed3dc",
    MOV + "xml_focos.bin": "68156ac34ded95aa4d25db47a0b1e220425961e340d288063d5bee9d62a6f869",
    MOV + "xml_forma1.bin": "18ed8985d3d6c16629809d892586a7622f6159dbda8a709064bc66b2d37445c0",
}
BASE = {396: "0733f93414806590c07c61502d2369ed0a2f3fa28290e05ce76fb037ec00a93f",
        399: "ca19cade112e25a8715400fc26656fa881ecc377b1123bf3da6818664312decc"}


def exigir(ok, motivo):
    if not ok:
        raise ValueError(f"{MOD}: {motivo}")


def sha(data):
    return hashlib.sha256(data).hexdigest()


def leer(path, esperado):
    exigir(path.is_file() and 0 < path.stat().st_size <= 12 * 1024**2, f"ausente o tamaño inválido {path.name}")
    data = path.read_bytes()
    exigir(sha(data) == esperado, f"otra edición de {path.name}")
    return data


def preparar(trajes, srcs):
    privados = [t for t in trajes if t[0].casefold() == MOD]
    exigir(len(privados) <= 1, "traje duplicado")
    exigir(not any(t[0].casefold() == MOD for t in srcs), "el traje no lleva personaje.toml")
    if not privados:
        return None
    nombre, carpeta, cfg = privados[0]
    exigir(nombre == MOD and cfg.get("personaje") == 8 and cfg.get("modelos") == MODELOS
           and not (set(cfg) - {"personaje", "modelos", "nombre"}), "ficha de armadura incompatible")
    d = Path(carpeta)
    exigir(not (d / ".disabled").exists(), "traje desactivado")
    modelos = [leer(d / f, h) for f, h in zip(MODELOS, MODELO_SHA)]
    if not (d / MOV).is_dir():
        return None  # traje anterior, sin banco de combate
    paquete = {f: leer(d / f, h) for f, h in FUENTES.items()}
    return modelos, paquete


def huella(digest, inicio):
    return sha(digest.encode() + str(inicio).encode() + Path(__file__).read_bytes())


def id_privado(caps):
    # Después de todos los personajes, incluidas sus reservas y Marea.
    # No se guarda la elección en roster_ids, ni se publica en [[capsula]].
    ocupadas = set(caps.fijas.values()) | set(caps.usadas) | {c[0] for c in caps.new} | {934}
    for cid in range(max(596, caps.next_id), min(caps.limite, 1984)):
        if cid not in ocupadas:
            return cid
    raise ValueError("ar_trunks20: sin cápsula privada libre")


def enlazar(cam, cid):
    """Cambio local de dos operandos, nunca buscar y sustituir bytes en todo el banco."""
    exigir(596 <= cid < 1984 and cid != 934, "ID reservado o fuera de rango")
    cam = bytearray(cam)
    off, size = capsulas.ccm_child(cam)
    ccm = cam[off:off+size]
    golpes = [(p, inicio) for p, inicio in capsulas.ccm_blocks(ccm) if capsulas.w(ccm, p, 8) == 49]
    exigir(len(golpes) == 1 and golpes[0][1], "entrada de definitiva ambigua")
    p = golpes[0][0]
    exigir(capsulas.w(ccm, p, 5) & 8 and
           [capsulas.w(ccm, p, j) for j in (12, 13, 14)] == [0x259, 0x359, 0x359], "contacto CCM")
    struct.pack_into(">H", cam, off + p + 16, cid)
    spx = [(o, n) for o, n, *_ in capsulas.amb_children(cam) if n and cam[o:o+4] == b"#SPX"]
    exigir(len(spx) == 1, "SPX ausente o duplicado")
    o, n = spx[0]
    base, slots = struct.unpack_from("<II", cam, o + 20)
    pos = base + struct.unpack_from("<I", cam, o + 32)[0]
    exigir(0 < slots and 32 + 4 * slots <= base <= pos <= n - 8 and
           struct.unpack_from("<4H", cam, o + pos) == (0x2008, 49, 0x2008, 0x4a0), "evento SPX 0")
    struct.pack_into("<H", cam, o + pos + 2, cid)
    return bytes(cam)


def escribir_lzx(etapa, fid, plano, work, xb):
    # Sólo las cuatro entradas privadas requieren LZX real, incluso en montajes en crudo.
    destino = Path(etapa) / "us/data_cmn.afs" / str(fid)
    destino.mkdir(parents=True, exist_ok=False)
    with tempfile.TemporaryDirectory(dir=work, prefix="ar34_") as tmp:
        fuente = Path(tmp) / "entrada.bin"
        fuente.write_bytes(plano)
        subprocess.run([str(Path(xb).resolve()), "/N:2048", str(fuente.resolve()),
                        str((destino / "geom.bin").resolve())], cwd=tmp, check=True,
                       capture_output=True, timeout=60)


def montar(privado, cmn, caps, etapa, siguiente, escribir, fin, codec, ancha, toml):
    """Añadir al final del montaje provisional. Una excepción impide confirmar el árbol."""
    modelos, paquete = privado
    etapa = Path(etapa)
    exigir(len(modelos) == 2, "faltan modelos")
    # build_trajes ya creó la ficha privada y los modelos, sin consumir un traje público.
    exigir(toml.count("[ar_trunks20]") == 1, "se requiere un único traje privado")
    indice = toml.index("[ar_trunks20]") + 1
    original = tomllib.loads("\n".join(toml))
    t = original.get(MOD, {})
    ids = t.get("modelos_ar", [])
    exigir(set(t) == {"modelos_ar"} and len(ids) == 3 and ids[0] != ids[1] == ids[2] and
           all(type(i) is int and 3990 <= i < siguiente for i in ids), "ficha privada incompatible")
    exigir(3990 <= siguiente and siguiente + 2 <= (65535 if ancha else 8192), "partición llena")
    for i, h in BASE.items():
        exigir(sha(cmn.entry(i)) == h, f"base incompatible de la entrada {i}")
    cid = id_privado(caps)
    datos = [*modelos, paquete[MOV + "xml_forma1.bin"], enlazar(paquete[MOV + "xml_camara.bin"], cid)]
    fids = [*ids[:2], siguiente, siguiente+1]
    rutas = [etapa / "us/data_cmn.afs" / str(i) / "geom.bin" for i in fids]
    exigir(not any(p.parent.exists() for p in rutas[2:]), "entrada ya reservada")
    for fid, plano in zip(fids[2:], datos[2:]):
        escribir(fid, plano)
    fin()
    lineas = []
    firma = f"AR21|{cid}"
    for i, (p, plano) in enumerate(zip(rutas, datos)):
        packed = p.read_bytes()
        exigir(codec and (codec.cabecera(packed) or {}).get("ventana") == 131072 and
               codec.descomprimir(packed) == plano, f"LZX /N:2048 inválido {fids[i]}")
        huella_bin = sha(packed)
        lineas.append(f'sha_ar{i} = "{huella_bin}"')
        firma += f"|{fids[i]}@{huella_bin}"
    lineas.append(f'sello_ar = "{sha(firma.encode("ascii"))}"')
    dir_escena = etapa / MOD
    dir_escena.mkdir(exist_ok=False)
    for f in ("heroes.sdb", "xml_focos.bin", "heroes.sdg"):
        with (dir_escena / f).open("xb") as salida:
            salida.write(paquete[MOV + f])
        leer(dir_escena / f, FUENTES[MOV + f])
    lineas += [f"anm_ar = {fids[2]}", f"cam_ar = {fids[3]}", f"capsula_ar = {cid}"]
    final = toml[:indice+1] + lineas + toml[indice+1:]
    original[MOD].update(tomllib.loads("\n".join(lineas)))
    exigir(tomllib.loads("\n".join(final)) == original, "se alteraron fichas ajenas")
    toml[:] = final
    return siguiente + 2
