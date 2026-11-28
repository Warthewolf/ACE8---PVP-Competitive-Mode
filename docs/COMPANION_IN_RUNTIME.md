# The companion inside the runtime (0.5.0, 2026-11-21)

RVNG ships as a plain UE4SS mod: the `ProjectRVNG` folder in `ue4ss\Mods`, nothing else to install or run. The
companion app's job (`client/rvng.js run`) is done by the native runtime itself, `native/companion.h`, compiled into
`dlls\main.dll`. The user's decision of 2026-11-21: the mod goes on Nexus Mods, and a `.cmd`/PowerShell installer plus
Node.js would trip antivirus heuristics and lose players.

## What it does

The same as `createBridge` in `client/rvng.js`, ported line for line, over the same files in
`<game>\ProjectRVNG\bridge\` (the Lua side is unchanged):

| | |
|---|---|
| Account | `bridge\credentials.json`, the website's download (`server`, `apiKey`, `apiSecret`, `playerId`, `name`). Re-read every 5 s until there is one. The server must be `https://`, or `http://` to this PC (tests). |
| No account | a `request.json` is answered with `state: "signedout"` and what to do; `{ action: "register", name }` signs up at playrvngpvp.org and writes `credentials.json` (for an in-game sign-up screen; no UI writes it yet). |
| Queue | `request.json` `queue`: the file scan, the signed integrity report, `/api/queue/join`; 409 resyncs; 429 waits (`waiting`) and repeats; a non-clean verdict is `rejected` with the first 20 findings. `cancel`: leave and resync. |
| While queued or matched | `/api/queue/status` every second. |
| Match | `lobby.json` and `link.json` posted; `result.json` archived to `bridge\archive\` and posted; 409 "already submitted" counts as sent; a content rejection (400/403/404/409/410/413/422) renames the file `*.failed`; anything else is kept for the next tick. |
| Status | `state.json`, the same fields as before (`state`, `message`, `error`, `mode`, `match`, `findings`, `at`). |

The scan follows `client/lib/scan.js`: every file under the install root, never `<root>\EasyAntiCheat` or
`<root>\start_protected_game.exe` (not even listed), no `Saved` folders, logs, dumps, the bridge or the Node cache,
except that `.pak/.ucas/.utoc/.sig/.dll/.asi/.exe/.lua/.py/.js` files are always reported; links and junctions are
reported as `symlink` and never followed. The game version is `steam-<buildid>` from the Steam app manifest.

## Lag

- One thread of its own, in Windows' background mode (`THREAD_MODE_BACKGROUND_BEGIN`: low CPU and disk priority).
  Nothing runs on the game thread; the game never waits for it.
- File hashing stops while a match is armed (`g_matchOn`), between every 1 MB read, and pauses 2 ms every 16 MB.
- The scan cache (`bridge\scan_cache.txt`: size, last write, change time and file id per file) means only new or
  changed files are hashed. A warm-up scan 30 s after boot fills it, only at the menu and never while a match is on, so
  the first queue press doesn't wait for it; a press during the warm-up is shown at once.
- The log has each scan's time, files hashed, and the longest single read (`companion: scan N files in X ms ...`).
- In a match the thread only posts two small JSON files, then the result after the match.

## The network

WinHTTP (Windows' own HTTPS and certificate checks) to the account's server only. RVNG's EOS wall (`eoswall.h`) is
untouched: it rewires only the EOS SDK's own imports, and nothing here goes through them. Test runs keep the companion
off (`rvng_test.ini companion=0`, written by the autotest kit), so a run makes no network calls and no bridge folder,
whatever `credentials.json` the install has.

## With the Node companion

While `client/rvng.js run` runs it writes `bridge\companion.alive` (its time, every second); while that is under 5 s old
the runtime's companion stays passive and answers nothing. The friend package keeps working while players move over.

## Tests

- `sh native/tests/companion.sh`: builds `build/native/test/companion_test.exe` and runs its 26 offline checks (the JSON
  reader, the scan rules, the server address, SHA-256 and HMAC against known values, the nonce, URL encoding).
- `node --test native/tests/companion.test.js`: the exe against the real server on this PC, with a fake game: signed
  out, a refused and a good sign-up, the scan and its cache, queue, match, link, lobby, result (and already
  submitted), cancel, a rejected scan with its findings, a 429 and its repeat, passive while the Node heartbeat is
  fresh, half-written and refused files, the warm-up scan, and hashing held while a match is on.
- `sh native/tests/run.sh`: rt_test, 282 checks (the runtime builds with the companion in; `companion=0` read).
- Lua: `mod/test/ready_test.lua` covers the SCAN FAILED / NO ACCOUNT notice.

## First run on the user's PC (the plan)

1. Website: `npx wrangler deploy` in `server/` (the My profile settings, report, event join and Get RVNG pages).
2. Admin page, Build & mods: upload `build/release/mods-Project_RVNG-0.5.0.json` (`node tools/release/make.js`).
3. Install 0.5.0 into the game: `AC8_DIR="E:/SteamLibrary/steamapps/common/ACE COMBAT 8" sh tools/install_mod.sh`
   (or copy the release zip's `ue4ss` folder). Close any Node companion window (or keep it open to see the runtime stay
   passive: the log says so).
4. Save the account's `credentials.json` in `<game>\ProjectRVNG\bridge\`.
5. Start the game. RVNG's log (`Mods\ProjectRVNG\logs\`, newest): `companion: signed in as <name>`, then about 30 s after
   boot `companion: scan N files in X ms (N hashed, 0 from the cache; longest read Y ms)`. Watch the menu's frame rate
   during that first scan.
6. MULTIPLAYER > RANKED 1V1: SEARCHING; the admin page's Scans shows a clean scan (game version `steam-<build>`). Cancel.
7. Then a two-PC match with a friend on 0.5.0 (both with their own `credentials.json`).

## In game, two PCs (2026-11-28, runtime 0.5.0 → 0.5.4)

First runs on the user's PC and a friend's, over Steam's relays. Working end to end: the scan (first one 2.5 min for
~150 GB, longest read 47 ms; later scans from the cache in ms), the queue, the match, the hangar lobby with plane swaps
on both sides, the synced launch, both planes flying, time-up, both logs in (a verified result), back to the main menu.

Fixed on the way:
- **0.5.1** the game version without `Game\Binaries\Win64\steam_appid.txt` (not part of Steam's download: ACE COMBAT 8's
  own app id, 2288340, after it); the scanners never read `<root>\ACZero` (another game's mod setup); the server never
  compares `ACZero/`, both `steam_appid.txt` and the Mod Launcher's `IoStoreLoaderMod/loadorder.txt` (the first clean
  list held them); the release README starts the game with the Mod Launcher's Play modded.
- **0.5.2** the hangar lobby's STANDBY texts only on the STANDBY page on screen (its widgets kept across a page change
  crashed the game in UE4SS once freed); the ready-up step does nothing while searching.
- **0.5.3** UE4SS's search of every object (`FindAllOf`) only when needed: the wingman's spot searched for only when
  the opponent's plane changes, on a settled STANDBY; the menus' widgets dropped off the main menu's map.
- **0.5.4** after each redraw of the opponent's plane, STANDBY's widgets are found anew (the redraw rebuilds the FLIGHT
  panel; the kept rows crashed the host's game); the FLIGHT panel's names are not written for now; a match found while
  the game boots opens the hangar once the menu is up; **leaving**: the mod tells the server it left a match (the lobby
  left, the link lost), a new game session leaves a match an earlier one left open, and the server closes a match at
  once when both pilots have left (`POST /api/matches/:id/leave`, `server/test/leave.test.js`).

Weapons and animations: through 0.5.4 only `FLiveMessagePhysics` crossed, refreshed by RVNG, because a real match
reset the local plane's role to 1 along with the test-only switches (`MatchArm`). **0.5.5** keeps it at role 3, as
online (`DEATHMATCH_NATIVE.md` 6.4, 9.5): the game itself sends its Physics (with the pilot's input nested), locks,
weapon fire, hits and Damage, and its hits count on the copy; the host's ScoreUpdate goes to the guest in a real match
too. One PC (`dm_p`): missiles fired, hits, Damage, VICTORY 3202-0, RVNG's Physics refreshes 0. Two PCs (23:50): missiles
and guns both ways, the host applied the guest's hits (DamageClient), the host shot the guest down 4 times. Still wrong:
the guest's copy of the host froze at the guest's first death (cause open), and `matchstats.h` counts a received death
on the host as both pilots' (the match-end class counts include received messages), so the two logs disagree and the
server disputes the match.

## Not done yet

- **In game.** Nothing of 0.5.0 has run in the game: the DLL loads WinHTTP and BCrypt (both in every Windows), starts
  one more thread, and with `credentials.json` in the bridge talks to playrvngpvp.org. First run: the user's own
  install with their account, the log checked for the scan's time and the longest read, then a two-PC match.
- **The approval.** 0.5.0's files differ from the approved 0.4.4: `node tools/release/make.js` writes
  `build/release/mods-Project_RVNG-0.5.0.json`; upload it before anyone plays 0.5.0, then retire 0.4.4.
- **UE4SS's settings file.** The scan pins `UE4SS-settings.ini` exactly. Players who get UE4SS 3.0.1 elsewhere may have
  a different one (a console setting, for instance) and fail the scan. To decide: ship the expected settings file, or
  approve the known variants, or let the server accept any settings file whose mods-folder lines are the default.
- **An in-game sign-up screen** (a callsign typed in the game) writing `{ action: "register", name }`.
