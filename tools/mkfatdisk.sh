#!/bin/sh
# Создаёт тестовый диск для MiniOS: MBR + раздел FAT32 (с LBA 16384, т.е. после
# области образа ядра и слотов старого хранилища) + примеры файлов.
# Нужны: dosfstools (mkfs.fat), mtools, python3.  Использование: tools/mkfatdisk.sh [build/fat.img]
set -e
OUT="${1:-build/fat.img}"; SIZE_MB=128; START=16384
export MTOOLS_SKIP_CHECK=1
mkdir -p "$(dirname "$OUT")"
dd if=/dev/zero of="$OUT" bs=1M count=$SIZE_MB status=none
python3 - "$OUT" $START $SIZE_MB <<'PY'
import sys, struct
f = open(sys.argv[1], 'r+b'); start = int(sys.argv[2]); total = int(sys.argv[3]) * 2048
f.seek(446); f.write(bytes([0x80, 0, 0, 0, 0x0C, 0, 0, 0]) + struct.pack('<II', start, total - start) + bytes(48))
f.seek(510); f.write(b'\x55\xaa')
PY
mkfs.fat -F 32 -s 2 -n MINIOSDATA --offset $START "$OUT" >/dev/null
T="$OUT@@$((START * 512))"
printf 'Hello from the FAT32 partition of MiniOS Beta 1.1!\n' > /tmp/_readme.txt
printf 'Long file names are readable too.\n' > "/tmp/Long Name Example.txt"
mmd -i "$T" ::DOCS
mcopy -i "$T" /tmp/_readme.txt ::README.TXT
mcopy -i "$T" "/tmp/Long Name Example.txt" ::
mcopy -i "$T" /tmp/_readme.txt ::DOCS/NOTE.TXT
rm -f /tmp/_readme.txt "/tmp/Long Name Example.txt"
echo "Created $OUT (FAT32 partition at LBA $START)"
