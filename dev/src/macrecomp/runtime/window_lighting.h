#ifndef MR_WINDOW_LIGHTING_H
#define MR_WINDOW_LIGHTING_H
#include <stdint.h>

static unsigned scatter(unsigned v){
    v^=v>>16;v*=0x7feb352du;v^=v>>15;v*=0x846ca68bu;return v^(v>>16);
}

// 40% steady on, 40% steady off, 20% changing at independent real-time
// intervals. Half the changing rooms start lit, giving 50% on average.
static unsigned window_key(unsigned salt,unsigned cell,unsigned night){
    return scatter(salt+cell*0x9e3779b9u+night*0x81285eabu);
}
static int window_light(unsigned key,uint64_t elapsed){
    unsigned group=key%10;
    if(group<4)return 255;
    if(group>=6)return 0;
    int initial=group==4?255:0;
    // Stagger the first change across the early evening, then use a
    // separate cadence per room. All times are real milliseconds.
    unsigned first=2000+scatter(key^0x49d837d5u)%20001;
    if(elapsed<first)return initial;
    unsigned period=20000+scatter(key^0xbc1a4f3du)%20001;
    uint64_t time=elapsed-first;
    int from=(time/period)&1 ? 255-initial : initial;
    unsigned phase=time%period;
    if(phase>=4000)return 255-from;
    double t=phase/4000.;
    return (int)(from+(255-2*from)*t*t*(3.-2.*t)+.5);
}
#endif
