#ifndef MACRECOMP_MUSIC_H
#define MACRECOMP_MUSIC_H
#include <stdint.h>
int mr_music_modern(void);
void mr_music_choose(int enabled);
void mr_music_register_driver(uint32_t base);
int mr_music_driver_call(uint32_t address,uint32_t stack);
void mr_music_pump(void);
void mr_music_pause(int paused);
void mr_music_shutdown(void);
#endif
