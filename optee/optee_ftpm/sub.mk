# SPDX-FileCopyrightText: Copyright (c) 2025-2026 NVIDIA Corporation & AFFILIATES. All rights reserved.
# SPDX-License-Identifier: BSD-2-Clause

CFG_FTPM_EMULATE_PPI ?= n
CFG_FTPM_TA_TEE_STORAGE_ID ?= TEE_STORAGE_PRIVATE

#
# Support for TPM Dispatcher builds where fTPM needs an internal UUID.
# When CFG_FTPM_USE_INTERNAL_UUID=y is set, the fTPM will use a different
# UUID (a5a64171-...) instead of the default (bc50d971-...).
# This allows the TPM Dispatcher TA to use the original fTPM UUID.
#
ifeq ($(CFG_FTPM_USE_INTERNAL_UUID),y)
FTPM_INTERNAL_UUID := { 0xa5a64171, 0xc3b9, 0x4c4d, \
    { 0x92, 0xca, 0x5e, 0x8b, 0x5a, 0x8f, 0x1d, 0x7e } }
cppflags-y += -DCFG_FTPM_INTERNAL_UUID='$(FTPM_INTERNAL_UUID)'
endif

#
# The fTPM needs to overwrite some of the header files used in the
# reference implementation. The search order GCC uses is dependent on the
# order the '-I/include/path' arguments are passed in. This is depended on
# the optee_os build system which makes it brittle. Force including these
# files here will make sure the correct files are used first.
#

#cppflags-y += -include reference/include/VendorString.h
#cppflags-y += -include platform/include/Platform.h

cppflags-y += -DSYM_LIB=Mbedtls -DHASH_LIB=Mbedtls -DBN_MATH_LIB=Mbedtls -DMATH_LIB=TpmBigNum
cppflags-y += -DALG_CAMELLIA=ALG_NO -DALG_KDF2=ALG_NO
cppflags-y += -D_ARM_ -DFAIL_TRACE=NO -DTHIRTY_TWO_BIT
cppflags-y += -DGCC -DSIMULATION=NO -DVTPM
cppflags-y += -DRSA_INSTRUMENT=NO
cppflags-y += -DCERTIFYX509_DEBUG=NO
ifeq ($(CFG_TA_DEBUG),y)
cppflags-y += -DCOMPILER_CHECKS=YES -DfTPMDebug -DRUNTIME_SIZE_CHECKS
cppflags-y += -DLIBRARY_COMPATIBILITY_CHECK=YES
cppflags-y += -DTRACE_LEVEL=$(CFG_TEE_TA_LOG_LEVEL)
else
cppflags-y += -DCOMPILER_CHECKS=NO -DRUNTIME_SIZE_CHECKS=NO
cppflags-y += -DLIBRARY_COMPATIBILITY_CHECK=NO
endif

global-incdirs-y += include
global-incdirs-y += reference/include
global-incdirs-y += platform/include

global-incdirs_ext-y += $(CFG_MS_TPM_20_REF)/TPMCmd/Platform/include
global-incdirs_ext-y += $(CFG_MS_TPM_20_REF)/TPMCmd/Platform/include/prototypes
global-incdirs_ext-y += $(CFG_MS_TPM_20_REF)/TPMCmd/tpm/include
global-incdirs_ext-y += $(CFG_MS_TPM_20_REF)/TPMCmd/tpm/include/platform_interface
global-incdirs_ext-y += $(CFG_MS_TPM_20_REF)/TPMCmd/tpm/include/platform_interface/prototypes
global-incdirs_ext-y += $(CFG_MS_TPM_20_REF)/TPMCmd/tpm/include/private
global-incdirs_ext-y += $(CFG_MS_TPM_20_REF)/TPMCmd/tpm/include/private/prototypes
global-incdirs_ext-y += $(CFG_MS_TPM_20_REF)/TPMCmd/tpm/include/tpm_public
global-incdirs_ext-y += $(CFG_MS_TPM_20_REF)/TPMCmd/tpm/include/tpm_public/prototypes
global-incdirs_ext-y += $(CFG_MS_TPM_20_REF)/TPMCmd/tpm/cryptolibs/common/include
global-incdirs_ext-y += $(CFG_MS_TPM_20_REF)/TPMCmd/tpm/cryptolibs/TpmBigNum/include
global-incdirs_ext-y += $(CFG_MS_TPM_20_REF)/TPMCmd/TpmConfiguration

cflags-y += -Wno-cast-align
cflags-y += -Wno-implicit-fallthrough
cflags-y += -Wno-cast-function-type
cflags-y += -Wno-suggest-attribute=noreturn
cflags-y += -Wno-switch-default
cflags-y += -Wno-redundant-decls
cflags-y += -Wno-strict-prototypes
cflags-y += -Wno-undef
cflags-y += -Wno-strict-aliasing
cflags-y += -Wstack-protector

cflags-platform/NVMem.c-y += -Wno-shadow
cflags-platform/NVMem.c-y += -Wno-incompatible-pointer-types
cflags-platform/NVMem.c-y += -Wno-declaration-after-statement
cflags-platform/NVMem.c-y += -Wno-old-style-definition
cflags-platform/NVMem.c-y += -Wno-nested-externs
cflags-platform/NVMem.c-y += -Wno-implicit-function-declaration
cflags-platform/NVMem.c-y += -Wno-missing-declarations
cflags-platform/NVMem.c-y += -Wno-missing-prototypes
cflags-platform/NvAdmin.c-y += -Wno-old-style-definition
cflags-platform/NvAdmin.c-y += -Wno-nested-externs
cflags-platform/NvAdmin.c-y += -Wno-implicit-function-declaration
cflags-platform/NvAdmin.c-y += -Wno-missing-prototypes
cflags-platform/Clock.c-y += -Wno-unused-variable
cflags-fTPM.c-y += -Wno-nested-externs
cflags-fTPM.c-y += -Wno-implicit-function-declaration
cflags-fTPM.c-y += -Wno-unused-variable
cflags-fTPM.c-y += -Wno-incompatible-pointer-types
cflags-fTPM.c-y += -Wno-pointer-arith
cflags-fTPM.c-y += -Wno-format-truncation
cflags-platform/EPS.c-y += -Wno-nested-externs
cflags-platform/EPS.c-y += -Wno-implicit-function-declaration
cflags-platform/AdminPPI.c-y += -Wno-missing-declarations
cflags-platform/AdminPPI.c-y += -Wno-missing-prototypes
cflags-platform/AdminPPI.c-y += -Wno-unknown-pragmas
cflags-platform/PlatformACT.c-y += -Wno-missing-declarations
cflags-platform/PlatformACT.c-y += -Wno-missing-prototypes
cflags-platform/fTPM_helpers.c-y += -Wno-missing-declarations
cflags-platform/fTPM_helpers.c-y += -Wno-missing-prototypes
cflags-platform/fTPM_event_log.c-y += -Wno-incompatible-pointer-types
cflags-platform/EventLogPrint.c-y += -Wno-pointer-arith
cflags-platform/EventLogPrint.c-y += -Wno-format-truncation
cflags-platform/EventLogPrint.c-y += -Wno-restrict

cppflags-y += -DCFG_FTPM_TA_TEE_STORAGE_ID=$(CFG_FTPM_TA_TEE_STORAGE_ID)

srcs-y += platform/AdminPPI.c
srcs-y += platform/Cancel.c
srcs-y += platform/Clock.c
srcs-y += platform/Entropy.c
srcs-y += platform/EPS.c
srcs-y += platform/ExtraData.c
srcs-y += platform/fTPM_helpers.c
srcs-y += platform/LocalityPlat.c
srcs-y += platform/NvAdmin.c
srcs-y += platform/NVMem.c
srcs-y += platform/PlatformACT.c
srcs-y += platform/PlatformData.c
srcs-y += platform/PlatformPcr.c
srcs-y += platform/PowerPlat.c
srcs-y += platform/PPPlat.c
srcs-y += platform/RunCommand.c
srcs-y += platform/Unique.c
srcs-y += platform/VendorInfo.c
srcs-y += platform/NVVirtual.c

srcs-y += fTPM.c

ifeq ($(CFG_TA_MEASURED_BOOT),y)
CFG_TA_EVENT_LOG_SIZE ?= 1024
# Support for Trusted Firmware Measured Boot.
srcs-y += platform/fTPM_event_log.c
srcs-y += platform/EventLogPrint.c
cppflags-y += -DEVENT_LOG_SIZE=$(CFG_TA_EVENT_LOG_SIZE)
cppflags-y += -DMEASURED_BOOT
endif

ifeq ($(CFG_USE_PLATFORM_EPS),y)
cflags-y += -DUSE_PLATFORM_EPS=YES
endif

ifeq ($(CFG_TA_DEBUG),y)
cflags-y += -DfTPMDebug=1
cflags-y += -DDBG=1
cflags-y += -DDEBUG
endif

# This links to the LTC ECC functions from the OPTEE OS.
# The under laying of the ECC functions are the MP wrappers that are provided by MbedTLS MPI.
# See mbedtls/Mbedtls_mpi_Ltc_desc.c

LTC_ROOT := $(OPTEE_OS_DIR)/core/lib/libtomcrypt/src/

USER_CUSTOM_INCLUDES = -include Mbedtls/ltc_user_custom.h

cflags-y += -DARGTYPE=4 -DLTC_MAX_ECC=521 $(USER_CUSTOM_INCLUDES)

global-incdirs_ext-y += $(LTC_ROOT)/headers

srcs-y += $(LTC_ROOT)/math/multi.c
srcs-y += $(LTC_ROOT)/pk/ecc/ltc_ecc_is_point_at_infinity.c
srcs-y += $(LTC_ROOT)/pk/ecc/ltc_ecc_map.c
srcs-y += $(LTC_ROOT)/pk/ecc/ltc_ecc_mul2add.c
srcs-y += $(LTC_ROOT)/pk/ecc/ltc_ecc_mulmod_timing.c
srcs-y += $(LTC_ROOT)/pk/ecc/ltc_ecc_points.c
srcs-y += $(LTC_ROOT)/pk/ecc/ltc_ecc_projective_add_point.c
srcs-y += $(LTC_ROOT)/pk/ecc/ltc_ecc_projective_dbl_point.c

srcs-y += Mbedtls/BnToMbedtlsMath.c
srcs-y += Mbedtls/Mbedtls_mpi_Ltc_desc.c
srcs-y += Mbedtls/BnToMbedtlsSupport.c

TPM_CRYPTO_LIB_ROOT := $(CFG_MS_TPM_20_REF)/TPMCmd/tpm/cryptolibs
srcs-y += $(TPM_CRYPTO_LIB_ROOT)/TpmBigNum/BnConvert.c
srcs-y += $(TPM_CRYPTO_LIB_ROOT)/TpmBigNum/BnEccConstants.c
srcs-y += $(TPM_CRYPTO_LIB_ROOT)/TpmBigNum/BnMath.c
srcs-y += $(TPM_CRYPTO_LIB_ROOT)/TpmBigNum/BnMemory.c
srcs-y += $(TPM_CRYPTO_LIB_ROOT)/TpmBigNum/BnUtil.c
srcs-y += $(TPM_CRYPTO_LIB_ROOT)/TpmBigNum/TpmBigNumThunks.c

TPM_ROOT := $(CFG_MS_TPM_20_REF)/TPMCmd/tpm/src/
srcs-y += $(TPM_ROOT)/command/Asymmetric/ECC_Decrypt.c
srcs-y += $(TPM_ROOT)/command/Asymmetric/ECC_Encrypt.c
srcs-y += $(TPM_ROOT)/command/Asymmetric/ECC_Parameters.c
srcs-y += $(TPM_ROOT)/command/Asymmetric/ECDH_KeyGen.c
srcs-y += $(TPM_ROOT)/command/Asymmetric/ECDH_ZGen.c
srcs-y += $(TPM_ROOT)/command/Asymmetric/EC_Ephemeral.c
srcs-y += $(TPM_ROOT)/command/Asymmetric/RSA_Decrypt.c
srcs-y += $(TPM_ROOT)/command/Asymmetric/RSA_Encrypt.c
srcs-y += $(TPM_ROOT)/command/Asymmetric/ZGen_2Phase.c
srcs-y += $(TPM_ROOT)/command/AttachedComponent/AC_GetCapability.c
srcs-y += $(TPM_ROOT)/command/AttachedComponent/AC_Send.c
srcs-y += $(TPM_ROOT)/command/AttachedComponent/AC_spt.c
srcs-y += $(TPM_ROOT)/command/AttachedComponent/Policy_AC_SendSelect.c
srcs-y += $(TPM_ROOT)/command/Attestation/Attest_spt.c
srcs-y += $(TPM_ROOT)/command/Attestation/Certify.c
srcs-y += $(TPM_ROOT)/command/Attestation/CertifyCreation.c
srcs-y += $(TPM_ROOT)/command/Attestation/CertifyX509.c
srcs-y += $(TPM_ROOT)/command/Attestation/GetCommandAuditDigest.c
srcs-y += $(TPM_ROOT)/command/Attestation/GetSessionAuditDigest.c
srcs-y += $(TPM_ROOT)/command/Attestation/GetTime.c
srcs-y += $(TPM_ROOT)/command/Attestation/Quote.c
srcs-y += $(TPM_ROOT)/command/Capability/GetCapability.c
srcs-y += $(TPM_ROOT)/command/Capability/SetCapability.c
srcs-y += $(TPM_ROOT)/command/Capability/TestParms.c
srcs-y += $(TPM_ROOT)/command/ClockTimer/ACT_SetTimeout.c
srcs-y += $(TPM_ROOT)/command/ClockTimer/ACT_spt.c
srcs-y += $(TPM_ROOT)/command/ClockTimer/ClockRateAdjust.c
srcs-y += $(TPM_ROOT)/command/ClockTimer/ClockSet.c
srcs-y += $(TPM_ROOT)/command/ClockTimer/ReadClock.c
srcs-y += $(TPM_ROOT)/command/CommandAudit/SetCommandCodeAuditStatus.c
srcs-y += $(TPM_ROOT)/command/Context/ContextLoad.c
srcs-y += $(TPM_ROOT)/command/Context/ContextSave.c
srcs-y += $(TPM_ROOT)/command/Context/Context_spt.c
srcs-y += $(TPM_ROOT)/command/Context/EvictControl.c
srcs-y += $(TPM_ROOT)/command/Context/FlushContext.c
srcs-y += $(TPM_ROOT)/command/DA/DictionaryAttackLockReset.c
srcs-y += $(TPM_ROOT)/command/DA/DictionaryAttackParameters.c
srcs-y += $(TPM_ROOT)/command/Duplication/Duplicate.c
srcs-y += $(TPM_ROOT)/command/Duplication/Import.c
srcs-y += $(TPM_ROOT)/command/Duplication/Rewrap.c
srcs-y += $(TPM_ROOT)/command/EA/PolicyAuthorize.c
srcs-y += $(TPM_ROOT)/command/EA/PolicyAuthorizeNV.c
srcs-y += $(TPM_ROOT)/command/EA/PolicyAuthValue.c
srcs-y += $(TPM_ROOT)/command/EA/PolicyCapability.c
srcs-y += $(TPM_ROOT)/command/EA/PolicyCommandCode.c
srcs-y += $(TPM_ROOT)/command/EA/PolicyCounterTimer.c
srcs-y += $(TPM_ROOT)/command/EA/PolicyCpHash.c
srcs-y += $(TPM_ROOT)/command/EA/PolicyDuplicationSelect.c
srcs-y += $(TPM_ROOT)/command/EA/PolicyGetDigest.c
srcs-y += $(TPM_ROOT)/command/EA/PolicyLocality.c
srcs-y += $(TPM_ROOT)/command/EA/PolicyNameHash.c
srcs-y += $(TPM_ROOT)/command/EA/PolicyNV.c
srcs-y += $(TPM_ROOT)/command/EA/PolicyNvWritten.c
srcs-y += $(TPM_ROOT)/command/EA/PolicyOR.c
srcs-y += $(TPM_ROOT)/command/EA/PolicyParameters.c
srcs-y += $(TPM_ROOT)/command/EA/PolicyPassword.c
srcs-y += $(TPM_ROOT)/command/EA/PolicyPCR.c
srcs-y += $(TPM_ROOT)/command/EA/PolicyPhysicalPresence.c
srcs-y += $(TPM_ROOT)/command/EA/PolicySecret.c
srcs-y += $(TPM_ROOT)/command/EA/PolicySigned.c
srcs-y += $(TPM_ROOT)/command/EA/Policy_spt.c
srcs-y += $(TPM_ROOT)/command/EA/PolicyTemplate.c
srcs-y += $(TPM_ROOT)/command/EA/PolicyTicket.c
srcs-y += $(TPM_ROOT)/command/Ecdaa/Commit.c
srcs-y += $(TPM_ROOT)/command/FieldUpgrade/FieldUpgradeData.c
srcs-y += $(TPM_ROOT)/command/FieldUpgrade/FieldUpgradeStart.c
srcs-y += $(TPM_ROOT)/command/FieldUpgrade/FirmwareRead.c
srcs-y += $(TPM_ROOT)/command/HashHMAC/EventSequenceComplete.c
srcs-y += $(TPM_ROOT)/command/HashHMAC/HashSequenceStart.c
srcs-y += $(TPM_ROOT)/command/HashHMAC/HMAC_Start.c
srcs-y += $(TPM_ROOT)/command/HashHMAC/MAC_Start.c
srcs-y += $(TPM_ROOT)/command/HashHMAC/SequenceComplete.c
srcs-y += $(TPM_ROOT)/command/HashHMAC/SequenceUpdate.c
srcs-y += $(TPM_ROOT)/command/Hierarchy/ChangeEPS.c
srcs-y += $(TPM_ROOT)/command/Hierarchy/ChangePPS.c
srcs-y += $(TPM_ROOT)/command/Hierarchy/Clear.c
srcs-y += $(TPM_ROOT)/command/Hierarchy/ClearControl.c
srcs-y += $(TPM_ROOT)/command/Hierarchy/CreatePrimary.c
srcs-y += $(TPM_ROOT)/command/Hierarchy/HierarchyChangeAuth.c
srcs-y += $(TPM_ROOT)/command/Hierarchy/HierarchyControl.c
srcs-y += $(TPM_ROOT)/command/Hierarchy/SetPrimaryPolicy.c
srcs-y += $(TPM_ROOT)/command/Misc/PP_Commands.c
srcs-y += $(TPM_ROOT)/command/Misc/SetAlgorithmSet.c
srcs-y += $(TPM_ROOT)/command/NVStorage/NV_Certify.c
srcs-y += $(TPM_ROOT)/command/NVStorage/NV_ChangeAuth.c
srcs-y += $(TPM_ROOT)/command/NVStorage/NV_DefineSpace2.c
srcs-y += $(TPM_ROOT)/command/NVStorage/NV_DefineSpace.c
srcs-y += $(TPM_ROOT)/command/NVStorage/NV_Extend.c
srcs-y += $(TPM_ROOT)/command/NVStorage/NV_GlobalWriteLock.c
srcs-y += $(TPM_ROOT)/command/NVStorage/NV_Increment.c
srcs-y += $(TPM_ROOT)/command/NVStorage/NV_Read.c
srcs-y += $(TPM_ROOT)/command/NVStorage/NV_ReadLock.c
srcs-y += $(TPM_ROOT)/command/NVStorage/NV_ReadPublic2.c
srcs-y += $(TPM_ROOT)/command/NVStorage/NV_ReadPublic.c
srcs-y += $(TPM_ROOT)/command/NVStorage/NV_SetBits.c
srcs-y += $(TPM_ROOT)/command/NVStorage/NV_spt.c
srcs-y += $(TPM_ROOT)/command/NVStorage/NV_UndefineSpace.c
srcs-y += $(TPM_ROOT)/command/NVStorage/NV_UndefineSpaceSpecial.c
srcs-y += $(TPM_ROOT)/command/NVStorage/NV_Write.c
srcs-y += $(TPM_ROOT)/command/NVStorage/NV_WriteLock.c
srcs-y += $(TPM_ROOT)/command/Object/ActivateCredential.c
srcs-y += $(TPM_ROOT)/command/Object/Create.c
srcs-y += $(TPM_ROOT)/command/Object/CreateLoaded.c
srcs-y += $(TPM_ROOT)/command/Object/Load.c
srcs-y += $(TPM_ROOT)/command/Object/LoadExternal.c
srcs-y += $(TPM_ROOT)/command/Object/MakeCredential.c
srcs-y += $(TPM_ROOT)/command/Object/ObjectChangeAuth.c
srcs-y += $(TPM_ROOT)/command/Object/Object_spt.c
srcs-y += $(TPM_ROOT)/command/Object/ReadPublic.c
srcs-y += $(TPM_ROOT)/command/Object/Unseal.c
srcs-y += $(TPM_ROOT)/command/PCR/PCR_Allocate.c
srcs-y += $(TPM_ROOT)/command/PCR/PCR_Event.c
srcs-y += $(TPM_ROOT)/command/PCR/PCR_Extend.c
srcs-y += $(TPM_ROOT)/command/PCR/PCR_Read.c
srcs-y += $(TPM_ROOT)/command/PCR/PCR_Reset.c
srcs-y += $(TPM_ROOT)/command/PCR/PCR_SetAuthPolicy.c
srcs-y += $(TPM_ROOT)/command/PCR/PCR_SetAuthValue.c
srcs-y += $(TPM_ROOT)/command/Random/GetRandom.c
srcs-y += $(TPM_ROOT)/command/Random/StirRandom.c
srcs-y += $(TPM_ROOT)/command/Session/PolicyRestart.c
srcs-y += $(TPM_ROOT)/command/Session/StartAuthSession.c
srcs-y += $(TPM_ROOT)/command/Signature/Sign.c
srcs-y += $(TPM_ROOT)/command/Signature/VerifySignature.c
srcs-y += $(TPM_ROOT)/command/Startup/Shutdown.c
srcs-y += $(TPM_ROOT)/command/Startup/Startup.c
srcs-y += $(TPM_ROOT)/command/Symmetric/EncryptDecrypt2.c
srcs-y += $(TPM_ROOT)/command/Symmetric/EncryptDecrypt.c
srcs-y += $(TPM_ROOT)/command/Symmetric/EncryptDecrypt_spt.c
srcs-y += $(TPM_ROOT)/command/Symmetric/Hash.c
srcs-y += $(TPM_ROOT)/command/Symmetric/HMAC.c
srcs-y += $(TPM_ROOT)/command/Symmetric/MAC.c
srcs-y += $(TPM_ROOT)/command/Testing/GetTestResult.c
srcs-y += $(TPM_ROOT)/command/Testing/IncrementalSelfTest.c
srcs-y += $(TPM_ROOT)/command/Testing/SelfTest.c
srcs-y += $(CFG_MS_TPM_20_REF)/TPMCmd/TpmConfiguration/TpmVendorCommandHandlers/Vendor_TCG_Test.c
srcs-y += $(TPM_ROOT)/command/Hierarchy/ReadOnlyControl.c
srcs-y += $(TPM_ROOT)/command/EA/PolicyTransportSPDM.c
srcs-y += $(TPM_ROOT)/support/SecChannel.c
srcs-y += $(TPM_ROOT)/crypt/AlgorithmTests.c
srcs-y += $(TPM_ROOT)/crypt/CryptCmac.c
srcs-y += $(TPM_ROOT)/crypt/CryptEccCrypt.c
srcs-y += $(TPM_ROOT)/crypt/CryptEccData.c
srcs-y += $(TPM_ROOT)/crypt/CryptEccKeyExchange.c
srcs-y += $(TPM_ROOT)/crypt/CryptEccMain.c
srcs-y += $(TPM_ROOT)/crypt/CryptEccSignature.c
srcs-y += $(TPM_ROOT)/crypt/CryptHash.c
srcs-y += $(TPM_ROOT)/crypt/CryptPrime.c
srcs-y += $(TPM_ROOT)/crypt/CryptPrimeSieve.c
srcs-y += $(TPM_ROOT)/crypt/CryptRand.c
srcs-y += $(TPM_ROOT)/crypt/CryptRsa.c
srcs-y += $(TPM_ROOT)/crypt/CryptSelfTest.c
srcs-y += $(TPM_ROOT)/crypt/CryptSmac.c
srcs-y += $(TPM_ROOT)/crypt/CryptSym.c
srcs-y += $(TPM_ROOT)/crypt/CryptUtil.c
srcs-y += $(TPM_ROOT)/crypt/ecc/TpmEcc_Signature_ECDAA.c
srcs-y += $(TPM_ROOT)/crypt/ecc/TpmEcc_Signature_ECDSA.c
srcs-y += $(TPM_ROOT)/crypt/ecc/TpmEcc_Signature_Schnorr.c
srcs-y += $(TPM_ROOT)/crypt/ecc/TpmEcc_Signature_SM2.c
srcs-y += $(TPM_ROOT)/crypt/ecc/TpmEcc_Signature_Util.c
srcs-y += $(TPM_ROOT)/crypt/ecc/TpmEcc_Util.c
srcs-y += $(TPM_ROOT)/crypt/math/TpmMath_Debug.c
srcs-y += $(TPM_ROOT)/crypt/math/TpmMath_Util.c
srcs-y += $(TPM_ROOT)/crypt/PrimeData.c
srcs-y += $(TPM_ROOT)/crypt/RsaKeyCache.c
srcs-y += $(TPM_ROOT)/crypt/Ticket.c
srcs-y += $(TPM_ROOT)/events/_TPM_Hash_Data.c
srcs-y += $(TPM_ROOT)/events/_TPM_Hash_End.c
srcs-y += $(TPM_ROOT)/events/_TPM_Hash_Start.c
srcs-y += $(TPM_ROOT)/events/_TPM_Init.c
srcs-y += $(TPM_ROOT)/main/CommandDispatcher.c
srcs-y += $(TPM_ROOT)/main/ExecCommand.c
srcs-y += $(TPM_ROOT)/main/SessionProcess.c
srcs-y += $(TPM_ROOT)/subsystem/CommandAudit.c
srcs-y += $(TPM_ROOT)/subsystem/DA.c
srcs-y += $(TPM_ROOT)/subsystem/Hierarchy.c
srcs-y += $(TPM_ROOT)/subsystem/NvDynamic.c
srcs-y += $(TPM_ROOT)/subsystem/NvReserved.c
srcs-y += $(TPM_ROOT)/subsystem/Object.c
srcs-y += $(TPM_ROOT)/subsystem/PCR.c
srcs-y += $(TPM_ROOT)/subsystem/PP.c
srcs-y += $(TPM_ROOT)/subsystem/Session.c
srcs-y += $(TPM_ROOT)/subsystem/Time.c
srcs-y += $(TPM_ROOT)/support/AlgorithmCap.c
srcs-y += $(TPM_ROOT)/support/Bits.c
srcs-y += $(TPM_ROOT)/support/CommandCodeAttributes.c
srcs-y += $(TPM_ROOT)/support/Entity.c
srcs-y += $(TPM_ROOT)/support/Global.c
srcs-y += $(TPM_ROOT)/support/Handle.c
srcs-y += $(TPM_ROOT)/support/IoBuffers.c
srcs-y += $(TPM_ROOT)/support/Locality.c
srcs-y += $(TPM_ROOT)/support/Manufacture.c
srcs-y += $(TPM_ROOT)/support/Marshal.c
srcs-y += $(TPM_ROOT)/support/MathOnByteBuffers.c
srcs-y += $(TPM_ROOT)/support/Memory.c
srcs-y += $(TPM_ROOT)/support/Power.c
srcs-y += $(TPM_ROOT)/support/PropertyCap.c
srcs-y += $(TPM_ROOT)/support/Response.c
srcs-y += $(TPM_ROOT)/support/ResponseCodeProcessing.c
srcs-y += $(TPM_ROOT)/support/TableDrivenMarshal.c
srcs-y += $(TPM_ROOT)/support/TableMarshalData.c
srcs-y += $(TPM_ROOT)/support/TpmFail.c
srcs-y += $(TPM_ROOT)/support/TpmSizeChecks.c
srcs-y += $(TPM_ROOT)/X509/TpmASN1.c
srcs-y += $(TPM_ROOT)/X509/X509_ECC.c
srcs-y += $(TPM_ROOT)/X509/X509_RSA.c
srcs-y += $(TPM_ROOT)/X509/X509_spt.c
