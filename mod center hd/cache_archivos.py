"""Publicación de bancos regenerables sin duplicar bytes ni pisar ediciones."""
from contextlib import contextmanager
from dataclasses import dataclass
import hashlib
import os
from pathlib import Path
import re
import shutil
import stat
import tempfile


@dataclass(frozen=True)
class Estado:
    identidad: tuple
    sha: str


def _identidad(st):
    return st.st_dev, st.st_ino, st.st_size, st.st_mtime_ns, st.st_ctime_ns


def _local(p, st):
    if (not stat.S_ISREG(st.st_mode) or st.st_nlink != 1
            or getattr(st, "st_file_attributes", 0) & 0x400):
        raise ValueError(f"Archivo no regular, compartido o redirigido: {p}")


def camino(p):
    p = Path(os.path.abspath(p))
    if p.resolve() != p:
        raise ValueError(f"Ruta redirigida: {p}")
    for padre in p.parents:
        try:
            s = padre.lstat()
        except FileNotFoundError:
            continue
        if not stat.S_ISDIR(s.st_mode) or getattr(s, "st_file_attributes", 0) & 0x400:
            raise ValueError(f"Directorio no ordinario: {padre}")
    return p


def estado(p):
    p = camino(p)
    try:
        s = p.lstat()
    except FileNotFoundError:
        return None
    _local(p, s)
    with p.open("rb") as f:
        abierto = os.fstat(f.fileno())
        _local(p, abierto)
        # Windows puede devolver distinta fecha de creación por ruta y por
        # descriptor después de un reemplazo (NTFS tunneling).
        if _identidad(s)[:4] != _identidad(abierto)[:4]:
            raise ValueError(f"Cambio durante la apertura: {p}")
        sha = hashlib.file_digest(f, "sha256").hexdigest()
        if _identidad(os.fstat(f.fileno())) != _identidad(abierto) or _identidad(p.lstat()) != _identidad(s):
            raise ValueError(f"Cambio mientras se leía: {p}")
    return Estado(_identidad(s), sha)


def _sello(p):
    return p.with_name(p.name + ".banco-v2")


def _lee_sello(p):
    p = _sello(p)
    previo = estado(p)
    if previo is None:
        return None, None
    data = p.read_bytes()
    if hashlib.sha256(data).hexdigest() != previo.sha or estado(p) != previo:
        raise ValueError(f"El sello cambió durante la lectura: {p}")
    m = re.fullmatch(rb"([a-z0-9-]+)\n([a-f0-9]{64})\n", data)
    if m is None:
        raise ValueError(f"Nombre de sello ocupado por otro archivo: {p}")
    return previo, m[2].decode("ascii")


def preparar(p):
    """Instantánea tomada antes de calcular o copiar el nuevo contenido."""
    p = camino(p)
    activo = estado(p)
    sello, esperado = _lee_sello(p)
    if activo is not None and esperado is not None and activo.sha != esperado:
        raise ValueError(f"El archivo activo tiene cambios locales: {p}")
    return activo, sello


MARCA_BLOQUEO = b"DBZ3 banco v2"


@contextmanager
def _exclusivo(p):
    p.parent.mkdir(parents=True, exist_ok=True)
    bloqueo = camino(p.with_name(p.name + ".banco-en-escritura"))
    try:
        with bloqueo.open("xb") as nuevo:
            nuevo.write(MARCA_BLOQUEO)
    except (FileExistsError, PermissionError):
        if not bloqueo.exists():
            raise
    st = bloqueo.lstat()
    if not stat.S_ISREG(st.st_mode):
        raise ValueError(f"Publicación en uso o nombre de bloqueo ocupado: {p}")
    _local(bloqueo, st)
    with bloqueo.open("r+b") as f:
        abierto = os.fstat(f.fileno())
        _local(bloqueo, abierto)
        if _identidad(st)[:4] != _identidad(abierto)[:4]:
            raise ValueError(f"Publicación en uso o nombre de bloqueo ocupado: {p}")
        f.seek(0)
        if os.name == "nt":
            import msvcrt
            bloquear = lambda: msvcrt.locking(f.fileno(), msvcrt.LK_NBLCK, 1)
            desbloquear = lambda: msvcrt.locking(f.fileno(), msvcrt.LK_UNLCK, 1)
        else:
            import fcntl
            bloquear = lambda: fcntl.flock(f.fileno(), fcntl.LOCK_EX | fcntl.LOCK_NB)
            desbloquear = lambda: fcntl.flock(f.fileno(), fcntl.LOCK_UN)
        try:
            bloquear()
        except OSError as e:
            raise ValueError(f"Publicación en uso: {p}") from e
        try:
            if f.read(len(MARCA_BLOQUEO) + 1) != MARCA_BLOQUEO:
                raise ValueError(f"Nombre de bloqueo ocupado por otro archivo: {p}")
            yield
        finally:
            f.seek(0)
            desbloquear()


def _escribir_atomico(p, datos, previsto):
    fd, nombre = tempfile.mkstemp(prefix=p.name + ".", suffix=".banco-tmp", dir=p.parent)
    tmp = Path(nombre)
    try:
        with os.fdopen(fd, "wb") as f:
            f.write(datos)
            f.flush()
            os.fsync(f.fileno())
        if estado(p) != previsto:
            raise ValueError(f"El destino cambió antes de publicar: {p}")
        os.replace(tmp, p)
    finally:
        tmp.unlink(missing_ok=True)


def _respaldo(p, previo):
    """Una ruta estable por contenido; conserva incluso las colisiones."""
    respaldo = p.with_name(p.name + ".anterior")
    existente = estado(respaldo)
    if existente and existente.sha == previo.sha:
        return
    version = p.with_name(p.name + ".anterior." + previo.sha)
    mismo = estado(version)
    if mismo:
        if mismo.sha != previo.sha:
            raise ValueError(f"El nombre del respaldo corresponde a otro contenido: {version}")
        return
    respaldo = version if existente else respaldo
    fd, nombre = tempfile.mkstemp(prefix=p.name + ".", suffix=".banco-tmp", dir=p.parent)
    tmp = Path(nombre)
    try:
        h = hashlib.sha256()
        with os.fdopen(fd, "wb") as destino, p.open("rb") as origen:
            abierto = os.fstat(origen.fileno())
            _local(p, abierto)
            if _identidad(abierto)[:4] != previo.identidad[:4]:
                raise ValueError(f"El activo cambió al conservar su respaldo: {p}")
            while bloque := origen.read(1024 * 1024):
                h.update(bloque)
                destino.write(bloque)
            destino.flush()
            os.fsync(destino.fileno())
            if (h.hexdigest() != previo.sha or _identidad(os.fstat(origen.fileno())) != _identidad(abierto)
                    or _identidad(p.lstat()) != previo.identidad):
                raise ValueError(f"El activo cambió mientras se conservaba el respaldo: {p}")
        if os.name == "nt":
            os.rename(tmp, respaldo)  # En Windows falla si el destino ya existe.
        else:
            with tmp.open("rb") as origen, respaldo.open("xb") as destino:
                shutil.copyfileobj(origen, destino)
    finally:
        tmp.unlink(missing_ok=True)



def publicar(p, datos, previsto, firma):
    """Publica solo bytes distintos; una huella local incompatible detiene la escritura."""
    if not re.fullmatch(r"[a-z0-9-]+", firma):
        raise ValueError("Firma de procedencia incorrecta")
    p = camino(p)
    resumen = hashlib.sha256(datos).hexdigest()
    with _exclusivo(p):
        if preparar(p) != previsto:
            raise ValueError(f"El destino cambió durante la preparación: {p}")
        activo, sello = previsto
        distinto = activo is None or activo.sha != resumen
        if distinto:
            if activo is not None:
                _respaldo(p, activo)
            _escribir_atomico(p, datos, activo)
        marca = (firma + "\n" + resumen + "\n").encode("ascii")
        if sello is None or sello.sha != hashlib.sha256(marca).hexdigest():
            _escribir_atomico(_sello(p), marca, sello)
    return distinto


def plan_sincronizar(src, dst, anterior_autorizado=None):
    """Prepara el cambio sin reclamar una versión local de procedencia desconocida."""
    src, dst = camino(src), camino(dst)
    if src == dst:
        raise ValueError(f"Origen y destino coinciden: {src}")
    previo = preparar(dst)
    fuente = estado(src)
    if fuente is None:
        raise FileNotFoundError(src)
    activo, sello = previo
    if activo is not None and activo.sha != fuente.sha and sello is None:
        permitidos = (anterior_autorizado,) if isinstance(anterior_autorizado, str) else anterior_autorizado or ()
        if activo.sha not in permitidos:
            raise ValueError(f"Versión local sin procedencia comprobada, se conserva: {dst}")
    return src, dst, previo, fuente


def sincronizar(plan):
    src, dst, previo, fuente = plan
    if previo[0] and previo[0].sha == fuente.sha and previo[1]:
        if preparar(dst) != previo or estado(src) != fuente:
            raise ValueError(f"Cambio durante la sincronización: {dst}")
        return str(dst)
    dato = src.read_bytes()
    if hashlib.sha256(dato).hexdigest() != fuente.sha or estado(src) != fuente:
        raise ValueError(f"La fuente cambió al sincronizar: {src}")
    publicar(dst, dato, previo, "preparacion")
    return str(dst)


RESPALDO_TK = re.compile(
    r"tk_[0-9]+\.tk\.(?:anterior(?:\.[0-9]+|\.[0-9a-f]{64})?|invalid\.[0-9]+)"
)


def copiar_nave_nueva(origen, destino):
    """Copia la caché activa de una plantilla, sin exportar su historial de TKB2."""
    origen, destino = camino(origen), camino(destino)
    if not origen.is_dir():
        raise FileNotFoundError(origen)
    if origen == destino or destino.is_relative_to(origen):
        raise ValueError(f"Destino de la copia de nave inválido: {destino}")
    pendientes = []
    excluidos = 0
    for actual, carpetas, archivos in os.walk(origen, followlinks=False):
        actual = camino(actual)
        if actual == origen:
            otro = [nombre for nombre in carpetas
                    if re.fullmatch(r"tk_[0-9]+\.tk\.banco-en-escritura", nombre)]
            excluidos += len(otro)
            carpetas[:] = [nombre for nombre in carpetas if nombre not in otro]
        for nombre in carpetas:
            camino(actual / nombre)
        for nombre in archivos:
            if actual == origen and (RESPALDO_TK.fullmatch(nombre) or
                    re.fullmatch(r"tk_[0-9]+\.tk\.[a-z0-9_]{8}\.banco-tmp", nombre)):
                excluidos += 1
                continue
            fuente = camino(actual / nombre)
            _local(fuente, fuente.lstat())
            if (actual == origen and re.fullmatch(r"tk_[0-9]+\.tk\.banco-en-escritura", nombre)
                    and fuente.stat().st_size == len(MARCA_BLOQUEO)
                    and fuente.read_bytes() == MARCA_BLOQUEO):
                excluidos += 1
                continue
            target = camino(destino / fuente.relative_to(origen))
            pareja = re.fullmatch(r"(tk_[0-9]+\.tk)\.(?:banco-v2|iw-source)", nombre)
            if actual == origen and pareja and (destino / pareja[1]).exists():
                propia = estado(destino / pareja[1])
                plantilla = estado(origen / pareja[1])
                if plantilla is None or propia.sha != plantilla.sha:
                    # No adjudicar a una edición local el sello de otro banco.
                    continue
            if target.exists():
                _local(target, target.lstat())
                continue
            pendientes.append((fuente, target))
    copiados = 0
    for fuente, target in pendientes:
        target.parent.mkdir(parents=True, exist_ok=True)
        fd, nombre = tempfile.mkstemp(prefix=target.name + ".", suffix=".banco-tmp", dir=target.parent)
        tmp = Path(nombre)
        try:
            with os.fdopen(fd, "wb") as out, fuente.open("rb") as f:
                abierto = os.fstat(f.fileno())
                _local(fuente, abierto)
                if _identidad(abierto)[:4] != _identidad(fuente.lstat())[:4]:
                    raise ValueError(f"La plantilla cambió antes de copiar: {fuente}")
                shutil.copyfileobj(f, out, length=1024 * 1024)
                if _identidad(os.fstat(f.fileno())) != _identidad(abierto):
                    raise ValueError(f"La plantilla cambió durante la copia: {fuente}")
            shutil.copystat(fuente, tmp)
            try:
                if os.name == "nt":
                    os.rename(tmp, target)
                else:
                    with tmp.open("rb") as f, target.open("xb") as out:
                        shutil.copyfileobj(f, out, length=1024 * 1024)
                    shutil.copystat(tmp, target)
            except FileExistsError:
                _local(target, target.lstat())
                continue
            copiados += 1
        finally:
            tmp.unlink(missing_ok=True)
    return copiados, excluidos
