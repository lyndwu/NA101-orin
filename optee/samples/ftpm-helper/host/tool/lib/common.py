#!/usr/bin/env python3

# SPDX-FileCopyrightText: Copyright (c) 2026, NVIDIA CORPORATION & AFFILIATES. All rights reserved.
# SPDX-License-Identifier: BSD-2-Clause

import logging
import subprocess

logger = logging.getLogger(__name__)


def encode(data: str, is_hex: bool, desc: str = "") -> bytes:
    """Encode a string as hex bytes or ASCII bytes.

    Args:
        data: The string to encode.
        is_hex: If True, interpret data as a hex string. If False, encode as ASCII.
        desc: Optional description for error messages.

    Returns:
        The encoded bytes.

    Raises:
        ValueError: If the data cannot be encoded as specified.
    """
    if is_hex:
        try:
            return bytes.fromhex(data)
        except ValueError as e:
            raise ValueError("Assumed hex=True, but {}:{} is invalid hex!".format(desc, e)) from e
    else:
        try:
            return data.encode("ascii")
        except UnicodeError as e:
            raise ValueError("Assumed hex=False, but {}:{} is invalid ASCII!".format(desc, e)) from e


def kdf(kdk: bytes, label: bytes, context: bytes, L: int = 256, rlen: int = 32, order=None) -> bytes:
    """Derive key from root key using NIST SP800-108 KBKDF-HMAC in Counter Mode.

    Args:
        kdk: Key Derivation Key (input keying material).
        label: Label string for the KDF.
        context: Context string for the KDF.
        L: Desired output length in bits (default 256).
        rlen: Counter length in bits (default 32).
        order: Counter location (default BeforeFixed).

    Returns:
        Derived key bytes.
    """
    from cryptography.hazmat.primitives import hashes
    from cryptography.hazmat.primitives.kdf import kbkdf
    from cryptography.hazmat.backends import default_backend

    if not context:
        context = b"\x00"

    if order is None:
        order = kbkdf.CounterLocation.BeforeFixed

    hkdf = kbkdf.KBKDFHMAC(
        algorithm=hashes.SHA256(),
        mode=kbkdf.Mode.CounterMode,
        length=L // 8,
        rlen=rlen // 8,
        llen=4,
        location=order,
        label=label,
        context=context,
        fixed=None,
        backend=default_backend(),
    )
    return hkdf.derive(kdk)


def convert_sn_endian(sn: bytes) -> bytes:
    """Swap the endianness of the OEM ID portion of a device serial number.

    The device SN is 10 bytes: <oem_id, 2 bytes><sn, 8 bytes>.
    oem_id is stored in fuse "odm_info" in little-endian, so we swap
    the first two bytes to big-endian for key derivation.
    """
    result = bytearray(sn)
    result[0] = sn[1]
    result[1] = sn[0]
    return bytes(result)


def gen_silicon_id_t234(kdk: str, sn: bytes) -> bytes:
    """Derive Silicon ID for T234 chip.

    Key derivation chain: KDK -> NRK -> Silicon ID (with SN as context).
    """
    kdk_nrk = kdf(encode(kdk, True, "KDK"), encode("NRK", False, "Label"), encode("00", True, "Context"))
    silicon_id = kdf(kdk_nrk, encode("ECA_SEED", False, "Label"), convert_sn_endian(sn))
    return silicon_id


def gen_silicon_id_t264(kdk: str, sn: bytes) -> bytes:
    """Derive Silicon ID for T264 chip.

    Key derivation chain: KDK -> STATIC_FMC -> STATIC_RT_TZ -> Silicon ID (with SN as context).
    """
    static_fmc_kdk = kdf(encode(kdk, True, "KDK"), encode("STATIC_FMC", False, "Label"), encode("00", True, "Context"))
    static_rt_kdk = kdf(static_fmc_kdk, encode("STATIC_RT_TZ", False, "Label"), encode("00", True, "Context"))
    silicon_id = kdf(static_rt_kdk, encode("ECA_SEED", False, "Label"), convert_sn_endian(sn))
    return silicon_id


def get_device_sn(oem_id: int, sn: int) -> bytes:
    """Construct a 10-byte device serial number from OEM ID and SN.

    Format: <OEM_ID: 2 bytes big-endian><SN_HIGH: 4 bytes><SN_LOW: 4 bytes>
    """
    device_sn = oem_id.to_bytes(2, "big")
    sn_high = (sn >> 32).to_bytes(4, "big")
    sn_low = (sn & 0xffffffff).to_bytes(4, "big")
    device_sn += sn_high
    device_sn += sn_low
    return device_sn


def display_device_sn(sn) -> str:
    """Format a device SN for display as 'XXXX-XXXXXXXXXXXXXXXX'.

    Args:
        sn: Device SN as bytes or hex string.
    """
    if isinstance(sn, bytes):
        sn_hex = sn.hex()
    else:
        sn_hex = sn
    return "{}-{}".format(sn_hex[:4], sn_hex[4:])


def setup_logging(config=None, verbose=False):
    """Configure the root logger from config, with CLI override.

    Args:
        config: ProvisioningConfig instance (or None for defaults).
        verbose: If True, override level to DEBUG.
    """
    if verbose:
        level_name = "DEBUG"
    elif config is not None:
        log_cfg = getattr(config, 'logging', None)
        if isinstance(log_cfg, str):
            level_name = log_cfg
        elif hasattr(log_cfg, 'level'):
            level_name = log_cfg.level
        else:
            level_name = "ERROR"
    else:
        level_name = "ERROR"

    level = getattr(logging, level_name.upper(), logging.ERROR)
    logging.basicConfig(level=level, format="%(levelname)s: %(message)s", force=True)


def run_command(cmd) -> str:
    """Run an external command and return its stdout.

    Args:
        cmd: Command and arguments as a list of strings.

    Returns:
        The command's stdout as a string.

    Raises:
        ValueError: If the command exits with a non-zero return code.
        OSError: If the command binary cannot be found or executed.
    """
    logger.debug("Running command: %s", " ".join(cmd))

    result = subprocess.run(cmd, stdout=subprocess.PIPE,
                            stderr=subprocess.PIPE, universal_newlines=True)

    if result.returncode != 0:
        logger.error("Command failed (%s): %s", result.returncode, " ".join(cmd))
        logger.error("stdout: %s", result.stdout)
        logger.error("stderr: %s", result.stderr)
        raise ValueError("Running command failed ({}): {}".format(result.returncode, " ".join(cmd)))
    return result.stdout
