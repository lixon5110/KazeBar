<p align="center"><img src="docs/icon.png" width="88" alt="KazeBar 四叶风扇图标"></p>
<h1 align="center">KazeBar · 风栖</h1>
<p align="center">在 Mac 菜单栏查看风扇转速，手动调节或按温度和应用自动提速。</p>

## 下载

**macOS 13 或更高版本** · [0.2.0 Beta 1 发布说明](https://github.com/lixon5110/KazeBar/releases/tag/v0.2.0-beta.1) · [SHA-256 校验值](https://github.com/lixon5110/KazeBar/releases/download/v0.2.0-beta.1/SHA256SUMS.txt)

打开屏幕左上角的 ** → 关于本机**，按下表选一个 DMG。

| 关于本机 | 安装包 |
| --- | --- |
| **芯片** 为 Apple M 系列 | [下载 Apple 芯片版 · ARM64](https://github.com/lixon5110/KazeBar/releases/download/v0.2.0-beta.1/KazeBar-0.2.0-Apple-Silicon-arm64.dmg) |
| **处理器** 为 Intel | [下载 Intel 版 · x86_64](https://github.com/lixon5110/KazeBar/releases/download/v0.2.0-beta.1/KazeBar-0.2.0-Intel-x86_64.dmg) |

> 这是公开测试版。两版均已在 macOS 上构建并从 DMG 启动，调速与恢复使用模拟控制器验证，尚未实测物理风扇写入。部分机型或系统只允许查看转速。没有内置风扇的 Mac（如搭载 Apple 芯片的 MacBook Air）无需安装。

## 软件截图 · 0.3 预览

下方为即将发布的 0.3 版预览，当前下载提供 0.2 版。截图来自 macOS 上运行的 KazeBar 0.3 测试面板。温度、转速、应用规则和自检结果使用演示数据。点图可查看原图。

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

## 安装

<p align="center"><img src="docs/install.svg" width="560" alt="安装示意图，将左侧 KazeBar 拖进右侧的应用程序文件夹"></p>

1. 在“下载”文件夹双击 DMG。把左侧的 **KazeBar** 拖入右侧的 **应用程序（Applications）**，等复制完成后推出磁盘映像。
2. 从“应用程序”打开 KazeBar。点击菜单栏上的四叶风扇图标，就能展开或收起面板。应用不占用 Dock。
3. 此版本采用本地临时签名（ad hoc），尚无 Apple Developer ID 签名和公证。若 macOS 无法验证开发者，请先核对下载来源和校验值。确认信任后，可在“系统设置 → 隐私与安全性”中找到 KazeBar，点“仍要打开”。若系统报告文件损坏、恶意软件或校验不一致，请停止安装。

<details>
<summary>如何核对下载的 DMG</summary>

在“终端”中执行以下命令，将对应文件的结果与发布页的 [SHA256SUMS.txt](https://github.com/lixon5110/KazeBar/releases/download/v0.2.0-beta.1/SHA256SUMS.txt) 逐字比对。无需管理员权限。

```sh
shasum -a 256 ~/Downloads/KazeBar-0.2.0-*.dmg
```

</details>

## 调节转速

- **看转速**　中央数字和绿色弧线显示实测 RPM，弧线上的圆点指向目标值。右上角显示可读取的处理器和图形芯片传感器中的最高温度。
- **设目标**　拖动滑杆，或在右侧直接输入 RPM。双风扇默认按各自可调范围的相同比例联动。点击“已联动”可分开调节，再点“应用转速”一起生效。
- **看反馈**　“等待响应”表示风扇还在变速。“已达目标”表示所有风扇的实测转速都已接近设定值。初次试用建议在低负载下选 5 分钟，小幅提高转速，确认读数变化后点“恢复自动”。
- **设定时长**　在齿轮设置中选择 5、15 或 30 分钟，默认 15 分钟。点击“更新转速”会重新计时。右上角的 × 只收起面板，计时仍会继续。
- **显示或隐藏**　设置可隐藏菜单栏图标，也可在图标旁显示当前最高转速。隐藏后按 ⌘ 空格搜索 KazeBar，或从“应用程序”重新打开。
- **退出**　点右下角红色电源按钮，或右键菜单栏图标选择退出。面板打开时也可按 ⌘Q。手动调速中按钮显示“恢复并退出”。卸载前先退出，再把应用移入废纸篓。

## 智能调速

点击面板右上角的曲线图标，在“智能调速”页选择温度曲线或添加应用规则。

- **温度曲线**　在 55 °C 开始提速，在 78 °C 达到每只风扇的最高转速。降温时分步减速，降到 51 °C 后由系统继续调速。
- **应用全速**　添加剪辑、渲染或游戏应用。任意指定应用在运行时，各风扇以自身最高转速为目标。全部退出后继续按温度曲线调速。温度曲线关闭时则交还系统。
- **启用时长**　点击“启用智能调速”并通过 macOS 授权。规则会在这次 5、15 或 30 分钟的会话内运行，收起面板也有效。可随时停用。

如果你有带风扇的 Mac，可以用只读脚本记录每只风扇是否实际响应和恢复。 [单风扇和双风扇实机测试说明](docs/hardware-test.md)

## 权限和安全

查看转速和调整设置无需管理员权限。启动一次手动或智能调速时，macOS 会请求管理员确认。KazeBar 不保存密码，不安装常驻后台服务，不申请辅助功能、录屏或完全磁盘访问权限，也不上传数据。

调速依赖 AppleSMC 的非公开接口。请先退出其他风扇控制软件，避免在高负载下压低转速。检测到温度达到 85 °C、系统热压力过高、监测中断、转速持续偏离目标或系统即将睡眠时，助手会尝试恢复自动调速。**如提示无法确认恢复，请停止高负载任务并重新启动 Mac。**

[测试范围与源码构建](docs/verification.md) · [查看两种架构的构建记录](https://github.com/lixon5110/KazeBar/actions/workflows/macos.yml) · [反馈问题](https://github.com/lixon5110/KazeBar/issues)
