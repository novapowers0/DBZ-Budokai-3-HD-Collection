"""Run with Python 3.11+ on a temporary game folder. No network or player data."""
import importlib.util
import json
import os
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

MODULE = Path(__file__).resolve().parents[1] / "mod center hd" / "paquetes.py"
spec = importlib.util.spec_from_file_location("paquetes", MODULE)
pkg = importlib.util.module_from_spec(spec)
spec.loader.exec_module(pkg)


class PackageTests(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        self.game = self.root / "game"
        self.mods = self.game / "mods"
        self.mods.mkdir(parents=True)
        self.state = self.mods / pkg.ESTADO
        self.active = self.mods / "alpha"
        self.disabled = self.mods / "alpha.disabled"
        self.pkg, self.file = self.package("alpha", {"model.bin": b"released"})

    def package(self, name, files):
        root = self.root / "sources" / name
        for rel, data in files.items():
            f = root / rel
            f.parent.mkdir(parents=True, exist_ok=True)
            f.write_bytes(data)
        archive = self.root / (name + ".tar.xz")
        return {"id": name, **pkg.crear(str(root), name, str(archive))}, archive

    def snapshot(self):
        return {p.relative_to(self.game): p.read_bytes() for p in self.game.rglob("*") if p.is_file()}

    def install(self):
        pkg.instalar(self.game, self.pkg, self.file)

    def test_two_existing_variants_are_untouched(self):
        for folder in (self.active, self.disabled):
            folder.mkdir()
            (folder / "test").write_text(folder.name)
        before = self.snapshot()
        for call in (self.install, lambda: pkg.quitar(self.game, ["alpha"])):
            with self.assertRaisesRegex(pkg.Error, "duplicado"):
                call()
            self.assertEqual(self.snapshot(), before)

    def test_bad_state_survives_install_and_removal(self):
        self.install()
        for bad in (b'{"alpha":', b"[]", b'{"alpha":null}', b'{"alpha":{}}'):
            self.state.write_bytes(bad)
            before = self.snapshot()
            for call in (self.install, lambda: pkg.quitar(self.game, ["alpha"])):
                with self.assertRaisesRegex(pkg.Error, "estado"):
                    call()
                self.assertEqual(before, self.snapshot())

    def test_catalog_requires_exact_hash_and_unique_id(self):
        good = "[[paquete]]\n" + "".join(f"{k}={json.dumps(v)}\n" for k, v in self.pkg.items())
        self.assertIn("alpha", pkg.leer_catalogo(good))
        digest = self.pkg["sha256"]
        for bad in [good + good.replace("alpha", "ALPHA"), good.replace(digest, "z" * 64),
                    good.replace(digest, ""), good.replace("sha256", "otro")]:
            with self.assertRaisesRegex(pkg.Error, "catalogo"):
                pkg.leer_catalogo(bad)

    def test_failed_state_replace_restores_previous_disabled_install(self):
        self.install()
        self.active.rename(self.disabled)
        (self.disabled / "personal").write_bytes(b"edited")
        before = self.snapshot()
        with patch.object(pkg.os, "replace", side_effect=OSError("disk full")):
            for call in (self.install, lambda: pkg.quitar(self.game, ["alpha"])):
                with self.assertRaises(OSError):
                    call()
                self.assertEqual(before, self.snapshot())
        self.install()
        self.assertTrue((self.active / ".disabled").exists())
        self.assertEqual([f.read_bytes() for f in (self.game / "mods_respaldo").rglob("personal")], [b"edited"])

    def test_recover_disabled(self):
        old = self.mods / ".anterior_alpha.disabled"
        old.mkdir()
        (old / "model.bin").write_bytes(b"before")
        pkg.recuperar(self.game, "alpha")
        self.assertEqual((self.disabled / "model.bin").read_bytes(), b"before")
        self.assertFalse(self.active.exists())

    def test_edited_same_length_and_time_is_kept(self):
        self.install()
        model = self.active / "model.bin"
        st = model.stat()
        model.write_bytes(b"personal")
        os.utime(model, ns=(st.st_atime_ns, st.st_mtime_ns))
        pkg.quitar(self.game, ["alpha"])
        kept = list((self.game / "mods_respaldo").rglob("model.bin"))
        self.assertEqual([p.read_bytes() for p in kept], [b"personal"])

    def test_no_space_before_install(self):
        before = self.snapshot()
        with self.assertRaisesRegex(pkg.Error, "espacio"):
            pkg.instalar(self.game, {**self.pkg, "instalado": 1 << 60}, self.file)
        self.assertEqual(before, self.snapshot())

    def test_conversion_rollback_preserves_user_files_and_base_template(self):
        template = "mods_nativos/partida_100/"
        files = {template + "data.bin": b"synthetic", template + "DBZ3.header": b"example",
                 "awo_tools/a.py": b"one", "mod center hd/b.py": b"two"}
        p, archive = self.package("conversion", files)
        pkg.instalar(self.game, p, archive)
        (self.game / "awo_tools/a.py").write_bytes(b"edited")
        before = self.snapshot()
        with patch.object(pkg, "guardar_estado", side_effect=OSError("disk full")):
            for call in (lambda: pkg.instalar(self.game, p, archive),
                         lambda: pkg.quitar(self.game, ["conversion"])):
                with self.assertRaises(OSError):
                    call()
                self.assertEqual(before, self.snapshot())
        pkg.quitar(self.game, ["conversion"])
        for name in ("data.bin", "DBZ3.header"):
            self.assertEqual((self.game / template / name).read_bytes(), files[template + name])
        self.assertFalse((self.game / "mod center hd/b.py").exists())
        self.assertEqual((self.game / "awo_tools/a.py").read_bytes(), b"edited")


if __name__ == "__main__":
    unittest.main()
