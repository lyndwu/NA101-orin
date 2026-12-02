/*
 * SPDX-FileCopyrightText: Copyright (c) 2024-2025 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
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

#include "utils.h"
#include "logger.h"

#include <sys/socket.h>
#include <arpa/inet.h>
#include <uuid/uuid.h>
#include <unistd.h>
#include <cassert>
#include <algorithm>

uint32_t g_init_available_memory;
static const std::string base64_chars =
            "ABCDEFGHIJKLMNOPQRSTUVWXYZ"
            "abcdefghijklmnopqrstuvwxyz"
            "0123456789+/";
static std::mutex g_getTimeLock;

vector<string> splitString(const string line, const string& search)
{
    vector<string> arr;
    int spacePos;
    int currPos = 0;
    int k = 0;
    int prevPos = 0;

    do
    {
        spacePos = line.find(search,currPos);
        if(spacePos >= 0)
        {
            currPos = spacePos;
            arr.push_back(line.substr(prevPos, currPos - prevPos));
            currPos++;
            prevPos = currPos;
            k++;
        }
    }while( spacePos >= 0);

    arr.push_back(line.substr(prevPos,line.length()));
    return arr;
}

bool iequals(const string& a, const string& b)
{
    return std::equal(a.begin(), a.end(),
                      b.begin(), b.end(),
                      [](char str1, char str2) {
                          return tolower(str1) == tolower(str2);
                      });
}

string getHostIP()
{
    char buffer[64];
    size_t buflen = 64;
    assert(buflen >= 16);

    int sock = socket(AF_INET, SOCK_DGRAM, 0);
    assert(sock != -1);

    const char* kGoogleDnsIp = "8.8.8.8";
    uint16_t kDnsPort = 53;
    struct sockaddr_in serv;
    memset(&serv, 0, sizeof(serv));
    serv.sin_family = AF_INET;
    serv.sin_addr.s_addr = inet_addr(kGoogleDnsIp);
    serv.sin_port = htons(kDnsPort);

    int err = connect(sock, (const sockaddr*) &serv, sizeof(serv));
    assert(err != -1);

    sockaddr_in name;
    socklen_t namelen = sizeof(name);
    err = getsockname(sock, (sockaddr*) &name, &namelen);
    assert(err != -1);

    const char* p = inet_ntop(AF_INET, &name.sin_addr, buffer, buflen);
    assert(p);

    close(sock);
    return string(p);
}

string className(const string& prettyFunction)
{
    size_t colons = prettyFunction.find("::");
    if (colons == std::string::npos)
        return "::";
    size_t begin = prettyFunction.substr(0,colons).rfind(" ") + 1;
    size_t end = colons - begin;

    return prettyFunction.substr(begin, end);
}

string methodName(const string& prettyFunction)
{
    size_t colons = prettyFunction.find("::");
    size_t begin = prettyFunction.substr(0,colons).rfind(" ") + 1;
    size_t end = prettyFunction.rfind("(") - begin;

    return prettyFunction.substr(begin, end) + "()";
}

std::time_t getEpocTimeInMS(const std::string input, bool isISOTime /*true*/)
{
    std::tm tm = {};
    std::time_t epoc = 0;
    char* date;
    if (isISOTime)
    {
        date = ::strptime(input.c_str(), "%Y-%m-%dT%H:%M:%S", &tm);
    }
    else
    {
        date = ::strptime(input.c_str(), "%Y%m%dT%H%M%S", &tm);
    }

    if (date != NULL)
    {
        auto time_point = std::chrono::system_clock::from_time_t(std::mktime(&tm) - timezone);
        // Convert the user specified time to time since epoch in microseconds
        epoc = time_point.time_since_epoch() / std::chrono::microseconds(1) + std::atof(date) * 1000000.0f;
    }
    return epoc/1000;
}

const std::string convertEpocToISO8601 (int64_t epoch64)
{
    std::tm* timeinfo;
    int64_t ts = epoch64;
    ts /= 1000000;
    timeinfo = gmtime (&ts);
    char buffer[80];
    int len = 0;
    strftime (buffer, 80, "%Y%m%dT%H%M%S", timeinfo);
    int64_t millisecond_time = epoch64 % 1000000;
    millisecond_time = millisecond_time / 1000;
    len = snprintf(NULL, len, "%s.%03ld", buffer, millisecond_time) + 1;
    char *iso_time = (char *)malloc(sizeof(char) * len);
    std::string iso_tm;
    if (iso_time)
    {
        snprintf(iso_time, len, "%s.%03ld", buffer, millisecond_time);
        iso_tm = iso_time;
        free(iso_time);
    }
    return iso_tm;
}

const std::string getCurrentUtcTime()
{
    char buf[80];
    time_t now = time(0);
    // Convert now to tm struct for UTC
    tm* gmtm = gmtime(&now);
    if (gmtm != NULL)
    {
        //utcTime = asctime(gmtm);
        strftime(buf, sizeof(buf), "%Y-%m-%dT%XZ", gmtm);
    }
    else
    {
        LOG(error) << "Failed to get the UTC date and time" << endl;
    }
    return std::string(buf);
}

const string getCurrentTimeMS()
{
    string t;
    std::lock_guard<std::mutex> devicesLock(g_getTimeLock);
    auto now = std::chrono::system_clock::now();
    auto seconds = std::chrono::time_point_cast<std::chrono::seconds>(now);
    auto fraction = now - seconds;
    auto milliseconds = std::chrono::duration_cast<std::chrono::milliseconds>(fraction);

    time_t tnow = std::chrono::system_clock::to_time_t(now);
    tm* ptm = gmtime(&tnow);

    t = std::to_string(ptm->tm_year + 1900);
    t = t + string("-") + std::to_string(ptm->tm_mon + 1);
    t = t + string("-") + std::to_string(ptm->tm_mday);
    t = t + string("T");
    t = t + std::to_string(ptm->tm_hour);
    t = t + string(":") +  std::to_string(ptm->tm_min);
    t = t + string(":") +  std::to_string(ptm->tm_sec);
    t = t + string(".") +  std::to_string(static_cast<int>(milliseconds.count()));
    t = t + string("Z");

    return t;
}

string generate_uuid()
{
    uuid_t uuid;
    uuid_generate_random ( uuid );
    char uid[37];
    uuid_unparse ( uuid, uid );
    return string(uid);
}

std::pair<string, string> getCameraErrorCodeString(ErrorCode code)
{
    switch((int)code)
    {
        case NoError: return std::make_pair("NoError", "No Error");
        case CameraUnauthorizedError: return std::make_pair("CameraUnauthorizedError", "Camera is not authorized");
        case ClientUnauthorizedError: return std::make_pair("ClientUnauthorizedError","Client is not authorized");
        case InvalidParameterError: return std::make_pair("InvalidParameterError", "Invalid or out of range parameters");
        case CameraNotFoundError: return std::make_pair("CameraNotFoundError", "Camera not found OR camera id is not valid");
        case CommunicationError: return std::make_pair("CommunicationError", "Camera communication error");
        case NotSupportedError: return std::make_pair("NotSupportedError", "Operation/Action not supported");
        case MethodNotAllowedError: return std::make_pair("MethodNotAllowedError", "Method Not Allowed");
        case DeviceRequestTimeoutError: return std::make_pair("DeviceRequestTimeoutError", "Request Timout");
        case InsufficientStorage: return std::make_pair("InsufficientStorage", "Insufficient Storage");
        default: return std::make_pair("InternalError","Internal processing error");
    }
}

std::pair<int, string> translateErrorCodeToCameraHttpErrorCode(ErrorCode code)
{
    switch((int)code)
    {
        case NoError: return std::make_pair(200, "OK");
        case CameraUnauthorizedError: return std::make_pair(403, "Forbidden");
        case ClientUnauthorizedError: return std::make_pair(401, "Unauthorized");
        case InvalidParameterError: return std::make_pair(400, "Bad Request");
        case CameraNotFoundError: return std::make_pair(404,"Not Found");
        case MethodNotAllowedError: return std::make_pair(405, "Method Not Allowed");
        case DeviceRequestTimeoutError: return std::make_pair(408, "Request Timout");
        case NotSupportedError: return std::make_pair(501, "Not Implemented");
        case InsufficientStorage: return std::make_pair(507, "Insufficient Storage");
        case CommunicationError:
        default: return std::make_pair(501, "Internal Server Error");
    }
}

int runCMD(const string& cmd, string& result, bool strip_newline)
{
    int ret = 0;
    std::array<char, 128> buffer;
    std::unique_ptr<FILE, int(*)(FILE*)> pipe(popen(cmd.c_str(), "r"), static_cast<int(*)(FILE*)>(pclose));
    if (!pipe)
    {
        LOG(error) <<  "Error in getting size of dir: " << endl;
        ret = -1;
    }
    else
    {
        while (fgets(buffer.data(), buffer.size(), pipe.get()) != nullptr)
        {
            result += buffer.data();
            if(strip_newline)
            {
                result.erase(std::remove(result.begin(), result.end(), '\n'), result.end());
            }
        }
    }
    return ret;
}

uint32_t getAvailableMemory()
{
    string cmd = string("free -m | grep Mem");
    std::string result;
    int ret = runCMD(cmd, result);
    if (ret != 0)
    {
        LOG(error) << "Command run failed. Command: " << cmd << endl;
    }
    vector<std::string> arr = splitString(result, " ");
    try
    {
        return stringToInt(arr.back(), 0);
    }
    catch(const std::exception& e)
    {
        LOG(error) << "\nCaught Exception " <<  e.what() << endl;
        return 0;
    }
}

int stringToInt(const std::string& str, const int default_value)
{
    int converted_value = 0;
    if (str.empty())
    {
        return default_value;
    }

    try
    {
        converted_value = std::stoi(str);
        return converted_value;
    }
    catch (const std::invalid_argument& ia)
    {
        LOG(error) << "Invalid Arguments: str: " << str << " : "  << ia.what() << endl;
    }
    catch (const std::out_of_range& oor)
    {
        LOG(error) << "Out of Range: " << str << " : " << oor.what() << endl;
    }
    catch (const std::exception& e)
    {
        LOG(error) << "Undefined error: " << str << " : " << e.what() << endl;
    }
    return default_value;
}

/* ---------------------------------------------------------------------------
**  Base 64 encoding
** -------------------------------------------------------------------------*/

/* encode bytes data to base64 string */
std::string base64_encode(char const* bytes_to_encode, unsigned int in_len)
{
    std::string ret;
    int i = 0;
    int j = 0;
    unsigned char char_array_3[3];
    unsigned char char_array_4[4];

    while (in_len--)
    {
        char_array_3[i++] = *(bytes_to_encode++);
        if (i == 3)
        {
            char_array_4[0] = (char_array_3[0] & 0xfc) >> 2;
            char_array_4[1] = ((char_array_3[0] & 0x03) << 4) + ((char_array_3[1] & 0xf0) >> 4);
            char_array_4[2] = ((char_array_3[1] & 0x0f) << 2) + ((char_array_3[2] & 0xc0) >> 6);
            char_array_4[3] = char_array_3[2] & 0x3f;

            for(i = 0; (i <4) ; i++)
            {
                ret += base64_chars[char_array_4[i]];
            }
            i = 0;
        }
    }

    if (i)
    {
        for(j = i; j < 3; j++)
        {
            char_array_3[j] = '\0';
        }

        char_array_4[0] = ( char_array_3[0] & 0xfc) >> 2;
        char_array_4[1] = ((char_array_3[0] & 0x03) << 4) + ((char_array_3[1] & 0xf0) >> 4);
        char_array_4[2] = ((char_array_3[1] & 0x0f) << 2) + ((char_array_3[2] & 0xc0) >> 6);

        for (j = 0; (j < i + 1); j++)
        {
            ret += base64_chars[char_array_4[j]];
        }

        while((i++ < 3))
        {
            ret += '=';
        }
    }
    return ret;
}

long timevaldiff(struct timeval& starttime, struct timeval& endtime)
{
    long usec;
    if (starttime.tv_sec > endtime.tv_sec ||
           (starttime.tv_sec == endtime.tv_sec && starttime.tv_usec > endtime.tv_usec))
    {
        return 0;
    }
    usec = ((endtime.tv_sec * 1000000) + (endtime.tv_usec)) -
                ((starttime.tv_sec * 1000000) + (starttime.tv_usec));
    return usec;
}

int64_t getCurrentUnixTimestamp()
{
    auto secondsUTC = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();
    return secondsUTC;
}

int64_t getCurrentUnixTimestampInMs()
{
    auto millisecondsUTC = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
    return millisecondsUTC;
}
