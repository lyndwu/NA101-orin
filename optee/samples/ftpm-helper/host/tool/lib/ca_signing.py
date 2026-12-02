#!/usr/bin/env python3

# SPDX-FileCopyrightText: Copyright (c) 2026, NVIDIA CORPORATION & AFFILIATES. All rights reserved.
# SPDX-License-Identifier: BSD-2-Clause

"""
CA interface and SimulatorCA implementation for fTPM provisioning.

Provides an abstract CA interface that can be implemented for different
CA backends (simulator, HSM, remote). The SimulatorCA generates a
self-signed Root CA and Intermediate CA chain, then signs EK and
Silicon ID CSRs.
"""

import datetime
import logging
import os
from abc import ABC, abstractmethod

from asn1crypto import csr, pem, util, x509
from oscrypto import asymmetric, errors

logger = logging.getLogger(__name__)


class CAInterface(ABC):
    """Abstract interface for fTPM manufacturer CA operations.

    Implementations handle CA chain management and CSR signing.
    To integrate a custom CA (e.g., HSM-based or remote), subclass
    this interface and implement all abstract methods.
    """

    @abstractmethod
    def initialize(self, output_path: str) -> None:
        """Initialize the CA. Generate or load CA chain as needed.

        Args:
            output_path: Directory to store CA output artifacts.
        """
        pass

    @abstractmethod
    def sign_ek_csr(self, ek_csr_der: bytes, ek_type: str,
                    device_sn: str) -> str:
        """Sign an EK CSR and return path to the DER-encoded certificate.

        Args:
            ek_csr_der: The EK CSR in DER format (binary).
            ek_type: Key type, "rsa" or "ec".
            device_sn: Device serial number for file naming.

        Returns:
            Path to the output EK certificate file (DER format).
        """
        pass

    @abstractmethod
    def sign_sid_csr(self, sid_csr_der: bytes, device_sn: str) -> str:
        """Sign a Silicon ID CSR and return path to the DER-encoded certificate.

        Args:
            sid_csr_der: The Silicon ID CSR in DER format (binary).
            device_sn: Device serial number for file naming.

        Returns:
            Path to the output Silicon ID certificate file (DER format).
        """
        pass

    @abstractmethod
    def verify_cert_chain(self, cert_der_file: str) -> bool:
        """Verify that a certificate chains back to the CA root.

        Args:
            cert_der_file: Path to the certificate to verify (DER format).

        Returns:
            True if verification passes.
        """
        pass

    @abstractmethod
    def get_ca_cert_pem(self) -> bytes:
        """Return the issuing (intermediate) CA certificate in PEM format."""
        pass

    @abstractmethod
    def get_root_cert_pem(self) -> bytes:
        """Return the root CA certificate in PEM format."""
        pass


# ---------------------------------------------------------------------------
# Shared CSR signing logic (used by SimulatorCA)
# ---------------------------------------------------------------------------

def _verify_csr_signature(loaded_csr, pub_key):
    """Verify that a CSR is self-signed by the embedded public key."""
    sig = loaded_csr['signature'].native
    cri = loaded_csr['certification_request_info']

    if pub_key.algorithm == 'rsa':
        verify_func = asymmetric.rsa_pkcs1v15_verify
    elif pub_key.algorithm == 'ec':
        verify_func = asymmetric.ecdsa_verify
    else:
        raise ValueError("Unsupported CSR public key algorithm: {}".format(pub_key.algorithm))

    try:
        verify_func(pub_key, sig, cri.dump(), "sha256")
    except errors.SignatureError:
        raise ValueError("CSR signature verification failed")


def _sign_csr_to_cert(loaded_csr, ca_cert, ca_priv_key,
                       not_before, not_after, handle_san=False):
    """Sign a CSR and produce a DER-encoded X.509 certificate.

    Args:
        loaded_csr: An asn1crypto CertificationRequest object.
        ca_cert: An asn1crypto x509.Certificate (issuer).
        ca_priv_key: An oscrypto private key for signing.
        not_before: Certificate validity start (datetime).
        not_after: Certificate validity end (datetime).
        handle_san: If True, reconstruct subject_alt_name from CSR
                    (needed for EK certs with TPM manufacturer info).

    Returns:
        DER-encoded certificate bytes.
    """
    cri = loaded_csr['certification_request_info']
    subject = cri['subject']
    pk_info = cri['subject_pk_info']
    ca_key_id = ca_cert.key_identifier_value

    # Build extensions from CSR extension_request attribute
    extensions = None
    for attr in cri['attributes']:
        if attr['type'].native == 'extension_request':
            extensions = attr['values'][0]
            break

    ext_list = []
    for i in range(len(extensions) if extensions else 0):
        if handle_san and extensions[i]['extn_id'].native == "subject_alt_name":
            alt_names = extensions[i]['extn_value'].native
            sub_alt_name = x509.Name.build(
                {
                    "tpm_manufacturer": alt_names[0]['tpm_manufacturer'],
                    "tpm_model": alt_names[0]['tpm_model'],
                    "tpm_version": alt_names[0]['tpm_version']
                }
            )
            extn_value = x509.GeneralNames([
                x509.GeneralName(
                    name="directory_name",
                    value=sub_alt_name,
                )
            ])
        else:
            extn_value = extensions[i]['extn_value'].native

        ext_list.append({
            "extn_id": extensions[i]['extn_id'].native,
            "critical": extensions[i]['critical'].native,
            "extn_value": extn_value
        })

    ext_list.append({
        "extn_id": "authority_key_identifier",
        "extn_value": {"key_identifier": ca_key_id},
    })

    # Signature algorithm
    if ca_priv_key.algorithm == 'rsa':
        sig_algo = "sha256_rsa"
        sign_func = asymmetric.rsa_pkcs1v15_sign
    elif ca_priv_key.algorithm == 'ec':
        sig_algo = "sha256_ecdsa"
        sign_func = asymmetric.ecdsa_sign
    else:
        raise ValueError("Unsupported CA private key algorithm: {}".format(ca_priv_key.algorithm))

    tbs = x509.TbsCertificate(
        {
            "version": "v3",
            "serial_number": util.int_from_bytes(subject.sha1),
            "signature": {"algorithm": sig_algo},
            "issuer": ca_cert.subject,
            "validity": {
                "not_before": x509.UTCTime(not_before),
                "not_after": x509.GeneralizedTime(not_after),
            },
            "subject": subject,
            "subject_public_key_info": pk_info,
            "extensions": ext_list,
        }
    )

    signature = sign_func(ca_priv_key, tbs.dump(), "sha256")

    cert = x509.Certificate(
        {
            "tbs_certificate": tbs,
            "signature_algorithm": {"algorithm": sig_algo},
            "signature_value": signature,
        }
    )

    return cert.dump()


# ---------------------------------------------------------------------------
# SimulatorCA
# ---------------------------------------------------------------------------

def _parse_iso_datetime(s):
    """Parse an ISO 8601 datetime string or datetime object to a timezone-aware datetime.

    Accepts str, datetime.datetime, or datetime.date. Naive datetimes are
    assumed UTC. Other types raise TypeError.
    """
    if isinstance(s, datetime.datetime):
        if s.tzinfo is None:
            return s.replace(tzinfo=datetime.timezone.utc)
        return s
    if isinstance(s, datetime.date):
        return datetime.datetime(s.year, s.month, s.day, tzinfo=datetime.timezone.utc)
    if not isinstance(s, str):
        raise TypeError("Expected str or datetime, got {}".format(type(s).__name__))
    # Handle "2023-06-01T00:00:00Z" format
    s = s.replace("Z", "+00:00")
    return datetime.datetime.fromisoformat(s)


# Default CA chain DN fields (matching conf/ftpm_root_ca_sim.config and ftpm_i_ca_sim.config)
ROOT_CA_DN = {
    "organization_name": "fTPM CA Sim C01",
    "organizational_unit_name": "fTPM Manufacturer CA Sim R01",
    "common_name": "fTPM Sim Root CA",
    "country_name": "US",
}
ICA_DN = {
    "organization_name": "fTPM CA Sim C01",
    "organizational_unit_name": "fTPM Manufacturer CA Sim I01",
    "common_name": "fTPM Sim Intermediate CA",
    "country_name": "US",
}


class SimulatorCA(CAInterface):
    """Self-signed test CA for fTPM provisioning simulation.

    Generates an EC P-256 Root CA and RSA-2048 Intermediate CA,
    then signs EK and Silicon ID CSRs using asn1crypto/oscrypto.
    """

    def __init__(self, config=None):
        """Create a SimulatorCA instance.

        Args:
            config: ProvisioningConfig instance. If None, defaults are loaded.
        """
        if config is None:
            from lib.config import load_config
            config = load_config()
        self._config = config
        self._output_path = ""
        self._root_ca_cert_file = ""
        self._root_ca_priv_key_file = ""
        self._ica_cert_file = ""
        self._ica_priv_key_file = ""
        self._ca_cert = None      # asn1crypto x509.Certificate
        self._ca_priv_key = None   # oscrypto private key

    def initialize(self, output_path: str) -> None:
        self._output_path = output_path
        os.makedirs(output_path, exist_ok=True)

        self._root_ca_cert_file = os.path.join(output_path, "root_ca_test_cert.pem")
        self._root_ca_priv_key_file = os.path.join(output_path, "root_ca_test_priv_key.pem")
        self._ica_cert_file = os.path.join(output_path, "i_ca_test_cert.pem")
        self._ica_priv_key_file = os.path.join(output_path, "i_ca_test_priv_key.pem")

        # Generate CA chain if not already present
        if not (os.path.isfile(self._root_ca_cert_file)
                and os.path.isfile(self._ica_cert_file)
                and os.path.isfile(self._ica_priv_key_file)):
            self._generate_ca_chain()

        # Load ICA cert and private key for signing operations
        self._load_ca_materials()

    def sign_ek_csr(self, ek_csr_der: bytes, ek_type: str,
                    device_sn: str) -> str:
        loaded_csr = csr.CertificationRequest.load(ek_csr_der)
        pub_key = asymmetric.load_public_key(loaded_csr['certification_request_info']['subject_pk_info'])
        _verify_csr_signature(loaded_csr, pub_key)

        cert_der = _sign_csr_to_cert(
            loaded_csr, self._ca_cert, self._ca_priv_key,
            not_before=_parse_iso_datetime(self._config.cert_validity.ek_not_before),
            not_after=_parse_iso_datetime(self._config.cert_validity.ek_not_after),
            handle_san=True,
        )

        cert_file = os.path.join(self._output_path,
                                 "ek_cert_{}-{}.der".format(ek_type, device_sn))
        with open(cert_file, "wb") as f:
            f.write(cert_der)

        logger.info("EK %s certificate generated: %s", ek_type.upper(), cert_file)
        return cert_file

    def sign_sid_csr(self, sid_csr_der: bytes, device_sn: str) -> str:
        loaded_csr = csr.CertificationRequest.load(sid_csr_der)
        pub_key = asymmetric.load_public_key(loaded_csr['certification_request_info']['subject_pk_info'])
        _verify_csr_signature(loaded_csr, pub_key)

        cert_der = _sign_csr_to_cert(
            loaded_csr, self._ca_cert, self._ca_priv_key,
            not_before=_parse_iso_datetime(self._config.cert_validity.sid_not_before),
            not_after=_parse_iso_datetime(self._config.cert_validity.sid_not_after),
            handle_san=False,
        )

        cert_file = os.path.join(self._output_path,
                                 "sid_cert-{}.der".format(device_sn))
        with open(cert_file, "wb") as f:
            f.write(cert_der)

        logger.info("Silicon ID certificate generated: %s", cert_file)
        return cert_file

    def verify_cert_chain(self, cert_der_file: str) -> bool:
        from lib.common import run_command
        # Convert DER to PEM for openssl verify
        temp_pem = cert_der_file + ".pem"
        try:
            run_command(["openssl", "x509", "-inform", "DER", "-outform", "PEM",
                         "-in", cert_der_file, "-out", temp_pem])
            run_command(["openssl", "verify", "-CAfile", self._root_ca_cert_file,
                         "-untrusted", self._ica_cert_file, "-show_chain", temp_pem])
            return True
        except (ValueError, FileNotFoundError):
            return False
        finally:
            if os.path.exists(temp_pem):
                os.remove(temp_pem)

    def get_ca_cert_pem(self) -> bytes:
        with open(self._ica_cert_file, "rb") as f:
            return f.read()

    def get_root_cert_pem(self) -> bytes:
        with open(self._root_ca_cert_file, "rb") as f:
            return f.read()

    # -------------------------------------------------------------------
    # Private helpers
    # -------------------------------------------------------------------

    def _load_ca_materials(self):
        """Load ICA certificate and private key for signing."""
        with open(self._ica_cert_file, "rb") as f:
            ca_cert_data = f.read()
        if pem.detect(ca_cert_data):
            _, _, ca_cert_der = pem.unarmor(ca_cert_data)
        else:
            ca_cert_der = ca_cert_data
        self._ca_cert = x509.Certificate.load(ca_cert_der)

        with open(self._ica_priv_key_file, "rb") as f:
            self._ca_priv_key = asymmetric.load_private_key(f.read())

    def _generate_ca_chain(self):
        """Generate a self-signed Root CA (EC P-256) and ICA (RSA-2048).

        Replaces the gen_simulation_ca() bash function that used openssl CLI.
        Uses the cryptography library directly for key and cert generation.
        """
        from cryptography import x509 as cx509
        from cryptography.hazmat.primitives import hashes, serialization
        from cryptography.hazmat.primitives.asymmetric import ec, rsa
        from cryptography.x509.oid import NameOID

        logger.info("Creating self-signed Root CA Certificate.")

        # Root CA: EC P-256
        root_key = ec.generate_private_key(ec.SECP256R1())
        root_subject = cx509.Name([
            cx509.NameAttribute(NameOID.ORGANIZATION_NAME, ROOT_CA_DN["organization_name"]),
            cx509.NameAttribute(NameOID.ORGANIZATIONAL_UNIT_NAME, ROOT_CA_DN["organizational_unit_name"]),
            cx509.NameAttribute(NameOID.COMMON_NAME, ROOT_CA_DN["common_name"]),
            cx509.NameAttribute(NameOID.COUNTRY_NAME, ROOT_CA_DN["country_name"]),
        ])

        root_cert = (
            cx509.CertificateBuilder()
            .subject_name(root_subject)
            .issuer_name(root_subject)
            .public_key(root_key.public_key())
            .serial_number(cx509.random_serial_number())
            .not_valid_before(datetime.datetime.now(datetime.timezone.utc))
            .not_valid_after(datetime.datetime.now(datetime.timezone.utc) + datetime.timedelta(days=365))
            .add_extension(cx509.BasicConstraints(ca=True, path_length=None), critical=True)
            .add_extension(cx509.KeyUsage(
                key_cert_sign=True, crl_sign=True,
                digital_signature=False, content_commitment=False,
                key_encipherment=False, data_encipherment=False,
                key_agreement=False, encipher_only=False, decipher_only=False,
            ), critical=True)
            .add_extension(cx509.SubjectKeyIdentifier.from_public_key(root_key.public_key()), critical=False)
            .sign(root_key, hashes.SHA256())
        )

        # Save root CA
        with open(self._root_ca_priv_key_file, "wb") as f:
            f.write(root_key.private_bytes(
                serialization.Encoding.PEM,
                serialization.PrivateFormat.TraditionalOpenSSL,
                serialization.NoEncryption(),
            ))
        with open(self._root_ca_cert_file, "wb") as f:
            f.write(root_cert.public_bytes(serialization.Encoding.PEM))

        # Save root CA text dump
        root_cert_txt = os.path.join(self._output_path, "root_ca_test_cert.txt")
        with open(root_cert_txt, "w") as f:
            from lib.common import run_command
            txt = run_command(["openssl", "x509", "-inform", "PEM",
                               "-in", self._root_ca_cert_file, "-text", "-noout"])
            f.write(txt)

        logger.info("Creating Intermediate CA Certificate.")

        # ICA: RSA-2048
        ica_key = rsa.generate_private_key(public_exponent=65537, key_size=2048)
        ica_subject = cx509.Name([
            cx509.NameAttribute(NameOID.ORGANIZATION_NAME, ICA_DN["organization_name"]),
            cx509.NameAttribute(NameOID.ORGANIZATIONAL_UNIT_NAME, ICA_DN["organizational_unit_name"]),
            cx509.NameAttribute(NameOID.COMMON_NAME, ICA_DN["common_name"]),
            cx509.NameAttribute(NameOID.COUNTRY_NAME, ICA_DN["country_name"]),
        ])

        ica_cert = (
            cx509.CertificateBuilder()
            .subject_name(ica_subject)
            .issuer_name(root_cert.subject)
            .public_key(ica_key.public_key())
            .serial_number(cx509.random_serial_number())
            .not_valid_before(datetime.datetime.now(datetime.timezone.utc))
            .not_valid_after(datetime.datetime.now(datetime.timezone.utc) + datetime.timedelta(days=365))
            .add_extension(cx509.BasicConstraints(ca=True, path_length=None), critical=True)
            .add_extension(cx509.KeyUsage(
                key_cert_sign=True, crl_sign=True,
                digital_signature=False, content_commitment=False,
                key_encipherment=False, data_encipherment=False,
                key_agreement=False, encipher_only=False, decipher_only=False,
            ), critical=True)
            .add_extension(cx509.SubjectKeyIdentifier.from_public_key(ica_key.public_key()), critical=False)
            .add_extension(cx509.AuthorityKeyIdentifier.from_issuer_public_key(root_key.public_key()), critical=False)
            .sign(root_key, hashes.SHA256())
        )

        # Save ICA
        with open(self._ica_priv_key_file, "wb") as f:
            f.write(ica_key.private_bytes(
                serialization.Encoding.PEM,
                serialization.PrivateFormat.TraditionalOpenSSL,
                serialization.NoEncryption(),
            ))
        with open(self._ica_cert_file, "wb") as f:
            f.write(ica_cert.public_bytes(serialization.Encoding.PEM))

        # Save ICA text dump
        ica_cert_txt = os.path.join(self._output_path, "i_ca_test_cert.txt")
        with open(ica_cert_txt, "w") as f:
            from lib.common import run_command
            txt = run_command(["openssl", "x509", "-inform", "PEM",
                               "-in", self._ica_cert_file, "-text", "-noout"])
            f.write(txt)

        logger.info("Verifying the CA Certificates.")
        from lib.common import run_command
        run_command(["openssl", "verify", "-CAfile",
                     self._root_ca_cert_file, self._ica_cert_file])


# ---------------------------------------------------------------------------
# High-level CA operations (used by odm_ekb_gen.py)
# ---------------------------------------------------------------------------

def ca_sign_ek_csrs(sn, ca, ftpm_out_path=None, config=None):
    """Sign both RSA and EC EK CSRs for a device using the provided CA.

    Args:
        sn: Device serial number string.
        ca: An initialized CAInterface instance.
        ftpm_out_path: Directory containing the EK CSR files.
        config: ProvisioningConfig instance. If None, defaults are used.
    """
    if config is None:
        from lib.config import load_config
        config = load_config()

    ftpm_out_path = ftpm_out_path or config.paths.ftpm_output_dir

    for ek_type in ("ec", "rsa"):
        csr_file = "{}/ek_csr_{}-{}.der".format(ftpm_out_path, ek_type, sn)
        if not os.path.isfile(csr_file):
            raise FileNotFoundError("EK CSR not found: {}".format(csr_file))

        logger.info("Signing EK CSR: %s", csr_file)
        with open(csr_file, "rb") as f:
            csr_der = f.read()

        cert_file = ca.sign_ek_csr(csr_der, ek_type, sn)

        logger.info("EK CSR verification passed.")
        logger.info("EK certificate generation complete.")

        if logger.isEnabledFor(logging.DEBUG):
            from lib.common import run_command
            logger.debug("EK certificate details:\n%s",
                         run_command(["openssl", "x509", "-inform", "DER", "-text", "-noout", "-in", cert_file]))

        logger.info("Verifying EK certificate chain: %s", cert_file)
        if not ca.verify_cert_chain(cert_file):
            raise ValueError("EK {} certificate chain verification failed for device {}".format(ek_type, sn))


def ca_sign_sid_csr(sid_csr_hex, sn, ca, config=None):
    """Sign a Silicon ID CSR using the provided CA.

    Args:
        sid_csr_hex: The Silicon ID CSR as a hex string (DER format).
        sn: Device serial number string.
        ca: An initialized CAInterface instance.
        config: ProvisioningConfig instance. If None, defaults are used.
    """
    if config is None:
        from lib.config import load_config
        config = load_config()

    sid_csr_der = bytes.fromhex(sid_csr_hex)

    logger.info("Signing Silicon ID CSR.")
    cert_file = ca.sign_sid_csr(sid_csr_der, sn)

    logger.info("Silicon ID CSR verification passed.")
    logger.info("Silicon ID certificate generation complete.")

    if logger.isEnabledFor(logging.DEBUG):
        from lib.common import run_command
        logger.debug("Silicon ID certificate details:\n%s",
                     run_command(["openssl", "x509", "-inform", "DER", "-text", "-noout", "-in", cert_file]))

    logger.info("Verifying Silicon ID certificate chain: %s", cert_file)
    if not ca.verify_cert_chain(cert_file):
        raise ValueError("Silicon ID certificate chain verification failed for device {}".format(sn))
