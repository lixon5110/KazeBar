# KazeBar 0.5.0 verification and builds

[中文版](../verification.md) · [Download](../../README.md#download) · [Release notes](https://github.com/lixon5110/KazeBar/releases/tag/v0.5.0-beta.1) · [Compatibility](compatibility.md) · [Physical Mac test guide](hardware-test.md)

The four downloads share one [source tree](https://github.com/lixon5110/KazeBar/tree/v0.5.0-beta.1). Each chip has a fixed English and a fixed Simplified Chinese build. Single- and dual-fan Macs use the same detection and control code.

## What we checked

| Area | Coverage |
| --- | --- |
| Language files | 352 panel strings and 92 native strings per language. Tests check coverage, field names, format arguments, control IDs, command values, bundle identity, permissions and the script hash. Duplicate, missing and unused keys fail the tests. Unknown languages are rejected. |
| Panel | English under a Chinese browser locale and Chinese under an English locale. WebKit and Chromium ran 656 layout cases and 19,200 state transitions in total, plus interactions in both appearances with one and two fans. |
| Profile feedback | Success and error colors follow the native operation result. User-entered names containing words like “Error” do not change the result. Saved names are preserved across editions. |
| Native Mac builds | [macOS 15 build and screenshots](https://github.com/lixon5110/KazeBar/actions/runs/51782710331). On each architecture, both editions run single- and dual-fan sessions at normal temperature and at 91 °C with a simulated controller. Tests cover app rules, menu bar display, dismissal on focus loss, the × button, cancellation and recovery. The 17 panel screenshots per language use demonstration data. |
| Installers | Each DMG is mounted. Tests verify the architecture, ad hoc signature, fixed language, embedded panel, menus, warnings, fan test report, helper digest and Applications link. The app launches from the mounted image in monitoring mode. Both languages share a byte-identical helper for each architecture. |
| Controller | The [0.4.4 control logic](https://github.com/lixon5110/KazeBar/blob/v0.4.4-beta.1/docs/verification.md) is unchanged. We reran 3,686,400 randomized policy and linked adjustment steps, 660 simulated sessions with varied response times, 28 real-time simulated sessions and 42 historical SMC dumps. Four additional 15-minute simulated sessions began recovery at 900.034–900.183 seconds and confirmed Auto about 1.8 seconds later. |
| Additional local checks | GCC AddressSanitizer and UndefinedBehaviorSanitizer, plus ARM64 Linux core suites under QEMU. The gcov run covered 924/924 lines and 1299/1412 branch outcomes in the measured C modules. AppKit and physical devices are outside these figures. |

## What remains unverified

The hosted macOS machines only perform read-only hardware diagnostics. We still need physical single- and dual-fan Macs to verify Gatekeeper first launch, administrator approval, firmware write access, actual RPM changes and automatic recovery. Desktop clicks and dragging, menu bar scrolling, GPU load reporting, power source changes and login behavior may vary by model. The downloads are ad hoc signed and have no Apple Developer ID signature or notarization.

## Control and recovery

- The main app reads AppleSMC. Fan Test and control require an explicit user action. The app checks the helper’s SHA-256 before approval. The launcher checks the staged copy again after approval. Tests cover replacements, symlinks, paths containing quotes or spaces and cleanup.
- The helper holds an exclusive lock at `/private/var/run/io.github.lixon5110.KazeBar.lock` through recovery. The empty file can remain after the kernel releases the lock. Older versions and other vendors may not share the lock. Quit other fan tools first.
- A local socket carries fixed-size messages. The panel cannot supply hardware key names, paths or commands. The helper checks duration, curve, skipped ranges, sensors, fan count and limits. It processes completion and recovery even during mode changes.
- Both processes round to whole degrees. For example, 84.5 °C triggers the 85 °C rule. At 85–94 °C under normal or fair pressure, new manual requests respect measured speeds, system and confirmed targets, and hardware limits. At 95 °C or serious pressure only full speed and Auto are available. Critical pressure stops control. Monitoring alone never takes over.
- The initial response window is 15 seconds. Repeated edits cannot defer stall detection indefinitely. Losing the app heartbeat for 6 seconds, disconnects, failed readback, critical pressure or lost monitoring cause a recovery attempt. Fan Test requires normal pressure below 65 °C.
- During recovery the helper checks write acknowledgements and reads automatic mode nine times at 200 ms intervals. The final two readings must confirm recovery. If retries fail, the panel warns you. A crash, forced termination or firmware rejection can prevent recovery. **Stop heavy work and restart your Mac if recovery is unconfirmed.**

## Curves and rules

The default points are 55 °C at 30%, 63 °C at 54%, 71 °C at 79% and 78 °C at 100%. KazeBar interpolates between them. Choose temperatures from 40–80 °C, at least 3 °C apart, with the first at or below 65 °C. Speeds range from 20% to 100%, never decrease as the curve rises and end at 100%.

Targets map to each fan’s own range. Smart Cooling also respects the higher of the measured speed and system target at takeover. A skipped range moves the target 50 RPM above its upper end, capped at hardware maximum. With no overrides, cooling returns to Auto 4 °C below the first point.

Performance shifts the input up 7 °C and Eco shifts it down 4 °C. An active temperature curve requests full speed by 80 °C. Demand increases take effect immediately. After 5 seconds at least 8 percentage points below current demand, targets decrease by up to 12 points per step. Smaller changes follow after 12 seconds. Stop, expiry and recovery take precedence.

Pre-cooling compares fresh CPU and available GPU readings up to 3.5 seconds apart. A jump of 30 percentage points to at least 65%, two readings of 80% or higher, or a temperature rise of at least 10 °C in 10 seconds can trigger early cooling. The boost requires at least 40 °C and an active curve and lasts 12 seconds unless renewed. App rules have a separate high-load trigger. See [app rules](../../README.md#run-at-full-speed-when-an-app-opens).

## Read-only diagnostic

```sh
/Applications/KazeBar.app/Contents/MacOS/KazeBar --diagnose
```

The command requires no admin approval, network access or fan writes. Command output and the final diagnostic code in copied reports use common identifiers in both editions.

| Output | Meaning |
| --- | --- |
| `Bundled helper integrity OK` | The helper matches the digest embedded at build time. |
| `ok` | Required readings are present. Firmware write support is still unknown. |
| `fanless` | The controller reports no internal fans. |
| `offline`, `AppleSMC unavailable` | The controller is unavailable. |
| `readOnly`, `translated`, `inUse`, `hot` | Missing control data, Rosetta translation, another controller or critical thermal pressure, respectively. |
| `peak -1 C` | No readable temperature channel. The panel shows the macOS thermal state and disables speed changes and Fan Test. |

## Build from source

On a Mac, install Xcode Command Line Tools and Python 3. In the source directory as an ordinary user, run the following for the English edition.

```sh
make test
make mac
open ".build/$(uname -m)/en/KazeBar.app"
```

For Simplified Chinese use `make mac KAZE_LANGUAGE=zh-Hans` and open the corresponding `zh-Hans` folder. A logged-in Mac desktop session is needed to test native UI and launch the DMGs. Use the matching hardware for each architecture.

```sh
python3 -m venv .build/packaging
source .build/packaging/bin/activate
python3 -m pip install 'dmgbuild==2.0.0'
for language in en zh-Hans; do
  KAZE_TEST_GUI=1 bash Tools/build.sh "$(uname -m)" "$language"
  KAZE_LAUNCH_TEST=1 bash Tools/package.sh "$(uname -m)" "$language"
done
```

The installers are in `dist/` and the panel snapshots are in `.build/<arch>/<language>/screens/`. Architectures are `arm64` and `x86_64`. For local development, `python3 Tools/bundle.py .build/panel.html en` renders the offline panel without a native bridge. It cannot read or control hardware by itself.

### Additional tests

Run `make realtime` on macOS or Linux for 28 concurrent simulated sessions, about five minutes. Keep the computer awake. Use `make coverage` with GCC and gcov on Linux. To exercise both language editions with Playwright, run the following.

```sh
python3 -m venv .build/ui
source .build/ui/bin/activate
python3 -m pip install playwright
python3 -m playwright install webkit chromium
python3 Tests/PanelTests.py webkit chromium
python3 Tests/InteractionTests.py webkit chromium
```

To replay [historical VirtualSMC records](https://github.com/acidanthera/VirtualSMC/tree/ebea72683642b3f15e25f7d6f73c73e29d39222f/Docs/SMCDumps), supply their local directory to the following test program.

```sh
mkdir -p .build
cc -std=c11 -O2 -I Core Tests/Replay.c Core/Fan.c -o .build/replay
.build/replay /path/to/SMCDumps/*.txt
```

References for SMC keys and write delays include [Stats](https://github.com/exelban/stats/blob/fc3033afe6ea9e746048c7d903c325db78772136/SMC/smc.swift) and [smctl’s M4 Mac mini field notes](https://github.com/leaperone/smctl/blob/7e05b90864b1d59fc6f9f86208dec57775b412c3/docs/field-notes-m4-mini.md).
