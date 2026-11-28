Project RVNG {{VERSION}} - ranked 1v1 for ACE COMBAT 8
=====================================================
Head-to-head dogfights against other pilots, on a ladder with ratings, knockout events and a website:
{{SITE}}

RVNG never uses Bandai Namco's online services and never touches the game's anti-cheat. Matches run over Steam's
relay network between the two PCs; the RVNG server only pairs pilots, checks both installs are clean, and records the
results.


Needs
-----
- ACE COMBAT 8 on Steam, up to date.
- UE4SS 3.0.1 for ACE COMBAT 8 (dwmapi.dll next to AceCombat8.exe and a "ue4ss" folder), with its settings unchanged,
  for example from ACE8 Mod Launcher's "Set up modding". Ranked play checks the loader's files too. The Mod Loader
  (IoStoreLoaderMod) may stay; the pak mods in it may not.


Install
-------
1. Close the game. Take your other mods out of the game (ACE8 Mod Launcher: Mods page, Remove; they can be restored
   later), and delete an older ...\ue4ss\Mods\ProjectRVNG folder if you have one.
2. Copy the "ue4ss" folder from this zip into
       ...\steamapps\common\ACE COMBAT 8\Game\Binaries\Win64\
   and let Windows merge the folders.
3. Your RVNG account: sign up at {{SITE}}, click "Download credentials.json", and save it in
       ...\steamapps\common\ACE COMBAT 8\ProjectRVNG\bridge\
   (RVNG makes that folder the first time the game starts with it; you can also make it yourself.)
4. Start the game modded, the way you start any UE4SS mod: for example ACE8 Mod Launcher's "Play modded". (Steam's own
   Play button starts the anti-cheat, which stops UE4SS and every mod.) There's nothing else to run.


Play
----
Main menu -> MULTIPLAYER -> RANKED 1V1 or CASUAL 1V1. RVNG checks your game files (the first time takes a few
minutes, after that seconds), then looks for an opponent. When one is found, both of you ready up and launch into the
match together. Results show on the website a moment after the match.

If the menu says SCAN FAILED, it names the file that isn't from a clean install: another mod, a trainer, or a tool's
leftover. Remove it (or verify the game files in Steam) and press again. NO ACCOUNT means step 3 isn't done yet.


Fair play
---------
Other mods are not allowed in ranked play, except cosmetic mods the RVNG admins have approved. Your account is yours:
don't share credentials.json.


Uninstall
---------
Delete ...\Game\Binaries\Win64\ue4ss\Mods\ProjectRVNG and the ...\ACE COMBAT 8\ProjectRVNG folder.


Problems
--------
RVNG's log: ...\Game\Binaries\Win64\ue4ss\Mods\ProjectRVNG\logs\ (newest file). Send it with your report.

Project RVNG is a community project, not affiliated with or endorsed by Bandai Namco Entertainment Inc.
ACE COMBAT is a trademark of its respective owner.
