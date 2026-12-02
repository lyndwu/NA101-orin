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

#include "logger.h"
#include <sstream>
#include <iostream>
#include <string.h>

using namespace std;
using namespace nv_logger;
/* Null, because instance will be initialized on demand. */
Logger* Logger::m_instance = NULL;

Logger* Logger::getInstance()
{
    if (m_instance == NULL)
    {
        m_instance = new Logger();
    }

    return m_instance;
}

void Logger::setLevel(int level)
{
    m_instance->m_userDebugLevel = static_cast<Level>(level);
}

void Logger::setRedirect(bool flag)
{
    std::lock_guard<std::mutex> lock(m_LogLock);
    if (flag)
    {
        m_redirect = new CoutToString(m_stringBuffer.rdbuf());
    }
    else
    {
        if (m_redirect)
        {
            delete m_redirect;
            m_redirect = nullptr;
        }
    }
}

void Logger::setFileLogging(bool flag, std::string fileName)
{
    m_instance->m_enableFileLog = flag;
    m_instance->m_fileStream.open(fileName, std::ofstream::out  | std::ofstream::app);
    if (m_instance->m_fileStream.fail())
    {
        m_instance->m_enableFileLog = false;
        LOG(error) << "Failed to open log file" << endl;
    }
}

std::stringstream Logger::getLogStream()
{
    std::lock_guard<std::mutex> lock(m_LogLock);
    std::stringstream ss(m_stringBuffer.str());
    return ss;
}
