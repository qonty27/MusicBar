**English** | [Русский](README.ru.md) · [MusicBar](../README.md)

# Yandex Music player sync

Player sync lets MusicBar start Yandex Music in the background, switch My Wave modes, play playlists and show the queue. Basic playback and volume controls work without sync. The Ynison client is built into MusicBar.

## Connect the player

1. In **Settings → Services**, [sign in](../OAUTH.md) with the same account you use in the Yandex Music desktop app.
2. Enable **Player sync** and confirm. If MusicBar restores your account in a new installation, it offers this choice once. Choosing **Not now** or closing the prompt leaves sync off. You can enable it later in **Services**.
3. Exit Yandex Music from the system tray. Press **Play** on the MusicBar pill to start it again. MusicBar leaves an already running player alone.
4. While a track is playing, select **Services → Check player sync**. MusicBar compares the track and playback state reported by Windows and Yandex Music.

## Troubleshooting

| Symptom | What to do |
|---|---|
| The player is offline | Check the network and account. Exit the desktop app from the tray and start it through MusicBar. |
| No local track | Press Play and wait for the title to appear on the pill. |
| Another device is playing | Check your phone and other devices. MusicBar never transfers playback automatically. |
| The queue changed but the track did not | The server confirmed the queue update. Check the player to see whether playback actually changed. |
| Sync stopped after sleep or a network outage | Once the connection returns, run **Check player sync** again. Automatic recovery is time-limited. |

MusicBar checks the device and track before changing the queue. It cancels the command on a mismatch and never retries queue changes automatically. My Wave sometimes reports only one upcoming track. MusicBar shows what the service returns.

## Why two MusicBar processes appear

MusicBar checks the player’s path and publisher before launch. A helper keeps a local Chromium debugging pipe open for the session. It opens no TCP debugging port. The helper adjusts Ynison activity and idle settings in memory and runs predefined actions in the player for readiness checks, recovery and Play requests. It leaves installed files unchanged.

Avoid force-closing the helper because doing so can close the player. Restarting MusicBar alone does not reconnect the local pipe. To return to normal startup, turn off sync, exit the player from the tray and reopen it directly.

Client updates can affect compatibility.
