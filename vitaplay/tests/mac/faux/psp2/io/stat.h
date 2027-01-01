#pragma once
#include "fcntl.h"
typedef struct { SceOff st_size; long long st_mtime_s; } SceIoStatFaux;
#undef st_mtime
typedef struct { SceOff st_size; long long st_mtime; } SceIoStat;
static inline int sceIoGetstat(const char *p, SceIoStat *o) { FILE *f = fopen(p, "rb"); if (!f) return -1; struct stat s; fstat(fileno(f), &s); fclose(f); o->st_size = s.st_size; o->st_mtime = s.st_mtimespec.tv_sec; return 0; }
