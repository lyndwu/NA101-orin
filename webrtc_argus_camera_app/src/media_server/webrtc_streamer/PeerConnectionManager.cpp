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

#include <iostream>
#include <fstream>
#include <utility>
#include <functional>
#include <math.h>
#include <openssl/hmac.h>

#include "rtc_base/ssl_adapter.h"
#include "rtc_base/thread.h"
#include "api/rtc_event_log/rtc_event_log_factory.h"
#include "api/task_queue/default_task_queue_factory.h"
#include "pc/session_description.h"
#include "p2p/base/transport_info.h"
#include "p2p/client/basic_port_allocator.h"
#include "rtc_base/socket_address.h"
#include "media/engine/webrtc_media_engine.h"
#include "modules/audio_device/include/fake_audio_device.h"

#include "PeerConnectionManager.h"

#include "utils.h"
#include "logger.h"
#include "stats.h"
#include "error_code.h"
#include "PeerConnection.h"

#define DEFAULT_STUN_URL "stun.l.google.com:19302"
#define DEFAULT_TURN_URL "rosievmsdev@gmail.com:nvidia123@numb.viagenie.ca:3478"

#define TRY_CATCH_STOF(lval, rval, _str) try { lval[_str] = Json::Value(std::stof(rval)); } catch(const std::exception& e) {std::cerr << e.what() << '\n';}
#define TRY_CATCH_STOI(lval, rval, _str) try { lval[_str] = Json::Value(std::stoi(rval)); } catch(const std::exception& e) {std::cerr << e.what() << '\n';}

using namespace std;

#define START_STREAMING_TIMEOUT 60s
#define CAM_DEFAULT_PREFIX "CAMERA_"

#define CHECK_PEER_ERROR(obs , response)                                            \
    if (!obs.get())                                                                 \
    {                                                                               \
        string msg = "Peer not found";                                              \
        LOG(error) << msg << endl;                                                  \
        SET_ERROR2(ErrorCode::InvalidParameterError, response, msg.c_str())  \
        return ErrorCode::InvalidParameterError;                                 \
    }

// Names used for a IceCandidate JSON object.
const char kCandidateSdpMidName[] = "sdpMid";
const char kCandidateSdpMlineIndexName[] = "sdpMLineIndex";
const char kCandidateSdpName[] = "candidate";

// Names used for a SessionDescription JSON object.
const char kSessionDescriptionTypeName[] = "type";
const char kSessionDescriptionSdpName[] = "sdp";

// character to remove from url to make webrtc label
bool ignoreInLabel(char c)
{
    return c == ' ' || c == ':' || c == '.' || c == '/' || c == '&';
}

/* ---------------------------------------------------------------------------
**  helpers that should be moved somewhere else
** -------------------------------------------------------------------------*/

#ifdef WIN32
std::string getServerIpFromClientIp(int clientip)
{
    return "127.0.0.1";
}
#else
#include <net/if.h>
#include <ifaddrs.h>
std::string getServerIpFromClientIp(int clientip)
{
    std::string serverAddress;
    char host[NI_MAXHOST];
    struct ifaddrs *ifaddr = NULL;
    if (getifaddrs(&ifaddr) == 0)
    {
        for (struct ifaddrs *ifa = ifaddr; ifa != NULL; ifa = ifa->ifa_next)
        {
            if ((ifa->ifa_netmask != NULL) && (ifa->ifa_netmask->sa_family == AF_INET) && (ifa->ifa_addr != NULL) && (ifa->ifa_addr->sa_family == AF_INET))
            {
                struct sockaddr_in *addr = (struct sockaddr_in *)ifa->ifa_addr;
                struct sockaddr_in *mask = (struct sockaddr_in *)ifa->ifa_netmask;
                if ((addr->sin_addr.s_addr & mask->sin_addr.s_addr) == (clientip & mask->sin_addr.s_addr))
                {
                    if (getnameinfo(ifa->ifa_addr, sizeof(struct sockaddr_in), host, sizeof(host), NULL, 0, NI_NUMERICHOST) == 0)
                    {
                        serverAddress = host;
                        break;
                    }
                }
            }
        }
    }
    freeifaddrs(ifaddr);
    return serverAddress;
}
#endif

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

struct IceServer
{
    std::string url;
    std::string user;
    std::string pass;
};

IceServer getIceServerFromUrl(const std::string &url, const std::string &clientIp = "")
{
    IceServer srv;
    srv.url = url;

    std::size_t pos = url.find_first_of(':');
    if (pos != std::string::npos)
    {
        std::string protocol = url.substr(0, pos);
        std::string uri = url.substr(pos + 1);
        std::string credentials;

        std::size_t pos = uri.rfind('@');
        if (pos != std::string::npos)
        {
            credentials = uri.substr(0, pos);
            uri = uri.substr(pos + 1);
        }

        if ((uri.find("0.0.0.0:") == 0) && (clientIp.empty() == false))
        {
            // answer with ip that is on same network as client
            std::string clienturl = getServerIpFromClientIp(inet_addr(clientIp.c_str()));
            clienturl += uri.substr(uri.find_first_of(':'));
            uri = clienturl;
        }
        srv.url = protocol + ":" + uri;

        if (!credentials.empty())
        {
            pos = credentials.find_last_of(':');
            if (pos == std::string::npos)
            {
                srv.user = credentials;
            }
            else
            {
                srv.user = credentials.substr(0, pos);
                srv.pass = credentials.substr(pos + 1);
            }
        }
    }

    return srv;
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


/* ---------------------------------------------------------------------------
**  Constructor
** -------------------------------------------------------------------------*/
PeerConnectionManager::PeerConnectionManager(const webrtc::AudioDeviceModule::AudioLayer audioLayer, const std::string &publishFilter)
    : m_taskQueueFactory(webrtc::CreateDefaultTaskQueueFactory()),
#ifdef HAVE_SOUND
      m_audioDeviceModule(webrtc::AudioDeviceModule::Create(audioLayer, m_taskQueueFactory.get())),
#else
      m_audioDeviceModule(new webrtc::FakeAudioDeviceModule()),
#endif
      m_publishFilter(publishFilter)
{
    InitializePeerConnection();

    m_func["/api/getIceServers"] = [this](const Json::Value& req_info, const Json::Value &in, Json::Value &response, struct mg_connection *conn) -> ErrorCode
    {
        std::string peerid, remoteAddr;
        const string query_string = req_info.get("query", EMPTY_STRING).asString();
        if (query_string.empty() == false)
        {
            CivetServer::getParam(query_string, "peerid", peerid);
        }
        remoteAddr = req_info.get("remote_addr", EMPTY_STRING).asString();
        return this->getIceServers(peerid, remoteAddr, response);
    };

    m_func["/api/stream/start"] = [this](const Json::Value& req_info, const Json::Value &in, Json::Value &response, struct mg_connection *conn) -> ErrorCode
    {
        ErrorCode ret = ErrorCode::NoError;
        ret = startStream(req_info, in, response);
        return ret;
    };

    m_func["/api/stream/stop"] = [this](const Json::Value& req_info, const Json::Value &in, Json::Value &response, struct mg_connection *conn) -> ErrorCode
    {
        ErrorCode ret = ErrorCode::NoError;
        const string protocol = in.get("protocol", EMPTY_STRING).asString();
        const string peerid = in.get("peerid", EMPTY_STRING).asString();
        ret = stopStream(req_info, in, response);
        return ret;
    };

    m_func["/api/stream/pause"] = [this](const Json::Value& req_info, const Json::Value &in, Json::Value &response, struct mg_connection *conn) -> ErrorCode
    {
        std::string peerid = "";
        CHECK_JSON_OBJECT_IF_ERROR_RETURN(in)
        peerid = in.get("peerid", EMPTY_STRING).asString();
        if (peerid.empty() == true)
        {
            LOG(warning) << "peerid is empty";
            SET_ERROR2(ErrorCode::InvalidParameterError, response, "peerid is empty")
            return ErrorCode::InvalidParameterError;
        }
        return this->controlStream("pause", peerid, in, response);
    };

    m_func["/api/stream/resume"] = [this](const Json::Value& req_info, const Json::Value &in, Json::Value &response, struct mg_connection *conn) -> ErrorCode
    {
        std::string peerid = "";
        CHECK_JSON_OBJECT_IF_ERROR_RETURN(in)
        peerid = in.get("peerid", EMPTY_STRING).asString();
        if (peerid.empty() == true)
        {
            LOG(warning) << "peerid is empty";
            SET_ERROR2(ErrorCode::InvalidParameterError, response, "peerid is empty")
            return ErrorCode::InvalidParameterError;
        }
        return this->controlStream("resume", peerid, in, response);
    };


    m_func["/api/getIceCandidate"] = [this](const Json::Value& req_info, const Json::Value &in, Json::Value &response, struct mg_connection *conn) -> ErrorCode
    {
        std::string peerid;
        const string query_string = req_info.get("query", EMPTY_STRING).asString();
        if (query_string.empty() == false)
        {
            CivetServer::getParam(query_string, "peerid", peerid);
        }
        return this->getIceCandidateList(peerid, response);
    };

    m_func["/api/addIceCandidate"] = [this](const Json::Value& req_info, const Json::Value &in, Json::Value &response, struct mg_connection *conn) -> ErrorCode
    {
        std::string peerid;
        Json::Value candidate;
        CHECK_JSON_OBJECT_IF_ERROR_RETURN(in)
        peerid = in.get("peerid", EMPTY_STRING).asString();
        candidate = in.get("candidate", EMPTY_STRING);
        if (peerid.empty() == true)
        {
            LOG(warning) << "peerid is empty";
            SET_ERROR2(ErrorCode::InvalidParameterError, response, "peerid is empty")
            return ErrorCode::InvalidParameterError;
        }
        if (candidate.empty() == true)
        {
            LOG(warning) << "candidate is empty";
            SET_ERROR2(ErrorCode::InvalidParameterError, response, "candidate is empty")
            return ErrorCode::InvalidParameterError;
        }
        return this->addIceCandidate(peerid, in, response);
    };

    m_func["/api/getPeerConnectionList"] = [this](const Json::Value& req_info, const Json::Value &in, Json::Value &response, struct mg_connection *conn) -> ErrorCode
    {
        return this->getPeerConnectionList(response);
    };

    m_func["/api/getStreamList"] = [this](const Json::Value& req_info, const Json::Value &in, Json::Value &response, struct mg_connection *conn) -> ErrorCode
    {
        return this->getStreamList(response);
    };

    m_func["/api/createOffer"] = [this](const Json::Value& req_info, const Json::Value &in, Json::Value &response, struct mg_connection *conn) -> ErrorCode
    {
        std::string peerid;
        std::string audiourl;
        std::string options;
        std::string sensorId;
        std::string startTime;
        std::string endTime;
        unordered_map<string, string> urlParameters;
        std::map<std::string, std::string> opts = getStreamOptions(in);
        const string query_string = req_info.get("query", EMPTY_STRING).asString();
        if (query_string.empty() == false)
        {
            CivetServer::getParam(query_string, "peerid", peerid);
            CivetServer::getParam(query_string, "sensorId", sensorId);
            CivetServer::getParam(query_string, "startTime", startTime);
            CivetServer::getParam(query_string, "endTime", endTime);
            CivetServer::getParam(query_string, "audiourl", audiourl);

            urlParameters["peerid"] = peerid;
            urlParameters["sensorId"] = sensorId;
            urlParameters["startTime"] = startTime;
            urlParameters["endTime"] = endTime;
            urlParameters["audiourl"] = audiourl;
        }
        return this->createOffer(urlParameters, opts, response);
    };

    m_func["/api/setAnswer"] = [this](const Json::Value& req_info, const Json::Value &in, Json::Value &response, struct mg_connection *conn) -> ErrorCode
    {
        std::string peerid;
        const string query_string = req_info.get("query", EMPTY_STRING).asString();
        if (query_string.empty() == false)
        {
            CivetServer::getParam(query_string, "peerid", peerid);
        }
        return this->setAnswer(peerid, in, response);
    };

    m_func["/api/log"] = [](const Json::Value& req_info, const Json::Value &in, Json::Value &response, struct mg_connection *conn) -> ErrorCode
    {
        std::string loglevel;
        const string query_string = req_info.get("query", EMPTY_STRING).asString();
        if (query_string.empty() == false)
        {
            CivetServer::getParam(query_string, "level", loglevel);
            if (!loglevel.empty())
            {
                rtc::LogMessage::LogToDebug((rtc::LoggingSeverity)atoi(loglevel.c_str()));
            }
        }
        response = rtc::LogMessage::GetLogToDebug();
        return ErrorCode::NoError;
    };
}

/* ---------------------------------------------------------------------------
**  Destructor
** -------------------------------------------------------------------------*/
PeerConnectionManager::~PeerConnectionManager()
{
    LOG(info) << __METHOD_NAME__ << endl;
    rtc::CleanupSSL();
}

ErrorCode PeerConnectionManager::startStream(const Json::Value& req_info, const Json::Value &in, Json::Value &response)
{
    return this->call(req_info, in, response);
};

ErrorCode PeerConnectionManager::stopStream(const Json::Value& req_info, const Json::Value &in, Json::Value &response)
{
    CHECK_JSON_OBJECT_IF_ERROR_RETURN(in)
    string peerid = in.get("peerid", EMPTY_STRING).asString();
    if (peerid.empty() == true)
    {
        LOG(warning) << "peerid is empty";
        SET_ERROR2(ErrorCode::InvalidParameterError, response, "peerid is empty")
        return ErrorCode::InvalidParameterError;
    }
    return this->hangUp(peerid, response);
};

/* ---------------------------------------------------------------------------
**  return iceServers as JSON vector
** -------------------------------------------------------------------------*/
ErrorCode PeerConnectionManager::getIceServers(const std::string &peerid, const std::string &clientIp, Json::Value& value)
{
    Json::Value urls;
    std::vector<string> iceServerList = getIceServersInternal(peerid);
    for (auto iceServer : iceServerList)
    {
        Json::Value server;
        IceServer srv = getIceServerFromUrl(iceServer, clientIp);
        LOG(verbose) << "ICE URL:" << srv.url;
        server["urls"] = srv.url;
        if (srv.user.length() > 0)
            server["username"] = srv.user;
        if (srv.pass.length() > 0)
            server["credential"] = srv.pass;
        urls.append(server);
    }
    value["iceServers"] = urls;
    {
        std::lock_guard<std::mutex> lock(m_turnserverPeerLock);
        m_turnserverPeerMap[peerid] = iceServerList;
    }
    return ErrorCode::NoError;
}

/* ---------------------------------------------------------------------------
**  get PeerConnection associated with peerid
** -------------------------------------------------------------------------*/
rtc::scoped_refptr<webrtc::PeerConnectionInterface> PeerConnectionManager::getRtcPeerConnection(const std::string &peerid)
{
    rtc::scoped_refptr<webrtc::PeerConnectionInterface> rtcPeerConnection;
    shared_ptr<PeerConnection> peerConnection = getPeerConnection(peerid);
    if (peerConnection.get())
    {
        rtcPeerConnection = peerConnection->getRtcPeerConnection();
    }
    return rtcPeerConnection;
}
/* ---------------------------------------------------------------------------
**  add ICE candidate to a PeerConnection
** -------------------------------------------------------------------------*/
ErrorCode PeerConnectionManager::addIceCandidate(const std::string &peerid, const Json::Value &in, Json::Value& value)
{
    shared_ptr<PeerConnection> peerConnection = getPeerConnection(peerid);
    CHECK_PEER_ERROR(peerConnection, value)
    Json::Value req_info;
    return peerConnection->postToEventLoop("addIceCandidate", peerid, in, req_info, value);
}

/* ---------------------------------------------------------------------------
** create an offer for a call
** -------------------------------------------------------------------------*/
ErrorCode PeerConnectionManager::createOffer(unordered_map<string, string> urlParameters,
                                                    std::map<std::string, std::string>& opts,
                                                    Json::Value& offer)
{
    LOG(verbose) << __FUNCTION__ << " peerid:" << urlParameters["peerid"]  << " sensorId:" << urlParameters["sensorId"]
    << " startTime:" << urlParameters["startTime"] << " endTIme:" << urlParameters["endTime"] << " audiourl:" << urlParameters["audiourl"]
    << endl;
    std::string peerid = urlParameters["peerid"];
    shared_ptr<PeerConnection> peerConnection = this->CreatePeerConnection(peerid);
    if (!peerConnection.get())
    {
        LOG(error) << "Failed to initialize PeerConnection";
    }
    else
    {
        rtc::scoped_refptr<webrtc::PeerConnectionInterface> rtcPeerConnection = peerConnection->getRtcPeerConnection();
        // register peerid
        {
            insertPeerConnection(peerid, peerConnection);
        }

        // ask to create offer
        webrtc::PeerConnectionInterface::RTCOfferAnswerOptions rtcoptions;
        rtcoptions.offer_to_receive_video = 0;
        rtcoptions.offer_to_receive_audio = 0;
        std::promise<const webrtc::SessionDescriptionInterface *> promise;
        std::string sdp;
        rtcPeerConnection->CreateOffer(nv_webrtc::CreateSessionDescriptionObserver::Create(rtcPeerConnection.get(), promise, sdp), rtcoptions);

        // waiting for offer
        std::future<const webrtc::SessionDescriptionInterface *> future = promise.get_future();
        if (future.wait_for(std::chrono::milliseconds(5000)) == std::future_status::ready)
        {
            // answer with the created offer
            const webrtc::SessionDescriptionInterface *desc = future.get();
            if (desc)
            {
                offer[kSessionDescriptionTypeName] = desc->type();
                offer[kSessionDescriptionSdpName] = sdp;
            }
            else
            {
                LOG(error) << "Failed to create offer";
                SET_ERROR2(ErrorCode::InternalError, offer, "Failed to create offer")
                return ErrorCode::InternalError;
            }
        }
        else
        {
            LOG(error) << "Failed to create offer";
            SET_ERROR2(ErrorCode::InternalError, offer, "Failed to create offer")
            return ErrorCode::InternalError;
        }
    }
    return ErrorCode::NoError;
}

/* ---------------------------------------------------------------------------
** set answer to a call initiated by createOffer
** -------------------------------------------------------------------------*/
ErrorCode PeerConnectionManager::setAnswer(const std::string &peerid, const Json::Value &in, Json::Value& answer)
{
    shared_ptr<PeerConnection> peerconnection = getPeerConnection(peerid);
    CHECK_PEER_ERROR(peerconnection, answer);

    Json::Value req_info;
    return peerconnection->postToEventLoop("setAnswer", peerid, in, req_info, answer);
}

/* ---------------------------------------------------------------------------
**  auto-answer to a call
** -------------------------------------------------------------------------*/
ErrorCode PeerConnectionManager::call(const Json::Value& req_info, const Json::Value &in, Json::Value &answer)
{
    std::string peerid;
    std::string username;
    bool is_client = false;
    bool is_dataChannel = false;

    peerid = in.get("peerid", EMPTY_STRING).asString();
    is_client = in.get("is_client", false).asBool();
    is_dataChannel = in.get("is_dataChannel", false).asBool();
    username = req_info.get("username", EMPTY_STRING).asString();

    LOG(info) << __FUNCTION__ << " peerid:" << peerid  << endl;
    LOG(info) << "is data channel connection: " << is_dataChannel << endl;
    LOG(info) << "is client: " << is_client << endl;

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
        shared_ptr<PeerConnection> peerConnection = this->CreatePeerConnection(peerid);
        if (!peerConnection.get())
        {
            LOG(error) << "Failed to initialize PeerConnection";
            SET_ERROR2(ErrorCode::InternalError, answer, "Failed to initialize PeerConnection")
            return ErrorCode::InternalError;
        }
        else if (!peerConnection->getRtcPeerConnection().get())
        {
            LOG(error) << "Failed to initialize PeerConnection";
            peerConnection.reset();
            SET_ERROR2(ErrorCode::InternalError, answer, "Failed to initialize PeerConnection")
            return ErrorCode::InternalError;
        }
        else
        {
            Json::Value temp_in, dummy_response;
            temp_in["audioPlayout"] = false;
            peerConnection->postToEventLoop("setAudioPlayout", peerid, temp_in, req_info, dummy_response);

            // register peerid
            {
                insertPeerConnection(peerid, peerConnection);
            }

            peerConnection->postToEventLoop("call", peerid, in, req_info, answer);
        }
    }
    return ErrorCode::NoError;
}

bool PeerConnectionManager::streamStillUsed(const std::string &streamLabel)
{
    std::lock_guard<std::mutex> peerlock(m_peerMapMutex);
    bool stillUsed = false;
    for (auto it : m_peerConnectionMap)
    {
        rtc::scoped_refptr<webrtc::PeerConnectionInterface> rtcPeerConnection = it.second->getRtcPeerConnection();
        std::vector<rtc::scoped_refptr<webrtc::RtpSenderInterface>> senders = rtcPeerConnection->GetSenders();
        for (auto stream : senders)
        {
            std::vector<std::string> streamVector = stream->stream_ids();
            if (streamVector.size() > 0) {
                if (streamVector[0] == streamLabel)
                {
                    stillUsed = true;
                    break;
                }
            }
        }
    }
    return stillUsed;
}

bool PeerConnectionManager::isPeerIdUnique(const std::string peerid)
{
    std::lock_guard<std::mutex> peerlock(m_peerMapMutex);
    if (m_peerConnectionMap.find(peerid) == m_peerConnectionMap.end())
    {
        return true;
    }
    return false;
}
/* ---------------------------------------------------------------------------
**  hangup a call
** -------------------------------------------------------------------------*/
ErrorCode PeerConnectionManager::hangUp(const std::string peerid, Json::Value &answer)
{
    LOG(info) << __FUNCTION__ << " " << peerid << endl;
    {
        shared_ptr<PeerConnection> peerConnection = getPeerConnection(peerid);
        if (peerConnection.get())
        {
            LOG(verbose) << "Remove PeerConnection peerid:" << peerid << endl;
            Json::Value in, req_info;
            peerConnection->postToEventLoop("removeTracks", peerid, in, req_info, answer);
            erasePeerConnection(peerid);
        }
    }

    {
        std::lock_guard<std::mutex> peerlock(m_peerMapMutex);
        std::map<std::string, PeerConnection *>::iterator it_input = m_peerInputConnections.find(peerid);
        if (it_input != m_peerInputConnections.end())
        {
            LOG(verbose) << "Remove PeerConnection peerid:" << peerid << endl;
            m_peerInputConnections.erase(it_input);
        }
        std::map<std::string, ClientInfo>::iterator it_client = m_clientMap.find(peerid);
        if (it_client != m_clientMap.end())
        {
            m_clientMap.erase(it_client);
        }
    }
    {
        std::lock_guard<std::mutex> lock(m_turnserverPeerLock);
        m_turnserverPeerMap.erase(peerid);
    }
    LOG(info) << "Exiting from hangup " << peerid  << endl;
    answer = true;
    return ErrorCode::NoError;
}

/* ---------------------------------------------------------------------------
**  get list ICE candidate associayed with a PeerConnection
** -------------------------------------------------------------------------*/
ErrorCode PeerConnectionManager::getIceCandidateList(const std::string &peerid, Json::Value& value)
{
    LOG(verbose) << __FUNCTION__;
    shared_ptr<PeerConnection> pc = getPeerConnection(peerid);
    if (pc.get())
    {
        Json::Value in, req_info;
        pc->postToEventLoop("getIceCandidate", peerid, in, req_info, value);
    }
    else
    {
        LOG(error) << "No peerconnection for peer:" << peerid << endl;
        SET_ERROR2(ErrorCode::InternalError, value, "No peerconnection for peer")
        return ErrorCode::InternalError;
    }
    return ErrorCode::NoError;
}

/* ---------------------------------------------------------------------------
**  get PeerConnection list
** -------------------------------------------------------------------------*/
ErrorCode PeerConnectionManager::getPeerConnectionList(Json::Value& value)
{
    std::lock_guard<std::mutex> peerlock(m_peerMapMutex);
    for (auto it : m_peerConnectionMap)
    {
        Json::Value content, in, req_info;
        it.second->postToEventLoop("getPeerConnectionList", "1", in, req_info, content);

        // get Stats
        //      content["stats"] = it.second->getStats();

        Json::Value pc;
        pc[it.first] = content;
        value.append(pc);
    }
    return ErrorCode::NoError;
}


const Json::Value PeerConnectionManager::getTimeStampMap()
{
    Json::Value value;
    Stats& pcStreamStats = Stats::getInstance();
    std::queue<std::pair<uint64_t, uint64_t>> ts_queue = pcStreamStats.getQueue();
    while (!ts_queue.empty())
    {
        Json::Value pc;
        std::pair<uint64_t, uint64_t> q_element = ts_queue.front();
        ts_queue.pop();
        pc[convertEpocToISO8601(q_element.first)] = convertEpocToISO8601(q_element.second);
        int64_t diff = (q_element.second - q_element.first) / 1000;
        pc["Difference"] = Json::Value(diff);
        value.append(pc);
    }
    return value;
}

/* ---------------------------------------------------------------------------
**  get StreamList list
** -------------------------------------------------------------------------*/
ErrorCode PeerConnectionManager::getStreamList(Json::Value& value)
{
    std::lock_guard<std::mutex> peerlock(m_peerMapMutex);
    for (auto it : m_peerConnectionMap)
    {
        Json::Value list, in, req_info;
        it.second->postToEventLoop("getStreamList", "2", in, req_info, list);
        if(list.isArray())
        {
            for(Json::Value::const_iterator itr = list.begin(); itr != list.end(); ++itr)
            {
                value.append(itr->asString());
            }
        }
    }
    return ErrorCode::NoError;
}

ErrorCode PeerConnectionManager::controlStream(const std::string action
                                                , const std::string &peerId
                                                , const Json::Value &data
                                                , Json::Value& value)
{
    std::string seek_value = data.get("seek_value", EMPTY_STRING).asString();
    LOG(verbose) << "ACTION: " << action << endl;
    LOG(verbose) << "SEEK VALUE: " << seek_value << endl;


    if ((action != "pause") && (action != "resume") && (action != "seek_forward")
        && (action != "seek_backward") && (action != "rewind") && (action != "fast_forward"))
    {
        string msg = string("Action: ") + action + string(" is not supported yet");
        LOG(error) << msg << endl;
        SET_ERROR2(ErrorCode::InvalidParameterError, value, msg.c_str())
        return ErrorCode::InvalidParameterError;
    }

    if (peerId.empty())
    {
        SET_ERROR2(ErrorCode::InvalidParameterError, value, "PeerID expected in request")
        return ErrorCode::InvalidParameterError;
    }
    LOG(verbose) << "PEER ID: " << peerId << endl;

    shared_ptr<PeerConnection> peerConnection = getPeerConnection(peerId);
    CHECK_PEER_ERROR(peerConnection, value);

    string api = "";
    if (action == "pause" || action == "resume")
    {
        api = action;
    }
    else
    {
        api = "seek";
    }
    Json::Value req_info;
    return peerConnection->postToEventLoop(api, peerId, data, req_info, value);
}



/* ---------------------------------------------------------------------------
**  check if factory is initialized
** -------------------------------------------------------------------------*/
void PeerConnectionManager::InitializePeerConnection()
{
    int logLevel              = rtc::LS_ERROR;
    rtc::LogMessage::LogToDebug((rtc::LoggingSeverity)logLevel);
    rtc::LogMessage::LogTimestamps();
    rtc::LogMessage::LogThreads();
    LOG(verbose) << "Logger level:" <<  rtc::LogMessage::GetLogToDebug() << std::endl;
    rtc::InitializeSSL();
}

void PeerConnectionManager::DestroyPeerConnections()
{
    std::lock_guard<std::mutex> peerlock(m_peerMapMutex);
    std::map<std::string, shared_ptr<PeerConnection> >::iterator it;
    for (it = m_peerConnectionMap.begin(); it != m_peerConnectionMap.end(); )
    {
        shared_ptr<PeerConnection> peerConnection = it->second;
        string peerid = it->first;
        Json::Value in, req_info, response;
        peerConnection->postToEventLoop("removeTracks", peerid, in, req_info, response);
        it = m_peerConnectionMap.erase(it);
    }
}

std::vector<string> PeerConnectionManager::getIceServersInternal(const std::string &peerId)
{
    std::vector<string> iceServerList;
    std::vector<string> turnServerList;
    vector<string >stunurl_list;
    stunurl_list = {"stun.l.google.com:19302","stun1.l.google.com:19302"};
    /* Get the all stun servers from the config file */
    for (auto stun_uri : stunurl_list)
    {
        iceServerList.push_back(std::string("stun:")+stun_uri);
    }

    vector<string >static_turnurl_list;
    for (auto turn_uri : static_turnurl_list)
    {
        turnServerList.push_back(std::string("turn:") + turn_uri);
    }

    if (turnServerList.size() > 0)
    {
        /* This rotation is implemented for load balancing, since webrtc always selects
        first turnserver. So rotate the list for every peer */
        std::rotate(turnServerList.begin(), turnServerList.begin() + m_turnserverIndex, turnServerList.end());
        iceServerList.insert(iceServerList.end(), turnServerList.begin(), turnServerList.end());
        if (m_turnserverIndex < turnServerList.size() - 1)
        {
            m_turnserverIndex++;
        }
        else
        {
            m_turnserverIndex = 0;
        }
    }
    return iceServerList;
}

std::vector<string> PeerConnectionManager::getIceServersForSpecificPeer(const std::string &peerId)
{
    std::vector<string> iceServerList;

    /* Return iceServerList if it is already populated for this peerId */
    std::lock_guard<std::mutex> lock(m_turnserverPeerLock);
    std::map<std::string, std::vector<string>>::iterator it = m_turnserverPeerMap.find(peerId);
    if (it != m_turnserverPeerMap.end())
    {
        iceServerList = it->second;
    }
    return iceServerList;
}

/* ---------------------------------------------------------------------------
**  create a new PeerConnection
** -------------------------------------------------------------------------*/
shared_ptr<PeerConnection> PeerConnectionManager::CreatePeerConnection(const std::string &peerid)
{
    webrtc::PeerConnectionInterface::RTCConfiguration config;
    std::vector<string> iceServerList = getIceServersForSpecificPeer(peerid);
    if (iceServerList.empty())
    {
        // User provided ICE serverList is empty, use default stun/turn url.
        iceServerList.push_back(std::string("stun:")+DEFAULT_STUN_URL);
        iceServerList.push_back(std::string("turn:")+DEFAULT_TURN_URL);
    }

    for (auto iceServer : iceServerList)
    {
        webrtc::PeerConnectionInterface::IceServer server;
        IceServer srv = getIceServerFromUrl(iceServer);
        server.uri = srv.url;
        server.username = srv.user;
        server.password = srv.pass;
        config.servers.push_back(server);
    }
    config.sdp_semantics = webrtc::SdpSemantics::kUnifiedPlan;

    LOG(info) << "Creating PeerConnection peerid:" << peerid << endl;
    shared_ptr<PeerConnection> pc;
    try
    {
        pc = std::make_shared<PeerConnection>(this, peerid, config);
    }
    catch(const std::invalid_argument& e)
    {
        string err_msg = e.what();
        LOG(error) << err_msg << endl;
        return nullptr;
    }
    LOG(info) << "Created PeerConnection peerid:" << peerid << endl;
    return pc;
}

const std::string PeerConnectionManager::sanitizeLabel(const std::string &label)
{
    std::string out(label);

    // conceal labels that contain rtsp URL to prevent sensitive data leaks.
    if (label.find("rtsp:") != std::string::npos)
    {
        std::hash<std::string> hash_fn;
        size_t hash = hash_fn(out);
        return std::to_string(hash);
    }

    out.erase(std::remove_if(out.begin(), out.end(), ignoreInLabel), out.end());
    return out;
}


shared_ptr<PeerConnection> PeerConnectionManager::getPeerConnection(const std::string &peerid)
{
    std::lock_guard<std::mutex> peerlock(m_peerMapMutex);
    shared_ptr<PeerConnection> peerConnection;
    std::map<std::string, shared_ptr<PeerConnection> >::iterator it = m_peerConnectionMap.find(peerid);
    if (it == m_peerConnectionMap.end())
    {
        string msg = "Peer not found";
        LOG(error) << msg << endl;
    }
    else
    {
        peerConnection = it->second;
    }
    return peerConnection;
}

void PeerConnectionManager::insertPeerConnection(const std::string &peerid, shared_ptr<PeerConnection> peerConnection)
{
    std::lock_guard<std::mutex> peerlock(m_peerMapMutex);
    m_peerConnectionMap.insert(std::pair<std::string, shared_ptr<PeerConnection> >(peerid, peerConnection));
}

void PeerConnectionManager::erasePeerConnection(const std::string &peerid)
{
    std::lock_guard<std::mutex> peerlock(m_peerMapMutex);
    std::map<std::string, shared_ptr<PeerConnection> >::iterator it = m_peerConnectionMap.find(peerid);
    if (it != m_peerConnectionMap.end())
    {
        m_peerConnectionMap.erase(it);
    }
}
