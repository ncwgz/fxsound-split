# FxSound Split for Windows x64

This experimental fork routes the processed left and right channels to two displays on a single audio adapter. Both speakers inside each monitor play its assigned channel. The normal output mode remains available. The virtual driver and DSP come from FxSound.

## Check your displays

1. Connect two monitors with built-in speakers to HDMI or DisplayPort ports on the same GPU. In Windows Sound settings, turn on both endpoints, choose stereo at 48,000 Hz and enable shared playback. Start with low volumes.
2. Run `FxSound-Split-Check.exe` on Windows 10 or 11. The checker lists eligible displays. Enter two compatible numbers in left-to-right order, for example `1 2`. Listen for a short, quiet tone first on the left monitor and then on the right. Enter 0 to exit without playback.
3. The checker opens one device at a time. It does not change Windows defaults, require FxSound or test simultaneous playback, DSP or clock synchronization.

The audio driver must expose a digital display endpoint, a 48 kHz stereo floating-point shared mix format and a hardware adapter instance starting with HDAUDIO or INTELAUDIO. This checks the Windows mixer format, so a 16-bit or 24-bit physical output may still qualify. Both instance IDs must match. The check deliberately excludes Bluetooth, USB audio, analog outputs and unverified topologies. Some docks, graphics drivers and multi-function GPUs may hide this information or expose different adapter IDs even for displays on one card.

## Build the application

Use a checkout of the feature branch in a path without spaces. The upstream Visual Studio post-build copy commands assume that layout.

1. Install Visual Studio 2026 with Desktop development with C++, the v145 toolset and a Windows SDK. Open its x64 Native Tools Command Prompt.
2. For just the checker and routing tests, run `build-split.cmd check` from the repository root.
3. For the GUI, place [JUCE 9.0.6](https://github.com/juce-framework/JUCE/releases/tag/9.0.6) at `C:\JUCE` so the modules directory matches the Visual Studio project. Run `build-split.cmd`. The script runs the portable tests, builds the checker and invokes MSBuild for the x64 Release solution.
4. Install [official FxSound](https://www.fxsound.com/) for its virtual audio driver. Quit its tray application before running this fork. From `bin\x64`, run `FxSound.exe` so it finds its factory presets. Do not replace files in the installed application.

The fork uses a separate FxSound Split settings folder and defaults official update checks to off. User presets, driver state and some Windows registry preferences remain shared with the official app.

## Configure the pair

Open **Settings → Stereo Split**. Enable the feature, choose each display and select **Apply**. The identifier suffix distinguishes identical monitor names. **Refresh** reloads saved settings and the current device list. Use **Test left** and **Test right** with FxSound powered on. An identification tone briefly replaces program audio after DSP. **Swap monitors** moves the volume and delay with each device. Apply changes before testing again.

Each volume control attenuates the corresponding channel. Windows volume on the FxSound endpoint acts as a shared software master. The monitor hardware controls still apply. If one side arrives earlier, add delay to that side in 1 ms increments, up to 500 ms. Changing settings restarts audio briefly.

While enabled, the main output selector represents the pair. If either endpoint disappears the split renderer stops and retries the saved endpoint IDs about every two seconds. Windows may still switch its own default independently. Disable split mode and apply to resume regular device selection. If a driver update assigns new IDs, refresh and reselect both outputs.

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
