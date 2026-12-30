# FxSound Split for Windows x64

This experimental fork routes the processed left and right channels to two displays on a single audio adapter. Both speakers inside each monitor play its assigned channel. The normal output mode remains available. The virtual driver and DSP come from FxSound.

## Check your displays

1. Connect two monitors with built-in speakers to HDMI or DisplayPort ports on the same GPU. In Windows Sound settings, turn on both endpoints, choose stereo at 48,000 Hz and enable shared playback. Start with low volumes.
2. Run `FxSound-Split-Check.exe` on Windows 10 or 11. The checker lists eligible displays. Enter two compatible numbers in left-to-right order, for example `1 2`. Listen for four quiet tones. The checker plays left and right separately, then left and right with both displays open using the same playback code as the app. Enter 0 to exit without playback.
3. During the paired test, the checker reports the Windows device and checker session volumes, plus meter peaks on both outputs. Pause other audio first. A peak on the expected side indicates a signal in Windows. Only listening can confirm physical sound. The checker leaves defaults and volume unchanged and works without FxSound.

The audio driver must expose a digital display endpoint, a 48 kHz stereo floating-point shared mix format and a hardware adapter instance starting with HDAUDIO or INTELAUDIO. This checks the Windows mixer format, so a 16-bit or 24-bit physical output may still qualify. Both instance IDs must match. The check deliberately excludes Bluetooth, USB audio, analog outputs and unverified topologies. Some docks, graphics drivers and multi-function GPUs may hide this information or expose different adapter IDs even for displays on one card.

## Build the application

Use a checkout of the feature branch in a path without spaces. The upstream Visual Studio post-build copy commands assume that layout.

1. Install Visual Studio 2026 with Desktop development with C++, the v145 toolset and a Windows SDK. Open its x64 Native Tools Command Prompt.
2. For just the checker and routing tests, run `build-split.cmd check` from the repository root.
3. For the GUI, place [JUCE 9.0.6](https://github.com/juce-framework/JUCE/releases/tag/9.0.6) at `C:\JUCE` so the modules directory matches the Visual Studio project. Run `build-split.cmd`. The script runs the portable tests, builds the checker and invokes MSBuild for the x64 Release solution.
4. Install [official FxSound](https://www.fxsound.com/) for its virtual audio driver. Quit its tray application before running this fork. From `bin\x64`, run `FxSound.exe` so it finds its factory presets. Do not replace files in the installed application.

The fork uses a separate FxSound Split settings folder and defaults official update checks to off. User presets, driver state and some Windows registry preferences remain shared with the official app.

## Configure the pair

Open **Settings → Stereo Split**. Enable the feature, choose each display and select **Apply**. The identifier suffix distinguishes identical monitor names. **Refresh** reloads saved settings and the current device list. Use **Test left** and **Test right** with FxSound powered on. Each two-second identification tone replaces program audio after DSP. The buttons become available once Windows has consumed frames from both outputs. **Swap monitors** moves the volume and delay with each device. Apply changes before testing again.

Each volume control attenuates the corresponding channel. Windows volume on the FxSound endpoint acts as a shared software master. The monitor hardware controls still apply. If one side arrives earlier, add delay to that side in 1 ms increments, up to 500 ms. Changing settings restarts audio briefly.

While enabled, the main output selector represents the pair. If either endpoint disappears the split renderer stops and retries the saved endpoint IDs about every two seconds. Windows may still switch its own default independently. Disable split mode and apply to resume regular device selection. If a driver update assigns new IDs, refresh and reselect both outputs.

## If only one monitor plays

- Check the two status lines under the test buttons. **Windows** is the display volume and **App** is FxSound's mixer volume on that display. Check for mute or 0% here and on the split sliders. A question mark means that Windows could not report a level.
- Pause other players. During each test, watch for **Signal** on the intended side. This reads the Windows endpoint meter, which can include other apps. If the meter moves but the monitor is silent, check its own input, mute and speaker controls.
- Select **Restart audio** to reopen both outputs with the current settings. FxSound also retries automatically if a stream stops consuming queued audio.
- If needed, quit all FxSound tray instances and run the checker. Compare solo and paired tones. Relaunch the fork normally. If a restart with administrator privileges helped, a normal restart helps isolate whether elevation made a difference.

## Validation before release

- Run a left-only and right-only test with spatial effects and reverb at zero. Those effects can deliberately mix channels before splitting.
- Check mute, volume at zero, swapping, delay and the end of a short sound with delay enabled. Restart the program and verify the same physical devices and calibration return.
- Play a centered click track for an hour, check for changes in perceived alignment and record any dropouts. The renderer prebuffers both shared streams and corrects persistent buffer drift. Monitor processing latency and the acoustic result still need physical measurement.
- Disconnect each monitor, suspend and resume Windows, change the mix rate, and reconnect. Check the status, restoration and absence of unintended output from the split renderer.
- Turn split off, check standard playback and quit. Confirm Windows returns to a physical playback device.

The portable tests also run on Linux with the following commands.

```sh
g++ -std=c++14 -Wall -Wextra -Werror -fsanitize=address,undefined -Iaudiopassthru/include tests/MonitorSplitTests.cpp -o /tmp/monitor-tests
/tmp/monitor-tests
```

## Windows builds and releases

[GitHub Actions](https://github.com/ncwgz/fxsound-split/actions/workflows/build-windows.yml) runs the routing tests and builds both Windows x64 executables on branch pushes and pull requests. Open a successful run and download the **fxsound-split-windows-x64** artifact. Extract the artifact first, then extract **FxSound-Split-windows-x64.zip** with its Factsoft directory intact. The separate checker is also included inside that ZIP. The binaries are unsigned. The audio driver and installer are distributed separately by FxSound.

A maintainer can publish a build by pushing a new version tag on a tested commit that contains both workflows. Until the feature lands on the default branch, use the feature branch. The following example publishes a public prerelease. Replace the example tag with a new version each time.

```sh
git switch feature/monitor-stereo-split
git pull --ff-only origin feature/monitor-stereo-split
git tag -a v0.1.0-alpha.1 -m "FxSound Split v0.1.0-alpha.1"
git push origin refs/tags/v0.1.0-alpha.1
```

Tags such as `v0.1.0` publish a stable release. Tags with a suffix such as `-alpha.1` publish a prerelease. Ordinary branch builds never publish. Manual build dispatch becomes available when the build workflow is on the default branch.

The release workflow rebuilds the tagged commit using the same read-only build job. A separate job checks the SHA-256 manifest and the current tag target, then uses GitHub's built-in token to create the [release](https://github.com/ncwgz/fxsound-split/releases). It does not replace an existing release. Verify a downloaded ZIP in PowerShell with `Get-FileHash .\FxSound-Split-windows-x64.zip -Algorithm SHA256` and compare the result with `SHA256SUMS.txt`. Hardware playback remains a manual check.
