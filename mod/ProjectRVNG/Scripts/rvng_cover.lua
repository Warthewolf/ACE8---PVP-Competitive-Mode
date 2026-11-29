--[[
  rvng_cover.lua : "JOINING MATCH" over the hangar walk (0.5.7).

  The user (2026-11-29), on the walk that presses through the hangar's pages for the pilot (rvng_hangar.lua): remove it,
  "players might get worried". Chosen: keep the walk (the pages it confirms are what set the pilot's plane, specials and
  weapons) and hide it behind a "Joining match..." cover.

  The cover is built the way Survival Mode builds its HUD (the user's other mod, its hard rule 18): UUserWidget is Abstract
  (constructing one is fatal in a shipping build), so the widget is a stock widget blueprint with no script of its own
  (WBP_HUD_NonGlowMessage_000, its own parts collapsed) made with WidgetBlueprintLibrary.Create, and the concrete widgets
  (Image, TextBlock, CanvasPanel, ScaleBox, SizeBox) are made with StaticConstructObject in its WidgetTree. A black
  image fills the root canvas (the whole screen, any aspect: Survival's rule 81); the texts sit on a 3840x2160 design box
  (ScaleBox ScaleToFit) in the middle. In the viewport at ZORDER, over the menus, hit-testable (no clicks reach them).

  Its life:
    Cover.begin(opponent)  Hangar.start, on the main menu just before the travel: prepared (below), and the DLL holds the
                           player's menu presses off from now (RVNG_HgCover: confirm and B; the walk's own presses go
                           on). The cover is built once the hangar's own player controller is there: the main menu's
                           world takes its viewport widgets down when it goes, so one built there would vanish with it.
    Cover.frame()          every frame while it is wanted or fading: built / checked, the bar's runner moved, the walk
                           watched: one page for STUCK_S of running time, or WALK_MAX_S in all, lifts it (logged with the
                           page) so the pilot sees where the walk stopped and the presses are theirs again.
    Cover.finish()         STANDBY is up: HOLD_S more (the page drawn), then the presses are the pilot's and it fades
                           out over FADE_S.
    Cover.drop(why)        leaving or the launch: down at once.

  No object search while it is up (the crash class of 0.5.1-0.5.7). UE4SS's StaticFindObject, FindFirstOf and FindAllOf
  all walk the whole object array and read every object's name, and the hangar's page loads free objects as they go:
  the first in-game run of this cover looked itself up with StaticFindObject every frame and crashed in that walk
  (UE4SS+0x3e3732 under its FindObject, 2026-11-29 13:55, as the HANGAR MENU came up; the same place as 0.5.3's
  FindAllOf crash). So:
    - everything the cover needs is found once per game session, on the main menu just before the travel
      (Cover.prepare: the game instance, the widget classes, the font, the libraries); the base blueprint class and the
      font are pinned (GameInstance.ReferencedObjects, as rvng_menu.lua pins its table), so they stay loaded;
    - the cover itself is pinned from its creation until it is taken down (its slot in ReferencedObjects given back to
      the base class then), so the game can't free it while RVNG holds it: no look-up is needed before a touch;
    - the hangar's player controller is asked for (GetPlayerController, a call, not a search) only once the DLL saw the
      hangar's map requested.
]]
local Cover = { want = false, w = nil, builds = 0, frames = 0, shown = 0, lifted = nil, opponent = "", state = "off",
                scans = 0, ready = nil }

local BASE = "/Game/Blueprints/UI/WBP/HUD4K/Campaign/WBP_HUD_NonGlowMessage_000.WBP_HUD_NonGlowMessage_000_C"
local FONT = "/Game/UI/Font/UI_FontSet_ja.UI_FontSet_ja"
local DESIGN_W, DESIGN_H = 3840, 2160
local ZORDER = 30000
local VIS = { Visible = 0, Collapsed = 1, Hidden = 2, HitTestInvisible = 3, SelfHitTestInvisible = 4 }
local HOLD_S, FADE_S = 0.4, 0.45
local STUCK_S, WALK_MAX_S = 25, 100           -- (running time: a frame counts 0.25 s at most, so a game stall doesn't)
local MAX_BUILDS, LOOK_EVERY = 3, 15           -- (the hangar's player controller asked for every LOOK_EVERY frames)
local TRACK_W, RUNNER_W, SWEEP_S = 720, 180, 1.6
local WIDGETS = { "Image", "TextBlock", "CanvasPanel", "ScaleBox", "SizeBox" }
Cover.now = os.clock                           -- (the Lua tests' clock)

local function native(name, ...)
  local f = rawget(_G, name)
  if type(f) ~= "function" then return nil end
  local ok, v = pcall(f, ...)
  if ok then return v end
  return nil
end
local function log(msg)
  if type(rawget(_G, "RVNG_Log")) == "function" then pcall(RVNG_Log, "cover: " .. msg) end
end
local function ascii(s) return (tostring(s or ""):gsub("[^\32-\126]", "?")) end
local function valid(o)
  if o == nil then return false end
  local ok, v = pcall(function() return o:IsValid() end)
  return ok and v == true
end
local function addrOf(o)
  local ok, a = pcall(function() return o:GetAddress() end)
  return ok and type(a) == "number" and a ~= 0 and a or nil
end

-- ---- found once per session (Cover.prepare, on the main menu: the only object searches the cover makes) -------------
local R = {}                                   -- gi, wbl, gs, ktl, cls, font, the UMG classes by name
local function search(path)
  Cover.scans = Cover.scans + 1
  local ok, o = pcall(StaticFindObject, path)
  return (ok and valid(o)) and o or nil
end
local function load(path)
  local o = search(path)
  if o then return o end
  local ks = search("/Script/Engine.Default__KismetSystemLibrary")
  if not ks then return nil, "KismetSystemLibrary not found" end
  local ok, r = pcall(function() return ks:LoadAsset_Blocking(ks:Conv_SoftObjPathToSoftObjRef(ks:MakeSoftObjectPath(path))) end)
  if ok and valid(r) then return r end
  return nil, ok and "LoadAsset_Blocking returned nothing" or tostring(r)
end
local function pinForever(o)
  return (pcall(function() local arr = R.gi.ReferencedObjects; arr[#arr + 1] = o end))
end
function Cover.prepare()
  if Cover.ready then return true end
  if (Cover.prepareTries or 0) >= 3 then return false end
  Cover.prepareTries = (Cover.prepareTries or 0) + 1
  local n0 = Cover.scans
  local ok, err = pcall(function()
    for _, c in ipairs({ "BP_LiveGameInstance_C", "LiveGameInstance", "GameInstance" }) do
      Cover.scans = Cover.scans + 1
      local okF, o = pcall(FindFirstOf, c)
      if okF and valid(o) then R.gi = o; break end
    end
    if not R.gi then error("no game instance") end
    R.wbl = search("/Script/UMG.Default__WidgetBlueprintLibrary") or error("WidgetBlueprintLibrary not found")
    R.gs = search("/Script/Engine.Default__GameplayStatics") or error("GameplayStatics not found")
    R.ktl = search("/Script/Engine.Default__KismetTextLibrary")
    for _, c in ipairs(WIDGETS) do R[c] = search("/Script/UMG." .. c) or error("class UMG." .. c .. " not found") end
    local why
    R.cls, why = load(BASE)
    if not R.cls then error("the base widget class not loaded (" .. tostring(why) .. ")") end
    if not pinForever(R.cls) then error("the base widget class could not be pinned") end
    R.font, why = load(FONT)
    if R.font and not pinForever(R.font) then R.font, why = nil, "not pinned" end
    if not R.font then log("the game's font not loaded (" .. tostring(why) .. "): the default one") end
  end)
  Cover.ready = ok
  log(ok and string.format("prepared (%d object searches, once a session)", Cover.scans - n0) or ("not prepared: " .. tostring(err)))
  return ok
end

local function toText(s)
  if R.ktl then
    local ok, t = pcall(function() return R.ktl:Conv_StringToText(s) end)
    if ok and t ~= nil then return t end
  end
  return FText(s)
end
-- the hangar's own player controller (nil while the game instance's world isn't the hangar yet)
local function hangarPC()
  local m = native("RVNG_LastMap") or ""
  if not (type(m) == "string" and m:find("PL_Hangar", 1, true)) then return nil end
  local ok, pc = pcall(function() return R.gs:GetPlayerController(R.gi, 0) end)
  if not (ok and valid(pc)) then return nil end
  local okN, n = pcall(function() return pc:GetFullName() end)   -- (a live controller of the world now: its outers are)
  if not (okN and type(n) == "string" and n:find("PL_Hangar", 1, true)) then return nil end
  return pc
end

-- the cover's own slot in ReferencedObjects (reused session after session; the base class sits there between covers)
local pinIdx
local function pin(w)
  local arr = R.gi.ReferencedObjects
  if pinIdx and pinIdx <= #arr and addrOf(arr[pinIdx]) == addrOf(R.cls) then arr[pinIdx] = w
  else arr[#arr + 1] = w; pinIdx = #arr end
end
local function unpin(w)
  pcall(function()
    local arr = R.gi.ReferencedObjects
    if pinIdx and pinIdx <= #arr and addrOf(arr[pinIdx]) == addrOf(w) then arr[pinIdx] = R.cls end
  end)
end

-- ---- the build -------------------------------------------------------------------------------------------------------
local function newWidget(tree, cls, name)
  local w = StaticConstructObject(R[cls], tree, FName(string.format("RVNG_Cover%d_%s", Cover.builds, name)))
  if not valid(w) then error("could not create a " .. cls) end
  return w
end
-- w on a canvas: anchors a0..a1, offsets {left, top, right, bottom}, alignment; auto = sized by its content
local function slotIn(canvas, w, a0, a1, off, align, auto)
  local s = canvas:AddChildToCanvas(w)
  s:SetAnchors({ Minimum = { X = a0[1], Y = a0[2] }, Maximum = { X = a1[1], Y = a1[2] } })
  s:SetAlignment({ X = align[1], Y = align[2] })
  s:SetAutoSize(auto and true or false)
  s:SetOffsets({ Left = off[1], Top = off[2], Right = off[3], Bottom = off[4] })
  return s
end
local function text(tree, canvas, name, s, y, size, spacing, grey)
  local t = newWidget(tree, "TextBlock", name)
  if R.font then pcall(function() t:SetFont({ FontObject = R.font, Size = size, LetterSpacing = spacing }) end) end
  pcall(function() local f = t.Font; f.Size = size; f.LetterSpacing = spacing; t:SetFont(f) end)
  t:SetColorAndOpacity({ SpecifiedColor = { R = grey, G = grey, B = grey, A = 1 }, ColorUseRule = 0 })
  t:SetJustification(1)                                   -- (ETextJustify: centre)
  t:SetText(toText(s))
  slotIn(canvas, t, { 0, 0 }, { 0, 0 }, { DESIGN_W / 2, y, 0, 0 }, { 0.5, 0.5 }, true)
  return t
end
local function quad(tree, canvas, name, rgb, a0, a1, off, align)
  local q = newWidget(tree, "Image", name)
  q:SetColorAndOpacity({ R = rgb[1], G = rgb[2], B = rgb[3], A = 1 })   -- (no brush texture: a plain quad)
  return q, slotIn(canvas, q, a0, a1, off, align, false)
end

local function fill(w)
  local tree = w.WidgetTree
  local root = tree.RootWidget
  for i = root:GetChildrenCount() - 1, 0, -1 do root:GetChildAt(i):SetVisibility(VIS.Collapsed) end   -- (its own message)
  quad(tree, root, "Fill", { 0, 0, 0 }, { 0, 0 }, { 1, 1 }, { 0, 0, 0, 0 }, { 0, 0 })                 -- the whole screen
  local scale = newWidget(tree, "ScaleBox", "Scale")
  scale:SetStretch(2)                                     -- (EStretch::ScaleToFit)
  slotIn(root, scale, { 0, 0 }, { 1, 1 }, { 0, 0, 0, 0 }, { 0, 0 }, false)
  local size = newWidget(tree, "SizeBox", "Size")
  size:SetWidthOverride(DESIGN_W); size:SetHeightOverride(DESIGN_H)
  scale:SetContent(size)
  local canvas = newWidget(tree, "CanvasPanel", "Canvas")
  size:SetContent(canvas)
  local cy = DESIGN_H / 2
  text(tree, canvas, "Title", "JOINING MATCH", cy - 120, 64, 400, 1)
  if Cover.opponent ~= "" then text(tree, canvas, "Opponent", "VS  " .. Cover.opponent, cy - 10, 40, 150, 0.62) end
  -- the bar: a dim track and a runner sweeping along it (the cover is alive, not a frozen screen)
  local x0 = DESIGN_W / 2 - TRACK_W / 2
  quad(tree, canvas, "Track", { 0.06, 0.06, 0.06 }, { 0, 0 }, { 0, 0 }, { x0, cy + 80, TRACK_W, 4 }, { 0, 0 })
  local _, runner = quad(tree, canvas, "Runner", { 0.8, 0.8, 0.8 }, { 0, 0 }, { 0, 0 }, { x0, cy + 80, RUNNER_W, 4 }, { 0, 0 })
  text(tree, canvas, "Hint", "Preparing the hangar lobby, please wait", cy + 170, 28, 60, 0.38)
  w:AddToViewport(ZORDER)
  w:SetVisibility(VIS.Visible)
  Cover.runner, Cover.x0 = runner, x0
end

local function build(pc)
  Cover.builds = Cover.builds + 1
  local w = R.wbl:Create(pc, R.cls, pc)
  if not valid(w) then error("WidgetBlueprintLibrary.Create returned nothing") end
  pin(w)                                                  -- (from here on the game can't free it under RVNG)
  local ok, err = pcall(fill, w)
  if not ok then                                          -- (taken down in this same frame: never an unkept black screen)
    pcall(function() w:RemoveFromParent() end)
    unpin(w)
    Cover.runner = nil
    error(err)
  end
  Cover.w, Cover.shownAt, Cover.shown = w, Cover.now(), Cover.shown + 1
  log(string.format("up (build %d, font %s)", Cover.builds, R.font and "UI_FontSet_ja" or "default"))
end
local function takeDown()
  local w = Cover.w
  Cover.w, Cover.runner = nil, nil
  if w then
    pcall(function() w:RemoveFromParent() end)
    unpin(w)
  end
end

-- ---- the life --------------------------------------------------------------------------------------------------------
function Cover.active() return Cover.want or Cover.state == "fading" end
function Cover.begin(opponent)
  if type(rawget(_G, "StaticConstructObject")) ~= "function" or type(rawget(_G, "StaticFindObject")) ~= "function" then
    log("no UE4SS object functions: the walk goes on uncovered")
    return false
  end
  if not Cover.prepare() then
    log("not prepared: the walk goes on uncovered")
    return false
  end
  takeDown()
  Cover.want, Cover.state, Cover.builds, Cover.frames, Cover.lifted = true, "wanted", 0, 0, nil
  Cover.opponent = ascii(opponent):sub(1, 32)
  Cover.walkT, Cover.stuckT, Cover.page, Cover.lastT, Cover.retryAt, Cover.watching, Cover.unblocked = 0, 0, nil, nil, 0, false, false
  native("RVNG_HgCover", 1)
  log("asked for (the opponent: " .. Cover.opponent .. ")")
  return true
end
-- lifted before STANDBY (the walk stuck, or no cover could be built): the presses are the pilot's again
local function lift(why)
  Cover.lifted = why
  Cover.want, Cover.state = false, "off"
  native("RVNG_HgCover", 0)
  takeDown()
  log("lifted: " .. why)
end
-- the hangar's first page is up (Hangar: the walk starts): from now on the walk's progress is watched (not during the
-- map's load, which can be long on a PC short of memory)
function Cover.walking() Cover.watching = true end
function Cover.finish()
  if not Cover.want then return end
  Cover.want, Cover.state, Cover.fadeAt = false, "fading", Cover.now() + HOLD_S
  log(string.format("STANDBY is up: down in %.1f s (%d frames covered)", HOLD_S + FADE_S, Cover.frames))
end
function Cover.drop(why)
  if not Cover.active() and not Cover.w then return end
  Cover.want, Cover.state = false, "off"
  native("RVNG_HgCover", 0)
  takeDown()
  log("down: " .. tostring(why))
end

function Cover.frame()
  local t = Cover.now()
  local dt = Cover.lastT and math.min(math.max(t - Cover.lastT, 0), 0.25) or 0
  Cover.lastT = t
  if Cover.state == "fading" then
    if t < Cover.fadeAt then return end
    if not Cover.unblocked then Cover.unblocked = true; native("RVNG_HgCover", 0) end
    local w = Cover.w
    local k = (t - Cover.fadeAt) / FADE_S
    if not w or k >= 1 then
      takeDown()
      Cover.state = "off"
      log("down: the lobby is the pilot's")
      return
    end
    pcall(function() w:SetRenderOpacity(1 - k) end)
    return
  end
  if not Cover.want then return end
  Cover.frames = Cover.frames + 1
  -- the walk watched (from the hangar's first page on): no progress for STUCK_S, or WALK_MAX_S in all, lifts the cover
  local a = Cover.watching and native("RVNG_PageNow") or 0
  if a ~= 0 then
    Cover.walkT = Cover.walkT + dt
    if a ~= Cover.page then Cover.page, Cover.stuckT = a, 0 else Cover.stuckT = Cover.stuckT + dt end
    if Cover.stuckT >= STUCK_S or Cover.walkT >= WALK_MAX_S then
      local name = native("RVNG_PageName", a) or "?"
      return lift(string.format("the walk made no progress for %.0f s (%.0f s in all) on %s", Cover.stuckT, Cover.walkT, ascii(name)))
    end
  end
  local w = Cover.w
  if not w then
    if Cover.builds >= MAX_BUILDS then return lift(Cover.builds .. " builds and no cover on screen") end
    if Cover.frames < Cover.retryAt or Cover.frames % LOOK_EVERY ~= 0 then return end
    local pc = hangarPC()
    if not pc then return end
    local ok, err = pcall(build, pc)
    if not ok then
      Cover.retryAt = Cover.frames + 30
      log("build " .. Cover.builds .. " failed: " .. tostring(err))
    end
    return
  end
  if Cover.frames % 30 == 0 then                          -- (still on screen: a world's end takes its viewport widgets down)
    local okV, inVp = pcall(function() return w:IsInViewport() end)
    if okV and inVp == false then
      log("taken off the screen (not by RVNG): built again")
      takeDown()
      Cover.retryAt = Cover.frames + 10
      return
    end
  end
  local r = Cover.runner
  if r then
    local p = ((t - Cover.shownAt) % SWEEP_S) / SWEEP_S
    p = p < 0.5 and p * 2 or (1 - p) * 2                  -- (there and back)
    local x = Cover.x0 + (TRACK_W - RUNNER_W) * (p * p * (3 - 2 * p))
    pcall(function() r:SetOffsets({ Left = x, Top = DESIGN_H / 2 + 80, Right = RUNNER_W, Bottom = 4 }) end)
  end
end

return Cover
