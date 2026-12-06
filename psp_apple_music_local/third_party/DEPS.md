# 第三方单头文件依赖说明

若离线编译，请将以下 6 个文件下载到本目录 (`third_party/`)：

1. `dr_mp3.h` — https://github.com/mackron/dr_libs
2. `dr_flac.h` — https://github.com/mackron/dr_libs
3. `dr_wav.h` — https://github.com/mackron/dr_libs
4. `stb_image.h` — https://github.com/nothings/stb
5. `stb_vorbis.c` — https://github.com/nothings/stb
6. `stb_truetype.h` — https://github.com/nothings/stb

若在联网环境下使用 Docker 编译，直接在 `psp-cmake` 时传入 `-DFETCH_SINGLE_HEADERS=ON` 即可自动拉取。
