from pathlib import Path
import hashlib
import json
import sys
import tempfile
import unittest
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
from migrate_audio_pack import migrate


class AudioMigrationTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)
        self.en = self.root / "audio/en"
        self.en.mkdir(parents=True)

    def audio(self, name, data=b"ID3" + b"fixture" * 10):
        path = self.en / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(data)
        return path

    def manifest(self, file, path):
        data = path.read_bytes()
        entries = [{"word": "don't", "file": file, "bytes": len(data),
                    "sha256": hashlib.sha256(data).hexdigest()}]
        (self.root / "audio-pack.json").write_text(json.dumps(entries), encoding="utf-8")
        return entries

    def test_moves_encoded_names_preserves_bytes_and_updates_manifest(self):
        path = self.audio("don%27t.mp3")
        data = path.read_bytes()
        self.manifest("audio/en/don%27t.mp3", path)
        self.audio("3d.wav")
        self.audio("z/Zebra.MP3")
        (self.en / "notes.txt").write_text("keep", encoding="utf-8")
        result = migrate(self.root, apply=True)
        self.assertTrue(result["manifest_updated"])
        self.assertEqual((self.en / "d/don%27t.mp3").read_bytes(), data)
        self.assertFalse(path.exists())
        self.assertTrue((self.en / "3d.wav").is_file())
        self.assertTrue((self.en / "z/Zebra.MP3").is_file())
        self.assertEqual((self.en / "notes.txt").read_text(), "keep")
        self.assertFalse(list(Path(result["backup"]).rglob("*.mp3")))
        entries = json.loads((self.root / "audio-pack.json").read_text())
        self.assertEqual(entries[0]["file"], "audio/en/d/don%27t.mp3")

    def test_preview_changes_nothing(self):
        path = self.audio("apple.mp3")
        self.manifest("audio/en/apple.mp3", path)
        before = (self.root / "audio-pack.json").read_bytes()
        result = migrate(self.root)
        self.assertFalse(result["applied"])
        self.assertTrue(path.exists())
        self.assertFalse((self.en / "a").exists())
        self.assertEqual((self.root / "audio-pack.json").read_bytes(), before)

    def test_collision_is_refused_before_moving(self):
        flat = self.audio("apple.mp3")
        sharded = self.audio("a/apple.mp3", b"different")
        with self.assertRaises(FileExistsError):
            migrate(self.root, apply=True)
        self.assertTrue(flat.exists())
        self.assertEqual(sharded.read_bytes(), b"different")
        self.assertFalse((self.en.parent / "en.before-letter-directories").exists())

    def test_case_collision_is_refused(self):
        self.audio("Apple.MP3")
        self.audio("a/apple.mp3")
        with self.assertRaises(FileExistsError):
            migrate(self.root, apply=True)

    def test_existing_backup_is_preserved(self):
        path = self.audio("apple.mp3")
        backup = self.en.parent / "en.before-letter-directories"
        backup.mkdir()
        (backup / "keep.txt").write_text("keep")
        with self.assertRaises(FileExistsError):
            migrate(self.root, apply=True)
        self.assertTrue(path.exists())
        self.assertEqual((backup / "keep.txt").read_text(), "keep")

    def test_manifest_only_repairs_manual_move_and_is_repeatable(self):
        path = self.audio("a/apple.mp3")
        self.manifest("audio/en/apple.mp3", path)
        result = migrate(self.root, apply=True, manifest_only=True)
        self.assertTrue(result["manifest_updated"])
        self.assertTrue(path.exists())
        again = migrate(self.root, apply=True, manifest_only=True)
        self.assertFalse(again["manifest_updated"])
        self.assertFalse((self.en.parent / "en.before-letter-directories").exists())

    def test_manifest_only_refuses_flat_files(self):
        self.audio("apple.mp3")
        with self.assertRaises(ValueError):
            migrate(self.root, apply=True, manifest_only=True)

    def test_invalid_manifest_is_refused_before_moving(self):
        path = self.audio("apple.mp3")
        entries = self.manifest("audio/en/apple.mp3", path)
        entries[0]["sha256"] = "0" * 64
        (self.root / "audio-pack.json").write_text(json.dumps(entries))
        with self.assertRaises(ValueError):
            migrate(self.root, apply=True)
        self.assertTrue(path.exists())

    def test_unsafe_manifest_path_is_refused(self):
        path = self.audio("apple.mp3")
        self.manifest("audio/en/../apple.mp3", path)
        with self.assertRaises(ValueError):
            migrate(self.root, apply=True)
        self.assertTrue(path.exists())

    def test_move_failure_rolls_back(self):
        first = self.audio("apple.mp3")
        second = self.audio("yield.mp3")
        rename = Path.rename
        def fail_second(path, target):
            if path.parent.name == "en.before-letter-directories" and path.name == "yield.mp3":
                raise OSError("test move failure")
            return rename(path, target)
        with patch.object(Path, "rename", fail_second), self.assertRaises(OSError):
            migrate(self.root, apply=True)
        self.assertTrue(first.exists())
        self.assertTrue(second.exists())
        self.assertFalse((self.en / "a").exists())
        self.assertFalse((self.en.parent / "en.before-letter-directories").exists())


if __name__ == "__main__":
    unittest.main()
