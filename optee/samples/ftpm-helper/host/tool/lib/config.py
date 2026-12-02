#!/usr/bin/env python3

# SPDX-FileCopyrightText: Copyright (c) 2026, NVIDIA CORPORATION & AFFILIATES. All rights reserved.
# SPDX-License-Identifier: BSD-2-Clause

"""
Configuration management for fTPM provisioning tools.

Provides dataclass-based configuration with sensible defaults matching
the original hard-coded values. When no config file is specified, all
values use defaults — ensuring backward compatibility.
"""

from dataclasses import dataclass, field
from typing import Optional


@dataclass
class PathsConfig:
    """Output directory paths (relative to tool working directory)."""
    kdk_output_dir: str = "ftpm_kdk"
    odm_output_dir: str = "odm_out"
    oem_output_dir: str = "oem_out"
    ca_output_dir: str = "ca_out"
    ftpm_output_dir: str = "ftpm_out"
    conf_dir: str = "./conf"


@dataclass
class EkCsrConfig:
    """EK CSR subject fields and key type defaults."""
    subject_cn_suffix: str = "_ftpm-ek-cert"
    subject_org: str = "ftpm corp"
    subject_country: str = "US"
    rsa_key_type: str = "rsa2k"
    ecc_key_type: str = "ecc256"


@dataclass
class SiliconIdCsrConfig:
    """Silicon ID CSR subject field defaults."""
    subject_cn: str = "Silicon-ID-ECA"
    subject_org: str = "fTPM Corp"
    subject_country: str = "US"


@dataclass
class CertValidityConfig:
    """Certificate validity periods (ISO 8601 format)."""
    ek_not_before: str = "2023-06-01T00:00:00Z"
    ek_not_after: str = "2033-12-31T23:59:59Z"
    sid_not_before: str = "2023-06-01T00:00:00Z"
    sid_not_after: str = "2050-12-31T23:59:59Z"


@dataclass
class TpmAttributesConfig:
    """TPM attributes for EK CSR Subject Alternative Name."""
    manufacturer_id: str = "id:58595A20"
    model: str = "xCG fTPM"
    version: str = "id:20240125"


@dataclass
class CaSimulatorConfig:
    """Simulator CA-specific settings."""
    root_ca_algorithm: str = "ec"
    root_ca_curve: str = "P-256"
    ica_algorithm: str = "rsa"
    ica_key_bits: int = 2048


@dataclass
class CaConfig:
    """CA backend configuration."""
    backend: str = "simulator"
    simulator: CaSimulatorConfig = field(default_factory=CaSimulatorConfig)


@dataclass
class LoggingConfig:
    """Logging configuration."""
    level: str = "ERROR"


@dataclass
class CsvFormatConfig:
    """CSV format for KDK and pubkey DB files."""
    delimiter: str = " "
    quotechar: str = "|"


@dataclass
class ProvisioningConfig:
    """Top-level provisioning tool configuration."""
    paths: PathsConfig = field(default_factory=PathsConfig)
    ek_csr: EkCsrConfig = field(default_factory=EkCsrConfig)
    silicon_id_csr: SiliconIdCsrConfig = field(default_factory=SiliconIdCsrConfig)
    cert_validity: CertValidityConfig = field(default_factory=CertValidityConfig)
    tpm_attributes: TpmAttributesConfig = field(default_factory=TpmAttributesConfig)
    ca: CaConfig = field(default_factory=CaConfig)
    csv_format: CsvFormatConfig = field(default_factory=CsvFormatConfig)
    logging: LoggingConfig = field(default_factory=LoggingConfig)


def _merge_dict(target, source):
    """Recursively merge source dict into target dataclass fields."""
    for key, value in source.items():
        if hasattr(target, key):
            attr = getattr(target, key)
            if isinstance(value, dict) and hasattr(attr, '__dataclass_fields__'):
                _merge_dict(attr, value)
            else:
                setattr(target, key, value)


def load_config(config_path: Optional[str] = None) -> ProvisioningConfig:
    """Load configuration from a YAML file, falling back to defaults.

    Args:
        config_path: Path to a YAML config file. If None, returns all defaults.

    Returns:
        ProvisioningConfig with values from the file merged over defaults.
    """
    config = ProvisioningConfig()

    if config_path is None:
        return config

    import yaml
    with open(config_path, 'r') as f:
        data = yaml.safe_load(f)

    if data is not None:
        if not isinstance(data, dict):
            raise ValueError("Config root must be a YAML mapping, got {}".format(type(data).__name__))
        _merge_dict(config, data)

    return config
