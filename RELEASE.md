# 构建与发布 Windows 便携版

## 构建与验收

在 Windows x64 上准备 CMake 3.20+、Ninja 和 x64 MinGW-w64 GCC（POSIX 线程、UCRT，含 `windres` 和 `objdump`）。将工具加入 PATH 后，在项目根目录运行

```powershell
.\build.bat
```

中间文件与测试程序位于 `build\mingw-x64\`。也可以在 GitHub Actions 的 [Build](https://github.com/GabrielxDuO/audio-device-switcher/actions/workflows/build.yml) 页面选择 **Run workflow**。
推送到 `main`、向 `main` 提交拉取请求、推送版本标签也会运行同一套构建和测试。
本地构建将两个独立的便携程序写入 `dist\`，Actions 的 **Artifacts** 区域可分别下载同名 EXE。

- `AudioDeviceSwitcher.exe` 提供设备面板和托盘菜单。
- `AudioDeviceSwitcherLite.exe` 只提供托盘菜单。

CTest 覆盖系统配色、不同缩放比例下的菜单渲染、角色映射、设备重名、长提示文字、面板操作、Lite 菜单命令、刷新合并、连续切换、切换失败、重连和两个 EXE 的启动自检。

运行 CTest 后，`scripts\verify-portable.ps1` 会逐个检查 EXE 的 x64 GUI 格式和 DLL 导入表，再将每个 EXE 单独复制到临时目录，仅保留 Windows 系统路径，运行 `--self-test`。任一检查失败或自检超过 15 秒都会阻止上传。

GitHub 托管的 Windows Server 构建机无法覆盖桌面音频交互。发布前建议在 Windows 10 和 11 x64 上分别试用两个 EXE，检查托盘、设备插拔、播放与录制切换、通信设备以及 Ctrl 联动。使用完整版时还应检查左键面板。

## 发布到 GitHub Releases

1. 修改 `CMakeLists.txt` 中的项目版本，并在 `CHANGELOG.md` 顶部增加对应条目，例如 `## [3.0.0] - YYYY-MM-DD`。
2. 将改动合入 `main`，确认目标提交的 **Build** 通过。
3. 在这个提交上打标签并推送。以下命令以 3.0.0 为例。

```sh
git tag -a v3.0.0 -m "Release v3.0.0"
git push origin v3.0.0
```

只有推送 `vX.Y.Z` 标签才会执行发布任务。它会下载本次构建验证过的两个 EXE，分别核对原始文件名和版本号，再用更新日志中的对应条目创建公开 Release，附上这两个文件。任一文件缺失或校验不通过都会停止发布。

## 实现与致谢

项目使用 C++17 和 Win32。两个版本共用自绘菜单，图标、清单、版本信息和翻译均内置。Lite 使用 Win32 工作线程和系统 UCRT，省去设备面板及静态 C++ 运行库。

后台线程复用 Core Audio 枚举器，接收设备插拔及默认值变化，在系统唤醒时重新连接。界面读取缓存快照，切换请求依次执行，退出前回收后台线程。

托盘交互、后台刷新及便携构建思路参考了 [BatteryHub](https://github.com/krisgfx9/Wireless-Device-Battery-Monitor)。本项目独立实现，采用 [MIT 许可证](LICENSE)。
