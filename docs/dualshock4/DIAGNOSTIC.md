# DualShock 4 USB diagnostic

This is a Windows-only, standalone C++ tool. The game, `AudioManager`, `HiritiDirector`, and the input loop are not changed by this diagnostic. HIDAPI is an opt-in vcpkg manifest feature enabled by the Windows CMake presets; its dependency is restricted to Windows. The tool uses the repository's miniaudio and stb_vorbis sources and does not change Windows' default audio device.

## Build and launch

Open a Visual Studio Developer PowerShell with CMake 4.4 or newer and Ninja available, and with `VCPKG_ROOT` pointing to the existing vcpkg checkout. From any directory:

```powershell
$repo = 'Z:\Proyectos-github\02_Universidad\VGI\EscapeTheUAB'
cmake --preset windows-debug -S $repo
cmake --build --preset windows-debug --target DualShock4Diagnostic
& "$repo\build\windows-debug\bin\DualShock4Diagnostic.exe"
```

The first configure resolves the new HIDAPI feature through the pinned vcpkg baseline. Further builds use the existing vcpkg and CMake caches. Disable the tool for a Windows configuration with `-DENTORNVGI_BUILD_DS4_DIAGNOSTIC=OFF` if desired. Automated protocol checks run with:

```powershell
ctest --test-dir "$repo\build\windows-debug" -R DualShock4ProtocolSelfTest --output-on-failure
```

## USB reports used

- Device selection matches VID `0x054C`, PID `0x09CC`; before any output command the reader must receive a 64-byte USB input report with ID `0x01`. This prevents sending USB reports to a Bluetooth transport that shares the VID/PID.
- Input report offsets: four axes at bytes 1–4; D-pad and face buttons at byte 5; shoulders, digital triggers, Share, Options, and stick clicks at byte 6; PS/touchpad clicks at byte 7; analog L2/R2 at bytes 8–9.
- USB output is report ID `0x05`, 32 bytes. Byte 1 flags `0x01` (motor values valid), `0x02` (lightbar RGB valid), and `0x04` (lightbar blink valid); byte 4 is the small/right motor, byte 5 the large/left motor, bytes 6–8 RGB, and bytes 9–10 blink timings. The diagnostic sets both motor/RGB validity bits in every output report and writes all state values together, including zero values for explicit stop/off.
- Speaker routing is sent once as a separate feature report `E0 00 03`. It is not part of output report `0x05`; RGB and rumble updates therefore cannot overwrite its bytes.
- `--self-test` checks report ID/length, input parsing, both motor bytes, RGB fields, flags, reserved fields, and explicit motor stop/lightbar off without a controller.

The USB report sizes, fields, and V2 speaker-routing feature report are documented in [PS4 Developer wiki: DS4-USB](https://www.psdevwiki.com/ps4/DS4-USB). The report layout and valid flags are cross-checked against the Linux DualShock 4 implementation in [hid-playstation.c](https://github.com/torvalds/linux/blob/master/drivers/hid/hid-playstation.c). Miniaudio supports multiple simultaneous playback devices using separately configured playback engines/devices; see its [advanced engine example](https://miniaud.io/docs/examples/engine_advanced.html). HID enumeration and reports use [HIDAPI](https://github.com/libusb/hidapi).

## Physical diagnostic sequence

1. Connect the DS4 V2 by USB. Run the command above. Confirm the startup list includes VID `0x054C`, PID `0x09CC`, product/path, and that the background reader reports USB input ready.
2. Select `1`, move each stick through its range, press every face/shoulder/menu/stick/PS/touchpad button, and squeeze L2/R2 separately. Confirm axes range roughly 0–255 and triggers 0–255. Press a key to return.
3. Select `2`; test Red, Green, Blue, White, Orange, and Purple. Select `3` to turn the bar off.
4. Select `4`, enter `180`, and confirm the small motor runs briefly then stops. Repeat using `5` for the large motor. Both motors are always sent zero after the timed test.
5. Select `7` to send `E0 00 03`. Select `6`, identify the DS4 headphone/speaker playback endpoint by its displayed miniaudio device name, and enter its index. The default Windows output is shown for reference and left unchanged.
6. Select `8` to play `assets/audio/hirity/story/holahirity.ogg` on the selected DS4 audio endpoint. Press a key to stop early.
7. Select `9` to play the same real Hirity voice through the DS4 output and a continuous test tone through the current Windows default output at the same time. The tool cycles RGB and briefly pulses the small motor during playback. Listen for interruptions in the controller speaker. It sends both motors zero and turns the bar off when this test ends.
8. While the tool is running, unplug/reconnect USB. Confirm it reports disconnect, stops DS4 playback, detects the reconnected USB input, and returns the output state to motors off/lightbar off. Re-enumerate/select the DS4 audio endpoint after reconnect before running audio tests again.
9. Exit with `0`; the cleanup path stops both motors, turns off the lightbar, stops audio devices, closes HID, and exits HIDAPI.

Automated protocol checks do not prove physical light, haptics, audio routing, simultaneous output, or hot-plug behavior. Record those observations separately after running the sequence with the controller.
