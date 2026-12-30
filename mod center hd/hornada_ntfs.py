"""Compresión de la carpeta de montaje de _roster en copias de laboratorio Windows."""
from pathlib import Path
import os
import re
import stat
import sys


BASE_COPIAS = Path(r"_trabajo")
COPIAS_LAB = frozenset(f"smoke_{letra}" for letra in "abcdef")


def _directorio(path, *, opcional=False):
    """Comprueba el objeto de la ruta, incluso si es un enlace roto."""
    try:
        info = path.lstat()
    except FileNotFoundError:
        if opcional:
            return None
        raise
    if (not stat.S_ISDIR(info.st_mode) or info.st_file_attributes & stat.FILE_ATTRIBUTE_REPARSE_POINT
            or path.resolve(strict=True) != path):
        raise ValueError(f"Se necesita un directorio local sin redirecciones: {path}")
    return info


def validar_destino(target):
    """Devuelve el único destino que se podrá comprimir durante esta ejecución."""
    if sys.platform != "win32":
        raise ValueError("La compresión del montaje de laboratorio requiere Windows")
    target = Path(target)
    mods = target.parent
    copia = mods.parent
    if (target.name != "_roster" or mods.name != "mods"
            or copia.parent != BASE_COPIAS or copia.name not in COPIAS_LAB):
        raise ValueError(f"Selecciona una copia de laboratorio existente en {BASE_COPIAS} ({', '.join(sorted(COPIAS_LAB))})")
    volumen = _directorio(Path(copia.anchor)).st_dev
    for path in (BASE_COPIAS, copia, mods, target, copia / "mods_respaldo"):
        info = _directorio(path, opcional=path in (target, copia / "mods_respaldo"))
        if info is not None and info.st_dev != volumen:
            raise ValueError(f"Directorio fuera del volumen de la copia: {path}")
    return target


def comprimir_montaje(target, stage, creado):
    target = validar_destino(target)
    store = target.parent.parent / "mods_respaldo"
    run = stage.parent
    if stage.name != "staging" or run.parent != store or not re.fullmatch(r"_roster-[0-9a-f]{32}", run.name):
        raise ValueError("Ruta de montaje ajena a la transacción de _roster")
    for path in (store, run):
        if _directorio(path).st_dev != creado.st_dev:
            raise ValueError(f"Montaje fuera del volumen de creación: {path}")
    actual = _directorio(stage)
    if (actual.st_dev != creado.st_dev or actual.st_ino != creado.st_ino
            or actual.st_dev != target.parent.stat().st_dev):
        raise ValueError("La carpeta de montaje ha cambiado desde su creación")
    _activar_ntfs(stage, creado)


def _activar_ntfs(stage, creado):
    import ctypes as c
    from ctypes import wintypes as w

    GENERIC_READ_WRITE = 0xC0000000
    FILE_SHARE_READ_WRITE = 0x03
    OPEN_EXISTING = 3
    FILE_FLAG_BACKUP_SEMANTICS = 0x02000000
    FILE_FLAG_OPEN_REPARSE_POINT = 0x00200000
    DRIVE_FIXED = 3
    FILE_FILE_COMPRESSION = 0x10
    FILE_ID_INFO_CLASS = 18
    FSCTL_SET_COMPRESSION = 0x0009C040
    COMPRESSION_FORMAT_DEFAULT = 1

    class FileIdInfo(c.Structure):
        _fields_ = [("volume", c.c_uint64), ("file_id", c.c_ubyte * 16)]

    k32 = c.WinDLL("kernel32", use_last_error=True)
    k32.GetDriveTypeW.argtypes = [w.LPCWSTR]
    k32.GetDriveTypeW.restype = w.UINT
    k32.CreateFileW.argtypes = [w.LPCWSTR, w.DWORD, w.DWORD, c.c_void_p, w.DWORD, w.DWORD, w.HANDLE]
    k32.CreateFileW.restype = w.HANDLE
    k32.GetFinalPathNameByHandleW.argtypes = [w.HANDLE, w.LPWSTR, w.DWORD, w.DWORD]
    k32.GetFinalPathNameByHandleW.restype = w.DWORD
    k32.GetFileInformationByHandleEx.argtypes = [w.HANDLE, c.c_int, c.c_void_p, w.DWORD]
    k32.GetFileInformationByHandleEx.restype = w.BOOL
    k32.GetVolumeInformationByHandleW.argtypes = [
        w.HANDLE, w.LPWSTR, w.DWORD, w.LPDWORD, w.LPDWORD, w.LPDWORD, w.LPWSTR, w.DWORD,
    ]
    k32.GetVolumeInformationByHandleW.restype = w.BOOL
    k32.DeviceIoControl.argtypes = [w.HANDLE, w.DWORD, c.c_void_p, w.DWORD, c.c_void_p, w.DWORD, w.LPDWORD, c.c_void_p]
    k32.DeviceIoControl.restype = w.BOOL
    k32.CloseHandle.argtypes = [w.HANDLE]
    k32.CloseHandle.restype = w.BOOL

    if k32.GetDriveTypeW(stage.anchor) != DRIVE_FIXED:
        raise ValueError("El montaje necesita un disco local fijo")
    # Abrir el directorio mismo y mantenerlo abierto sin compartir el permiso de borrado.
    handle = k32.CreateFileW(str(stage), GENERIC_READ_WRITE, FILE_SHARE_READ_WRITE, None,
                             OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT, None)
    if handle == c.c_void_p(-1).value:
        raise c.WinError(c.get_last_error())
    try:
        ruta = c.create_unicode_buffer(32768)
        largo = k32.GetFinalPathNameByHandleW(handle, ruta, len(ruta), 0)
        if not largo:
            raise c.WinError(c.get_last_error())
        if largo >= len(ruta) or not ruta.value.startswith("\\\\?\\") or Path(ruta.value[4:]) != stage:
            raise ValueError("El descriptor se abrió fuera de la ruta del montaje")
        flags = w.DWORD()
        filesystem = c.create_unicode_buffer(261)
        if not k32.GetVolumeInformationByHandleW(handle, None, 0, None, None, c.byref(flags),
                                                  filesystem, len(filesystem)):
            raise c.WinError(c.get_last_error())
        if filesystem.value != "NTFS" or not flags.value & FILE_FILE_COMPRESSION:
            raise ValueError("El volumen no ofrece compresión NTFS por archivo")
        identidad = FileIdInfo()
        if not k32.GetFileInformationByHandleEx(handle, FILE_ID_INFO_CLASS, c.byref(identidad), c.sizeof(identidad)):
            raise c.WinError(c.get_last_error())
        if int.from_bytes(identidad.file_id, "little") != creado.st_ino:
            raise ValueError("El descriptor no corresponde a la carpeta recién creada")
        with os.scandir(stage) as contenido:
            if next(contenido, None) is not None:
                raise ValueError("La carpeta de montaje contiene archivos o subcarpetas")
        formato = w.USHORT(COMPRESSION_FORMAT_DEFAULT)
        escritos = w.DWORD()
        if not k32.DeviceIoControl(handle, FSCTL_SET_COMPRESSION, c.byref(formato), c.sizeof(formato),
                                   None, 0, c.byref(escritos), None):
            raise c.WinError(c.get_last_error())
    finally:
        k32.CloseHandle(handle)
