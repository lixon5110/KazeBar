<p align="center"><img src="docs/icon.png" width="94" alt="KazeBar"></p>
<h1 align="center">KazeBar · 风栖</h1>
<p align="center">在 Mac 菜单栏查看实际转速，按需调节每个风扇。</p>

适用于 macOS 13 及更新版本，支持 Apple 芯片和 Intel Mac。调速取决于具体机型和系统是否允许访问风扇控制器。没有内置风扇的 Mac 无需使用本工具。

## 选择版本

点击屏幕左上角的 ，打开“关于本机”。

| 看到的内容 | 选择的安装包 |
| --- | --- |
| 芯片为 Apple M 系列 | Apple 芯片版 · `arm64.dmg` |
| 处理器为 Intel | Intel 版 · `x86_64.dmg` |

版本正在验证中。完成后会在 [Releases](https://github.com/lixon5110/KazeBar/releases) 提供独立的安装包。

## 安装和使用

1. 双击对应的 DMG，把 KazeBar 拖入右侧的“应用程序”文件夹，再推出磁盘映像。
2. 从“应用程序”打开 KazeBar。在菜单栏点击四叶风扇图标即可展开或收起面板。程序不占用 Dock。
3. 绿色弧线是实测值，圆点标示目标。拖动滑杆或直接输入 RPM。双风扇可以联动或分别设置，点“应用转速”后一起生效。
4. macOS 只在开始手动控制时请求管理员确认。设置里可选 5、15、30 分钟。点击“恢复自动”可提前结束。
5. 点击右下角红色电源按钮或按 ⌘Q 退出。隐藏菜单栏图标后，用聚焦搜索 KazeBar 即可重新打开。

## 安全说明

使用未公开的 AppleSMC 接口，固件可能拒绝写入。请勿同时运行其他风扇控制软件。出现温度过高、连接中断、系统睡眠或转速持续偏离目标时，助手会尝试恢复自动控制。若提示恢复失败，请停止高负载任务并重新启动 Mac。

## 从源码构建

在 macOS 上安装 Xcode 命令行工具和 Python 3，进入项目目录后执行 `make test` 和 `make mac`。本机架构的应用会生成在 `.build/$(uname -m)/KazeBar.app`。构建过程不需要管理员权限。
