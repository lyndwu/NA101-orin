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

#include "WebrtcCallbacks.h"
#include "PeerConnection.h"
#include "pc/session_description.h"
#include "p2p/base/transport_info.h"
#include "rtc_base/ref_counted_object.h"

using namespace nv_webrtc;

// Names used for a IceCandidate JSON object.
const char kCandidateSdpMidName[] = "sdpMid";
const char kCandidateSdpMlineIndexName[] = "sdpMLineIndex";
const char kCandidateSdpName[] = "candidate";

// Names used for a SessionDescription JSON object.
const char kSessionDescriptionTypeName[] = "type";
const char kSessionDescriptionSdpName[] = "sdp";

inline const char* PeerConnectionStateString(webrtc::PeerConnectionInterface::PeerConnectionState state)
{
    switch (state)
    {
        case webrtc::PeerConnectionInterface::PeerConnectionState::kNew:   return "New";
        case webrtc::PeerConnectionInterface::PeerConnectionState::kConnecting:   return "Connecting";
        case webrtc::PeerConnectionInterface::PeerConnectionState::kConnected:   return "Connected";
        case webrtc::PeerConnectionInterface::PeerConnectionState::kDisconnected:   return "Disconnected";
        case webrtc::PeerConnectionInterface::PeerConnectionState::kFailed:   return "Failed";
        case webrtc::PeerConnectionInterface::PeerConnectionState::kClosed:   return "Closed";
        default:      return "Invalid";
    }
}

inline const char* IceConnectionStateString(webrtc::PeerConnectionInterface::IceConnectionState state)
{
    switch (state)
    {
        case webrtc::PeerConnectionInterface::kIceConnectionNew:   return "New";
        case webrtc::PeerConnectionInterface::kIceConnectionChecking:   return "Checking";
        case webrtc::PeerConnectionInterface::kIceConnectionConnected:   return "Connected";
        case webrtc::PeerConnectionInterface::kIceConnectionCompleted:   return "Completed";
        case webrtc::PeerConnectionInterface::kIceConnectionFailed:   return "Failed";
        case webrtc::PeerConnectionInterface::kIceConnectionDisconnected:   return "Disconnected";
        case webrtc::PeerConnectionInterface::kIceConnectionClosed:   return "Closed";
        case webrtc::PeerConnectionInterface::kIceConnectionMax:   return "Max";
        default:      return "Invalid";
    }
}

PeerConnectionObserver::PeerConnectionObserver(PeerConnection* peerConnection,
                                                const std::string& peerid)
                            : m_peerConnection(peerConnection)
                            , m_peerid(peerid)
                            , m_iceCandidateList(Json::arrayValue)
                            , m_prevTimestamp(0)
                            , m_prevBytesReceived(0)
{
    LOG(verbose) << __FUNCTION__ << "CreatePeerConnection peerid:" << peerid;
    m_statsCallback = rtc::make_ref_counted<PeerConnectionStatsCollectorCallback>();
}

PeerConnectionObserver::~PeerConnectionObserver()
{
    LOG(info) << __PRETTY_FUNCTION__ << endl;
}

/* ---------------------------------------------------------------------------
**  ICE callback
** -------------------------------------------------------------------------*/
void PeerConnectionObserver::OnIceCandidate(const webrtc::IceCandidateInterface *candidate)
{
    if (candidate == nullptr)
    {
        return;
    }
    std::string candidate_string;
    if (!candidate->ToString(&candidate_string))
    {
        LOG(error) << "Failed to serialize candidate";
    }
    else
    {
        LOG(info) << "OnIceCandidate candidate = " << candidate_string << endl;
        Json::Value jmessage;
        jmessage[kCandidateSdpMidName] = candidate->sdp_mid();
        jmessage[kCandidateSdpMlineIndexName] = candidate->sdp_mline_index();
        jmessage[kCandidateSdpName] = candidate_string;
        m_iceCandidateList.append(jmessage);
    }
}

/* ---------------------------------------------------------------------------
**  ICE candidate pair selected callback
** -------------------------------------------------------------------------*/
void PeerConnectionObserver::OnIceSelectedCandidatePairChanged(const cricket::CandidatePairChangeEvent &event)
{
    LOG(info) << "Last pair received time:" << event.last_data_received_ms << ", reason: " << event.reason << endl;
    LOG(info) << "Local candidate = { " << event.selected_candidate_pair.local.network_id()
                                    << ", " << event.selected_candidate_pair.local.type()
                                    << ", " << event.selected_candidate_pair.local.network_name()
                                    << ", " << event.selected_candidate_pair.local.protocol()
                                    << ", " << event.selected_candidate_pair.local.address().ToString() << " }" << endl;

    LOG(info) << "Remote candidate = { " << event.selected_candidate_pair.remote.network_id()
                                    << ", " << event.selected_candidate_pair.remote.type()
                                    << ", " << event.selected_candidate_pair.remote.network_name()
                                    << ", " << event.selected_candidate_pair.remote.protocol()
                                    << ", " << event.selected_candidate_pair.remote.address().ToString() << " }" << endl;
}

/* ---------------------------------------------------------------------------
**  ICE Candidate Error callback
** -------------------------------------------------------------------------*/
void PeerConnectionObserver::OnIceCandidateError(const std::string& host_candidate,
                                                const std::string& url,
                                                int error_code,
                                                const std::string& error_text)
{
    LOG(error) << "ICE candidate error host_candidate:" << host_candidate << ", url:" << url << endl;
    if (error_code >= 300 && error_code <= 699)
    {
        // STUN errors are in the range 300-699. See RFC 5389, section 15.6 for a list of codes.
        // TURN adds a few more error codes; see RFC 5766, section 15 for details.
        LOG(error) << "STUN/TURN error[" << error_code << "] : " << error_text << endl;
    }
    else if (error_code >= 700 && error_code <= 799)
    {
        // Server could not be reached; a specific error number is
        // provided but these are not yet specified.
        LOG(error) << "Server error["<< error_code << "] : " << error_text << endl;
    }
}


void SetSessionDescriptionObserver::OnSuccess()
{
    if (m_pc && m_pc->local_description())
    {
        m_pc->local_description()->ToString(&m_sdp);
        m_promise.set_value(m_pc->local_description());
    }
    else if (m_pc && m_pc->remote_description())
    {
        m_promise.set_value(m_pc->remote_description());
    }
}
void SetSessionDescriptionObserver::OnFailure(webrtc::RTCError error)
{
    LOG(error) << __PRETTY_FUNCTION__ << " " << error.message();
    m_promise.set_value(NULL);
}

void CreateSessionDescriptionObserver::OnSuccess(webrtc::SessionDescriptionInterface* desc)
{
    if (desc)
    {
        m_pc->SetLocalDescription(SetSessionDescriptionObserver::Create(m_pc, m_promise, m_sdp), desc);
    }
}

void CreateSessionDescriptionObserver::OnFailure(webrtc::RTCError error)
{
    LOG(error) << __PRETTY_FUNCTION__ << " " << error.message();
    m_promise.set_value(NULL);
}

void PeerConnectionStatsCollectorCallback::OnStatsDelivered(const rtc::scoped_refptr<const webrtc::RTCStatsReport>& report)
{
    for (const webrtc::RTCStats& stats : *(report.get()))
    {
        Json::Value statsMembers;
        for (const webrtc::RTCStatsMemberInterface* member : stats.Members())
        {
            statsMembers[member->name()] = member->ValueToString();
        }
        m_report[stats.id()] = statsMembers;
    }
}

void PeerConnectionObserver::OnDataChannel(rtc::scoped_refptr<webrtc::DataChannelInterface> channel)
{
    LOG(verbose) << __PRETTY_FUNCTION__;
}

void PeerConnectionObserver::OnRenegotiationNeeded()
{
    LOG(verbose) << __PRETTY_FUNCTION__ << " peerid:" << m_peerid << endl;
}

void PeerConnectionObserver::OnSignalingChange(webrtc::PeerConnectionInterface::SignalingState state)
{
    LOG(info) << __PRETTY_FUNCTION__ << " state:" << state << " peerid:" << m_peerid << endl;
    if(state == webrtc::PeerConnectionInterface::kStable)
    {
        rtc::scoped_refptr<webrtc::PeerConnectionInterface> pc = m_peerConnection->getRtcPeerConnection();
        if (pc.get() && m_peerConnection->m_isClient == true)
        {
            std::vector<rtc::scoped_refptr<webrtc::RtpSenderInterface>> senders = pc->GetSenders();
            for (auto stream : senders)
            {
                if (stream->media_type() == cricket::MediaType::MEDIA_TYPE_VIDEO)
                {
                    std::vector<std::string> streamVector = stream->stream_ids();
                    if (streamVector.size() > 0)
                    {
                        std::string streamLabel = streamVector[0];
                        LOG(info) << "Starting Playback for " << streamLabel << endl;
                        m_peerConnection->startPlayback(streamLabel);
                    }
                }
            }
        }
    }
}

// Called any time the PeerConnectionState changes.
void PeerConnectionObserver::OnConnectionChange(webrtc::PeerConnectionInterface::PeerConnectionState new_state)
{
    LOG(info) << " Peer connection state:" << PeerConnectionStateString(new_state)  << " peerid:" << m_peerid << endl;
    if (new_state == webrtc::PeerConnectionInterface::PeerConnectionState::kDisconnected ||
        new_state == webrtc::PeerConnectionInterface::PeerConnectionState::kFailed ||
        new_state == webrtc::PeerConnectionInterface::PeerConnectionState::kClosed)
    {
        m_iceCandidateList.clear();
        m_peerConnection->closePeerConnection();
    }
    if(new_state == webrtc::PeerConnectionInterface::PeerConnectionState::kConnected)
    {
        m_peerConnection->startPlayback(m_peerid);
    }
}

void PeerConnectionObserver::OnIceConnectionChange(webrtc::PeerConnectionInterface::IceConnectionState state)
{
    LOG(info) << " ICE connection state:" << IceConnectionStateString(state)  << " peerid:" << m_peerid << endl;
    if (state == webrtc::PeerConnectionInterface::kIceConnectionConnected)
    {
        m_peerConnection->m_isIceConnected = true;
    }
}
