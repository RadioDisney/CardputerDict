CardputerDict pronunciation

Place user-supplied MP3 or PCM WAV (8/16-bit, mono/stereo, 8..48kHz) in audio/en/<initial>/, e.g. audio/en/a/apple.mp3.
If the corresponding letter directory does not exist, the device uses legacy audio/en/<name>.
If it exists, missing files fall through to cache/online without scanning the flat directory.
Non-letter prefixes keep the flat layout.
Limit: 512KB/file, max 30 seconds. Filename: lowercase English headword; percent-encode spaces/apostrophes/periods.
Use tools/prepare_audio_pack.py to prepare letter directories (--flat for older firmware).
Input to prepare_audio_pack.py must use original headword names (Don't.mp3), not already encoded names (don%27t.mp3).
USB tools/install_audio.py follows the existing SD layout for that initial.

Migrate an existing pack/SD with: python3 tools/migrate_audio_pack.py /path/to/root
Add --apply after reviewing the plan. Audio files are moved, not copied; names and bytes are preserved.
The tool rebuilds audio/en, keeps the old directory structure at audio/en.before-letter-directories,
and updates an optional audio-pack.json. Confirm playback before cleaning up the old directory structure.
Do not only delete flat files inside the old en directory: deleted FAT32 directory entries can still slow lookup.
Manual migration: rename old en, create a fresh en, then move letter directories into it.
After manual moves, --manifest-only --apply repairs the manifest without moving audio.
FAT32 directory lookup is case-insensitive; generated letter directories use lowercase.

Fn+P: speak/stop. Fn+W: configure 2.4GHz WiFi on device. Fn+= / Fn+-: volume.
The device checks audio/en/, then audio/cache/en/, then (if configured) downloads over verified HTTPS and caches on SD.
WiFi is off at boot and after download. User WiFi credentials stay in device NVS, not in this directory.
No third-party pronunciation recordings are included in the public data package.
