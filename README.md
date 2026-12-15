# AudioDeviceSwitcher

Windows 10 / 11 x64 的托盘音频设备切换工具。两个版本均为独立的单文件便携程序，免安装，无需管理员权限、.NET 或额外运行库。

[![Build](https://github.com/GabrielxDuO/audio-device-switcher/actions/workflows/build.yml/badge.svg)](https://github.com/GabrielxDuO/audio-device-switcher/actions/workflows/build.yml)
[![License](https://img.shields.io/badge/license-MIT-green)](LICENSE)

## 下载和使用

从 [Releases](https://github.com/GabrielxDuO/audio-device-switcher/releases/latest) 或 [Build](https://github.com/GabrielxDuO/audio-device-switcher/actions/workflows/build.yml) 的成功运行记录中任选一个 EXE 下载。

| 版本 | 左键单击托盘图标 | 右键单击托盘图标 |
| --- | --- | --- |
| 完整版 `AudioDeviceSwitcher.exe` | 打开设备面板，支持连续切换 | 打开分组菜单 |
| 精简版 `AudioDeviceSwitcherLite.exe` | 打开分组菜单 | 打开分组菜单 |

双击运行后，图标可能位于任务栏的隐藏图标区。两个版本共用单实例和开机启动项。切换版本或升级前，请先从托盘菜单退出当前程序。如果需要开机启动，请在新版本里重新勾选。

两个版本的菜单都提供播放、播放通信、录音和录音通信四个入口。选中子菜单里的设备即可切换对应的用途。按住 Ctrl 选择会同时切换同一类设备的默认和通信用途。正常情况下，菜单使用与面板一致的浅色或深色外观。系统高对比度模式和屏幕阅读器模式下会使用原生文字菜单。

## 完整版设备面板

| 操作 | 效果 |
| --- | --- |
| 单击设备名称 | 同时切换该设备的「默认」和「通信」两项 |
| 单击「默认」列 | 只切换常规和媒体用途 |
| 单击「通信」列 | 只切换通话用途 |
| 悬停设备名，或按住 Ctrl 悬停圆形按钮 | 同一行的两列一起高亮，单击即可同时切换 |
| 单击右上角刷新按钮或按 F5 | 重新连接系统音频服务并刷新设备列表 |
| 单击刷新按钮右侧的齿轮 | 打开 Windows 声音控制面板 |
| 悬停托盘图标 | 查看播放、录音各自的默认设备和通信设备 |
| 右键托盘图标 | 打开传统分组菜单，可设置开机启动或退出 |

切换后面板保持打开，可以连续选择多个设备。勾选状态来自 Windows 的实际读数，程序不发送系统通知。按 Esc、再次单击托盘图标或单击面板外部即可收起面板。

- **键盘**　上下键移动到其他设备，左右键选择默认或通信，Enter 或空格确认。Tab 可依次访问设备名、两列按钮、刷新和声音设置。设备较多时可滚动列表。
- **外观**　面板和菜单跟随 Windows 明暗模式。背景、分隔线和悬停底色使用中性灰，系统强调色用于面板图标、选中标记和焦点提示。设备名显示不全时，悬停名称即可查看全文。
- **语言与辅助功能**　支持按显示器缩放。界面跟随系统显示语言，内置简体中文、英文和日文。检测到高对比度或屏幕阅读器时，左键也会打开原生菜单。
- **开机启动**　默认关闭。启用后在当前用户的 `HKCU\Software\Microsoft\Windows\CurrentVersion\Run` 登记带引号的程序路径。移动程序后可在新位置重新勾选。删除程序前请先取消勾选。

## 构建与验证

Windows x64 上准备 CMake 3.20+、Ninja 和 x64 MinGW-w64 GCC（POSIX 线程、UCRT，含 `windres` 和 `objdump`），将工具加入 PATH 后在项目根目录运行

```powershell
.\build.bat
```

本地构建和 GitHub Actions 共用该脚本。中间文件与测试程序位于 `build\mingw-x64\`，两个独立的 EXE 位于 `dist\`。图标、清单、版本信息和翻译均内置。Lite 使用 Win32 工作线程和系统 UCRT，省去面板及静态 C++ 运行库。

CTest 覆盖系统配色、多种缩放比例下的菜单渲染、角色映射、设备重名、长提示文字、面板操作、Lite 菜单命令、刷新合并、连续切换、切换失败、重连和两个 EXE 的启动自检。验证脚本检查 PE 架构、GUI 子系统和 DLL 导入表，再把各个 EXE 分别放到空目录中，用仅含 Windows 系统目录的 PATH 运行自检。发布流程见 [RELEASE.md](RELEASE.md)。

## 故障排查

若音频服务不可用，程序会自动重试。若设备在面板打开期间断开，程序按端点 ID 校验实际设备，避免误切换到其他设备。默认设备写入使用 Windows 未公开的 `IPolicyConfig` 接口。部分应用指定了独立设备，可能不会跟随系统默认值。

在 PowerShell 中运行完整版的以下只读命令，列出活动设备、端点 ID、默认角色并检查切换接口是否可创建。输出中的设备名和 ID 可能标识本机设备，分享前可删去。

```powershell
.\AudioDeviceSwitcher.exe --list | Out-String
```

两个版本都支持 `--self-test`，检查内置资源、窗口创建和后台线程的读回流程，允许无音频服务的构建环境。两种命令均不修改默认设备，也不创建托盘图标。

## 实现与许可

采用 C++17 和 Win32。后台线程复用 Core Audio 枚举器，接收设备插拔及默认值变化，在系统唤醒时重新连接。界面只使用缓存快照，切换请求依次执行，退出前回收后台线程。

托盘交互、后台刷新及便携构建思路参考了 [BatteryHub](https://github.com/krisgfx9/Wireless-Device-Battery-Monitor)。本项目独立实现，沿用 [MIT 许可证](LICENSE)。
