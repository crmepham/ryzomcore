-- Classic+ Spires window (spires.xml): the 39 faction spires. Opened by a Spire Noticeboard or a spire in the world (the window is "ui:interface:spires").
-- The state comes from the C++ side (spires_window.cpp): getSpires() returns the last list the server sent, nil until one has come:
--   { active, goalCapital, goalLinked, bonusPercent, takeoverLead, takeoverStop, linkPercent, linkMaxPercent, batchSize, minQuality,
--     side (0 none, 1 Kami, 2 Karavan), batchesLeft, secondsLeft, components = { 5 of RM_FABER_TYPE + 1 }, nextComponents = { 5 },
--     spires = { {name, title, land, map, phase, capital, bonus, x, y, stage, owner, kami, karavan, goal, takeoverLeft, calmLeft,
--                 linkKami, linkKaravan, links = { indices }}, ... 39 } }
-- stage: 0 later, 1 closed, 2 open for building, 3 online. spiresRequest() makes the server send the changes for 75 seconds
-- (repeated every 30 while the window is open), spiresClose() ends that; getSpire(index) reads one spire;
-- spireSetCompass(index) points the compass at a spire (index from 1). C++ calls game:spiresRefresh() when a list arrives while the
-- window is open. The map is the group "spire_map" (properties map, selected, method back(); it calls game:spiresSelected() when the
-- user clicks a spire and game:spiresMapChanged() when the user changes the map).
--
-- Cost. Nothing runs while the window is closed: the per-frame script (spiresOnDraw) is set when it opens and cleared when it closes.
-- Open, it turns the 3D spire, asks for a new list every 30 seconds and once a second updates the countdowns. Every view is looked up
-- once; every text, colour, size and flag of the spire window and the components is written only when its value changed (setters with a
-- cache); the 39 rows of the list are made once and a row is rewritten only when what it shows changed. The selection, the scroll
-- position of the list and the rotation of the 3D spire are kept when a new list arrives (the shapes are never renamed: the one that
-- is not shown waits out of sight). Layout: see the grid at the top of spires.xml.
-- What belongs to one spire is in a second window, spire_info: a click on a spire opens it beside this one, and it closes with it.

local ROOT = "ui:interface:spires"
local HEADER = ROOT .. ":header_opened"
local CONTENT = ROOT .. ":content"
local INFO = "ui:interface:spire_info"
local SIDE = INFO .. ":content:side"
local FOOT = CONTENT .. ":page0:foot"

local NB = 39
local STAGE_ONLINE, STAGE_OPEN, STAGE_CLOSED = 3, 2, 1
local REQUEST_MS = 30000
local RETRY_MS = 10000            -- as long as no list has come: a request that came before the character was ready gets no answer. Right after a login
                                 -- the answer waits behind the data of the character (up to half a minute): asking more often only sends copies
local TICK_MS = 1000
local SPIN_PER_SECOND = 24          -- degrees a second
local FAR = 5000                    -- where the model that is not shown waits (out of sight)
local MAX_BONUSES = 22             -- the rows of the tab Bonuses: more than the different names of bonuses
local GAUGE_W = 264                 -- the balance bar of the spire window
local ROW_BAR_W = 60
local ROW_BAR_X = 364
local WIN_W, WIN_H = 660, 500       -- 8 + title bar 24 + tabs 24 + content 436 + 8
local INFO_W = 308
local GAP = 8
local WHITE, GREY, ORANGE = "255 255 255 255", "190 190 190 255", "255 162 87 255"
local KAMI_TEXT, KARAVAN_TEXT = "245 190 60 255", "94 230 232 255"
local LANDS = { "fyros", "matis", "tryker", "zorai" }       -- the lands of the four components of the day
local MAP_IS_LAND = { fyros = true, matis = true, tryker = true, zorai = true }
-- the effect the game has for each bonus of a spire (spire_fx_ka_NN.ps for the Kami, spire_fx_ca_NN.ps for the Karavan)
local FX = {
	TotemStatsHP = 1, TotemStatsSap = 2, TotemStatsSta = 3, TotemStatsFoc = 4, TotemRegenHP = 5, TotemRegenSap = 6, TotemRegenSta = 7,
	TotemRegenFoc = 8, TotemHarvestAgg = 9, TotemHarvestQty = 10, TotemHarvestZRs = 11, TotemCraftSuc = 12, TotemMiscMov = 13,
	TotemCombatRes = 14, TotemCombatPar = 15, TotemCombatCri = 16, TotemCombatMagOff = 17, TotemCombatMagDef = 18, TotemCombatMROff = 19,
	TotemCombatMRSpd = 20, TotemCombatDS = 21, TotemCombatPoZ = 21, TotemCombatArm = 22,
}
-- the light on the 3D spire: standing (Kami, Karavan), being built, only the base
local LIT_STANDS, LIT_BUILD, LIT_BASE = { { 255, 225, 160 }, { 175, 235, 240 } }, { 38, 38, 42 }, { 60, 60, 60 }
local DOT = {
	K = "245 190 60 255", R = "94 230 232 255", build = "170 180 185 255", open = "255 255 255 255",
	shut = "188 160 255 255", later = "188 160 255 110",
}
local STATE_KEY = {
	K = "uiSpiresStateKami", R = "uiSpiresStateKaravan", build = "uiSpiresStateBuild", open = "uiSpiresStateOpen",
	shut = "uiSpiresStateClosed", later = "uiSpiresStateLater",
}
local RANK = { K = 0, R = 0, build = 1, open = 2, shut = 3, later = 4 }

-- what the window shows, remembered while the client runs
local sp = {
	tab = 0,            -- 0 map, 1 list, 2 bonuses
	sel = 0,            -- the selected spire (index in the list, 0 none)
	data = nil,         -- the last getSpires()
	order = {},         -- the spire of each row of the list
	rows = 0,           -- rows made
	lastDraw = 0,
	lastTick = 0,
	lastRequest = 0,
	spin = 0,
	dayEnd = 0,         -- when the components change (local time)
	layout = 0,         -- frames in which the sections of the spire window are still placed
	placed = false,     -- the spire window was put beside this one
	counting = false,   -- the selected spire shows a countdown
	wanted = nil,       -- a spire clicked in the world, to show when the list is there
	b = nil,            -- the views, looked up once
	c = {},             -- what each view shows now
	sig = {},           -- what each row shows now
}

-- a number without decimals (in this Lua a whole number of the C++ side prints as "90.0")
local function str(v)
	if type(v) == "number" then return string.format("%d", math.floor(v + 0.5)) end
	return tostring(v)
end

local function fmt(key, a, b)
	local s = i18n.get(key)
	if a ~= nil then s = findReplaceAll(s, "%1", str(a)) end
	if b ~= nil then s = findReplaceAll(s, "%2", str(b)) end
	return s
end

-- ---------------------------------------------------------------------------------------------------------------------------------
-- setters that write only a changed value (name: the key of the view in the cache)

local function setProp(view, name, prop, value)
	if view == nil then return end
	local key = name .. "." .. prop
	if sp.c[key] ~= value then
		sp.c[key] = value
		view[prop] = value
	end
end

local function setText(view, name, text) setProp(view, name, "hardtext", text or "") end
local function setColor(view, name, color) setProp(view, name, "color", color) end
local function setActive(view, name, on) setProp(view, name, "active", on and true or false) end

-- ---------------------------------------------------------------------------------------------------------------------------------
-- texts

-- "2 d 5 h", "5 h 12 min", "12 min 5 s", "40 s"
local function timeText(seconds)
	local s = math.max(0, math.floor(seconds or 0))
	local d = math.floor(s / 86400)
	local h = math.floor((s % 86400) / 3600)
	local m = math.floor((s % 3600) / 60)
	if d > 0 then return fmt("uiSpiresTimeDH", d, h) end
	if h > 0 then return fmt("uiSpiresTimeHM", h, m) end
	if m > 0 then return fmt("uiSpiresTimeMS", m, s % 60) end
	return fmt("uiSpiresTimeS", s)
end

-- the side of a spire as the window sees it: "K" or "R" when it stands and has a holder, else build (batches given), open (none
-- given yet), shut (a linked spire must stand first), later (its phase has not come)
local function classOf(s)
	if s.stage == STAGE_ONLINE and (s.owner == 1 or s.owner == 2) then
		return s.owner == 1 and "K" or "R"
	end
	if s.stage == STAGE_ONLINE or s.stage == STAGE_OPEN then
		if s.kami + s.karavan > 0 then return "build" end
		return "open"
	end
	if s.stage == STAGE_CLOSED then return "shut" end
	return "later"
end

local function sideName(owner)
	return i18n.get(owner == 1 and "uiSpiresKami" or "uiSpiresKaravan")
end

local function landTitle(s)
	return i18n.get("uiSpiresLand_" .. s.land)
end

local function mapTitle(key)
	if key == nil or key == "world" or key == "" then return i18n.get("uiSpiresMapWorld") end
	if MAP_IS_LAND[key] then return i18n.get("uiSpiresLand_" .. key) end
	return i18n.get("uiSpiresMap_" .. key)
end

local function stateText(cls)
	return i18n.get(STATE_KEY[cls])
end

-- the width of a text of font size 10 in pixels, about (for the box behind the name of the map)
local function textWidth(text)
	local px = 0
	for ch in string.gmatch(text, "[%z\1-\127\194-\244][\128-\191]*") do
		px = px + (#ch == 1 and 6.0 or 7.3)
	end
	return math.ceil(px)
end

-- ---------------------------------------------------------------------------------------------------------------------------------
-- the views, looked up once

local function bind()
	if sp.b ~= nil then return sp.b end
	local function g(path) return getUI(path) end
	local b = {}
	b.win = g(ROOT)
	b.head = g(HEADER)
	b.tabs = g(HEADER .. ":tabs")
	b.sepl = g(HEADER .. ":sepl")
	b.sepr = g(HEADER .. ":sepr")
	b.map = g(CONTENT .. ":page0:map")
	b.nav = g(CONTENT .. ":page0:nav")
	b.navBack = g(CONTENT .. ":page0:nav:back")
	b.navWhere = g(CONTENT .. ":page0:nav:where")
	b.list = g(CONTENT .. ":page1:entries")
	b.msg = g(CONTENT .. ":msg")
	b.msgT = g(CONTENT .. ":msg:t")
	b.none = g(CONTENT .. ":page2:none")
	b.bonuses = {}
	for k = 1, MAX_BONUSES do
		local p = CONTENT .. ":page2:n" .. k
		b.bonuses[k] = { g = g(p), name = g(p .. ":c_name:t"), value = g(p .. ":c_value:t"), from = g(p .. ":c_from:t") }
	end
	b.info = g(INFO)
	b.infoContent = g(INFO .. ":content")
	b.side = g(SIDE)
	b.bBg = g(SIDE .. ":b_bg")
	b.bG = g(SIDE .. ":b")
	b.cBg = g(SIDE .. ":c_bg")
	b.cG = g(SIDE .. ":c")
	b.dG = g(SIDE .. ":d")
	b.land = g(SIDE .. ":hdr:land")
	b.kami = g(SIDE .. ":scene:kami")
	b.karavan = g(SIDE .. ":scene:karavan")
	b.socle = g(SIDE .. ":scene:socle")
	b.light = g(SIDE .. ":scene:lgt")
	b.fx = g(SIDE .. ":scene:fx")
	b.stMark = g(SIDE .. ":b:st_mark")
	b.stT = g(SIDE .. ":b:st_g:t")
	b.gauge = g(SIDE .. ":b:gauge")
	b.gk = g(SIDE .. ":b:gauge:k")
	b.gr = g(SIDE .. ":b:gauge:r")
	b.mark = g(SIDE .. ":b:mark")
	b.ckG = g(SIDE .. ":b:ck_g")
	b.ck = g(SIDE .. ":b:ck_g:t")
	b.crG = g(SIDE .. ":b:cr_g")
	b.cr = g(SIDE .. ":b:cr_g:t")
	b.ta = g(SIDE .. ":c:ta")
	b.ta2 = g(SIDE .. ":c:ta2")
	b.tb = g(SIDE .. ":d:tb_g:t")
	b.tl1 = g(SIDE .. ":d:tl1")
	b.tl2 = g(SIDE .. ":d:tl2")
	b.btn = g(SIDE .. ":btn")
	b.mats = {}
	for i = 1, 4 do
		local p = FOOT .. ":m" .. i
		b.mats[i] = { icon = g(p .. ":icon"), land = g(p .. ":tx:land"), name = g(p .. ":tx:name"), next = g(p .. ":tx:next") }
	end
	b.info1 = g(FOOT .. ":g1:t")
	b.info2 = g(FOOT .. ":g2:t")
	b.info3 = g(FOOT .. ":g3:t")
	b.rowv = {}
	sp.b = b
	return b
end

-- ---------------------------------------------------------------------------------------------------------------------------------
-- the header

-- the line under the tabs stops at the active one (as the Dye Master)
local function tabLineUpdate()
	local b = sp.b
	local tab = getUI(HEADER .. ":tabs:tab" .. sp.tab)
	if tab == nil or b.head == nil or tab.w_real <= 0 then return end
	local from = tab.x_real - b.head.x_real
	local to = from + tab.w_real
	setActive(b.sepl, "sepl", from > 6)
	setProp(b.sepl, "sepl", "w", math.max(1, from - 6))
	setProp(b.sepr, "sepr", "x", to)
	setProp(b.sepr, "sepr", "w", math.max(1, 638 - to))
end

-- ---------------------------------------------------------------------------------------------------------------------------------
-- the list: 39 rows made once, a row rewritten only when it shows something else

local function rowsEnsure()
	if sp.rows >= NB then return true end
	local list = sp.b.list
	if list == nil then return false end
	for j = sp.rows + 1, NB do
		local g = createGroupInstance("spires_row", CONTENT .. ":page1:entries", { id = "r" .. j, k = tostring(j), w = "578", bg = "0 0 0 70" })
		if g == nil then return false end
		list:addChild(g)
		sp.rows = j
		sp.b.rowv[j] = {
			bg = g.bg, dot = g.dot, name = g.c_name.t, land = g.c_land.t, state = g.c_state.t,
			barBg = g.bar_bg, barK = g.bar_k, barR = g.bar_r, bonus = g.c_bonus.t,
		}
	end
	return true
end

local function rowsUpdate(d)
	if not rowsEnsure() then return end
	local idx = {}
	for i = 1, NB do idx[i] = i end
	table.sort(idx, function(a, b)
		local sa, sb = d.spires[a], d.spires[b]
		local ra, rb = RANK[classOf(sa)], RANK[classOf(sb)]
		if ra ~= rb then return ra < rb end
		local ta, tb = string.lower(sa.title), string.lower(sb.title)
		if ta ~= tb then return ta < tb end
		return a < b
	end)
	sp.order = idx
	for j = 1, NB do
		local i = idx[j]
		local s = d.spires[i]
		local cls = classOf(s)
		local selected = i == sp.sel
		local contested = s.takeoverLeft > 0
		local sig = table.concat({ i, cls, selected and 1 or 0, j % 2, s.kami, s.karavan, contested and 1 or 0, s.goal }, ",")
		if sp.sig[j] ~= sig then
			sp.sig[j] = sig
			local r = sp.b.rowv[j]
			local bg = "0 0 0 70"
			if selected then bg = "89 89 89 160" elseif j % 2 == 0 then bg = "255 255 255 14" end
			r.bg.color = bg
			r.dot.color = DOT[cls]
			r.name.hardtext = s.title
			r.name.color = cls == "later" and GREY or WHITE
			r.land.hardtext = landTitle(s)
			r.bonus.hardtext = i18n.get("uiSpiresBonus_" .. s.bonus)
			local st, col = stateText(cls), (cls == "later" or cls == "shut") and GREY or WHITE
			if cls == "K" or cls == "R" then
				st = sideName(cls == "K" and 1 or 2)
				if contested then
					st = fmt("uiSpiresListContested", st)
					col = ORANGE
				end
			end
			r.state.hardtext = st
			r.state.color = col
			-- the batches of both sides: against the total of a spire that stands, against the goal while it is built
			local show = cls == "K" or cls == "R" or cls == "build" or cls == "open"
			r.barBg.active = show
			local kw, rw = 0, 0
			if show then
				local total = (cls == "K" or cls == "R") and (s.kami + s.karavan) or s.goal
				if total < 1 then total = 1 end
				kw = math.max(0, math.min(ROW_BAR_W, math.floor(ROW_BAR_W * s.kami / total)))
				rw = math.max(0, math.min(ROW_BAR_W - kw, math.floor(ROW_BAR_W * s.karavan / total)))
			end
			r.barK.active = kw > 0
			if kw > 0 then r.barK.w = kw end
			r.barR.active = rw > 0
			if rw > 0 then
				r.barR.x = ROW_BAR_X + kw
				r.barR.w = rw
			end
		end
	end
end

-- ---------------------------------------------------------------------------------------------------------------------------------
-- the bonuses the player has: those of the standing spires of their side, the same bonus of several spires added up (as the server
-- gives them, spire_bonus.h)

local function bonusesUpdate(d)
	local b = sp.b
	local rows, byText = {}, {}
	local member = d ~= nil and (d.side == 1 or d.side == 2)
	if member and d.active and d.bonusPercent > 0 then
		for i = 1, NB do
			local s = d.spires[i]
			if s.stage == STAGE_ONLINE and s.owner == d.side then
				local text = i18n.get("uiSpiresBonus_" .. s.bonus)
				local r = byText[text]
				if r == nil then
					r = { text = text, from = {} }
					byText[text] = r
					table.insert(rows, r)
				end
				table.insert(r.from, s.title)
			end
		end
		table.sort(rows, function(x, y) return x.text < y.text end)
	end
	for k = 1, MAX_BONUSES do
		local v, r = b.bonuses[k], rows[k]
		setActive(v.g, "bonus" .. k, r ~= nil)
		if r ~= nil then
			setText(v.name, "bonusName" .. k, r.text)
			setText(v.value, "bonusValue" .. k, "+" .. str(d.bonusPercent * #r.from) .. "%")
			setColor(v.value, "bonusValue" .. k, d.side == 1 and KAMI_TEXT or KARAVAN_TEXT)
			setText(v.from, "bonusFrom" .. k, table.concat(r.from, ", "))
		end
	end
	local none = ""
	if d ~= nil and d.active and #rows == 0 then none = i18n.get(member and "uiSpiresBonusNone" or "uiSpiresNoSide") end
	setText(b.none, "none", none)
end

-- ---------------------------------------------------------------------------------------------------------------------------------
-- the window of the selected spire (spire_info, see spires.xml)

-- the model to show: 0 only the base, 1 Kami, 2 Karavan. A spire that stands is lit and has the effect of its bonus (the bonus is
-- only given then), one that is being built is dark and still. ready: it can be built or is being built, the white swirl turns above the base. The shapes are only moved, never renamed.
local function showSpire(which, bonus, ready)
	local b = sp.b
	-- the effect of a bonus has its own spire and base in it (as in the world): the models only show without it
	local fx = which ~= 0 and bonus and FX[bonus]
	setProp(b.socle, "socleShape", "posx", fx and FAR or 0)
	setProp(b.kami, "kamiShape", "posx", which == 1 and not fx and 0 or FAR)
	setProp(b.karavan, "karavanShape", "posx", which == 2 and not fx and 0 or FAR)
	local c = which == 0 and LIT_BASE or bonus and LIT_STANDS[which] or LIT_BUILD
	setProp(b.light, "lightR", "colr", c[1])
	setProp(b.light, "lightG", "colg", c[2])
	setProp(b.light, "lightB", "colb", c[3])
	if fx then
		setProp(b.fx, "fx", "name", string.format("spire_fx_%s_%02d.ps", which == 1 and "ka" or "ca", fx))
	elseif ready then
		setProp(b.fx, "fx", "name", "spire_fx_ready.ps")
	end
	setProp(b.fx, "fx", "started", (fx or ready) and true or false)
end

-- a text in capitals, like the titles of all windows (utf-8: Latin letters with accents and Cyrillic too)
local function upper(text)
	text = string.gsub(text, "%l", string.upper)
	text = string.gsub(text, "\195([\160-\182\184-\190])", function(c) return "\195" .. string.char(string.byte(c) - 32) end)
	text = string.gsub(text, "\197\147", "\197\146")
	text = string.gsub(text, "\208([\176-\191])", function(c) return "\208" .. string.char(string.byte(c) - 32) end)
	text = string.gsub(text, "\209([\128-\143])", function(c) return "\208" .. string.char(string.byte(c) + 32) end)
	return (string.gsub(text, "\209\145", "\208\129"))
end

-- places the sections under each other, as high as what they show, and sets the height of the window. The height of a text is known only
-- after it was drawn once, so this runs for some frames after a change (sp.layout)
local function infoLayout()
	local b = sp.b
	local function shown(name) return (sp.c[name .. ".hardtext"] or "") ~= "" end
	local y = 178
	local function placeGroup(g, name, h)
		setProp(g, name, "y", -y)
		setProp(g, name, "h", h)
	end
	local function placeBox(bg, name, h)
		setProp(bg, name .. "Bg", "y", -y)
		setProp(bg, name .. "Bg", "h", h)
	end
	local h = sp.c["gauge.active"] and 70 or 36
	placeBox(b.bBg, "secB", h)
	placeGroup(b.bG, "secB", h)
	y = y + h + GAP
	-- C and D share one box; each has a margin of 8 at its top and its bottom, only one of them between the two
	local hc = 16 + b.ta.h_real
	if shown("ta2") then hc = hc + 6 + b.ta2.h_real end
	h = 30
	if shown("tl1") then
		setProp(b.tl1, "tl1", "y", 2 - h)
		h = h + 6 + b.tl1.h_real
	end
	if shown("tl2") then h = h + 4 + b.tl2.h_real end
	placeBox(b.cBg, "secC", hc - 8 + h)
	placeGroup(b.cG, "secC", hc)
	y = y + hc - 8
	placeGroup(b.dG, "secD", h)
	y = y + h + GAP
	if sp.c["btn.active"] then
		setProp(b.btn, "btn", "y", -y)
		y = y + 16 + GAP
	end
	-- y is now the bottom of the last section and a gap: the margin under it
	setProp(b.side, "side", "h", y - GAP)
	setProp(b.infoContent, "infoContent", "h", y + GAP)
	setProp(b.info, "info", "h", y + GAP + 40)   -- 8 + title bar 24 + content + 8
end

-- opens the window of the selected spire; the first time beside the Spires window, on the side that has room, later where the user left it
local function infoOpen()
	local b = sp.b
	if b.info == nil or b.info.active then return end
	if not sp.placed then
		sp.placed = true
		local sw = getWindowSize()
		local x = b.win.x + WIN_W + GAP
		if x + INFO_W > sw then x = b.win.x - INFO_W - GAP end
		if x < 0 then x = sw - INFO_W end
		b.info.x = x
		b.info.y = b.win.y
	end
	b.info.w = INFO_W
	b.info.active = true
	setTopWindow(b.info)
end

local function sideUpdate(d)
	local b = sp.b
	local s = d.spires[sp.sel]
	if s == nil then return end
	sp.layout = 3
	local cls = classOf(s)
	local owner = cls == "K" and 1 or cls == "R" and 2 or 0
	local stands = owner ~= 0

	-- A: the name, the land, the 3D view: the model of the holder, or of the side that leads while it is built, on its base
	setProp(b.info, "info", "title", upper(s.title))
	local land = landTitle(s)
	setText(b.land, "land", land)
	local shown = owner
	if shown == 0 and cls == "build" then shown = s.kami >= s.karavan and 1 or 2 end
	showSpire(shown, stands and s.bonus or nil, cls == "open" or cls == "build")

	-- B: the state and the balance of both sides
	setProp(b.stMark, "stMark", "spire", sp.sel)
	setText(b.stT, "stT", stateText(cls))
	local balance = cls == "K" or cls == "R" or cls == "build" or cls == "open"
	setActive(b.gauge, "gauge", balance)
	setActive(b.ckG, "ckG", balance)
	setActive(b.crG, "crG", balance)
	-- being built: the batches of both sides, one after the other, on the way to the goal. Standing: one thing only, the batches of the
	-- other side of what it needs to start a takeover, those of the holder and the lead (the orange line at the end). So every batch of
	-- the holder raises the number. While a takeover runs the bar is full and orange
	local kw, rx, rw = 0, 0, 0
	local running = stands and s.takeoverLeft > 0
	setActive(b.mark, "mark", stands and not running)
	if stands then
		local theirs = owner == 1 and s.karavan or s.kami
		local need = math.max(1, (owner == 1 and s.kami or s.karavan) + d.takeoverLead)
		local w = running and GAUGE_W or math.min(GAUGE_W, math.floor(GAUGE_W * theirs / need))
		if owner == 1 then rw = w else kw = w end
		setText(b.ck, "ck", i18n.get(owner == 1 and "uiSpiresBarKaravan" or "uiSpiresBarKami"))
		setText(b.cr, "cr", str(theirs) .. " / " .. str(need))
	elseif balance then
		local goal = math.max(1, s.goal)
		kw = math.max(0, math.min(GAUGE_W, math.floor(GAUGE_W * s.kami / goal)))
		rx = kw
		rw = math.max(0, math.min(GAUGE_W - kw, math.floor(GAUGE_W * s.karavan / goal)))
		setText(b.ck, "ck", sideName(1) .. " " .. str(s.kami))
		setText(b.cr, "cr", sideName(2) .. " " .. str(s.karavan))
	end
	setColor(b.ck, "ck", running and ORANGE or stands and WHITE or KAMI_TEXT)
	setColor(b.cr, "cr", running and ORANGE or stands and WHITE or KARAVAN_TEXT)
	setColor(b.gk, "gk", running and ORANGE or "245 190 60 255")
	setColor(b.gr, "gr", running and ORANGE or "47 200 205 255")
	if balance then
		setProp(b.ckG, "ckG", "y", stands and -34 or -48)
		setProp(b.crG, "crG", "y", stands and -34 or -48)
		setProp(b.gauge, "gauge", "y", stands and -50 or -34)
	end
	setActive(b.gk, "gk", kw > 0)
	if kw > 0 then setProp(b.gk, "gk", "w", kw) end
	setActive(b.gr, "gr", rw > 0)
	if rw > 0 then
		setProp(b.gr, "gr", "x", rx)
		setProp(b.gr, "gr", "w", rw)
	end

	-- C: what to do here: batches needed, why it is closed, or the takeover
	local first, second, color = "", "", WHITE
	if cls == "build" or cls == "open" then
		first = fmt("uiSpiresNeeded", math.max(0, s.goal - s.kami - s.karavan))
		second = i18n.get("uiSpiresMostWins")
	elseif cls == "shut" then
		first = i18n.get("uiSpiresClosedText")
	elseif cls == "later" then
		first = i18n.get("uiSpiresLaterText")
	else
		-- it stands: a takeover running, a calm in which none can start, or how far the other side is from starting one
		local other = 3 - owner
		local own = owner == 1 and s.kami or s.karavan
		local theirs = owner == 1 and s.karavan or s.kami
		local lead = theirs - own
		local name = other == 1 and "Kami" or "Karavan"
		if s.takeoverLeft > 0 then
			color = ORANGE
			first = fmt("uiSpiresTakeover" .. name, timeText(s.takeoverLeft))
			second = fmt("uiSpiresStopNeed", d.takeoverStop, math.max(lead - d.takeoverStop + 1, 0))
		elseif s.calmLeft > 0 then
			first = fmt("uiSpiresCalm", timeText(s.calmLeft))
		else
			first = fmt("uiSpiresStart" .. name, math.max(0, d.takeoverLead - lead))
		end
	end
	sp.counting = s.takeoverLeft > 0 or s.calmLeft > 0
	setText(b.ta, "ta", first)
	setColor(b.ta, "ta", color)
	setText(b.ta2, "ta2", second)

	-- D: the bonus, the strength of the links
	setText(b.tb, "tb", fmt("uiSpiresBonusLine", d.bonusPercent, i18n.get("uiSpiresBonus_" .. s.bonus)))
	if stands then
		-- the side that has linked spires; both when both have some
		local one, two = "", ""
		local colour = KAMI_TEXT
		if s.linkKami > 0 then one = fmt("uiSpiresLinkKami", s.linkKami) end
		if s.linkKaravan > 0 then two = fmt("uiSpiresLinkKaravan", s.linkKaravan) end
		if one == "" then one, two, colour = two, "", KARAVAN_TEXT end
		setText(b.tl1, "tl1", one)
		setColor(b.tl1, "tl1", colour)
		setText(b.tl2, "tl2", two)
	else
		setText(b.tl1, "tl1", "")
		setText(b.tl2, "tl2", "")
	end

	-- E: the compass
	setActive(b.btn, "btn", cls ~= "later")
end

-- ---------------------------------------------------------------------------------------------------------------------------------
-- the components of the day: any material of the land that makes the component counts

-- text key and picture of each component, by RM_FABER_TYPE + 1 (rm_family.h; pictures: item_part_icon_* in config.xml)
local COMPONENTS = {
	{ "MpL", "blade" }, { "MpH", "hammer" }, { "MpP", "pointe" }, { "MpM", "shaft" }, { "MpG", "gripp" }, { "MpC", "counterweight" },
	{ "MpGA", "trigger" }, { "MpPE", "firing_pin" }, { "MpCA", "barrel" }, { "MpE", "explosif" }, { "MpEN", "ammo_jacket" },
	{ "MpPR", "ammo_bullet" }, { "MpCR", "armor_shell" }, { "MpRI", "lining" }, { "MpRE", "stuffing" }, { "MpAT", "armor_clip" },
	{ "MpSU", "jewel_stone_support" }, { "MpED", "jewel_stone" }, [25] = { "MpVE", "clothes" }, [26] = { "MpMF", "magic_focus" },
}

-- a small letter at the start (Latin or Cyrillic) becomes a capital
local function capital(name)
	local a, b = string.byte(name, 1, 2)
	if a ~= nil and a >= 97 and a <= 122 then return string.upper(string.sub(name, 1, 1)) .. string.sub(name, 2) end
	if a == 208 and b ~= nil and b >= 176 then return "\208" .. string.char(b - 32) .. string.sub(name, 3) end
	if a == 209 and b ~= nil and b <= 143 then return "\208" .. string.char(b + 32) .. string.sub(name, 3) end
	return name
end

local function footUpdate(d)
	local b = sp.b
	for i = 1, 4 do
		local m = b.mats[i]
		setText(m.land, "matLand" .. i, i18n.get("uiSpiresLand_" .. LANDS[i]))
		local comp = d ~= nil and COMPONENTS[d.components[i]] or nil
		setText(m.name, "matName" .. i, comp ~= nil and capital(i18n.get("mpft" .. comp[1])) or "")
		-- the one of tomorrow, so that it can be dug the evening before
		local nextComp = d ~= nil and COMPONENTS[d.nextComponents[i]] or nil
		setText(m.next, "matNext" .. i, nextComp ~= nil and fmt("uiSpiresTomorrow", capital(i18n.get("mpft" .. nextComp[1]))) or "")
		setProp(m.icon, "matIcon" .. i, "texture", comp ~= nil and ("ico_" .. comp[2] .. ".tga") or "blank.tga")
		setActive(m.icon, "matIconOn" .. i, comp ~= nil)
	end
	setText(b.info1, "info1", d ~= nil and fmt("uiSpiresBatchInfo", d.batchSize, d.minQuality) or "")
	setText(b.info2, "info2", d ~= nil and fmt("uiSpiresBatchesLeft", d.batchesLeft) or "")
	setText(b.info3, "info3", d ~= nil and fmt("uiSpiresNewMaterials", timeText(d.secondsLeft)) or "")
end

-- ---------------------------------------------------------------------------------------------------------------------------------
-- the map and the selection

local function whereUpdate()
	local b = sp.b
	if b.map == nil or b.nav == nil then return end
	local key = b.map.map
	local land = key ~= nil and key ~= "world" and key ~= ""
	local title = mapTitle(land and key or "world")
	setActive(b.navBack, "navBack", land)
	setProp(b.navWhere, "navWhere", "x", land and 36 or 8)
	setText(b.navWhere, "navWhere", title)
	setProp(b.nav, "nav", "w", (land and 36 or 8) + textWidth(title) + 8)
end

-- the selection: the list, the map and the window of the spire follow; moveMap: show the land of the spire when a land map is open
local function select(index, moveMap)
	local d = sp.data
	if d == nil or d.spires[index] == nil then return end
	sp.sel = index
	local map = sp.b.map
	if map ~= nil then
		if moveMap then
			local s = d.spires[index]
			if map.map ~= "world" and map.map ~= s.map then map.map = s.map end
		end
		map.selected = index
	end
	whereUpdate()
	rowsUpdate(d)
	sideUpdate(d)
	infoOpen()
end

-- what the window says when there is nothing to show
local function messageUpdate(d)
	local b = sp.b
	if d == nil then
		setActive(b.msg, "msg", true)
		setText(b.msgT, "msgT", i18n.get("uiSpiresWaiting"))
	elseif not d.active then
		setActive(b.msg, "msg", true)
		setText(b.msgT, "msgT", i18n.get("uiSpiresInactive"))
	else
		setActive(b.msg, "msg", false)
	end
end

-- (re)draw everything from the last list; C++ calls it when a list arrives while the window is open. It writes only what changed.
function game:spiresRefresh()
	local win = getUI(ROOT)
	if win == nil or not win.active then return end
	local b = bind()
	local d = getSpires()
	sp.data = d
	if d ~= nil then sp.dayEnd = nltime.getLocalTime() + d.secondsLeft * 1000 end
	messageUpdate(d)
	bonusesUpdate(d)
	footUpdate(d)
	if d == nil then return end
	whereUpdate()
	rowsUpdate(d)
	sideUpdate(d)
	if sp.wanted ~= nil and d.active then
		-- a spire was clicked in the world: the map of its land and its window
		local i = sp.wanted
		sp.wanted = nil
		local s = d.spires[i]
		if s ~= nil then
			if b.map ~= nil and b.map.map ~= s.map then b.map.map = s.map end
			select(i, false)
		end
	end
end

-- a spire was clicked in the world (C++, cursor_functions.cpp): the Map tab with its land, and its window. When the list has not
-- come yet, this waits for it.
function game:spiresShow(index)
	local win = getUI(ROOT)
	if win == nil then return end
	sp.wanted = index
	sp.tab = 0
	if win.active then
		local tabs = bind().tabs
		if tabs ~= nil and tabs.selection ~= 0 then tabs.selection = 0 end
		setTopWindow(win)
		game:spiresRefresh()
	else
		win.active = true
	end
end

-- the user clicked a spire on the map
function game:spiresSelected()
	local b = sp.b
	if b == nil or b.map == nil or sp.data == nil then return end
	local i = b.map.selected
	if i ~= nil and i >= 1 then
		if i ~= sp.sel then
			sp.sel = i
			rowsUpdate(sp.data)
			sideUpdate(sp.data)
		end
		infoOpen()
	end
end

-- the window of the spire was closed: nothing is selected any more
function game:spireInfoClosed()
	local b = sp.b
	if b == nil then return end
	sp.sel = 0
	sp.counting = false
	setProp(b.fx, "fx", "started", false)
	if b.map ~= nil then b.map.selected = 0 end
	if b.win.active and sp.data ~= nil then rowsUpdate(sp.data) end
end

-- the user changed the map (a click on a land)
function game:spiresMapChanged()
	if sp.b ~= nil then whereUpdate() end
end

-- the button back to the world map
function game:spiresBack()
	local b = sp.b
	if b == nil or b.map == nil then return end
	b.map:back()
	whereUpdate()
end

-- a row of the list was clicked (the rows are in the order of the list as it is now)
function game:spiresRow(j)
	local i = sp.order[j]
	if i ~= nil then select(i, false) end
end

-- the button "Show on compass"
function game:spiresCompass()
	if sp.sel >= 1 then spireSetCompass(sp.sel) end
end

-- a tab was clicked
function game:spiresTab(index)
	if index ~= nil then sp.tab = index end
	if sp.b ~= nil then tabLineUpdate() end
end

-- ---------------------------------------------------------------------------------------------------------------------------------
-- while the window is open

-- once a second: the countdowns (only the texts whose value changed are written). Only the selected spire is read again, never the
-- whole list: that comes with spiresRefresh() when the server sends something
local function tick(now)
	local d = sp.data
	tabLineUpdate()
	if d == nil then return end
	setText(sp.b.info3, "info3", fmt("uiSpiresNewMaterials", timeText((sp.dayEnd - now) / 1000)))
	-- the selected spire counts down a takeover or a calm
	if sp.counting and sp.sel > 0 then
		local s = getSpire(sp.sel)
		if s ~= nil then
			d.spires[sp.sel] = s
			sideUpdate(d)
		end
	end
end

-- every frame while the window is open
function game:spiresOnDraw()
	local b = sp.b
	if b == nil then return end
	local now = nltime.getLocalTime()
	local dt = (now - sp.lastDraw) / 1000
	sp.lastDraw = now
	if dt > 0.2 or dt < 0 then dt = 0.02 end

	if sp.sel > 0 then
		if sp.layout > 0 then
			sp.layout = sp.layout - 1
			infoLayout()
		end
		-- the 3D spire turns by itself
		sp.spin = (sp.spin + dt * SPIN_PER_SECOND) % 360
		if b.socle ~= nil then b.socle.rotz = sp.spin end
		if b.kami ~= nil then b.kami.rotz = sp.spin end
		if b.karavan ~= nil then b.karavan.rotz = sp.spin end
	end

	if now - sp.lastTick >= TICK_MS then
		sp.lastTick = now
		tick(now)
	end
	if now - sp.lastRequest >= (sp.data == nil and RETRY_MS or REQUEST_MS) then
		sp.lastRequest = now
		spiresRequest()
	end
end

-- the window was opened
function game:spiresOpen()
	local win = getUI(ROOT)
	if win == nil then return end
	if not win.active then
		setOnDraw(win, "")
		return
	end
	local b = bind()
	-- the saved window keeps its position only: a size saved by an older layout would cut it off
	win.w = WIN_W
	win.h = WIN_H
	if b.map ~= nil then b.map.selected = 0 end
	if b.tabs ~= nil and b.tabs.selection ~= sp.tab then b.tabs.selection = sp.tab end

	local now = nltime.getLocalTime()
	sp.lastDraw = now
	sp.lastTick = now
	sp.lastRequest = now
	-- the views were possibly changed while closed (a new language, the map): write everything again once
	sp.c = {}
	sp.sig = {}
	setOnDraw(win, "game:spiresOnDraw()")
	game:spiresRefresh()
	tabLineUpdate()
	spiresRequest()
end

-- the window was closed (Escape): nothing runs any more
function game:spiresClosed()
	local win = getUI(ROOT)
	if win ~= nil then setOnDraw(win, "") end
	sp.wanted = nil
	if sp.b ~= nil and sp.b.info ~= nil then sp.b.info.active = false end
	spiresClose()   -- the server stops sending the changes
end
