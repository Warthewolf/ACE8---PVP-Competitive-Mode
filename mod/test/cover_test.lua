-- Runs mod/ProjectRVNG/Scripts/rvng_cover.lua (0.5.7: "JOINING MATCH" over the hangar walk) against a fake engine.
-- Usage: lua5.4 cover_test.lua   (exits non-zero on the first failed check)
--
-- The crash class of 0.5.1-0.5.7 was UE4SS touching objects the game frees: a widget RVNG kept (0.5.1, 0.5.3), and
-- UE4SS's own object searches (StaticFindObject / FindFirstOf / FindAllOf walk every object) while a page load frees
-- objects: the cover's first in-game run looked itself up every frame and crashed in that walk. Here:
--   - any object search while the cover is wanted is a failure (the hangar's page loads are going on then);
--   - a garbage collector runs every frame and frees every widget that is neither on screen nor pinned
--     (GameInstance.ReferencedObjects); a freed widget fails the test on any use.
local here = arg[0]:match("^(.*)[/\\]") or "."
package.path = here .. "/../ProjectRVNG/Scripts/?.lua;" .. package.path
local _print = print
print = function() end
local function check(c, msg) if not c then print = _print; error("FAIL: " .. msg, 2) end end

local logs = {}
RVNG_Log = function(s) logs[#logs + 1] = s end
local coverCalls = {}
RVNG_HgCover = function(v) coverCalls[#coverCalls + 1] = v; return v end
local page, pageName, lastMap = 0, "", "/Game/Maps/Menu/PL_MainMenu"
RVNG_PageNow = function() return page end
RVNG_PageName = function() return pageName end
RVNG_LastMap = function() return lastMap end
FName = function(s) return s end
FText = function(s) return { s = s } end
local function logHas(s) for _, l in ipairs(logs) do if l:find(s, 1, true) then return true end end return false end

-- ---- the fake engine --------------------------------------------------------------------------------------------------
local nextAddr, registry, misuse = 0x10000, {}, {}
local loading = false                                        -- (the hangar's page loads: objects being freed)
local searches, searchesLoading = 0, 0
local function obj(fields)
  nextAddr = nextAddr + 0x100
  local o = fields or {}
  o.addr, o.freed = nextAddr, false
  local function use(what) if o.freed then misuse[#misuse + 1] = what; error("use after free: " .. what) end end
  o.use = use
  function o:IsValid() use("IsValid"); return true end
  function o:GetAddress() return o.addr end                 -- (UE4SS's wrapper keeps the address: no read)
  return o
end
local function invalid() return { IsValid = function() return false end, GetAddress = function() return 0 end } end
local function searched()
  searches = searches + 1
  if loading then searchesLoading = searchesLoading + 1 end
end
StaticFindObject = function(path)
  searched()
  local o = registry[path]
  if o and not o.freed then return o end
  return invalid()
end
local function class(path) registry[path] = obj({ path = path }); return registry[path] end
for _, c in ipairs({ "Image", "TextBlock", "CanvasPanel", "ScaleBox", "SizeBox" }) do class("/Script/UMG." .. c) end
local BASE = "/Game/Blueprints/UI/WBP/HUD4K/Campaign/WBP_HUD_NonGlowMessage_000.WBP_HUD_NonGlowMessage_000_C"
class(BASE); class("/Game/UI/Font/UI_FontSet_ja.UI_FontSet_ja")
registry["/Script/Engine.Default__KismetTextLibrary"] = obj({ Conv_StringToText = function(_, s) return { s = s } end })

local gi = obj({ ReferencedObjects = {} })
FindFirstOf = function(cls) searched(); if cls == "BP_LiveGameInstance_C" then return gi end return invalid() end
local function pinned(w) for _, o in ipairs(gi.ReferencedObjects) do if o == w then return true end end return false end

local made = {}                                              -- (every widget made: their texts, offsets)
local function widget(kind, owner)
  local w = obj({ kind = kind, children = {}, owner = owner })
  local function u(what) w.use(what); if owner and owner.freed then misuse[#misuse + 1] = what .. " (owner freed)"; error("owner freed") end end
  function w:SetColorAndOpacity() u("SetColorAndOpacity") end
  function w:SetFont() u("SetFont") end
  w.Font = {}
  function w:SetJustification() u("SetJustification") end
  function w:SetText(t) u("SetText"); w.text = t.s end
  function w:SetVisibility(v) u("SetVisibility"); w.vis = v end
  function w:SetStretch() u("SetStretch") end
  function w:SetWidthOverride() u("SetWidthOverride") end
  function w:SetHeightOverride() u("SetHeightOverride") end
  function w:SetContent(c) u("SetContent"); w.children[1] = c end
  function w:GetChildrenCount() u("GetChildrenCount"); return #w.children end
  function w:GetChildAt(i) u("GetChildAt"); return w.children[i + 1] end
  function w:AddChildToCanvas(c)
    u("AddChildToCanvas"); w.children[#w.children + 1] = c
    local s = { child = c }
    function s:SetAnchors() u("slot") end
    function s:SetAlignment() u("slot") end
    function s:SetAutoSize() u("slot") end
    function s:SetOffsets(o) u("slot SetOffsets"); s.left = o.Left; c.left = o.Left end
    return s
  end
  made[#made + 1] = w
  return w
end
local users = {}
local failFill = false
local function userWidget()
  local w = obj({ kind = "user", inViewport = false, opacity = 1 })
  local root = widget("CanvasPanel", w)
  root.children[1] = widget("TextBlock", w)                   -- (the stock blueprint's own message)
  w.WidgetTree = { RootWidget = root }
  function w:AddToViewport(z) w.use("AddToViewport"); w.inViewport, w.z = true, z end
  function w:RemoveFromParent() w.use("RemoveFromParent"); w.inViewport = false end
  function w:IsInViewport() w.use("IsInViewport"); return w.inViewport end
  function w:SetRenderOpacity(v) w.use("SetRenderOpacity"); w.opacity = v end
  function w:SetVisibility(v) w.use("SetVisibility"); if failFill then error("a fill step failed") end; w.vis = v end
  users[#users + 1] = w
  return w
end
StaticConstructObject = function(cls, outer, name)
  local w = widget(cls.path:match("UMG%.(.+)$"), users[#users])
  w.name = name
  return w
end
registry["/Script/UMG.Default__WidgetBlueprintLibrary"] = obj({ Create = function() return userWidget() end })
-- the world: the game instance's player controller is the main menu's until the hangar is up
local world = "Menu/PL_MainMenu"
registry["/Script/Engine.Default__GameplayStatics"] = obj({ GetPlayerController = function()
  local pc = obj({})
  function pc:GetFullName() return "BP_LivePlayerController_C /Game/Maps/" .. world .. ":PersistentLevel.BP_LivePlayerController_C_1" end
  return pc
end })
-- the game's garbage collector: every widget neither on screen nor pinned is freed
local function gc() for _, w in ipairs(users) do if not w.freed and not w.inViewport and not pinned(w) then w.freed = true end end end

local Cover = require("rvng_cover")
local T = 0
Cover.now = function() return T end
local function frames(n, dt) for _ = 1, n do T = T + (dt or 1 / 60); Cover.frame(); gc() end end
local function shown() return Cover.w ~= nil and users[#users].inViewport end
local function textsOf(w)
  local t = {}
  for _, m in ipairs(made) do if m.text and m.owner == w then t[#t + 1] = m.text end end
  return table.concat(t, " | ")
end

-- 1. asked for on the main menu: prepared there (the only searches), the presses held off at once, nothing built there
check(Cover.begin("Talos_1") and coverCalls[#coverCalls] == 1, "the player's menu presses held off from the travel on (RVNG_HgCover(1))")
local prepSearches = searches
check(Cover.ready and prepSearches > 0 and pinned(registry[BASE]) and pinned(registry["/Game/UI/Font/UI_FontSet_ja.UI_FontSet_ja"]),
  "prepared on the main menu: the base class and the font found and pinned (" .. prepSearches .. " searches)")
loading = true                                               -- (from here on the game frees objects as it loads)
lastMap = "/Game/Maps/Hangar/PL_Hangar003"                   -- (the travel requested; the main menu's world still up)
frames(60)
check(#users == 0 and not Cover.w, "no cover built while the game instance's world is still the main menu's")
-- 2. the hangar's world: built within a few frames, pinned, in the viewport over the menus, the texts there
world = "Hangar/PL_Hangar003"
frames(20)
check(#users == 1 and shown() and users[1].z == 30000 and pinned(users[1]), "the cover built in the hangar's world, pinned, in the viewport at ZOrder 30000")
check(users[1].WidgetTree.RootWidget.children[1].vis == 1, "the stock blueprint's own message collapsed")
local all = textsOf(users[1])
check(all:find("JOINING MATCH", 1, true) and all:find("VS  Talos_1", 1, true) and all:find("please wait", 1, true),
  "the texts: JOINING MATCH, the opponent, the hint (" .. all .. ")")
check(#coverCalls == 1, "the presses stay held off while the cover is up")
-- 3. the runner moves
local r = Cover.runner.child
frames(1); local x1 = r.left
frames(20); local x2 = r.left
check(x1 and x2 and x1 ~= x2, "the bar's runner moves along the track")
-- 4. taken off the screen by the game (a world's end): pinned, so still safe to look at; given back and built again
users[1].inViewport = false
frames(60)
check(#users == 2 and shown() and logHas("taken off the screen") and not pinned(users[1]) and pinned(users[2]),
  "a cover the game took off the screen is unpinned and built again")
frames(5)
check(users[1].freed, "(the old one collected once unpinned)")
-- 5. the walk: a game stall (one frame 30 s late) isn't a stuck walk; one page for 25 s of running time is
Cover.walking()
page, pageName = 0x7000, "WBP_Menu_Hangar_WeaponSettings1_000_C"
frames(60)
T = T + 30; Cover.frame(); gc()
check(Cover.want and shown(), "a 30 s game stall doesn't lift the cover (running time counts 0.25 s a frame at most)")
page = 0x7100; frames(60)
page = 0x7200; pageName = "WBP_Menu_Hangar_Unknown_C"
frames(25 * 60 + 30)
check(not Cover.want and not users[2].inViewport and not pinned(users[2]) and coverCalls[#coverCalls] == 0 and
  logHas("no progress for 25 s") and logHas("WBP_Menu_Hangar_Unknown_C"), "a walk stuck on one page for 25 s lifts the cover, the presses the pilot's again")
check(not Cover.active(), "lifted: nothing more to do")
-- 6. STANDBY: held, then the presses back, faded, taken down
page, pageName = 0, ""
loading = false
Cover.begin("Talos_1"); loading = true; frames(20)
check(shown() and #users == 3, "a new session's cover")
local n0 = #coverCalls
Cover.finish(); Cover.finish()
frames(12)
check(shown() and #coverCalls == n0, "STANDBY up: the cover held 0.4 s, the presses still held off")
frames(14)
check(coverCalls[#coverCalls] == 0 and #coverCalls == n0 + 1, "then the presses are the pilot's (once)")
frames(10)
check(users[3].opacity < 1 and users[3].opacity > 0, "and the cover fades")
frames(30)
check(not users[3].inViewport and not pinned(users[3]) and not Cover.active() and #coverCalls == n0 + 1, "faded out, taken down, unpinned")
-- 7. leaving or the launch: down at once
loading = false
Cover.begin("Talos_1"); loading = true; frames(20)
check(shown() and pinned(users[4]), "another cover (the same pin slot again)")
check(#gi.ReferencedObjects == 3, "one slot for the cover, reused (base class, font, the cover's slot: " .. #gi.ReferencedObjects .. ")")
Cover.drop("leaving the hangar")
check(not users[4].inViewport and not pinned(users[4]) and coverCalls[#coverCalls] == 0 and not Cover.active(), "leaving takes it down at once")
-- 8. a build that fails half way: taken down in the same frame, never left on screen; after 3 builds lifted
failFill = true
loading = false
Cover.begin("Talos_1"); loading = true; frames(200)
local up = 0
for i = 5, #users do if users[i].inViewport or pinned(users[i]) then up = up + 1 end end
check(#users == 7 and up == 0 and not Cover.w and logHas("a fill step failed"), "a failed build is never left on screen or pinned (3 builds)")
check(not Cover.want and coverCalls[#coverCalls] == 0 and logHas("3 builds and no cover"), "and then lifted, the presses the pilot's")
failFill = false
-- 9. no UE4SS object functions: the walk goes on uncovered, nothing held off
local sco = StaticConstructObject
StaticConstructObject = nil
local n1 = #coverCalls
check(not Cover.begin("Talos_1") and #coverCalls == n1 and not Cover.active(), "without UE4SS's object functions nothing is held off")
StaticConstructObject = sco
check(searchesLoading == 0, "no object search while the hangar loads (" .. searchesLoading .. "; " .. searches .. " in all, all in the one preparation)")
check(searches == prepSearches, "prepared once a session: no search after the first")
check(#misuse == 0, "no freed widget was ever touched (" .. table.concat(misuse, ", ") .. ")")
print = _print
print("cover_test: all checks passed")
