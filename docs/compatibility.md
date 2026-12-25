# Mac 风扇兼容性

[English](en/compatibility.md)　·　[下载安装包](../README.zh-CN.md#下载)　·　[实机自检步骤](hardware-test.md)　·　[提交兼容性反馈](https://github.com/lixon5110/KazeBar/issues/new?template=compatibility.yml)

KazeBar 0.5.0 Beta 1 需要 macOS 13 或更高版本。根据芯片和界面语言选择对应的安装包。能否调速，还取决于具体机型、系统版本和固件开放的 AppleSMC 接口。

## 实机记录

目前没有能同时确认「目标被接受、每只风扇实际响应、恢复系统调速」的实体 Mac 测试报告。

| 芯片 | 风扇 | 实机调速 | 实机恢复 |
| --- | --- | --- | --- |
| Apple 芯片 | 单风扇 | 待验证 | 待验证 |
| Apple 芯片 | 双风扇 | 待验证 | 待验证 |
| Intel | 单风扇 | 待验证 | 待验证 |
| Intel | 双风扇 | 待验证 | 待验证 |

没有风扇的机型无需安装。若提示“仅监测”，请保留系统自动控制。若检测到其他程序正在控制，请先退出其他调速软件。不要通过停用系统安全保护来获得写入权限。

### 如何留下有用的结果

1. 在设备空闲且温度低于 65 °C 时，按[自检步骤](hardware-test.md)操作。没有调速条件时，只需记录界面提示。
2. 点“复制结果”可获得型号标识、架构、软件与系统版本、每只风扇的初始与目标 RPM、最近两次实测和恢复状态。单看目标值变化无法判断风扇是否真的提速。双风扇需逐只核对。
3. 如果愿意分享，可[填写反馈表](https://github.com/lixon5110/KazeBar/issues/new?template=compatibility.yml)。表单提交后公开显示，请先检查内容。应用不会替你上传。仅监测、部分响应和恢复异常的结果也有参考价值。

后续记录按机型、系统版本、应用版本和风扇数量区分，附上可核对的报告。单台设备的结果不能推及全系列。遇到无法确认恢复的警报时，请先停止高负载任务并重新启动 Mac。

## 已有测试覆盖

两个语言版本在两种架构的 macOS 上都用模拟控制器跑过单风扇和双风扇流程，包括提速、切换、异常中止与恢复。构建机器的真实硬件只做读取。[查看验证范围](verification.md)

下表来自 [VirtualSMC 的 42 份历史记录](https://github.com/acidanthera/VirtualSMC/tree/ebea72683642b3f15e25f7d6f73c73e29d39222f/Docs/SMCDumps)。回放程序读取原始数据，再模拟写入和响应。表中含旧款 Intel 机型与一份虚拟机记录，部分机型无法运行 macOS 13。这里仅记录解析和保护逻辑的结果，不代表安装或实机调速兼容性。

| 风扇数 | 离线回放结果 | 记录数 | 机型标识 |
| --- | --- | --- | --- |
| 0 | 没有风扇 | 1 | `MacBook10,1` |
| 1 | 模拟调速、恢复与自检通过 | 22 | `MacBook7,1`、`MacBookAir5,2`、`MacBookAir7,2`、`MacBookPro11,1`、`MacBookPro12,1`、`MacBookPro14,1`、`MacBookPro16,3`、`MacBookPro7,1`、`MacBookPro9,2`、`MacPro6,1`、`Macmini7,1`、`Macmini8,1`、`VMware8,5`、`iMac13,1`、`iMac13,2`、`iMac14,3`、`iMac15,1`、`iMac16,1`、`iMac18,1`、`iMac18,3`、`iMac19,1`、`iMac19,2` |
| 1 | 高温下模拟调速、恢复通过，自检触发温度保护 | 3 | `MacBookAir6,2`、`MacBookAir8,1`、`MacBookPro5,5` |
| 1 | 控制器已被占用 | 1 | `MacBook6,1` |
| 1 | 模拟调速、恢复通过，自检触发温度保护 | 1 | `MacBookPro8,1` |
| 2 | 模拟调速、恢复与自检通过 | 10 | `MacBookPro10,2`、`MacBookPro11,4`、`MacBookPro13,2`、`MacBookPro13,3`、`MacBookPro14,2`、`MacBookPro15,1`、`MacBookPro15,2`、`MacBookPro16,1`、`MacBookPro5,3`、`iMacPro1,1` |
| 2 | 高温下模拟调速、恢复通过，自检触发温度保护 | 2 | `MacBookPro10,1`、`MacBookPro5,1` |
| 3 | 模拟调速、恢复与自检通过 | 1 | `iMac11,2` |
| 4 | 模拟调速、恢复与自检通过 | 1 | `MacPro7,1` |
