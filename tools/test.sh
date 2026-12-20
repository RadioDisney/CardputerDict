#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
mkdir -p build/tests
c++ -std=c++17 -Wall -Wextra -Werror -fsanitize=address,undefined -g -I include tests/keyboard_scan_test.cpp -o build/tests/keyboard_scan_test
build/tests/keyboard_scan_test
c++ -std=c++17 -Wall -Wextra -Werror -fsanitize=address,undefined -g -I include tests/key_repeat_test.cpp -o build/tests/key_repeat_test
build/tests/key_repeat_test
c++ -std=c++17 -Wall -Wextra -Werror -fsanitize=address,undefined -g -I include tests/audio_paths_test.cpp -o build/tests/audio_paths_test
build/tests/audio_paths_test
c++ -std=c++17 -Wall -Wextra -Werror -fsanitize=address,undefined -g -I include tests/audio_core_test.cpp -o build/tests/audio_core_test
build/tests/audio_core_test
c++ -std=c++17 -Wall -Wextra -Werror -fsanitize=address,undefined -g -I include tests/index_cache_test.cpp -o build/tests/index_cache_test
build/tests/index_cache_test sdcard/dictionaries/demo
c++ -std=c++17 -Wall -Wextra -Werror -fsanitize=address,undefined -g -I include tests/ui_text_test.cpp -o build/tests/ui_text_test
build/tests/ui_text_test
c++ -std=c++17 -Wall -Wextra -Werror -fsanitize=address,undefined -g -I include tests/ime_layout_test.cpp -o build/tests/ime_layout_test
build/tests/ime_layout_test
c++ -std=c++17 -Wall -Wextra -Werror -fsanitize=address,undefined -g -I include tests/core_test.cpp -o build/tests/core_test
build/tests/core_test sdcard/dictionaries/demo
c++ -std=c++17 -Wall -Wextra -Werror -fsanitize=address,undefined -g -I include tests/device_profile_test.cpp -o build/tests/device_profile_test
build/tests/device_profile_test
c++ -std=c++17 -Wall -Wextra -Werror -fsanitize=address,undefined -g -I include tests/wiki_core_test.cpp -o build/tests/wiki_core_test
build/tests/wiki_core_test
c++ -std=c++17 -Wall -Wextra -Werror -fsanitize=address,undefined -g -I include tests/dictionary_sources_test.cpp -o build/tests/dictionary_sources_test
build/tests/dictionary_sources_test
c++ -std=c++17 -Wall -Wextra -Werror -fsanitize=address,undefined -g -I include tests/navigation_keys_test.cpp -o build/tests/navigation_keys_test
build/tests/navigation_keys_test
c++ -std=c++17 -Wall -Wextra -Werror -fsanitize=address,undefined -g -I include tests/text_selection_test.cpp -o build/tests/text_selection_test
build/tests/text_selection_test
c++ -std=c++17 -Wall -Wextra -Werror -fsanitize=address,undefined -g -I include tests/cursor_blink_test.cpp -o build/tests/cursor_blink_test
build/tests/cursor_blink_test
c++ -std=c++17 -Wall -Wextra -Werror -fsanitize=address,undefined -g -I include tests/navigation_repeat_test.cpp -o build/tests/navigation_repeat_test
build/tests/navigation_repeat_test
c++ -std=c++17 -Wall -Wextra -Werror -fsanitize=address,undefined -g -I include tests/backlight_test.cpp -o build/tests/backlight_test
build/tests/backlight_test
c++ -std=c++17 -Wall -Wextra -Werror -fsanitize=address,undefined -g -I include tests/favorites_test.cpp -o build/tests/favorites_test
build/tests/favorites_test
c++ -std=c++17 -Wall -Wextra -Werror -fsanitize=address,undefined -g -I include tests/recent_history_test.cpp -o build/tests/recent_history_test
build/tests/recent_history_test
python3 -m unittest discover -s tests -p 'test_*.py' -v
if [ -f sdcard/dictionaries/ecdict.ifo ]; then
    build/tests/core_test sdcard/dictionaries/ecdict
    build/tests/index_cache_test sdcard/dictionaries/ecdict
fi
if [ -f sdcard/dictionaries/cedict.ifo ]; then
    build/tests/core_test sdcard/dictionaries/cedict 苹果 apple
    build/tests/core_test sdcard/dictionaries/cedict 蘋果 apple
    build/tests/core_test sdcard/dictionaries/pinyin pingguo 苹果
    build/tests/index_cache_test sdcard/dictionaries/cedict
    build/tests/index_cache_test sdcard/dictionaries/pinyin
fi
