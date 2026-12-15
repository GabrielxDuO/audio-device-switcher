# 发布 Windows 便携版

## 构建与验收

运行 `build.bat`，或在 GitHub Actions 的 **Build** 页面选择 **Run workflow**。
推送到 `main`、向 `main` 提交拉取请求、推送版本标签也会运行同一套构建和测试。
本地构建将两个独立的便携程序写入 `dist\`，Actions 的 **Artifacts** 区域可分别下载同名 EXE。

- `AudioDeviceSwitcher.exe` 提供设备面板和托盘菜单。
- `AudioDeviceSwitcherLite.exe` 只提供托盘菜单。

两个版本共用同一套自绘菜单。构建脚本运行 CTest 后，`scripts\verify-portable.ps1` 会逐个检查 EXE 的 x64 GUI 格式和 DLL 导入表，再将每个 EXE 单独复制到临时目录，仅保留 Windows 系统路径，运行 `--self-test`。任一检查失败或自检超过 15 秒都会阻止上传。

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
