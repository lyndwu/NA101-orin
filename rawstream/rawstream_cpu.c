//! \file
//! \brief NvStreams rawstream CPU operations file.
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

#include "rawstream.h"

// Initialize CPU info
bool setupCpu(CpuClientInfo* info)
{
    fprintf(stderr, "[CPU] setupCpu: Starting CPU initialization\n");

    if (NULL == info) {
        fprintf(stderr, "[CPU] ERROR: NULL CpuClientInfo pointer\n");
        return false;
    }

    info->bufType = NvSciBufType_RawBuffer;
    info->bufSize = 0;
    info->bufCopy = NULL;
    info->cpuWaitContext = NULL;

    fprintf(stderr, "[CPU] setupCpu: Allocating CPU wait context\n");

    // Create a context for CPU-based fence waiting
    NvSciError sciErr = NvSciSyncCpuWaitContextAlloc(syncModule,
                                                     &info->cpuWaitContext);
    if (NvSciError_Success != sciErr) {
        fprintf(stderr, "[CPU] ERROR: Failed to allocate CPU wait context (0x%x)\n", sciErr);
        return false;
    }

    fprintf(stderr, "[CPU] setupCpu: CPU client initialized successfully\n");
    return true;
}

// Set up CPU-based sync attributes
bool setupCpuSyncAttrs(NvSciSyncModule syncModule,
                       NvSciSyncAttrList* signalAttrs,
                       NvSciSyncAttrList* waitAttrs)
{
    assert(syncModule && signalAttrs && waitAttrs);

    fprintf(stderr, "[CPU] setupCpuSyncAttrs: Creating CPU sync attributes\n");

    NvSciError sciErr;
    bool cpuAccess = true;
    NvSciSyncAccessPerm signalPerm = NvSciSyncAccessPerm_SignalOnly;
    NvSciSyncAccessPerm waitPerm = NvSciSyncAccessPerm_WaitOnly;

    // Create signal attribute list
    fprintf(stderr, "[CPU] setupCpuSyncAttrs: Creating signal attribute list\n");
    sciErr = NvSciSyncAttrListCreate(syncModule, signalAttrs);
    if (NvSciError_Success != sciErr) {
        fprintf(stderr, "[CPU] ERROR: Unable to create CPU signal attrs (0x%x)\n", sciErr);
        return false;
    }

    // Set CPU access and signal permission for signal attributes
    NvSciSyncAttrKeyValuePair signalKeyValue[] = {
        { NvSciSyncAttrKey_NeedCpuAccess, &cpuAccess, sizeof(cpuAccess) },
        { NvSciSyncAttrKey_RequiredPerm, &signalPerm, sizeof(signalPerm) },
    };
    sciErr = NvSciSyncAttrListSetAttrs(*signalAttrs, signalKeyValue, 2);
    if (NvSciError_Success != sciErr) {
        fprintf(stderr, "[CPU] ERROR: Unable to set CPU signal attrs (0x%x)\n", sciErr);
        NvSciSyncAttrListFree(*signalAttrs);
        return false;
    }

    // Create wait attribute list
    fprintf(stderr, "[CPU] setupCpuSyncAttrs: Creating wait attribute list\n");
    sciErr = NvSciSyncAttrListCreate(syncModule, waitAttrs);
    if (NvSciError_Success != sciErr) {
        fprintf(stderr, "[CPU] ERROR: Unable to create CPU wait attrs (0x%x)\n", sciErr);
        NvSciSyncAttrListFree(*signalAttrs);
        return false;
    }

    // Set CPU access and wait permission for wait attributes
    NvSciSyncAttrKeyValuePair waitKeyValue[] = {
        { NvSciSyncAttrKey_NeedCpuAccess, &cpuAccess, sizeof(cpuAccess) },
        { NvSciSyncAttrKey_RequiredPerm, &waitPerm, sizeof(waitPerm) },
    };
    sciErr = NvSciSyncAttrListSetAttrs(*waitAttrs, waitKeyValue, 2);
    if (NvSciError_Success != sciErr) {
        fprintf(stderr, "[CPU] ERROR: Unable to set CPU wait attrs (0x%x)\n", sciErr);
        NvSciSyncAttrListFree(*signalAttrs);
        NvSciSyncAttrListFree(*waitAttrs);
        return false;
    }

    fprintf(stderr, "[CPU] setupCpuSyncAttrs: CPU sync attributes created successfully\n");
    return true;
}

// Extract buffer attributes needed by CPU
bool setupCpuBufAttr(CpuClientInfo* info,
                     NvSciBufAttrList attrs)
{
    NvSciBufAttrKeyValuePair queryKeyValue[] = {
        { NvSciBufGeneralAttrKey_Types,  NULL, 0 },
        { NvSciBufRawBufferAttrKey_Size, NULL, 0 },
    };

    NvSciError sciErr = NvSciBufAttrListGetAttrs(attrs, queryKeyValue, 2);
    if (NvSciError_Success != sciErr) {
        fprintf(stderr, "[CPU] ERROR: Unable to query buffer type/size (0x%x)\n", sciErr);
        return false;
    }

    info->bufType = *((const NvSciBufType*)(queryKeyValue[0].value));
    info->bufSize = *((const uint64_t*)(queryKeyValue[1].value));

    // Allocate storage for a copy of the buffer contents (used for checksum validation)
    // Only allocate if not already allocated (for crash recovery with multiple consumers)
    if (NULL == info->bufCopy) {
        info->bufCopy = (uint8_t*)malloc(info->bufSize);
        if (NULL == info->bufCopy) {
            fprintf(stderr, "[CPU] ERROR: Unable to allocate buffer copy\n");
            return false;
        }
        (void)memset(info->bufCopy, 0, info->bufSize);
    }

    return true;
}

// Map NvSciBuf to CPU address space
bool setupCpuBuffer(CpuClientInfo* info,
                    Buffer* buf)
{
    (void)info;  // Unused in CPU mode, but kept for API consistency

    fprintf(stderr, "[CPU] setupCpuBuffer: Getting CPU pointer to buffer (obj=%p)\n", (void*)buf->obj);

    // Get CPU pointer to buffer
    void* cpuPtr = NULL;
    NvSciError sciErr = NvSciBufObjGetCpuPtr(buf->obj, &cpuPtr);
    if (NvSciError_Success != sciErr) {
        fprintf(stderr, "[CPU] ERROR: Unable to get CPU pointer to buffer (0x%x)\n", sciErr);
        return false;
    }

    buf->ptr = (uint8_t*)cpuPtr;
    fprintf(stderr, "[CPU] setupCpuBuffer: Got CPU pointer: %p\n", (void*)buf->ptr);

    // Note: extMem is not used in CPU mode (remains NULL)
    buf->extMem = NULL;

    return true;
}

// Wait for fence using CPU
bool waitCpuFence(CpuClientInfo* info,
                  Buffer* buf)
{
    assert(info && info->cpuWaitContext && buf);

    // Wait for the fence with infinite timeout using CPU wait context
    NvSciError sciErr = NvSciSyncFenceWait(&buf->fence,
                                           info->cpuWaitContext,
                                           FENCE_WAIT_INFINITE);
    if (NvSciError_Success != sciErr) {
        fprintf(stderr, "[CPU] ERROR: Unable to wait for fence (0x%x)\n", sciErr);
        return false;
    }

    NvSciSyncFenceClear(&buf->fence);

    return true;
}

// Generate fence from CPU
bool signalCpuFence(NvSciSyncObj syncObj,
                    Buffer* buf)
{
    if (NULL == buf) {
        fprintf(stderr, "[CPU] ERROR: Invalid Buffer pointer\n");
        return false;
    }

    // Generate fence from sync object - captures a snapshot of the sync state
    NvSciError sciErr = NvSciSyncObjGenerateFence(syncObj, &buf->fence);
    if (NvSciError_Success != sciErr) {
        fprintf(stderr, "[CPU] ERROR: Unable to generate fence (0x%x)\n", sciErr);
        return false;
    }

    // Signal the sync object to increment its value
    // The fence represents the state after this signal
    // The consumer waits until the sync object reaches the fence's snapshot value
    sciErr = NvSciSyncObjSignal(syncObj);
    if (NvSciError_Success != sciErr) {
        fprintf(stderr, "[CPU] ERROR: Unable to signal sync object (0x%x)\n", sciErr);
        return false;
    }

    return true;
}

// Render frame data using CPU
bool renderCpu(CpuClientInfo* info,
               Buffer* buf,
               uint32_t frameNum)
{
    assert(info && buf && buf->ptr);

    fprintf(stderr, "[CPU] renderCpu: Rendering frame %u (bufSize=%lu, ptr=%p)\n",
            frameNum, (unsigned long)info->bufSize, (void*)buf->ptr);

    // Simple test pattern: each pixel = (frame + x + y) & 0xFF
    // This creates a diagonal gradient that changes each frame
    uint8_t* ptr = buf->ptr;

    // For simplicity, treat buffer as 1D array
    // In real application, would use proper width/height/pitch
    uint32_t numPixels = (uint32_t)(info->bufSize);

    for (uint32_t i = 0; i < numPixels; i++) {
        ptr[i] = (uint8_t)((frameNum + i) & 0xFF);
    }

    fprintf(stderr, "[CPU] renderCpu: Frame %u rendered successfully\n", frameNum);
    return true;
}

// Clean up CPU client resources
void deinitCpu(CpuClientInfo* info)
{
    if (NULL == info) {
        return;
    }

    if (NULL != info->bufCopy) {
        free(info->bufCopy);
        info->bufCopy = NULL;
    }

    if (NULL != info->cpuWaitContext) {
        NvSciSyncCpuWaitContextFree(info->cpuWaitContext);
        info->cpuWaitContext = NULL;
    }
}

// Clean up CPU buffers
void deinitCpuBuffer(Buffer* buf, int num)
{
    for (int i = 0; i < num; ++i) {
        // Note: buf[i].ptr is managed by NvSciBuf, don't free directly
        buf[i].ptr = NULL;

        // extMem is not used in CPU mode
        buf[i].extMem = NULL;

        // Free the NvSciBuf object
        if (NULL != buf[i].obj) {
            NvSciBufObjFree(buf[i].obj);
            buf[i].obj = NULL;
        }
    }
}

// Clean up CPU buffer mappings
void deinitCpuBufferMappings(Buffer* buf, int num)
{
    for (int i = 0; i < num; ++i) {
        // Clear pointer (managed by NvSciBuf)
        buf[i].ptr = NULL;

        // extMem not used in CPU mode
        buf[i].extMem = NULL;

        // Note: Explicitly DO NOT free NvSciBufObj - preserved for crash recovery
    }
}

