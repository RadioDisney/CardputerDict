CardputerDict pronunciation

Place MP3 or PCM WAV in letter directories, e.g. audio/en/a/apple.mp3.
No letter directory: use the old audio/en/<name> path. Missing audio in an existing letter directory: try cache/online.
Non-letter prefixes stay flat. FAT32 names are case-insensitive.
Limit: 512KB/file, max 30 seconds. WAV: 8/16-bit, mono/stereo, 8..48kHz.
Names: lowercase headwords; percent-encode spaces/apostrophes/periods.

prepare_audio_pack.py prepares original recordings; --flat supports older firmware.
Already encoded names (don%27t.mp3) should use migrate_audio_pack.py.

python3 tools/migrate_audio_pack.py /path/to/SD-or-pack-root          # preview
python3 tools/migrate_audio_pack.py /path/to/SD-or-pack-root --apply  # move

Migration rebuilds en, moves audio and updates audio-pack.json. The old directory structure stays in en.before-letter-directories.
Manual migration: rename old en, create a new en, then move letter directories into it.
Deleting old files alone can leave FAT32 directory entries that slow lookup.
After manual moves, --manifest-only --apply repairs the manifest.
USB install_audio.py follows the existing letter/flat layout.

Fn+P: speak/stop. Fn+W: configure 2.4GHz WiFi. Fn+= / Fn+-: volume.
Lookup: user audio, audio/cache/en, then verified HTTPS if WiFi is configured.
WiFi is off at boot and after download. Credentials stay in device NVS.
No third-party recordings are included.
