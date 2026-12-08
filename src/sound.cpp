#include "ui.h"
#include <mmsystem.h>

void SoundPlay(int id)
{
    if (!g_hInst) return;
    PlaySoundW(MAKEINTRESOURCEW(id), g_hInst,
               SND_RESOURCE | SND_ASYNC | SND_NODEFAULT);
}
