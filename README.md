# AIMgram

An AIM 5.x–style Telegram client for old Windows. Native Win32, C++, single executable,
no .NET/Electron, MTProto 2.0 implemented from scratch.

![platform](https://img.shields.io/badge/platform-Windows%20XP%2B-lightgrey)

## Features

- AIM buddy list skin: Pinned / Buddies / Groups & Channels / Archive, unread markers,
  yellow group highlight, Offline group.
- AIM IM windows with real Telegram history, sender names, timestamps and sending.
- Themes: AIM Classic, XP Luna, Vista Aero, 7 Aero, 8 Metro, 10/11 Fluent, AIM Dark,
  plus Auto (by OS). Theme affects palette, fonts, bevels, tabs and button style.
- Minimize to tray, tray menu, balloon notifications.
- Phone login with code and 2FA cloud password (SRP), or saved-session auto-login.
- Stickers and emoji are rendered as AIM-style ASCII emoticons; photo and video
  thumbnails are downloaded and shown inline, and double-clicking a photo opens a
  large viewer. Files/voice notes appear as text labels.
- Multiple saved accounts in `sessions\`, a picker on the Sign On screen, and quick switching.
- Local dialog cache, so startup does not hit the network for the chat list.
- Time-skew tolerant: learns server time from replies (works on machines with a dead
  CMOS battery).
- Single static exe, ~800 KB, runs on Windows XP x86 (MinGW build) and Vista/7/8/10/11.

## Not implemented yet

- Original file download (viewer uses a 1280px Telegram preview), video playback, "save as".
- Multiple accounts on the login screen (single saved session for now).
- Live updates are replaced by polling open chats every ~4 seconds.

## Build

### MSVC (development, Vista+)

Requires Visual Studio with the C++ x86 toolset.

```
build-msvc.bat
```

Output: `build/aimgram.exe`.

### MinGW-w64 i686 (Windows XP)

Requires MinGW-w64 i686 (msvcrt runtime) with `g++`, `gcc`, `windres` in `PATH`.

```
build-xp.bat
```

Output: `build/aimgram-xp.exe` (PE subsystem 5.1, links only msvcrt + system DLLs).

## Telegram API credentials

The client does not contain API keys. Create your own application:

1. Open <https://my.telegram.org> and log in with your phone.
2. "API development tools" -> create an app (platform: Other).
3. Copy `api_id` and `api_hash` into `aimtg.ini` next to the exe:

```ini
[telegram]
api_id=12345678
api_hash=0123456789abcdef0123456789abcdef
```

Then run the client and sign in with your phone number.

`aimtg.ini`, `login.session` and `dialogs.cache` are created at runtime and are
**not** part of the repository. The session file is equivalent to a password:
keep it private.

## Layout

```
src/          Win32 UI (app, im, ui, sound) and resources
src/tg/       MTProto core: crypto, transport, TL schema walker, SRP, tg_client
res/          icon, sounds, resource script
docs/         TL schema (layer 236), progress notes, layout spec
```

`src/tg/tl_schema.h` is generated from `docs/telegram_api.tl`
(see `tools/gen_tl.py` in the development tree).

## Legal

AIMgram is not affiliated with AOL or Telegram. The AIM look is a nostalgic skin.
The bundled AIM sound effects and the AOL-style logo are trademarks of their
respective owners; remove `res/sounds` if you redistribute the project commercially.
