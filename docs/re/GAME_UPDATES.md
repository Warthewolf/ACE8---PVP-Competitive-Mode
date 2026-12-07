# Game updates: what moved, and how RVNG finds it

## Steam build 26002268 -> 26581806 (exe of 2026-12-01; RVNG 0.5.9, 2026-12-07)

Found with the signature check (`tools/re/sigcheck.py`: 4 of 70 failed), the reflection dumps (Survival's usmap
diff), and the vtables. Checked in game with every autotest suite (below).

| What | Old | New | How RVNG follows it |
|---|---|---|---|
| Game instance members | UDM 0x8E0, Strix 0x910, NetMgr 0x928, P2P 0x930, Info 0x878, MapChange 0x888, MRMM 0x958 | all -0x20 (0x8C0, 0x8F0, 0x908, 0x910, 0x858, 0x868, 0x938) | fixed defines (rvng_rt.c GI_*); WebAPI (not reflected) taken as 0x950 |
| ALiveOnlineGameMode | state 0x758, loading 0x5f1, end kind 0x538, net object 0x738, finished 0x804, terminate 0x80c | +8 for everything past 0x521 (0x760, 0x5f9, 0x540, 0x740, 0x80c, 0x814) | `g_gmShift`, read at install from SetState's own `mov [rcx+disp]` (GmLayoutRead); 0x498 and 0x521 unchanged |
| Menu page vtable | base 0xDF, cancel input 0xE0, can-cancel 0xE5, decide 0xEE, cancel 0xEF, row-at 0xF2, selected idx/cmd 0xF3/0xF4, next 0x111 | all +1 | `g_vtShift`, read at install from the main menu's decide (`call [rax+disp]` at +44: VtShiftRead); the cancel input's tail jump built from it (CancelJmpOf) |
| Game mode's network slots | vf+0xc48 / vf+0xc50 use +0x738 | +0x740 | LbRegisterGM's byte checks built from GM_NETOBJ (GmNetSlotBytes); fixed in review: before it, no game-mode network object (no ExplosiveWeaponHit) in matches, with no test failing |
| Linker folding | web gate A, the items gate: their own functions | gate A = the master-data gate, items = lobbies | HookGate: a gate whose code is another gate's is counted as covered by that hook (g_gateCover), never hooked twice; RVNG_GateCalls counts only A's and B's own hooks, so on this build the prod test's "not asked again" sees B only |
| DgSetSkin | | new prologue | kSigDgSetSkin (sigs.h) |
| SetState / NextState / MainDecide | | the displacements above | masks over the displacements (sigs.h) |

Unchanged: the plane (TakeDamage vf 0xa38, Respawn 0xbf8, SetScore 0xc18, its fields), the network and user-data
managers' fields, the Strix/GAC/hangar managers' fields, the menu widget's +0x688 / +0x6c4.
Data: `PartsCostDataMap_` is gone from the game; the stats reader logs it as a missing group.

Server: a new baseline for `steam-26581806` (`node client/rvng.js baseline --game ... --exclude
Game/Binaries/Win64/dwmapi.dll`, uploaded on the admin page). Until it is up nobody on the new build scans clean.

In game on 0.5.9: prod 8/8, ui_pages 26/26, dm_p 47/47, dm_h 51/51, dm_g 46/46, dm_r 47/47, dm_kx 23/23,
hangar_p swap=1 35/35, hangar_p leave=2 22/22.

Found on the way (not the update): a B / Esc pressed under the JOINING MATCH cover on a page the walk was leaving
stayed pending on that page object and fired the next time the pilot opened it (hangar.h CoverPagesClear, 0.5.9).
