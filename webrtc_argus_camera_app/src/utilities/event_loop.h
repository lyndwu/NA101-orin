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

#pragma once

#include <string>
#include <vector>
#include <queue>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <atomic>

struct EventLoopOutData
{
    std::mutex m_outDataLock;
    std::condition_variable m_outDataWait;
    std::shared_ptr<void> m_outData;
    uint32_t m_timeout = 0;
    virtual ~EventLoopOutData() {}
};
struct EventLoopData
{
    std::string m_msgId;
    std::string m_taskName;
    std::atomic<bool> m_expectResult {false};
    std::atomic<bool> m_error {false};
    std::shared_ptr<EventLoopOutData> m_outResult;
    virtual ~EventLoopData() {}
};

struct EventLoopMsg;

typedef void (*process_message)(std::shared_ptr<EventLoopData>, void*);

class EventLoop
{
public:
    /// Constructor
    EventLoop(std::string threadName, process_message);

    /// Destructor
    ~EventLoop();

    /// Called once to create the worker thread
    /// @return True if thread is created. False otherwise.
    bool CreateThread();

    /// Called once a program exit to exit the worker thread
    void ExitThread();

    /// Get the ID of this thread instance
    /// @return The worker thread ID
    std::thread::id GetThreadId();

    /// Get the ID of the currently executing thread
    /// @return The current thread ID
    static std::thread::id GetCurrentThreadId();

    /// Add a message to the thread queue
    /// @param[in] data - thread specific message information
    bool postMsg(std::shared_ptr<EventLoopData> msg);

    void setParent(void* parent) { m_parent = parent; }

    int getPendingMessages();

    bool testEventLoopRunning();

private:
    EventLoop(const EventLoop&) = delete;
    EventLoop& operator=(const EventLoop&) = delete;

    /// Entry point for the worker thread
    void Process();

    /// Entry point for timer thread
    void TimerThread();
    void processFunctionWrapper(std::shared_ptr<EventLoopData> userdata, void *parent);

    std::unique_ptr<std::thread> m_thread;
    std::queue<std::shared_ptr<EventLoopMsg>> m_queue;
    std::queue<std::shared_ptr<EventLoopMsg>> m_aliveQueue;
    std::mutex m_mutex;
    std::condition_variable m_cv;
    std::queue<std::shared_ptr<EventLoopOutData>> m_outDataQueue;
    std::string m_threadName;
    process_message m_processMsg;
    void* m_parent;
    std::mutex m_mutexProceeFunc;
    std::condition_variable m_cvProcessFunc;
    std::atomic<bool> m_isProcessFuncDone {false};
};
