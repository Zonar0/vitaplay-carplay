/* Fake Vita system calls, to run journaux.c on the Mac. */
#pragma once
#include <fcntl.h>
#include <stdio.h>
#include <sys/stat.h>
#include <unistd.h>
typedef int SceUID; typedef long long SceOff;
#define SCE_O_RDONLY O_RDONLY
#define SCE_O_WRONLY O_WRONLY
#define SCE_O_CREAT O_CREAT
#define SCE_O_TRUNC O_TRUNC
#define SCE_SEEK_SET SEEK_SET
#define sceIoOpen(p, f, m) open(p, f, 0644)
#define sceIoLseek(fd, o, w) ((SceOff)lseek(fd, o, w))
#define sceIoRead(fd, b, n) ((int)read(fd, b, n))
#define sceIoWrite(fd, b, n) ((int)write(fd, b, n))
#define sceIoClose close
#define sceIoRemove unlink
