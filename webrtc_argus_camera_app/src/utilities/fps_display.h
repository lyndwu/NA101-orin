/*
 * SPDX-FileCopyrightText: Copyright (c) 2024 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
 * SPDX-License-Identifier: MIT
 *
 * Permission is hereby granted, free of charge, to any person obtaining a
 * copy of this software and associated documentation files (the "Software"),
 * to deal in the Software without restriction, including without limitation
 * the rights to use, copy, modify, merge, publish, distribute, sublicense,
 * and/or sell copies of the Software, and to permit persons to whom the
 * Software is furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in
 * all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL
 * THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING
 * FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER
 * DEALINGS IN THE SOFTWARE.
 */

#pragma once
#include "logger.h"
#include <string.h>


#define DEFAULT_FPS_CAPTURE_INTERVAL_SEC 5  // 5 secs
#define DEFAULT_FPS_PUBLISH_INTERVAL_SEC 60 // 60 secs

class FPSDisplay
{
public:
    FPSDisplay(int capture_interval_secs, int publish_interval_secs)
    : m_fpsCaptureIntervalSecs (capture_interval_secs * 1000 * 1000)
    , m_fpsPublishIntervalSecs (publish_interval_secs * 1000 * 1000)
    {
    }
    FPSDisplay()
    {
        m_fpsCaptureIntervalSecs = DEFAULT_FPS_CAPTURE_INTERVAL_SEC * 1000 * 1000;
        m_fpsPublishIntervalSecs = DEFAULT_FPS_PUBLISH_INTERVAL_SEC * 1000 * 1000;
    }
    ~FPSDisplay(){ }

    void       displayFPS           (unsigned long pts_in_ms, string peerId_streamId);
    double     getAvgFPS            () { return m_avgFPS; }
    int        getInstFPS           () { return m_instFPS; }

private:
    /* Below data structure is required only for fps calculation */
    struct timeval                                  m_prevDumpTime {0, 0};
    unsigned long                                   m_sumDiff {0};
    unsigned long                                   m_prevBufferTime {1000};
    unsigned                                        m_frameCount {0};
    struct timeval                                  m_prevCaptureTime {0, 0};
    struct timeval                                  m_prevPublishTime {0, 0};
    std::vector<double>                             m_fpsVector;
    string                                          m_fpsValues;
    int                                             m_fpsCaptureIntervalSecs {0};
    int                                             m_fpsPublishIntervalSecs {0};
    double                                          m_avgFPS {0.0};
    double                                          m_instFPS {0.0};
};
