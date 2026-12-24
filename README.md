# AntiSnipe OBS Helper

A free OBS plugin for [AntiSnipe](https://github.com/AntiSnipe/AntiSnipe). It sends AntiSnipe a second copy of your stream with a different audio track, so YouTube can get a mix without music while Twitch viewers still hear it.

You only need it if you want that second audio mix. AntiSnipe's stream delay works without it.

## Install

You need 64-bit Windows, OBS Studio and the AntiSnipe app.

1. Download the zip from the [latest release](https://github.com/AntiSnipe/obs-helper/releases/latest) and extract it.
2. Close OBS.
3. Double-click `Install AntiSnipe OBS Helper.bat` and accept the Windows permission prompt.

The installer isn't code-signed, so Windows may warn you before it runs. It does two things:

- Copies the plugin to `C:\ProgramData\obs-studio\plugins\antisnipe-obs-helper`.
- Turns on OBS's Twitch VOD Track option for custom servers by adding `EnableCustomServerVodTrack=true` to your OBS `user.ini`. It backs up that file first.

## Setup

1. Start AntiSnipe, then open OBS. The setup wizard opens the first time.
2. In OBS, open **Edit → Advanced Audio Properties**. On Track 2, leave your voice and game audio checked and uncheck your music.
3. In the wizard, choose Track 2 and click **Start Test**. The test passes when AntiSnipe receives the second stream.
4. In AntiSnipe, set the audio for your YouTube destination to **Use VOD-safe ingest**.

After that, the plugin starts and stops with your OBS stream. You can change the track or run the wizard again from the **AntiSnipe Helper** dock.

If YouTube still picks up music, check that every music source is unchecked on the track you chose.

## Privacy

The plugin talks only to the AntiSnipe app on your own PC, at `127.0.0.1`. It doesn't collect or send usage data.

## Uninstall

Close OBS and delete `C:\ProgramData\obs-studio\plugins\antisnipe-obs-helper`.

## Build it yourself

You need Visual Studio 2022 with **Desktop development with C++**, CMake 3.28 or newer, and Git.

```powershell
.\scripts\get-obs-sdk.ps1
.\scripts\build-windows.ps1
.\scripts\package-windows.ps1
```

The first script downloads the OBS source and its dependencies into `.sdk`, so it takes a while the first time. The finished zip goes in `dist`.

GitHub Actions runs the same scripts for every change, then checks that the plugin loads in OBS. Pushing a tag such as `v0.2.0` also creates a draft release.

## Contributing

Feel free to fork it, open a pull request, or make your own updates.

## License

[GPL-2.0-or-later](LICENSE), because the plugin links to OBS Studio, which uses the GPL. The AntiSnipe app is a separate program under the MIT license.
