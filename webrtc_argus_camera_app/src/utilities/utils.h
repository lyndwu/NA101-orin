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

#include <cstdint>
#include <iostream>
#include <memory>
#include <string>
#include <vector>
#include <jsoncpp/json/json.h>
#include <ctime>
#include <chrono>
#include <openssl/evp.h>
#include <openssl/aes.h>

#include "error_code.h"

using namespace std;

#define __METHOD_NAME__ methodName(__PRETTY_FUNCTION__)
extern uint32_t g_init_available_memory;

string getHostIP();
std::time_t getEpocTimeInMS(const string time, bool isISOTime = true);
const std::string convertEpocToISO8601 (int64_t epoch64);
const std::string getCurrentTimeMS();
const std::string getCurrentUtcTime();
string generate_uuid();
std::pair<string, string> getCameraErrorCodeString(ErrorCode code);
std::pair<int, string> translateErrorCodeToCameraHttpErrorCode(ErrorCode code);

string methodName(const string& prettyFunction);
bool iequals(const string& a, const string& b);
int stringToInt(const std::string& str, const int default_value);
std::string base64_encode(char const* bytes_to_encode, unsigned int in_len);
uint32_t getAvailableMemory();
int runCMD(const string& cmd, string& result, bool strip_newline = true);

long timevaldiff(struct timeval& starttime, struct timeval& endtime);
int64_t getCurrentUnixTimestamp();
int64_t getCurrentUnixTimestampInMs();
