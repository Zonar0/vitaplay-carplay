#pragma once
typedef struct { unsigned long long tick; } SceRtcTick;
static inline int sceRtcConvertDateTimeToTick(const long long *t, SceRtcTick *r) { r->tick = (unsigned long long)*t * 1000000ull; return 0; }
