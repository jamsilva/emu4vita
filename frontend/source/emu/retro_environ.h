#ifndef __M_RETRO_ENVIRON_H__
#define __M_RETRO_ENVIRON_H__

#include <libretro.h>

void Retro_RequestUpdateVariable();
void Retro_RequestUpdateOptionsDisplay();
void Retro_UpdateAudioBufferStatus(void);

#endif
