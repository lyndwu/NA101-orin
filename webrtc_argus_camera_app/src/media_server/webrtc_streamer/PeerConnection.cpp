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

#include "PeerConnection.h"
#include "api/rtc_event_log/rtc_event_log_factory.h"
#include "api/task_queue/default_task_queue_factory.h"
#include "media/engine/webrtc_media_engine.h"
#include "rtc_base/ssl_adapter.h"
#include "modules/audio_device/include/fake_audio_device.h"
#include "rtc_base/ref_counted_object.h"

#include "api/audio_codecs/builtin_audio_encoder_factory.h"
#include "api/audio_codecs/builtin_audio_decoder_factory.h"
#include "api/video_codecs/video_decoder_factory.h"
#include "api/video_codecs/video_decoder_factory_template.h"
#include "api/video_codecs/video_decoder_factory_template_libvpx_vp8_adapter.h"
#include "api/video_codecs/video_decoder_factory_template_open_h264_adapter.h"
#include "api/video_codecs/video_decoder_factory_template_libnv_passthrough_adapter.h"
#include "api/video_codecs/video_encoder_factory.h"
#include "api/video_codecs/video_encoder_factory_template.h"
#include "api/video_codecs/video_encoder_factory_template_libvpx_vp8_adapter.h"
#include "api/video_codecs/video_encoder_factory_template_open_h264_adapter.h"
#include "api/video_codecs/video_encoder_factory_template_libnv_passthrough_adapter.h"

#include "nvgstvideosource.h"

#define START_WEBRTC_TIMEOUT 5s

using namespace nv_webrtc;

// Names used for a IceCandidate JSON object.
const char kCandidateSdpMidName[] = "sdpMid";
const char kCandidateSdpMlineIndexName[] = "sdpMLineIndex";
const char kCandidateSdpName[] = "candidate";

// Names used for a SessionDescription JSON object.
const char kSessionDescriptionTypeName[] = "type";
const char kSessionDescriptionSdpName[] = "sdp";

struct PeerData : public EventLoopData
{
    Json::Value m_queryParams;
    Json::Value m_dataParams;
};

struct PeerOutData : public EventLoopOutData
{
    Json::Value m_response;
    ErrorCode m_error;
};

webrtc::PeerConnectionFactoryDependencies CreatePeerConnectionFactoryDependencies(
    rtc::scoped_refptr<webrtc::AudioDeviceModule> audioDeviceModule,
    rtc::scoped_refptr<webrtc::AudioDecoderFactory> audioDecoderfactory,
    rtc::Thread* webrtcThread)
{
    webrtc::PeerConnectionFactoryDependencies dependencies;
    dependencies.network_thread = webrtcThread;
    dependencies.worker_thread = webrtcThread;
    dependencies.signaling_thread = webrtcThread;
    dependencies.call_factory = webrtc::CreateCallFactory();
    dependencies.task_queue_factory = webrtc::CreateDefaultTaskQueueFactory();
    dependencies.event_log_factory = absl::make_unique<webrtc::RtcEventLogFactory>(dependencies.task_queue_factory.get());

    cricket::MediaEngineDependencies mediaDependencies;
    mediaDependencies.task_queue_factory = dependencies.task_queue_factory.get();
    mediaDependencies.adm = std::move(audioDeviceModule);
    mediaDependencies.audio_encoder_factory = webrtc::CreateBuiltinAudioEncoderFactory();
    mediaDependencies.audio_decoder_factory = webrtc::CreateBuiltinAudioDecoderFactory();
    mediaDependencies.audio_processing = webrtc::AudioProcessingBuilder().Create();

    mediaDependencies.video_encoder_factory = std::make_unique<
            webrtc::VideoEncoderFactoryTemplate<webrtc::LibNvPassthroughVideoEncoderTemplateAdapter>>();

    mediaDependencies.video_decoder_factory = std::make_unique<
            webrtc::VideoDecoderFactoryTemplate<webrtc::LibvpxVp8DecoderTemplateAdapter,
                                                webrtc::OpenH264DecoderTemplateAdapter>>();

    dependencies.media_engine = cricket::CreateMediaEngine(std::move(mediaDependencies));

    return dependencies;
}

static std::map<std::string, std::string> getStreamOptions(Json::Value in)
{
    std::map<std::string, std::string> opts;
    Json::Value optionsJson;
    optionsJson = in.get("options", EMPTY_STRING);

    Json::ValueIterator itr_json = optionsJson.begin();
    while(itr_json != optionsJson.end())
    {
        if (itr_json.name() != "overlay")
        {
            opts[itr_json.name()] = optionsJson.get(itr_json.name(), EMPTY_STRING).asString();
        }
        itr_json++;
    }
    Json::Value overlayJson = optionsJson.get("overlay", EMPTY_STRING);
    if (overlayJson.isObject())
    {
        opts["overlay"] = overlayJson.get("enabled", EMPTY_STRING).asString();
        Json::Value overlay_objects_json = overlayJson.get("objectId", EMPTY_STRING);
        if(!overlay_objects_json.empty())
        {
            string overlay_objects = "";
            for (auto x: overlay_objects_json)
            {
                overlay_objects += x.asString() + ",";
            }
            opts["overlayObjectId"] = overlay_objects;
        }
        opts["bboxColor"] = overlayJson.get("color", EMPTY_STRING).asString();
        opts["bboxThickness"] = overlayJson.get("thickness", EMPTY_STRING).asString();
        opts["bboxDebug"] = overlayJson.get("debug", EMPTY_STRING).asString();
    }
    return opts;
}

void process_pc_message(std::shared_ptr<EventLoopData> data, void* parent)
{
    shared_ptr<PeerData> in_data = std::static_pointer_cast<PeerData>(data);
    shared_ptr<PeerOutData> out_data = std::static_pointer_cast<PeerOutData>(data->m_outResult);
    PeerConnection* peer = static_cast <PeerConnection*>(parent);
    if (in_data == nullptr || peer == nullptr)
    {
        LOG(error) << "Received null in data" << endl;
        return;
    }

    Json::Value in = in_data->m_dataParams;
    Json::Value out;
    ErrorCode error_code = ErrorCode::NoError;
    const string query_string = in_data->m_queryParams.get("query", EMPTY_STRING).asString();
    const string request_method = in_data->m_queryParams.get("method", UNKNOWN_STRING).asString();
    string peerid;

    if(in_data->m_expectResult)
    {
        if(out_data.get() == nullptr)
        {
            LOG(error) << "Received null out data" << endl;
            return;
        }
    }

    if(in_data->m_taskName == "call")
    {
        error_code = peer->call(in_data->m_queryParams, in_data->m_dataParams, out);
    }
    else if(in_data->m_taskName == "removeTracks")
    {
        peer->removeTracks();
    }
    else if(in_data->m_taskName == "getIceCandidate")
    {
        peer->getIceCandidateList(out);
    }
    else if(in_data->m_taskName == "addIceCandidate")
    {
        peerid = in.get("peerid", EMPTY_STRING).asString();
        Json::Value candidate = in.get("candidate", EMPTY_STRING);
        error_code = peer->addIceCandidate(peerid, candidate, out);
    }
    else if(in_data->m_taskName == "getPeerConnectionList")
    {
        error_code = peer->getPeerConnectionList(out);
    }
    else if(in_data->m_taskName == "getStreamList")
    {
        error_code = peer->getStreamList(out);
    }
    else if(in_data->m_taskName == "setAnswer")
    {
        Json::Value jmessage = in.get("sessionDescription", EMPTY_STRING);
        error_code = peer->setAnswer(jmessage, out);
    }
    else if(in_data->m_taskName == "setAudioPlayout")
    {
        bool value = in.get("audioPlayout", false).asBool();
        peer->setAudioPlayout(value);
    }
    else if (in_data->m_taskName == "createOffer")
    {
        error_code = peer->createOffer(out);
    }
    else
    {
        LOG(warning) << "Invalid message received " << endl;
    }
    if(in_data->m_expectResult)
    {
        out_data->m_response = out;
        out_data->m_error = error_code;
    }
}

PeerConnectionBase::PeerConnectionBase()
{
    m_thread = std::thread([this]() {
        rtc::ThreadManager::Instance()->WrapCurrentThread();
        m_webrtcThread = rtc::ThreadManager::Instance()->CurrentThread();
        if (m_webrtcThread)
        {
            {
                std::unique_lock<std::mutex> lock(m_sync.m_Lock);
                m_sync.m_cond.notify_all();
            }
            LOG(info) << "Starting Webrtc event loop" << endl;
            m_webrtcThread->Run();
        }
        else
        {
            throw std::invalid_argument( "Failed to create webrtc" );
        }
        LOG(info) << "Exit webrtc thread" << endl;
        rtc::ThreadManager::Instance()->UnwrapCurrentThread();
    });

    {
        std::unique_lock<std::mutex> lock(m_sync.m_Lock);
        auto until = std::chrono::system_clock::now() + START_WEBRTC_TIMEOUT;
        LOG(info) << "Waiting for webrtc to start............: " <<  endl;
        if (m_sync.m_cond.wait_until(lock, until) ==  std::cv_status::timeout)
        {
            LOG(error) << "Cannot Initialize WebRTC server, timeout" << std::endl;
            throw std::invalid_argument( "Failed to create webrtc, timeout" );
        }
    }
}

PeerConnectionBase::~PeerConnectionBase()
{
    LOG(info) << __METHOD_NAME__ << endl;
    m_webrtcThread->Quit();
    if (m_thread.joinable())
    {
        m_thread.join();
    }
}

PeerConnection::PeerConnection(PeerConnectionManager* peerConnectionManager,
                                const std::string& peerid,
                                const webrtc::PeerConnectionInterface::RTCConfiguration & config)
            : m_peerConnectionManager(peerConnectionManager)
            , m_peerid(peerid)
            , m_iceCandidateList(Json::arrayValue)
            , m_deleting(false)
            , m_publishFilter(std::string(".*"))
            , m_audioDecoderfactory(webrtc::CreateBuiltinAudioDecoderFactory())
            , m_audioDeviceModule(new webrtc::FakeAudioDeviceModule())
            , m_eventLoop("peerconnection_event_loop", process_pc_message)
            , m_prevTimestamp(0)
            , m_prevBytesReceived(0)
{
    m_peer_connection_factory = webrtc::CreateModularPeerConnectionFactory(
        CreatePeerConnectionFactoryDependencies(m_audioDeviceModule, m_audioDecoderfactory, m_webrtcThread)
    );
    m_observer.reset(new PeerConnectionObserver(this, peerid));
    webrtc::PeerConnectionDependencies dependencies(m_observer.get());
    LOG(verbose) << __FUNCTION__ << "CreatePeerConnection peerid:" << peerid;
    auto result = m_peer_connection_factory->CreatePeerConnectionOrError(config, std::move(dependencies));
    if (!result.ok())
    {
        LOG(error) << "Error from webrtc" << result.error().message() << endl;
        throw std::invalid_argument("Failed to create peer connection due to webrtc internal error");
        m_pc = nullptr;
    }
    else
    {
        m_pc = result.MoveValue();
    }
    m_statsCallback = rtc::make_ref_counted<PeerConnectionStatsCollectorCallback>();
    m_eventLoop.setParent(this);
}

PeerConnection::~PeerConnection()
{
    LOG(verbose) << __PRETTY_FUNCTION__;
    if (m_pc.get())
    {
        // warning: pc->close call OnIceConnectionChange
        m_deleting = true;
        m_pc->Close();
    }
}

void PeerConnection::closePeerConnection()
{
    m_iceCandidateList.clear();
    if (!m_deleting)
    {
        std::thread([this]()
        {
            Json::Value value;
            LOG(info) << "OnIceConnectionChange: hangUp: " << m_peerid << endl;
#ifdef ASYNC_API
            Json::Value in;
            in["peerid"] = m_peerid;
            m_peerConnectionManager->postToEventLoop("hangUp", m_peerid, in, in, value);
#else
            m_peerConnectionManager->hangUp(m_peerid, value);
#endif
        }).detach();
    }
}

void PeerConnection::getStats(Json::Value& content)
{
    Json::Value stats;
    m_statsCallback->clearReport();
    m_pc->GetStats(m_statsCallback.get());
    int count=10;
    while ( (m_statsCallback->getReport().empty()) && (--count > 0) ) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1000));
    }
    stats = Json::Value(m_statsCallback->getReport());
    stats["timestamp"] = std::to_string(getCurrentUnixTimestamp());
    content["stats"] = stats;
}

void PeerConnection::isIceCandidateAdded()
{
    if(!m_isIceConnected)
    {
        if (!m_deleting)
        {
            std::thread([this]()
            {
                Json::Value value;
                LOG(info) << "Ice candidate not received: hangUp: " << m_peerid << endl;
#ifdef ASYNC_API
                Json::Value in;
                in["peerid"] = m_peerid;
                m_peerConnectionManager->postToEventLoop("hangUp", m_peerid, in, in, value);
#else
                m_peerConnectionManager->hangUp(m_peerid, value);
#endif
            }).detach();
        }
    }
    else
    {
        LOG(info) << "Ice candidate added" << endl;
    }
}

ErrorCode
PeerConnection::postToEventLoop(const string& task_name, const string& peerid,
                                Json::Value in, Json::Value req_info,
                                Json::Value& response, bool is_sync, uint32_t timeout)
{
    std::shared_ptr<PeerData> in_data(new PeerData);
    in_data->m_taskName = task_name;
    in_data->m_msgId = peerid;
    in_data->m_queryParams = req_info;
    in_data->m_dataParams = in;
    ErrorCode error_code = ErrorCode::NoError;
    std::shared_ptr<PeerOutData> out_data;
    if(is_sync)
    {
        out_data.reset(new PeerOutData);
        if (timeout)
        {
            out_data->m_timeout = timeout;
        }
        in_data->m_outResult = out_data;
        in_data->m_expectResult = is_sync;
    }
    bool ret = m_eventLoop.postMsg(in_data);
    if(is_sync && ret)
    {
        if (out_data.get())
        {
            response = out_data->m_response;
            error_code = out_data->m_error;
        }
    }
    else
    {
        if (ret)
        {
            response = true;
            error_code = ErrorCode::NoError;
        }
        else
        {
            response = false;
            error_code = ErrorCode::InternalError;
        }
    }
    return error_code;
}

ErrorCode PeerConnection::addIceCandidate(const std::string &peerid,
                                            const Json::Value &jmessage,
                                            Json::Value& value)
{
    bool result = false;
    std::string sdp_mid;
    int sdp_mlineindex = 0;
    std::string sdp;
    if (!rtc::GetStringFromJsonObject(jmessage, kCandidateSdpMidName, &sdp_mid) ||
        !rtc::GetIntFromJsonObject(jmessage, kCandidateSdpMlineIndexName, &sdp_mlineindex) ||
        !rtc::GetStringFromJsonObject(jmessage, kCandidateSdpName, &sdp))
    {
        LOG(warning) << "Can't parse received message:" << jmessage << endl;
    }
    else
    {
        std::unique_ptr<webrtc::IceCandidateInterface> candidate(webrtc::CreateIceCandidate(sdp_mid, sdp_mlineindex, sdp, NULL));
        if (!candidate.get())
        {
            LOG(warning) << "Can't parse received candidate message." << endl;
        }
        else
        {
            rtc::scoped_refptr<webrtc::PeerConnectionInterface> rtcPeerConnection = this->getRtcPeerConnection();
            if (rtcPeerConnection)
            {
                if (!rtcPeerConnection->AddIceCandidate(candidate.get()))
                {
                    LOG(warning) << "Failed to apply the received candidate"<< endl;
                }
                else
                {
                    result = true;
                }
            }
            else
            {
                LOG(error) << "No peer connection found for peerId: " << peerid << endl;
            }
        }
    }
    if (result)
    {
        value = result;
        return ErrorCode::NoError;
    }
    SET_ERROR2(ErrorCode::InternalError, value, "Failed to add Ice Candidate")
    return ErrorCode::InternalError;
}

ErrorCode PeerConnection::setAnswer(const Json::Value &jmessage, Json::Value& answer)
{
    LOG(verbose) << jmessage;

    std::string type;
    std::string sdp;
    if (!rtc::GetStringFromJsonObject(jmessage, kSessionDescriptionTypeName, &type) || !rtc::GetStringFromJsonObject(jmessage, kSessionDescriptionSdpName, &sdp))
    {
        LOG(warning) << "Can't parse received message.";
        SET_ERROR2(ErrorCode::InvalidParameterError, answer, "Can't parse received message.")
        return ErrorCode::InvalidParameterError;
    }
    else
    {
        webrtc::SessionDescriptionInterface *session_description(webrtc::CreateSessionDescription(type, sdp, NULL));
        if (!session_description)
        {
            LOG(warning) << "Can't parse received session description message.";
            SET_ERROR2(ErrorCode::InternalError, answer, "Can't parse received session description message.")
            return ErrorCode::InternalError;
        }
        else
        {
            if (m_pc)
            {
                std::promise<const webrtc::SessionDescriptionInterface *> remotepromise;
                std::string sdp;
                rtc::scoped_refptr<SetSessionDescriptionObserver> remoteSessionObserver(SetSessionDescriptionObserver::Create(m_pc.get(), remotepromise,sdp));
                m_pc->SetRemoteDescription(remoteSessionObserver.get(), session_description);
                // waiting for remote description
                std::future<const webrtc::SessionDescriptionInterface *> remotefuture = remotepromise.get_future();
                if (remotefuture.wait_for(std::chrono::milliseconds(5000)) == std::future_status::ready)
                {
                    LOG(verbose) << "remote_description is ready";
                    const webrtc::SessionDescriptionInterface *desc = remotefuture.get();
                    if (desc)
                    {
                        std::string sdp;
                        desc->ToString(&sdp);

                        answer[kSessionDescriptionTypeName] = desc->type();
                        answer[kSessionDescriptionSdpName] = sdp;
                    }
                    else
                    {
                        SET_ERROR2(ErrorCode::InternalError, answer, "Can't get remote description")
                        return ErrorCode::InternalError;
                    }
                }
                else
                {
                    LOG(warning) << "Can't get remote description.";
                    SET_ERROR2(ErrorCode::InternalError, answer, "Can't get remote description")
                    return ErrorCode::InternalError;
                }
            }
        }
    }
    return ErrorCode::NoError;
}

ErrorCode
PeerConnection::call(const Json::Value& req_info, const Json::Value &in, Json::Value &answer)
{
    std::string peerid;
    std::string audiourl;
    std::string options;
    std::string sensorId;
    std::string startTime;
    std::string endTime;
    std::string remote_addr;
    std::string username;
    bool is_client = false;
    bool is_dataChannel = false;
    Json::Value optionsJson;
    unordered_map<string, string> urlParameters;

    peerid = in.get("peerid", EMPTY_STRING).asString();
    sensorId = in.get("sensorId", EMPTY_STRING).asString();
    startTime = in.get("startTime", EMPTY_STRING).asString();
    endTime = in.get("endTime", EMPTY_STRING).asString();
    audiourl = in.get("audiourl", EMPTY_STRING).asString();
    is_client = in.get("is_client", false).asBool();
    is_dataChannel = in.get("is_dataChannel", false).asBool();
    remote_addr = req_info.get("remote_addr", EMPTY_STRING).asString();
    std::map<std::string, std::string> opts = getStreamOptions(in);
    username = req_info.get("username", EMPTY_STRING).asString();

    urlParameters["peerid"] = peerid;
    urlParameters["sensorId"] = sensorId;
    urlParameters["startTime"] = startTime;
    urlParameters["endTime"] = endTime;
    urlParameters["audiourl"] = audiourl;
    urlParameters["remote_addr"] = remote_addr;

    LOG(info) << __FUNCTION__ << " peerid:" << peerid  << ", sensorId:" << sensorId
                << ", startTime:" << startTime << ", endTIme:" << endTime
                << ", remote_addr:" << remote_addr << endl;

    LOG(info) << "is data channel connection: " << is_dataChannel << endl;
    LOG(info) << "is client: " << is_client << endl;
    for (const auto& x : opts)
    {
        LOG(info) << x.first << ": " << x.second << endl;
    }

    std::string type;
    std::string sdp;
    Json::Value jmessage = in.get("sessionDescription", EMPTY_STRING);
    if (!rtc::GetStringFromJsonObject(jmessage, kSessionDescriptionTypeName, &type) || !rtc::GetStringFromJsonObject(jmessage, kSessionDescriptionSdpName, &sdp))
    {
        LOG(warning) << "Can't parse received message.";
        SET_ERROR2(ErrorCode::InvalidParameterError, answer, "Can't parse received message")
        return ErrorCode::InvalidParameterError;
    }
    else
    {
        // set remote offer
        webrtc::SessionDescriptionInterface *session_description(webrtc::CreateSessionDescription(type, sdp, NULL));
        if (!session_description)
        {
            LOG(warning) << "Can't parse received session description message.";
        }
        else
        {
            std::promise<const webrtc::SessionDescriptionInterface *> remotepromise;
            std::string sdp;
            rtc::scoped_refptr<SetSessionDescriptionObserver> remoteSessionObserver(SetSessionDescriptionObserver::Create(m_pc.get(), remotepromise,sdp));
            m_pc->SetRemoteDescription(remoteSessionObserver.get(), session_description);
            // waiting for remote description
            std::future<const webrtc::SessionDescriptionInterface *> remotefuture = remotepromise.get_future();
            if (remotefuture.wait_for(std::chrono::milliseconds(5000)) == std::future_status::ready)
            {
                LOG(verbose) << "remote_description is ready";
            }
            else
            {
                LOG(warning) << "remote_description is NULL";
            }
        }

        if (!is_client && !is_dataChannel)
        {
            LOG(warning) << "Calling Addstreams" << endl;
            // add local stream
            ErrorCode ret = AddStreams(urlParameters, opts, answer);
            if (ret != ErrorCode::NoError)
            {
                LOG(error) << "Can't add stream" << endl;
                return ret;
            }
        }
        else
        {
            ClientInfo client;
            string deviceid = peerid;
            client.m_ipAddress = urlParameters["remote_addr"];
            client.m_deviceId = deviceid;
            client.m_streamId = deviceid;
            m_peerConnectionManager->m_clientMap[peerid] = client;
        }

        // create answer
        webrtc::PeerConnectionInterface::RTCOfferAnswerOptions rtcoptions;
        rtcoptions.offer_to_receive_video = 1;
        rtcoptions.offer_to_receive_audio = 1;
        std::promise<const webrtc::SessionDescriptionInterface *> localpromise;
        std::string sdp;
        m_pc->CreateAnswer(CreateSessionDescriptionObserver::Create(m_pc.get(), localpromise, sdp), rtcoptions);

        // waiting for answer
        std::future<const webrtc::SessionDescriptionInterface *> localfuture = localpromise.get_future();
        if (localfuture.wait_for(std::chrono::milliseconds(5000)) == std::future_status::ready)
        {
            // answer with the created answer
            webrtc::SessionDescriptionInterface *descInterface = const_cast<webrtc::SessionDescriptionInterface *>(localfuture.get());
            if (descInterface)
            {
                answer[kSessionDescriptionTypeName] = descInterface->type();
                answer[kSessionDescriptionSdpName] = sdp;
            }
            else
            {
                LOG(error) << "Failed to create answer";
                SET_ERROR2(ErrorCode::InternalError, answer, "Failed to create answer")
                return ErrorCode::InternalError;
            }
        }
        else
        {
            LOG(error) << "Failed to create answer";
            SET_ERROR2(ErrorCode::InternalError, answer, "Failed to create answer")
            return ErrorCode::InternalError;
        }
    }
    return ErrorCode::NoError;
}

ErrorCode PeerConnection::getPeerConnectionList(Json::Value& content)
{
    // get local SDP
    rtc::scoped_refptr<webrtc::PeerConnectionInterface> rtcPeerConnection = getRtcPeerConnection();
    if ((rtcPeerConnection) && (rtcPeerConnection->local_description()))
    {
        content["pc_state"] = (int)(rtcPeerConnection->peer_connection_state());
        content["signaling_state"] = (int)(rtcPeerConnection->signaling_state());
        content["ice_state"] = (int)(rtcPeerConnection->ice_connection_state());

        std::string sdp;
        rtcPeerConnection->local_description()->ToString(&sdp);
        content["sdp"] = sdp;

        Json::Value streams;
        std::vector<rtc::scoped_refptr<webrtc::RtpSenderInterface>> senders = rtcPeerConnection->GetSenders();
        for (auto localStream : senders)
        {
            if (localStream != NULL)
            {
                rtc::scoped_refptr<webrtc::MediaStreamTrackInterface> mediaTrack = localStream->track();
                if (mediaTrack) {
                    Json::Value track;
                    track["kind"] = mediaTrack->kind();
                    if (track["kind"] == "video") {
                        webrtc::VideoTrackInterface* videoTrack = (webrtc::VideoTrackInterface*)mediaTrack.get();
                        webrtc::VideoTrackSourceInterface::Stats stats;
                        if (videoTrack->GetSource())
                        {
                            track["state"] = videoTrack->GetSource()->state();
                            if (videoTrack->GetSource()->GetStats(&stats))
                            {
                                track["width"] = stats.input_width;
                                track["height"] = stats.input_height;
                            }
                        }
                    } else if (track["kind"] == "audio") {
                        webrtc::AudioTrackInterface* audioTrack = (webrtc::AudioTrackInterface*)mediaTrack.get();
                        if (audioTrack->GetSource())
                        {
                            track["state"] = audioTrack->GetSource()->state();
                        }
                        int level = 0;
                        if (audioTrack->GetSignalLevel(&level)) {
                            track["level"] = level;
                        }
                    }

                    Json::Value tracks;
                    tracks[mediaTrack->id()] = track;
                    std::string streamLabel = localStream->stream_ids()[0];
                    streams[streamLabel] = tracks;
                }
            }
        }
        content["streams"] = streams;
    }

    return ErrorCode::NoError;
}

ErrorCode PeerConnection::getStreamList(Json::Value& value)
{
    for (auto it : m_stream_map)
    {
        value.append(it.first);
    }
    return ErrorCode::NoError;
}

void PeerConnection::startPlayback(const std::string &peerId)
{
    if (peerId.empty())
    {
        LOG(error) << "Empty peer ID received" << endl;
        return;
    }
    LOG(verbose) << "PEER ID: " << peerId << endl;
    std::map<std::string, AudioVideoPair>::iterator audio_video_pair_it;
    audio_video_pair_it = m_stream_map.find(peerId);
    if (audio_video_pair_it == m_stream_map.end())
    {
        LOG(error) << "Video source not found" << endl;
        return;
    }

    AudioVideoPair pair = audio_video_pair_it->second;
    LOG(verbose) << "Video Source Found " << pair.first.get() << endl;

    rtc::scoped_refptr<webrtc::VideoTrackSourceInterface> videoSource(pair.first);
    rtc::VideoSourceInterface<webrtc::VideoFrame>* videoSourceInterface = static_cast<rtc::VideoSourceInterface<webrtc::VideoFrame>*>(videoSource.get());
    {
        NvGstVideoSource* gst_video = dynamic_cast<NvGstVideoSource*>(videoSourceInterface);
        if (gst_video != nullptr)
        {
            LOG(info) << "Starting playback for app" << endl;
            gst_video->startStream();
        }
    }
}

void PeerConnection::removeTracks()
{
    LOG(info) << "Deleting stream map" << endl;
    if (m_pc.get())
    {
        std::vector<rtc::scoped_refptr<webrtc::RtpSenderInterface>> senders = m_pc->GetSenders();
        for (auto stream : senders)
        {
            std::vector<std::string> streamVector = stream->stream_ids();
            if (streamVector.size() > 0)
            {
                std::string streamLabel = streamVector[0];
                // bool stillUsed = this->streamStillUsed(streamLabel);
                // if (!stillUsed)
                {
                    LOG(info) << "hangUp stream is no more used " << streamLabel << endl;
                    // std::lock_guard<std::mutex> mlock(m_streamMapMutex);
                    std::map<std::string, AudioVideoPair>::iterator it = m_stream_map.find(streamLabel);
                    if (it != m_stream_map.end())
                    {
                        m_stream_map.erase(it);
                        LOG(info) << "hangUp stream closed " << streamLabel << endl;
                    }
                }
                m_pc->RemoveTrackOrError(stream);
            }
        }
    }
}

/*
** -------------------------------------------------------------------------
**  Add a stream to a PeerConnection
** -------------------------------------------------------------------------
*/
ErrorCode
PeerConnection::AddStreams(unordered_map<string, string> urlParameters,
                            std::map<std::string, std::string>& opts,
                            Json::Value& response)
{
    ErrorCode ret = ErrorCode::NoError;
    std::string peerid = urlParameters["peerid"];
    std::string audiourl = urlParameters["audiourl"];
    std::string sensorId = urlParameters["sensorId"];
    std::string startTime = urlParameters["startTime"];
    std::string endTime = urlParameters["endTime"];
    //to be used in sanitizeLabel
    std::string videourl;
    // set bandwidth
    if (opts.find("bitrate") != opts.end())
    {
        int bitrate = stringToInt(opts.at("bitrate"), 0);

        webrtc::BitrateSettings bitrateParam;
        bitrateParam.min_bitrate_bps = absl::optional<int>(bitrate / 2);
        bitrateParam.start_bitrate_bps = absl::optional<int>(bitrate);
        bitrateParam.max_bitrate_bps = absl::optional<int>(bitrate * 2);
        m_pc->SetBitrate(bitrateParam);

        LOG(info) << "set bitrate:" << bitrate;

    }

    if (CreateAndAddTrack(videourl, opts, peerid, response) == -1)
    {
        return ErrorCode::InternalError;
    }
    return ret;
}

ErrorCode PeerConnection::createOffer(Json::Value &offer)
{
    LOG(info) << __METHOD_NAME__ << endl;
    webrtc::PeerConnectionInterface::RTCOfferAnswerOptions rtcoptions;
    rtcoptions.offer_to_receive_video = 1;
    rtcoptions.offer_to_receive_audio = 1;
    std::promise<const webrtc::SessionDescriptionInterface *> localpromise;
    std::string sdp;

    m_pc->CreateOffer(CreateSessionDescriptionObserver::Create(m_pc.get(), localpromise, sdp), rtcoptions);

    std::future<const webrtc::SessionDescriptionInterface *> localfuture = localpromise.get_future();
    if (localfuture.wait_for(std::chrono::milliseconds(5000)) == std::future_status::ready)
    {
        // answer with the created offer
        const webrtc::SessionDescriptionInterface *desc = localfuture.get();
        if (desc)
        {
            offer[kSessionDescriptionTypeName] = desc->type();
            offer[kSessionDescriptionSdpName] = sdp;
        }
        else
        {
            LOG(error) << "Failed to create offer";
            return ErrorCode::InternalError;
        }
    }
    else
    {
        LOG(error) << "Failed to create offer";
        return ErrorCode::InternalError;
    }
    return ErrorCode::NoError;
}

int
PeerConnection::CreateAndAddTrack(string video, std::map<string, string>& opts
                                , string peerid, Json::Value& response)
{
    rtc::scoped_refptr<webrtc::VideoTrackSourceInterface> videoSource = nullptr;
    string streamLabel = peerid;
    try
    {
        videoSource = NvGstVideoSource::Create();
        //videoSource = this->CreateVideoSource(video, opts);
        if (!videoSource)
        {
            throw std::invalid_argument("Failed to create Video Source");
        }
    }
    catch(const std::invalid_argument& e)
    {
        string err_msg = e.what();
        LOG(error) << err_msg << endl;
        SET_ERROR2(ErrorCode::InternalError, response, err_msg.c_str())
        return -1;
    }

    LOG(info) << "Adding Stream to map: streamLabel" << streamLabel << endl;
    m_stream_map[streamLabel] = std::make_pair(videoSource, nullptr);

    std::map<std::string, AudioVideoPair>::iterator it = m_stream_map.find(streamLabel);
    if (it != m_stream_map.end())
    {
        AudioVideoPair pair = it->second;
        rtc::scoped_refptr<webrtc::VideoTrackSourceInterface> videoSource(pair.first);
        if (!videoSource)
        {
            LOG(error) << "Cannot create capturer video:" << video << endl;
        }
        else
        {
            rtc::scoped_refptr<webrtc::VideoTrackInterface> video_track;
            video_track = m_peer_connection_factory->CreateVideoTrack(videoSource, streamLabel + "_video");
            if ((video_track) && (!m_pc->AddTrack(video_track, {streamLabel}).ok()))
            {
                LOG(error) << "Adding video track to stream failed" << endl;
                goto cleanup;
            }
            else
            {
                LOG(verbose) << "video track added to PeerConnection" << endl;
            }
        }
    }
    else
    {
        LOG(error) << "Cannot find stream" << endl;
        goto cleanup;
    }
    return 0;
cleanup:
    string err_msg = "Adding MediaStream failed";
    LOG(error) << err_msg << endl;
    SET_ERROR2(ErrorCode::InternalError, response, err_msg.c_str())
    return -1;
}

void PeerConnection::setAudioPlayout(bool value)
{
    if (m_pc)
    {
        m_pc->SetAudioPlayout(value);
    }
}
