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

#include <iostream>
#include <fstream>
#include <map>
#include <memory>

#include "HttpServerRequestHandler.h"
#include "PeerConnectionManager.h"
#include "rtc_base/thread.h"
#include "loop.h"

void signal_handler( int signal_num );

class HttpServer
{
public:
    HttpServer();
    ~HttpServer();
    int start();
    void start_webrtc();
    friend void signal_handler( int signal_num );

    std::atomic<bool> m_serverReady;
private:
    Json::Value getAPIInfo();

private:
    std::map<std::string,HttpServerRequestHandler::httpFunction>  m_func;
    std::shared_ptr<CivetServer> m_civetServer;
    std::shared_ptr<PeerConnectionManager> m_pcm = nullptr;
};
