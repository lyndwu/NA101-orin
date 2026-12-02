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

#include "api/peer_connection_interface.h"
#include "fps_display.h"
#include "logger.h"

#include <string>
#include <future>
#include <jsoncpp/json/json.h>

class PeerConnection;

namespace nv_webrtc
{
class PeerConnectionObserver;

class SetSessionDescriptionObserver : public webrtc::SetSessionDescriptionObserver
{
    public:
        static SetSessionDescriptionObserver* Create(webrtc::PeerConnectionInterface* pc, std::promise<const webrtc::SessionDescriptionInterface*> & promise, std::string &sdp)
        {
            return new rtc::RefCountedObject<SetSessionDescriptionObserver>(pc, promise, sdp);
        }
        virtual void OnSuccess();
        virtual void OnFailure(webrtc::RTCError error);
    protected:
        SetSessionDescriptionObserver(webrtc::PeerConnectionInterface* pc, std::promise<const webrtc::SessionDescriptionInterface*> & promise, std::string &sdp) : m_pc(pc), m_promise(promise), m_sdp(sdp) {};

    private:
        webrtc::PeerConnectionInterface* m_pc;
        std::promise<const webrtc::SessionDescriptionInterface*> & m_promise;
        std::string &m_sdp;
};

class CreateSessionDescriptionObserver : public webrtc::CreateSessionDescriptionObserver
{
    public:
        static CreateSessionDescriptionObserver* Create(webrtc::PeerConnectionInterface* pc, std::promise<const webrtc::SessionDescriptionInterface*> & promise, std::string &sdp)
        {
            return new rtc::RefCountedObject<CreateSessionDescriptionObserver>(pc,promise, sdp);
        }
        virtual void OnSuccess(webrtc::SessionDescriptionInterface* desc);
        virtual void OnFailure(webrtc::RTCError error);
    protected:
        CreateSessionDescriptionObserver(webrtc::PeerConnectionInterface* pc, std::promise<const webrtc::SessionDescriptionInterface*> & promise, std::string &sdp) : m_pc(pc), m_promise(promise), m_sdp(sdp) {};

    private:
        webrtc::PeerConnectionInterface*                           m_pc;
        std::promise<const webrtc::SessionDescriptionInterface*> & m_promise;
        std::string &m_sdp;
};

class PeerConnectionStatsCollectorCallback : public webrtc::RTCStatsCollectorCallback
{
    public:
        PeerConnectionStatsCollectorCallback() {}
        void clearReport() { m_report.clear(); }
        Json::Value getReport() { return m_report; }

    protected:
        virtual void OnStatsDelivered(const rtc::scoped_refptr<const webrtc::RTCStatsReport>& report);

        Json::Value m_report;
};

class PeerConnectionObserver : public webrtc::PeerConnectionObserver
{
public:
    PeerConnectionObserver(PeerConnection* peerConnection, const std::string& peerid);
    virtual ~PeerConnectionObserver();

    void getIceCandidateList(Json::Value& out) { out = m_iceCandidateList; }

    // PeerConnectionObserver interface
    virtual void OnDataChannel(rtc::scoped_refptr<webrtc::DataChannelInterface> channel);
    virtual void OnRenegotiationNeeded();

    virtual void OnIceCandidate(const webrtc::IceCandidateInterface* candidate);

    virtual void OnIceCandidateError(const std::string& host_candidate,
                            const std::string& url,
                            int error_code,
                            const std::string& error_text);

    virtual void OnIceSelectedCandidatePairChanged(const cricket::CandidatePairChangeEvent &event);

    virtual void OnSignalingChange(webrtc::PeerConnectionInterface::SignalingState state);

    // Called any time the PeerConnectionState changes.
    virtual void OnConnectionChange(webrtc::PeerConnectionInterface::PeerConnectionState new_state);
    virtual void OnIceConnectionChange(webrtc::PeerConnectionInterface::IceConnectionState state);
    virtual void OnIceGatheringChange(webrtc::PeerConnectionInterface::IceGatheringState) {
    }

    void setDeviceId(std::string deviceId)
    {
        m_deviceId = deviceId;
    }

private:
    PeerConnection*                                          m_peerConnection;
    const std::string                                        m_peerid;
    std::string                                              m_deviceId;
    Json::Value                                              m_iceCandidateList;
    rtc::scoped_refptr<PeerConnectionStatsCollectorCallback> m_statsCallback;
    std::mutex                                               m_iceCandidateMonitorMutex;
    std::condition_variable                                  m_iceCandidateMonitorCv;
    std::atomic<uint64_t>                                    m_prevTimestamp;
    std::atomic<uint64_t>                                    m_prevBytesReceived;
    std::atomic<bool>                                        m_isIceCandidateReceived{false};
};
} // namespace nv_webrtc
