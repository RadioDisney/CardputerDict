#pragma once
#include <array>
#include <cstdint>

namespace backlight {
constexpr int kMinimumLevel=1, kMaximumLevel=16, kDefaultLevel=12;
// Equal steps in log(PWM): round(28 * (255/28)^((level-1)/15)).
// Keep a nonzero dim setting and round once at build time, with no pow() in UI.
inline constexpr std::array<uint8_t,16> kPwm{{28,32,38,44,50,58,68,79,91,105,122,141,164,190,220,255}};
constexpr uint8_t clampLevel(int level) {
    return uint8_t(level<kMinimumLevel?kMinimumLevel:level>kMaximumLevel?kMaximumLevel:level);
}
constexpr uint8_t pwm(int level) { return kPwm[clampLevel(level)-1]; }
constexpr uint8_t adjust(int level,int direction) {
    return clampLevel(int(clampLevel(level))+(direction<0?-1:direction>0?1:0));
}
constexpr uint8_t fromPwm(int value) {
    const int target=value<0?0:value>255?255:value;
    int best=1,distance=256;
    for(int level=1;level<=16;++level) {
        const int difference=int(pwm(level))-target;
        const int absolute=difference<0?-difference:difference;
        if(absolute<distance) {best=level;distance=absolute;}
    }
    return uint8_t(best);
}
constexpr uint8_t fromPercent(int percent) {
    return fromPwm(((percent<0?0:percent>100?100:percent)*255+50)/100);
}
constexpr uint8_t fromLegacyLevel(int level) {
    constexpr std::array<uint8_t,16> oldPwm{{4,5,7,9,12,16,21,28,37,48,64,84,111,147,193,255}};
    return fromPwm(oldPwm[clampLevel(level)-1]);
}
} // namespace backlight
