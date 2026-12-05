#!/usr/bin/env python3
"""Prepare a user-owned MP3/WAV collection for offline pronunciation.

Input files are named after English headwords, e.g. Apple.mp3, apple butter.wav.
No network download is performed. Each file is stored using the firmware's
normalized UTF-8-safe name under audio/en/<initial>/. Use --flat for older
firmware. Input names must be original headwords, not already percent-encoded
pack names; migrate prepared packs with migrate_audio_pack.py instead.
Existing differing files are refused.
"""
import argparse
import hashlib
import json
from pathlib import Path
from audio_names import audio_name, audio_relative_path


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path, help="Directory of MP3/WAV files")
    parser.add_argument("output", type=Path, help="SD root or staging directory")
    parser.add_argument("--flat", action="store_true", help="Use legacy audio/en/<name> paths")
    args = parser.parse_args()
    target = args.output / "audio/en"
    if target.exists() and not args.flat:
        if any(file.is_file() and file.suffix.lower() in (".mp3", ".wav") and
               "a" <= file.name[:1].lower() <= "z" for file in target.iterdir()):
            raise ValueError("Existing flat audio: use migrate_audio_pack.py or a fresh output directory")
    target.mkdir(parents=True, exist_ok=True)
    entries = []
    for source in sorted(args.source.glob("*")):
        if not source.is_file() or source.suffix.lower() not in (".mp3", ".wav"):
            continue
        if "%" in source.stem:
            raise ValueError("Already encoded filename: use migrate_audio_pack.py for prepared audio")
        name = audio_name(source.stem, source.suffix)
        data = source.read_bytes()
        if len(data) < 32 or len(data) > 512 * 1024:
            raise ValueError(f"Audio file must be 32..524288 bytes: {source.name}")
        relative = audio_relative_path(name, flat=args.flat)
        destination = args.output / relative
        destination.parent.mkdir(parents=True, exist_ok=True)
        if destination.exists() and destination.read_bytes() != data:
            raise FileExistsError(f"Existing different audio preserved: {destination}")
        if not destination.exists():
            with destination.open("xb") as output:
                output.write(data)
        entries.append({"word": source.stem, "file": relative, "bytes": len(data), "sha256": hashlib.sha256(data).hexdigest()})
    (args.output / "audio-pack.json").write_text(json.dumps(entries, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    print(f"Prepared {len(entries)} pronunciation files. Copy audio/ to your FAT32 SD root.")


if __name__ == "__main__":
    main()
