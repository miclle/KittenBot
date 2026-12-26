# 喵比特掌机游戏

适用于 KittenBot MeowBit XUEERSI（STM32F401xE，160 × 128）。

## 三合一游戏菜单 · Arcade.uf2

开机进入 **MEOW ARCADE**。按 ↑ 或 ← 选上一项，按 ↓ 或 → 选下一项，可以从第一项循环到最后一项。按 A 进入游戏标题页，松开后再按 A 开局。

| 菜单 | 游戏 | 操作 |
| --- | --- | --- |
| SNAKE | 贪吃蛇 | 方向键转向，B 暂停或继续 |
| PAW DROP | 喵星方块 | 左右移动，A 旋转，↓ 加速，↑ 直接落地，B 暂停或继续 |
| QUICK PAW | 喵爪反应赛 | 按 A 后等待，看到 GO! 再按 A |

### 返回游戏列表

- **贪吃蛇、喵星方块进行中**，短按 B 暂停，看到 `A MENU` 后按 A 返回。如果想继续当前对局，按 B。也可以长按 B 约 1.1 秒直接返回。
- **标题页、结束页或通关页**，看到 `B MENU` 后短按 B 返回。
- **喵爪反应赛**，随时短按 B 返回，等待信号或显示成绩时也有效。

返回会结束当前对局，光标停留在刚才的游戏上。贪吃蛇和喵星方块的最高分保留至断电或复位。菜单里短按 B 可重新初始化屏幕。下文各独立版的标题页 B 键刷新功能在合集里移到了主菜单。

[菜单源码](native/arcade.c) 与三个游戏共用一块 40,960 字节的屏幕缓冲区，切换游戏不会重新初始化 USB 或屏幕。模拟检查命令为 `cd native && uv run --with unicorn --python 3.12 python check_arcade.py`。检查了 56 帧画面和 11 次游戏进出，覆盖四向循环选择、暂停和继续、暂停后按 A 返回、长按 B 返回，标题页和结束页短按 B 返回，以及喵爪反应赛中等待信号和显示成绩时短按 B 返回。

实机验证通过。贪吃蛇、喵星方块和喵爪反应赛都能正常返回游戏列表，并可从列表切换到其他游戏。

已从旧合集通过 USB 直接刷入，同一台喵比特的更新接口已重新上线。旧版备份为 `backup/Arcade-hold-b.uf2`。`Arcade.uf2` 的 SHA-256 为 `5ac909d76516e899ba567558b69b0d8f15b5047737963d10d7532a7fddf2ccdb`。

## 在 Mac 上免按键更新

保持 USB 数据线连接，只接一台喵比特。在本目录执行以下任一命令，游戏运行时也能更新。更新会结束当前对局并清空本次开机的最高分。

- **`make -C native flash-arcade`** 构建并刷入三合一菜单。只刷已有合集可执行 `python3 native/flash.py Arcade`。

以下命令会把合集替换成一个独立游戏。平时直接在掌机菜单里切换即可。

- `make -C native flash-drop` 构建并刷入喵星方块。
- `make -C native flash` 构建并刷入贪吃蛇。
- `make -C native flash-paw` 构建并刷入喵爪反应赛。
- 只刷已有文件可用 `python3 native/flash.py Snake`、`python3 native/flash.py QuickPaw` 或 `python3 native/flash.py PawDrop`。

合集和三个独立版都带有 USB 更新接口。脚本用 [dfu-util](https://dfu-util.sourceforge.net/dfu-util.1.html) 按接口名和序列号请求重启，确认 `ARCADE-F4` 下载盘的板型后写入 UF2，再等待游戏的 USB 接口重新上线。只接受本项目格式的应用区固件，范围为 `0x08010000` 至 `0x0801FFFF`。启动程序和 SD 卡保持原样。后续游戏需要保留 `native/usb/update.c` 的初始化与轮询。

已在本机从运行中的新版贪吃蛇免按键进入下载模式，读回 12,032 字节应用数据并与本地 UF2 逐块比对一致。再次写入后，同一序列号的更新接口重新上线，实机标题画面正常。

若接口未识别，可在任意游戏标题页（合集请先用 A 进入游戏）长按 **↓** 约 2.5 秒进入下载模式，再运行上面的命令。此备用方式已通过模拟，未单独做实机验证。若游戏卡死或仍运行旧固件，按下文的 A + RESET 方式恢复。

## 喵星方块 · PawDrop.uf2

按 A 开始或重玩。开局后，左右移动，A 顺时针旋转，按住 ↓ 加速，↑ 直接落到下方空心轮廓的位置，B 暂停或继续。标题页按 B 可重新初始化屏幕。

- 在 11 × 15 的场地上拼合两格、三格和五格积木。整行填满后消除，上方各行一起下移。右侧 PREVIEW 显示下一块。新积木没有空间出现时结束。
- 每消除 4 行，预览区会出现一颗金星。金星落地时清除以落点为上边中心的 3 × 3 区域，每清一格加 5 分。每次落地得 1 分，同时消除多行另加 100 × 行数的平方。速度每 4 行升一级，最高 8 级。
- 使用 [pawdrop.c](native/pawdrop.c) 和连续写屏驱动。[check_drop.py](native/check_drop.py) 用模拟按键与预设棋盘检查 16 帧，覆盖移动、旋转、落地、双行消除、星星奖励、暂停恢复、结束和重开。运行命令为 `cd native && uv run --with unicorn --python 3.12 python check_drop.py`。
- 已从贪吃蛇免按键刷入，同一台设备的 USB 更新接口已重新上线。固件 SHA-256 为 `094f8458f4667928b948a05688eba5e7b7cef21ba912f0977da9be87a4d5c35f`。

## 贪吃蛇 · Snake.uf2

按 A 开始，十字键转向，B 暂停或继续，结束后按 A 重玩。标题页按 B 可重新初始化屏幕。独立版不需要 SD 卡，游戏时没有 USB 串口。

- 每局从 4 格长开始。第一个红苹果就在前方，后续苹果随机出现在空格里。
- 每吃一个苹果得 1 分，蛇身加长 1 格。左上角是得分，右上角 BEST 记录本次开机的最高分。
- 撞墙或撞到蛇身结束，占满 19 × 13 的场地获胜。不能直接掉头，可以连续输入两个转弯。
- 初始每步 345 毫秒，每得 1 分缩短 9 毫秒，最快每步 165 毫秒。

贪吃蛇采用连续写屏。屏幕初始化时设置一次 128 × 160 写入窗口，随后按列连续发送 RGB565 数据，每帧 40,960 字节，暂停和继续也不插入额外的窗口指令。传输方式参照 [ST7735S 手册第 9.7.1 节](https://focuslcds.com/wp-content/uploads/Drivers/ST7735S.pdf#page=51)。

- 实机复测通过，暂停、继续和第二局均未再出现画面下移。模拟测试检查了 122 帧，包含 50 轮额外的暂停和继续。
- 当前 `Snake.uf2` 的 SHA-256 为 `819db548d03957d4f71054fbc3c077711b351d923ba95b5ed832c4b7680afabb`。
- 加入 USB 更新前的连续写屏版保存在 `backup/Snake-continuous.uf2`，SHA-256 为 `8b5f777c3f0cbbcaf1863346aeacc6cd771812acb25c925abd8e74ddf67a64f1`。
- 原版 `backup/Snake-first.uf2` 的移动、吃苹果和暂停功能可用，实机曾出现分数栏下移、颜色异常。

在 `native` 目录执行 `make snake` 构建，再执行 `uv run --with unicorn --python 3.12 python check_snake.py` 模拟按键并检查 SPI 画面数据。共用屏幕驱动见 `board.h`，游戏源码见 `snake.c`。

## 喵爪反应赛 · QuickPaw.uf2

开机时应出现四边连续的白框、蓝色猫脸和 PRESS A，两灯同步闪烁。短按 A 松开，在红灯 WAIT 阶段等待，看到绿色 GO! 立即再按 A。连续成功五次过关，首轮限时 900 毫秒，每轮缩短 100 毫秒。待机时按 B 可重新初始化屏幕并重发当前画面。独立版无声，不依赖 SD 卡，游戏运行时不提供 USB 串口或存储服务。

新版已通过 27 帧模拟测试，尚未刷到实机。SHA-256 为 `8335dcbc3e9ef92c09f036ebf276455e9a3aa47e029203dce625ed6700b60968`。加入 USB 更新前的整帧版 `backup/QuickPaw-full.uf2` 已确认实机画面完整，SHA-256 为 `cd7f4ad5d06bd08d207615a3ef79b7903d8761e527f2b823571f7992baeb5f8f`。

## 手动下载与恢复

本机下载盘为 `ARCADE-F4`，`INFO_UF2.TXT` 中的 Board-ID 为 `XUEERSI-MEOWBIT`，启动程序为 UF2 v2.8.0 W。保持 USB 连接，按住 A 并短按 RESET，等待 5 秒再松开 A 即可尝试进入下载模式。确认下载盘和板型后，每次只向下载盘拷贝一个 UF2 文件，保持供电直至自动退出。普通 SD 卡卷 `NO NAME` 不用于刷机。

- `Snake.uf2` 和 `QuickPaw.uf2` 共用整帧刷新驱动。依照本机 CF2 配置，使用 SPI2 和 MADCTL 0x40。屏幕坐标 (x, y) 对应控制器的第 y 列、第 x 行。每帧一次性发送 128 × 160 个 RGB565 像素。
- `backup/QuickPaw-first.uf2` 是第一版，实机曾显示错位和右侧噪点。
- 本机原应用区的备份 `backup/Meowbit-MicroPython-20201023.uf2` 仅保存在本地，未上传到仓库。备份范围从 0x08010000 到 0x0807FFFF。原应用已在刷入前读回两次并与下载盘镜像比对，尚未实测恢复。该备份不包含启动程序、外部 Flash 或 SD 卡内容。

### 构建与验证

首次克隆后，运行游戏模拟测试前先在项目根目录执行 `make -C native arcade.bin game.bin snake.bin pawdrop.bin`。仓库已包含 UF2 固件，直接运行 `make -C native` 可能跳过测试所需的 `.bin` 和 `.elf` 文件。

- 构建用 `make -C native`，需要 Arm GNU 工具链和 Python 3。首次构建会下载 [TinyUSB 0.18.0](https://github.com/hathach/tinyusb/releases/tag/0.18.0) 并校验 SHA-256，许可见 [TinyUSB-LICENSE.txt](native/TinyUSB-LICENSE.txt)。免按键更新需安装 `dfu-util`。
- 在 `native` 目录执行 `uv run --with unicorn --python 3.12 python check_update.py` 检查合集和三个独立版的长按时长、松开重计时和复位标志。
- 在 `native` 目录执行 `uv run --with unicorn --python 3.12 python check.py`，检查 UF2 分块、向量、按键时序、显示窗口和模拟发送的像素数据。测试使用模拟 GPIO 和毫秒计时，不验证实物屏幕。
- 板级依据见 [KittenBot 启动程序](https://github.com/KittenBot/uf2-meowbit) 和 [MicroPython 屏幕驱动](https://github.com/KittenBot/micropython_meowbit/blob/uf2/ports/stm32/screen.c)。

## 喵爪反应赛 · MicroPython 版

用 A 或 B 键、蜂鸣器和屏幕背光玩，连续成功五次过关。

1. 待机时屏幕背光关闭，短按 A 或 B 后松开，会听到一声短音。
2. 松开后等待 1.1 至 3.7 秒，不要抢按。
3. 屏幕背光亮起或听到持续高音时，立刻再按 A 或 B，声音会停下。第一轮限时 2.5 秒，每次成功缩短 0.35 秒，第五轮限时 1.1 秒。
4. 清脆的短音响几声就代表连中几次。抢跑或超时会响三声低音，连胜清零。第五次成功后会响五声短音，再响一声长音。等一秒再按键开始下一轮。

### SD 卡安装

把本目录的 `boot.py` 和 `main.py` 一起放在 SD 卡根目录，保留板上的 MicroPython。此版固件从 `/sd` 启动时由 `boot.py` 调用游戏。不要覆盖其他卡上已有的同名文件。电脑写入后先卸载卷再复位。

- 默认用背光提示时机，无需看清画面。待机时短按方向键 ↑ 可尝试开启屏幕显示。屏幕异常时重启即可恢复默认模式。
- 开机时按住 B 可跳过游戏。串口调试时也可以用 Ctrl+C 停止游戏。
- 移走卡上的这两个文件即可撤销游戏安装。原有 `/flash` 里的打地鼠程序独立保存。
- `screen_test.py` 是单独的屏幕测试脚本，不参与开机启动。
