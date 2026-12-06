# Apple Music 风格 PSP 本地音乐播放器

专为 Sony PSP（支持 64MB 内存模式的 PSP-2000 / 3000 / Go 及 32MB 的 PSP-1000）设计的本地音乐播放器工程，界面参考 **Apple Music 桌面版**（左侧导航栏 + 资料库列表 + 双栏“正在播放”大封面与实时同步歌词）。

## 功能特性

- **类 Apple Music 桌面版 UI（480×272 `sceGu` 硬件加速）**
  - 左侧边栏 + 右侧曲目列表（显示歌名与音频格式标签）
  - 双栏“正在播放”视图：左侧高清专辑封面、歌名与进度时间，右侧逐行高亮滚动歌词，背景自动提取封面主色调
  - 底部常驻迷你控制栏
- **多格式本地解码**
  - 原生集成 `dr_mp3` / `dr_flac` / `dr_wav` / `stb_vorbis`，支持 **MP3、FLAC、WAV、OGG Vorbis**
  - 预留 **AAC / M4A / ALAC / Opus** 扩展接口（可接入 `pspaac` 硬件解码或 `libopus`）
- **高清封面与中文字体歌词**
  - 自动读取 **ID3v2 (`APIC`)**、**FLAC (`METADATA_BLOCK_PICTURE`)** 内嵌封面，或同目录 `cover.jpg` / `cover.png` / `folder.jpg`
  - 使用双线性插值缩放到 `256×256` 纹理并启用 `sceGu` 线性滤波显示
  - 内置 `stb_truetype` 动态 `512×512` 字形图集缓存，支持 UTF-8 中/日/英歌名与 `.lrc` 时间轴同步歌词渲染

## 按键说明

| 按键 | 功能 |
| --- | --- |
| `↑ / ↓` | 上下选择曲目 |
| `×` | 播放选中曲目 |
| `□` | 暂停 / 继续播放 |
| `△` | 切换“资料库视图”与“正在播放视图” |
| `L / R` | 上一首 / 下一首 |
| `SELECT` | 切换低功耗降频模式 |

## 字体与音乐放置位置

1. 将编译得到的 `build/EBOOT.PBP` 复制到 `ms0:/PSP/GAME/AppleMusicPSP/EBOOT.PBP`
2. 从电脑系统字体中找一个体积适中的中文字体（推荐 2–8 MB 的 `.ttf`，例如思源黑体精简版或微软雅黑精简版），重命名为 `font.ttf` 放到 `ms0:/PSP/GAME/AppleMusicPSP/font.ttf`（PSP Go 可放 `ef0:/PSP/GAME/AppleMusicPSP/font.ttf`）
3. 将音乐文件与同名 `.lrc` 歌词放入 `ms0:/MUSIC/`

## 使用 Docker 一键编译 EBOOT.PBP

```bash
docker run --rm -v "$PWD:/src" -w /src pspdev/pspdev bash -c '
  mkdir -p build && cd build &&
  psp-cmake -DFETCH_SINGLE_HEADERS=ON .. &&
  make -j$(nproc)
'
```
