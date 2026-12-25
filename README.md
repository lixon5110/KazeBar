**English** · [中文版](README.zh-CN.md)

<p align="center"><img src="docs/icon.png" width="84" alt="KazeBar fan icon"></p>
<h1 align="center">KazeBar</h1>
<p align="center">Watch temperatures and control your Mac’s fans from the menu bar.<br>Detects one or two fans automatically and stays out of the Dock.</p>

<p align="center">
  <a href="#install">Install</a> · <a href="#screenshots">Screenshots</a> · <a href="#quick-start">Quick start</a> · <a href="#run-at-full-speed-when-an-app-opens">App rules</a> · <a href="#before-your-first-session">Fan test</a>
</p>

## Download

**macOS 13 or later** · [0.5.0 Beta 1 release notes](https://github.com/lixon5110/KazeBar/releases/tag/v0.5.0-beta.1) · [SHA-256 checksums](https://github.com/lixon5110/KazeBar/releases/download/v0.5.0-beta.1/SHA256SUMS.txt) · [All releases](https://github.com/lixon5110/KazeBar/releases)

Open **Apple menu → About This Mac**. Find your chip in the table, then choose your language. **Download just one DMG.** Every edition supports both single- and dual-fan layouts.

| About This Mac | English | 简体中文 |
| --- | --- | --- |
| **Chip** says Apple M series | [**Apple silicon · ARM64**](https://github.com/lixon5110/KazeBar/releases/download/v0.5.0-beta.1/KazeBar-0.5.0-English-Apple-Silicon-arm64.dmg) | [Apple 芯片版 · ARM64](https://github.com/lixon5110/KazeBar/releases/download/v0.5.0-beta.1/KazeBar-0.5.0-Chinese-Apple-Silicon-arm64.dmg) |
| **Processor** says Intel | [**Intel · x86_64**](https://github.com/lixon5110/KazeBar/releases/download/v0.5.0-beta.1/KazeBar-0.5.0-English-Intel-x86_64.dmg) | [Intel 版 · x86_64](https://github.com/lixon5110/KazeBar/releases/download/v0.5.0-beta.1/KazeBar-0.5.0-Chinese-Intel-x86_64.dmg) |

**New in 0.5.0 Beta 1** — Separate English and Simplified Chinese downloads. Your choice sets the language of the panel, menus, alerts, fan test report and installer. macOS may use the system language for its own dialogs. [See test results](docs/en/verification.md).

> **Public beta** — All four DMGs have been mounted and launched on their respective Mac architectures. Speed changes and recovery were tested with simulated fan controllers. Physical single- and dual-fan Macs still need verification. Some models allow monitoring only. [Check compatibility](docs/en/compatibility.md). Fanless Macs, including Apple silicon MacBook Air models, have no internal fans to adjust.

## Install

**Updating or switching languages?** Click **Restore Auto** (恢复自动), check that macOS has control, then quit using the red button. Both editions install as **KazeBar.app**. Choose **Replace** when prompted and keep one copy. Your existing curves, rules and preferences carry over. Saved profile and app names keep their original spelling.

<p align="center"><img src="docs/en/install.svg" width="560" alt="Drag KazeBar on the left to the Applications folder on the right"></p>

1. Open the downloaded DMG. Drag **KazeBar** into **Applications**, wait for the copy to finish and eject the disk image.
2. Launch KazeBar from **Applications**. Click the four-blade fan in the menu bar. KazeBar starts in monitoring mode. Reading temperatures and RPM requires no admin approval.
3. This beta is ad hoc signed and has no Apple Developer ID signature or notarization. If macOS cannot verify the developer, check the source and checksum first. If you trust the download, look for **Open Anyway** in **System Settings → Privacy & Security**. Stop if the checksum differs or macOS reports malware or a damaged file.

<details>
<summary>Verify a DMG in Terminal</summary>

Run this command and compare the full hash with the matching filename in [SHA256SUMS.txt](https://github.com/lixon5110/KazeBar/releases/download/v0.5.0-beta.1/SHA256SUMS.txt).

```sh
shasum -a 256 ~/Downloads/KazeBar-0.5.0-*.dmg
```

</details>

## Screenshots

These 17 images come from the English KazeBar 0.5.0 test panel running on macOS. Temperatures, RPM, app rules and fan test results are sample data. Click any image to enlarge it.

### One fan or two

<p align="center">
  <a href="docs/en/single-light.png"><img src="docs/en/single-light.png" width="186" alt="Single fan with an RPM slider"></a>
  <a href="docs/en/single-dark.png"><img src="docs/en/single-dark.png" width="186" alt="Single fan in dark mode with a manual target and countdown"></a>
  <a href="docs/en/dual-light.png"><img src="docs/en/dual-light.png" width="186" alt="Two gauges and linked speed sliders"></a>
  <a href="docs/en/dual-dark.png"><img src="docs/en/dual-dark.png" width="186" alt="Dual-fan targets reached with Restore and Quit available"></a>
</p>

### Smart cooling and history

<p align="center">
  <a href="docs/en/rules.png"><img src="docs/en/rules.png" width="248" alt="App rules for Final Cut Pro and Blender"></a>
  <a href="docs/en/curve.png"><img src="docs/en/curve.png" width="248" alt="Four-point fan curve and target speeds for two fans"></a>
  <a href="docs/en/history.png"><img src="docs/en/history.png" width="248" alt="Five minutes of temperature and fan speed readings"></a>
</p>

### Profiles, night mode and extra cooling

<p align="center">
  <a href="docs/en/profiles.png"><img src="docs/en/profiles.png" width="186" alt="Built-in profiles, saved settings and import or export controls"></a>
  <a href="docs/en/quiet.png"><img src="docs/en/quiet.png" width="186" alt="An overnight schedule and a different noisy RPM range for each fan"></a>
  <a href="docs/en/hot-boost.png"><img src="docs/en/hot-boost.png" width="186" alt="Full Speed available at 91 °C with sample readings of 4737 and 5111 RPM"></a>
  <a href="docs/en/boost.png"><img src="docs/en/boost.png" width="186" alt="Timed Boost with a countdown to resume the previous mode"></a>
</p>

### Curve preview, events and shortcuts

<p align="center">
  <a href="docs/en/preview.png"><img src="docs/en/preview.png" width="248" alt="Compare a draft curve against the last 30 minutes of readings"></a>
  <a href="docs/en/events.png"><img src="docs/en/events.png" width="248" alt="Cooling events with times, reasons and fan targets"></a>
  <a href="docs/en/shortcuts.png"><img src="docs/en/shortcuts.png" width="248" alt="Optional global shortcuts, scrolling and warnings"></a>
</p>

### Settings, fan test and fanless Macs

<p align="center">
  <a href="docs/en/settings.png"><img src="docs/en/settings.png" width="248" alt="Menu bar content, login and timers"></a>
  <a href="docs/en/self-test.png"><img src="docs/en/self-test.png" width="248" alt="Example fan test with responses and a recovery check"></a>
  <a href="docs/en/fanless.png"><img src="docs/en/fanless.png" width="248" alt="Message when no internal fans are detected"></a>
</p>

## Quick start

The large number and green arc show measured RPM. The dot marks the target. The temperature in the upper right is the highest available CPU or GPU reading.

**Click anywhere outside the panel to hide it.** The **×** button and **Esc** also hide the main panel. Cooling and the countdown continue. Click the menu bar icon to reopen the panel, or choose **Restore Auto** to end the session.

**Want the fans to spin up sooner?** Try **Performance**. With the default curve, it starts at 48 °C and requests full speed at 71 °C. For a short burst, click **Boost 3m**. At high temperatures such as 91 °C you can also choose **Full Speed** for the manual timer shown at the bottom. Opening the panel alone never changes speeds.

If RPM is visible but the sliders are missing, check the message in the panel. Quit other fan control tools and click **Check again** for a read-only scan. Leave macOS in control if KazeBar still says **Monitoring only**.

| Mode | Behavior |
| --- | --- |
| **Auto** | macOS controls the fans. Choose Auto or Restore Auto to end a session. |
| **Balanced** | Follows your fan curve. The default starts at 55 °C, reaches full speed at 78 °C and releases control at 51 °C. |
| **Performance** | Starts cooling 7 °C earlier than Balanced. Useful for builds, editing and games. |
| **Boost** | Requests each fan’s maximum RPM for 3 minutes by default. Right-click the menu bar icon to choose 1, 3 or 5 minutes. |

- **Set an RPM.** Drag a slider or enter a number and click **Apply Speed**. From Balanced or Performance, click **Switch to Manual**, edit the values and click **Apply Manual**. **At target** means each measured speed is close to its target.
- **Adjust two fans.** Linked fans use the same percentage of their individual speed ranges. Click **Linked** to adjust them separately. Relinking aligns the controls to the higher percentage. Click Apply to send the change. Use ↑ or ↓ to step by 50 RPM, or hold Shift for 10 RPM. The other fan moves proportionally when linked.
- **Correct an entry.** If you see **Check Speed**, fix the highlighted value or press Return in the field to reset it. If a target changes while you press the button, review the new value and click again.
- **Set a timer.** Choose 5, 15 or 30 minutes in Settings. The default is 15 minutes. Changing speeds or switching between Manual, Balanced, Performance and Smart Cooling preserves the current deadline.
- **Boost during a session.** When Boost ends, KazeBar resumes your manual targets or recalculates smart cooling for current conditions. Click **End Boost** to resume early. Manual speeds stay at maximum if the Mac is still hot. Boost started from Auto returns control to macOS, as does an expired session.
- **Menu bar and login.** Combine the icon, temperature and highest RPM in Settings. If you hide the menu item, press ⌘ Space and open KazeBar in Spotlight. **Open at login** is off by default and starts monitoring only. Approve the login item in System Settings if prompted.
- **Quit or uninstall.** KazeBar keeps the panel open during file selection and authorization. Use the red **Quit** button or press ⌘Q with the panel open to request automatic control before quitting. To uninstall, turn off Open at login, quit and move the app to the Trash.

### When your Mac is hot

- **85–94 °C.** Click **Full Speed** to use the manual timer, or raise the targets and click **Raise Speed**. For example, two fans read 4737 and 5111 RPM. If both have the same 2317–7826 RPM range and neither system target exceeds its reading, the linked minimum is 5111 RPM. Unlink to request separate targets such as 6000 and 6500 RPM.
- **95 °C or above, or serious thermal pressure.** Only maximum RPM and Restore Auto are available. At critical thermal pressure, the helper stops control and attempts to hand the fans back to macOS.
- **Crossing 85 °C with a lower manual target.** KazeBar requests full speed, including while waiting for approval or a speed change. The raised target stays in place after cooling until you change it, restore Auto or the timer ends. Use Performance or Balanced if you want speeds to decrease automatically.

These thresholds are KazeBar’s rules. The Mac reports each fan’s limits. Watch the measured RPM in the center of the dial to confirm a response.

## Run at full speed when an app opens

1. While in Auto, click the curve icon for **Smart Cooling**, then **+ Add app**. Choose an app such as Blender.
2. Set its trigger to **Running** and mode to **Full speed**. Other choices include Performance, Balanced and System.
3. To cool only for app rules, turn off Base curve, Night mode and Power source. Set **Cooldown after app rules** to **Off** to give control back immediately when the app closes.
4. Click **Start Smart Cooling** and approve the session. Already-open apps count. Rules keep working with the panel hidden until you stop control, the timer expires, the Mac sleeps or KazeBar quits.

| Trigger | When it applies |
| --- | --- |
| **Running** | The app is open, including background renders. |
| **In front** | The app is the frontmost window. Switching apps releases the match. |
| **High load** | The app is open and total CPU or available GPU load reaches 70% for 10 seconds. The trigger clears below 40% for 30 seconds. Work from other apps counts. |

App rules take precedence over night mode, power source and the base curve, in that order. When several apps match, KazeBar picks Full speed, Performance, Balanced or System, strongest first. Rules run only during an approved session of up to 30 minutes.

## Profiles and curves

- **Choose a profile.** Click the name at the top left to start Gaming, Editing, Office, Night or a custom profile. To edit without starting, choose **Settings → Profiles, import & export → Load**. Store up to 12 profiles with 12 rules each. Use **Restore previous unsaved settings** to recover the last unnamed setup after switching.
- **Share settings.** A JSON export includes your current settings, profiles, timers, app names and bundle IDs. Review the file before sharing it. Back up your current setup before importing. Import requires confirmation, keeps your local login, menu bar and shortcut preferences and leaves macOS in control.
- **Edit and preview.** In **Smart Cooling → Edit curve**, drag any of the four points or use the arrow keys. The percentage maps to each fan’s own range. Choose **Preview 30 min** to compare the draft curve and skipped RPM ranges with recent readings for each fan. Preview never writes a speed. It ignores apps, load and prior system demand and cannot predict cooling.
- **Speed changes.** Curve increases apply immediately. If demand drops by at least 8 percentage points for 5 seconds, targets fall by up to 12 points per step. Smaller drops take effect after 12 seconds. Stopping the session or reaching its deadline skips this delay.
- **Night mode.** The Night profile is available at any time. For a schedule, set local start and end times in **Smart Cooling → Night mode & resonance**. The schedule can cross midnight. During Smart Cooling, the night curve starts 4 °C later than Balanced and reaches full speed at 80 °C. A schedule cannot wake your Mac or grant permission.
- **Skip noisy speeds.** If a fan hums between 2800 and 3100 RPM, enter that range for the fan. Smart Cooling raises targets inside it to 3150 RPM, capped at the hardware maximum. Manual and Fan Test are unaffected.
- **Pre-cooling and power.** Fresh CPU and GPU readings detect sudden or sustained load. KazeBar can start cooling early on high load or a rise of at least 10 °C in 10 seconds. On laptops, Power source selects Performance when plugged in and Eco on battery.
- **Cooldown.** After the last app match ends, keep cooling for 30 seconds, 1 minute or 2 minutes. The temperature curve still sets a minimum during cooldown, reaching full speed at 80 °C. Cooldown ends early at 45 °C under normal or fair thermal pressure. Turn on Base curve to continue temperature control after cooldown.

## Menu bar controls and history

Go to **Settings → Shortcuts, scrolling & alerts**. Shortcuts and scrolling are optional and off by default.

| Action | Effect |
| --- | --- |
| ⌃⌥⌘B / ⌃⌥⌘P | Balanced / Performance |
| ⌃⌥⌘T / ⌃⌥⌘R | Timed Boost / Restore Auto |
| Scroll one step over the menu bar icon | Adjust by 50 RPM during an approved manual session. Linked fans move proportionally in the same direction, up to each fan’s limit. |
| Hold ⌥ and scroll with fans unlinked | Adjust Fan 2. |

**Alerts.** A **!** in the menu bar flags a persistent stall under cooling demand, a missed target or an uneven response between fans. Open the panel for details. A stopped fan at low temperature or two different maximum speeds can be normal. Turning off alerts keeps safety checks active.

**History.** Click the clock to view the last 5 minutes, 30 minutes or 1 hour of temperature and speed readings. Select a cooling event to see when and why the targets changed or macOS resumed control. Samples are taken about every 5 seconds, held in local memory and cleared on quit.

## Before your first session

Pause heavy workloads and open **Settings → Fan Test**. The test needs normal thermal pressure, a reading below 65 °C and room to raise every fan. The helper briefly increases targets, checks consecutive RPM samples and verifies that macOS resumed control. You can cancel at any time. **Copy results** copies the last two samples per fan and recovery status to the clipboard.

Fan control relies on private AppleSMC interfaces. Quit other fan utilities first and avoid lowering speeds under load. On critical thermal pressure, lost monitoring, a sustained speed mismatch or sleep, the helper attempts to restore automatic control. **If recovery is unconfirmed, stop heavy workloads and restart your Mac.** The warning stays in the panel and on the visible menu item after you dismiss the dialog. KazeBar blocks further control for that run.

Monitoring requires no admin approval. Fan control and testing use the macOS authorization dialog. KazeBar never stores your password or installs a persistent privileged service. It requests no Accessibility, Input Monitoring, Screen Recording, Notifications or Full Disk Access permission. While the panel is open it listens for mouse clicks to dismiss the panel. The listener stops when the panel hides. App rules and readings stay on your Mac.

[Compatibility](docs/en/compatibility.md) · [Physical Mac test guide](docs/en/hardware-test.md) · [Verification and building from source](docs/en/verification.md) · [Builds](https://github.com/lixon5110/KazeBar/actions/workflows/macos.yml) · [Report an issue](https://github.com/lixon5110/KazeBar/issues)
