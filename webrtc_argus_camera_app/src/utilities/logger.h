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

#include <cstdio>
#include <cstdarg>
#include <iostream>
#include <fstream>
#include <stdarg.h>
#include <thread>
#include <mutex>
#include <sstream>
#include <streambuf>
#include <atomic>
#include <string.h>

#include "utils.h"


#define __FILENAME__ (strrchr(__FILE__, '/') ? strrchr(__FILE__, '/') + 1 : __FILE__)
#define LOG(x) nv_logger::Logger::getInstance()->log(nv_logger::x, __FUNCTION__, __FILENAME__, __LINE__)
#define LOG2(x) nv_logger::Logger::getInstance()->log(nv_logger::x)
#define LOG_QOS(...) nv_logger::Logger::getInstance()->log_qos(__VA_ARGS__)
#define LOG_COLOR(x, ...) nv_logger::Logger::getInstance()->log_color(x, __VA_ARGS__)
#ifndef RELEASE
#define GET_LOG nv_logger::Logger::getInstance
#endif
#define ENABLE_LOG
#define VA_ARG_MAX_BUFFER_LENGTH 1024*4

const std::string red("\033[0;31m");
const std::string yellow("\033[0;33m");
const std::string blue("\033[0;34m");
const std::string magenta("\033[0;35m");
const std::string reset("\033[0m");
const std::string none("");

using namespace std;

namespace nv_logger {

enum Level {
    error = 1,
    warning,
    info,
    verbose,
    verbose2
};

struct CoutToString
{
    CoutToString( std::streambuf * new_buffer )
        : old( std::cout.rdbuf( new_buffer ) )
    { }

    ~CoutToString( )
    {
        std::cout.rdbuf( old );
    }

private:
    std::streambuf * old;
};

class Logger {
private:
    /* Here will be the instance stored. */
    static Logger* m_instance;

    /* Private constructor to prevent instancing. */
    Logger ()
    : m_userDebugLevel(info)
    , m_enableFileLog (false)
    , m_redirect(nullptr)
    {
    }

    ~Logger ()
    {
        if (m_redirect)
        {
            delete m_redirect;
            m_redirect = nullptr;
        }
        m_stringBuffer.clear();
        m_fileStream.close ();
        m_qosStream.close();
    }

    /* here ofstream instance will be stored */
    std::ofstream m_fileStream;

    /* here debug level of each log will be stored */
    std::atomic<Level> m_debugLevel {info};

    /* here user's debug level will be stored */
    Level m_userDebugLevel;

    /* here user's file logging preference will be stored */
    bool m_enableFileLog;

    CoutToString *m_redirect;
    std::stringstream m_stringBuffer;
    std::mutex m_LogLock;

    /* QoS logging options */
    std::ofstream m_qosStream;

public:
    /* get the static instance of Logger */
    static Logger* getInstance ();

    /* set user's preference of logging */
    void setLevel(int level);

    /* redirect cout to string */
    void setRedirect(bool flag);

    /* set user's preference of file logging */
    void setFileLogging(bool flag, std::string fileName);

    std::stringstream getLogStream();

    /* set QoS logging options */
    void setupQoSLogging();
#ifndef RELEASE
    /* record logs to send using websocket */
    std::stringstream m_logStream;

    template <typename T>
    void appendToLogStream(const T& value)
    {
        static const size_t max_size = 15000;
        if (static_cast<size_t>(m_logStream.tellp()) > max_size)
        {
            m_logStream.clear();
            m_logStream.str(std::string());
        }
        std::stringstream buf;
        buf << value;
        m_logStream << buf.str();
    }
#endif
    /* << operator overloaded to print or log in file */
    template <typename T>
    Logger& operator<<(const T& x)
    {
#ifdef ENABLE_LOG
        if (m_userDebugLevel >= m_debugLevel)
        {
            if (m_enableFileLog)
            {
                m_fileStream << x;
                m_fileStream.flush();
            }
            else if (m_debugLevel == error)
            {
                {
                    std::cout << x;
                }
            }
            else if (m_debugLevel == warning)
            {
                {
                    std::cout << x;
                }
            }
            else
            {
                std::cout << x ;
            }
#ifndef RELEASE
            appendToLogStream(x);
#endif
        }
#endif
        return *this;
    }
    Logger& operator<<(std::ostream& (*os)(std::ostream&))
    {
#ifdef ENABLE_LOG
        if (m_userDebugLevel >= m_debugLevel)
        {
            if (m_enableFileLog)
            {
                m_fileStream << os;
                m_fileStream.flush();
            }
            else
            {
                std::cout << os;
            }
#ifndef RELEASE
            appendToLogStream(os);
#endif
        }
#endif
        return *this;
    }

    Logger& log(Level n, const string functionName, const string fileName, const int lineNumber )
    {
#ifdef ENABLE_LOG
        m_debugLevel = n;
        if (m_userDebugLevel >= m_debugLevel)
        {
            std::stringstream buf;
            buf << "[";
            buf << getCurrentTimeMS() << ":";
            buf << std::this_thread::get_id() << ":";
            buf << fileName << ":";
            buf << lineNumber << ": ";
            buf << functionName << "]\t";

            if (m_enableFileLog )
            {
                m_fileStream << buf.str();
            }
            else
            {
                std::cout << buf.str();
            }
#ifndef RELEASE
            m_logStream << buf.str();
#endif
        }
#endif
        return *m_instance;
    }

    Logger& log(Level n)
    {
        m_debugLevel = n;
        return *m_instance;
    }
#ifndef RELEASE
    std::string getLogs() const
    {
        return m_logStream.str();
    }
#endif
    void log_qos(string format, ...)
    {
        va_list args;
        const int max_len = VA_ARG_MAX_BUFFER_LENGTH;
        char buffer[max_len] = { 0 };

        // retrieve the variable arguments
        va_start(args, format.c_str());
        vsnprintf(buffer, max_len, format.c_str(), args);

        m_qosStream << buffer;
        m_qosStream.flush();

        va_end(args);
    }

    void log_color(string color, string format, ...)
    {
        va_list args;
        const int max_len = VA_ARG_MAX_BUFFER_LENGTH;
        char buffer[max_len] = { 0 };

        // retrieve the variable arguments
        va_start(args, format.c_str());
        vsnprintf(buffer, max_len, format.c_str(), args);

        if (m_enableFileLog)
        {
            m_fileStream << buffer;
            m_fileStream.flush();
        }
        else
        {
            {
                std::cout << buffer << endl;
            }
        }
        va_end(args);
    }
};
} // nv_logger
