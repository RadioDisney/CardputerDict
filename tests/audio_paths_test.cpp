#include "audio_paths.h"
#include <cassert>
#include <iostream>
#include <set>
#include <vector>

int main() {
    std::set<std::string> directories, files;
    std::vector<std::string> checked, attempted;
    auto isDirectory = [&](const std::string& path) {
        checked.push_back(path);
        return directories.count(path) != 0;
    };
    auto play = [&](const std::string& path) {
        attempted.push_back(path);
        return files.count(path) != 0;
    };
    auto reset = [&] { checked.clear(); attempted.clear(); };

    // Old cards: fall back to the flat MP3, then WAV, then cache.
    files = {"/audio/en/apple.mp3"};
    assert(pronunciation::playLocalAudio("apple", isDirectory, play));
    assert(checked == std::vector<std::string>{"/audio/en/a"});
    assert(attempted == std::vector<std::string>{"/audio/en/apple.mp3"});
    reset(); files = {"/audio/en/apple.wav"};
    assert(pronunciation::playLocalAudio("apple", isDirectory, play));
    assert((attempted == std::vector<std::string>{"/audio/en/apple.mp3", "/audio/en/apple.wav"}));

    // A letter directory takes priority over a flat file.
    reset(); directories = {"/audio/en/a"};
    files = {"/audio/en/a/apple.mp3", "/audio/en/apple.mp3"};
    assert(pronunciation::playLocalAudio("apple", isDirectory, play));
    assert(attempted == std::vector<std::string>{"/audio/en/a/apple.mp3"});
    reset(); files = {"/audio/en/a/apple.wav", "/audio/en/apple.mp3"};
    assert(pronunciation::playLocalAudio("apple", isDirectory, play));
    assert((attempted == std::vector<std::string>{"/audio/en/a/apple.mp3", "/audio/en/a/apple.wav"}));

    // Missing sharded audio must not scan the flat directory.
    reset(); files = {"/audio/en/apple.mp3", "/audio/cache/en/apple.mp3"};
    assert(pronunciation::playLocalAudio("apple", isDirectory, play));
    assert((attempted == std::vector<std::string>{"/audio/en/a/apple.mp3", "/audio/en/a/apple.wav", "/audio/cache/en/apple.mp3"}));
    reset(); files = {"/audio/en/apple.mp3"};
    assert(!pronunciation::playLocalAudio("apple", isDirectory, play));
    assert(attempted.size() == 3);

    // Layout is selected per letter; non-letter prefixes remain flat.
    reset(); files = {"/audio/en/yesterday.mp3"};
    assert(pronunciation::playLocalAudio("yesterday", isDirectory, play));
    assert(attempted == std::vector<std::string>{"/audio/en/yesterday.mp3"});
    reset(); files = {"/audio/en/3d.mp3"};
    assert(pronunciation::playLocalAudio("3d", isDirectory, play));
    assert(checked.empty());
    assert(attempted == std::vector<std::string>{"/audio/en/3d.mp3"});
    assert(pronunciation::userAudioDirectory("Apple.mp3", isDirectory) == "/audio/en/a");
    std::cout << "Audio path tests passed: letter directories, legacy layouts, WAV and cache fallback.\n";
}
