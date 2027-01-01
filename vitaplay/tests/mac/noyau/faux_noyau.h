/* The bare minimum of the Vita kernel to compile the real plugin on the Mac. */
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef int SceUID; typedef unsigned SceSize; typedef int64_t SceInt64; typedef int tai_hook_ref_t;
typedef int (*SceKernelThreadEntry)(SceSize, void *);
typedef struct { union { unsigned char data[16]; struct { unsigned char id, unk1; unsigned short unk2; unsigned unk3, mac0, mac1; }; }; } SceBtEvent;
typedef struct { SceSize size; SceUID modid; unsigned module_nid; } tai_module_info_t;
typedef struct { void *vaddr; } seg_faux;
typedef struct { SceSize size; seg_faux segments[4]; } SceKernelModuleInfo;
#define KERNEL_PID 0x10005
#define SCE_KERNEL_START_SUCCESS 0
#define SCE_KERNEL_STOP_SUCCESS 0
#define SCE_O_RDONLY 1
#define SCE_O_WRONLY 2
#define SCE_O_CREAT 0x200
#define SCE_O_APPEND 0x100
#define SCE_O_TRUNC 0x400
#define TAI_CONTINUE(t, ref, ...) ((t)0)
int ksceIoOpen(const char *, int, int); int ksceIoRead(int, void *, unsigned); int ksceIoWrite(int, const void *, unsigned);
int ksceIoClose(int); int ksceIoMkdir(const char *, int);
SceInt64 ksceKernelGetSystemTimeWide(void);
int ksceKernelDelayThread(unsigned); int ksceKernelDelayThreadCB(unsigned);
int ksceKernelCreateCallback(const char *, int, void *, void *); int ksceKernelDeleteCallback(int);
int ksceKernelCreateThread(const char *, SceKernelThreadEntry, int, SceSize, int, int, void *);
int ksceKernelStartThread(int, SceSize, void *); int ksceKernelWaitThreadEnd(int, void *, void *); int ksceKernelDeleteThread(int);
int ksceKernelGetModuleInfo(int, int, SceKernelModuleInfo *);
int ksceKernelCopyToUser(void *, const void *, unsigned); int ksceKernelCopyFromUser(void *, const void *, unsigned);
int taiGetModuleInfoForKernel(int, const char *, tai_module_info_t *);
int taiHookFunctionOffsetForKernel(int, tai_hook_ref_t *, int, int, int, int, const void *); int taiHookReleaseForKernel(int, tai_hook_ref_t);
int ksceBtGetConfiguration(void); int ksceBtSetInquiryScan(int); int ksceBtStartInquiry(void); int ksceBtStopInquiry(void);
int ksceBtStartConnect(unsigned, unsigned); int ksceBtStartDisconnect(unsigned, unsigned); int ksceBtDeleteRegisteredInfo(unsigned, unsigned);
int ksceBtReplyUserConfirmation(unsigned, unsigned, int); int ksceBtReplyPinCode(unsigned, unsigned, unsigned char *, SceSize);
int ksceBtReadEvent(SceBtEvent *, int); int ksceBtRegisterCallback(int, int, int, int); int ksceBtUnregisterCallback(int);
int ksceBtSendL2capEchoRequestForTest(int, int, int, int);
