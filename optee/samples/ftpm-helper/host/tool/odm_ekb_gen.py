#!/usr/bin/env python3

# SPDX-FileCopyrightText: Copyright (c) 2023-2026, NVIDIA CORPORATION & AFFILIATES. All rights reserved.
# SPDX-License-Identifier: BSD-2-Clause

import argparse
import csv
import logging
import os
import sys
import struct
import shutil
from typing import Tuple
from typing import Optional
from io import TextIOWrapper
from cryptography.hazmat.primitives import hmac, hashes
from cryptography.hazmat.primitives.kdf import hkdf
from cryptography.hazmat.backends import default_backend
from lib.common import (encode, kdf, convert_sn_endian, gen_silicon_id_t234,
                         gen_silicon_id_t264, get_device_sn, display_device_sn,
                         run_command, setup_logging)
from lib.ca_signing import SimulatorCA, ca_sign_ek_csrs, ca_sign_sid_csr
from lib.config import load_config
from lib.ek_csr_gen import gen_ek_csr

logger = logging.getLogger(__name__)


SUCCESS = 0
FAILED = 1
cmd_openssl = "openssl"

class Context:
    def __init__(self):
        self.kdk_db: str = ""
        self.verify: bool = False
        self.fh_ftpm_keys: Optional[TextIOWrapper] = None
        self.ca: Optional[SimulatorCA] = None
        self.cfg = None


def gen_ftpm_eps_contents(silicon_id: bytes, sn: bytes) -> Tuple[bytes, bytes]:
    ftpm_seed_origin = kdf(silicon_id, encode("fTPM", False), encode("00", True))
    hm = hmac.HMAC(ftpm_seed_origin, hashes.SHA256(), backend=default_backend())
    hm.update("fTPM".encode(encoding="utf8"))
    ftpm_seed = hm.finalize()

    root_seed_hkdf = hkdf.HKDF(algorithm=hashes.SHA256(), length=64,
                               salt=encode("00", True),
                               info=encode("Root_Seed", False))
    root_seed = root_seed_hkdf.derive(ftpm_seed)

    eps_seed = os.urandom(32)
    eps_hkdf = hkdf.HKDF(algorithm=hashes.SHA256(), length=64, salt=eps_seed, info=sn)
    eps = eps_hkdf.derive(root_seed)
    return eps_seed, eps

def generate_ftpm_ekb_contents(sn: bytes, eps_seed: bytes, online_prov: bool) -> bytes:
    # File format
    # content size | magic id | version major | version minor
    # tag | length | value
    # tag | length | value
    # ......
    # end-tag(\0\0\0\0) | end-tag-len(\0\0\0\0)

    magic_id = b"NVFTPM\0\0"
    version_major = 1
    version_minor = 1
    tag_sn = 1
    tag_eps_seed = 2
    tag_ek_cert_rsa = 3
    tag_ek_cert_ec = 4
    tag_sid_cert = 5
    tag_ek_csr_rsa = 6
    tag_ek_csr_ec = 7

    ek_cert_rsa_file = ek_cert_rsa_template.format(display_device_sn(sn))
    ek_cert_ec_file = ek_cert_ec_template.format(display_device_sn(sn))
    if online_prov:
        sid_cert_file = sid_cert_template.format(display_device_sn(sn))
        ek_csr_rsa_file = ek_csr_rsa_template.format(display_device_sn(sn))
        ek_csr_ec_file = ek_csr_ec_template.format(display_device_sn(sn))

    if not online_prov:
        if not os.path.exists(ek_cert_rsa_file):
            raise Exception("RSA EK certificate can't be found.")
        if not os.path.exists(ek_cert_ec_file):
            raise Exception("EC EK certificate can't be found.")

        with open(ek_cert_rsa_file, "rb") as fd:
            ek_cert_rsa = fd.read()
        with open(ek_cert_ec_file, "rb") as fd:
            ek_cert_ec = fd.read()
    else:
        if not os.path.exists(sid_cert_file):
            raise Exception("Silicon ID certificate can't be found.")
        if not os.path.exists(ek_csr_rsa_file):
            raise Exception("RSA EK CSR can't be found.")
        if not os.path.exists(ek_csr_ec_file):
            raise Exception("EC EK CSR can't be found.")

        with open(sid_cert_file, "rb") as fd:
            sid_cert = fd.read()
        with open(ek_csr_rsa_file, "rb") as fd:
            ek_csr_rsa = fd.read()
        with open(ek_csr_ec_file, "rb") as fd:
            ek_csr_ec = fd.read()

    content_size = 12    # magic ID + version major + version minor
    content_size += 8 + len(sn)
    content_size += 8 + len(eps_seed)
    if not online_prov:
        content_size += 8 + len(ek_cert_rsa)
        content_size += 8 + len(ek_cert_ec)
    else:
        content_size += 8 + len(sid_cert)
        content_size += 8 + len(ek_csr_rsa)
        content_size += 8 + len(ek_csr_ec)
    content_size += 8    # end tag and end tag length

    header_fmt = "<I8sHH"
    entry_fmt = "<II"
    file_blob = struct.pack(header_fmt, content_size, magic_id, version_major, version_minor)
    file_blob += struct.pack(entry_fmt, tag_sn, len(sn)) + sn
    file_blob += struct.pack(entry_fmt, tag_eps_seed, len(eps_seed)) + eps_seed
    if not online_prov:
        file_blob += struct.pack(entry_fmt, tag_ek_cert_rsa, len(ek_cert_rsa)) + ek_cert_rsa
        file_blob += struct.pack(entry_fmt, tag_ek_cert_ec, len(ek_cert_ec)) + ek_cert_ec
    else:
        file_blob += struct.pack(entry_fmt, tag_sid_cert, len(sid_cert)) + sid_cert
        file_blob += struct.pack(entry_fmt, tag_ek_csr_rsa, len(ek_csr_rsa)) + ek_csr_rsa
        file_blob += struct.pack(entry_fmt, tag_ek_csr_ec, len(ek_csr_ec)) + ek_csr_ec
    file_blob += struct.pack("xxxxxxxx")

    return file_blob

def generate_ftpm_keys(sn: bytes, eps: bytes, context: Context) -> bool:
    sn_string = display_device_sn(sn)
    if context.fh_ftpm_keys == None:
        logger.error("Invalid fTPM keys file handle. Device SN: %s", sn_string)
        return False

    ek_cert_rsa_file = ek_cert_rsa_template.format(sn_string)
    ek_cert_ec_file = ek_cert_ec_template.format(sn_string)

    cmd = [cmd_openssl]
    cmd.extend(["x509"])
    cmd.extend(["-inform", "der"])
    cmd.extend(["-in", ek_cert_rsa_file])
    cmd.extend(["-pubkey"])
    cmd.extend(["-noout"])
    rsa_ek_pubkey = run_command(cmd)

    cmd = [cmd_openssl]
    cmd.extend(["x509"])
    cmd.extend(["-inform", "der"])
    cmd.extend(["-in", ek_cert_ec_file])
    cmd.extend(["-pubkey"])
    cmd.extend(["-noout"])
    ec_ek_pubkey = run_command(cmd)

    context.fh_ftpm_keys.write("# device_sn\n")
    context.fh_ftpm_keys.write("{}\n".format(sn_string))
    context.fh_ftpm_keys.write("# eps\n")
    context.fh_ftpm_keys.write("{}\n".format(eps.hex()))
    context.fh_ftpm_keys.write("# rsa_ek_pubkey\n")
    context.fh_ftpm_keys.write(rsa_ek_pubkey)
    context.fh_ftpm_keys.write("# ec_ek_pubkey\n")
    context.fh_ftpm_keys.write(ec_ek_pubkey)
    context.fh_ftpm_keys.write("\n")

    return True

def initialize(kdk_db: str, verify: bool) -> Optional[Context]:
    if kdk_db == None or not os.path.isfile(kdk_db):
        logger.error("The KDK db file cannot be found.")
        return None
    kdk_db_path = os.path.abspath(kdk_db)

    # Set the working directory
    try:
        wd = os.path.dirname(os.path.abspath(__file__))
        os.chdir(wd)
    except Exception as e:
        logger.error("Changing current working directory failed.")
        logger.error("%s", e)
        return None

    if os.path.exists(output_dir) and not os.path.isdir(output_dir):
        logger.error("Creating the output folder %s failed: file exists.", output_dir)
        return None
    if os.path.exists(output_dir):
        logger.debug("Cleaning the output directory %s.", output_dir)
        try:
            shutil.rmtree(output_dir)
        except Exception as e:
            logger.error("Cleaning the output folder %s failed.", output_dir)
            return None

    try:
        os.makedirs(output_dir)
    except Exception as e:
        logger.error("Creating the output folder %s failed.", output_dir)
        return None

    fh_ftpm_keys = None
    if verify:
        try:
            fh_ftpm_keys = open(output_verify_file, 'w', newline='')
        except Exception as e:
            logger.error("Creating the verify output file failed: %s", e)
            return None

    context = Context()
    context.kdk_db = kdk_db_path
    context.verify = verify
    if verify:
        context.fh_ftpm_keys = fh_ftpm_keys
    return context

def handle_rows_in_kdk_and_sid_csr_db(chip: str, row_kdk_db, row_sid_csr_db, online_prov: bool, context):
    try:
        oem_id = int(row_kdk_db[0], 16)
        sn = int(row_kdk_db[1], 16)
    except Exception:
        logger.warning("Illegal oem_id(%s) or sn(%s), ignored.", row_kdk_db[0], row_kdk_db[1])
        return False

    if oem_id.bit_length() > 16:
        logger.warning("oem_id %s must be a 16-bit integer, ignored.", oem_id)
        return False
    if sn.bit_length() > 64:
        logger.warning("sn %s must be a 64-bit integer, ignored.", sn)
        return False

    if online_prov:
        oem_id_from_sid_csr_db = int(row_sid_csr_db[0], 16)
        sn_from_sid_csr_db = int(row_sid_csr_db[1], 16)

        if oem_id != oem_id_from_sid_csr_db or sn != sn_from_sid_csr_db:
            logger.warning("The KDK and Silicon ID CSR database does not match.")
            return False

        device_sid_csr = row_sid_csr_db[2]

    device_kdk = row_kdk_db[2]
    device_sn = get_device_sn(oem_id, sn)

    try:
        if chip == "t234":
            silicon_id = gen_silicon_id_t234(device_kdk, device_sn)
        elif chip == "t264":
            silicon_id = gen_silicon_id_t264(device_kdk, device_sn)
        else:
            raise ValueError("Invalid chip: " + chip)
    except ValueError as e:
        logger.warning("Failed to derive silicon ID for device %s: %s, ignored.",
                       display_device_sn(device_sn), e)
        return False

    ftpm_eps_seed, ftpm_eps = gen_ftpm_eps_contents(silicon_id, device_sn)

    try:
        sn_display = display_device_sn(device_sn)

        if not online_prov:
            # Generate EK CSRs
            gen_ek_csr(sn_display, ftpm_eps.hex(), config=context.cfg)

            # Generate EK certificates by signing the CSRs
            if context.ca is None:
                context.ca = SimulatorCA(config=context.cfg)
                context.ca.initialize(ca_output_dir)
            ca_sign_ek_csrs(sn_display, context.ca, config=context.cfg)
        else:
            # Generate EK CSRs
            gen_ek_csr(sn_display, ftpm_eps.hex(), config=context.cfg)

            # Sign Silicon ID CSR
            if context.ca is None:
                context.ca = SimulatorCA(config=context.cfg)
                context.ca.initialize(ca_output_dir)
            ca_sign_sid_csr(device_sid_csr, sn_display, context.ca, config=context.cfg)
    except Exception as e:
        logger.error("Error processing device %s: %s", display_device_sn(device_sn), e)
        return False

    # Generate EKB DB files for per-device basis.
    #   The content of the EKB DB file:
    #     Offline provision mode:
    #       - SN (Serial Number)
    #       - fTPM EPS Seed
    #       - RSA EK Certificate
    #       - EC EK Certificate
    #     Online provision mode:
    #       - SN (Serial Number)
    #       - fTPM EPS Seed
    #       - Silicon ID Certificate
    #       - RSA EK CSR
    #       - EC EK CSR
    #
    # The EKB DB files will be parsed by oem_ekb_gen.py to generate the final EKB images.
    #
    blob = generate_ftpm_ekb_contents(device_sn, ftpm_eps_seed, online_prov)
    fn_ftpm_ekb = output_file_template.format(display_device_sn(device_sn))
    with open(fn_ftpm_ekb, "wb") as fh_ftpm_ekb:
        fh_ftpm_ekb.write(blob)

    if context.verify:
        generate_ftpm_keys(device_sn, ftpm_eps, context)

    return True

def main() -> int:
    parser = argparse.ArgumentParser(description='The tool used by ODM to generate fTPM SN, EPS Seed and certificates.')
    parser.add_argument('--chip', required=True, type=str, help='The chip type (t234 or t264)')
    parser.add_argument('--config', type=str, default=None, help='Path to YAML configuration file (optional).')
    parser.add_argument('--kdk_db', help='The csv file which contains the KDK list.')
    parser.add_argument("--prov_mode", type=str, default="offline", help="The fTPM provisioning mode (offline or online). The default is offline.")
    parser.add_argument("--silicon_id_csr_db", help="The csv file of the Silicon ID CSRs that is needed when prov_mode is online.")
    parser.add_argument("--verify", action="store_const", const=True, help='Save fTPM keys to verify on a Jetson device.')
    parser.add_argument('-v', '--verbose', action='store_true', help='Enable verbose (DEBUG) logging output.')

    args = parser.parse_args()

    cfg = load_config(args.config)
    setup_logging(cfg, verbose=args.verbose)

    # Apply config to module-level path variables
    global output_dir, output_file_template, output_verify_file
    global ca_output_dir, ek_cert_rsa_template, ek_cert_ec_template
    global sid_cert_template, ftpm_output_dir, ek_csr_rsa_template, ek_csr_ec_template
    output_dir = cfg.paths.odm_output_dir
    output_file_template = output_dir + "/ftpm_eks_{}.img"
    output_verify_file = output_dir + "/ftpm_keys.txt"
    ca_output_dir = cfg.paths.ca_output_dir
    ek_cert_rsa_template = ca_output_dir + "/ek_cert_rsa-{}.der"
    ek_cert_ec_template = ca_output_dir + "/ek_cert_ec-{}.der"
    sid_cert_template = ca_output_dir + "/sid_cert-{}.der"
    ftpm_output_dir = cfg.paths.ftpm_output_dir
    ek_csr_rsa_template = ftpm_output_dir + "/ek_csr_rsa-{}.der"
    ek_csr_ec_template = ftpm_output_dir + "/ek_csr_ec-{}.der"

    if args.chip != "t234" and args.chip != "t264":
        raise ValueError("Invalid chip: " + args.chip)
    chip = args.chip

    if (args.prov_mode == "online" and not args.silicon_id_csr_db):
        parser.print_help()
        return

    context = initialize(args.kdk_db, args.verify)
    if context == None:
        return FAILED
    context.cfg = cfg

    # fh: file handle, cr: csv reader
    if (args.prov_mode == "online"):
        fh_sid_csr_db = open(args.silicon_id_csr_db, 'r', newline='')
        cr_sid_db = csv.reader(fh_sid_csr_db, delimiter=' ', quotechar='|', quoting=csv.QUOTE_MINIMAL)
    else:
        cr_sid_db = ""

    with open(args.kdk_db, mode='r', newline='') as fh_kdk_db:
        cr_kdk_db = csv.reader(fh_kdk_db, delimiter=' ', quotechar='|', quoting=csv.QUOTE_MINIMAL)

        if (args.prov_mode == "online"):
            for row_kdk_db, row_sid_csr_db in zip(cr_kdk_db, cr_sid_db):
                if not handle_rows_in_kdk_and_sid_csr_db(chip, row_kdk_db, row_sid_csr_db, True, context):
                    continue
        else:
            for row_kdk_db in cr_kdk_db:
                if not handle_rows_in_kdk_and_sid_csr_db(chip, row_kdk_db, [], False, context):
                    continue

    if context.fh_ftpm_keys != None:
        context.fh_ftpm_keys.close()
    return SUCCESS


if __name__ == '__main__':
    ret_code = main()
    sys.exit(ret_code)
