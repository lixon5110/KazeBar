# Mac fan compatibility

[中文版](../compatibility.md) · [Download](../../README.md#download) · [Physical Mac test guide](hardware-test.md) · [Share results](https://github.com/lixon5110/KazeBar/issues/new?template=compatibility-en.yml)

KazeBar 0.5.0 Beta 1 requires macOS 13 or later. Pick your Mac’s chip and preferred language when downloading. The model, macOS version and firmware determine what the private AppleSMC interface allows.

## Physical Macs

We have no physical test reports yet that verify all three steps together. The controller must accept the target, each fan must change its measured speed, and automatic control must resume.

| Chip | Internal fans | Measured response | Return to Auto |
| --- | --- | --- | --- |
| Apple silicon | 1 | Unverified | Unverified |
| Apple silicon | 2 | Unverified | Unverified |
| Intel | 1 | Unverified | Unverified |
| Intel | 2 | Unverified | Unverified |

Fanless Macs need no fan utility. If the panel says **Monitoring only**, leave control with macOS. If another tool owns the controller, restore Auto and quit that tool before scanning again. Keep macOS security features enabled.

## How to report a result

1. Start with a cool, idle Mac and follow the [fan test guide](hardware-test.md). If a test is unavailable, record the panel message.
2. Click **Copy results** and check the model identifier, architecture, app and OS versions, initial speeds, targets, last two RPM readings and recovery status. Check both rows on a dual-fan Mac.
3. Optionally [submit a public report](https://github.com/lixon5110/KazeBar/issues/new?template=compatibility-en.yml). Review it first. KazeBar does not upload anything automatically. Monitoring-only results, partial responses and recovery failures are useful too.

If KazeBar cannot confirm recovery, **stop heavy work and restart your Mac** before doing anything else. A result for one Mac applies only to the tested model and configuration.

## What has been tested

Both language editions exercise simulated single- and dual-fan sessions on Apple silicon and Intel macOS runners. Hardware access during these builds is read-only. See [verification](verification.md).

The project also replays [42 historical VirtualSMC dumps](https://github.com/acidanthera/VirtualSMC/tree/ebea72683642b3f15e25f7d6f73c73e29d39222f/Docs/SMCDumps) to check decoding and safety logic. The inputs cover older Intel models and a virtual machine. Some predate macOS 13 support. All writes and responses in the replay are simulated.

| Fan count | Records | Replay result |
| --- | ---: | --- |
| 0 | 1 | Detected as fanless |
| 1 | 27 | 22 passed control, recovery and the fan test. 4 passed control and recovery with the fan test blocked by heat. 1 reported an existing controller. |
| 2 | 12 | 10 passed control, recovery and the fan test. 2 passed control and recovery with the fan test blocked by heat. |
| 3 or 4 | 2 | Both passed simulated control, recovery and the fan test. |

[See the full model list in the Chinese compatibility record](../compatibility.md#已有测试覆盖).
