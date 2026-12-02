//! \file
//! \brief NvStreams rawstream main file.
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
#include <getopt.h>


NvSciSyncModule   syncModule          = NULL;
NvSciBufModule    bufModule           = NULL;

NvSciSyncAttrList producerSignalAttrs = NULL;
NvSciSyncAttrList consumerSignalAttrs = NULL;
NvSciSyncAttrList producerWaitAttrs   = NULL;
NvSciSyncAttrList consumerWaitAttrs   = NULL;
NvSciSyncAttrList prodToConsAttrs     = NULL;
NvSciSyncAttrList consToProdAttrs     = NULL;
NvSciSyncObj      consumerSignalObj   = NULL;
NvSciSyncObj      producerSignalObj   = NULL;
NvSciSyncObj      consumerWaitObj     = NULL;
NvSciSyncObj      producerWaitObj     = NULL;

NvSciBufAttrList  producerWriteAttrs  = NULL;
NvSciBufAttrList  consumerReadAttrs   = NULL;
NvSciBufAttrList  combinedBufAttrs    = NULL;
Buffer            buffers[totalBuffers];
IpcWrapper        ipcWrapper;

int late_attach = 0;

// Peer location info
uint32_t peerSocId = NV_SCI_BUF_PEER_INFO_SELF_SOCID;
uint32_t peerVmId = NV_SCI_BUF_PEER_INFO_SELF_VMID;

#ifdef RAWSTREAM_CUDA_SUPPORTED
bool cpu_mode = false;  // Default to CUDA mode when CUDA is supported (can be overridden with -C flag)
#else
bool cpu_mode = true;   // CPU-only build: No CUDA support available
#endif
#ifdef NVSCI_RAWSTREAM_CRASH_RECOVERY
int crash_frame = -1;  // -1 means no crash injection
bool crash_recovery_mode = false;  // Enables crash recovery with late attach
#endif
int main(int argc, char *argv[])
{
    NvSciError err;
    int producer;
    const char* endpoint = "Unknown";
    const char* ipc_endpoint = NULL;
    int ret = 0;

    int opt;
    producer = -1;
#ifdef NVSCI_RAWSTREAM_CRASH_RECOVERY
    while ((opt = getopt(argc, argv, "pclrf:eE:v:C")) != -1) {
#else
    while ((opt = getopt(argc, argv, "pclE:v:C")) != -1) {
#endif
        switch (opt) {
        case 'p':
            producer = 1;
            endpoint = "Producer";
            break;
        case 'c':
            producer = 0;
            endpoint = "Consumer";
            break;
        case 'l':
            late_attach = 1;
            break;
        case 'C':
            cpu_mode = true;
            break;
#ifdef NVSCI_RAWSTREAM_CRASH_RECOVERY
        case 'r':
            crash_recovery_mode = true;
            late_attach = 1;  // Crash recovery implies late attach
            break;
        case 'f':
            {
                char* endptr = NULL;
                errno = 0;
                long crash_frame_long = strtol(optarg, &endptr, 10);

                if (errno != 0 || endptr == optarg || *endptr != '\0' ||
                    crash_frame_long < 0) {
                    fprintf(stderr,
                            "Error: Invalid crash frame '%s'. Must be >= 0\n",
                            optarg);
                    return 1;
                }
                crash_frame = (int)crash_frame_long;

                // Note: Values >= totalFrames are allowed but won't trigger crash
                if (crash_frame_long >= (long)totalFrames) {
                    fprintf(stderr,
                            "Note: Crash frame %d >= totalFrames (%u), no crash will occur\n",
                            crash_frame, totalFrames);
                }
            }
            break;
        case 'e':
            printf("%d\n", CRASH_INJECTION_EXIT_CODE);
            return 0;
#endif
        case 'E':
            ipc_endpoint = optarg;
            break;
        case 'v':
            peerVmId = (uint32_t)strtoul(optarg, NULL, 0);
            break;
        default:
            fprintf(stderr, "Unknown option: '%c'\n", opt);
        }
    }

    if (producer == -1 || optind < argc) {
#ifdef NVSCI_RAWSTREAM_CRASH_RECOVERY
        fprintf(stderr, "Usage: ./rawstream [-l] [-r] [-f frame] [-C] [-e] [-E endpoint] [-v vm_id] {-p or -c}\n");
#else
        fprintf(stderr, "Usage: ./rawstream [-l] [-C] [-E endpoint] [-v vm_id] {-p or -c}\n");
#endif
        fprintf(stderr,
           "-p denotes producer, -c denotes consumer\n");
        fprintf(stderr,
           "-l denotes late-attach (optional)\n");
#ifdef NVSCI_RAWSTREAM_CRASH_RECOVERY
        fprintf(stderr,
           "-r denotes crash recovery mode with late-attach (producer only, optional)\n");
        fprintf(stderr,
           "-f <frame> crash at specified frame for testing (>=0, consumer only, optional)\n");
        fprintf(stderr,
           "            Note: values >= %u won't trigger crash since totalFrames=%u\n",
           totalFrames, totalFrames);
        fprintf(stderr,
           "-e print crash injection exit code and exit (optional)\n");
#endif
        fprintf(stderr,
           "-E specifies IPC endpoint (default: nvscisync_a_0 for producer, nvscisync_a_1 for consumer, optional)\n");
        fprintf(stderr,
           "-v specifies peer VM ID (default: NV_SCI_BUF_PEER_INFO_SELF_VMID, optional)\n");
#ifdef RAWSTREAM_CUDA_SUPPORTED
        fprintf(stderr,
           "-C use CPU mode instead of CUDA mode (optional, applies to both producer and consumer)\n");
#else
        fprintf(stderr,
           "-C flag ignored (CPU mode always enforced in builds without CUDA support)\n");
#endif
        fprintf(stderr,
           "either -p or -c must be provided\n");
        return 1;
    }

#ifdef NVSCI_RAWSTREAM_CRASH_RECOVERY
    // Validate flag combinations
    if (producer == 1 && crash_frame != -1) {
        fprintf(stderr, "Error: -f (crash injection) flag is only valid for consumer\n");
        return 1;
    }
    if (producer == 0 && crash_recovery_mode) {
        fprintf(stderr, "Error: -r (crash recovery) flag is only valid for producer\n");
        return 1;
    }
#endif

    fprintf(stderr, "%s application starting\n", endpoint);

    // Open sync module (shared by both all threads)
    err = NvSciSyncModuleOpen(&syncModule);
    if (NvSciError_Success != err) {
        fprintf(stderr, "%s unable to open sync module (%x)\n",
                endpoint, err);
        return 1;
    }

    // Open buf module (shared by both all threads)
    err = NvSciBufModuleOpen(&bufModule);
    if (NvSciError_Success != err) {
        fprintf(stderr, "%s unable to open buf module (%x)\n",
                endpoint, err);
        ret = 1;
        goto close_sync_module;
    }

    // Initialize IPC library
    err = NvSciIpcInit();
    if (NvSciError_Success != err) {
        fprintf(stderr, "%s unable to init ipc library (%x)\n",
                endpoint, err);
        ret = 1;
        goto close_buf_module;
    }

    // Establish IPC communications based on endpoint
    if (ipc_endpoint == NULL) {
        // Use default endpoints
        if (producer == 1) {
            ipc_endpoint = "nvscisync_a_0";
        } else {
            ipc_endpoint = "nvscisync_a_1";
        }
    }
    err = ipcInit(ipc_endpoint, &ipcWrapper);
    if (NvSciError_Success != err) {
        fprintf(stderr, "%s unable to initialize communication (%x)\n",
                endpoint, err);
        ret = 1;
        goto deinit_IPC;
    }

    // Test communication by exchanging a simple handshake message
    const int send_handshake = HANDSHAKE_VALUE;
    err = ipcSend(&ipcWrapper, &send_handshake, sizeof(send_handshake));
    if (NvSciError_Success != err) {
        fprintf(stderr, "%s failed to send handshake (%x)\n",
                endpoint, err);
        ret = 1;
        goto deinit_IPC;
    }

    int recv_handshake = 0;
    err = ipcRecvFill(&ipcWrapper, &recv_handshake, sizeof(recv_handshake));
    if (NvSciError_Success != err) {
        fprintf(stderr, "%s failed to receive handshake (%x)\n",
                endpoint, err);
        ret = 1;
        goto deinit_IPC;
    }

    if (send_handshake != recv_handshake) {
        fprintf(stderr, "%s handshake did not match (%x)\n",
                endpoint, err);
        ret = 1;
        goto deinit_IPC;
    }

    // Initialize buffer list
    for (uint32_t i=0; i<totalBuffers; ++i) {
        buffers[i].owner = 0;
        buffers[i].fence = NvSciSyncFenceInitializer;
    }

    // Launch appropriate thread
    if (producer == 1) {
        // Launch producer threads
        pthread_t producerThread;

#ifdef NVSCI_RAWSTREAM_CRASH_RECOVERY
        // Select producer function based on crash recovery mode
        ThreadFunc producer_func = crash_recovery_mode ?
                                   producerFuncCrashRecovery : producerFunc;
#else
        // Standard producer (crash recovery not available)
        ThreadFunc producer_func = producerFunc;
#endif

        if (0 != pthread_create(&producerThread, NULL, producer_func, &ret)) {
            fprintf(stderr, "Failed to launch producer\n");
            ret = 1;
            goto deinit_IPC;
        }

        // Wait for thread to finish
        (void)pthread_join(producerThread, NULL);

    } else {
        // Launch consumer threads
        pthread_t consumerThread;

        if (0 != pthread_create(&consumerThread, NULL, consumerFunc, &ret)) {
            fprintf(stderr, "Failed to launch consumer\n");
            ret = 1;
            goto deinit_IPC;
        }

        // Wait for thread to finish
        (void)pthread_join(consumerThread, NULL);
    }

deinit_IPC:
    ipcDeinit(&ipcWrapper);
    (void)NvSciIpcDeinit();
close_buf_module:
    (void)NvSciBufModuleClose(bufModule);
close_sync_module:
    (void)NvSciSyncModuleClose(syncModule);

    fprintf(stderr, "Sample completed\n");

    return ret;
}

// Checksum calculation
#define CRC32_POLYNOMIAL 0xEDB88320L

uint32_t GenerateCRC(uint8_t* data_ptr,
                     uint32_t height,
                     uint32_t width,
                     uint32_t pitch)
{
    uint32_t y = 0U, x = 0U;
    uint32_t crc = 0U, tmp;
    static uint32_t crcTable[256];
    static int initialized = 0;

    //Initialize CRC table, which is a one time operation
    if (!initialized) {
        for (int i = 0; i <= 255; i++) {
            tmp = i;
            for (int j = 8; j > 0; j--) {
                if (tmp & 1) {
                  tmp = (tmp >> 1) ^ CRC32_POLYNOMIAL;
                } else {
                  tmp >>= 1;
                }
            }
            crcTable[i] = tmp;
        }
        initialized = 1;
    }

    //Calculate CRC for the data
    for (y = 0U; y < height; y++) {
        for (x = 0U; x < width; x++) {
            tmp = (crc >> 8) & 0x00FFFFFFL;
            crc = tmp ^ crcTable[((uint32_t) crc ^ *(data_ptr + x)) & 0xFF];
        }
        data_ptr += pitch;
    }

    return crc;
}
