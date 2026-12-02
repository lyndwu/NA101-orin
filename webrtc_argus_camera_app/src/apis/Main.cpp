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

#include "utils.h"
#include "server.h"
#include <signal.h>
#include <stdlib.h>
#include <execinfo.h>
#include <cxxabi.h>
#include <gst/gst.h>
#include "loop.h"
#include "cmdline_parser.h"

#define MAX_GMAIN_LOOP_START_WAIT 5

static void sig_handler(int);
static void cleanup(void);
void init_signals(void);
struct sigaction sigact;

int Init_segfault_handler()
{
    atexit(cleanup);
    init_signals();
    return 0;
}

void init_signals(void)
{
    sigact.sa_handler = sig_handler;
    sigemptyset(&sigact.sa_mask);
    sigact.sa_flags = 0;

    sigaddset(&sigact.sa_mask, SIGSEGV);
    sigaction(SIGSEGV, &sigact, (struct sigaction *)NULL);

    sigaddset(&sigact.sa_mask, SIGABRT);
    sigaction(SIGABRT, &sigact, (struct sigaction *)NULL);

    sigaddset(&sigact.sa_mask, SIGBUS);
    sigaction(SIGBUS, &sigact, (struct sigaction *)NULL);
}

/** Print a demangled stack backtrace of the caller function */
static void dumpstack(unsigned int max_frames = 63)
{
    LOG(error) << "stack trace:" << endl;
    // storage array for stack trace address data
    void* addrlist[max_frames+1];

    // retrieve current stack addresses
    int addrlen = backtrace(addrlist, sizeof(addrlist) / sizeof(void*));
    if (addrlen == 0)
    {
        LOG(error) << " <empty, possibly corrupt>" << endl;
        return;
    }

    // resolve addresses into strings containing "filename(function+address)",
    // this array must be free()-ed
    char** symbollist = backtrace_symbols(addrlist, addrlen);

    // allocate string which will be filled with the demangled function name
    size_t funcnamesize = 256;
    char* funcname = (char*)malloc(funcnamesize);

    // iterate over the returned symbol lines. skip the first, it is the
    // address of this function.
    for (int i = 1; i < addrlen; i++)
    {
        char *begin_name = 0, *begin_offset = 0, *end_offset = 0;
        // find parentheses and +address offset surrounding the mangled name:
        // ./module(function+0x15c) [0x8048a6d]
        for (char *p = symbollist[i]; *p; ++p)
        {
            if (*p == '(')
                begin_name = p;
            else if (*p == '+')
                begin_offset = p;
            else if (*p == ')' && begin_offset)
            {
                end_offset = p;
                break;
            }
        }

        if (begin_name && begin_offset && end_offset
            && begin_name < begin_offset)
        {
            *begin_name++ = '\0';
            *begin_offset++ = '\0';
            *end_offset = '\0';

            // mangled name is now in [begin_name, begin_offset) and caller
            // offset in [begin_offset, end_offset). now apply
            // __cxa_demangle():
            int status;
            char* ret = abi::__cxa_demangle(begin_name, funcname, &funcnamesize, &status);
            if (status == 0)
            {
                funcname = ret;
                LOG(error) << symbollist[i] << " : " << funcname << "+" << begin_offset << endl;
            }
            else
            {
                // demangling failed. Output function name as a C function with no arguments.
                LOG(error) << symbollist[i] << " : " << begin_name << "+" << begin_offset << endl;
            }
        }
        else
        {
            // couldn't parse the line? print the whole line.
            LOG(error) << " " << symbollist[i] << endl;
        }
    }
    free(funcname);
    free(symbollist);
    return;
}

static void sig_handler(int sig)
{
    LOG(info) << "Entered Signal Handler, sig:" << sig << endl;
    if (sig == SIGSEGV || sig == SIGBUS || sig == SIGABRT)
    {
        dumpstack();
        LOG(error) << "FATAL: " << ((sig == SIGSEGV) ? "Segmentation" : ((sig == SIGBUS) ? "Bus" : "Unknown")) << " Fault, Logged StackTrace" << endl;

        // this is the trick: it will trigger the core dump as well
        signal(sig, SIG_DFL);
        kill(getpid(), sig);
    }
}

void cleanup(void)
{
    sigemptyset(&sigact.sa_mask);
    // Do any cleaning up chores here
}

int main(int argc, char *argv[])
{
    g_init_available_memory = getAvailableMemory();
    // This will generate backtrace & prints on console
    Init_segfault_handler();

    CmdLineParser* cmdline_parser = CmdLineParser::getInstance();
    cmdline_parser->parseCommandLine (argc, argv);
    {
        if (globalInit() == -1)
        {
            LOG(error) << "Failed curl_global_init" << endl;
            return -1;
        }
        std::thread* mainLoopTask = new std::thread([]() {
            g_main_loop_run (g_loop);
            g_main_loop_unref (g_loop);
            LOG(info) << "Exiting from Main GLoop...." << endl;
        } );

        while(g_loop && (g_main_loop_is_running(g_loop) == false))
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(MAX_GMAIN_LOOP_START_WAIT));
        }
        LOG(info) << "g_main_loop is running now" << endl;

        try
        {
            std::unique_ptr<HttpServer> httpServer(new HttpServer);
            httpServer->start();
        }
        catch(const std::exception& e)
        {
            LOG(error) << e.what() << '\n';
        }
        closeLoop();
        try
        {
            if(mainLoopTask != nullptr)
            {
                mainLoopTask->join();
                delete mainLoopTask;
            }
        }
        catch(const std::exception& e)
        {
            LOG(error) << "Exception for main-loop task: " <<  e.what() << endl;
        }
    }
    LOG(info) << "Returing from Main...." << endl;
    return 0;
}
