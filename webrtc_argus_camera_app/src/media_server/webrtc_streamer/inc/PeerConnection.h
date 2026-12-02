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

#include "PeerConnectionManager.h"
#include "rtc_base/thread.h"
#include "WebrtcCallbacks.h"
#include <jsoncpp/json/json.h>
#include <memory>

typedef struct
{
    std::mutex               m_Lock;
    std::condition_variable  m_cond;
} SyncObject;

class PeerConnectionBase
{
protected:
    PeerConnectionBase();

    rtc::Thread*        m_webrtcThread {nullptr};
    std::thread         m_thread;
    SyncObject  m_sync;

public:
    virtual ~PeerConnectionBase();
};

class PeerConnection : public PeerConnectionBase
{
public:
    PeerConnection(PeerConnectionManager* peerConnectionManager, const std::string& peerid,
                    const webrtc::PeerConnectionInterface::RTCConfiguration & config);

    virtual ~PeerConnection();

    void getIceCandidateList(Json::Value& out) { m_observer->getIceCandidateList(out); }
    void getStats(Json::Value& content);
    void isIceCandidateAdded();
    rtc::scoped_refptr<webrtc::PeerConnectionInterface> getRtcPeerConnection() { return m_pc; };

    void closePeerConnection();

    void setDeviceId(string deviceId)
    {
        m_deviceId = deviceId;
        m_observer->setDeviceId(m_deviceId);
    }
    void isClientMode(bool is_client)
    {
        m_isClient = is_client;
    }
    int notify(const string& change, const string& deviceId,  int width = 0, int height = 0)
    {
        return m_peerConnectionManager->notify(change, deviceId, width, height);
    }

    void startPlayback(const std::string &peerid);
    void deleteSeatFromRP(const string& peerId);
protected:
    int CreateAndAddTrack(string video, std::map<string, string>& opts
                        , string peerid, Json::Value& response);
    rtc::scoped_refptr<webrtc::VideoTrackSourceInterface> CreateVideoSource(
        const std::string & videourl, const std::map<std::string,std::string> & opts);
public:
    void removeTracks();

    friend void process_pc_message(std::shared_ptr<EventLoopData> data, void* parent);
    ErrorCode postToEventLoop(const string& task_name, const string& peerid,
                            Json::Value in, Json::Value req_info,
                            Json::Value& response, bool is_sync = true, uint32_t timeout = 0);
private:
    ErrorCode call(const Json::Value& req_info, const Json::Value& jmessage, Json::Value&);
    ErrorCode AddStreams(unordered_map<string, string> urlParameters,
                            std::map<std::string, std::string>& opts, Json::Value& offer);
    ErrorCode addIceCandidate(const std::string &peerid, const Json::Value& jmessage, Json::Value&);
    ErrorCode getPeerConnectionList(Json::Value&);
    ErrorCode getStreamList(Json::Value&);
    ErrorCode setAnswer(const Json::Value& in, Json::Value&);
    void setAudioPlayout(bool value);
    ErrorCode createOffer(Json::Value& offer);

private:
    std::unique_ptr<nv_webrtc::PeerConnectionObserver>      m_observer;
    PeerConnectionManager*                                   m_peerConnectionManager;
    const std::string                                        m_peerid;
    std::string                                              m_deviceId;
    rtc::scoped_refptr<webrtc::PeerConnectionInterface>      m_pc;
    Json::Value                                              m_iceCandidateList;
    rtc::scoped_refptr<nv_webrtc::PeerConnectionStatsCollectorCallback> m_statsCallback;
    bool                                                     m_deleting;
    rtc::scoped_refptr<webrtc::PeerConnectionFactoryInterface> m_peer_connection_factory;
    const std::regex                                         m_publishFilter;
    rtc::scoped_refptr<webrtc::AudioDecoderFactory>          m_audioDecoderfactory;
    rtc::scoped_refptr<webrtc::AudioDeviceModule>            m_audioDeviceModule;
    std::map<std::string, AudioVideoPair>                    m_stream_map;
    EventLoop                                                m_eventLoop;
    std::atomic<uint64_t>                                    m_prevTimestamp;
    std::atomic<uint64_t>                                    m_prevBytesReceived;

public:
    std::atomic<bool>                                        m_isIceConnected{false};
    std::atomic<bool>                                        m_isClient{false};
};
