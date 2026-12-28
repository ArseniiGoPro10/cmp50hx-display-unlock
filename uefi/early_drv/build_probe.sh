#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")"
EFI_INC=/usr/include/efi
EFI_LIB=/usr/lib
gcc -c -O2 -fno-stack-protector -fpic -ffreestanding \
    -fno-asynchronous-unwind-tables -fno-unwind-tables \
    -fshort-wchar -mno-red-zone -maccumulate-outgoing-args \
    -fno-builtin -fno-strict-aliasing \
    -I "$EFI_INC" -I "$EFI_INC/x86_64" -DGNU_EFI_USE_MS_ABI \
    -o probe.o probe.c
ld -nostdlib -znocombreloc -T "$EFI_LIB/elf_x86_64_efi.lds" -shared -Bsymbolic \
    "$EFI_LIB/crt0-efi-x86_64.o" probe.o -L"$EFI_LIB" -lgnuefi -lefi -o probe.so
mkdir -p /tmp/objcopy238
cp -f /home/hs37/rootfs/usr/lib/x86_64-linux-gnu/libbfd-2.38-system.so /tmp/objcopy238/
LD_LIBRARY_PATH=/tmp/objcopy238 /home/hs37/rootfs/usr/bin/objcopy \
    -j .text -j .sdata -j .data -j .rodata -j .dynamic -j .dynsym \
    -j .reloc -j .rel -j .rela -j .rel.* -j .rela.* \
    --target=efi-app-x86_64 probe.so DRVPROBE.EFI
# Driver#### requires PE subsystem 11 (EFI boot service driver); objcopy here
# only emits efi-app (10), so patch the subsystem field in the PE optional header.
python3 - <<'PY'
import struct
p = "DRVPROBE.EFI"
d = bytearray(open(p, "rb").read())
pe = struct.unpack_from("<I", d, 0x3C)[0]
assert d[pe:pe+4] == b"PE\0\0"
struct.pack_into("<H", d, pe + 0x5C, 11)
open(p, "wb").write(d)
print("patched subsystem -> 11")
PY
ls -la DRVPROBE.EFI
sha256sum DRVPROBE.EFI
