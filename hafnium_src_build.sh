#!/bin/bash

# SPDX-FileCopyrightText: Copyright (c) 2025 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
# SPDX-License-Identifier: BSD-3-Clause
#
# Redistribution and use in source and binary forms, with or without
# modification, are permitted provided that the following conditions are met:
#
# 1. Redistributions of source code must retain the above copyright notice, this
# list of conditions and the following disclaimer.
#
# 2. Redistributions in binary form must reproduce the above copyright notice,
# this list of conditions and the following disclaimer in the documentation
# and/or other materials provided with the distribution.
#
# 3. Neither the name of the copyright holder nor the names of its
# contributors may be used to endorse or promote products derived from
# this software without specific prior written permission.
#
# THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
# AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
# IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
# DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE LIABLE
# FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
# DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR
# SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER
# CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY,
# OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
# OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

# This script builds hafnium sources in this directory.
# Usage: ./${SCRIPT_NAME}.sh [OPTIONS]

set -o errexit
set -o pipefail
shopt -s inherit_errexit
PS4='+$(basename ${BASH_SOURCE}):${LINENO}> '

SCRIPT_DIR=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
SCRIPT_NAME=$(basename "${BASH_SOURCE[0]}")
TARGET_PLATFORM=t264
TOOLCHAIN_DIR=

# This script does not require CROSS_COMPILE_AARCH64 so we manually check
# for MAKE_BIN instead of sourcing nvcommon_build.sh
NPROC=$(nproc)
MAKE_BIN="${MAKE_BIN:-make}"

# shellcheck disable=SC2046,SC2235
if [ "${MAKE_BIN}" != "make" ] && \
    ( [ ! -f "${MAKE_BIN}" ] || \
    [ ! -f $(basename "${MAKE_BIN}") ] ); then
    echo "Error: ${MAKE_BIN} does not exist !!"
    # shellcheck disable=SC2140
    echo "Set MAKE_BIN env variable to "make" binary"
    exit 1
fi

function usage {
    cat <<EOM
Usage: ./${SCRIPT_NAME} [OPTIONS]
This script builds hafnium sources in this directory.
It supports following options.
OPTIONS:
    -h      Displays this help
    -p      Target platform (default: t264)
    -t      Toolchain directory (usually at <your_hafnium_repo_clone>/prebuilts/<os-arch>)
EOM
}

# parse input parameters
function parse_input_param {
    while getopts "hp:t:" OPTION; do
        case $OPTION in
            p) TARGET_PLATFORM="${OPTARG}"; ;;
            t) TOOLCHAIN_DIR="${OPTARG}"; ;;
            h)
                usage
                exit 0
                ;;
            *)
                echo "Error: Invalid option ${OPTION}"
                usage
                exit 1
                ;;
            esac
    done

    if [[ ! -d "${TOOLCHAIN_DIR}" ]]; then
        echo "Error: Toolchain directory is not set correctly by -t"
        usage
        exit 1
    fi
}

function build_hafnium_sources {
    echo "Building hafnium sources for ${TARGET_PLATFORM}"

    local source_dir="${SCRIPT_DIR}/hafnium/"
    local project_dir="${SCRIPT_DIR}/hafnium/soc/${TARGET_PLATFORM}"

    # Pitfall: out_dir cannot be ${source_dir} + "..."
    # Otherwise gn will not generate ninja files in out_dir
    local out_dir="${SCRIPT_DIR}/out.hafnium.${TARGET_PLATFORM}"

    # Build hafnium.bin
    PATH="${TOOLCHAIN_DIR}/clang/bin:${PATH}" \
        "${MAKE_BIN}" -C "${source_dir}" -j "${NPROC}" --output-sync=target \
        PREBUILTS="${TOOLCHAIN_DIR}" \
        PROJECT="${project_dir}" \
        HAFNIUM_ROOT="$(dirname "${source_dir}")" \
        OUT_DIR="${out_dir}"
    cp -afv "${out_dir}/nvidia_${TARGET_PLATFORM}_clang/hafnium.bin" "${out_dir}/hafnium.bin"

    bin="${out_dir}/hafnium.bin"
    if [[ ! -f "${bin}" ]]; then
        echo "Error: Missing output binary ${bin}"
        exit 1
    fi

    echo "Hafnium sources compiled successfully."
}

parse_input_param "$@"
build_hafnium_sources
