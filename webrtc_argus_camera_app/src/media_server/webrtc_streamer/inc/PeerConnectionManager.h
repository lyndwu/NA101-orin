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

#include <string>
#include <mutex>
#include <regex>
#include <thread>
#include <future>

#include "api/peer_connection_interface.h"

#include "modules/audio_device/include/audio_device.h"

#include "rtc_base/logging.h"
#include "rtc_base/strings/json.h"

#include "HttpServerRequestHandler.h"
#include "logger.h"
#include "event_loop.h"
#include "stats.h"
#include "fps_display.h"

// #define ASYNC_API
#define PEER_CONNECTION_TIMEOUT_THREAD_COUNT 1
#define WEBRTC_PREFIX "webrtc_"
#define WEBRTC_INPUT_DATA_WATCH_DOG_SCHEDULER_INTERVAL  12s
#define WEBRTC_INPUT_FPS_CAPTURE_INTERVAL_SEC 2
#define WEBRTC_INPUT_FPS_PUBLISH_INTERVAL_SEC 20
#define STANDARD_BITRATE_720P_KBPS 3000

typedef std::pair< rtc::scoped_refptr<webrtc::VideoTrackSourceInterface>, rtc::scoped_refptr<webrtc::AudioSourceInterface>> AudioVideoPair;

struct ClientInfo
{
    std::string m_ipAddress;
    std::string m_deviceId;
    std::string m_streamId;
};

class PeerConnection;
class PeerConnectionManager
{
    public:
        PeerConnectionManager(const webrtc::AudioDeviceModule::AudioLayer audioLayer,
            const std::string& publishFilter);
        virtual ~PeerConnectionManager();

        ErrorCode startStream(const Json::Value& req_info, const Json::Value &in, Json::Value &response);
        ErrorCode stopStream(const Json::Value& req_info, const Json::Value &in, Json::Value &response);
        ErrorCode switchStream(const Json::Value& req_info, const Json::Value &in, Json::Value &response);

        int notify(const string& change, const string& deviceId, int width = 0, int height = 0);
        void InitializePeerConnection();
        void DestroyPeerConnections();
        const std::map<std::string,HttpServerRequestHandler::httpFunction> getHttpApi() { return m_func; };

        ErrorCode getIceCandidateList(const std::string &peerid, Json::Value&);
        ErrorCode addIceCandidate(const std::string &peerid, const Json::Value& in, Json::Value&);
        ErrorCode getVideoDeviceList(Json::Value&);
        ErrorCode getAudioDeviceList(Json::Value&);
        ErrorCode hangUp(const std::string peerid, Json::Value&);
        ErrorCode call(const Json::Value& req_info, const Json::Value& jmessage, Json::Value&);
        ErrorCode getIceServers(const std::string& peerid, const std::string& clientIp, Json::Value&);
        ErrorCode getPeerConnectionList(Json::Value&);
        ErrorCode getStreamList(Json::Value&);
        ErrorCode createOffer(unordered_map<string, string> urlParameters, std::map<std::string, std::string>& opts, Json::Value&);
        ErrorCode setAnswer(const std::string &peerid, const Json::Value& in, Json::Value&);
        ErrorCode getStreamStats(std::string &peerid, Json::Value&, string deviceid = "");
        ErrorCode controlStream(const std::string action, const std::string &peerid, const Json::Value &, Json::Value&);
        ErrorCode getCurrentPosition(const std::string &peerId, Json::Value& value);
        ErrorCode getStreamStatus(const std::string &peerId, const std::string &overlay, const Json::Value& req_info, const Json::Value& in, Json::Value& response);
        ErrorCode getStreamOverlayStatus(const std::string &peerId, Json::Value& response);
        const Json::Value getTimeStampMap();
        ErrorCode checkPeerConnectionErrors(const string& peerid, const Json::Value &in, Json::Value& response);
        void resolveAndValidateRP();
#ifdef ASYNC_API
        friend void process_peer_message(std::shared_ptr<EventLoopData> data, void* parent);
        ErrorCode postToEventLoop(const string& task_name, const string& peerid,
                                    Json::Value in, Json::Value req_info,
                                    Json::Value& response, bool is_async = true, uint32_t timeout = 0);
#endif
    protected:
        shared_ptr<PeerConnection>                            CreatePeerConnection(const std::string& peerid);
        bool                                                  streamStillUsed(const std::string & streamLabel);
        const std::list<std::string>                          getVideoCaptureDeviceList();
        rtc::scoped_refptr<webrtc::PeerConnectionInterface>   getRtcPeerConnection(const std::string& peerid);
        const std::string                                     sanitizeLabel(const std::string &label);
        bool                                                  limitWebrtcConnections();
        bool                                                  isPeerIdUnique(const std::string peerid);
    private:
        ErrorCode getOverlayStatus(const string peerId, Json::Value& response);
        ErrorCode checkParamErrors(const Json::Value& req_info, const Json::Value& in, Json::Value& response);
        std::vector<string> getIceServersInternal(const std::string &peerId);
        std::vector<string> getIceServersForSpecificPeer(const std::string &peerId);
        ErrorCode createWebrtcDevice(const string peerid, const string username);
        ErrorCode getQuery(const Json::Value& req_info, const Json::Value& in, Json::Value&);
        shared_ptr<PeerConnection> getPeerConnection(const std::string &peerid);
        void insertPeerConnection(const std::string &peerid, shared_ptr<PeerConnection> pc);
        void erasePeerConnection(const std::string &peerid);
    protected:
        std::unique_ptr<webrtc::TaskQueueFactory>                       m_taskQueueFactory;
        rtc::scoped_refptr<webrtc::AudioDeviceModule>                   m_audioDeviceModule;
#ifndef ASYNC_API
        std::mutex                                                      m_peerMapMutex;
        std::mutex                                                      m_streamMapMutex;
#endif
        std::map<std::string, shared_ptr<PeerConnection> >              m_peerConnectionMap;
        std::map<std::string, PeerConnection* >                         m_peerInputConnections;
        std::map<std::string, AudioVideoPair>                           m_stream_map;
        const std::regex                                                m_publishFilter;
        std::map<std::string,HttpServerRequestHandler::httpFunction>    m_func;
        std::map<std::string, std::vector<string>>                      m_turnserverPeerMap;
        std::mutex                                                      m_turnserverPeerLock;
        unsigned int                                                    m_turnserverIndex {0};
    private:
#ifdef ASYNC_API
        EventLoop                                                       m_eventLoop;
#endif
    public:
        std::map<std::string, ClientInfo>                               m_clientMap;
};
