#!/usr/bin/env bash
# Kullanım: surum-yaz.sh <apk> <sürüm adı> <sürüm kodu> <çıktı.json>
# Uygulamaların güncelleme için okuduğu sürüm dosyasını üretir. Mehmet Karadeniz, 2026-2027
set -euo pipefail
printf '{"kod":%s,"ad":"%s","apk":"%s","boyut":%s,"sha256":"%s"}\n' \
  "$3" "$2" "$(basename "$1")" "$(stat -c %s "$1")" "$(sha256sum "$1" | cut -d' ' -f1)" > "$4"
cat "$4"
