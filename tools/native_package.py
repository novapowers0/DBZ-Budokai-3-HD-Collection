"""Stage the runtime tables and exercise a native tarball without a player's files."""
import argparse
import hashlib
import os
from pathlib import Path, PurePosixPath
import re
import shutil
import subprocess
import sys
import tarfile
import tempfile


ROOT = Path(__file__).resolve().parents[1]
TABLES = {
    "res/datos/historia_companeros.toml": "bdbd345d01c5e8930555b400518e7d23e1277f391e090dd1cda8c637eb3f4349",
    "res/datos/defaults_historial.toml": "8d246e2845b14674d38c8546d94519792c69f8ddd983804b004f419836c017c0",
}


def check_data(folder):
    for name, digest in TABLES.items():
        path = folder / name
        if not path.is_file() or hashlib.sha256(path.read_bytes()).hexdigest() != digest:
            raise ValueError(f"Missing or changed table: {name}")
    version = re.search(r'^#define DBZ3_VERSION_STR\s+"([\d.]+)"', (ROOT / 'src/version.rc').read_text(encoding="utf-8"), re.M)
    header = (ROOT / 'patches/rexglue-sdk/include/rex/dbz3_build.h').read_text(encoding="utf-8")
    if not version or f'#define DBZ3_RUNTIME_BUILD "{version[1]}"' not in header:
        raise ValueError("The native runtime stamp differs from the game version")
    return version[1]


def stage(folder):
    check_data(ROOT)
    for name in TABLES:
        target = folder / name
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(ROOT / name, target)
    check_data(folder)


def unpack(archive, folder):
    seen = set()
    with tarfile.open(archive, "r:gz") as src:
        for member in src:
            name = PurePosixPath(member.name)
            if name.is_absolute() or ".." in name.parts or "\\" in member.name or ":" in member.name:
                raise ValueError(f"Unsafe archive path: {name}")
            if name in seen or not (member.isdir() or member.isfile()):
                raise ValueError(f"Duplicate or linked entry: {name}")
            seen.add(name)
            dest = folder.joinpath(*name.parts)
            if member.isdir():
                dest.mkdir(parents=True, exist_ok=True)
                continue
            if name.suffix.lower() in {".xex", ".iso", ".afs", ".key", ".pem"} or "user_data" in name.parts:
                raise ValueError(f"Private entry: {name}")
            dest.parent.mkdir(parents=True, exist_ok=True)
            with src.extractfile(member) as source, dest.open("xb") as target:
                shutil.copyfileobj(source, target)
            dest.chmod(member.mode & 0o777)
    return check_data(folder)


def verify(archive):
    with tempfile.TemporaryDirectory(prefix="dbz3-") as tmp:
        folder = Path(tmp) / "game"
        version = unpack(archive, folder)
        if f"-v{version}-" not in archive.name:
            raise ValueError("Unexpected archive version")
        exe = folder / "dbz3"
        mac = sys.platform == "darwin"
        suffix = ".dylib" if mac else ".so"
        for lib in ("librexruntime", "librexgpu-xenos"):
            path = folder / (lib + suffix)
            if version.encode() + b"\0" not in path.read_bytes():
                raise ValueError(f"Missing build stamp in {path.name}")
        if mac:
            subprocess.run(["codesign", "--verify", "--strict", str(exe)], check=True)
        else:
            report = subprocess.check_output(["ldd", str(exe)], text=True)
            print(report)
            if "not found" in report:
                raise ValueError("Missing linked libraries")
        # Give the extracted executable an empty home, no game dump and no
        # library overrides. Its missing-game prompt is an intentional exit 1.
        env = {k: os.environ[k] for k in ("PATH", "DISPLAY", "TMPDIR", "LANG") if k in os.environ}
        env.update(HOME=tmp, DBZ3_NO_DIALOGS="1", LC_ALL="C", SDL_AUDIODRIVER="dummy")
        cmd = [str(exe)]
        if not mac and shutil.which("xvfb-run"):
            cmd = ["xvfb-run", "-a"] + cmd
        proc = subprocess.run(cmd, cwd=folder, env=env, stdout=subprocess.PIPE,
                              stderr=subprocess.STDOUT, timeout=60, errors="replace")
        print(proc.stdout[-3000:])
        if proc.returncode != 1 or "Budokai 3 HD" not in proc.stdout or "default.xex" not in proc.stdout:
            raise RuntimeError(f"Did not reach the missing-game prompt (exit {proc.returncode})")
        print(f"Native {version}: tables, libraries and missing-game prompt OK")
        print(hashlib.sha256(archive.read_bytes()).hexdigest(), archive.name)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("command", choices=["stage", "verify"])
    parser.add_argument("path", type=Path)
    args = parser.parse_args()
    (stage if args.command == "stage" else verify)(args.path)
