# AIMTG — progress log

AIM-styled Telegram client, native Win32 (C++), single exe goal, XP x86 / Vista x64 friendly.

## Layout

```
aimtg/
  src/            UI (app/im/ui/sound) + resource.h
  src/tg/         MTProto core: crypto.cpp, mtproto.cpp, puff.c (inflate)
  res/            aim.rc, aim.ico, sounds/
  tools/          test_crypto, test_hs, test_rpc, test_dh, test_ige, shot.ps1
  docs/           telegram_api.tl (TDLib layer 236), td_version.h, this file
  build-msvc.bat  UI build (MSVC x86)
  build/          aimtg.exe, test_*.exe, screenshots
```

## Verified working (against real Telegram servers)

1. SHA1/SHA256, AES-128/256, AES-IGE, AES-CTR, Montgomery 2048-bit modpow, Pollard rho pq,
   RSA. All test vectors pass, including Telegram's published DH sample (auth key + IGE).
2. Obfuscated/plain TCP transport to DC1/2/4/5 (plain intermediate works; obfuscation TBD).
3. Full DH handshake: req_pq_multi -> resPQ -> req_DH_params -> set_client_DH_params -> dh_gen_ok.
   Auth key id + server salt extracted (~1.4 s).
4. MTProto 2.0 encrypted RPC: msg_key, KDF2 (X=0/8), payload padding, containers,
   rpc_result, bad_server_salt, msgs_ack.
5. `invokeWithLayer(236)` + `initConnection(api_id=...)` + `help.getConfig` returns a
   gzip-compressed Config; gzip/inflate via puff; config body parsed (960 bytes, dc_options seen).
6. Login: `auth.sendCode` -> `auth.signIn` -> `account.getPassword` -> SRP (SHA256/SHA512/
   PBKDF2-HMAC-SHA512 100k + 2048-bit modpow) -> `auth.checkPassword` = LOGIN OK.
   Auth key saved to `build/login.session`.
7. `messages.getDialogs` returns `dialogsSlice#d1747044`: 399 chats total, 23 per slice.
8. Schema-driven TL walker (`src/tg/tl.cpp` + generated `tl_schema.h` from `docs/telegram_api.tl`,
   layer 236): skips any object (Message with media included), extracts named fields.
   Verified on the real dialogs response: 21 users, 31 chats/channels, DM titles, usernames,
   unread counters and last-message previews parsed correctly.
9. High-level engine `src/tg/tg_client.cpp`: open saved session, users.getUsers (self),
   messages.getDialogs, messages.getHistory, messages.sendMessage. Verified live:
   101 dialogs in one page (399 total), history parsed, message sent to Saved Messages and
   read back. Note: layer 236 peer ids are inputPeerUser#dde8a54c / inputPeerSelf#7da07ec9.
10. Two-way test with a second account (@second_account): resolveUsername, send, and incoming
    messages parsed with correct sender names. Fixed: async `updates` packets no longer
    mistaken for the next RPC answer (match req_msg_id); DM incoming messages omit from_id,
    fallback to the dialog peer.
11. UI integration: app auto-opens the saved session (aimtg.ini api_id + login.session),
    Buddy List shows real dialogs in Pinned / Buddies / Groups & Channels / Archive,
    IM window loads history (real timestamps, sender names), Send goes through
    messages.sendMessage, open chats are polled every ~4 s for new messages.
12. Dialogs: paginated fetch (100 per page) + separate Archive folder request; local dialog cache
    (`build/dialogs.cache`, ~200 KB) now makes startup ~0.4 s, with My AIM -> Refresh Buddy List
    for a forced network refresh.
13. MinGW-w64 i686 build works: `build/aimgram-xp.exe` (765 KB, static, subsystem 5.1,
    only KERNEL32/USER32/GDI32/SHELL32/WINMM/WS2_32/ADVAPI32/msvcrt imports, no Vista+ APIs).
    Runs on Win11; ready for Vista/XP testing.
14. Themes: AIM Classic, XP Luna, Vista Aero, 7 Aero, 8 Metro, 10/11 Fluent, AIM Dark,
    plus Auto (RtlGetVersion). My AIM -> Themes, saved to aimtg.ini [ui] theme. Palette,
    fonts (Tahoma/Segoe UI), flat bevels and banner colors are theme-driven.
16. Button styles per theme: Classic 3D, XP rounded gradient, Aero glossy, Metro flat with
    accent press, Fluent rounded with hover outline. Buttons, toolbar and tabs share the style.
17. In-app login: Sign On -> auth.sendCode -> code -> auth.signIn -> 2FA SRP -> session saved,
    ini updated, Buddy List auto-opens. Login window state machine updates labels/hints.
    Multi-account: sessions stored in sessions\\<phone>.session + .ini metadata, current session in aimtg.ini, Sign On screen lists saved accounts with Use/Delete, switching restarts the client.
15. Time skew handling: on bad_msg_notification the client learns server time from the
    response msg_id, resets seq/last_msg_id and retries; corrected offset is saved.
    Verified on the old Vista laptop with a broken CMOS clock.

Notes / gotchas already fixed:
- TL strings are zero-padded to 4 bytes; Vector fields are boxed with 0x1cb5c415 (but
  msg_container uses a bare vector in practice).
- RSA_PAD: legacy SHA1(data)+data+random-to-255 is accepted by the server (used now).
- Encrypted plaintext header is 32 bytes (salt8+session8+msgid8+seq4+len4); padding 12..27.
- Server cannot use a `p_q_inner_data` (non-DC) key with a different DC.

## Known issues

- Transport obfuscation (0xee/0xdd obfuscated2) times out; plain intermediate is used.
  Needs root-cause (possibly header tag/DC field) before shipping to restrictive networks.
- Auth key is persisted in a raw file (build/login.session), no encryption at rest.
- gzip works; large responses OK.
- 2FA (SRP) not implemented yet.

## Next steps

1. Engine module (tg_client): session store (multi-account), auto-login, login (phone/code/2FA).
2. `messages.getDialogs` -> Buddy List; `messages.getHistory` -> IM window;
   `messages.sendMessage` -> send; `updates.getDifference` -> incoming.
3. Login window: list of saved sessions + "add account"; auto-pick single session.
4. Themes: AIM Classic, XP Luna, Vista/7 Aero, 8 Metro, 10/11 Fluent.
4. Live updates (`updates.getDifference` + updateNewMessage) and typing/read.
5. Wire the engine into the AIM UI (login window -> Buddy List from dialogs).
6. Themes: AIM Classic, XP Luna, Vista/7 Aero, 8 Metro, 10/11 Fluent.
7. XP-compatible final build (MinGW i686) + import audit.

## API credentials

api_id / api_hash are user-provided and must live only in `aimtg.ini` next to the exe.
Never hardcode them into sources or the resource file.
