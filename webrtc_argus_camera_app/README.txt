##################################################################################################
#
# SPDX-FileCopyrightText: Copyright (c) 2024 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
# SPDX-License-Identifier: MIT
#
# Permission is hereby granted, free of charge, to any person obtaining a
# copy of this software and associated documentation files (the "Software"),
# to deal in the Software without restriction, including without limitation
# the rights to use, copy, modify, merge, publish, distribute, sublicense,
# and/or sell copies of the Software, and to permit persons to whom the
# Software is furnished to do so, subject to the following conditions:
#
# The above copyright notice and this permission notice shall be included in
# all copies or substantial portions of the Software.
#
# THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
# IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
# FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL
# THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
# LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING
# FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER
# DEALINGS IN THE SOFTWARE.
#
##################################################################################################

Steps to compile the sources natively:

1) Install dependency packages on target using the command:

    $ apt-get install -y --no-install-recommends \
    g++ \
    libjsoncpp-dev \
    libssl-dev  \
    uuid uuid-dev \
    gstreamer1.0-plugins-base \
    gstreamer1.0-plugins-good \
    gstreamer1.0-plugins-ugly \
    gstreamer1.0-plugins-bad \
    libgstreamer1.0-0 \
    libgstreamer-plugins-base1.0-dev

2) Configure the display using the following command:

    $ xinit &
    $ export DISPLAY=:0

3) Download and extract the package "webrtc_argus_camera_app_src.tbz2" as follow:

    $ tar -I lbzip2 -xvf webrtc_argus_camera_app_src.tbz2

4) Run the following commands to build "launch_nvwebrtc":

    $ cd webrtc_argus_camera_app
    $ make

How to use:

1) Run launch_nvwebrtc
Note: Run "launch_nvwebrtc --help" to check commandline options.

2) Open the web URL provided in the console in any web browser (preferably Google Chrome)
web URL is http://<ip address>:<port number>/example/
Port number can be configured with the environment variable HTTP_PORT. Default port is 30000.
Note: Ensure that firewall allows the http ports and only a single instance can be run at a time.

3) Click on the Select a camera drop-down list and select "cam"

4) Click on start button to start streaming and stop button to stop streaming

5) After stopping the streaming, exit the app using ctrl+c
