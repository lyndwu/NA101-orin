SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
SPDX-License-Identifier: BSD-3-Clause

# TPM Dispatcher TA

## Overview

The TPM Dispatcher TA implements "Solution B" from the NVIDIA Jetson Discrete TPM
Integration design document. It provides a unified TPM interface that routes
commands to either the firmware TPM (fTPM) or discrete TPM (DTPM) backend.

## Architecture

```
+------------------+     +------------------+
|   UEFI / Linux   |     |   Test CA        |
|   (Non-Secure)   |     | (nvtpm-dispatcher|
+--------+---------+     |     -test)       |
         |               +--------+---------+
         |                        |
         v                        |
+--------+---------+              |
|  TPM Dispatcher  |<-------------+
|  TA (bc50d971)   |
+--------+---------+
         |
    +----+----+
    |         |
    v         v
+-------+ +-------+
| fTPM  | | DTPM  |
|  TA   | |  PTA  |
+-------+ +-------+
```

## UUID Strategy

The TPM Dispatcher uses the **original fTPM TA UUID** (`bc50d971-d4c9-42c4-82cb-343fb7f37896`)
to provide a drop-in replacement. This allows existing Non-Secure World code
(UEFI, Linux) to work without modification.

When DTPM is available, the Dispatcher routes commands to it. Otherwise, it
falls back to fTPM (which is rebuilt with an internal UUID `a5a64171-...`).

## Routing Policy

1. On first TPM command, attempt to initialize DTPM
2. If DTPM responds successfully, lock to DTPM backend
3. If DTPM is not available, fall back to fTPM and lock
4. Once locked, the backend cannot be changed until reboot

## Components

### TA (Trusted Application)
- `ta/tpm_dispatcher_ta.c` - Main TA implementation
- `ta/include/tpm_dispatcher_ta.h` - Header with UUIDs and command definitions
- `ta/user_ta_header_defines.h` - TA properties
- `ta/Makefile` - Build configuration
- `ta/sub.mk` - Source file list

### Host (Client Application)
- `host/tpm_dispatcher_ca.c` - Test application
- `host/Makefile` - Build configuration

## Building

The TPM Dispatcher is built as part of the OP-TEE sample apps:

```bash
# Build all sample apps including TPM Dispatcher
make -C optee/apps/samples \
    CROSS_COMPILE=aarch64-none-linux-gnu- \
    TA_DEV_KIT_DIR=/path/to/ta-dev-kit \
    OPTEE_CLIENT_EXPORT=/path/to/optee-client \
    O=/path/to/output
```

Or build individually:

```bash
cd optee/apps/samples/tpm-dispatcher
make \
    CROSS_COMPILE=aarch64-none-linux-gnu- \
    TA_DEV_KIT_DIR=/path/to/ta-dev-kit \
    OPTEE_CLIENT_EXPORT=/path/to/optee-client \
    O=/path/to/output
```

## Testing

### Prerequisites

**Important**: Before running the test application, you must unload the Linux TPM
kernel modules. The kernel TPM driver holds a session to the TPM TA which prevents
other clients from opening sessions.

```bash
# Check if TPM modules are loaded
lsmod | grep tpm

# Unload TPM kernel module (run as root)
sudo rmmod tpm_ftpm_tee 2>/dev/null

# Verify modules are unloaded
lsmod | grep tpm
# (should show no output)
```

If the TPM modules are not unloaded, you will see errors like:
- `Failed to open session: 0xffff0008` (TEEC_ERROR_ACCESS_CONFLICT)
- `Failed to open session: 0xffff0005` (TEEC_ERROR_ACCESS_DENIED)

### Running Standard Tests

```bash
# Show backend info
nvtpm-dispatcher-test --info

# Run full test suite
nvtpm-dispatcher-test

# Force fTPM backend and test (debug builds only)
nvtpm-dispatcher-test --force-ftpm

# Verbose output
nvtpm-dispatcher-test --verbose
```

### Integration Tests (Hardware Debugging)

For step-by-step DTPM hardware integration validation:

```bash
# Run integration tests with default SPI1/CS1
nvtpm-dispatcher-test --integration

# Run integration tests with specific SPI instance and chip select
nvtpm-dispatcher-test --integration --spi 3 --cs 1

# Integration tests with verbose output
nvtpm-dispatcher-test --integration --verbose
```

Integration tests validate each layer independently:
- **Step 1**: TEE Framework - Verify TEE driver works
- **Step 2**: PTA Load - Verify DTPM PTA is compiled and loaded
- **Step 3**: Whitelist - Test SPI/CS parameter validation
- **Step 4**: SPI Init - Test SPI driver initialization
- **Step 5**: TIS Protocol - Test TPM register access via SPI
- **Step 6**: Self-Test - Execute TPM2_SelfTest command
- **Step 7**: GetRandom - Full bidirectional data path test

This mode is useful when bringing up new hardware to identify exactly which
layer is causing integration issues.

## Command Interface

Commands are organized into two groups:
- **fTPM-compatible (0x0000-0x00FF)**: Match original fTPM TA interface for drop-in replacement
- **Dispatcher-specific (0x1000+)**: TPM Dispatcher extensions

| Command | ID | Description |
|---------|---:|-------------|
| SUBMIT | 0x0000 | Submit TPM command to active backend (fTPM-compatible) |
| EMULATE_PPI | 0x0001 | Physical Presence Interface emulation (fTPM-compatible, fTPM backend only) |
| GET_INFO | 0x1000 | Get backend status and device info |
| FORCE_BACKEND | 0x1001 | Force specific backend (debug only) |

**Note**: `EMULATE_PPI` is forwarded to the fTPM backend. If DTPM is active, it returns
`TEE_ERROR_NOT_SUPPORTED` since discrete TPMs have hardware physical presence mechanisms.

## Security Considerations

1. **Backend Lock**: Once a backend is selected, it cannot be changed
2. **No Backend Switching**: Prevents confusion attacks
3. **Input Validation**: All parameters validated before processing
4. **Single Instance**: Only one TPM Dispatcher instance runs at a time

## Related Components

- `optee_os/core/pta/tegra/dtpm/` - DTPM PTA (Discrete TPM PTA)
- `optee_os/core/drivers/tegra/common/tpm/` - TPM TIS SPI layer
- `optee_os/core/drivers/tegra/common/` - SPI driver
