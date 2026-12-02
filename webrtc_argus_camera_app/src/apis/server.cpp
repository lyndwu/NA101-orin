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

#include "server.h"
#include "utils.h"
#include "error_code.h"

#include <gst/gst.h>
#include <csignal>
#include <stdlib.h>

using namespace std;

GMainLoop *g_loop = nullptr;

std::mutex               g_mainLock;
std::condition_variable  g_mainWait;

void signal_handler( int signal_num )
{
   LOG(info) << "The interrupt signal is (" << signal_num << ")" << endl;
   stopServer();
}

void stopServer()
{
    g_mainWait.notify_all();
}

void closeLoop()
{
    if (g_loop)
    {
        g_main_loop_quit (g_loop);
        gst_deinit ();
    }
}

int globalInit()
{
    g_loop = g_main_loop_new (NULL, FALSE);
    gst_init (NULL, NULL);
    return 0;
}

int HttpServer::start()
{
    LOG(verbose) << "Starting HTTP Server" << endl;
    std::string streamName;
    std::string nbthreads;

    string httpAddress;
    char *http_port_env = getenv("HTTP_PORT");
    if (http_port_env == NULL)
    {
        http_port_env = (char *)"30000";
    }
    httpAddress.append(http_port_env);

    // http server
    string webroot       =  "./webroot";
    std::vector<std::string> options;
    options.push_back("document_root");
    options.push_back(webroot.c_str());
    options.push_back("access_control_allow_origin");
    options.push_back("*");
    options.push_back("access_control_allow_methods");
    options.push_back("*");
    options.push_back("access_control_allow_headers");
    options.push_back("*");
    options.push_back("static_file_max_age");
    options.push_back("0");
    options.push_back("enable_directory_listing");
    options.push_back("no");
    options.push_back("extra_mime_types");
    options.push_back(".ts=video/mp2t");
    options.push_back("listening_ports");
    options.push_back(httpAddress);
    if (!nbthreads.empty())
    {
        options.push_back("num_threads");
        options.push_back(nbthreads);
    }
    options.push_back("error_log_file");
    options.push_back("./webroot/log/webserver_error.log");

    try
    {
        LOG(info) << "HTTP Listen at " << getHostIP() << ":" << http_port_env << "/example/" << std::endl;
        m_civetServer.reset (new CivetServer(options));
        HttpServerRequestHandler httpServerHandler(m_civetServer);
        LOG(verbose) << "SIZE: " << m_func.size() << std::endl;
        httpServerHandler.addRequestHandler(m_func);
        std::map<std::string,HttpServerRequestHandler::httpFunction> func;

        func = m_pcm->getHttpApi();
        httpServerHandler.addRequestHandler(func);

        LOG(error) << "Main Loop..." << endl;
        m_serverReady = true;
        // mainloop
        std::unique_lock<std::mutex> lk(g_mainLock);
        g_mainWait.wait(lk);
        m_serverReady = false;
    }
    catch (const CivetException & ex)
    {
        LOG(error) << "Cannot Initialize start HTTP server exception:" << ex.what() << std::endl;
    }

    LOG(info) << "Exiting Main Loop" << std::endl;
    return 0;
}

Json::Value HttpServer::getAPIInfo()
{
    Json::Value apiList;
    for (auto it : m_pcm->getHttpApi())
    {
        apiList.append(it.first);
    }

    for (auto it : m_func)
    {
        apiList.append(it.first);
    }
    return apiList;
}

HttpServer::HttpServer() : m_serverReady(false)
{
    signal(SIGINT, signal_handler);

    std::string publishFilter(".*");
    webrtc::AudioDeviceModule::AudioLayer audioLayer = webrtc::AudioDeviceModule::kPlatformDefaultAudio;
    m_pcm.reset( new PeerConnectionManager(audioLayer, publishFilter));

    m_func["/api/help"] = [this](const Json::Value& req_info, const Json::Value &in, Json::Value &out, struct mg_connection *conn) -> ErrorCode
    {
        out = this->getAPIInfo();
        return ErrorCode::NoError;
    };

    m_func["/api/version"] = [=](const Json::Value& req_info, const Json::Value &in, Json::Value &out, struct mg_connection *conn) -> ErrorCode
    {
        out["version"] = SAMPLE_RELEASE_VERSION;
        return ErrorCode::NoError;
    };

    m_func["/api/device/list"] = [this](const Json::Value& req_info, const Json::Value &in, Json::Value &out, struct mg_connection *conn) -> ErrorCode
    {
        Json::Value info;
        info["id"] = "123";
        info["name"] = "cam";
        info["ip"] = "10.24.216.1.0";
        info["hardware"] = "hard";
        info["manufacturer"] = "mani";
        info["firmware_version"] = "123";
        info["serial_number"] = "123";
        info["hardware_id"] = "123";
        info["location"] = "loc";
        info["tags"] = "";
        out.append(info);
        return ErrorCode::NoError;
    };
}

HttpServer::~HttpServer()
{
    LOG(info) << "Exiting Server" << endl;
    // close HTTP and Websocket connections
    m_civetServer->close();

    LOG(info) << "Exited Server" << endl;
}
