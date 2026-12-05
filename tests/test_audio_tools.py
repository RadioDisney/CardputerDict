from pathlib import Path
import json
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
from audio_names import audio_name, audio_relative_path


class AudioToolsTests(unittest.TestCase):
    def test_key_names(self):
        self.assertEqual(audio_name("  APPLE  butter ", ".MP3"), "apple%20butter.mp3")
        self.assertEqual(audio_name("Don't", ".wav"), "don%27t.wav")
        self.assertEqual(audio_name("U.S.", ".mp3"), "u%2es%2e.mp3")
        for word in ("苹果", "../apple", "a/b", "a?b=c", "123", "", "a" * 65):
            with self.subTest(word=word), self.assertRaises(ValueError):
                audio_name(word, ".mp3")

    def test_layout_paths(self):
        self.assertEqual(audio_relative_path(audio_name("YESTERDAY", ".mp3")), "audio/en/y/yesterday.mp3")
        self.assertEqual(audio_relative_path(audio_name("U.S.", ".wav")), "audio/en/u/u%2es%2e.wav")
        self.assertEqual(audio_relative_path(audio_name("3D", ".mp3")), "audio/en/3d.mp3")
        self.assertEqual(audio_relative_path(audio_name("Apple", ".mp3"), flat=True), "audio/en/apple.mp3")
        self.assertEqual(audio_relative_path("Apple.MP3"), "audio/en/a/Apple.MP3")

    def test_flat_pack(self):
        with tempfile.TemporaryDirectory() as temp:
            source = Path(temp) / "source"; source.mkdir()
            target = Path(temp) / "target"
            audio = b"ID3" + b"audio fixture" * 8
            (source / "Yesterday.mp3").write_bytes(audio)
            subprocess.run([sys.executable, str(ROOT / "tools/prepare_audio_pack.py"),
                            str(source), str(target), "--flat"], check=True, capture_output=True)
            self.assertEqual((target / "audio/en/yesterday.mp3").read_bytes(), audio)
            self.assertFalse((target / "audio/en/y").exists())
            manifest = json.loads((target / "audio-pack.json").read_text())
            self.assertEqual(manifest[0]["file"], "audio/en/yesterday.mp3")

    def test_pack_refuses_existing_flat_audio(self):
        with tempfile.TemporaryDirectory() as temp:
            source = Path(temp) / "source"; source.mkdir()
            target = Path(temp) / "target"
            flat = target / "audio/en/apple.mp3"
            flat.parent.mkdir(parents=True)
            audio = b"ID3" + b"audio fixture" * 8
            flat.write_bytes(audio)
            (source / "Apple.mp3").write_bytes(audio)
            failed = subprocess.run([sys.executable, str(ROOT / "tools/prepare_audio_pack.py"),
                                     str(source), str(target)], capture_output=True)
            self.assertNotEqual(failed.returncode, 0)
            self.assertIn(b"migrate_audio_pack.py", failed.stderr)
            self.assertFalse((flat.parent / "a").exists())
            self.assertEqual(flat.read_bytes(), audio)

    def test_pack_refuses_already_encoded_names(self):
        with tempfile.TemporaryDirectory() as temp:
            source = Path(temp) / "source"; source.mkdir()
            (source / "don%27t.mp3").write_bytes(b"ID3" + b"audio fixture" * 8)
            failed = subprocess.run([sys.executable, str(ROOT / "tools/prepare_audio_pack.py"),
                                     str(source), str(Path(temp) / "target")], capture_output=True)
            self.assertNotEqual(failed.returncode, 0)
            self.assertIn(b"Already encoded filename", failed.stderr)

    def test_pack_preserves_existing_files(self):
        with tempfile.TemporaryDirectory() as temp:
            source = Path(temp) / "source"; source.mkdir()
            target = Path(temp) / "target"
            audio = b"ID3" + b"audio fixture" * 8
            (source / "Apple butter.mp3").write_bytes(audio)
            command = [sys.executable, str(ROOT / "tools/prepare_audio_pack.py"), str(source), str(target)]
            subprocess.run(command, check=True, capture_output=True)
            stored = target / "audio/en/a/apple%20butter.mp3"
            self.assertEqual(stored.read_bytes(), audio)
            manifest = json.loads((target / "audio-pack.json").read_text())
            self.assertEqual(manifest[0]["file"], "audio/en/a/apple%20butter.mp3")
            subprocess.run(command, check=True, capture_output=True)
            (source / "Apple butter.mp3").write_bytes(audio + b"changed")
            failed = subprocess.run(command, capture_output=True)
            self.assertNotEqual(failed.returncode, 0)
            self.assertEqual(stored.read_bytes(), audio)


if __name__ == "__main__":
    unittest.main()
