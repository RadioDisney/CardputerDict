#pragma once
#include <string>
#include <initializer_list>

namespace pronunciation {
// The key is an encoded filename or a normalized, encoded word.
// Non-letter prefixes retain the original flat layout.
template<class IsDirectory>
std::string userAudioDirectory(const std::string& key, IsDirectory isDirectory) {
    if (!key.empty()) {
        char initial = key.front();
        if (initial >= 'A' && initial <= 'Z') initial += 'a' - 'A';
        if (initial >= 'a' && initial <= 'z') {
            const std::string directory = std::string("/audio/en/") + initial;
            if (isDirectory(directory)) return directory;
        }
    }
    return "/audio/en";
}

template<class IsDirectory, class Play>
bool playLocalAudio(const std::string& key, IsDirectory isDirectory, Play play) {
    const auto directory = userAudioDirectory(key, isDirectory);
    for (const auto& path : {directory + "/" + key + ".mp3",
                             directory + "/" + key + ".wav",
                             "/audio/cache/en/" + key + ".mp3"}) {
        if (play(path)) return true;
    }
    return false;
}
} // namespace pronunciation
