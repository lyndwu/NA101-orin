**********************************************************************
NVIDIA Jetson Linux (L4T) Hafnium Package
**********************************************************************

----------------------------------------------------------------------
Introduction
----------------------------------------------------------------------
This package contains the files and instructions needed to build a
secure world hypervisor image based on Hafnium for the following
Jetson devices:
- Jetson AGX Thor series

----------------------------------------------------------------------
Toolchain
----------------------------------------------------------------------
Obtain the toolchain from the Hafnium official repo.

1. To clone the Hafnium v2.9 repo, see
   https://git.trustedfirmware.org/hafnium/hafnium/+/refs/tags/v2.9/docs/GettingStarted.md.

   git clone --depth 1 --branch v2.9 https://git.trustedfirmware.org/hafnium/hafnium.git /tmp/hafnium
   cd /tmp/hafnium/prebuilts
   git submodule update --init --depth 1 .

2. Find the toolchains:
   /tmp/hafnium/prebuilts/linux-x64/clang
   /tmp/hafnium/prebuilts/linux-x64/dtc
   /tmp/hafnium/prebuilts/linux-x64/gn
   /tmp/hafnium/prebuilts/linux-x64/ninja

----------------------------------------------------------------------
Build the Hafnium Source Code
----------------------------------------------------------------------
To build the Hafnium source package, run the following command in
the Hafnium source root:

./hafnium_src_build.sh -p t264 -t /tmp/hafnium/prebuilts/linux-x64

Output files will be stored at out.hafnium.t264.

----------------------------------------------------------------------
Build the Hafnium dtb
----------------------------------------------------------------------
To build the Hafnium dtb, run the following command:

dtc -I dts -O dtb -o out.hafnium.t264/t264_spmc.dtb hafnium/soc/t264/manifests/t264_spmc.dts0

----------------------------------------------------------------------
Generate hafnium.fip
----------------------------------------------------------------------
1. Get the FIP (firmware image package) tool.
   The tool is in the ATF source tree, not Hafinum, at
   <atf_src_root>/tools/fiptool/fiptool.

2 Generate the FIP file with the following command:
   fiptool create \
      --tos-fw out.hafnium.t264/hafnium.bin \
      --tos-fw-config out.hafnium.t264/t264_spmc.dtb \
      out.hafnium.t264/hafnium.fip

----------------------------------------------------------------------
Verify the Binary
----------------------------------------------------------------------
To verify the binary:
1. Replace the default Hafnium binary file with the newly generated Hafnium
   binary. The default binary image file is located at
   <Linux_for_Tegra>/bootloader/hafnium_t264.fip.

2. Complete one of the following tasks:
   - Flash the system as usual.
     This is useful for flashing a new system or replacing the
     entire operating system.
   - Flash the Hafnium FIP image again using the following partition flash commands:
        For t264 platforms:
            sudo UNIFIED_FLASH=1 ./tools/kernel_flash/l4t_initrd_flash.sh \
                    --no-flash -k A_secure-hv jetson-agx-thor-devkit internal
            # Use the log that the preceding command produces to flash the partition
