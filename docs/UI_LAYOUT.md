# Buddy List layout (AIM skin over Telegram)

Setting `layout` in aimtg.ini: `full` (default) | `single` | `split`.

## full
```
▾ Pinned                (pinned dialogs: any type, sorted by pin order)
▾ <Telegram folder 1>   (messages.getDialogFilters, dialogs by folder_id)
▾ <Telegram folder 2>
▾ Buddies               (private chats / contacts)
▾ Groups & Channels     (basic groups + megagroups + broadcast channels)
▾ Archive               (folder_id = 1)
```
- Pinned chats are removed from their type section and shown only under "Pinned".
- Folder membership comes from `messages.getDialogFilters`; dialogs are fetched with
  `messages.getDialogs(folder_id=N)`. A chat may appear in several folders.
- Archive is the built-in folder id 1, only shown when non-empty and collapsed by default.
- Empty sections are hidden (except Buddies/Groups when the account has none? show 0/0).

## single
```
▾ Chats                 (everything except archive, ordered by date, pinned first)
▾ Archive
```

## split
```
▾ Buddies               (private chats)
▾ Groups & Channels
▾ Archive
```

## Visual rules
- Section header: bold name + `(online/total)`-style counters, expander triangle.
- Pinned header gets the yellow "sticky note" highlight; pinned chats get a small pin glyph.
- Unread: bold name + red `*`; group headers show total unread.
- Double-click opens the AIM IM window (history + send).
- Right-click: Pin/Unpin, Mute, Mark read, Add to folder (later).

## Data notes
- layer 236: `dialog#fc89f7f3` has `pinned:flags.2`, `folder_id:flags.4`.
- `messages.dialogsSlice#d1747044` adds `flags:# count:int topics:flags.0?Vector<ForumTopic>`.
- `messages.getDialogFilters` -> `DialogFilter#... id:int title:TextWithEntities pinned_peers /
  include_peers / exclude_peers`.
- Need extra API: `folders.editPeerFolders` later for "Add to folder".
