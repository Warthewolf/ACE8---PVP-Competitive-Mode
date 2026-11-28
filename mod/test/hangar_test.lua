-- Runs mod/ProjectRVNG/Scripts/rvng_hangar.lua's STANDBY texts (Hangar.apply) against fake menu pages and text blocks.
-- Usage: lua5.4 hangar_test.lua   (exits non-zero on the first failed check)
--
-- 2026-11-28 22:33, the first two-PC lobby: STANDBY -> SELECT AIRCRAFT -> STANDBY -> SELECT AIRCRAFT crashed the game
-- inside UE4SS. The lobby kept the first STANDBY page's text blocks and wrote to them every frame; leaving STANDBY
-- destroys the page, coming back builds a new one, and once the game freed the old one, IsValid on a kept wrapper read
-- freed memory. Here a freed widget fails the test on any use, and every touch of a widget off its page is counted.
local here = arg[0]:match("^(.*)[/\\]") or "."
package.path = here .. "/../ProjectRVNG/Scripts/?.lua;" .. package.path
RVNG_TICK_SYNC = true
ExecuteInGameThread = function(fn) fn() end
function LoopAsync() end
local _print = print
print = function() end
local function check(c, msg) if not c then print = _print; error("FAIL: " .. msg, 2) end end

local STANDBY, AIRCRAFT = "WBP_Menu_Hangar_StandbySetting_000_C", "WBP_Menu_Hangar_AircraftSettings_000_C"
local active, pageNames = 0, {}
RVNG_PageNow = function() return active end
RVNG_PageName = function(a) return pageNames[a] or "" end
RVNG_ReadyInfo = function(k) return ({ [0] = 2, 1, 0, 0, 0, 0, -1, 0 })[k] or -1 end   -- (the link up, nobody ready)
RVNG_LoNames, RVNG_LoPeerName, RVNG_Log = function() end, function() return "" end, function() end
FText = function(s) return { s = s } end

-- a page and its text blocks: block -> its WidgetTree -> the page (like UE4SS, GetOuter returns a new wrapper)
local touchesOff, useAfterFree = 0, {}
local function newPage(addr, n, lang)
  local page = { addr = addr, freed = false, blocks = {} }
  pageNames[addr] = STANDBY
  local function obj(a, outer) return { GetAddress = function() return a end, GetOuter = function() return outer and outer() end } end
  local pageObj = function() return obj(addr, nil) end
  local treeObj = function() return obj(addr + 1, pageObj) end
  local function block(path, text, id)
    local b = { text = text, sets = 0 }
    -- (lang: the game's TextID on each block, an FString as UE4SS gives it)
    if lang and id then b.TextID = { ToString = function() return id end } end
    -- (identifying a block the game lists in this very frame is safe while its page isn't freed: the search does that;
    -- reading or writing its text off its page means a kept wrapper, which is what crashed)
    local function use(what)
      if page.freed then useAfterFree[#useAfterFree + 1] = what .. " on a freed " .. path; error("use after free") end
      if active ~= addr and (what == "GetText" or what == "SetText") then touchesOff = touchesOff + 1 end
    end
    function b:IsValid() use("IsValid"); return true end
    function b:GetFullName() use("GetFullName")
      return "LiveLocalizeTextBlock /Game/Maps/Hangar/PL_Hangar003." .. STANDBY .. "_" .. n .. ".WidgetTree_" .. n .. "." .. path end
    function b:GetText() use("GetText"); local t = self.text; return { ToString = function() return t end } end
    function b:SetText(ft) use("SetText"); self.text = ft.s; self.sets = self.sets + 1 end
    function b:GetOuter() use("GetOuter"); return treeObj() end
    page.blocks[#page.blocks + 1] = b
    return b
  end
  local fr = lang == "fr"                              -- (a game in French: no English text to go by)
  page.ready = block("Row_Ready.Text_Body", fr and "SELECTION DES AILIERS" or "SELECT WINGMEN AIRCRAFT", "HangarSquadronMenu_Select_WingmanAircraft")
  page.sortie = block("Row_Sortie.Text_Body", fr and "DECOLLAGE" or "SORTIE", "HangarConfirmation_Select_Sortie")
  page.help = block("HelpText.Text_Body", fr and "Preparez-vous." or "Prepare for the mission.", "HangarConfirmation_Description_Sortie")
  page.opp = block("Flight.Text_Body", fr and "BAXTER (FR)" or "BAXTER", "HangarSelectaircraftTitle_Name_Wingman1")
  return page
end
local alive = {}
local searches = {}                                     -- (UE4SS's search of every object: who asked, on which page)
FindAllOf = function(cls)
  searches[#searches + 1] = { cls = cls, page = pageNames[active] }
  if cls == "LiveHangarManager" then return { { GetAddress = function() return 0x5000 end } } end
  if cls == "WBP_Menu_MainTop_000_C" then return MENU_TOPS or {} end
  if cls ~= "LiveLocalizeTextBlock" then return nil end
  local all = {}
  for _, p in ipairs(alive) do if not p.freed then for _, b in ipairs(p.blocks) do all[#all + 1] = b end end end
  return all
end

local Ready = require("rvng_ready")
local Hangar = require("rvng_hangar")
Ready.begin("Talos_1", "War")
Hangar.phase = "standby"
-- one game frame of the lobby (rvng_hangar.lua's Tick.everyFrame: the frame count, then apply)
local function frame(n) for _ = 1, n or 1 do Hangar.frames = Hangar.frames + 1; Hangar.apply() end end

-- 1. the first STANDBY: the lobby's texts on its rows
local A = newPage(0xA000, 1); alive[#alive + 1] = A
active = A.addr
frame(20)
check(A.ready.text == "READY UP (0/2)" and A.sortie.text == "SORTIE (LOCKED 0/2)" and A.opp.text == "Talos_1",
  "STANDBY shows the lobby, the opponent's name on the wingman's row (0.5.6: the FLIGHT names on again): " .. A.ready.text .. " / " .. A.sortie.text .. " / " .. A.opp.text)
check(touchesOff == 0, "nothing touched off its page")

-- 2. SELECT AIRCRAFT: the aircraft page is active; STANDBY is destroyed (its blocks still listed until the game frees them)
active = 0xB000; pageNames[0xB000] = AIRCRAFT
frame(30)
check(touchesOff == 0, "off STANDBY: none of its widgets touched (" .. touchesOff .. ")")

-- 3. back on a NEW STANDBY page: its own rows are written, never the old page's still-listed ones
local C = newPage(0xC000, 2); alive[#alive + 1] = C
active = C.addr
local oldSets = A.ready.sets + A.sortie.sets + A.help.sets + A.opp.sets
frame(20)
check(C.ready.text == "READY UP (0/2)" and C.sortie.text == "SORTIE (LOCKED 0/2)",
  "the new STANDBY gets the lobby's texts: " .. C.ready.text .. " / " .. C.sortie.text)
check(A.ready.sets + A.sortie.sets + A.help.sets + A.opp.sets == oldSets, "the old page's rows are not written")
check(touchesOff == 0, "nothing touched off its page (" .. touchesOff .. ")")

-- 4. the game frees the old page; SELECT AIRCRAFT again (the crash of 22:33), then STANDBY again, many frames each way
A.freed = true
for round = 1, 3 do
  active = 0xB000
  frame(20)
  local D = newPage(0xD000 + round * 0x100, 2 + round); alive[#alive + 1] = D
  C.freed = true                                      -- (each STANDBY left behind is freed in time)
  active = D.addr
  frame(20)
  check(D.ready.text == "READY UP (0/2)", "round " .. round .. ": the lobby on the newest STANDBY")
  C = D
end
check(#useAfterFree == 0, "no widget used after its page was freed: " .. table.concat(useAfterFree, "; "))
check(touchesOff == 0, "nothing touched off its page (" .. touchesOff .. ")")

-- 5. a STANDBY page whose blocks the scan can't tie to it (outers elsewhere) is left alone, not written
local E = newPage(0xE000, 9); alive[#alive + 1] = E
active = 0xF000; pageNames[0xF000] = STANDBY          -- (the active page is a STANDBY that E's blocks don't belong to)
local textSearches = function()
  local n = 0
  for _, s in ipairs(searches) do if s.cls == "LiveLocalizeTextBlock" then n = n + 1 end end
  return n
end
local before = textSearches()
frame(20)
check(E.ready.text == "SELECT WINGMEN AIRCRAFT" and #useAfterFree == 0, "blocks of another page are not written")
-- (0.5.6) a STANDBY whose rows aren't found is not searched every frame (UE4SS's search of every text block, frame after
-- frame: the hangar's lag?): once settled, then once every 30 frames
frame(100)
local n5 = textSearches() - before
check(n5 >= 2 and n5 <= 5, "a STANDBY whose rows aren't found: searched every 30 frames, not every frame (" .. n5 .. " searches in 120 frames)")

-- 6. (0.5.3) the opponent's plane: the host's crash of 2026-11-28 22:50 came right after a resent LOADOUT on the aircraft
-- page, in the LiveHangarManager search. A LOADOUT every 4 s; the search only for a changed plane, on a settled STANDBY.
local clock = 5000
os.time = function() return clock end
local peer = { seq = 0, plane = 21010, skin = 21012001 }
RVNG_LoPeer = function(k) return ({ [0] = peer.seq, peer.plane, peer.skin })[k] end
local hgOpp, shows = 0, 0
RVNG_HgOpp = function(p) hgOpp = hgOpp + 1; return p end
RVNG_HangarShow = function() shows = shows + 1; return 1 end
local function loadout(plane, skin) peer.seq = peer.seq + 1; peer.plane, peer.skin = plane or peer.plane, skin or peer.skin end
local function managerSearches(onPage)
  local n = 0
  for _, s in ipairs(searches) do if s.cls == "LiveHangarManager" and (not onPage or s.page == onPage) then n = n + 1 end end
  return n
end
local function second() clock = clock + 1; Hangar.step() end
Hangar.peerPlane, Hangar.peerSkin, Hangar.showPending, Hangar.seenPeer = nil, nil, false, 0
local G = newPage(0xF100, 20); alive[#alive + 1] = G
active = G.addr; frame(20); second(); second(); second()             -- (STANDBY up and settled, its texts found)
check(G.ready.text == "READY UP (0/2)", "G: the lobby up")
loadout(); second()
check(hgOpp == 1 and managerSearches() == 1 and shows == 1, "the first LOADOUT: the plane to the DLL and shown at once on STANDBY")
-- (0.5.4) the redraw rebuilds STANDBY's widgets on the same page (the host's crash of 23:07): the old ones freed
local G2 = newPage(G.addr, 22); alive[#alive + 1] = G2
G.freed = true
frame(30)
check(#useAfterFree == 0 and G2.ready.text == "SELECT WINGMEN AIRCRAFT", "right after the redraw: nothing touched, nothing searched yet")
frame(40)
check(#useAfterFree == 0 and G2.ready.text == "READY UP (0/2)", "settled: the rebuilt rows found again, the freed ones never touched: " .. table.concat(useAfterFree, "; "))
for _ = 1, 5 do loadout(); second(); second(); second(); second() end   -- (resent every 4 s, the same plane)
check(hgOpp == 1 and managerSearches() == 1, "a resent LOADOUT with the same plane: nothing done, no search (" .. managerSearches() .. ")")
active = 0xB000                                                      -- (SELECT AIRCRAFT: the aircraft page)
second()
loadout(28010, 28012001); second()
for _ = 1, 6 do loadout(); second(); second() end
check(hgOpp == 2, "a new plane on the aircraft page: to the DLL (the game puts it on the spot at its refresh)")
check(managerSearches(AIRCRAFT) == 0, "no search of every object off STANDBY (" .. managerSearches(AIRCRAFT) .. ")")
local H = newPage(0xF200, 21); alive[#alive + 1] = H
active = H.addr; second()
check(managerSearches() == 1, "back on STANDBY: not searched before it settles")
second(); second()
check(managerSearches() == 2 and shows == 2, "STANDBY settled: the new plane shown at once, one search (" .. managerSearches() .. ")")
for _ = 1, 4 do loadout(); second(); second(); second(); second() end
check(managerSearches() == 2 and #useAfterFree == 0, "and no more searches while nothing changes")

-- 7. (0.5.4) a match found while the game boots (a rejoin: 2026-11-28, both PCs): the hangar opens once the menu is up
local gos = 0
RVNG_HangarGo = function() gos = gos + 1; return 1 end
local lastMap = ""
RVNG_LastMap = function() return lastMap end
Hangar.phase, Hangar.retryStart = "off", false
Ready.begin("Talos_1", "War")
MENU_TOPS = {}
check(Hangar.start() == false and Hangar.retryStart == true and gos == 0, "no main menu yet: the start is put off")
second(); second()
check(gos == 0, "still booting: nothing")
lastMap = "/Game/Maps/Menu/PL_MainMenu.PL_MainMenu"
local inVp = false
MENU_TOPS = { { IsValid = function() return true end, IsInViewport = function() return inVp end, GetAddress = function() return 0x7000 end } }
second()
check(gos == 0, "the menu's map, the menu not on screen yet: nothing")
inVp = true
second()
check(gos == 1 and Hangar.phase == "travel" and not Hangar.retryStart, "the menu on screen: into the hangar")
Hangar.phase, Hangar.retryStart = "off", true
Ready.launched = true
second()
check(gos == 1 and not Hangar.retryStart, "a launched match: never")

-- 8. (0.5.6) a game in another language: the rows found by their TextID (the English texts aren't there)
Hangar.phase, Hangar.W, Hangar.standbyPage, Hangar.settleFrames = "standby", {}, nil, nil
Ready.launched, Ready.phase = false, "ready"
local Fp = newPage(0xF800, 30, "fr"); alive[#alive + 1] = Fp
active = Fp.addr
frame(40)
check(Fp.ready.text == "READY UP (0/2)" and Fp.sortie.text == "SORTIE (LOCKED 0/2)" and Fp.opp.text == "Talos_1",
  "a French STANDBY: the lobby written by the rows' TextIDs (" .. Fp.ready.text .. " / " .. Fp.sortie.text .. " / " .. Fp.opp.text .. ")")

print = _print
print("hangar_test: STANDBY texts only on the active STANDBY page; no widget used after its page is gone")
