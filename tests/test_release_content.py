"""Synthetic fixtures for the Windows release policy. No real saves or game assets."""
import hashlib
import importlib.util
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch
from zipfile import ZipFile

MODULE = Path(__file__).resolve().parents[1] / "tools" / "release_content.py"
spec = importlib.util.spec_from_file_location("policy", MODULE)
policy = importlib.util.module_from_spec(spec)
spec.loader.exec_module(policy)


class ReleaseContentTests(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.stage = Path(tmp.name) / "stage"
        self.stage.mkdir()
        self.zip = self.stage.parent / "release.zip"

    def fixtures(self):
        pins = {}
        for rel in policy.SAVE100:
            path = self.stage / rel
            path.parent.mkdir(parents=True, exist_ok=True)
            data = ("synthetic " + rel).encode()
            path.write_bytes(data)
            pins[rel] = hashlib.sha256(data).hexdigest()
        return pins

    def test_missing_template_stops_creation(self):
        with self.assertRaisesRegex(ValueError, "Falta la plantilla"):
            policy.create_zip(self.stage, self.zip)
        self.assertFalse(self.zip.exists())

    def test_nonrelease_template_stops_creation(self):
        self.fixtures()
        with self.assertRaisesRegex(ValueError, "Plantilla .* distinta"):
            policy.create_zip(self.stage, self.zip)
        self.assertFalse(self.zip.exists())

    def test_unrelated_or_private_data(self):
        for path in ("game.iso", "assets/default.xex", "user_data/slot/data.bin",
                     "mods_nativos/partida_100/personal.dat", "novas_mods.key",
                     "logs/dbz3.log", "dbz3_user.toml", "mods/my-mod/manifest.txt",
                     "../notes.txt", "folder\\..\\notes.txt", "local.env:notes"):
            with self.subTest(path=path):
                self.assertTrue(policy.blocked(path))

    def test_duplicate_windows_path_is_rejected(self):
        with patch.object(policy, "SAVE100", self.fixtures()):
            policy.create_zip(self.stage, self.zip)
            policy.compare_zip(self.stage, self.zip)
            with ZipFile(self.zip, "a") as out:
                out.writestr("MODS_NATIVOS/partida_100/DATA.BIN", b"duplicate")
            with self.assertRaisesRegex(ValueError, "duplicada"):
                policy.compare_zip(self.stage, self.zip)

    def test_changed_bytes_fail_zip_comparison(self):
        with patch.object(policy, "SAVE100", self.fixtures()):
            extra = self.stage / "guide.txt"
            extra.write_text("before")
            policy.create_zip(self.stage, self.zip)
            extra.write_text("edited")
            with self.assertRaisesRegex(ValueError, "SHA-256"):
                policy.compare_zip(self.stage, self.zip)

    def test_invalid_conversion_rejected_before_extraction(self):
        detector = self.stage / "awo_tools/conversion.py"
        detector.parent.mkdir()
        detector.touch()
        invalid = self.stage.parent / "conversion.tar.xz"
        invalid.write_bytes(b"synthetic")
        with self.assertRaisesRegex(ValueError, "SHA-256"):
            policy.check_conversion(self.stage, invalid)


if __name__ == "__main__":
    unittest.main()
