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

#include "stats.h"

using namespace std;

void CodecStats::startProcessing()
{
    std::lock_guard<std::mutex> lock(m_queueLock);
    int64_t timeStampInUs = std::chrono::duration_cast<std::chrono::microseconds>
        (std::chrono::system_clock::now().time_since_epoch()).count();
    qTimestamp.push(timeStampInUs);
    m_qTsCond.notify_all();
}

void CodecStats::finishProcessing()
{
    std::lock_guard<std::mutex> lock(m_queueLock);

    if (!qTimestamp.empty())
    {
        int64_t timeStampInUs =  qTimestamp.front();
        qTimestamp.pop();
        int64_t timeStampOutUs = std::chrono::duration_cast<std::chrono::microseconds>
            (std::chrono::system_clock::now().time_since_epoch()).count();
        int64_t latency = timeStampOutUs - timeStampInUs;
        setLatency(latency);
        printFrameStats();
    }
}

void CodecStats::clearQueue()
{
    std::lock_guard<std::mutex> lock(m_queueLock);
    while (!qTimestamp.empty())
    {
        qTimestamp.pop();
    }
}

void CodecStats::printTotalStats()
{
    if (m_totalFrames > 0)
    {
        LOG(info) << "\n--------- Element name = " << elementName << "------------------" <<
                    "\nTotal units processed = " << m_totalFrames <<
                    "\nAverage latency(in us) = " << (m_totalLatency / m_totalFrames) <<
                    "\nMin latency(in us) = " << m_minLatency <<
                    "\nMax latency(in us) = " << m_maxLatency <<
                    "\n-------------------------------------------------------\n";
    }
}

void CodecStats::printFrameStats()
{
    if (m_totalFrames > 0)
    {
        LOG(verbose2) << "\nTotal " << elementName << "d frames: "<< m_totalFrames <<
                        " Current average latency(in us): " << (m_totalLatency / m_totalFrames) <<
                        " Current min latency(in us): " << m_minLatency <<
                        " Current max latency(in us): " << m_maxLatency;
    }
}

void CodecStats::setLatency(int64_t latency)
{
    m_totalFrames++;
    m_totalLatency += latency;
    if (latency < m_minLatency)
    {
        m_minLatency = latency;
    }
    if (latency > m_maxLatency)
    {
        m_maxLatency = latency;
    }
}

void CodecStats::setElementName(std::string name)
{
    elementName = name;
}

std::string CodecStats::getElementName()
{
    return elementName;
}
