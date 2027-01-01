#pragma once
#include <unistd.h>
extern unsigned long long allumee_us;
#define sceKernelGetSystemTimeWide() allumee_us
#define sceKernelDelayThread usleep
