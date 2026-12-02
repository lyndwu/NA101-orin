#!/usr/bin/env python3

# SPDX-FileCopyrightText: Copyright (c) 2023-2026, NVIDIA CORPORATION & AFFILIATES. All rights reserved.
# SPDX-License-Identifier: BSD-2-Clause

"""
EK CSR generation for fTPM provisioning.

Provides fTPM_EK_CSR_Tool for generating EK key pairs from EPS via DRBG,
and gen_ek_csr() for generating both RSA and EC EK CSRs for a device.
"""

# Required Python modules:
#   python3 -m pip install asn1crypto (version 1.5.1)
#   python3 -m pip install cryptography (version 41.0.1)
#   python3 -m pip install ecdsa (version 1.14.0)
#   python3 -m pip install numpy (version 1.24.4)
#   python3 -m pip install oscrypto (version 1.3.0)
#   python3 -m pip install pyaes (version 1.6.1)
#   python3 -m pip install pycryptodomex (version 3.19.0)

import logging
import os

from ecdsa import NIST256p, NIST384p, NIST521p

logger = logging.getLogger(__name__)
from lib.aes_drbg import AES_DRBG
from lib.ftpm_ek import RSA_Gen_Key, EC_Gen_Key
from lib.ftpm_ek_csr import fTPM_Gen_EK_CSR
from lib.common import run_command
from lib.config import load_config

# TPM EK creation purpose string (ASCII "Primary Object Creation\0")
DRBG_PURPOSE = "5072696d617279204f626a656374204372656174696f6e00"

# TPM EK template name hashes per key type (from ms-tpm-20-ref)
EK_NAME = {
    "rsa2k":  "000b32503929a1287eedaa3e89d932f9b51a6f92abd0fa57721ffa6fc041e04f7498",
    "rsa3k":  "000c097d81ebd9f047f5be9924ed7c7406151a62b27de0a161f804bb318960634a703c884b8b1b9234facc9edf26145f178f",
    "rsa4k":  "000c17a3bf315c1a3b5d546b3ed5526a6cd6cecc34551a695a273343de944c04cfdf1fd2b6c2e738ca64b7b9536b8e0fa479",
    "ecc256": "000b0f1277a2f3f382e7f75db466fac234182a8d62f97dfbaae7b06fdf52bda51467",
    "ecc384": "000c399513d745c4c1155f3a3339d1c34b973052c18af1b15dad0d0111bfc21fbd8b2b4a790136a2f284dcc9ced84469a0f8",
    "ecc521": "000d26fd63d28e1abc750c678969f5e4853be07e27d45a917f97a5dfe282f3ea6e044f0dd29d58808d9f62256d4f0ccecb768af22f22ffa330753f24f4765e2dbf42",
}

# Key type aliases
KEY_TYPE_ALIASES = {
    "rsa": "rsa2k",
    "ecc": "ecc256",
}

VALID_RSA_TYPES = {"rsa", "rsa2k", "rsa3k", "rsa4k"}
VALID_ECC_TYPES = {"ecc", "ecc256", "ecc384", "ecc521"}
VALID_KEY_TYPES = VALID_RSA_TYPES | VALID_ECC_TYPES

# ECC curve mapping
ECC_CURVES = {
    "ecc256": NIST256p,
    "ecc384": NIST384p,
    "ecc521": NIST521p,
}

# RSA key size mapping
RSA_KEY_SIZES = {
    "rsa2k": 2048,
    "rsa3k": 3072,
    "rsa4k": 4096,
}


class fTPM_EK_CSR_Tool:
    """Generate an EK key pair from EPS using DRBG, then build a CSR."""

    def __init__(self, key_type, eps_seed):
        if key_type not in VALID_KEY_TYPES:
            raise ValueError("fTPM_Create_EK: Invalid key type: {}".format(key_type))

        # Normalize aliases
        canonical = KEY_TYPE_ALIASES.get(key_type, key_type)
        self.key_type = canonical
        self.eps = eps_seed
        self.drbg = AES_DRBG(256)

        purpose_hex = bytes.fromhex(DRBG_PURPOSE)
        name_hex = bytes.fromhex(EK_NAME[canonical])
        self.drbg.df_instantiate_seeded(self.eps, purpose_hex, name_hex)

        if canonical in RSA_KEY_SIZES:
            rsa_gen_key = RSA_Gen_Key(RSA_KEY_SIZES[canonical], self.drbg.df_drbg_generate)
            self.ek_priv_key, self.ek_pub_key = rsa_gen_key.generate_key_pair()
        else:
            ec_gen_key = EC_Gen_Key(ECC_CURVES[canonical], self.drbg.df_drbg_generate)
            self.ek_priv_key, self.ek_pub_key = ec_gen_key.gen_ecdsa_keypair_by_extra_random_bits()

    def generate_ek_csr(self, subject_cn, subject_on, subject_Cn, ek_csr_file_name,
                        tpm_manufacturer_id=None, tpm_model=None, tpm_version=None):
        ek_csr = fTPM_Gen_EK_CSR(subject_cn, subject_on, subject_Cn, ek_csr_file_name,
                                  self.ek_priv_key, self.ek_pub_key,
                                  tpm_manufacturer_id=tpm_manufacturer_id,
                                  tpm_model=tpm_model, tpm_version=tpm_version)
        ek_csr.build_csr()


def gen_ek_csr(sn, eps, out_path=None, prefix="ek_csr",
               subject_cn_suffix=None, subject_org=None, subject_country=None,
               rsa_key_type=None, ecc_key_type=None, config=None):
    """Generate RSA and EC EK CSRs for a device.

    Args:
        sn: Device serial number string (e.g., "0001-0000000000000001").
        eps: EPS hex string (128 hex digits = 64 bytes).
        out_path: Output directory for CSR files.
        prefix: File name prefix for CSR files.
        subject_cn_suffix: Suffix for the CSR subject common name.
        subject_org: CSR subject organization name.
        subject_country: CSR subject country name.
        rsa_key_type: RSA key type (rsa, rsa2k, rsa3k, rsa4k).
        ecc_key_type: ECC key type (ecc, ecc256, ecc384, ecc521).
        config: ProvisioningConfig instance. If None, defaults are used.
    """
    if config is None:
        config = load_config()

    out_path = out_path or config.paths.ftpm_output_dir
    subject_cn_suffix = subject_cn_suffix or config.ek_csr.subject_cn_suffix
    subject_org = subject_org or config.ek_csr.subject_org
    subject_country = subject_country or config.ek_csr.subject_country
    rsa_key_type = rsa_key_type or config.ek_csr.rsa_key_type
    ecc_key_type = ecc_key_type or config.ek_csr.ecc_key_type

    os.makedirs(out_path, exist_ok=True)

    eps_bytes = bytes.fromhex(eps)
    if len(eps_bytes) != 64:
        raise ValueError("Error: wrong EPS length {}, expected 64 bytes (128 hex digits).".format(len(eps_bytes)))

    subject_cn = "{}{}".format(sn, subject_cn_suffix)

    tpm_mfr_id = config.tpm_attributes.manufacturer_id
    tpm_model = config.tpm_attributes.model
    tpm_ver = config.tpm_attributes.version

    # Generate RSA EK CSR
    rsa_csr_file = "{}/{}_{}-{}.der".format(out_path, prefix, "rsa", sn)
    logger.info("Generating RSA EK CSR.")
    ftpm_rsa = fTPM_EK_CSR_Tool(rsa_key_type, eps_bytes)
    ftpm_rsa.generate_ek_csr(subject_cn, subject_org, subject_country, rsa_csr_file,
                             tpm_manufacturer_id=tpm_mfr_id, tpm_model=tpm_model, tpm_version=tpm_ver)

    # Generate EC EK CSR
    ec_csr_file = "{}/{}_{}-{}.der".format(out_path, prefix, "ec", sn)
    logger.info("Generating EC EK CSR.")
    ftpm_ec = fTPM_EK_CSR_Tool(ecc_key_type, eps_bytes)
    ftpm_ec.generate_ek_csr(subject_cn, subject_org, subject_country, ec_csr_file,
                            tpm_manufacturer_id=tpm_mfr_id, tpm_model=tpm_model, tpm_version=tpm_ver)

    # Dump CSRs for debug output
    if logger.isEnabledFor(logging.DEBUG):
        logger.debug("RSA EK CSR details:\n%s",
                     run_command(["openssl", "req", "-inform", "DER", "-text", "-noout", "-in", rsa_csr_file]))
        logger.debug("EC EK CSR details:\n%s",
                     run_command(["openssl", "req", "-inform", "DER", "-text", "-noout", "-in", ec_csr_file]))
