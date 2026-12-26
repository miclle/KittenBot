# 喵比特掌机游戏与视频播放器

适用于 KittenBot MeowBit XUEERSI（STM32F401xE，160 × 128）。推荐刷入 [Arcade.uf2](Arcade.uf2)，在同一个菜单里切换四款游戏和 SD 卡视频。玩游戏无需插卡。将影片转码后放入 SD 卡，即可离线播放，声音由掌机蜂鸣器输出。

[刷入固件](#刷入固件) · [游戏操作](#游戏操作) · [SD 卡播放](#sd-卡播放) · [USB 视频](#usb-视频) · [构建与测试](#构建与测试)

![MEOW ARCADE 菜单模拟画面](Arcade-menu.png) ![空战王牌首领战模拟画面](Sky-Ace.png)

## 刷入固件

仓库根目录提供可直接刷入的 UF2 文件，无需先编译。**刷机会替换掌机上当前的应用。** 如果想保留板上的 MicroPython，可以直接体验 [MicroPython 版喵爪反应赛](#micropython-版喵爪反应赛)。

1. 用 USB 数据线连接掌机和电脑。按住 A，短按 RESET，等待约 5 秒后松开 A。
2. 打开下载盘 `ARCADE-F4`，确认 `INFO_UF2.TXT` 中的 `Board-ID` 为 `XUEERSI-MEOWBIT`。
3. 将 [Arcade.uf2](Arcade.uf2) 复制到下载盘。每次只复制一个 UF2 文件，保持供电，直到下载盘自动退出、掌机显示 **MEOW ARCADE**。

| 开机功能 | 固件 |
| --- | --- |
| 四款游戏和 SD 视频菜单 | [Arcade.uf2](Arcade.uf2) |
| 直接播放 SD 卡影片 | [SDVideo.uf2](SDVideo.uf2) |
| 循环播放内置短片，等待电脑推送画面 | [Video.uf2](Video.uf2) |
| 直接进入单款游戏 | [Snake.uf2](Snake.uf2)、[PawDrop.uf2](PawDrop.uf2)、[QuickPaw.uf2](QuickPaw.uf2) |

### 在 macOS 上更新

掌机已运行本项目固件时，安装 Python 3 和 `dfu-util`，只连接一台掌机。在仓库根目录执行以下命令即可刷入现成的合集。

```sh
python3 native/flash.py Arcade
```

换用其他固件时，把 `Arcade` 换成文件名，省略 `.uf2`。脚本会检查板型，写入后等待 USB 更新接口重新上线。若识别失败，可在游戏标题页或播放器中长按 ↓ 约 2.5 秒进入下载模式，或按上面的 A + RESET 步骤手动刷入。

## 游戏操作

在菜单按 ↑ 或 ← 选择上一项，按 ↓ 或 → 选择下一项，首尾循环。按 A 进入游戏标题页，松开后再按 A 开局。在菜单中短按 B 可统一开关游戏音效，长按 B 约 1.1 秒可刷新屏幕。

| 游戏 | 操作与目标 |
| --- | --- |
| SNAKE · 贪吃蛇 | 方向键转向。吃苹果会加速，避开墙壁和蛇身，占满棋盘获胜。 |
| PAW DROP · 喵星方块 | ← → 移动，A 旋转，↓ 加速，↑ 直接落地。填满一行即可消除，每消除 4 行可获得一颗爆破金星。 |
| QUICK PAW · 喵爪反应赛 | 按 A 后松开，看到绿色 `GO!` 或听到提示音再按 A。连续成功 5 次过关。 |
| SKY ACE · 空战王牌 | 方向键移动，按住 A 连射。接住青色加号获得三路火力，突破三波敌机后挑战首领。 |

### 暂停与返回菜单

- 贪吃蛇、喵星方块和空战王牌中，短按 B 暂停，再按 B 继续，或按 A 返回菜单。长按 B 约 1.1 秒可直接退出。
- 标题页或结束页显示 `B MENU` 时，短按 B 返回。
- 喵爪反应赛中，随时短按 B 即可返回。

返回菜单会结束当前对局，光标停在刚才选中的游戏上。最高分和音效设置保留到关机或复位。独立游戏没有菜单，在标题页按 B 可刷新屏幕。

## SD 卡播放

合集和 SD 独立播放器都使用 FAT32 格式的 SDHC 卡。请准备带音轨的视频，安装 Python 3 和 FFmpeg，在仓库根目录运行以下命令。将输入路径改为本地视频的实际位置。

```sh
python3 native/convert_sd.py "/path/to/movie.mp4" MARS.MBV
```

转换器生成 160 × 128、每秒 8 帧、16 kHz 单声道的 MBV2 文件，每小时约占 1.24 GB。转换器会拒绝覆盖已有文件。掌机无法直接播放 MP4。

1. 将 `MARS.MBV` 复制到 **SD 卡根目录**，保留文件名。影片放在 SD 卡上，`ARCADE-F4` 只用于刷固件。
2. 安全弹出卡并插入掌机。合集开机后按 ↑ 选中最后一项 `SD VIDEO`，按 A 播放。独立版 `SDVideo.uf2` 开机自动播放。

| 按键 | 播放时的操作 |
| --- | --- |
| A | 暂停或继续，片尾重播，报错后重试 |
| ← / → | 后退或前进约 30 秒并继续播放 |
| 短按 B | 静音或恢复声音，不改变游戏音效设置 |
| 短按 ↓ | 循环切换 3 档音量，默认第 2 档。长按会进入下载模式 |
| ↑ | 画面异常时刷新屏幕，播放两声测试音并解除静音 |
| 长按 B 约 1.1 秒 | 仅合集可用，返回菜单。暂停、片尾或读卡报错时也有效 |

合集在同一次开机内保留播放位置和音量。回到菜单后，再按 A 即可续播。进度按影片总帧数匹配，换片前建议复位，避免两部帧数相同的影片共用进度。

若出现 `SD CARD`，检查卡是否插好。出现 `NO MARS` 时，检查 FAT32 格式、文件名和存放位置。出现 `BAD FILE` 时，重新转换并完整复制文件。遇到 `READ ERROR`、`SD SLOW` 或 `AUDIO`，按 A 重试。

## USB 视频

无需 SD 卡。刷入 [Video.uf2](Video.uf2) 后，掌机会循环播放内置的 [Orbit 短片](Orbit.mp4)。在 Mac 上安装 FFmpeg 8 或更高版本、libusb 和 uv，连接 USB 数据线，在仓库根目录运行以下命令。

```sh
uv run --python 3.12 --with pyusb python native/video.py play "/path/to/movie.mp4"
```

默认每秒发送 8 帧，按 Ctrl+C 停止。可追加 `--start 300 --duration 30`，从 5 分 00 秒处播放 30 秒。默认静音，加上 `--audio` 可通过 Mac 的 ffplay 播放音轨。

`SDVideo.uf2` 也能接收 USB 视频，推流会中断读卡，停止后按 A 可从头播放卡上的影片。`Arcade.uf2` 不接收视频流。使用合集或 SD 独立版时，可运行以下命令查询播放状态。

```sh
uv run --python 3.12 --with pyusb python native/video.py status
```

## 构建与测试

### 编译固件

安装 Make、Python 3 和 Arm GNU 工具链（`arm-none-eabi-gcc`、`arm-none-eabi-objcopy`、`arm-none-eabi-nm`）。确认 `curl`、`shasum` 和 `tar` 可用后，在仓库根目录运行下列命令。首次构建会下载 [TinyUSB 0.18.0](https://github.com/hathach/tinyusb/releases/tag/0.18.0) 并校验 SHA-256，许可见 [TinyUSB-LICENSE.txt](native/TinyUSB-LICENSE.txt)。

| 命令 | 输出或用途 |
| --- | --- |
| `make -C native` | 构建合集和三个独立游戏，UF2 输出到仓库根目录 |
| `make -C native arcade` | 只构建合集 |
| `make -C native sdvideo` | 构建 SD 独立播放器 |
| `make -C native video` | 构建 USB 播放器，需 FFmpeg 和 uv，构建时通过 Pillow 处理内置短片 |
| `make -C native clean` | 清理中间文件，保留根目录的 UF2 |

在 macOS 上执行 `make -C native flash-arcade` 会构建合集并立即刷入连接的掌机。其他构建目标和依赖见 [native/Makefile](native/Makefile)。

### 离线验证

安装 uv 和 FFmpeg 后，从仓库根目录运行。仓库已提供 UF2 文件，Make 可能跳过模拟器所需的中间文件，因此先显式生成 `.bin` 和对应的 `.elf`。以下检查无需连接掌机。

```sh
make -C native arcade.bin game.bin snake.bin pawdrop.bin all sdvideo video
python3 native/check_convert_sd.py
uv run --python 3.12 --with pyusb python native/check_video_usb.py

cd native
uv run --python 3.12 --with unicorn python check_arcade.py
uv run --python 3.12 --with unicorn python check_arcade_video.py
```

前两项检查覆盖视频转码和 USB 接口兼容性。后两项用 Unicorn 模拟菜单操作、游戏进出和视频续播。按需替换最后一条命令中的脚本名。

| 检查内容 | 脚本 |
| --- | --- |
| 喵爪反应赛、贪吃蛇、喵星方块、空战王牌 | `check.py`、`check_snake.py`、`check_drop.py`、`check_sky.py` |
| 独立播放器 | `check_sdvideo.py`、`check_video.py` |
| 长按进入下载模式 | `check_update.py` |

模拟检查覆盖固件逻辑。屏幕显示、蜂鸣器音量、实际读卡和 USB 刷写仍需在掌机上验证。

## MicroPython 版喵爪反应赛

先确认掌机上的 MicroPython 支持从 `/sd` 启动，且卡上没有同名文件。将 [boot.py](boot.py) 和 [main.py](main.py) 复制到 SD 卡根目录，安全弹出后插入掌机并复位。

短按 A 或 B 后松开，等背光亮起或听到持续高音再按一次，连续成功 5 次过关。待机时按 ↑ 可开启屏幕显示。开机时按住 B 可跳过游戏，移走这两个文件即可卸载。
