#!/usr/bin/env python3
"""Build dist/RE5.AnnotatedMap.asi (i686 MinGW) with the bundled MinHook and Dear ImGui."""
from pathlib import Path
import hashlib
import json
import shutil
import subprocess
import zipfile

root = Path(__file__).resolve().parent
prefix = '-ffile-prefix-map=' + str(root) + '=.'  # reproducible builds without the local checkout path
build = root / 'build'
build.mkdir(exist_ok=True)
dist = root / 'dist'
dist.mkdir(exist_ok=True)
mini, imgui = root / 'vendor/minhook', root / 'vendor/imgui'
# Korean font: bake only the non-ASCII characters the source uses, item names included (src/re5_items.h).
# ImGui glyph ranges are first, last pairs ending with 0.
glyphs = sorted({ord(c) for f in (root / 'src').iterdir() for c in f.read_text(encoding='utf-8') if ord(c) > 0x7f})
(build / 'ko_glyphs.h').write_text('static const ImWchar kKoGlyphs[] = {0x20, 0x7e, ' + ''.join(f'{g:#x}, {g:#x}, ' for g in glyphs) + '0};\n')
objects = []
for source in [mini / 'src/buffer.c', mini / 'src/hook.c', mini / 'src/trampoline.c', mini / 'src/hde/hde32.c']:
    out = build / (source.stem + '.o')
    subprocess.run(['i686-w64-mingw32-gcc', '-O2', prefix, '-c', '-I' + str(mini / 'include'), str(source), '-o', str(out)], check=True)
    objects.append(str(out))
sources = [root / 'src/main.cpp', root / 'src/game.cpp', root / 'src/overlay.cpp'] + [imgui / n for n in ['imgui.cpp', 'imgui_draw.cpp', 'imgui_tables.cpp', 'imgui_widgets.cpp',
                                                         'backends/imgui_impl_dx9.cpp', 'backends/imgui_impl_win32.cpp']]
asi = dist / 'RE5.AnnotatedMap.asi'
subprocess.run(['i686-w64-mingw32-g++', '-std=c++17', '-O2', prefix, '-Wall', '-Wextra', '-mstackrealign', '-msse2', '-mfpmath=sse',
                '-shared', '-static', '-Wl,--no-insert-timestamp', '-Wl,--image-base,0x64800000',
                '-I' + str(imgui), '-I' + str(imgui / 'backends'), '-I' + str(build), '-I' + str(mini / 'include'), *map(str, sources), *objects,
                '-ld3d9', '-ldinput8', '-ldxguid', '-ldwmapi', '-limm32', '-lgdi32', '-o', str(asi)], check=True)
shutil.copy2(root / 'RE5.AnnotatedMap.ini', dist / 'RE5.AnnotatedMap.ini')
(build / 'build-report.json').write_text(json.dumps({'asi_sha256': hashlib.sha256(asi.read_bytes()).hexdigest()}, indent=2) + '\n')
package = dist / ('RE5-Intel-Map-' + (root / 'VERSION').read_text().strip() + '.zip')
with zipfile.ZipFile(package, 'w', zipfile.ZIP_DEFLATED) as z:
    for path in [asi, dist / 'RE5.AnnotatedMap.ini', root / 'README.md', root / 'README.ko.md', root / 'THIRD_PARTY_LICENSES.txt']:
        z.write(path, path.name)
print(asi)
print(package)
