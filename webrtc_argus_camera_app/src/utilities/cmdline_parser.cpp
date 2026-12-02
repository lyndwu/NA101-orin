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

#include "cmdline_parser.h"

using namespace std;

/* Null, because instance will be initialized on demand. */
CmdLineParser* CmdLineParser::m_instance = 0;

CmdLineParser* CmdLineParser::getInstance()
{
    if (m_instance == 0)
    {
        m_instance = new CmdLineParser();
    }

    return m_instance;
}

static void
print_help(void)
{
    cerr << "\n./launch_nvwebrtc"
            "\n\t--perf - To enable latency value measurement"
            "\n\t--debug-level 1 - 5"
            "\n\t  1 - error"
            "\n\t  2 - warning"
            "\n\t  3 - info"
            "\n\t  4 - verbose"
            "\n\t  5 - more verbose\n";
}

int CmdLineParser::parseCommandLine(int argc, char *argv[])
{
    char **argp = argv;
    char *arg = *(++argp);

    LOG(verbose) << "Parsing Command Line" << endl;

    if ((arg && (!strcmp(arg, "-h") || !strcmp(arg, "--help"))))
    {
       print_help();
       exit(EXIT_SUCCESS);
    }

    nv_logger::Logger *l = nv_logger::Logger::getInstance();

    while ((arg = *(argp)))
    {
        if (!strcmp(arg, "-h") || !strcmp(arg, "--help"))
        {
           print_help();
           exit(EXIT_SUCCESS);
        }
        else if (!strncmp(arg, "--debug-level", 13))
        {
            argp++;
            l->setLevel(stoi(*argp));
            argp++;
        }
        else if (!strcmp(arg, "--perf"))
        {
            argp++;
            m_enablePerf = true;
        }
        else
        {
           cout << "Unknown command line argument : " << arg << endl;
           exit(EXIT_SUCCESS);
        }
    }
    return 0;
}
