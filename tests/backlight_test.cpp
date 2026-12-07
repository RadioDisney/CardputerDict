#include "backlight.h"
#include <cassert>
#include <cmath>
#include <iostream>
#include <limits>
int main() {
    using namespace backlight;
    assert(clampLevel(std::numeric_limits<int>::min())==1);
    assert(clampLevel(std::numeric_limits<int>::max())==16);
    assert(pwm(1)==28 && pwm(12)==141 && pwm(16)==255);
    int value=kDefaultLevel;
    for(int i=0;i<25;++i)value=adjust(value,-1);
    assert(value==1 && pwm(value)>0);
    for(int i=0;i<25;++i)value=adjust(value,1);
    assert(value==16);
    for(int i=1;i<=16;++i) {
        const double ideal=28*std::pow(255.0/28,(i-1)/15.0);
        assert(std::abs(int(pwm(i))-ideal)<=.5);
        if(i<16)assert(pwm(i)<pwm(i+1));
    }
    assert(adjust(8,0)==8 && adjust(8,1)==9 && adjust(8,-1)==7);
    assert(fromPercent(0)==1 && fromPercent(60)==13 && fromPercent(100)==16);
    assert(fromPercent(-20)==1 && fromPercent(500)==16);
    assert(fromLegacyLevel(8)==1 && pwm(fromLegacyLevel(8))==28);
    assert(fromLegacyLevel(1)==1 && fromLegacyLevel(16)==16);
    assert(fromLegacyLevel(14)==12);
    for(int level=1;level<=16;++level)assert(fromPwm(pwm(level))==level);
    std::cout<<"Backlight passed:16 distinct log-spaced levels, bounds, nonzero minimum, one-level steps and legacy settings migration.\n";
}
