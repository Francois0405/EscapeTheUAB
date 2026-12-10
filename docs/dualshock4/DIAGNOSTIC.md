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
- USB output is report ID `0x05`, 32 bytes. Byte 1 sets `0x01` (motor values valid), `0x02` (RGB valid), and `0x80` (speaker volume valid). Byte 4 is the small/right motor, byte 5 the large/left motor, bytes 6–8 RGB, byte 22 is the speaker volume register (`0x00`–`0x4F`), and byte 23 is sent as the observed compatibility value `0x85`. The meaning/necessity of byte 23 is not established by the available source. Every RGB/rumble update includes the current speaker-volume fields so they are not overwritten.
- Speaker routing is sent as feature report `E0 00 03` (built-in speaker receives the right channel). The tool converts the voice to mono and duplicates it to left and right before playback, avoiding loss when the speaker route consumes only the right channel. Route and selected physical volume are reapplied after USB reconnect.
- Physical volume (menu 11) maps 0–100% to register `0x00`–`0x4F`, clamped at both ends. Digital gain (menu 12) is independent, applies only to controller voice, and is followed by a soft limiter capped at 0.95 to avoid clipping. Menu 8 plays the source level; menu 9 peak-normalizes the mono voice to 0.85 before digital gain. The Windows default device volume is not changed.
- `--self-test` checks report ID/length, input parsing, both motor bytes, RGB fields, volume flags and limits, byte 23 compatibility value, volume persistence across RGB/rumble changes, stereo downmix and the digital limiter without a controller.

The wired V2 feature route, volume flag, register range, channel behavior, and observed byte values are described in [PadForge issue #546](https://github.com/hifihedgehog/PadForge/issues/546). That source explicitly says byte 23 is included because it appeared in the report, while other implementations omit it; its role is not proven. The USB report layout is also cross-checked against [PS4 Developer wiki: DS4-USB](https://www.psdevwiki.com/ps4/DS4-USB) and the Linux [hid-playstation.c](https://github.com/torvalds/linux/blob/master/drivers/hid/hid-playstation.c). Miniaudio provides the playback endpoints; HID uses HIDAPI.

## Physical diagnostic sequence

1. Connect the DS4 V2 by USB. Run the command above. Confirm the startup list includes VID `0x054C`, PID `0x09CC`, product/path, and that the background reader reports USB input ready.
2. Select `1`, move each stick through its range, press every face/shoulder/menu/stick/PS/touchpad button, and squeeze L2/R2 separately. Confirm axes range roughly 0–255 and triggers 0–255. Press a key to return.
3. Select `2`; test Red, Green, Blue, White, Orange, and Purple. Select `3` to turn the bar off.
4. Select `4`, enter `180`, and confirm the small motor runs briefly then stops. Repeat using `5` for the large motor. Both motors are always sent zero after the timed test.
5. Select `7` to send `E0 00 03`. Select `6`, identify the DS4 playback endpoint, and enter its index. The Windows default output remains unchanged.
6. Select `11` and set physical volume to `100` for the first check (or a safer comfortable level); then use `8` for original-level Hirity voice and `9` for normalized voice. Press a key to stop. Use `12` to change only miniaudio gain (0–300%); the limiter prevents samples exceeding 0.95.
7. Select `10` to play normalized Hirity from the DS4 and a test tone through the main Windows output simultaneously, while cycling RGB and pulsing the small motor. Confirm audio remains audible while outputs update. The test stops both motors and turns the lightbar off afterward.
8. While the tool is running, unplug/reconnect USB. Confirm it reports disconnect, stops DS4 playback, detects USB again, and restores selected speaker volume and `E0 00 03`. Re-select the audio endpoint if Windows/miniaudio enumerates it with a new device ID.
9. Exit with `0`; the cleanup path stops both motors, turns off the lightbar, stops audio devices, closes HID, and exits HIDAPI.

Automated protocol checks do not prove physical light, haptics, audio routing, simultaneous output, or hot-plug behavior. Record those observations separately after running the sequence with the controller.
