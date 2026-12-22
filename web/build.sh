#!/bin/sh
# the browser preview: clang with a wasm32 target, and fm1-base checked out at $FM1_BASE (for include/plat.h)
set -e; cd "$(dirname "$0")/.."
clang --target=wasm32 -O2 -ffreestanding -fno-builtin -nostdlib -std=gnu99 -DPLAT_HOST -w -Isim -Iapp -I"$FM1_BASE/include" web/web.c -Wl,--no-entry -Wl,--export-memory -Wl,-z,stack-size=65536 -o web/app.wasm
python3 -c "import base64;s=open('web/page.html').read();open('web/index.html','w').write(s.replace('@@WASM@@',base64.b64encode(open('web/app.wasm','rb').read()).decode()))"
