--[[
  rvng_hangar.lua : RVNG's lobby in the stock pre-sortie hangar (2026-11-21, runtime 0.4.3; docs/re/HANGAR.md).

  The user: "Players need to be able to select their aircraft and edit them in the hangar before the match starts",
  "launch straight into the hangar, and select all our options from the Screen where it also allows us to sortie",
  "I want the Sortie button to be blocked until both players have readied up", and only the opponent's plane next to
  yours ("delete the other wingman aircraft").

  A match found (main.lua's onLink, after Ready.begin) starts it:
    travel   the main menu's own travel into the hangar (RVNG_HangarGo: Mission014's context, one wingman spot)
    walk     the stock pages pressed through for the pilot, each by its own decide (the DLL's confirm-input hook):
             HANGAR MENU > START MISSION > aircraft > special weapons > squad > STANDBY, the plane as it was last set;
             (0.5.7) behind RVNG's "JOINING MATCH" cover (rvng_cover.lua: the user, "players might get worried"), the
             pilot's own menu presses held off under it, down at STANDBY
    standby  STANDBY is the lobby: SORTIE, SELECT AIRCRAFT, SP WEAPON 1 / 2, READY UP (was SELECT WINGMEN AIRCRAFT),
             SELECT PARTS, LEAVE THE HANGAR. The DLL takes SORTIE / READY UP / LEAVE (lobby.h); SORTIE stays refused (the
             menu's reject sound) until both pilots are ready, then either pilot's press launches both (Ready.sortie).
             Each second: this pilot's loadout to the opponent (RVNG_LoSend), the opponent's shown on the wingman's spot
             (RVNG_HgOpp: the DLL puts it in whenever the game sets that spot), the texts.
    the launch (Ready.onLaunch, main.lua) ends the session before the travel into the match (Hangar.stop).
  Leaving (LEAVE THE HANGAR, QUIT MISSION, or the opponent gone) travels back to the main menu (RVNG_HgLeave).
]]
local Hangar = { enabled = true, phase = "off", presses = 0, seenPeer = 0, walkPresses = 0, onStart = nil, onLeave = nil,
                 frames = 0, scanned = false }
local Tick = require("rvng_tick")
local Ready = require("rvng_ready")
local Cover = require("rvng_cover")
Hangar.cover = Cover

local TOP, STANDBY, SQUAD = "WBP_Menu_Hangar_Top_000_C", "WBP_Menu_Hangar_StandbySetting_000_C", "WBP_Menu_Hangar_SquadSetting_000_C"
-- the pages the walk confirms as they are (the plane, its weapons and parts as last set)
local WALK_THROUGH = {
  WBP_Menu_Hangar_AircraftSettings_000_C = true, WBP_Menu_Hangar_WeaponSettings1_000_C = true,
  WBP_Menu_Hangar_WeaponSettings2_000_C = true, WBP_Menu_Hangar_PartsSettings_000_Old_C = true,
  WBP_Menu_Hangar_PartsSettings_000_C = true,
}

local function native(name, ...)
  local f = rawget(_G, name)
  if type(f) ~= "function" then return nil end
  local ok, v = pcall(f, ...)
  if ok then return v end
  return nil
end
local function log(msg)
  if type(rawget(_G, "RVNG_Log")) == "function" then pcall(RVNG_Log, "hangar lobby: " .. msg) end
end
local function ascii(s) return (tostring(s or ""):gsub("[^\32-\126]", "?")) end
local function valid(o)
  if o == nil then return false end
  local ok, v = pcall(function() return o:IsValid() end)
  return ok and v == true
end
local function addrOf(o)
  local ok, a = pcall(function() return o:GetAddress() end)
  return ok and type(a) == "number" and a or nil
end
local function textOf(o)
  local ok, t = pcall(function() return o:GetText():ToString() end)
  return ok and t or nil
end
local function setText(o, t)
  if not valid(o) or textOf(o) == t then return end
  pcall(function() o:SetText(FText(t)) end)
end

-- the active menu page (the one whose tick asks the menus' confirm input: the DLL's hook) and its class
function Hangar.pageNow()
  local a = native("RVNG_PageNow")
  if type(a) ~= "number" or a == 0 then return nil, "" end
  return a, native("RVNG_PageName", a) or ""
end
-- a page's command rows: { i, menu (MenuID), level (LevelId) }
local function rows(a)
  local t = {}
  local n = a and native("RVNG_PageRows", a) or -1
  for i = 0, (n or 0) - 1 do
    local s = native("RVNG_PageRow", a, i) or ""
    local cmd, menu, lv = s:match("^([^|]*)|([^|]*)|([^|]*)|")
    t[#t + 1] = { i = i, cmd = cmd or "?", menu = menu or "?", level = tonumber(lv) or -9 }
  end
  return t
end
local function rowOf(a, menuId)
  for _, r in ipairs(rows(a)) do if r.menu == menuId and r.level == -1 then return r.i end end
end

-- the main menu on screen (the travel is its own request)
local function mainMenuAddr()
  local ok, tops = pcall(FindAllOf, "WBP_Menu_MainTop_000_C")
  local any
  for _, t in ipairs(ok and type(tops) == "table" and tops or {}) do
    if valid(t) then
      local okV, inVp = pcall(function() return t:IsInViewport() end)
      if okV and inVp then return addrOf(t) end
      any = any or addrOf(t)
    end
  end
  return any
end
-- the main menu on screen now (in the viewport): only then is a put-off start tried again
local function menuOnScreen()
  local ok, tops = pcall(FindAllOf, "WBP_Menu_MainTop_000_C")
  for _, t in ipairs(ok and type(tops) == "table" and tops or {}) do
    if valid(t) then
      local okV, inVp = pcall(function() return t:IsInViewport() end)
      if okV and inVp then return true end
    end
  end
  return false
end

-- a match was found and the link to the opponent started (main.lua, after Ready.begin): into the hangar
function Hangar.start()
  if not Hangar.enabled or type(rawget(_G, "RVNG_HangarGo")) ~= "function" then return false end
  local a = mainMenuAddr()
  if not a then
    -- (0.5.4) a match found before the main menu is up (a rejoin while the game boots: 2026-11-28, both PCs went
    -- through the menu's ready-up instead of the hangar): opened once the menu is on screen (Hangar.step)
    if not Hangar.retryStart then log("no main menu on screen yet: the hangar opens once it is") end
    Hangar.retryStart = true
    return false
  end
  Hangar.retryStart = false
  -- (0.5.7) the cover's objects found here, on the main menu before the travel: never while the hangar's pages load
  if Hangar.coverOn ~= false then Cover.prepare() end
  if Hangar.onStart then pcall(Hangar.onStart) end   -- (the pages step aside: rvng_pages.lua)
  Ready.needSortie = true
  if native("RVNG_HangarGo", a) ~= 1 then
    log("the travel into the hangar was refused (see the runtime's log)")
    Ready.needSortie = false
    return false
  end
  Hangar.phase, Hangar.t, Hangar.walkPresses, Hangar.seenPeer, Hangar.scanned = "travel", os.time(), 0, 0, false
  Hangar.walkPage, Hangar.walkPressed, Hangar.loBase = nil, nil, nil
  Hangar.peerPlane, Hangar.peerSkin, Hangar.showPending, Hangar.searches = nil, nil, false, 0
  Hangar.textWanted, Hangar.textSearches, Hangar.textMisses, Hangar.missAt = 0, 0, 0, nil
  Hangar.presses = native("RVNG_HgInfo", 2) or 0
  Hangar.W = {}
  log("into the hangar (the opponent: " .. ascii(Ready.opponent) .. ")")
  if Hangar.coverOn ~= false then Cover.begin(Ready.opponent) end
  return true
end

-- the launch (main.lua's Ready.onLaunch, before the travel into the match): the session over
local function searchesLine()
  return string.format("STANDBY's text searches: %d run (%d found nothing), %d frames wanted one; the opponent's spot shown %d time(s)",
    Hangar.textSearches or 0, Hangar.textMisses or 0, Hangar.textWanted or 0, Hangar.searches or 0)
end
function Hangar.stop()
  if Hangar.phase == "off" then return end
  log(searchesLine())
  native("RVNG_HgSortie", 0)
  native("RVNG_HangarEnd")
  Ready.needSortie = false
  Hangar.phase = "off"
  Cover.drop("the launch")
  log("the session over: the launch")
end

-- leave the lobby: back to the main menu (LEAVE THE HANGAR, QUIT MISSION, or the opponent gone)
function Hangar.leave(why)
  if Hangar.phase == "off" then return end
  log(searchesLine())
  local a = Hangar.pageNow()
  native("RVNG_HgLeave", a or 0)
  native("RVNG_HgSortie", 0)
  Ready.needSortie = false
  Hangar.phase = "off"
  Cover.drop("leaving the hangar")
  log("leaving the hangar: " .. tostring(why))
  if Hangar.onLeave then pcall(Hangar.onLeave, why) end
end

-- ---- STANDBY's texts -------------------------------------------------------------------------------------------------
-- The page's own LiveLocalizeTextBlocks, found by their stock texts: the READY UP row (SELECT WINGMEN AIRCRAFT), the
-- SORTIE row, the description line, and the FLIGHT panel's wingman name (Mission014's BAXTER).
-- Kept only while their STANDBY page is the active page (0.5.2). Leaving STANDBY (the aircraft page, B) destroys the
-- page and coming back builds a new one; the kept wrappers of the old page were still written to every frame, and once
-- the game freed it, IsValid on one read freed memory inside UE4SS: the game crashed (2026-11-28 22:33, the first
-- two-PC lobby: STANDBY -> aircraft -> STANDBY -> aircraft). So nothing here touches a widget unless STANDBY is the
-- active page and the widget was found on that very page (its outers lead to it).
local STOCK = { ready = "SELECT WINGMEN AIRCRAFT", sortie = "SORTIE", wingman = "BAXTER" }
-- (0.5.6) the same rows by their TextID (LiveLocalizeTextBlock's localisation key: the same in every language; read
-- off STANDBY in game, 2026-11-29 02:2x). The English texts stay as the fallback.
local KEY = { ready = "HangarSquadronMenu_Select_WingmanAircraft", sortie = "HangarConfirmation_Select_Sortie",
              wingman = "HangarSelectaircraftTitle_Name_Wingman1", flight = "HangarAircraftCaption_Name_Squadron" }
local function keyOf(o)
  local ok, id = pcall(function() local v = o.TextID; return v and v:ToString() or nil end)
  return ok and type(id) == "string" and id or nil
end
-- (0.5.4) The FLIGHT panel's names (this pilot's callsign, the opponent's name, plane and specials on the wingman's row)
-- are not written for now. The game rebuilds that panel on the same STANDBY page when the wingman's spot is redrawn,
-- and RVNG kept writing to (and reading) the rows it had found: the host's game crashed in UE4SS a few seconds after
-- the opponent's new plane was shown (2026-11-28 23:07, the third of the night's crashes, all in UE4SS on widgets the
-- game had freed). (0.5.6) On again: since 0.5.4 every STANDBY handle is dropped after each redraw RVNG makes and found
-- again once the page has settled, so the panel's rows are never kept across one (the hangar_p swap=1 run: the stand-in
-- changing planes every 6 s for a minute on STANDBY).
local FLIGHT_NAMES = true
local function onPage(o, page)
  local cur = o
  for _ = 1, 8 do                                  -- text block -> widget tree -> (row widget -> its tree ->) the page
    local ok, outer = pcall(function() return cur:GetOuter() end)
    if not ok or outer == nil then return false end
    local a = addrOf(outer)
    if a == nil or a == 0 then return false end
    if a == page then return true end
    cur = outer
  end
  return false
end
-- (0.5.6) Hangar.apply runs every frame on STANDBY, and a search that found nothing (the page still building, a redraw)
-- was run again the next frame: UE4SS's search of every text block, each one's outer chain climbed, frame after frame.
-- After a search that found nothing the next one on that page waits SEARCH_GAP frames (a new page is searched once settled); both counted (the frames that wanted one, the
-- searches run) and logged when the session ends, so a run shows it.
local SEARCH_GAP = 30
local function findTexts(page)
  local old = Hangar.W
  if old and old.page == page and old.ready and old.sortie then return true end
  Hangar.textWanted = (Hangar.textWanted or 0) + 1
  if Hangar.missAt and Hangar.missPage == page and Hangar.frames - Hangar.missAt < SEARCH_GAP then return false end
  Hangar.textSearches = (Hangar.textSearches or 0) + 1
  -- (a new STANDBY page: nothing of the old one is kept but the texts RVNG wrote, to recognise its rows by)
  local W = { page = page, readyText = old and old.readyText, sortieText = old and old.sortieText, oppText = old and old.oppText }
  Hangar.W = W
  local ok, all = pcall(FindAllOf, "LiveLocalizeTextBlock")
  if not ok or type(all) ~= "table" then return false end
  local lines, order = {}, {}
  for _, o in ipairs(all) do
    -- (0.5.6) IsValid first: UE4SS's search also lists objects the game is purging (unreachable, their outers maybe freed), and
    -- GetFullName climbs the outers: the game crashed in UE4SS building one's name as STANDBY replaced the squad page under
    -- a 2.5 s stall (2026-11-29 03:03). A reachable object's outers are reachable.
    -- Then the page's own blocks by their outers, and only theirs get a name built (not every text block in the game).
    local mine = valid(o) and onPage(o, page)
    local okN, n = false, nil
    if mine then okN, n = pcall(function() return o:GetFullName() end) end
    if mine and okN and type(n) == "string" and n:find("WBP_Menu_Hangar_StandbySetting_000_C", 1, true) then
      local t = textOf(o) or ""
      local id = keyOf(o)
      -- (0.5.4) its widget tree's number: the order the page built its texts in (UE4SS's search lists them in another
      -- order on a rebuilt STANDBY, so the FLIGHT panel's rows weren't lined up there: 2026-11-28, both PCs)
      order[#order + 1] = { o = o, t = t, id = id, k = tonumber(n:match(".*WidgetTree_(%d+)%.")) or 0 }
      if id == KEY.ready or t == STOCK.ready or (W.readyText and t == W.readyText) then W.ready = o
      elseif id == KEY.sortie or t == STOCK.sortie or (W.sortieText and t == W.sortieText) then W.sortie = o
      elseif id == KEY.wingman or t == STOCK.wingman or (W.oppText and t == W.oppText) then W.opp = o
      elseif n:find("HelpText", 1, true) and n:find("Text_Body", 1, true) then W.help = o end
      if not Hangar.scanned then
        -- (0.5.6) with each block's TextID (LiveLocalizeTextBlock's localisation key, FString): the rows are matched by
        -- their English text, which a game in another language doesn't show
        lines[#lines + 1] = (n:match("([^%.]+%.[^%.]+)$") or n) .. " = \"" .. ascii(t) .. "\"" ..
          ((id and id ~= "") and (" [" .. ascii(id) .. "]") or "")
      end
    end
  end
  -- the FLIGHT panel, in its order (run of 11:09): FLIGHT, this pilot's callsign, plane, SP 1, SP 2, then the wingman's
  -- (the opponent's spot): callsign, plane, SP 1, SP 2 (the page's own order: newest widget tree first, as built)
  table.sort(order, function(x, y) return x.k > y.k end)
  for i, e in ipairs(order) do
    if (e.id == KEY.flight or e.t == "FLIGHT") and order[i + 8] and order[i + 5].o == W.opp then
      W.me = order[i + 1].o                                    -- (the game's callsign, REX: the pilot's RVNG name)
      W.mine = { order[i + 2].o, order[i + 3].o, order[i + 4].o }
      W.theirs = { order[i + 6].o, order[i + 7].o, order[i + 8].o }
    end
  end
  if W.ready and not W.theirs and not Hangar.flightMissLogged then
    Hangar.flightMissLogged = true
    log("the FLIGHT panel's rows weren't matched (" .. #order .. " text blocks on STANDBY; the wingman's " .. (W.opp and "found" or "not found") .. ")")
  end
  if not Hangar.scanned and #lines > 0 then
    Hangar.scanned = true
    -- (four to a line: the runtime's log cuts a line at about 1000 characters, and with the TextIDs one line lost the
    -- rows after the FLIGHT panel, 2026-11-29 02:18)
    for i = 1, #lines, 4 do
      log("STANDBY's text blocks (" .. i .. "-" .. math.min(i + 3, #lines) .. " of " .. #lines .. "): " ..
        table.concat(lines, "; ", i, math.min(i + 3, #lines)))
    end
  end
  local found = W.ready ~= nil and W.sortie ~= nil
  Hangar.missAt, Hangar.missPage = not found and Hangar.frames or nil, page
  if not found then Hangar.textMisses = (Hangar.textMisses or 0) + 1 end
  return found
end

-- what STANDBY shows now: { ready row, sortie row, description, wingman name }
function Hangar.view()
  local opp = ascii(Ready.opponent or "your opponent")
  local I = function(k) return native("RVNG_ReadyInfo", k) or -1 end
  local mine, theirs = I(2) >= 1, I(3) >= 1
  local n = (mine and 1 or 0) + (theirs and 1 or 0)
  local launchLeft = I(6)
  if Ready.phase == "launching" and launchLeft >= 0 then
    return "LAUNCHING", string.format("SORTIE IN %d", math.floor(launchLeft / 1000) + 1),
      "Both pilots ready. Launching into the match against " .. opp .. ".", opp
  end
  if I(0) ~= 2 then
    return "READY UP", "SORTIE (LOCKED)", "Match found: " .. opp .. ". Connecting through Steam's relays...", opp
  end
  local sortie = (mine and theirs) and "SORTIE" or string.format("SORTIE (LOCKED %d/2)", n)
  local help
  if mine and theirs then
    help = string.format("Both pilots ready. Press SORTIE to launch against %s.", opp)
  else
    help = string.format("vs %s.  You: %s.  %s: %s.  SORTIE opens when both pilots are ready.", opp,
      mine and "READY" or "not ready", opp, theirs and "READY" or "not ready")
  end
  return mine and string.format("CANCEL READY (%d/2)", n) or string.format("READY UP (%d/2)", n), sortie, help, opp
end
function Hangar.apply()
  if Hangar.phase ~= "standby" then return end
  local page, name = Hangar.pageNow()
  if not page or name ~= STANDBY then Hangar.W = Hangar.W and { readyText = Hangar.W.readyText, sortieText = Hangar.W.sortieText,
    oppText = Hangar.W.oppText } return end      -- (off STANDBY: its widgets are going or gone; never touched again)
  -- (0.5.3) a new STANDBY is searched for its texts only once it has been up for a few frames (the page it replaced is
  -- still being taken down: UE4SS's search of every object is best kept away from that)
  if Hangar.standbyPage ~= page then Hangar.standbyPage, Hangar.standbyFrame = page, Hangar.frames end
  if not (Hangar.W and Hangar.W.page == page) and Hangar.frames - Hangar.standbyFrame < (Hangar.settleFrames or 15) then return end
  if not findTexts(page) then return end
  Hangar.settleFrames = nil
  local W = Hangar.W
  local ready, sortie, help, opp = Hangar.view()
  W.readyText, W.sortieText, W.oppText = ready, sortie, opp
  setText(W.ready, ready)
  setText(W.sortie, sortie)
  if W.help then setText(W.help, help) end
  if not FLIGHT_NAMES then
    Hangar.shown = { ready = textOf(W.ready), sortie = textOf(W.sortie), help = W.help and textOf(W.help) or nil }
    return
  end
  if W.opp then setText(W.opp, opp) end
  if W.me and Ready.me then setText(W.me, ascii(Ready.me)) end
  -- this pilot's plane and special weapons as its own FLIGHT row shows them go with the LOADOUT; the opponent's are
  -- written into the wingman's row
  if W.mine and valid(W.mine[1]) then
    local mine = ascii((textOf(W.mine[1]) or "") .. "|" .. (textOf(W.mine[2]) or "") .. "|" .. (textOf(W.mine[3]) or ""))
    if mine ~= Hangar.myNames then
      Hangar.myNames = mine; native("RVNG_LoNames", mine)
      log("this pilot's plane and specials as named to the opponent: " .. mine)
    end
  end
  local theirs = native("RVNG_LoPeerName") or ""
  -- (0.5.3: the opponent's plane name didn't show on either PC, 2026-11-28, while the name did: logged to see which half)
  if theirs ~= (Hangar.peerNamesSeen or "") then
    Hangar.peerNamesSeen = theirs
    log("the opponent's plane and specials as named: " .. ascii(theirs) .. (W.theirs and "" or " (the FLIGHT panel's wingman row not found)"))
  end
  if W.theirs and theirs ~= "" then
    local i = 0
    for part in (theirs .. "|"):gmatch("([^|]*)|") do
      i = i + 1
      if W.theirs[i] and part ~= "" then setText(W.theirs[i], part) end
    end
    Hangar.peerNames = theirs
  end
  Hangar.shown = { ready = textOf(W.ready), sortie = textOf(W.sortie), help = W.help and textOf(W.help) or nil,
                   me = W.me and textOf(W.me) or nil, opp = W.opp and textOf(W.opp) or nil }
end

-- ---- the opponent's plane ---------------------------------------------------------------------------------------------
-- (0.5.3) The opponent's LOADOUT comes every 4 s. Only a different plane or paint goes to the DLL (RVNG_HgOpp: the game
-- gets it whenever it sets the wingman's spot, on any page). Showing it at once means finding the LiveHangarManager with
-- UE4SS's search of every object, and that search is done only on STANDBY, settled: on 2026-11-28 it ran every 4 s on
-- every page, and right after a resent LOADOUT on the aircraft page (loading planes, the game freeing objects) it read a
-- freed object inside UE4SS and the game crashed (the host's second visit to the aircraft page).
local SHOW_SETTLE_S = 2
local function showOpponent(name)
  local seq = native("RVNG_LoPeer", 0) or 0
  if seq > Hangar.seenPeer then
    local plane, skin = native("RVNG_LoPeer", 1) or 0, native("RVNG_LoPeer", 2) or -1
    Hangar.seenPeer = seq
    if plane > 0 and (plane ~= Hangar.peerPlane or skin ~= Hangar.peerSkin) then
      Hangar.peerPlane, Hangar.peerSkin = plane, skin
      Hangar.oppPlane = native("RVNG_HgOpp", plane, skin)
      Hangar.showPending = true
    end
  end
  if not Hangar.showPending or name ~= STANDBY or os.time() - (Hangar.pageAt or 0) < SHOW_SETTLE_S then return end
  Hangar.showPending = false
  Hangar.searches = (Hangar.searches or 0) + 1
  local ok, mgrs = pcall(FindAllOf, "LiveHangarManager")
  local done = false
  for _, m in ipairs(ok and type(mgrs) == "table" and mgrs or {}) do
    local a = addrOf(m)
    if a and not done and native("RVNG_HangarShow", a, Hangar.peerPlane, Hangar.peerSkin) == 1 then done = true end
  end
  -- (0.5.4) the redraw can rebuild STANDBY's widgets on the same page: nothing found before it is touched again; the
  -- texts are found anew once the page has settled (about a second)
  if done and Hangar.W then
    Hangar.W = { readyText = Hangar.W.readyText, sortieText = Hangar.W.sortieText, oppText = Hangar.W.oppText }
    Hangar.standbyPage, Hangar.standbyFrame, Hangar.settleFrames = nil, nil, 60
  end
  log(string.format("the opponent's plane %s on the wingman's spot (%s)", tostring(Hangar.oppPlane), done and "shown" or "set for the game's next refresh"))
end

-- ---- the tick ------------------------------------------------------------------------------------------------------
function Hangar.step()
  if Hangar.phase == "off" then
    -- (0.5.4) the start put off for the main menu: once it is on screen (its map loaded, the menu in the viewport), and
    -- only while this match's ready-up is still on (not after it launched, was left or ended)
    if Hangar.retryStart then
      if not Ready.active() or Ready.launched then Hangar.retryStart = false; return end
      local m = native("RVNG_LastMap") or ""
      if type(m) == "string" and m:find("PL_MainMenu", 1, true) and menuOnScreen() then Hangar.start() end
    end
    return
  end
  local now = os.time()
  if Ready.phase == "left" then Hangar.leave("the opponent left") return end
  if Ready.phase == "launched" then Hangar.stop() return end
  local a, name = Hangar.pageNow()
  if Hangar.phase == "travel" then
    local m = native("RVNG_LastMap") or ""
    if m:find("PL_Hangar", 1, true) and name == TOP then
      Hangar.phase, Hangar.t, Hangar.lastPage, Hangar.pageAt = "walk", now, a, now
      Cover.walking()
      log("in the hangar: walking to STANDBY")
    elseif now - Hangar.t > 90 then
      log("the hangar didn't come up within 90 s")
      Hangar.leave("the hangar didn't load")
    end
    return
  end
  if a ~= Hangar.lastPage then Hangar.lastPage, Hangar.pageAt = a, now end
  if Hangar.phase == "walk" then
    if name == STANDBY then
      Hangar.phase = "standby"
      log("STANDBY: the lobby is up")
    end                                               -- (the presses: Hangar.walkFrame, every frame)
    if now - Hangar.t > 90 then
      log("STANDBY not reached within 90 s of the walk (on " .. tostring(name) .. ")")
      Hangar.t = now                                  -- (the pilot can still get there; the lobby works from STANDBY)
    end
  end
  -- every second, wherever the pilot is in the hangar: the loadout, the opponent's plane, the presses, SORTIE
  native("RVNG_LoSend")
  -- (the plan the user OK'd: changing the plane after readying un-readies the pilot): ready, then off STANDBY (editing)
  -- or a changed loadout sent: not ready any more (not once the launch is set: that is committed)
  local changes = native("RVNG_HgInfo", 12) or 0
  if Hangar.phase == "standby" and Ready.phase == "ready" and (native("RVNG_ReadyInfo", 2) or 0) >= 1 then
    if a and name ~= STANDBY then
      Ready.toggle(); Hangar.unreadies = (Hangar.unreadies or 0) + 1
      log("not ready any more: off STANDBY (" .. tostring(name) .. ")")
    elseif Hangar.loBase and changes > Hangar.loBase then
      Ready.toggle(); Hangar.unreadies = (Hangar.unreadies or 0) + 1
      log("not ready any more: the plane changed")
    end
  end
  if Hangar.phase == "standby" then Hangar.loBase = changes end
  showOpponent(name)
  native("RVNG_HgSortie", (Ready.bothReady and Ready.phase == "ready") and 1 or 0)
  local n = native("RVNG_HgInfo", 2) or 0
  if n > Hangar.presses then
    Hangar.presses = n
    local kind = native("RVNG_HgInfo", 3)
    if kind == 1 then Ready.sortie()
    elseif kind == 2 then Ready.toggle()
    elseif kind == 3 then Hangar.leave("the pilot left the lobby") return end
  end
  if name == STANDBY and Hangar.phase == "walk" then Hangar.phase = "standby" end
  if Hangar.phase == "standby" then Cover.finish() end
  Hangar.apply()
end

Tick.add(Hangar.step)
-- every frame too (the game rewrites a row's text on focus changes); counted, so a test can see it
-- The walk's presses, every frame (2026-11-21 12:5x: the 1 s tick and a 3 s gap made the walk ~20 s of flashing pages):
-- each page is pressed once, WALK_SETTLE_S after it became the active page (again only if it is still up 4 s later)
local WALK_SETTLE_S = 0.8
function Hangar.walkFrame()
  local a, name = Hangar.pageNow()
  if name == STANDBY then Cover.finish() end          -- (the cover goes on STANDBY's first frame, not the next tick)
  if not a or name == STANDBY then return end
  local t = os.clock()
  if a ~= Hangar.walkPage then Hangar.walkPage, Hangar.walkSeen, Hangar.walkPressed = a, t, nil end
  if t - Hangar.walkSeen < WALK_SETTLE_S then return end
  if Hangar.walkPressed and t - Hangar.walkPressed < 4 then return end
  local row
  if name == TOP then row = rowOf(a, "SelectAircraft") or 0
  elseif name == SQUAD then row = rowOf(a, "Standby")
  elseif WALK_THROUGH[name] then row = -1 end
  if row then
    native("RVNG_PagePress", a, row)
    Hangar.walkPressed, Hangar.walkPresses = t, Hangar.walkPresses + 1
  end
end

-- (RVNG's one game-thread loop, rvng_tick.lua: never a loop of its own, so no Lua runs on two threads)
Tick.everyFrame(function()
  if Cover.active() then
    local ok, err = pcall(Cover.frame)
    if not ok then
      Hangar.coverErrors = (Hangar.coverErrors or 0) + 1
      log("the cover's frame failed (" .. Hangar.coverErrors .. "): " .. tostring(err))
      if Hangar.coverErrors >= 3 then Cover.drop("its frame kept failing") end
    end
  end
  if Hangar.phase == "walk" then Hangar.walkFrame() end
  if Hangar.phase == "standby" then Hangar.frames = Hangar.frames + 1; Hangar.apply() end
end)
return Hangar
