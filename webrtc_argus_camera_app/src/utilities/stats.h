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

#include <vector>
#include <queue>
#include <mutex>
#include <jsoncpp/json/json.h>
#include <condition_variable>
#include "logger.h"

using namespace std;

struct LatencyStats
{
     LatencyStats() : m_totalFrames(0)
                    , m_totalLatency(0)
                    , m_minLatency(std::numeric_limits<int64_t>::max())
                    , m_maxLatency(0)
    {
    }
    ~LatencyStats()
    {

    }
    void clear()
    {
        m_totalFrames = 0;
        m_totalLatency = 0;
        m_minLatency = std::numeric_limits<int64_t>::max();
        m_maxLatency = 0;
    }
    int64_t                 m_totalFrames;
    int64_t                 m_totalLatency;
    int64_t                 m_minLatency;
    int64_t                 m_maxLatency;
};

class CodecStats : public LatencyStats
{
    public:
        CodecStats() {}
        ~CodecStats() {}
        void startProcessing();
        void finishProcessing();
        void clearQueue();
        void printTotalStats();
        void printFrameStats();
        void setLatency(int64_t latency);
        void setElementName(std::string name);
        std::string getElementName();

    private:
        std::queue<int64_t> qTimestamp;
        std::mutex   m_queueLock;
        std::condition_variable  m_qTsCond;
        std::string elementName;
};

class Stats
{
    public:
        struct StreamStats
        {
            Json::Value m_transcodeStats;
            std::time_t m_lastAccessTime;
            double      m_avgFps{0};
            int         m_width{0};
            int         m_height{0};
        };

        static Stats& getInstance()
        {
            static Stats m_instance;
            return m_instance;
        }

        bool isDataStale(std::time_t accessTime)
        {
            std::time_t now = std::time(nullptr);
            return (now - accessTime >=  (10)); // data older than 10 seconds is stale.
        }

        std::map<std::string, StreamStats> getPeerStatsMap ()
        {
            return m_peerStatsMap;
        }

        void setPeerStatsMap (std::pair<std::string, StreamStats> peerStatsPair)
        {
            LOG(verbose) << "Added / Updated entry for peer id = " << peerStatsPair.first << std::endl;
            std::lock_guard<std::mutex> peerStatsLock(m_peerStatsMapMutex);
            m_peerStatsMap[peerStatsPair.first] = peerStatsPair.second;
        }

        void erasePeerStatsMapEntry (std::string peerId)
        {
            LOG(verbose) << "Removing entry for peer id = " << peerId  << std::endl;
            std::lock_guard<std::mutex> peerStatsLock(m_peerStatsMapMutex);
            m_peerStatsMap.erase(peerId);
        }

        void setPeerStatsMapFps (std::string peerId, double fps)
        {
            std::lock_guard<std::mutex> peerStatsLock(m_peerStatsMapMutex);
            std::map<std::string, Stats::StreamStats>::iterator peer_stats_maps_it = m_peerStatsMap.find(peerId);
            if (peer_stats_maps_it != m_peerStatsMap.end())
            {
                peer_stats_maps_it->second.m_avgFps = fps;
            }
        }

        void setPeerStatsMapResolution (std::string peerId, int width, int height)
        {
            std::lock_guard<std::mutex> peerStatsLock(m_peerStatsMapMutex);
            std::map<std::string, Stats::StreamStats>::iterator peer_stats_maps_it = m_peerStatsMap.find(peerId);
            if (peer_stats_maps_it != m_peerStatsMap.end())
            {
                peer_stats_maps_it->second.m_width = width;
                peer_stats_maps_it->second.m_height = height;
            }
        }

        void addQueueEntry (std::pair<uint64_t, uint64_t> timeStampPair)
        {
            LOG(verbose) << "Adding Queue entry" << std::endl;
            std::lock_guard<std::mutex> peerStatsLock(m_timeStampQueueMutex);

            /* limiting the size of queue to last 10 requests only */
            if (m_timeStampRequests.size() == 10)
            {
                m_timeStampRequests.pop();
            }
            m_timeStampRequests.push(timeStampPair);
        }

        std::queue<std::pair <uint64_t, uint64_t>> getQueue ()
        {
            return m_timeStampRequests;
        }

    private:
        /* Here will be the instance stored. */
        std::map<std::string, StreamStats>               m_peerStatsMap;
        std::queue<std::pair< uint64_t, uint64_t> >      m_timeStampRequests;
        std::mutex                                       m_peerStatsMapMutex;
        std::mutex                                       m_timeStampQueueMutex;

        /* Private constructor to prevent instancing. */
        Stats () {}
        ~Stats () {}
};
