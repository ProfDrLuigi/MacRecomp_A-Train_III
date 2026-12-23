// Build host only. The runtime has already verified the loaded module digest.
#include "macrecomp/m68k.h"
#include "loaded_module_signature.h"
#include <stdio.h>
#include <stdlib.h>
void register_loaded_audio_driver(uint32_t base) {
    FILE *f=fopen("work/atrain-diagnostic/module_capture.bin","wb");
    if (!f || fwrite(M.mem+base,1,AUDIO_DRIVER_SIZE,f)!=AUDIO_DRIVER_SIZE || fclose(f)) exit(2);
    exit(0);
}
