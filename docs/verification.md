# KazeBar 的测试范围

[返回下载和安装说明](../README.md) · [macOS 构建记录](https://github.com/lixon5110/KazeBar/actions/workflows/macos.yml)

## 已验证的部分

| 范围 | 检查内容 |
| --- | --- |
| 原生应用 | 在 Apple 芯片和 Intel 的 macOS 环境分别编译，检查主程序和助手的架构、签名完整性及 Info.plist。 |
| 菜单栏 | AppKit 验证应用不出现在 Dock，收起面板、隐藏图标、重新打开面板和恢复图标均可用。 |
| 控制页面 | macOS 的 WKWebView 渲染单风扇、双风扇、深浅色、设置及无风扇状态。另用 WebKit 和 Chromium 分别检查 92 种布局、键盘操作、滑杆、独立调节、联动及连续 100 次刷新。 |
| 助手 | 测试替换文件、符号链接、带空格和引号的路径、临时文件清理。测试面板用普通用户身份调用模拟助手，经过 AppleScript 和本机套接字验证设置、更新、恢复、模拟休眠和退出。 |
| 控制逻辑 | 检查 16,384 种转速编码和 16,384 种 Intel 位掩码，执行 100 次模拟控制循环、91 个延迟写入和取消用例、44 组单风扇及双风扇连接测试。 |
| DMG | 通过 hdiutil 校验并只读挂载，检查“应用程序”快捷方式、Finder 布局、应用签名和两个可执行文件的一致性，从映像启动正式应用进行只读监测。 |

主程序在构建时嵌入面板和助手的 SHA-256 值。调速前先检查助手文件，系统授权后再校验临时副本。助手只在本次调速期间运行，连接只接受心跳、设定转速、启用智能调速和停止四类消息。面板无法指定要执行的命令或要读写的硬件键。

### 智能调速

在两种架构的 macOS 上运行原生面板与模拟助手，验证系统自动待命、匹配运行中的应用、交还系统和停止。控制层另执行 12 组单风扇与双风扇会话测试，覆盖温度曲线、应用全速、降温恢复、重复触发及传感器失联。公开安装包仍需要实体设备确认风扇响应。 [实机测试步骤与读数记录](hardware-test.md)

## 实机验证边界

GitHub 托管的 macOS 环境在 AppleSMC 访问上受限。测试期间，Apple 芯片环境没有提供可访问的控制器，Intel 环境可以读到一个风扇通道。测试只读取了这些环境的控制器信息，没有写入任何物理风扇。管理员授权脚本通过编译检查，自动化测试时去掉授权步骤，并用测试专用助手代替硬件。

**仍需在具体机型上验证首次打开、管理员弹窗、物理风扇响应以及恢复系统接管。** 测试使用的模拟数据和测试助手不会编入分发的应用。应用使用临时签名，没有 Apple Developer ID 签名和公证。编译和签名完整性检查通过，并不代表 Apple 已审核。

### 只读检查

安装后可在终端运行以下命令。它不要求管理员权限，不改变风扇设置，也不联网。

```sh
/Applications/KazeBar.app/Contents/MacOS/KazeBar --diagnose
```

- `Bundled helper integrity OK` 表示调速助手与构建时的文件一致。
- `ok` 表示读取到了所需信息。是否允许实际写入仍由固件和系统决定。
- `fanless` 表示控制器报告没有风扇。遇到 `offline` 或 `AppleSMC unavailable` 表示当前无法访问控制器。
- `readOnly`、`translated`、`inUse`、`hot` 分别提示调速信息不完整、程序正通过 Rosetta 运行、控制器已被占用或温度保护已触发。
- 输出中的 `peak -1 C` 表示没有可读的温度通道。这时面板显示 macOS 报告的热状态。

### 在自己的 Mac 上试用

1. 先退出其他风扇控制工具，在低负载下确认风扇数量、实际转速和可调范围合理。系统自动模式下部分风扇可能暂时停转。
2. 将自动恢复设为 5 分钟，选择稍高于当前值且位于允许范围内的转速。双风扇可先用联动模式。只在确认来源可信、理解风险后点击“应用转速”。
3. 看实际转速是否向目标靠近。若固件拒绝写入、风扇没有响应或出现异常声音，立即点“恢复自动”，停止试用。不要关闭系统安全保护。
4. 确认面板回到“系统自动”。风扇的物理转速会逐渐变化，系统接管后不一定回到之前的数值。如果出现无法确认恢复的警报，请停止高负载任务并重新启动 Mac。

手动调速时，助手会检查控制器回读、温度、macOS 热状态和实际转速。初始响应宽限期为 15 秒。连续 6 秒没有收到主程序的心跳，或在温度达到 85 °C、系统热压力过高、控制连接断开等情况下，助手会尝试恢复系统调速并回读确认。强制终止助手、系统崩溃或固件拒绝请求都可能使恢复失败。

[报告问题](https://github.com/lixon5110/KazeBar/issues)时，可以附上 Mac 型号、macOS 版本、所用安装包和只读检查结果。请勿上传序列号、密码或含隐私信息的系统报告。

## 从源码构建

在 Mac 上安装 Xcode 命令行工具和 Python 3。用普通用户进入仓库目录。

```sh
make test
make mac
open ".build/$(uname -m)/KazeBar.app"
```

若要同时运行原生界面测试并制作本机架构的 DMG，在有桌面会话的 Mac 上执行以下命令。

```sh
KAZE_TEST_GUI=1 bash Tools/build.sh "$(uname -m)"
python3 -m venv .build/packaging
source .build/packaging/bin/activate
python3 -m pip install 'dmgbuild==2.0.0'
KAZE_LAUNCH_TEST=1 bash Tools/package.sh "$(uname -m)"
```

安装包输出到 `dist/`，测试面板截图保存在 `.build/$(uname -m)/screens/`。构建脚本支持 `arm64` 和 `x86_64`。各架构的启动测试应在对应的 Mac 上执行。

### 补充测试

```sh
python3 -m venv .build/ui
source .build/ui/bin/activate
python3 -m pip install playwright
python3 -m playwright install webkit chromium
python3 Tests/PanelTests.py webkit chromium
```

另使用 [VirtualSMC 的 42 份历史 SMC 记录](https://github.com/acidanthera/VirtualSMC/tree/ebea72683642b3f15e25f7d6f73c73e29d39222f/Docs/SMCDumps) 离线回放。记录包含 27 份单风扇、12 份双风扇、1 份无风扇和 2 份更多风扇配置。其中 35 份进入模拟调速并恢复，5 份触发温度保护，1 份显示已被占用，1 份报告无风扇。回放只验证数据解析和状态处理，不代表这些机型已通过实机测试。

```sh
mkdir -p .build
cc -std=c11 -O2 -I Core Tests/Replay.c Core/Fan.c -o .build/replay
.build/replay /path/to/SMCDumps/*.txt
```

控制器键名和写入延迟处理参考了 [Stats 的 SMC 实现](https://github.com/exelban/stats/blob/fc3033afe6ea9e746048c7d903c325db78772136/SMC/smc.swift) 和 [smctl 的 M4 Mac mini 实测记录](https://github.com/leaperone/smctl/blob/7e05b90864b1d59fc6f9f86208dec57775b412c3/docs/field-notes-m4-mini.md)。
