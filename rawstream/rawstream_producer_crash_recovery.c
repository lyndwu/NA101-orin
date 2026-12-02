//! \file
//! \brief NvStreams rawstream producer file with crash recovery support.
//!
//! This file implements a crash recovery producer for Linux supporting both
//! CUDA and CPU modes.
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

// Helper function to cleanup NvSci and CPU/CUDA resources
// preserveResources: if true, preserve buffers and signal object for late attach of next consumer
//                    if false, do full cleanup of all resources
static void cleanupProducerResources(bool cpu_mode,
                                     CpuClientInfo* cpuInfo,
                                     CudaClientInfo* cudaInfo,
                                     void* sendWaitListDesc,
                                     void* recvWaitListDesc,
                                     void* sendObjAndListDesc,
                                     void* recvObjAndListDesc,
                                     void* sendBufListDesc,
                                     void* consumerReadAttrsDesc,
                                     NvSciSyncAttrList* syncConflictAttrs,
                                     NvSciBufAttrList* bufConflictAttrs,
                                     bool preserveResources)
{
    // Free CPU or CUDA resources based on mode
    if (!preserveResources) {
        // Full cleanup - free both mappings and NvSciBuf objects
        if (cpu_mode) {
            deinitCpuBuffer(buffers, totalBuffers);
}
#ifdef RAWSTREAM_CUDA_SUPPORTED
else {
            deinitCudaBuffer(buffers, totalBuffers);
        }
#endif
    } else {
        // Preserve NvSciBuf objects but clean up mappings
        // (they'll be recreated when next consumer connects)
        if (cpu_mode) {
            deinitCpuBufferMappings(buffers, totalBuffers);
}
#ifdef RAWSTREAM_CUDA_SUPPORTED
else {
            deinitCudaBufferMappings(buffers, totalBuffers);
        }
#endif
    }

#ifdef RAWSTREAM_CUDA_SUPPORTED
    // For CUDA mode: Always deinit CUDA resources (stream, semaphores) even when preserving buffers
    // These are recreated for each new consumer via setupCudaSync()
    // For CPU mode: Don't call deinitCpu() between consumers - the cpuWaitContext persists
    // across all consumers (similar to how CUDA device context persists)
    if (!cpu_mode) {
        deinitCuda(cudaInfo);
    }
#endif

    // Free NvSci objects
    // Note: producerSignalAttrs and producerWaitAttrs are preserved across iterations
    // (they describe producer's capabilities which don't change). They're only freed
    // at final cleanup outside this function.
    if (NULL != consumerWaitAttrs) {
        NvSciSyncAttrListFree(consumerWaitAttrs);
        consumerWaitAttrs = NULL;
    }
    if (NULL != sendWaitListDesc) {
        NvSciSyncAttrListFreeDesc(sendWaitListDesc);
    }
    // Note: prodToConsAttrs is always a reference from GetAttrList - never freed
    prodToConsAttrs = NULL;
    if (syncConflictAttrs && NULL != *syncConflictAttrs) {
        NvSciSyncAttrListFree(*syncConflictAttrs);
        *syncConflictAttrs = NULL;
    }
    // Conditionally preserve producerSignalObj for late attach
    if (!preserveResources) {
        if (NULL != producerSignalObj) {
            NvSciSyncObjFree(producerSignalObj);
            producerSignalObj = NULL;
        }
    }
    if (NULL != sendObjAndListDesc) {
        NvSciSyncAttrListAndObjFreeDesc(sendObjAndListDesc);
    }
    // Always free producerWaitObj (consumer-owned, must be recreated)
    if (NULL != producerWaitObj) {
        NvSciSyncObjFree(producerWaitObj);
        producerWaitObj = NULL;
    }
    // Note: producerWriteAttrs is preserved across iterations (describes producer's
    // buffer requirements which don't change). It's only freed at final cleanup.
    if (NULL != consumerReadAttrs) {
        NvSciBufAttrListFree(consumerReadAttrs);
        consumerReadAttrs = NULL;
    }
    // Note: combinedBufAttrs is always a reference from GetAttrList - never freed
    combinedBufAttrs = NULL;
    if (bufConflictAttrs && NULL != *bufConflictAttrs) {
        NvSciBufAttrListFree(*bufConflictAttrs);
        *bufConflictAttrs = NULL;
    }
    if (NULL != sendBufListDesc) {
        NvSciBufAttrListFreeDesc(sendBufListDesc);
    }

    // Free malloc'd resources
    if (NULL != recvWaitListDesc) {
        free(recvWaitListDesc);
    }
    if (NULL != recvObjAndListDesc) {
        free(recvObjAndListDesc);
    }
    if (NULL != consumerReadAttrsDesc) {
        free(consumerReadAttrsDesc);
    }

    // Reset buffer states
    if (!preserveResources) {
        // Full cleanup - reset all buffer state
        for (uint32_t i = 0; i < totalBuffers; ++i) {
            buffers[i].obj = NULL;
            buffers[i].extMem = NULL;
            buffers[i].ptr = NULL;
            buffers[i].owner = 0;
            NvSciSyncFenceClear(&buffers[i].fence);
            buffers[i].crc = 0;
        }
    } else {
        // Preserve buffers for late attach - only reset ownership and fences
        for (uint32_t i = 0; i < totalBuffers; ++i) {
            buffers[i].owner = 0;  // Producer owns all buffers again
            NvSciSyncFenceClear(&buffers[i].fence);
            buffers[i].crc = 0;
        }
    }
}

void* producerFuncCrashRecovery(void* arg)
{
    // Detect if we're in CPU mode

    CpuClientInfo cpuInfo = {0};
    CudaClientInfo cudaInfo = {0};
    NvSciError sciErr;
    int cudaErr = 0;
    void* recvWaitListDesc = NULL;
    void* recvObjAndListDesc = NULL;
    void* consumerReadAttrsDesc = NULL;
    void* sendWaitListDesc = NULL;
    void* sendObjAndListDesc = NULL;
    void* sendBufListDesc = NULL;
    NvSciSyncAttrList syncConflictAttrs = NULL;
    NvSciBufAttrList bufConflictAttrs = NULL;
    NvSciSyncAttrList prodToConsAttrsReconciled = NULL;  // Reconciled attrs (allocated, freed after use)
    NvSciBufAttrList combinedBufAttrsReconciled = NULL;  // Reconciled attrs (allocated, freed after use)
    bool consumerCrashed = false;
    unsigned int consumerCount = 0;  // Running total of all consumers connected (never decrements)
    bool buffersAllocated = false;  // Track if buffers are already allocated for late attach
    bool signalObjAllocated = false;  // Track if producerSignalObj is already allocated for late attach

    *(int*)arg = 1;

    if (cpu_mode) {
        fprintf(stderr, "Producer starting in crash recovery mode (CPU)\n");
    } else {
        fprintf(stderr, "Producer starting in crash recovery mode (CUDA)\n");
    }

    // Crash recovery REQUIRES late attach mode to preserve resources across consumer crashes
    if (!late_attach) {
        fprintf(stderr, "ERROR: Crash recovery mode requires late attach to be enabled!\n");
        fprintf(stderr, "This should have been set automatically by -r flag.\n");
        *(int*)arg = 1;
        return NULL;
    }

    // Do common initialization - only needs to be done once
    if (cpu_mode) {
        // CPU initialization
        if (!setupCpu(&cpuInfo)) {
            goto done;
        }

        // Create producer's CPU sync attribute lists
        if (!setupCpuSyncAttrs(syncModule, &producerSignalAttrs, &producerWaitAttrs)) {
            fprintf(stderr, "Failed to setup CPU sync attributes\n");
            goto done;
        }
}
#ifdef RAWSTREAM_CUDA_SUPPORTED
else {
        // CUDA initialization
        if (!setupCuda(&cudaInfo)) {
            goto done;
        }

        // Create producer's CUDA sync attribute lists
        sciErr = NvSciSyncAttrListCreate(syncModule, &producerSignalAttrs);
        if (NvSciError_Success != sciErr) {
            fprintf(stderr, "Unable to create producer signal attrs (%x)\n", sciErr);
            goto done;
        }

        cudaErr = cudaDeviceGetNvSciSyncAttributes(producerSignalAttrs,
                                                   cudaInfo.deviceId,
                                                   cudaNvSciSyncAttrSignal);
        if (cudaSuccess != cudaErr) {
            fprintf(stderr, "Could not query signal attributes from CUDA (%d)\n", cudaErr);
            goto done;
        }

        sciErr = NvSciSyncAttrListCreate(syncModule, &producerWaitAttrs);
        if (NvSciError_Success != sciErr) {
            fprintf(stderr, "Unable to create producer wait attrs (%x)\n", sciErr);
            goto done;
        }

        cudaErr = cudaDeviceGetNvSciSyncAttributes(producerWaitAttrs,
                                                   cudaInfo.deviceId,
                                                   cudaNvSciSyncAttrWait);
        if (cudaSuccess != cudaErr) {
            fprintf(stderr, "Could not query wait attributes from CUDA (%d)\n", cudaErr);
            goto done;
        }
    }
#endif

    fprintf(stderr, "Producer sync attributes established (reusable across consumers)\n");

    // Create producer's buffer attribute list - only needs to be done once
    // (describes producer's buffer requirements, which don't change between consumers)
    sciErr = NvSciBufAttrListCreate(bufModule, &producerWriteAttrs);
    if (NvSciError_Success != sciErr) {
        fprintf(stderr,
                "Unable to create producer buffer attrs (%x)\n",
                sciErr);
        goto done;
    }

    // Fill producer buffer attribute list based on mode
    NvSciBufAttrKeyValuePair bufKeyValue[7];
    uint32_t numAttrs;
    NvSciRmGpuId gpuId;  // Declare outside to keep in scope
    NvSciBufType bufType = NvSciBufType_RawBuffer;
    NvSciBufAttrValAccessPerm bufPerm = NvSciBufAccessPerm_ReadWrite;
    bool   bufAccessFlag = true;  // CRITICAL: Enable CPU access
    uint64_t rawsize     = (128 * 1024);
    uint64_t align       = (4 * 1024);
    NvSciBufPeerLocationInfo peerLocation;
    peerLocation.socID = peerSocId;
    peerLocation.vmID = peerVmId;
    peerLocation.reserved = 0;

    if (cpu_mode) {
        // CPU mode: No GPU UUID needed
        bufKeyValue[0].key   = NvSciBufGeneralAttrKey_Types;
        bufKeyValue[0].value = &bufType;
        bufKeyValue[0].len   = sizeof(bufType);
        bufKeyValue[1].key   = NvSciBufGeneralAttrKey_RequiredPerm;
        bufKeyValue[1].value = &bufPerm;
        bufKeyValue[1].len   = sizeof(bufPerm);
        bufKeyValue[2].key   = NvSciBufGeneralAttrKey_NeedCpuAccess;
        bufKeyValue[2].value = &bufAccessFlag;
        bufKeyValue[2].len   = sizeof(bufAccessFlag);
        bufKeyValue[3].key   = NvSciBufRawBufferAttrKey_Size;
        bufKeyValue[3].value = &rawsize;
        bufKeyValue[3].len   = sizeof(rawsize);
        bufKeyValue[4].key   = NvSciBufRawBufferAttrKey_Align;
        bufKeyValue[4].value = &align;
        bufKeyValue[4].len   = sizeof(align);
        bufKeyValue[5].key   = NvSciBufGeneralAttrKey_PeerLocationInfo;
        bufKeyValue[5].value = &peerLocation;
        bufKeyValue[5].len   = sizeof(peerLocation);
        numAttrs = 6;
}
#ifdef RAWSTREAM_CUDA_SUPPORTED
else {
        // CUDA mode: Include GPU UUID
        memcpy(&gpuId.bytes, &cudaInfo.uuid.bytes, sizeof(cudaInfo.uuid.bytes));
        bufKeyValue[0].key   = NvSciBufGeneralAttrKey_GpuId;
        bufKeyValue[0].value = &gpuId;
        bufKeyValue[0].len   = sizeof(gpuId);
        bufKeyValue[1].key   = NvSciBufGeneralAttrKey_Types;
        bufKeyValue[1].value = &bufType;
        bufKeyValue[1].len   = sizeof(bufType);
        bufKeyValue[2].key   = NvSciBufGeneralAttrKey_RequiredPerm;
        bufKeyValue[2].value = &bufPerm;
        bufKeyValue[2].len   = sizeof(bufPerm);
        bufKeyValue[3].key   = NvSciBufGeneralAttrKey_NeedCpuAccess;
        bufKeyValue[3].value = &bufAccessFlag;
        bufKeyValue[3].len   = sizeof(bufAccessFlag);
        bufKeyValue[4].key   = NvSciBufRawBufferAttrKey_Size;
        bufKeyValue[4].value = &rawsize;
        bufKeyValue[4].len   = sizeof(rawsize);
        bufKeyValue[5].key   = NvSciBufRawBufferAttrKey_Align;
        bufKeyValue[5].value = &align;
        bufKeyValue[5].len   = sizeof(align);
        bufKeyValue[6].key   = NvSciBufGeneralAttrKey_PeerLocationInfo;
        bufKeyValue[6].value = &peerLocation;
        bufKeyValue[6].len   = sizeof(peerLocation);
        numAttrs = 7;
    }
#endif

    sciErr = NvSciBufAttrListSetAttrs(producerWriteAttrs, bufKeyValue, numAttrs);
    if (NvSciError_Success != sciErr) {
        fprintf(stderr, "Unable to fill producer buffer attrs (%x)\n", sciErr);
        goto done;
    }

    fprintf(stderr, "Producer buffer attributes established (reusable across consumers)\n");

    // Main loop - allows recovery after consumer crash
    // Each iteration handles one consumer connection. When a consumer crashes,
    // the loop continues to accept a new consumer while preserving resources.
    while (1) {
        consumerCount++;
        fprintf(stderr, "\n========================================\n");
        fprintf(stderr, "Producer waiting for consumer #%u\n", consumerCount);
        fprintf(stderr, "========================================\n");

        consumerCrashed = false;

        // Reset state for this iteration
        recvWaitListDesc = NULL;
        recvObjAndListDesc = NULL;
        consumerReadAttrsDesc = NULL;
        sendWaitListDesc = NULL;
        sendObjAndListDesc = NULL;
        sendBufListDesc = NULL;
        syncConflictAttrs = NULL;
        bufConflictAttrs = NULL;
        prodToConsAttrsReconciled = NULL;
        combinedBufAttrsReconciled = NULL;

        // For consumer #2+, exchange handshake that normally happens in main()
        // The first consumer's handshake occurred in main() before spawning threads.
        // Subsequent consumers reconnect after the producer thread is already running,
        // so the handshake must be performed here within the producer loop.
        if (signalObjAllocated) {
            // Signal object already allocated - this is a reconnecting consumer
            // Receive handshake from new consumer
            int recv_handshake = 0;
            sciErr = ipcRecvFill(&ipcWrapper, &recv_handshake, sizeof(recv_handshake));
            if (NvSciError_Success != sciErr) {
                fprintf(stderr, "Producer failed to receive handshake from consumer #%u (%x)\n",
                        consumerCount, sciErr);
                goto done;
            }

            // Send back the same handshake value to complete the exchange
            sciErr = ipcSend(&ipcWrapper, &recv_handshake, sizeof(recv_handshake));
            if (NvSciError_Success != sciErr) {
                fprintf(stderr, "Producer failed to send handshake response to consumer #%u (%x)\n",
                        consumerCount, sciErr);
                goto done;
            }

            if (HANDSHAKE_VALUE != recv_handshake) {
                fprintf(stderr,
                        "Producer handshake mismatch with consumer #%u (got %d, expected %d)\n",
                        consumerCount, recv_handshake, HANDSHAKE_VALUE);
                goto done;
            }

            fprintf(stderr, "Producer exchanged handshake with consumer #%u\n", consumerCount);
        }

        // Export producer's wait attributes to a form suitable for IPC
        // Note: Producer attrs were created once outside the loop, but we need fresh
        // export descriptors for each consumer
        size_t sendWaitAttrListSize = 0U;
        sendWaitListDesc = NULL;  // Reset from previous iteration
        sciErr = NvSciSyncAttrListIpcExportUnreconciled(&producerWaitAttrs,
                                                        1,
                                                        ipcWrapper.endpoint,
                                                        &sendWaitListDesc,
                                                        &sendWaitAttrListSize);
        if (NvSciError_Success != sciErr) {
            fprintf(stderr,
                    "Unable to export producer wait attrs (%x)\n",
                    sciErr);
            goto done;
        }

        // Send the size of the producer's wait attributes to the consumer,
        //   so it knows how much data to expect
        sciErr = ipcSend(&ipcWrapper,
                         &sendWaitAttrListSize,
                         sizeof(sendWaitAttrListSize));
        if (NvSciError_Success != sciErr) {
            fprintf(stderr,
                    "Unable to send producer wait attrs size (%x)\n",
                    sciErr);
            goto done;
        }

        // Send the exported form of the producer's wait attributes
        sciErr = ipcSend(&ipcWrapper,
                         sendWaitListDesc,
                         sendWaitAttrListSize);
        if (NvSciError_Success != sciErr) {
            fprintf(stderr,
                    "Unable to send producer wait attrs (%x)\n",
                    sciErr);
            goto done;
        }

        // Wait to receive the size of the consumer's wait attributes
        size_t recvWaitAttrListSize = 0U;
        sciErr = ipcRecvFill(&ipcWrapper,
                             &recvWaitAttrListSize,
                             sizeof(recvWaitAttrListSize));
        if (NvSciError_Success != sciErr) {
            fprintf(stderr,
                    "Unable to recv consumer wait attr size (%x)\n",
                    sciErr);
            goto done;
        }

        // Allocate a buffer big enough to receive the consumer's wait attributes
        recvWaitListDesc = malloc(recvWaitAttrListSize);
        if (NULL == recvWaitListDesc) {
            sciErr = NvSciError_InsufficientMemory;
            fprintf(stderr,
                    "Sync attr allocation failed (%x)\n",
                    sciErr);
            goto done;
        }

        // Wait to receive consumer's wait attributes
        sciErr = ipcRecvFill(&ipcWrapper,
                             recvWaitListDesc,
                             recvWaitAttrListSize);
        if (NvSciError_Success != sciErr) {
            fprintf(stderr,
                    "Unable to recv consumer wait attrs (%x)\n",
                    sciErr);
            goto done;
        }

        // Convert the received consumer wait attributes to an attribute list
        sciErr = NvSciSyncAttrListIpcImportUnreconciled(syncModule,
                                                        ipcWrapper.endpoint,
                                                        recvWaitListDesc,
                                                        recvWaitAttrListSize,
                                                        &consumerWaitAttrs);
        if (NvSciError_Success != sciErr) {
            fprintf(stderr,
                    "Unable to import consumer wait attrs (%x)\n",
                    sciErr);
            goto done;
        }

        // Setup producer to consumer sync object
        if (!signalObjAllocated) {
            // First consumer - allocate sync object
            NvSciSyncAttrList syncAllAttrs[2] = { producerSignalAttrs, consumerWaitAttrs };
            const size_t syncAllAttrsCount = sizeof(syncAllAttrs) / sizeof(syncAllAttrs[0]);
            sciErr = NvSciSyncAttrListReconcile(syncAllAttrs,
                                                syncAllAttrsCount,
                                                &prodToConsAttrsReconciled,
                                                &syncConflictAttrs);
            if (NvSciError_Success != sciErr) {
                fprintf(stderr,
                        "Can't merge producer->consumer attrs (%x)\n",
                        sciErr);
                goto done;
            }

            // Allocate producer to consumer sync object
            sciErr = NvSciSyncObjAlloc(prodToConsAttrsReconciled, &producerSignalObj);
            if (NvSciError_Success != sciErr) {
                fprintf(stderr,
                        "Can't allocate producer->consumer sync (%x)\n",
                        sciErr);
                goto done;
            }
            signalObjAllocated = true;

            // Free reconciled attrs now that object is allocated
            NvSciSyncAttrListFree(prodToConsAttrsReconciled);
            prodToConsAttrsReconciled = NULL;

        } else {
            // Consumer #2+ - attach to existing sync object
            // AttachPeer allows a new peer to connect to an existing sync object without
            // reallocating. This is more efficient and maintains the same signaling object
            // across consumer reconnections. If attach fails, the consumer is incompatible.
            fprintf(stderr, "Attempting to attach Consumer #%u to existing signal object\n",
                    consumerCount);

            NvSciSyncAttrList attachAttrs[1] = { consumerWaitAttrs };
            const size_t attachAttrsCount = sizeof(attachAttrs) / sizeof(attachAttrs[0]);
            sciErr = NvSciSyncObjAttachPeer(producerSignalObj, attachAttrs, attachAttrsCount);
            if (NvSciError_Success != sciErr) {
                // Attach failed - this indicates the new consumer's attributes are incompatible
                // with the existing sync object. Cannot proceed with this consumer.
                fprintf(stderr, "NvSciSyncObjAttachPeer failed (%x) - attributes incompatible\n",
                        sciErr);
                fprintf(stderr, "New consumer cannot be attached due to incompatible sync requirements\n");
                goto done;
            }

            fprintf(stderr, "Successfully attached Consumer #%u via NvSciSyncObjAttachPeer\n",
                    consumerCount);
        }

        // Get the reconciled attributes from the sync object (for all consumers)
        // Note: GetAttrList returns a reference to internal attributes, not a newly allocated list.
        sciErr = NvSciSyncObjGetAttrList(producerSignalObj, &prodToConsAttrs);
        if (NvSciError_Success != sciErr) {
            fprintf(stderr,
                    "Can't get attrs from sync object (%x)\n",
                    sciErr);
            goto done;
        }

        // Export sync attributes and object to a form suitable for IPC
        size_t sendObjAndListSize = 0U;
        sendObjAndListDesc = NULL;  // Reset from previous iteration
        sciErr = NvSciSyncIpcExportAttrListAndObj(producerSignalObj,
                                                  NvSciSyncAccessPerm_WaitOnly,
                                                  ipcWrapper.endpoint,
                                                  &sendObjAndListDesc,
                                                  &sendObjAndListSize);
        if (NvSciError_Success != sciErr) {
            fprintf(stderr,
                    "Can't export producer->consumer sync description (%x)\n",
                    sciErr);
            goto done;
        }

        // Send the size of the sync description to the consumer,
        //   so it knows how much data to expect
        sciErr = ipcSend(&ipcWrapper, &sendObjAndListSize, sizeof(size_t));
        if (NvSciError_Success != sciErr) {
            fprintf(stderr,
                    "Can't send producer->consumer sync description size(%x)\n",
                    sciErr);
            goto done;
        }

        // Send the sync description to the consumer
        sciErr = ipcSend(&ipcWrapper, sendObjAndListDesc, sendObjAndListSize);
        if (NvSciError_Success != sciErr) {
            fprintf(stderr,
                    "Can't send producer->consumer sync description (%x)\n",
                    sciErr);
            goto done;
        }

        // Wait to receive the size of the consumer->producer sync description
        size_t recvObjAndListSize = 0U;
        sciErr = ipcRecvFill(&ipcWrapper,
                             &recvObjAndListSize,
                             sizeof(size_t));
        if (NvSciError_Success != sciErr) {
            fprintf(stderr,
                    "Can't recv consumer->producer sync description size (%x)\n",
                    sciErr);
            goto done;
        }

        // Allocate a buffer big enough to receive the description
        recvObjAndListDesc = malloc(recvObjAndListSize);
        if (NULL == recvObjAndListDesc) {
            sciErr = NvSciError_InsufficientMemory;
            fprintf(stderr,
                    "Sync description allocation failed (%x)\n",
                    sciErr);
            goto done;
        }

        // Wait to receive consumer->producer sync description
        sciErr = ipcRecvFill(&ipcWrapper,
                             recvObjAndListDesc,
                             recvObjAndListSize);
        if (NvSciError_Success != sciErr) {
            fprintf(stderr,
                    "Can't receive consumer->producer sync description (%x)\n",
                    sciErr);
            goto done;
        }

        // Convert the received consumer->producer sync description to a
        //   sync attribute list and object
        sciErr = NvSciSyncIpcImportAttrListAndObj(syncModule,
                                                  ipcWrapper.endpoint,
                                                  recvObjAndListDesc,
                                                  recvObjAndListSize,
                                                  &producerWaitAttrs,
                                                  1,
                                                  NvSciSyncAccessPerm_WaitOnly,
                                                  ipcWrapper.endpoint,
                                                  &producerWaitObj);
        if (NvSciError_Success != sciErr) {
            fprintf(stderr, "Can't import consumer->producer sync (%x)\n", sciErr);
            goto done;
        }

        // Import sync objects to CUDA or use directly for CPU
        if (cpu_mode) {
            // CPU mode: NvSciSync objects are used directly for CPU-based fence operations
            fprintf(stderr, "Producer using CPU mode sync objects (no import needed)\n");
}
#ifdef RAWSTREAM_CUDA_SUPPORTED
else {
            // CUDA mode: Import NvSciSync objects as CUDA external semaphores
            if (!setupCudaSync(&cudaInfo, producerSignalObj, producerWaitObj)) {
                fprintf(stderr, "Failed to setup CUDA sync objects\n");
                goto done;
            }
            fprintf(stderr, "Producer imported sync objects to CUDA\n");
        }
#endif

        fprintf(stderr, "Producer exchanged sync objects with consumer\n");

        // Allocate buffers early with just producer attrs (required for crash recovery)
        // In crash recovery mode, buffers must be allocated before receiving consumer attrs
        // so they persist across consumer disconnects. This differs from the standard pattern
        // where buffers are allocated after reconciling with consumer attrs. Once allocated,
        // new consumers attach to the existing buffers via NvSciBufObjAttachPeer().
        if (!buffersAllocated) {
            // Reconcile our own attributes (consumer attrs not yet available)
            NvSciBufAttrList bufAllAttrs[1];
            bufAllAttrs[0] = producerWriteAttrs;
            const size_t bufAllAttrsCount = sizeof(bufAllAttrs) / sizeof(bufAllAttrs[0]);
            sciErr = NvSciBufAttrListReconcile(bufAllAttrs, bufAllAttrsCount,
                                               &combinedBufAttrsReconciled, &bufConflictAttrs);
            if (NvSciError_Success != sciErr) {
                fprintf(stderr, "Can't merge buffer attrs (%x)\n", sciErr);
                goto done;
            }

            // Allocate all buffers
            for (uint32_t i=0U; i<totalBuffers; ++i) {
                Buffer* buf = &buffers[i];
                sciErr = NvSciBufObjAlloc(combinedBufAttrsReconciled, &buf->obj);
                if (NvSciError_Success != sciErr) {
                    fprintf(stderr, "Can't allocate buffer %d (%x)\n", i, sciErr);
                    goto done;
                }
            }
            buffersAllocated = true;

            // Free reconciled attrs now that buffers are allocated
            NvSciBufAttrListFree(combinedBufAttrsReconciled);
            combinedBufAttrsReconciled = NULL;
            if (NULL != bufConflictAttrs) {
                NvSciBufAttrListFree(bufConflictAttrs);
                bufConflictAttrs = NULL;
            }

            fprintf(stderr, "Producer allocated buffers for late attach / crash recovery\n");
        } else {
            fprintf(stderr, "Producer reusing existing buffers from previous consumer\n");
        }

        // Wait to receive the size of the consumer's buffer attributes
        size_t consumerReadAttrsSize = 0U;
        sciErr = ipcRecvFill(&ipcWrapper,
                             &consumerReadAttrsSize,
                             sizeof(consumerReadAttrsSize));
        if (NvSciError_Success != sciErr) {
            fprintf(stderr,
                    "Unable to recv consumer buffer attr size (%x)\n",
                    sciErr);
            goto done;
        }

        // Allocate a buffer big enough to receive the consumer's buffer attributes
        consumerReadAttrsDesc = malloc(consumerReadAttrsSize);
        if (NULL == consumerReadAttrsDesc) {
            sciErr = NvSciError_InsufficientMemory;
            fprintf(stderr, "Buffer attr allocation failed(%x)\n", sciErr);
            goto done;
        }

        // Wait to receive the consumer's buffer attributes
        sciErr = ipcRecvFill(&ipcWrapper,
                             consumerReadAttrsDesc,
                             consumerReadAttrsSize);
        if (NvSciError_Success != sciErr) {
            fprintf(stderr, "Unable to recv consumer buffer attrs (%x)\n", sciErr);
            goto done;
        }

        // Convert the received consumer buffer attributes to an attribute list
        sciErr = NvSciBufAttrListIpcImportUnreconciled(bufModule,
                                                       ipcWrapper.endpoint,
                                                       consumerReadAttrsDesc,
                                                       consumerReadAttrsSize,
                                                       &consumerReadAttrs);
        if (NvSciError_Success != sciErr) {
            fprintf(stderr,
                    "Unable to import consumer buffer attrs (%x)\n",
                    sciErr);
            goto done;
        }

        // Attach consumer to buffers and get combined attributes
        // In crash recovery mode, buffers are pre-allocated with only producerWriteAttrs,
        // so we must call AttachPeer to attach each consumer (including #1) to the buffers.
        NvSciBufAttrList bufAllAttrs[1];
        bufAllAttrs[0] = consumerReadAttrs;
        const size_t bufAllAttrsCount = sizeof(bufAllAttrs) / sizeof(bufAllAttrs[0]);

        for (uint32_t i=0U; i<totalBuffers; ++i) {
            Buffer* buf = &buffers[i];
            sciErr = NvSciBufObjAttachPeer(buf->obj, bufAllAttrs, bufAllAttrsCount);
            if (NvSciError_Success != sciErr) {
                fprintf(stderr, "NvSciBufObjAttachPeer call failed for buffer %d, error: %x\n", i, sciErr);
                goto done;
            }
        }
        fprintf(stderr, "NvSciBufObjAttachPeer succeeded for all buffers (consumer #%u)\n", consumerCount);

        // Get combined attributes for export (for all consumers)
        // Per NvSciBufObjAttachPeer postcondition: the reconciled attrs are now exportable
        // to this new peer's IPC endpoint. This works for all consumers (including #1) because
        // AttachPeer updates the IPC export table to include the new consumer's endpoint.
        // Note: We can get attrs from any buffer (using buffers[0] here) because all
        // NvSciBufObj(s) were allocated with the same attributes, so they all have
        // identical reconciled attrs after AttachPeer. If buffers had different attrs,
        // we would need to get and export attrs for each buffer individually.
        // GetAttrList returns a reference to internal attributes - never freed.
        sciErr = NvSciBufObjGetAttrList(buffers[0].obj, &combinedBufAttrs);
        if (NvSciError_Success != sciErr) {
            fprintf(stderr, "Can't get reconciled attrs from buffer after AttachPeer (%x)\n", sciErr);
            goto done;
        }

        // Export combined buffer attributes to a form suitable for IPC
        sendBufListDesc = NULL;
        size_t sendBufListSize = 0U;
        sciErr = NvSciBufAttrListIpcExportReconciled(combinedBufAttrs,
                                                     ipcWrapper.endpoint,
                                                     &sendBufListDesc,
                                                     &sendBufListSize);
        if (NvSciError_Success != sciErr) {
            fprintf(stderr,
                    "Can't export reconciled buffer attrs to consumer (%x)\n",
                    sciErr);
            goto done;
        }

        // Send the size of the combined buffer attributes to the consumer,
        //   so it knows how much data to expect
        sciErr = ipcSend(&ipcWrapper,
                         &sendBufListSize,
                         sizeof(sendBufListSize));
        if (NvSciError_Success != sciErr) {
            fprintf(stderr,
                    "Unable to send combined buffer attrs size (%x)\n",
                    sciErr);
            goto done;
        }

        // Send the exported form of the combined buffer attributes
        sciErr = ipcSend(&ipcWrapper,
                         sendBufListDesc,
                         sendBufListSize);
        if (NvSciError_Success != sciErr) {
            fprintf(stderr, "Unable to send combined buffer attrs (%x)\n", sciErr);
            goto done;
        }


        // Extract attributes needed by current mode
        if (cpu_mode) {
            if (!setupCpuBufAttr(&cpuInfo, combinedBufAttrs)) {
                goto done;
            }
}
#ifdef RAWSTREAM_CUDA_SUPPORTED
else {
            if (!setupCudaBufAttr(&cudaInfo, combinedBufAttrs)) {
                goto done;
            }
        }
#endif

        // Export all buffers
        // Note: AttachPeer was already called above for all buffers
        for (uint32_t i=0U; i<totalBuffers; ++i) {

            Buffer* buf = &buffers[i];

            // Export buffer object to a form suitable for IPC
            // Note: Unlike attribute lists, the exported form of objects has
            //       a fixed size.
            NvSciBufObjIpcExportDescriptor objDesc;
            sciErr = NvSciBufObjIpcExport(buf->obj,
                                          NvSciBufAccessPerm_ReadWrite,
                                          ipcWrapper.endpoint,
                                          &objDesc);
            if (NvSciError_Success != sciErr) {
                fprintf(stderr,
                        "Unable to export buffer %d object to consumer (%x)\n",
                        i, sciErr);
                goto done;
            }

            // Send the buffer description to the consumer
            sciErr = ipcSend(&ipcWrapper,
                             &objDesc,
                             sizeof(NvSciBufObjIpcExportDescriptor));
            if (NvSciError_Success != sciErr) {
                fprintf(stderr, "Unable to send buffer %d (%x)\n", i, sciErr);
                goto done;
            }

            // Get pointer to the buffer based on mode
            // Mappings must be recreated for each consumer to get fresh pointers.
            // The NvSciBuf objects persist across consumer crashes.
            if (cpu_mode) {
                if (!setupCpuBuffer(&cpuInfo, buf)) {
                    goto done;
                }
}
#ifdef RAWSTREAM_CUDA_SUPPORTED
else {
                if (!setupCudaBuffer(&cudaInfo, buf)) {
                    goto done;
                }
            }
#endif

            {
                NvSciBufAttrList reconciledList;
                sciErr = NvSciBufObjGetAttrList(buf->obj, &reconciledList);
                if (NvSciError_Success != sciErr) {
                    fprintf(stderr, "Can't get the reconciled list from NvSciBufObj %d (%x)\n", i, sciErr);
                    goto done;
                }

                sciErr = NvSciBufAttrListValidateReconciledAgainstAttrs(
                    reconciledList, bufKeyValue, numAttrs);
                if (NvSciError_Success != sciErr) {
                    fprintf(stderr, "Validation of combinedBufAttrs failed (%x)\n", sciErr);
                    goto done;
                }

                sciErr = NvSciBufObjValidate(buf->obj);
                if (NvSciError_Success != sciErr) {
                    fprintf(stderr, "Validation of buffer %d failed (%x)\n", i, sciErr);
                    goto done;
                }
            }
        }

        fprintf(stderr, "Producer buffers established and transmitted\n");

        // Validate handles before starting the runtime phase
        {
            NvSciSyncAttrList producerWaitList;

            sciErr = NvSciSyncAttrListValidateReconciledAgainstAttrs(
                prodToConsAttrs,
                NULL,
                0,
                NvSciSyncAccessPerm_SignalOnly);
            if (NvSciError_Success != sciErr) {
                fprintf(
                    stderr,
                    "Validation of prodToCons list failed: %x\n", sciErr);
                goto done;
            }

            sciErr = NvSciSyncObjGetAttrList(producerWaitObj,
                                             &producerWaitList);
            if (NvSciError_Success != sciErr) {
                fprintf(stderr,
                        "Can't get the reconciled list from producer wait object (%x)\n",
                        sciErr);
                goto done;
            }

            sciErr = NvSciSyncAttrListValidateReconciledAgainstAttrs(
                producerWaitList,
                NULL,
                0,
                NvSciSyncAccessPerm_WaitOnly);
            if (NvSciError_Success != sciErr) {
                fprintf(
                    stderr,
                    "Validation of imported reconciled producer wait list failed: %x\n",
                    sciErr);
                goto done;
            }

            sciErr = NvSciSyncObjValidate(producerWaitObj);
            if (NvSciError_Success != sciErr) {
                fprintf(
                    stderr,
                    "Validation of imported producer wait object failed: %x\n",
                    sciErr);
                goto done;
            }
        }

        // Send all frames
        uint32_t currFrame  = 0;
        uint32_t currBuffer = 0;
        Packet packet;
        while (currFrame < totalFrames) {
            fprintf(stderr, "Producer starting frame %d in buffer %d\n",
                    currFrame, currBuffer);
            Buffer* buf = &buffers[currBuffer];

            // Wait for buffer to be available
            // Note: On first frame for each buffer, the producer already owns
            //       it, so this is skipped. On subsequent frames it must wait
            //       for the buffer's return.
            while (buf->owner != 0U) {

                // Wait for next returned buffer (5 second timeout for crash detection)
                // In crash recovery mode, a timeout or IPC error indicates consumer crash.
                // The timeout value should be tuned based on expected frame processing time.
                sciErr = ipcRecvFillWithTimeout(&ipcWrapper, &packet, sizeof(packet), 5);

                if (NvSciError_Timeout == sciErr) {
                    fprintf(stderr,
                            "*** CONSUMER CRASH DETECTED: No response for 5 seconds ***\n");
                    fprintf(stderr,
                            "Producer was waiting for buffer %d at frame %d\n",
                            currBuffer, currFrame);
                    consumerCrashed = true;
                    break;
                }

                if (NvSciError_Success != sciErr) {
                    fprintf(stderr,
                            "*** CONSUMER CRASH DETECTED: IPC receive failed (%x) ***\n",
                            sciErr);
                    fprintf(stderr,
                            "Producer was waiting for buffer %d at frame %d\n",
                            currBuffer, currFrame);
                    consumerCrashed = true;
                    break;
                }

                // Import transmitted fence description to a fence
                sciErr = NvSciSyncIpcImportFence(producerWaitObj,
                                                 &packet.fenceDesc,
                                                 &buffers[packet.bufferId].fence);
                if (NvSciError_Success != sciErr) {
                    fprintf(stderr,
                            "Failure to import fence from consumer (%x)\n",
                            sciErr);
                    goto done;
                }

                // Extract checksum from packet
                buffers[packet.bufferId].crc = packet.crc;

                // Mark producer as owner of this buffer
                buffers[packet.bufferId].owner = 0U;
            }

            // Check if consumer crashed during the wait
            if (consumerCrashed) {
                break;  // Exit the frame loop
            }

            // Wait for fence returned by consumer before rendering
            // Note: On first use of each buffer, there's no fence to wait for since
            // the producer owns it initially. The fence is only valid after the first
            // round-trip from consumer.
            if (currFrame >= totalBuffers) {
                // Not first use of this buffer - must wait for fence from consumer
                if (cpu_mode) {
                    if (!waitCpuFence(&cpuInfo, buf)) {
                        goto done;
                    }
}
#ifdef RAWSTREAM_CUDA_SUPPORTED
else {
                    if (!waitCudaFence(&cudaInfo, buf)) {
                        goto done;
                    }
                }
#endif
            }

            // Rendering based on mode
            if (cpu_mode) {
                // CPU rendering to buffer
                if (!renderCpu(&cpuInfo, buf, currFrame)) {
                    fprintf(stderr, "Unable to render frame %d\n", currFrame);
                    goto done;
                }

                // Generate new fence for the sync object (CPU-based)
                if (!signalCpuFence(producerSignalObj, buf)) {
                    goto done;
                }

                // Wait for operation to finish and compute checksum
                // CPU mode: no need for device synchronization, data is already in CPU memory
                buf->crc = GenerateCRC(buf->ptr,
                                       1,
                                       cpuInfo.bufSize,
                                       cpuInfo.bufSize);
}
#ifdef RAWSTREAM_CUDA_SUPPORTED
else {
                // CUDA rendering to buffer
                (void)memset(cudaInfo.bufCopy, (currFrame & 0xFF), cudaInfo.bufSize);

                int cudaErr = cudaMemcpy2DAsync(buf->ptr,
                                        cudaInfo.bufSize,
                                        cudaInfo.bufCopy,
                                        cudaInfo.bufSize,
                                        cudaInfo.bufSize,
                                        1,
                                        cudaMemcpyHostToDevice,
                                        cudaInfo.stream);
                if (cudaSuccess != cudaErr) {
                    fprintf(stderr, "Unable to initiate CUDA copy (%d)\n", cudaErr);
                    goto done;
                }

                // Generate new fence for the sync object
                if (!signalCudaFence(&cudaInfo, buf)) {
                    goto done;
                }

                // Wait for operation to finish and compute checksum
                // IMPORTANT NOTE:
                //   A normal stream application would not perform these steps.
                //   A checksum is not required for streaming, and waiting for
                //     operations to finish (which we only need because the
                //     checksum is calculated by the CPU) introduces bubbles
                //     in the hardware pipeline. A real application can rely on
                //     the generated NvSciSync fences for synchronization.
                //   These steps are only taken in this sample application
                //     because the consumer has no output visible to the user,
                //     so the checksum allows us to verify that the application
                //     is behaving properly.
                cudaDeviceSynchronize();
                buf->crc = GenerateCRC(cudaInfo.bufCopy,
                                       1,
                                       cudaInfo.bufSize,
                                       cudaInfo.bufSize);
            }
#endif

            fprintf(stderr, "Producer wrote frame %d in buffer %d\n",
                    currFrame, currBuffer);

            // Mark buffer as owned by consumer now
            buf->owner = 1U;

            // Export buffer index, checksum, and fence for transmission over IPC
            packet.bufferId = currBuffer;
            packet.crc      = buf->crc;
            sciErr = NvSciSyncIpcExportFence(&buf->fence,
                                             ipcWrapper.endpoint,
                                             &packet.fenceDesc);
            if (NvSciError_Success != sciErr) {
                fprintf(stderr, "Unable to export producer fence (%x)\n", sciErr);
                goto done;
            }

            // Send buffer index and fence to consumer
            sciErr = ipcSend(&ipcWrapper, &packet, sizeof(packet));
            if (NvSciError_Success != sciErr) {
                fprintf(stderr,
                        "*** CONSUMER CRASH DETECTED: IPC send failed (%x) ***\n",
                        sciErr);
                fprintf(stderr,
                        "Producer was sending buffer %d at frame %d\n",
                        currBuffer, currFrame);
                consumerCrashed = true;
                break;  // Exit the frame loop to handle crash
            }

            fprintf(stderr, "Producer finished frame %d in buffer %d\n",
                    currFrame, currBuffer);

            // Advance buffer and frame
            currBuffer = (currBuffer + 1U) % totalBuffers;
            currFrame++;
        }

        // Check if we completed successfully or consumer crashed
        if (consumerCrashed) {
            fprintf(stderr, "\n========================================\n");
            fprintf(stderr, "Producer cleaning up after consumer #%u crash\n", consumerCount);
            fprintf(stderr, "========================================\n");

            // Preserve buffers and signal obj for next consumer connection
            // This is the key to crash recovery: we free consumer-specific resources
            // (wait obj, consumer attrs, CPU/CUDA mappings) but keep buffers and producer
            // signal obj so the next consumer can attach without full reallocation.
            fprintf(stderr, "Producer preserving buffers and signal object for late attach of next consumer\n");
            cleanupProducerResources(cpu_mode, &cpuInfo, &cudaInfo,
                                     sendWaitListDesc, recvWaitListDesc,
                                     sendObjAndListDesc, recvObjAndListDesc,
                                     sendBufListDesc, consumerReadAttrsDesc,
                                     &syncConflictAttrs, &bufConflictAttrs,
                                     true);  // preserveResources = true

            // Reset IPC endpoint for new consumer
            // This allows a new consumer process to connect on the same IPC channel
            fprintf(stderr, "Producer resetting IPC endpoint for new consumer\n");
            sciErr = NvSciIpcResetEndpointSafe(ipcWrapper.endpoint);
            if (NvSciError_Success != sciErr) {
                fprintf(stderr, "Unable to reset IPC endpoint (%x)\n", sciErr);
                goto done;
            }

            fprintf(stderr, "Producer ready to accept new consumer (late attach mode)\n");
            continue;
        } else {
            // Successfully completed all frames
            fprintf(stderr, "\n========================================\n");
            fprintf(stderr, "Producer successfully completed all %d frames with consumer #%u\n",
                    totalFrames, consumerCount);
            fprintf(stderr, "========================================\n");
            *(int*)arg = 0;
            break;
        }
    }

    // Final cleanup after successful completion
    cleanupProducerResources(cpu_mode, &cpuInfo, &cudaInfo,
                             sendWaitListDesc, recvWaitListDesc,
                             sendObjAndListDesc, recvObjAndListDesc,
                             sendBufListDesc, consumerReadAttrsDesc,
                             &syncConflictAttrs, &bufConflictAttrs,
                             false);  // preserveResources = false (full cleanup)

    // Free producer attribute lists (preserved across iterations, freed only at end)
    if (NULL != producerSignalAttrs)
        NvSciSyncAttrListFree(producerSignalAttrs);
    if (NULL != producerWaitAttrs)
        NvSciSyncAttrListFree(producerWaitAttrs);
    if (NULL != producerWriteAttrs)
        NvSciBufAttrListFree(producerWriteAttrs);

    // Final cleanup of CPU context (only for CPU mode, as CUDA already cleaned in cleanupProducerResources)
    // CPU context persists across consumers so it's only freed here at final exit
    if (cpu_mode) {
        deinitCpu(&cpuInfo);
    }

    fprintf(stderr, "Producer exiting successfully\n");
    return NULL;

done:
    // Error path - cleanup and exit with failure
    fprintf(stderr, "Producer encountered fatal error\n");
    cleanupProducerResources(cpu_mode, &cpuInfo, &cudaInfo,
                             sendWaitListDesc, recvWaitListDesc,
                             sendObjAndListDesc, recvObjAndListDesc,
                             sendBufListDesc, consumerReadAttrsDesc,
                             &syncConflictAttrs, &bufConflictAttrs,
                             false);  // preserveResources = false (full cleanup)

    // Free reconciled attribute lists (may be allocated but not yet freed on error path)
    if (NULL != prodToConsAttrsReconciled)
        NvSciSyncAttrListFree(prodToConsAttrsReconciled);
    if (NULL != combinedBufAttrsReconciled)
        NvSciBufAttrListFree(combinedBufAttrsReconciled);

    // Free producer attribute lists (preserved across iterations, freed only at end)
    if (NULL != producerSignalAttrs)
        NvSciSyncAttrListFree(producerSignalAttrs);
    if (NULL != producerWaitAttrs)
        NvSciSyncAttrListFree(producerWaitAttrs);
    if (NULL != producerWriteAttrs)
        NvSciBufAttrListFree(producerWriteAttrs);

    // Final cleanup of CPU context (only for CPU mode, as CUDA already cleaned in cleanupProducerResources)
    // CPU context persists across consumers so it's only freed here at final exit
    if (cpu_mode) {
        deinitCpu(&cpuInfo);
    }

    fprintf(stderr, "Producer exiting with error\n");
    return NULL;
}
