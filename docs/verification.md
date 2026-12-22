# KazeBar 0.3.0 的测试范围

[下载和安装](../README.md)　·　[发布构建记录](https://github.com/lixon5110/KazeBar/actions/runs/51015565518)　·　[实机测试步骤](hardware-test.md)

两份 DMG 来自同一份[源代码](https://github.com/lixon5110/KazeBar/tree/160c234100514a39702c2d7200575e69f259a24a)，分别在 Apple 芯片的 macOS 26.7.3 和 Intel 的 macOS 15.8.3 上构建。

## 已验证的部分

| 范围 | 检查内容 |
| --- | --- |
| 原生程序 | Apple 芯片和 Intel 分开编译。检查主程序与助手的架构、签名完整性、最低 macOS 版本和 Info.plist。 |
| 菜单栏 | 用 AppKit 检查不占用 Dock、收起面板、隐藏菜单栏、从 Finder 重新打开、图标与温度及转速组合、读数丢失时的备用图标。 |
| 面板 | macOS 的 WKWebView 渲染 10 种状态。另用 WebKit 和 Chromium 各检查 140 个布局场景，覆盖键盘、滑杆、联动、规则、曲线拖动、历史记录、自检和连续 100 次刷新。 |
| 控制器 | 遍历 16,384 种 RPM 编码和 16,384 种 Intel 掩码。执行 100 次模拟控制循环、91 个延迟写入和取消场景、44 组单风扇及双风扇连接测试。 |
| 智能调速 | 检查 1,412 条自定义曲线、12 组基础智能调速会话、24 组极速计时、应用和电源切换等会话。覆盖 GPU 或 CPU 负载上升、10 秒温升、降速和延时结束。 |
| 自检 | 本地补测 660 组渐进提速、不同转速响应时间和短时读数跳变。另有 40 组模拟会话，含只有一只风扇响应、目标回读正常但实际 RPM 不变、温度过高、余量不足、取消、断联和恢复失败。另检查固件等待期间升温、传感器失联与写入前的最新系统需求。 |
| 原生交互 | 在每种架构分别编译单风扇、双风扇模拟助手。通过面板、AppleScript 和本机套接字执行设置、更新、匹配运行中的应用、极速、自检、恢复、模拟睡眠和退出。验证本地报告含两次实测值和恢复结果。 |
| 安装包 | hdiutil 校验并只读挂载，检查应用程序快捷方式、图标、签名、安装包内主程序与助手的一致性。直接从 DMG 启动正式应用进行只读监测。另在下载后核对镜像、Finder 布局、两倍分辨率背景和可执行文件。 |

### 补充回归测试

在同一版控制代码上新增了 660 组响应测试，覆盖从停转起步、两只风扇不同的提速时间和一次性读数跳变。Intel 的 macOS 15.8.3、Linux x86_64 和通过 QEMU 10.0.13 运行的 Linux ARM64 测试程序均通过。Linux 还用 AddressSanitizer、UndefinedBehaviorSanitizer 和 GCC 静态分析检查了控制代码。

[补充测试运行记录](https://github.com/lixon5110/KazeBar/actions/runs/51021569766)中的 macOS ARM64 任务因无法分配运行机器而取消，未执行这批新增用例。ARM64 模拟测试只涉及可移植的 C 控制层。实际发布包的两种架构都通过了上方发布构建中的原生面板、模拟助手、签名和挂载启动测试。

### 验证边界

GitHub 托管的 macOS 环境只做了只读硬件诊断。Apple 芯片环境无法访问 AppleSMC，Intel 环境能读到一个风扇通道，但温度读数触发保护。测试没有尝试写入托管机器的硬件。原生交互测试以普通用户身份运行，测试专用助手使用内存模拟控制器。截图中的温度、应用、转速、自检和历史数据均为演示数据，发布版不含这些测试入口。

**尚需在实体 Mac 验证**首次打开、系统管理员授权、固件是否允许写入、单风扇和双风扇实际响应、还原系统控制，以及不同机型的 GPU 负载、插拔电源和登录后启动。测试未更改托管机器的登录项，也无法代表全部 macOS 版本。安装包采用临时签名，没有 Apple Developer ID 签名和公证。

## 控制与保护

- 主程序只读 AppleSMC。用户主动调速或自检时，主程序先核对助手的 SHA-256 校验值。管理员授权后，启动脚本再校验临时目录内的副本。测试覆盖文件替换、符号链接、带引号和空格的路径以及临时文件清理。
- 主程序和助手通过本机套接字交换固定大小的消息。允许的操作为心跳、手动调速、智能调速、限时极速、自检和停止。面板不能指定硬件键名、文件路径或命令。助手会独立检查时长、曲线、传感器、风扇数量和目标范围。
- 常规调速初始响应宽限期为 15 秒。连续 6 秒没有收到主程序心跳、连接断开、控制器回读异常、温度达到 85 °C、系统热压力过高或监测丢失时，助手会尝试恢复自动调速。自检使用更严格的 65 °C 上限，并要求热状态正常。
- 助手会重复读取自动模式状态。恢复失败时保留控制记录并重试，仍不能确认会提示用户。强制终止助手、系统崩溃或固件拒绝写入都可能使恢复失败。如有警报，请停止高负载任务并重新启动 Mac。

### 曲线与优先级

基础曲线的四个节点默认为 55 °C / 30%、63 °C / 54%、71 °C / 79%、78 °C / 100%。节点之间线性插值。可选温度 40–80 °C，相邻至少 3 °C，第一个节点不晚于 65 °C。风速从 20% 到 100%，随温度单调不减，末端固定 100%。每只风扇的目标为最低转速加上可调范围乘以百分比，进入控制时保留系统原有的更高需求。应用规则、预冷和延时均未生效时，温度降到起调点以下 4 °C 就交还系统。

性能模式将当前温度加 7 °C 后查曲线，节能模式减 4 °C。温度达到 80 °C 时，启用中的温度曲线请求全速。降速采用分步控制，需求下降至少 8 个百分点后，每 5 秒最多降 12 个百分点。停止、超时和触发保护时直接开始恢复。

预冷使用整个系统的 CPU 和可用的 GPU 负载。负载增加至少 30 个百分点且达到 65%，连续两次达到 80%，或最近 10 秒内升温至少 10 °C，均可触发预冷。温度至少 40 °C 且曲线生效时，短时提高目标。单次触发保持 12 秒，持续高负载可续期。GPU 驱动未提供统计数据时，仅使用其他信号。

指定应用的规则优先于电源联动和基础模式。多个应用同时匹配时取散热需求最高者。选择“系统自动”的应用单独命中时立即交还控制。最后一个匹配应用退出后，可在 30、60 或 120 秒内逐步降低额外需求，温度降至 45 °C 时提前结束延时。更高的曲线需求仍然生效。面板上的限时极速独立计时，应用退出或电源切换不会延长计时。

## 只读检查

安装后可在终端运行下列命令。它不要求管理员权限，不改变风扇设置，也不联网。

```sh
/Applications/KazeBar.app/Contents/MacOS/KazeBar --diagnose
```

- `Bundled helper integrity OK` 表示调速助手与构建时的文件一致。`ok` 表示读取到了必要信息。是否允许写入仍取决于固件和系统。
- `fanless` 表示控制器报告没有风扇。`offline` 或 `AppleSMC unavailable` 表示当前无法访问控制器。
- `readOnly`、`translated`、`inUse`、`hot` 分别表示调速信息不完整、程序通过 Rosetta 运行、控制器已被占用或温度保护已触发。
- `peak -1 C` 表示没有可读的温度通道。这时面板显示 macOS 报告的热状态，智能调速、极速和自检不可用。

[报告问题](https://github.com/lixon5110/KazeBar/issues)时，可以附上 Mac 型号、系统版本、所用安装包和只读检查结果。请勿上传序列号、用户名、密码或含隐私信息的系统报告。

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

另使用 [VirtualSMC 的 42 份历史 SMC 记录](https://github.com/acidanthera/VirtualSMC/tree/ebea72683642b3f15e25f7d6f73c73e29d39222f/Docs/SMCDumps) 离线回放。记录包含 27 份单风扇、12 份双风扇、1 份无风扇和 2 份更多风扇配置。其中 35 份进入模拟调速并恢复，5 份触发温度保护，1 份显示已被占用，1 份报告无风扇。自检回放中 34 份通过模拟提速，6 份触发温度保护，另两份分别为已占用和无风扇。回放只验证数据解析和状态处理，无法证明物理风扇已响应。

```sh
mkdir -p .build
cc -std=c11 -O2 -I Core Tests/Replay.c Core/Fan.c -o .build/replay
.build/replay /path/to/SMCDumps/*.txt
```

控制器键名和写入延迟处理参考了 [Stats 的 SMC 实现](https://github.com/exelban/stats/blob/fc3033afe6ea9e746048c7d903c325db78772136/SMC/smc.swift) 和 [smctl 的 M4 Mac mini 实测记录](https://github.com/leaperone/smctl/blob/7e05b90864b1d59fc6f9f86208dec57775b412c3/docs/field-notes-m4-mini.md)。
