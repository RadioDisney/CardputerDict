#!/usr/bin/env python3
"""Move an existing audio/en pack into letter directories without copying audio.

Names are preserved, including percent escapes. Rebuilds the en parent directory
and updates an optional audio-pack.json. Preview by default; --apply performs the
moves. --manifest-only repairs a manifest after audio has already been moved.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path, PurePosixPath
from audio_names import audio_relative_path


def digest(path):
    sha = hashlib.sha256()
    with path.open("rb") as stream:
        for chunk in iter(lambda: stream.read(65536), b""):
            sha.update(chunk)
    return sha.hexdigest()


def plan(root):
    root = root.resolve(strict=True)
    audio = root / "audio"
    source = audio / "en"
    if audio.is_symlink() or source.is_symlink() or not source.is_dir():
        raise ValueError("Expected a real audio/en directory under the selected root")
    files, directories, destinations = [], set(), {}
    for path in sorted(source.rglob("*")):
        if path.is_symlink():
            raise ValueError(f"Symlink refused: {path}")
        relative = path.relative_to(source)
        parts = relative.parts
        if len(parts[0]) == 1 and "a" <= parts[0].lower() <= "z":
            target = Path(parts[0].lower(), *parts[1:])
        else:
            target = relative
        if path.is_dir():
            directories.add(target)
            continue
        if not path.is_file():
            raise ValueError(f"Unsupported entry: {path}")
        if len(parts) == 1 and path.suffix.lower() in (".mp3", ".wav"):
            target = Path(*PurePosixPath(audio_relative_path(path.name)).parts[2:])
        key = target.as_posix().casefold()
        if key in destinations:
            raise FileExistsError(f"Conflicting destination: {target}")
        info = (relative, target, path.stat().st_size, digest(path))
        destinations[key] = info
        files.append(info)
        directories.update(parent for parent in target.parents if parent != Path("."))
    for directory in directories:
        if directory.as_posix().casefold() in destinations:
            raise FileExistsError(f"File conflicts with directory: {directory}")
    manifest = root / "audio-pack.json"
    payload = None
    if manifest.is_symlink():
        raise ValueError("Manifest symlink refused")
    if manifest.exists():
        original = json.loads(manifest.read_text(encoding="utf-8"))
        if not isinstance(original, list):
            raise ValueError("Expected an array in audio-pack.json")
        updated = []
        source_map = {relative.as_posix().casefold(): target for relative, target, _, _ in files}
        for entry in original:
            if not isinstance(entry, dict) or not isinstance(entry.get("file"), str):
                raise ValueError("Invalid manifest entry")
            item = dict(entry)
            stored = PurePosixPath(item["file"])
            if stored.is_absolute() or ".." in stored.parts or "\\" in item["file"]:
                raise ValueError("Unsafe manifest path")
            if stored.parts[:2] == ("audio", "en"):
                relative = PurePosixPath(*stored.parts[2:])
                target = source_map.get(relative.as_posix().casefold())
                if target is None:
                    # Also repair stale flat paths after manual directory migration.
                    target = Path(*PurePosixPath(audio_relative_path(relative.name)).parts[2:])
                info = destinations.get(target.as_posix().casefold())
                if info is None:
                    raise FileNotFoundError(f"Manifest audio missing: {item['file']}")
                _, target, size, sha = info
                if ("bytes" in item and item["bytes"] != size) or ("sha256" in item and item["sha256"].lower() != sha):
                    raise ValueError(f"Manifest content differs: {item['file']}")
                item["file"] = "audio/en/" + target.as_posix()
            updated.append(item)
        if updated != original:
            payload = json.dumps(updated, ensure_ascii=False, indent=2) + "\n"
    return root, source, files, directories, payload


def write_manifest(root, payload):
    if payload is None:
        return
    manifest = root / "audio-pack.json"
    temporary = root / "audio-pack.json.letters.tmp"
    # Exclusive creation protects a previous interrupted run's temporary file.
    with temporary.open("x", encoding="utf-8", newline="\n") as stream:
        stream.write(payload)
    try:
        os.replace(temporary, manifest)
    finally:
        if temporary.exists():
            temporary.unlink()


def migrate(root, apply=False, manifest_only=False):
    root, source, files, directories, payload = plan(Path(root))
    backup = source.with_name("en.before-letter-directories")
    if (root / "audio-pack.json.letters.tmp").exists():
        raise FileExistsError("Manifest temporary file exists; inspect it before retrying")
    if manifest_only:
        if any(relative != target for relative, target, _, _ in files):
            raise ValueError("Audio still needs migration; omit --manifest-only")
    elif backup.exists():
        raise FileExistsError(f"Backup already exists; inspect or rename it before retrying: {backup}")
    result = {"files": len(files), "bytes": sum(info[2] for info in files),
              "manifest_updated": payload is not None, "applied": apply,
              "mode": "manifest-only" if manifest_only else "move"}
    if not apply:
        return result
    if manifest_only:
        write_manifest(root, payload)
        return result
    source.rename(backup)
    moved = []
    try:
        source.mkdir()
        for directory in sorted(directories, key=lambda path: (len(path.parts), path.as_posix())):
            (source / directory).mkdir(parents=True, exist_ok=True)
        for relative, target, size, sha in files:
            destination = source / target
            if destination.exists():
                raise FileExistsError(f"Destination appeared during migration: {destination}")
            (backup / relative).rename(destination)
            moved.append((relative, target))
            if destination.stat().st_size != size or digest(destination) != sha:
                raise RuntimeError(f"Moved file verification failed: {target}")
        write_manifest(root, payload)
    except Exception:
        # Put moved files back and remove only directories created by this run.
        for relative, target in reversed(moved):
            (source / target).rename(backup / relative)
        for directory in sorted(directories, key=lambda path: len(path.parts), reverse=True):
            path = source / directory
            if path.exists():
                path.rmdir()
        if source.exists():
            source.rmdir()
        backup.rename(source)
        raise
    result["backup"] = str(backup)
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("root", type=Path, help="SD or prepared pack root containing audio/en")
    parser.add_argument("--apply", action="store_true", help="Move files and update the manifest after validation")
    parser.add_argument("--manifest-only", action="store_true", help="Only repair the manifest of an already migrated pack")
    args = parser.parse_args()
    result = migrate(args.root, args.apply, args.manifest_only)
    print(json.dumps(result, ensure_ascii=False, indent=2))
    if not args.apply:
        print("Preview only. Add --apply to perform this plan.")


if __name__ == "__main__":
    main()
