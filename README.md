# TOSHIBA-A204-TOOLS

Tools for Toshiba dynabook Tab AT10-B (A204) — Intel Atom Z3735F Bay Trail-T Android tablet.

## Device Info

| Item | Value |
|------|-------|
| Model | PA20428NNAG / dynabook Tab AT10-B |
| CPU | Intel Atom Z3735F (Bay Trail-T) |
| RAM | 2GB DDR3L |
| Storage | 16GB eMMC (Toshiba 016GE2) |
| SPI Flash | Winbond W25Q16DW (2MB, 1.8V) |
| BIOS | AMI Aptio UEFI |
| OS | Android 4.4.4 (KitKat) |

## Prerequisites

- Root access via DirtyCow exploit (Android 4.4 kernel 3.10.20)
- SPI programmer (1.8V SOIC-8 clip) for SPI flash modifications
- USB keyboard for UEFI Shell interaction

## Root Access

The device runs Android 4.4 with kernel 3.10.20, vulnerable to DirtyCow (CVE-2016-5195).

```bash
# Push and run DirtyCow to overwrite debuggerd with su_server
adb push bin/dirtycow /data/local/tmp/
adb push bin/su_server /data/local/tmp/
adb push bin/crash_debuggerd /data/local/tmp/
adb shell chmod 755 /data/local/tmp/dirtycow /data/local/tmp/crash_debuggerd
adb shell /data/local/tmp/dirtycow /data/local/tmp/su_server /system/bin/debuggerd
adb shell /data/local/tmp/crash_debuggerd

# Connect as root
adb shell /data/local/tmp/su_client
# Or use the 'su' alias if pushed
```

## Android Tools (bin/)

All binaries are statically linked x86 ELF, no libc, direct syscalls.

### efi_set_fwui
Enter UEFI Setup (Firmware UI) from Android. Mounts efivarfs and sets OsIndications=1.

```bash
/data/local/tmp/efi_set_fwui
reboot
```

### emmc_boot_dump
Dump eMMC boot partitions 1 & 2 (4MB each) via MMC ioctl CMD17.
The kernel does not create /dev/block/mmcblk0boot0 device nodes, so this tool uses raw MMC commands.

```bash
/data/local/tmp/emmc_boot_dump
# Creates: /data/local/tmp/emmc_boot1.bin, emmc_boot2.bin
```

### emmc_extcsd
Read eMMC EXT_CSD register to check boot partition write protection status.

```bash
/data/local/tmp/emmc_extcsd
# Shows BOOT_WP, BOOT_WP_STATUS, PARTITION_CONFIG
```

## UEFI Shell Tools (efi/)

Built with gnu-efi for x86_64. Place on FAT32 USB drive and run from UEFI Shell.

### set_os_selection.efi
Change OS/BOM Selection NVRAM variable to switch between Android and Windows boot paths.
Does NOT change BOM Switch value (avoids DxePlatform rollback).

```
Shell> fs0:\set_os_selection.efi
# Shows current values, press ENTER to apply Windows settings
```

### set_bom_windows.efi
Directly set Setup NVRAM BOM-related variables to Windows values.
Reads/writes the Setup EFI variable via UEFI Runtime Services.

```
Shell> fs0:\set_bom_windows.efi
```

### boot1_write.efi
Write a 4MB image to eMMC boot partition 1 via UEFI Block I/O protocol.
Finds the first 4MB non-removable non-logical block device and verifies _FVH signature.

```
Shell> fs0:\boot1_write.efi
# Reads boot1_patch.bin from the same USB drive
```

### gpt_restore.efi
Restore GPT partition table from gpt.bin (1MB) to eMMC LBA 0.

```
Shell> fs0:\gpt_restore.efi
# Reads gpt.bin from the same USB drive
```

### esp_restore.efi
Restore ESP partition (64MB) from ESP.bin to eMMC partition 1.

```
Shell> fs0:\esp_restore.efi
# Reads ESP.bin from the same USB drive
```

## Entering UEFI Shell

This device does not have a built-in UEFI Shell. To access UEFI Shell:

1. Download Shell.efi (EDK2 UEFI Shell) and place on FAT32 USB drive
2. Run `efi_set_fwui` from Android root shell, then `reboot`
3. Device enters UEFI Setup
4. Navigate to boot from USB and select Shell.efi

## Entering DnX/Fastboot Mode

DnX mode is triggered when eMMC boot partition 1 DXE FV is invalid (not by button combination or software command). The device appears as USB VID:8087 PID:0A65 "Intel Android AD".

From DnX mode, only `fastboot flash fw_stage2 <image>` is supported for writing to boot partition 1.

```
fastboot flash fw_stage2 emmc_boot1.bin
```

## BOM (Bill of Materials) System

The device uses GPIO pins on the Dollar Cove PMIC (I2C 0x34) to determine BOM configuration:

| PMIC Register | Bit 0 | GPIO Name |
|---------------|-------|-----------|
| 0x2B | GPIO0P0 | BOM bit 0 |
| 0x2C | GPIO0P1 | BOM bit 1 |
| 0x32 | GPIO0P7 | BOM bit 2 |
| 0x3B | GPIO1P0 | BOM bit 3 |

| BOM Value | Mode |
|-----------|------|
| 0x03 | FORCE_WINDOWS/BOM3.0 |
| 0x02 | FORCE_WINDOWS/BOM3.1 |
| 0x06 | FORCE_ANDROID/BOM2.1 (factory default) |
| 0x07 | FORCE_ANDROID/BOM2.0 |

DxePlatform enforces BOM by comparing HW GPIO value with NVRAM Setup variable. Direct BOM value change triggers rollback. Use `set_os_selection.efi` to change OS/BOM Selection (offset 0xF1) instead, which controls the actual boot path without triggering rollback.

## eMMC Write Protection

eMMC boot partition WP is set by PEI firmware every boot. To disable:
Change all Setup NVAR entries' `eMMC Write Protect` (offset 0xEE) to 0x00 in SPI NVRAM.

## Building

### Android tools (x86 Linux, no libc)
```bash
gcc -m32 -nostdlib -nostartfiles -static -Os -fno-builtin -o <output> <source.c>
```

### UEFI Shell tools (gnu-efi)
```bash
gcc -I/usr/include/efi -I/usr/include/efi/x86_64 -DEFI_FUNCTION_WRAPPER \
    -fPIC -fshort-wchar -ffreestanding -fno-stack-protector \
    -fno-stack-check -mno-red-zone -maccumulate-outgoing-args \
    -c <source.c> -o <source.o>

ld <source.o> /usr/lib/crt0-efi-x86_64.o -nostdlib -znocombreloc \
    -T /usr/lib/elf_x86_64_efi.lds -shared -Bsymbolic \
    -L /usr/lib -l:libgnuefi.a -l:libefi.a -o <source.so>

objcopy -j .text -j .sdata -j .data -j .dynamic -j .dynsym \
    -j .rel -j .rela -j .reloc --target=efi-app-x86_64 --subsystem=10 \
    <source.so> <output.efi>
```

## License

Tools are provided as-is for educational and research purposes.
