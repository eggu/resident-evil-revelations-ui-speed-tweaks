# Resident Evil Revelations — UI Speed Tweaks

Enough with pressing OK! The game saves and asks you to confirm all the time, makes you wait for a slow RE.NET connection, and plays a long transition after the title screen. This mod cuts that down so you get back to playing sooner.

An ASI mod for the Steam version of Resident Evil Revelations. It confirms messages that have a single OK button, shortens the fixed waits of save and load messages to a tenth, and gives up on an unresponsive RE.NET connection after 3 seconds. The title screen, menus and messages play their animations at 4× speed, the eye sequence after the title screen is skipped, and so is the "Previously on" recap at the start of each episode. Raid results move through their scores 3× faster. Each feature and speed can be changed in a settings file.

[한국어](README.ko.md)

## Supported environment

The current Steam PC version of Resident Evil Revelations, with a 32-bit ASI loader that loads ASI files from the game's `scripts` folder. It works in a Windows or Wine installation. On any other version of the game the mod changes nothing, and its log says `Unsupported executable.`

## Installation

1. Exit the game.
2. In Steam, right-click Resident Evil Revelations and choose **Manage → Browse local files**.
3. Copy `RERev.UISpeedTweaks.asi` and `RERev.UISpeedTweaks.ini` from the package into the `scripts` folder. Create the folder if it does not exist. When updating, keep your existing `RERev.UISpeedTweaks.ini` if you have changed it.
4. Start the game. `RERev.UISpeedTweaks.log` in the `scripts` folder lists the features that were applied.

The package does not include an ASI loader. Resident Evil Revelations Fusion Fix already includes one. Otherwise, put the **Win32** `dinput8.dll` from [Ultimate ASI Loader](https://github.com/ThirteenAG/Ultimate-ASI-Loader) next to `rerev.exe`. Back up any existing `dinput8.dll` instead of overwriting it.

## Settings

Edit `RERev.UISpeedTweaks.ini` with a text editor, then restart the game. A missing file or key uses the default.

| Section | Key | Default | Range | What it changes |
|---|---|---|---|---|
| `[AutoConfirm]` | `Messages` | 1 | 0–1 | Confirms the startup autosave notice and other single-OK information messages |
| `[AutoConfirm]` | `RENETFailure` | 1 | 0–1 | Confirms the RE.NET connection failure message |
| `[ShortenWaits]` | `SaveLoad` | 10 | 1–100 | Divides the fixed waits of the saving indicator and save/load messages such as "Save successful." (`1` keeps the original wait) |
| `[RENETTimeout]` | `Enabled` | 1 | 0–1 | Limits how long the game waits for RE.NET |
| `[RENETTimeout]` | `Seconds` | 3 | 1 or more | RE.NET time limit in seconds |
| `[SkipTitleEyeSequence]` | `Enabled` | 1 | 0–1 | Fades the eye sequence after the title screen to black and skips the rest |
| `[SkipTitleEyeSequence]` | `FadeSpeed` | 4 | 0.25–16 | Speed of that fade (`1` takes 0.5 seconds) |
| `[SkipEpisodeRecap]` | `Enabled` | 1 | 0–1 | Skips the "Previously on" recap at the start of episodes 2 to 12 |
| `[AnimationSpeed]` | `Title` | 4 | 0.25–16 | Title screen animations, and the wait and fade after pressing start |
| `[AnimationSpeed]` | `Menu` | 4 | 0.25–16 | Menu animations and fades, including the pause menu, save slot screen and main menu opening |
| `[AnimationSpeed]` | `Messages` | 4 | 0.25–16 | Message window animations and fades, such as the quit confirmation, save/load messages and RE.NET messages |
| `[AnimationSpeed]` | `RaidResult` | 3 | 0.25–16 | Raid results: the waits between steps and the window and reward animations |

On/off keys use `1` for on and `0` for off. Speeds are multipliers: `1` keeps the original speed and turns that change off. A value outside its range uses the default.

## Known limitations

- After the eye sequence, the game spends several seconds loading before the main menu appears. That wait is not shortened.
- Only known information messages are confirmed automatically. Messages that ask you to choose still wait for you.
- After some episodes, the episode ending screen can stay on top of the results screen. The results still respond to the confirm button, so you can continue. This also happens with the mod's changes paused during the ending, and the cause is not known yet.

## Removal

Exit the game and delete `RERev.UISpeedTweaks.asi` from the `scripts` folder. The `.ini` and `.log` files can be deleted too. The mod does not modify the game executable or save files.

## Build

Requires Python 3.10+ and `i686-w64-mingw32-gcc`:

```sh
python3 build.py
```

The package is written to `dist/RERev-UI-Speed-Tweaks-1.0.3.zip`. Building does not need the game.

## License

[MIT](LICENSE)
