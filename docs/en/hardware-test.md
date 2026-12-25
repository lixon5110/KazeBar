# Test a single- or dual-fan Mac

[中文版](../hardware-test.md) · [Download](../../README.md#download) · [Compatibility](compatibility.md) · [Automated tests](verification.md)

Run this check separately on each physical Mac. Confirm that the controller accepts a target, every fan responds and macOS resumes automatic control. A displayed target alone cannot establish that a fan changed speed.

**Stop the test** if you hear unusual noise, readings disappear, speeds stay far from the target or recovery fails. If automatic control cannot be confirmed, **stop heavy workloads and restart your Mac**. Keep system security protections enabled.

## Start with Fan Test

1. Install the [DMG](../../README.md#download) for your chip and language. Quit other fan utilities, pause demanding work and let the Mac cool naturally. Confirm the number of fans in the panel.
2. Open **Settings → Fan Test**. The Mac must be in Auto with normal thermal pressure and a temperature below 65 °C. For each fan the baseline is the highest of its measured RPM, system target and minimum speed. Each fan needs at least 500 RPM of headroom above that baseline.
3. Click **Start Test** and approve in the macOS dialog. The helper requests a target 500–700 RPM above each baseline, watches for up to 15 seconds and attempts to restore Auto. Fans stopped in Auto start from at least their controllable minimum. You can **Cancel and Restore Auto** at any point.
4. Check each row. Two consecutive measurements must both exceed the initial reading by at least 250 RPM and be within 120 RPM or 5% of the target, whichever tolerance is greater. The panel reports **Test passed** only if every fan passes, recovery is confirmed and there is no other error.
5. Use **Copy results** to keep a local record. It includes the model identifier, architecture, app and OS versions, initial and target speeds, last two readings per fan, difference and recovery status. Nothing is uploaded automatically.

## Optional read-only log

The panel test works without Terminal. For independent readings about once per second, run this command as an ordinary user from a source checkout. Use `1` for one fan or `2` for two.

```sh
bash Tools/record-hardware.sh 1 | tee ~/Desktop/kazebar-fans.txt
```

The script reads actual RPM, target RPM, temperature and control state via the copy of KazeBar in Applications for up to two minutes. Stop with Ctrl+C. Critical thermal pressure, invalid readings or a changed fan count also stop recording. It never requests admin approval. **Stopping the log does not end fan control.** Click Restore Auto in the panel and verify recovery.

## Manual targets and linked fans

1. Under light load, choose a 5-minute session. For two fans, unlink them and choose distinct targets, for example about 500 and 800 RPM above the respective readings, within the displayed limits.
2. Click **Apply Speed** and approve. Watch each fan for up to 15 seconds. Check that RPM rises and approaches its target. On a dual-fan Mac, change just one target and click **Update Speed**. The other target should hold.
3. Note the two targets, then relink. The sliders should align to the higher percentage. The active targets stay unchanged until you submit. If scrolling is enabled, a step up should raise each target or hold it at its own maximum.
4. Click **Restore Auto**. Automatic RPM may differ from the starting RPM.

## Panel, timers and safety

- In Auto, clear an RPM field. **Check Speed** should prevent submission. Press Return in the field to restore the previous value. No approval prompt should appear.
- Click another window to hide the panel. Reopen it from the menu bar and check the countdown and readings. Repeat with **×**. Dragging a slider past the edge should keep the panel open. App selection and authorization dialogs should stay usable.
- Only observe high temperatures if they occur naturally. **Do not heat a Mac for testing.** At 85–94 °C with normal or fair pressure, only upward changes are allowed. At 95 °C or serious pressure you can choose maximum speed or Auto. At critical pressure stop demanding work.
- From Manual, start **Boost** for one minute. If the original authorization is still active and temperatures are normal, the previous targets should return when Boost ends or you select **End Boost**. Verify both fans. The original deadline still takes precedence.
- Try Balanced, Performance and Manual within one 5-minute session. Switching should preserve the deadline without additional approval. At expiry verify automatic control. If you cancel an approval prompt, confirm that no targets change.
- To check sleep recovery under light load, put the Mac to sleep during a manual session. After wake, confirm fresh readings and that the old session does not restart. Stop if recovery is uncertain.
- Optional shortcuts and menu bar scrolling are listed in [Menu bar controls](../../README.md#menu-bar-controls-and-history). Turn them back off after testing. Scrolling in Auto should have no effect.

## App rules and automatic cooling

- **Running.** In Smart Cooling, disable Base curve, Night mode, Power source, Pre-cooling and Cooldown. Use a safe-to-close app such as TextEdit and choose Running and Full speed. Quit the app, start Smart Cooling, check standby and reopen the app. Compare the measured RPM with each maximum. Switching windows should keep the rule active. Quitting the app should restore Auto.
- **In front.** Stop Smart Cooling, change the trigger and try again. Check the menu bar or later events, since opening KazeBar can change the frontmost app.
- **High load.** Observe only during ordinary work. With the app running, CPU or available GPU load must reach 70% for 10 seconds. The trigger clears after 30 seconds below 40% or when the app exits.
- **Cooldown.** Repeat with 30 seconds selected. Cooling can continue after the last app exits, ending early at 45 °C or below under normal or fair pressure. If a one-minute Boost covers the entire cooldown, check that the expired app rule does not restart.
- **Curves and power.** With the default Balanced curve and Pre-cooling and Power source off, observe normal activity at 55 °C and recovery at 51 °C. Preview the last 30 minutes without writing a speed. On laptops, compare AC and battery behavior with Power source enabled.
- **Night mode and resonance.** Temporarily include the current time in the night interval. Check its status during Smart Cooling. A target inside a skipped range should jump above the range, capped at the hardware maximum. Restore your original preferences.
- **Exit.** After a timed session, verify Auto. During another short session click the red **Restore & Quit** button and check recovery with the read-only log.

If you choose to [post a public report](https://github.com/lixon5110/KazeBar/issues/new?template=compatibility-en.yml), include the model, architecture, macOS version, edition, physical fan count and checks actually performed. Mark skipped checks as untested. Remove usernames, serial numbers, passwords and personal file paths.
