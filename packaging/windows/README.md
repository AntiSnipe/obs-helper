# AntiSnipe OBS Helper

This free OBS plugin lets AntiSnipe receive a clean YouTube-safe mix while your normal OBS stream still goes to AntiSnipe.

## Install

1. Extract the zip first. The installer cannot run from inside it.
2. Close OBS.
3. Double-click `Install AntiSnipe OBS Helper.bat`.
4. Accept the Windows permission prompt.
5. Open OBS.
6. Open the `AntiSnipe Helper` dock if it is not already visible.
7. Follow the setup wizard.

The installer puts the plugin in:

```text
C:\ProgramData\obs-studio\plugins\antisnipe-obs-helper\bin\64bit
```

The installer also tries to enable Twitch VOD Track for OBS Custom RTMP. It backs up your OBS `user.ini` first, then adds this under `[General]`:

```ini
EnableCustomServerVodTrack=true
```

## OBS Audio Setup

Use Track 2 for your YouTube-safe mix:

1. In OBS, open `Edit > Advanced Audio Properties`.
2. Leave voice and game audio checked on Track 2.
3. Uncheck music sources on Track 2.
4. Keep music checked on Track 1 if you still want Twitch to hear it.

## Test Before Going Live

1. Start the AntiSnipe desktop app.
2. In OBS, open the AntiSnipe Helper dock.
3. Click `Start Test`.
4. Confirm AntiSnipe receives the VOD-safe stream.

If YouTube can still hear music, remove the music source from Track 2 in OBS Advanced Audio Properties.

## Twitch VOD-Safe Audio

Use this when Twitch viewers should hear music live, but the Twitch VOD should not save that music.

1. Close OBS.
2. In OBS, go to `File > Show Settings Folder`.
3. Open `user.ini`.
4. Under `[General]`, add `EnableCustomServerVodTrack=true`.
5. Save the file and reopen OBS.
6. Put your Twitch stream key in OBS Custom RTMP, not in AntiSnipe Multistream.
7. Enable Twitch VOD Track in OBS Output settings.
8. Set the VOD track to Track 2.
9. Keep music on Track 1 and remove music from Track 2 in Advanced Audio Properties.

In AntiSnipe, keep the Twitch destination on Preserve audio. Do not force Twitch to Track 1 or Track 2.

## Uninstall

To uninstall, close OBS and delete `C:\ProgramData\obs-studio\plugins\antisnipe-obs-helper`.

## License

GPL-2.0-or-later. The source code is at https://github.com/AntiSnipe/obs-helper
