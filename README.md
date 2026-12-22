<p align="center"><img src="docs/icon.png" width="84" alt="KazeBar 四叶风扇图标"></p>
<h1 align="center">KazeBar · 风栖</h1>
<p align="center">在 Mac 菜单栏看温度、调转速。支持单风扇和双风扇布局，不占用 Dock。</p>

## 下载

**macOS 13 或更高版本**　·　[0.3.0 Beta 1 发布说明](https://github.com/lixon5110/KazeBar/releases/tag/v0.3.0-beta.1)　·　[SHA-256 校验值](https://github.com/lixon5110/KazeBar/releases/download/v0.3.0-beta.1/SHA256SUMS.txt)

打开 ** → 关于本机**，根据“芯片”或“处理器”选择安装包。

| 关于本机显示 | 下载 DMG |
| --- | --- |
| **芯片** 为 Apple M 系列 | [**Apple 芯片版 · ARM64**](https://github.com/lixon5110/KazeBar/releases/download/v0.3.0-beta.1/KazeBar-0.3.0-Apple-Silicon-arm64.dmg) |
| **处理器** 为 Intel | [**Intel 版 · x86_64**](https://github.com/lixon5110/KazeBar/releases/download/v0.3.0-beta.1/KazeBar-0.3.0-Intel-x86_64.dmg) |

> **公开测试版**　两版都已在 macOS 上构建并从 DMG 启动。调速和恢复通过了模拟控制器测试，尚未在实体单风扇、双风扇 Mac 上验证。部分机型只允许查看数据。没有内置风扇的 Mac（如 Apple 芯片版 MacBook Air）无需安装。

## 安装

<p align="center"><img src="docs/install.svg" width="560" alt="安装示意图，将左侧 KazeBar 拖进右侧的应用程序文件夹"></p>

1. 在“下载”文件夹双击 DMG。把左边的 **KazeBar** 拖到右边的 **应用程序（Applications）**。复制完成后推出磁盘映像。
2. 从“应用程序”打开 KazeBar。点菜单栏的四叶风扇图标展开面板。首次打开只监测，查看温度和转速不需要管理员权限。
3. 本测试版使用临时签名（ad hoc），尚未取得 Apple Developer ID 签名和公证。若 macOS 无法验证开发者，请先核对来源和校验值。确认信任后，可在“系统设置 → 隐私与安全性”中找到 KazeBar 并点“仍要打开”。若系统报告文件损坏、恶意软件或校验不符，请停止安装。

<details>
<summary>如何核对 DMG 校验值</summary>

在“终端”中执行下面的命令，将输出与 [SHA256SUMS.txt](https://github.com/lixon5110/KazeBar/releases/download/v0.3.0-beta.1/SHA256SUMS.txt) 中同名文件的值逐字比对。

```sh
shasum -a 256 ~/Downloads/KazeBar-0.3.0-*.dmg
```

</details>

## 软件截图

以下截图来自 macOS 上运行的 KazeBar 0.3 测试面板。温度、转速、应用规则和自检结果使用演示数据。点图可查看原图。

### 单风扇与双风扇

<p align="center">
  <a href="docs/single-light.png"><img src="docs/single-light.png" width="186" alt="浅色单风扇面板，实时转速与手动滑杆"></a>
  <a href="docs/single-dark.png"><img src="docs/single-dark.png" width="186" alt="深色单风扇面板，手动目标和倒计时"></a>
  <a href="docs/dual-light.png"><img src="docs/dual-light.png" width="186" alt="浅色双风扇面板，两个独立仪表和联动滑杆"></a>
  <a href="docs/dual-dark.png"><img src="docs/dual-dark.png" width="186" alt="深色双风扇面板，目标已达和恢复并退出按钮"></a>
</p>

### 智能调速与历史

<p align="center">
  <a href="docs/rules.png"><img src="docs/rules.png" width="248" alt="智能调速，按应用指定全速或性能模式"></a>
  <a href="docs/curve.png"><img src="docs/curve.png" width="248" alt="拖动四个温度曲线节点，预览双风扇的目标转速"></a>
  <a href="docs/history.png"><img src="docs/history.png" width="248" alt="查看温度和两只风扇五分钟内的转速变化"></a>
</p>

### 设置、自检与无风扇提示

<p align="center">
  <a href="docs/settings.png"><img src="docs/settings.png" width="248" alt="菜单栏显示、登录启动与定时恢复设置"></a>
  <a href="docs/self-test.png"><img src="docs/self-test.png" width="248" alt="双风扇自检示例，逐只对比实测偏差并确认恢复系统调速"></a>
  <a href="docs/fanless.png"><img src="docs/fanless.png" width="248" alt="没有检测到内置风扇时的提示和重新检测按钮"></a>
</p>

## 快速上手

中央数字和绿色弧线显示实测 RPM，圆点标出目标。右上角显示可读取的 CPU 和 GPU 温度中的最高值。

| 模式 | 怎么用 |
| --- | --- |
| **自动** | 由 macOS 调速。点“自动”或“恢复自动”可随时结束本次控制。 |
| **均衡** | 按温度曲线调节。默认从 55 °C 开始，78 °C 全速，降到 51 °C 后交还系统。 |
| **性能** | 比均衡提前 7 °C 提速，适合编译、剪辑或游戏。 |
| **极速** | 每只风扇按自己的最高转速运行。默认 3 分钟，右键菜单栏可直接选 1、3 或 5 分钟。 |

- **手动设置 RPM**　拖动滑杆或输入数字，点“应用转速”。双风扇默认按各自可调范围的相同比例联动，点“已联动”可分开调节。“已达目标”表示每只风扇的实测转速都接近目标。
- **设置时长**　齿轮内可选 5、15 或 30 分钟，默认 15 分钟。更新手动转速会重新计时。要切换到另一种模式，先点“恢复自动”。
- **菜单栏和登录**　在齿轮内自由组合图标、温度和最高转速。隐藏后可按 ⌘ 空格搜索 KazeBar 重新打开。登录时启动默认关闭，打开后只启动监测。若显示“前往系统设置批准登录项”，按系统提示操作。
- **收起与退出**　右上角 × 只收起面板。调速会继续计时。点底部红色退出按钮或按 ⌘Q 会先尝试恢复自动调速。卸载前先关闭登录启动并退出，再把应用移入废纸篓。

## 打开某个应用时自动全速

例如让 Blender 在渲染时加快散热。

1. 点右上角的曲线图标，选 **添加应用**，从“应用程序”选择 Blender。
2. 在它右侧选 **全速**。也可以给 Final Cut Pro 选“性能”，给办公软件选“系统自动”。
3. 需要仅按应用调速时，关闭“基础温度曲线”和“电源联动”。按需选择退出应用后的延时散热时长。
4. 点 **启用智能调速**，完成本次管理员授权。打开 Blender 即触发，已打开的应用也会匹配。切到别的窗口仍然有效，彻底退出应用才会解除匹配。

**规则只在已授权的 5、15 或 30 分钟内运行。** 收起面板后仍然有效。到时、停用、睡眠或退出后停止，下一次需要重新启用。应用规则优先于电源联动和基础曲线。多个应用同时运行时，按全速、性能、均衡、系统自动的顺序选择。

## 智能散热

- **编辑曲线**　拖动四个节点，或选中节点后用方向键、滑杆微调。百分比对应每只风扇从最低到最高的可调范围。保存前可查看预计 RPM。调速期间曲线只读。
- **智能预冷**　CPU 或 GPU 负载骤升、持续高负载，或 10 秒内升温至少 10 °C 时，提前提高散热目标。GPU 负载不可用时显示“—”，其他可用数据继续参与判断。
- **电源联动**　有内置电池的 Mac 接通电源时用性能模式，使用电池时用节能曲线。此选项默认关闭。
- **延时散热**　最后一个匹配的应用退出后，最多继续散热 30 秒、1 分钟或 2 分钟。降至 45 °C 时提前结束延时。可选“关闭”。
- **历史记录**　点右上角的时钟图标，选择最近 5 分钟、30 分钟或 1 小时。移动指针或用方向键查看读数。数据约每 5 秒采集一次，只保留在本机内存中，退出即清空。

## 第一次调速前

建议在低负载下打开 **设置 → 风扇自检**。自检需要热状态正常、温度低于 65 °C 且每只风扇都有可提速余量。助手短暂提高目标，连续读取实际转速，再核对系统是否已经接管。可随时取消。点“复制结果”会将最近两次采样和恢复结果写入剪贴板，方便自行保存。

调速依赖 AppleSMC 的非公开接口。请退出其他调速工具，避免在高负载下压低转速。温度达到 85 °C、系统热压力过高、监测中断、实测转速持续偏离目标或系统即将睡眠时，助手会尝试恢复自动调速。**如提示无法确认恢复，请停止高负载任务并重新启动 Mac。**

调速和自检需要 macOS 管理员确认。KazeBar 不保存密码，不安装常驻提权服务，不请求辅助功能、录屏或完全磁盘访问权限。应用规则和采样数据均在本机处理，不会自动上传。

[单风扇和双风扇实机测试](docs/hardware-test.md)　·　[测试范围与源码构建](docs/verification.md)　·　[构建记录](https://github.com/lixon5110/KazeBar/actions/workflows/macos.yml)　·　[反馈问题](https://github.com/lixon5110/KazeBar/issues)
