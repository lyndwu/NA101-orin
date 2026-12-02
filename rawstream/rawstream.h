//! \file
//! \brief NvStreams rawstream header file.
//!
//! \copyright
//! SPDX-FileCopyrightText: Copyright (c) 2020-2025 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
//! SPDX-License-Identifier: LicenseRef-NvidiaProprietary
//!
//! NVIDIA CORPORATION, its affiliates and licensors retain all intellectual
//! property and proprietary rights in and to this material, related
//! documentation and any modifications thereto. Any use, reproduction,
//! disclosure or distribution of this material and related documentation
//! without an express license agreement from NVIDIA CORPORATION or
//! its affiliates is strictly prohibited.

#ifndef _rawstream_h
#define _rawstream_h

#include <unistd.h>
#include <pthread.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <assert.h>
#include <errno.h>
#include <nvscisync.h>
#include <nvscibuf.h>

// CUDA headers - only include when CUDA support is available
#ifdef RAWSTREAM_CUDA_SUPPORTED
#include "cuda.h"
#include "cuda_runtime_api.h"
#endif

// Constants controlling configuration
#define totalFrames   32U
#define totalBuffers   4U
#define HANDSHAKE_VALUE 12345
#define CRASH_INJECTION_EXIT_CODE 42  // Exit code for simulated consumer crashes in testing
// Infinite timeout for NvSciSyncFenceWait() - blocks until fence is signaled
// Value of -1 means wait forever (per NvSciSync API documentation)
#define FENCE_WAIT_INFINITE (-1L)

#if defined(__x86_64__)
#define cuDeviceGetUuid           cuDeviceGetUuid_v2
#endif

// Sync/Buf modules
extern NvSciSyncModule   syncModule;
extern NvSciBufModule    bufModule;

// Global configuration
extern int late_attach;
extern bool cpu_mode;
#ifdef NVSCI_RAWSTREAM_CRASH_RECOVERY
extern int crash_frame;
extern bool crash_recovery_mode;
#endif

// Exchanged sync info
extern NvSciSyncAttrList producerSignalAttrs;
extern NvSciSyncAttrList consumerSignalAttrs;
extern NvSciSyncAttrList producerWaitAttrs;
extern NvSciSyncAttrList consumerWaitAttrs;
extern NvSciSyncAttrList prodToConsAttrs;
extern NvSciSyncAttrList consToProdAttrs;
extern NvSciSyncObj      consumerSignalObj;
extern NvSciSyncObj      producerSignalObj;
extern NvSciSyncObj      consumerWaitObj;
extern NvSciSyncObj      producerWaitObj;

// Exchanged buf info
extern NvSciBufAttrList  producerWriteAttrs;
extern NvSciBufAttrList  consumerReadAttrs;
extern NvSciBufAttrList  combinedBufAttrs;

// Dummy CUDA types for builds without CUDA support
#ifndef RAWSTREAM_CUDA_SUPPORTED
typedef int cudaError_t;
typedef void* cudaStream_t;
typedef void* cudaExternalSemaphore_t;
typedef void* cudaExternalMemory_t;
typedef struct { char data[16]; } CUuuid;
#endif

// CUDA info common to producer and consumer
typedef struct {
    int                     deviceId;
    CUuuid                  uuid;
    cudaStream_t            stream;
    cudaExternalSemaphore_t signalerSem;
    cudaExternalSemaphore_t waiterSem;
    NvSciBufType            bufType;
    uint64_t                bufSize;
    uint8_t*                bufCopy;
} CudaClientInfo;

// CPU info for CPU-mode operation (CUDA alternative)
// Used by any producer/consumer when -C flag is specified
typedef struct {
    NvSciBufType            bufType;
    uint64_t                bufSize;
    uint8_t*                bufCopy;
    NvSciSyncCpuWaitContext cpuWaitContext;  // Context for CPU-based fence waiting
} CpuClientInfo;

// List of buffers with status
typedef struct {
    // Buffer handle
    NvSciBufObj          obj;
    // CUDA external memory object (not used in CPU mode)
    cudaExternalMemory_t extMem;
    // Mapping into virtual memory
    uint8_t*             ptr;
    // Current owner (0 = producer, 1 = consumer)
    uint32_t             owner;
    // Fence to wait for
    NvSciSyncFence       fence;
    // Checksum for error checking
    uint32_t             crc;
} Buffer;
extern Buffer buffers[totalBuffers];

// packet data
// Note: The checksum is not, in general, needed in a real streaming
//       application. All that is required is something to identify
//       the buffer and provide the fences. See comments in the producer
//       and consumer for the reason for the checksum.
typedef struct {
    // buffer identifier
    uint32_t                          bufferId;
    // buffer checksum
    uint32_t                          crc;
    // Fence to wait for
    NvSciSyncFenceIpcExportDescriptor fenceDesc;
} Packet;

// IPC related info
typedef struct {
    // NvSciIpc handle
    NvSciIpcEndpoint            endpoint;
    // IPC channel info
    struct NvSciIpcEndpointInfo info;

    // QNX: Channel id to get event
    int32_t chId;
    // QNX: Connection id to send event in library
    int32_t connId;
    // Linux: IPC event fd
    int32_t ipcEventFd;
} IpcWrapper;
extern IpcWrapper ipcWrapper;

// CUDA data types
typedef struct cudaExternalSemaphoreHandleDesc cudaExternalSemaphoreHandleDesc;
typedef struct cudaExternalMemoryHandleDesc cudaExternalMemoryHandleDesc;
typedef struct cudaExternalMemoryBufferDesc cudaExternalMemoryBufferDesc;
typedef struct cudaExternalSemaphoreWaitParams cudaExternalSemaphoreWaitParams;
typedef struct cudaExternalSemaphoreSignalParams cudaExternalSemaphoreSignalParams;

// Utility functions
extern uint32_t GenerateCRC(uint8_t* data, uint32_t width, uint32_t height, uint32_t pitch);

// Thread function pointer type
typedef void* (*ThreadFunc)(void*);

// Thread functions
extern void* producerFunc(void*);
#ifdef NVSCI_RAWSTREAM_CRASH_RECOVERY
extern void* producerFuncCrashRecovery(void*);  // Crash recovery support
#endif
extern void* consumerFunc(void*);

// IPC functions
extern NvSciError ipcInit(const char* endpointName, IpcWrapper* ipcWrapper);
extern NvSciError ipcSend(IpcWrapper* ipcWrapper, const void* buf, const size_t size);
extern NvSciError ipcRecvFill(IpcWrapper* ipcWrapper, void* buf, const size_t size);
extern NvSciError ipcRecvFillWithTimeout(IpcWrapper* ipcWrapper, void* buf, const size_t size, int timeout_sec);  // Currently only used for Linux crash recovery
extern void ipcDeinit(IpcWrapper* ipcWrapper);

// Peer location info
extern uint32_t peerSocId;
extern uint32_t peerVmId;

// CUDA-specific operations (only available when CUDA support is compiled in)
#ifdef RAWSTREAM_CUDA_SUPPORTED
// CUDA function declarations (implemented in rawstream_cuda.c)
extern bool setupCuda(CudaClientInfo* info);
extern bool setupCudaSync(CudaClientInfo* info,
                          NvSciSyncObj sciSignalObj,
                          NvSciSyncObj sciWaitObj);
extern bool setupCudaBufAttr(CudaClientInfo* info,
                             NvSciBufAttrList attrs);
extern bool setupCudaBuffer(CudaClientInfo* info,
                            Buffer* buf);
extern bool waitCudaFence(CudaClientInfo* info,
                          Buffer* buf);
extern bool signalCudaFence(CudaClientInfo* info,
                            Buffer* buf);
extern void deinitCuda(CudaClientInfo* info);
extern void deinitCudaBuffer(Buffer* buf, int num);
extern void deinitCudaBufferMappings(Buffer* buf, int num);
#endif // RAWSTREAM_CUDA_SUPPORTED

// CPU-specific operations
extern bool setupCpu(CpuClientInfo* info);
extern bool setupCpuSyncAttrs(NvSciSyncModule syncModule,
                              NvSciSyncAttrList* signalAttrs,
                              NvSciSyncAttrList* waitAttrs);
extern bool setupCpuBufAttr(CpuClientInfo* info,
                            NvSciBufAttrList attrs);
extern bool setupCpuBuffer(CpuClientInfo* info,
                           Buffer* buf);
extern bool waitCpuFence(CpuClientInfo* info,
                         Buffer* buf);
extern bool signalCpuFence(NvSciSyncObj syncObj,
                           Buffer* buf);
extern bool renderCpu(CpuClientInfo* info,
                      Buffer* buf,
                      uint32_t frameNum);
extern void deinitCpu(CpuClientInfo* info);
extern void deinitCpuBuffer(Buffer* buf, int num);
extern void deinitCpuBufferMappings(Buffer* buf, int num);

#endif // _rawstream_h
