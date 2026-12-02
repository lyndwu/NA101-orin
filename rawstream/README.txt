Rawstream Sample App - README

Copyright (c) 2022-2025 NVIDIA Corporation. All rights reserved.

NVIDIA Corporation and its licensors retain all intellectual property and
proprietary rights in and to this software, related documentation and any
modifications thereto. Any use, reproduction, disclosure or distribution
of this software and related documentation without an express license
agreement from NVIDIA Corporation is strictly prohibited.

---
# rawstream - NvStreams Rawstream Sample App

## Description

This directory contains a raw stream sample application using NvSciBuf,
NvSciSync and NvSciIpc.


## Build the application

### Linux/QNX Build

The rawstream sample includes source code and a Makefile.
1. On the host system, navigate to the sample application directory:

       $ cd <top>/samples/nvsci/rawstream/

2. Build the sample application:

       $ make clean
       $ make

### Android Build

For Android AAOS builds, CPU-only mode is enforced (CUDA is not available).

1. Set up Android build environment and build:

       $ source build/envsetup.sh
       $ lunch <target>
       $ m rawstream

2. Deploy and run on device:

       $ adb push out/target/product/<product_name>/vendor/bin/rawstream /vendor/bin/
       $ adb shell /vendor/bin/rawstream -p &
       $ adb shell /vendor/bin/rawstream -c

## CPU Mode Support (Cross-platform):

The application supports two processing modes:

**Linux and QNX:**
- **CUDA mode (default)**: Uses CUDA for memory management and fence synchronization
- **CPU mode (with -C flag)**: Uses CPU for memory management and fence synchronization

**Android:**
- **CPU mode only**: CUDA is not available on Android; CPU mode is always enforced

The `-C` flag enables CPU mode and can be used in any scenario on Linux/QNX:
- Standard operation: `./rawstream -p -C` and `./rawstream -c -C`
- Late attach: `./rawstream -p -l -C` and `./rawstream -c -l -C`
- Crash recovery: `./rawstream -p -r -C` and `./rawstream -c -f 5 -C`

On Android, the `-C` flag is accepted but ignored since CPU mode is always active.

**IMPORTANT**: Producer and consumer must use the same mode (both CUDA or both CPU).
Mixing modes (e.g., CUDA producer with CPU consumer) is not supported.

## Crash recovery support (Linux and Android):

**Note**: Crash recovery (flags `-r`, `-f`, `-e`) is supported on Linux and Android only.
- **Linux**: Supports crash recovery in both CUDA mode and CPU mode (with `-C` flag)
- **Android**: Supports crash recovery in CPU-only mode (CPU mode is always enforced)
- **QNX**: Crash recovery is NOT supported; use standard producer/consumer without `-r`, `-f`, or `-e` flags

The producer can be run in crash recovery mode using the `-r` flag. This mode
automatically enables late-attach to optimize resource reuse during recovery.
In crash recovery mode, the producer can detect and recover from consumer crashes,
preserving buffers and sync objects to allow a new consumer to reconnect.

The producer uses a 5-second timeout to detect consumer crashes. When detected,
it preserves resources and waits for a new consumer to connect.

On Linux, crash recovery works with both CUDA and CPU modes:
- Use `-r` alone for CUDA mode crash recovery (Linux only)
- Use `-r -C` for CPU mode crash recovery (Linux and Android)
- Consumer uses `-f <frame>` to inject crash at specified frame

**Note**: This implementation uses late-attach mode for crash recovery as an
optimization to preserve and reuse producer resources (buffers, sync objects)
across consumer restarts. The `-r` flag automatically enables late-attach
internally. While crash recovery could be implemented without late-attach
(by recreating all resources), this approach minimizes overhead and latency.

**Important**:
- Crash recovery mode (`-r`) is a more complex implementation optimized for crash scenarios
- Use `-r` ONLY when testing crash recovery (with consumer using `-f` for crash injection)
- For normal operation without crash recovery, use the standard producer (without `-r`)
- Using `-r` without crashes will work but is inefficient (adds recovery loop overhead
  and crash detection logic)
- The `-r`, `-f`, and `-e` flags work on Linux and Android (crash recovery support)
- The `-C` flag works on Linux and QNX for CPU mode; on Android, CPU mode is always enforced
- QNX does NOT support crash recovery flags (`-r`, `-f`, `-e`)

## Testing crash recovery:

### Example 1: Linux - CUDA mode crash recovery
To test crash recovery in CUDA mode on Linux, use the -r option for the producer and -f option
for the consumer to specify which frame to crash at (valid range: 0-31):

    $ sudo ./rawstream -p -r &
    $ sudo ./rawstream -c -f 5

The consumer will exit at frame 5. The producer detects the crash, preserves
resources, and waits for a new consumer in the same mode:

    $ sudo ./rawstream -c

The new consumer (CUDA mode) connects and streaming continues.

### Example 2: Linux - CPU mode crash recovery
To test crash recovery in CPU mode on Linux, add -C flag to both producer and consumer:

    $ sudo ./rawstream -p -r -C &
    $ sudo ./rawstream -c -C -f 5

After crash, reconnect with:

    $ sudo ./rawstream -c -C

Note: Frame values >= totalFrames (32) will not trigger a crash.

### Example 3: Android - CPU mode crash recovery (only mode available)
To test crash recovery on Android (CPU mode is always enforced):

    $ adb shell
    # cd /vendor/bin
    # ./rawstream -p -r &
    # ./rawstream -c -f 5

The consumer will exit at frame 5. The producer detects the crash, preserves
resources, and waits for a new consumer:

    # ./rawstream -c

The new consumer connects and streaming continues. Note: The -C flag is optional
on Android since CPU mode is always active.

## Inter-VM (Multi-VM) Communication:

The rawstream application supports inter-VM communication for buffer sharing between
VMs (e.g., Linux VM and Android VM). This requires:
- IPC endpoint name via `-E <endpoint>` flag
- Peer VM ID via `-v <vmID>` flag

The NvSciBuf library automatically selects the IVC (Inter-VM Communication) heap when:
- Peer SOC ID is NV_SCI_BUF_PEER_INFO_SELF_SOCID
- Peer VM ID differs from the current VM's ID

### Example 4: Inter-VM Late Attach (Linux VM 0 <-> Android VM 1, CPU mode)
For inter-VM communication between Linux (VM 0) and Android (VM 1) on the same SOC:

**Linux producer, Android consumer:**

**On Linux side (VM 0):**

    $ sudo ./rawstream -p -C -l -E nvscistream_ivm_0 -v 1

This starts the producer in CPU mode with late attach, using IPC endpoint `nvscistream_ivm_0`,
expecting the consumer from VM ID 1 (Android).

**On Android side (VM 1):**

    $ adb shell "/vendor/bin/rawstream -c -l -E nvscistream_ivm_0 -v 0"

This starts the consumer in late attach mode, using IPC endpoint `nvscistream_ivm_0`,
expecting the producer from VM ID 0 (Linux).

**Reverse direction (Android producer, Linux consumer):**

    On Android: $ adb shell "/vendor/bin/rawstream -p -l -E nvscistream_ivm_0 -v 0"
    On Linux:  $ sudo ./rawstream -c -C -l -E nvscistream_ivm_0 -v 1

**Important Notes:**
- Both sides must use CPU mode (`-C` on Linux; automatic on Android)
- Both sides must use the same IPC endpoint name (`-E nvscistream_ivm_0`)
- Each side specifies the OTHER VM's ID via `-v` flag
- Recommended: Both sides should use late attach mode (`-l`) for inter-VM communication
- Recommended: Start the consumer first, followed by the producer

### Example 5: Inter-VM Crash Recovery (Linux VM 0 producer <-> Android VM 1 consumer, CPU mode)
For crash recovery testing across VMs with Linux as producer and Android as consumer:

**On Linux side (VM 0) - Producer with crash recovery:**

    $ sudo ./rawstream -p -C -r -E nvscistream_ivm_0 -v 1

This starts the producer in CPU mode with crash recovery support, using IPC endpoint
`nvscistream_ivm_0`, expecting consumers from VM ID 1 (Android).

**On Android side (VM 1) - First consumer with crash injection:**

    $ adb shell "/vendor/bin/rawstream -c -f 5 -E nvscistream_ivm_0 -v 0"

This consumer will crash at frame 5. The Linux producer detects the crash, preserves
resources, and waits for a new consumer.

**On Android side (VM 1) - Second consumer (recovery):**

    $ adb shell "/vendor/bin/rawstream -c -E nvscistream_ivm_0 -v 0"

The new consumer connects to the existing producer, and streaming continues from frame 0.

**Reverse direction (Android producer, Linux consumer):**

    On Android (producer): $ adb shell "/vendor/bin/rawstream -p -r -E nvscistream_ivm_0 -v 0"
    On Linux (crash):      $ sudo ./rawstream -c -C -f 5 -E nvscistream_ivm_0 -v 1
    On Linux (recovery):   $ sudo ./rawstream -c -C -E nvscistream_ivm_0 -v 1

**Important Notes for Inter-VM Crash Recovery:**
- Producer must be in crash recovery mode (`-r`), which handles late attach internally
- Consumers (both first and recovery) should NOT use late attach flag (`-l`)
- Both sides must use CPU mode (`-C` on Linux; automatic on Android)
- Both sides must use the same IPC endpoint name (`-E nvscistream_ivm_0`)
- Each side specifies the OTHER VM's ID via `-v` flag
- Recommended: Start the producer first in crash recovery mode

## Command line options:

    -p              Run as producer
    -c              Run as consumer
    -l              Enable late-attach mode
    -r              Enable crash recovery with late-attach (producer only, Linux and Android)
    -f <frame>      Inject simulated crash at frame (consumer only, Linux and Android)
    -C              Force CPU mode instead of CUDA mode (Linux and QNX; ignored on Android where CPU mode is always enforced)
    -E <endpoint>   Specify IPC endpoint name (default: "nvscisync_a_0" for producer, "nvscisync_a_1" for consumer)
    -v <vmID>       Specify peer VM ID (required for inter-VM; default: NV_SCI_BUF_PEER_INFO_SELF_VMID for same-VM operation)
    -e              Query crash injection exit code (test automation, Linux and Android)

**Platform Support Summary:**
- **Linux**: All flags supported; both CUDA and CPU modes available
- **Android**: `-r`, `-f`, `-e`, `-E`, `-v` supported; CPU mode only (CUDA not available)
- **QNX**: Only `-l`, `-C`, `-E`, `-v` supported; no crash recovery; both CUDA and CPU modes available

**IMPORTANT**: Producer and consumer must use the same mode (both CUDA or both CPU).
Mixing modes (e.g., CUDA producer with CPU consumer) will result in sync/buffer
attribute reconciliation failures. Always use matching flags:
    - CUDA mode: ./rawstream -p    and    ./rawstream -c
    - CPU mode:  ./rawstream -p -C and    ./rawstream -c -C
