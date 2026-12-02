<!-- SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved. -->
<!-- SPDX-License-Identifier: BSD-2-Clause -->

# fTPM Provisioning Tools

Manufacturing tools for generating KDK fuses, EK certificates, and EKB
images used in NVIDIA Jetson fTPM provisioning.

For the complete developer guide on fTPM architecture, provisioning
workflows, and device operations, refer to the official documentation:

1. Go to [Jetson Linux Archive | NVIDIA Developer](https://developer.nvidia.com/embedded/jetson-linux-archive).
2. Select the BSP version matching your platform.
3. Open the **Jetson Linux Developer Guide**.
4. Navigate to **Security** → **Firmware TPM**.

## Prerequisites

Python 3.10+ with the following packages:

```
# asn1crypto and oscrypto must be installed from GitHub ToT
# (the PyPI release versions have known regression issues)
pip3 install git+https://github.com/wbond/asn1crypto.git@master
pip3 install git+https://github.com/wbond/oscrypto.git@master

pip3 install cryptography ecdsa numpy pyaes pycryptodomex pyyaml
```

OpenSSL CLI is required for certificate dump and chain verification.

## CLI Tools

### kdk_gen.py

Generate per-device KDK, Silicon ID key pair, and KDK database.

```
python3 kdk_gen.py --chip {t234|t264} --oem_id 0xNNNN --sn 0xNNNN --num_devices N \
    [--config conf/ftpm_provisioning.yaml] \
    [--preset KDK_FILE] [--fixed]
```

### odm_ekb_gen.py

Generate per-device ODM EKB containing SN, EPS seed, and EK
certificates.

```
python3 odm_ekb_gen.py --chip {t234|t264} --kdk_db KDK_CSV \
    [--config conf/ftpm_provisioning.yaml]
```

### oem_ekb_gen.py

Merge ODM EKB with OEM keys and encrypt into final EKB images.

This tool requires `gen_ekb.py` from the hwkey-agent package. Copy it
into the current directory before running:

```
cp ../../hwkey-agent/host/tool/gen_ekb/gen_ekb.py .
```

```
python3 oem_ekb_gen.py -chip {t234|t264} -in_ftpm_odm_ekb ODM_EKB_DIR \
    [-config conf/ftpm_provisioning.yaml] \
    [-oem_k1_key KEY] [-oem_k2_key KEY] \
    [-oem_kdk1_key KEY] \
    [-in_sym_key KEY] [-in_sym_key2 KEY] [-in_auth_key KEY]
```

## Configuration File

All tools accept an optional `--config` argument pointing to a YAML
configuration file. When omitted, built-in defaults are used (see
`lib/config.py` for default values).

A documented template is provided at `conf/ftpm_provisioning.yaml`.

### Configuration Sections

| Section | Description |
|---------|-------------|
| `paths` | Output directory paths (kdk, odm, oem, ca, ftpm) |
| `ek_csr` | EK CSR subject fields (CN suffix, org, country) and key types |
| `silicon_id_csr` | Silicon ID CSR subject fields |
| `cert_validity` | EK and Silicon ID certificate not-before/not-after dates |
| `tpm_attributes` | TPM manufacturer ID, model, and version for EK CSR SAN |
| `ca` | CA backend type and simulator-specific settings |
| `csv_format` | CSV delimiter and quote character for KDK/pubkey databases |

### TPM Attributes

The `tpm_attributes` section must match the values defined in the fTPM
TA's `VendorInfo.c` (`MANUFACTURER`, `VENDOR_STRING_1..2`,
`FIRMWARE_V1`). Mismatched values will cause EK certificate validation
failures.

## Manufacturer CA Interface

The tools use an abstract `CAInterface` (defined in `lib/ca_signing.py`)
for certificate authority operations. This allows swapping CA backends
without changing the provisioning workflow.

### CAInterface Methods

```python
class CAInterface(ABC):
    def initialize(self, output_path): ...
    def sign_ek_csr(self, ek_csr_der, ek_type, device_sn) -> str: ...
    def sign_sid_csr(self, sid_csr_der, device_sn) -> str: ...
    def verify_cert_chain(self, cert_der_file) -> bool: ...
    def get_ca_cert_pem(self) -> bytes: ...
    def get_root_cert_pem(self) -> bytes: ...
```

### Built-in Implementation

`SimulatorCA` — self-signed test CA with EC P-256 Root CA and RSA-2048
Intermediate CA. Generates the CA chain on first use. Suitable for
development and testing.

### Custom CA Integration

To integrate an HSM-based or remote CA:

1. Subclass `CAInterface` from `lib/ca_signing.py`.
2. Implement all abstract methods.
3. Instantiate your CA class in place of `SimulatorCA` in
   `odm_ekb_gen.py`.

## Library Modules

| Module | Description |
|--------|-------------|
| `lib/common.py` | Shared utilities: KDF, SN handling, encode, run_command |
| `lib/config.py` | Configuration dataclasses and YAML loader |
| `lib/ca_signing.py` | CA interface, SimulatorCA, CSR signing logic |
| `lib/ek_csr_gen.py` | EK CSR generation tool and batch generator |
| `lib/ftpm_ek_csr.py` | EK CSR builder (ASN1/X.509) |
| `lib/ftpm_ek.py` | RSA and EC key generation from DRBG |
| `lib/aes_drbg.py` | AES-256 CTR-DRBG (NIST SP800-90Ar1) |
| `lib/silicon_id_csr.py` | Silicon ID CSR builder |

## Device-Side Scripts

These bash scripts run on-target and require `tpm2-tools`:

| Script | Description |
|--------|-------------|
| `ftpm_device_provision.sh` | Production device provisioning from EKB |
| `ftpm_sim_provisioning_tool.sh` | Simulation mode provisioning for unfused devices |
| `ftpm_offline_provisioning_verify.sh` | Verify offline provisioning against expected keys |
| `ftpm_test_local_attestation.sh` | Local TPM attestation test |
