//! \file
//! \brief NvStreams rawstream IPC operations file (Linux).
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
#include <time.h>
#include <poll.h>

// Maximum number of EINTR retries before giving up (prevents infinite loop in signal storm)
#define MAX_EINTR_RETRIES 100

// Initialize one end of named communcation channel
NvSciError ipcInit(const char* endpointName, IpcWrapper* ipcWrapper)
{
    NvSciError err = NvSciError_Success;

    // Open named endpoint
    err = NvSciIpcOpenEndpoint(endpointName, &ipcWrapper->endpoint);
    if (err != NvSciError_Success) {
        fprintf(stderr, "Unable to open endpoint %s (%x)\n",
                endpointName, err);
        goto fail;
    }

    // initialize IPC event notifier
    err = NvSciIpcGetLinuxEventFd(ipcWrapper->endpoint, &ipcWrapper->ipcEventFd);
    if (err != NvSciError_Success) {
        fprintf(stderr, "Unable to get Linux event fd (%x)\n", err);
        goto fail;
    }

    // Retrieve endpoint info
    err = NvSciIpcGetEndpointInfo(ipcWrapper->endpoint, &ipcWrapper->info);
    if (NvSciError_Success != err) {
        fprintf(stderr, "Unable to retrieve IPC endpoint info (%x)", err);
        goto fail;
    }

    err = NvSciIpcResetEndpointSafe(ipcWrapper->endpoint);
    if (NvSciError_Success != err) {
        fprintf(stderr, "Unable to reset IPC endpoint (%x)", err);
    }

fail:
    return err;
}

// Clean up IPC when done
void ipcDeinit(IpcWrapper* ipcWrapper)
{
    NvSciError err = NvSciIpcCloseEndpointSafe(ipcWrapper->endpoint, false);
    if (NvSciError_Success != err) {
        fprintf(stderr, "NvSciIpcCloseEndpointSafe failed (%x)\n", err);
    }
}

// Wait for an event on IPC channel
static NvSciError waitEvent(IpcWrapper* ipcWrapper, uint32_t value)
{
    struct pollfd pfd;
    uint32_t event = 0;
    NvSciError err;
    int eintr_count = 0;

    while (true) {
        // Get pending IPC events
        err = NvSciIpcGetEventSafe(ipcWrapper->endpoint, &event);
        if (NvSciError_Success != err) {
            fprintf(stderr, "NvSciIpcGetEventSafe failed (%x)\n", err);
            return err;
        }
        // Return if event is the kind we're looking for
        if (0U != (event & value)) {
            break;
        }

        // Wait for signalling indicating new event
        pfd.fd = ipcWrapper->ipcEventFd;
        pfd.events = POLLIN;
        pfd.revents = 0;

        int poll_ret = poll(&pfd, 1, -1);  // -1 = infinite timeout
        if (poll_ret < 0) {
            if (errno == EINTR) {
                // Interrupted by signal, retry with limit
                if (++eintr_count > MAX_EINTR_RETRIES) {
                    fprintf(stderr, "Too many EINTR retries (%d), possible signal storm\n", eintr_count);
                    return NvSciError_ResourceError;
                }
                continue;
            }
            // Other poll failure
            fprintf(stderr, "poll failed (errno: %d)\n", errno);
            return NvSciError_ResourceError;
        }
        eintr_count = 0;  // Reset counter on successful poll
        if (poll_ret == 0) {
            // Timeout (shouldn't happen with -1)
            return NvSciError_NvSciIpcUnknown;
        }
        if (!(pfd.revents & POLLIN)) {
            // Event but not POLLIN
            return NvSciError_NvSciIpcUnknown;
        }
    }
    return NvSciError_Success;
}

// Send a message over IPC
NvSciError ipcSend(IpcWrapper* ipcWrapper, const void* buf, const size_t size)
{
    NvSciError err = NvSciError_Success;
    bool done = false;
    uint32_t bytes;

    // Loop until entire message sent
    while (done == false) {

        // Wait for room in channel to send a message
        err = waitEvent(ipcWrapper, NV_SCI_IPC_EVENT_WRITE);
        if (NvSciError_Success != err) {
            goto fail;
        }

        assert(size <= UINT32_MAX);

        // Send as much of the message as we can
        err = NvSciIpcWriteSafe(ipcWrapper->endpoint, buf, (uint32_t)size,
                                &bytes);
        if (NvSciError_Success != err) {
            fprintf(stderr, "IPC write failed (%x)\n", err);
            goto fail;
        }

        // For this simple sample, we just fail if the entire message wasn't
        //   sent. Could instead retry to send the rest.
        if (size != (size_t)bytes) {
            fprintf(stderr, "Failed to send entire message (%u < %zu)\n",
                    bytes, size);
            err = NvSciError_NvSciIpcUnknown;
            goto fail;
        }
        done = true;
    }

fail:
    return err;
}

// Receive a message over IPC
NvSciError ipcRecvFill(IpcWrapper* ipcWrapper, void* buf, const size_t size)
{
    NvSciError err = NvSciError_Success;
    bool done = false;
    uint32_t bytes;

    // Loop until entire message received
    while (done == false) {

        // Wait for incoming data
        err = waitEvent(ipcWrapper, NV_SCI_IPC_EVENT_READ);
        if (NvSciError_Success != err) {
            goto fail;
        }

        assert(size <= UINT32_MAX);

        // Read as much of the message as we can
        err = NvSciIpcReadSafe(ipcWrapper->endpoint, buf, (uint32_t)size,
                               &bytes);
        if (NvSciError_Success != err) {
            fprintf(stderr, "IPC read failed (%x)\n", err);
            goto fail;
        }

        // For this simple sample, we just fail if the entire message wasn't
        //   read. Could instead retry to receive the rest.
        if (size != (size_t)bytes) {
            fprintf(stderr, "Failed to read entire message (%u < %zu)\n",
                    bytes, size);
            err = NvSciError_NvSciIpcUnknown;
            goto fail;
        }
        done = true;
    }

fail:
    return err;
}

// Receive a message over IPC with timeout
// Returns NvSciError_Timeout if timeout expires
NvSciError ipcRecvFillWithTimeout(IpcWrapper* ipcWrapper, void* buf,
                                   const size_t size, int timeout_sec)
{
    NvSciError err = NvSciError_Success;
    bool done = false;
    uint32_t bytes;
    uint32_t event = 0;
    struct pollfd pfd;
    time_t start_time = time(NULL);
    time_t current_time;
    int eintr_count = 0;

    // Loop until entire message received or timeout
    while (done == false) {
        // Check if timeout expired
        current_time = time(NULL);
        if (current_time - start_time >= timeout_sec) {
            return NvSciError_Timeout;
        }

        // Get pending IPC events
        err = NvSciIpcGetEventSafe(ipcWrapper->endpoint, &event);
        if (NvSciError_Success != err) {
            fprintf(stderr, "NvSciIpcGetEventSafe failed (%x)\n", err);
            return err;
        }

        // If data ready, read it
        if (0U != (event & NV_SCI_IPC_EVENT_READ)) {
            assert(size <= UINT32_MAX);

            err = NvSciIpcReadSafe(ipcWrapper->endpoint, buf, (uint32_t)size, &bytes);
            if (NvSciError_Success != err) {
                fprintf(stderr, "IPC read failed (%x)\n", err);
                return err;
            }

            if (size != (size_t)bytes) {
                fprintf(stderr, "Failed to read entire message (%u < %zu)\n",
                        bytes, size);
                return NvSciError_NvSciIpcUnknown;
            }
            done = true;
            break;
        }

        // Wait for event (1 second intervals to check timeout)
        pfd.fd = ipcWrapper->ipcEventFd;
        pfd.events = POLLIN;
        pfd.revents = 0;

        int poll_ret = poll(&pfd, 1, 1000);  // 1000ms = 1 second timeout
        if (poll_ret < 0) {
            if (errno == EINTR) {
                // Interrupted by signal, retry with limit
                if (++eintr_count > MAX_EINTR_RETRIES) {
                    fprintf(stderr, "Too many EINTR retries (%d), possible signal storm\n", eintr_count);
                    return NvSciError_ResourceError;
                }
                // Continue and check timeout on next iteration
                continue;
            }
            // Other poll failure
            fprintf(stderr, "poll failed (errno: %d)\n", errno);
            return NvSciError_ResourceError;
        }
        eintr_count = 0;  // Reset counter on successful poll
        // poll_ret == 0 means timeout (1 second elapsed), which is expected
        // poll_ret > 0 means event ready, will be handled in next loop iteration
    }

    return NvSciError_Success;
}
