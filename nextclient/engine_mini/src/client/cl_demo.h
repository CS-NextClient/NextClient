#pragma once

using DemoSoundReadFunc = int (*)(void* output, int size, void* file);
using DemoPlaySoundFunc = void (*)(int channel, char* sample, float attenuation, float volume, int flags, int pitch);

void CL_Stop_f();
void CL_DemoParseSound();
void CL_DemoParseSound(void* demo_file, DemoSoundReadFunc read, DemoPlaySoundFunc play_sound);
