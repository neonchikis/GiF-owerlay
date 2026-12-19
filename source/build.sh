#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
mkdir -p dist

# Generate temporary transparent icon and blank wizard artwork: no visible branding graphics.
python3 - <<'PYGEN'
from pathlib import Path
import struct
out = Path("dist/no-icon.ico")
sizes = (16, 32, 48, 256)
images = []
for size in sizes:
    xor = bytes(size * size * 4)  # fully transparent BGRA pixels
    stride = ((size + 31) // 32) * 4
    mask = bytes([0xFF]) * (stride * size)  # transparent AND mask
    info = struct.pack("<IIIHHIIIIII", 40, size, size * 2, 1, 32, 0,
                       len(xor) + len(mask), 0, 0, 0, 0)
    images.append(info + xor + mask)
count = len(images)
offset = 6 + 16 * count
entries = []
for size, image in zip(sizes, images):
    entries.append(struct.pack("<BBBBHHII", size & 255, size & 255, 0, 0,
                               1, 32, len(image), offset))
    offset += len(image)
out.write_bytes(struct.pack("<HHH", 0, 1, count) + b"".join(entries) + b"".join(images))

# MUI's default welcome/finish panel contains artwork; use a plain white bitmap instead.
width, height = 164, 314
row = width * 3
padding = (4 - (row % 4)) % 4
pixels = (b"\xFF\xFF\xFF" * width + bytes(padding)) * height
file_size = 14 + 40 + len(pixels)
file_header = struct.pack("<2sIHHI", b"BM", file_size, 0, 0, 54)
dib_header = struct.pack("<IiiHHIIiiII", 40, width, height, 1, 24, 0,
                         len(pixels), 2835, 2835, 0, 0)
Path("dist/blank-wizard.bmp").write_bytes(file_header + dib_header + pixels)
PYGEN
trap 'rm -f dist/no-icon.ico dist/blank-wizard.bmp' EXIT

x86_64-w64-mingw32-windres resources/app.rc -O coff -o dist/app-res.o
x86_64-w64-mingw32-g++ -std=c++17 -O2 -municode -mwindows -pthread \
  src/gif_overlay.cpp dist/app-res.o \
  -o dist/GIF-Overlay.exe \
  -static -static-libgcc -static-libstdc++ \
  -lgdiplus -lwinhttp -lcomctl32 -lcomdlg32 -lshell32 -lole32 \
  -lcrypt32 -ladvapi32 -luuid
makensis installer.nsi
printf '\nBuilt artifacts:\n'
installer_version="$(sed -n 's/^!define PRODUCT_VERSION "\([^"]*\)"/\1/p' installer.nsi)"
ls -lh dist/GIF-Overlay.exe "dist/GIF-Overlay-Setup-${installer_version}.exe"
