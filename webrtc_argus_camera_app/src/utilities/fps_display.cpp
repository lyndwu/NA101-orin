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

#include "fps_display.h"
#include <sys/time.h>

void FPSDisplay::displayFPS(unsigned long pts, string peerId_streamId)
{
    struct timeval timeNow;

    uint64_t current_diff = (pts - m_prevBufferTime);
    m_sumDiff = m_sumDiff + current_diff;
    m_prevBufferTime = pts;
    m_frameCount++;
    m_instFPS = (1000.00) / (m_sumDiff/m_frameCount);

    gettimeofday(&timeNow, NULL);
    long elapsed_time = timevaldiff(m_prevDumpTime, timeNow);
    if (elapsed_time >= 1000000)    // 1sec
    {
        double fps_val = 0;
        if (m_sumDiff && m_frameCount)
        {
            fps_val  = m_instFPS;
        }
        m_prevDumpTime = timeNow;
        m_sumDiff = 0;
        m_frameCount = 0;
        m_fpsVector.push_back(fps_val);

        elapsed_time = timevaldiff(m_prevCaptureTime, timeNow);
        if (elapsed_time >= m_fpsCaptureIntervalSecs)
        {
            double sum = 0.0;
            for (const double &i: m_fpsVector)
            {
                sum += (double)i;
            }
            m_avgFPS = sum / m_fpsVector.size();
            if (m_fpsValues.empty())
                m_fpsValues = to_string(m_avgFPS);
            else
                m_fpsValues = m_fpsValues + ", " + to_string(m_avgFPS);

            m_fpsVector.clear();
            m_prevCaptureTime = timeNow;
        }
        elapsed_time = timevaldiff(m_prevPublishTime, timeNow);
        if (elapsed_time > m_fpsPublishIntervalSecs)
        {
            LOG(warning) << "Unique ID = " << peerId_streamId << " FPS = { " << m_fpsValues << " }" << endl;
            m_fpsValues.clear();
            m_prevPublishTime = timeNow;
        }
    }
    else
    {
        m_avgFPS = -1;
    }
}
