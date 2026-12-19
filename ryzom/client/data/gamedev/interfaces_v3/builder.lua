------------------------------------------------------------------------------------------------------------
-- Classic+ dev Builder window (builder.xml): place and edit merchant NPCs, their shop included.
--
-- The window does no editing itself: every button sends one of the builder commands of the server through
-- "/a" (builderPlaceAt, builderMove, builderDelete, builderName, builderSheet, builderChat, builderList, builderInfo, see
-- builder_tool.cpp of the EGS), and the server answers with the new state of what was touched (BUILDER:STATE), that the
-- client gives to game:builderState(). The format of that text is described in builder_tool.cpp:
--   bot <alias> <name> <sheet> <x> <y> <z> <heading> <file> <locked>   the selected bot (locked 0 or 1), starts a new selection
--   warn <text>                                                that bot is one that missions or scripts may depend on (a bot of an original file)
--   chat <index> <text>                                        a chat parameter of that bot (index from 0)
--   look <sheet> <vpa> <vpb> <vpc> <ri> <li> <mode> <anims> <animwait> <animhold> <train> <traintarget> <targetok> <hand> <silent>
--                                                              the look of that bot (decimal visual properties, "" if unset; mode SIT, REST or ""), its
--                                                              animations and its training (action, partner name, 1 if the partner exists else 0, hand item)
--   gone <alias>                                               the bot was deleted
--   decor <id> <sheet> <x> <y> <z> <yaw> <pitch> <roll> <scale> <color> <region> <locked> <islight> <r> <g> <b> <radius> <intensity> <flicker> <night>
--                                                              the selected decoration (item model or point light, Decor tab; a light has the sheet "light")
--   decorgone <id>                                             the decoration was deleted
--   nearbegin / near <alias> <name> <sheet> <distance> <orig> <file> <locked>   the list of nearby bots, nearest first (orig 1: a bot of an
--                                                              original primitive file, file is its primitive file)
-- A locked bot or decoration is refused every change by the server (builderLock / builderUnlock, builder_locks.txt).
--   msg <text>                                                 status line
-- Lines end with LF, fields are separated by TAB.
------------------------------------------------------------------------------------------------------------

game.Builder =
{
	Bot = nil,            -- the selected bot: { alias, name, sheet, x, y, z, heading, file, warn }
	Decor = nil,          -- the selected decoration: { id, sheet, name, x, y, z, yaw, pitch, roll, scale, color, region, locked, light (boolean), r, g, b, radius, intensity, flicker, night (boolean) }
	LightNight = true,    -- the state of the "Night only" button of the Decor tab
	PendingDecorDelete = false,
	Chat = {},            -- its chat parameters as sent by the server (1 based here, the server index is i - 1)
	Near = {},            -- the nearby bots: { alias, name, sheet, dist, orig (boolean), file, locked (boolean) }
	NearPage = 0,         -- the page of the nearby list shown (from 0), MaxNear rows each
	Lists = { items = {}, shops = {}, ops = {}, others = {}, what = {} },  -- the chat parameters by kind (what = all but the items): { idx = server index, text, ... }
	PendingDelete = false,
	ComboInit = false,
	MaxNear = 12,
	MaxRows = { items = 8, what = 6 },
	ItemFactions = { "none", "kami", "karavan", "fyros", "matis", "tryker", "zorai" }
}

local BLD_ROOT = "ui:interface:builder"
local BLD_MIN_W = 900   -- the size the window is raised to when opened (it can be dragged down to 320x160 meanwhile), default 900x560
local BLD_MIN_H = 560
local TAB = string.char(9)
local NL = string.char(10)

------------------------------------------------------------------------------------------------------------
-- small helpers

local function bui(path)
	return getUI(BLD_ROOT .. ":content:" .. path)
end

local function bsetText(path, text)
	local e = bui(path)
	if e ~= nil then e.hardtext = text end
end

local function bgetInput(path)
	local e = bui(path)
	if e == nil then return "" end
	return e.input_string
end

local function bsetInput(path, text)
	local e = bui(path)
	if e ~= nil then e.input_string = text end
end

local function bshow(path, on)
	local e = bui(path)
	if e ~= nil then e.active = on end
end

local function trim(s)
	if s == nil then return "" end
	local r = string.gsub(s, "^%s+", "")
	r = string.gsub(r, "%s+$", "")
	return r
end

local function status(text)
	bsetText("status", text)
end

-- the name of a bot is "Base name$title id$": the base name without the title part, and the title id ("" when there is none)
local function nameBase(name)
	return trim(string.match(name or "", "^([^$]*)") or "")
end

local function nameTitle(name)
	return string.match(name or "", "%$([^$]*)%$") or ""
end

-- the fields of a line separated by TAB
local function splitTab(line)
	local t = {}
	local pos = 1
	while true do
		local i = string.find(line, TAB, pos, true)
		if i == nil then
			table.insert(t, string.sub(line, pos))
			break
		end
		table.insert(t, string.sub(line, pos, i - 1))
		pos = i + 1
	end
	return t
end

-- the words of a text
local function words(text)
	local t = {}
	for w in string.gmatch(text, "%S+") do
		table.insert(t, w)
	end
	return t
end

-- send a builder command of the server, with the arguments as they are (the "a" command quotes the ones with spaces)
local function adminCmd(...)
	runCommand("a", ...)
end

local function requireBot()
	if game.Builder.Bot == nil then
		status(i18n.get("uiBuilderNoSelection"))
		return false
	end
	return true
end

------------------------------------------------------------------------------------------------------------
-- display

-- the colours of a row of the nearby list: the bots of the builder file are white, the ones of the original files bluish
local NEAR_COLORS = { [false] = "255 255 255 255", [true] = "150 185 235 255" }

function game:builderRefreshNear()
	local b = game.Builder
	local count = #b.Near
	local pages = math.max(1, math.ceil(count / b.MaxNear))
	if b.NearPage > pages - 1 then b.NearPage = pages - 1 end
	if b.NearPage < 0 then b.NearPage = 0 end
	for i = 0, b.MaxNear - 1 do
		local n = b.Near[b.NearPage * b.MaxNear + i + 1]
		local path = "p_npc:n" .. tostring(i)
		if n ~= nil then
			bshow(path, true)
			bsetText(path .. ":name", n.name)
			bsetText(path .. ":sheet", n.sheet)
			bsetText(path .. ":dist", string.format("%.0f m", n.dist))
			bsetText(path .. ":tag", n.orig and "orig" or "")
			bsetText(path .. ":lock", n.locked and "[lock]" or "")
			local c = NEAR_COLORS[n.orig and true or false]
			local e = bui(path .. ":name")
			if e ~= nil then e.color = c end
			-- the file of the bot, as the tooltip of the row
			local sel = bui(path .. ":select")
			if sel ~= nil then pcall(function() sel.tooltip = n.file end) end
		else
			bshow(path, false)
		end
	end
	if count == 0 then
		bsetText("p_npc:page", "")
	else
		local first = b.NearPage * b.MaxNear + 1
		bsetText("p_npc:page", string.format("%d-%d of %d  (page %d/%d)", first, math.min(count, first + b.MaxNear - 1), count, b.NearPage + 1, pages))
	end
end

-- the previous (-1) or next (1) page of the nearby list
function game:builderNearPage(delta)
	local b = game.Builder
	b.NearPage = b.NearPage + delta
	game:builderRefreshNear()
end

-- the state of the Lock buttons of the NPC and Decor tabs
function game:builderRefreshLock()
	local b = game.Builder
	local bl = b.Bot ~= nil and b.Bot.locked
	local dl = b.Decor ~= nil and b.Decor.locked
	bsetText("p_npc:lock", bl and "[x] Locked" or "[ ] Lock")
	bsetText("p_decor:lock", dl and "[x] Locked" or "[ ] Lock")
end

function game:builderRefreshSelected()
	local b = game.Builder
	if b.Bot == nil then
		bsetText("p_npc:sel_info", i18n.get("uiBuilderNoSelection"))
		bsetInput("p_npc:e_name", "")
		bsetInput("p_npc:e_title", "")
		bsetInput("p_npc:e_sheet", "")
	else
		local bot = b.Bot
		local info = string.format("%s  %s  %s  (%.1f, %.1f, %.1f)  %s", bot.alias, bot.name, bot.sheet, bot.x, bot.y, bot.z, bot.file)
		-- a bot of an original primitive file (not builder_*.primitive) that missions or scripts may depend on
		if bot.warn ~= nil and bot.warn ~= "" then info = info .. "  !! " .. bot.warn end
		if string.sub(bot.file, 1, 8) ~= "builder_" and bot.file ~= "" then info = info .. "  (original)" end
		if bot.locked then info = info .. "  [LOCKED]" end
		bsetText("p_npc:sel_info", info)
		bsetInput("p_npc:e_name", nameBase(bot.name))
		bsetInput("p_npc:e_title", nameTitle(bot.name))
		bsetInput("p_npc:e_sheet", bot.sheet)
	end
	if b.Bot == nil then
		bsetText("sel_top", "")
	else
		bsetText("sel_top", b.Bot.name .. " " .. b.Bot.alias)
	end
	b.PendingDelete = false
	bshow("p_npc:confirm_delete", false)
	-- the bot that a drag in the world turns or moves (builderToolDrag, commands.cpp); a locked one is not dragged
	if b.Bot == nil then
		builderDragBot("", "", 0, 0, 0, 0, false)
	else
		builderDragBot(b.Bot.alias, b.Bot.name, b.Bot.x, b.Bot.y, b.Bot.z, b.Bot.heading, b.Bot.locked and true or false)
	end
	game:builderRefreshLock()
end

-- while a drag in the world turns the NPC: its heading in degrees in the heading box of the Look tab
function game:builderDragHeading(deg)
	bsetInput("p_look:e_heading", string.format("%.0f", deg))
end

-- the end of a drag in the world (the status text of the window)
function game:builderDragStatus(text)
	status(text)
end

-- split the chat parameters in the lists of the shop editor
function game:builderParseChat()
	local b = game.Builder
	b.Lists = { items = {}, shops = {}, ops = {}, others = {}, what = {} }
	for i = 1, #b.Chat do
		local text = b.Chat[i]
		local kw = string.lower(string.match(text, "^%s*([^:%s]*)") or "")
		local entry = { idx = i - 1, text = text }
		if kw == "item" then
			table.insert(b.Lists.items, entry)
		elseif kw == "shop" then
			table.insert(b.Lists.shops, entry)
		elseif kw == "op" then
			table.insert(b.Lists.ops, entry)
		else
			table.insert(b.Lists.others, entry)
		end
		if kw ~= "item" then table.insert(b.Lists.what, entry) end
	end
end

-- one line of the items for sale list (defined with the Items tab functions below)
local itemLine
-- the name of an item sheet (defined with the Items tab functions below)
local itemName

-- item:<sheet> <quality> [price] [faction] [faction points]
local function parseItem(text)
	local tail = string.match(text, "^%s*[^:]*:(.*)$") or ""
	local w = words(tail)
	return { sheet = w[1] or "", q = w[2] or "", price = w[3] or "", faction = w[4] or "", points = w[5] or "" }
end

-- the standard shops of the server ("shop:<goods>[:<level>]"): the races, the goods and the levels of the add row. A goods has
-- the alias of a race ("%s" is the race, upper case) and / or the alias for any race; nolevel: the level is not given
local BLD_RACES =
{
	{ key = "",       label = "uiBuilderRaceAny" },
	{ key = "FYROS",  label = "uiBuilderLookFyros" },
	{ key = "MATIS",  label = "uiBuilderLookMatis" },
	{ key = "TRYKER", label = "uiBuilderLookTryker" },
	{ key = "ZORAI",  label = "uiBuilderLookZorai" },
}
local BLD_GOODS =
{
	{ id = "larmor",   race = "%s_LARMOR",               any = "LARMOR" },
	{ id = "marmor",   race = "%s_MARMOR",               any = "MARMOR" },
	{ id = "harmor",   race = "%s_HARMOR",               any = "HARMOR" },
	{ id = "shields",                                    any = "SHIELDS" },
	{ id = "melee1h",  race = "%s_MELEE_WEAPON_1H",      any = "MELEE_WEAPON_1H" },
	{ id = "melee2h",  race = "%s_MELEE_WEAPON_2H",      any = "MELEE_WEAPON_2H" },
	{ id = "melee",    race = "%s_MELEE",                any = "MELEE" },
	{ id = "bow",      race = "%s_RANGE_BOW",            any = "RANGE_BOW" },
	{ id = "pistol",   race = "%s_RANGE_PISTOLRIFLE",    any = "RANGE_PISTOLRIFLE" },
	{ id = "range",    race = "%s_RANGE",                any = "RANGE" },
	{ id = "ammo",                                       any = "AMMO" },
	{ id = "jewel",    race = "%s_JEWEL",                any = "JEWEL" },
	{ id = "tool",                                       any = "TOOL" },
	{ id = "ctool",                                      any = "CRAFTING_TOOL" },
	{ id = "htool",                                      any = "HARVEST_TOOL" },
	{ id = "hairm",    race = "%s_HAIRDRESSING_MALE",    nolevel = true },
	{ id = "hairf",    race = "%s_HAIRDRESSING_FEMALE",  nolevel = true },
	{ id = "tattm",    race = "%s_TATOO_MALE",           nolevel = true },
	{ id = "tattf",    race = "%s_TATOO_FEMALE",         nolevel = true },
	{ id = "stable",   race = "STABLE_BOY_%s",           nolevel = true },
	{ id = "fight",    race = "%s_FIGHT_ACTION",         nolevel = true },
	{ id = "magic",    race = "%s_MAGIC_ACTION",         nolevel = true },
	{ id = "craft",    race = "%s_CRAFT_ACTION",         nolevel = true },
	{ id = "harvest",  race = "%s_HARVEST_ACTION",       nolevel = true },
}
local BLD_LEVELS =
{
	{ alias = "NEWBIELAND_LEVEL",   label = "uiBuilderLevel50" },
	{ alias = "TOWN_HIGH_LEVEL",    label = "uiBuilderLevel100" },
	{ alias = "VILLAGE_LOW_LEVEL",  label = "uiBuilderLevel150" },
	{ alias = "VILLAGE_MED_LEVEL",  label = "uiBuilderLevel200" },
	{ alias = "VILLAGE_HIGH_LEVEL", label = "uiBuilderLevel300" },
	{ alias = "REFUGEE_LEVEL",      label = "uiBuilderLevel1" },
	{ alias = "",                   label = "uiBuilderLevelNone" },
}
local BLD_LEVEL_DEFAULT = 3   -- "Up to 200" (0 based combo index)

-- the readable form of the shop aliases: upper case alias -> { goods, race (index in BLD_RACES, 1 = any) }
local BLD_SHOP_ALIAS = {}
for gi = 1, #BLD_GOODS do
	local g = BLD_GOODS[gi]
	if g.any ~= nil then BLD_SHOP_ALIAS[g.any] = { goods = g, race = 1 } end
	if g.race ~= nil then
		for ri = 2, #BLD_RACES do
			BLD_SHOP_ALIAS[string.format(g.race, BLD_RACES[ri].key)] = { goods = g, race = ri }
		end
	end
end
local BLD_LEVEL_ALIAS = {}
for li = 1, #BLD_LEVELS do
	if BLD_LEVELS[li].alias ~= "" then BLD_LEVEL_ALIAS[BLD_LEVELS[li].alias] = BLD_LEVELS[li] end
end

local function splitColon(s)
	local a, b = string.match(s, "^([^:]*):?(.*)$")
	return trim(a), trim(b)
end

-- the readable line of a chat parameter that is not an item (the list "What this NPC does"); unknown ones: the raw text
local function whatLine(text)
	local kw, rest = splitColon(text)
	kw = string.lower(kw)
	if kw == "shop" then
		local g, l = splitColon(rest)
		if string.lower(g) == "guild_creator" and l == "" then return i18n.get("uiBuilderLineGuild") end
		local def = BLD_SHOP_ALIAS[string.upper(g)]
		local lv = nil
		if def ~= nil and l ~= "" then
			lv = BLD_LEVEL_ALIAS[string.upper(l)]
			if lv == nil then def = nil end
		end
		if def ~= nil then
			local name = i18n.get("uiBuilderGoods_" .. def.goods.id)
			if def.race > 1 then name = name .. " (" .. i18n.get(BLD_RACES[def.race].label) .. ")" end
			if lv ~= nil then name = name .. " - " .. i18n.get(lv.label) end
			return string.format(i18n.get("uiBuilderLineSells"), name)
		end
	elseif kw == "op" then
		local sub, args = splitColon(rest)
		sub = string.lower(sub)
		if sub == "altar" then
			local faction, neutral, fame, bad = nil, false, nil, false
			for tok in string.gmatch(args, "[^:]+") do
				local tl = string.lower(trim(tok))
				if tl == "kami" or tl == "karavan" then faction = tl
				elseif tl == "neutral" then neutral = true
				elseif tonumber(tl) ~= nil then fame = trim(tok)
				else bad = true end
			end
			if not bad and (faction ~= nil or neutral) then
				local key = "uiBuilderWho_" .. (faction or "neutral")
				if faction ~= nil and neutral then key = key .. "N" end
				local line = string.format(i18n.get("uiBuilderLineAltar"), i18n.get(key))
				if fame ~= nil then line = line .. string.format(i18n.get("uiBuilderLineFame"), fame) end
				return line
			end
		elseif sub == "pricefactor" and tonumber(args) ~= nil then
			return string.format(i18n.get("uiBuilderLinePrice"), args)
		elseif sub == "buy" then
			local sheet, factor = splitColon(args)
			if sheet ~= "" then
				if factor == "" then factor = "1" end
				return string.format(i18n.get("uiBuilderLineBuys"), itemName(sheet), factor)
			end
		end
	end
	return string.format(i18n.get("uiBuilderLineAdvanced"), text)
end

function game:builderRefreshShop()
	local b = game.Builder
	local hidden = 0

	-- the items table
	for i = 1, b.MaxRows.items do
		local path = "p_items:r" .. tostring(i - 1)
		local entry = b.Lists.items[i]
		if entry ~= nil then
			bshow(path, true)
			bsetText(path .. ":desc", itemLine(parseItem(entry.text)))
		else
			bshow(path, false)
		end
	end
	-- merchant or not: an NPC with items for sale gets Trade in its menu. The server makes an NPC that sells anything
	-- for faction points a faction trader instead (its other items are then not offered): say so
	local nItems, nPoints = #b.Lists.items, 0
	for i = 1, nItems do
		local it = parseItem(b.Lists.items[i].text)
		local f = string.lower(it.faction or "")
		if f ~= "" and f ~= "none" then nPoints = nPoints + 1 end
	end
	local m
	if nItems == 0 then
		m = i18n.get("uiBuilderNotMerchant")
	elseif nPoints > 0 and nPoints < nItems then
		m = i18n.get("uiBuilderMerchantMixed")
	elseif nPoints > 0 then
		m = string.format(i18n.get("uiBuilderFactionMerchant"), nItems)
	else
		m = string.format(i18n.get("uiBuilderMerchant"), nItems)
	end
	bsetText("p_items:merchant", m)

	hidden = #b.Lists.items - b.MaxRows.items
	if hidden > 0 then
		bsetText("p_items:t_items", i18n.get("uiBuilderItems") .. "  " .. string.format(i18n.get("uiBuilderMoreHidden"), hidden))
	else
		bsetText("p_items:t_items", i18n.get("uiBuilderItems"))
	end

	-- what the NPC does: every chat parameter that is not an item, one readable line each
	local nWhat = #b.Lists.what
	for i = 1, b.MaxRows.what do
		local path = "p_shop:w" .. tostring(i - 1)
		local entry = b.Lists.what[i]
		if entry ~= nil then
			bshow(path, true)
			bsetText(path .. ":txt", whatLine(entry.text))
		else
			bshow(path, false)
		end
	end
	bshow("p_shop:t_none", nWhat == 0)
	hidden = nWhat - b.MaxRows.what
	if hidden > 0 then
		bsetText("p_shop:t_does", i18n.get("uiBuilderDoes") .. "  " .. string.format(i18n.get("uiBuilderMoreHidden"), hidden))
	else
		bsetText("p_shop:t_does", i18n.get("uiBuilderDoes"))
	end
end

-- how an item for sale is paid (the "Paid with" combo of the Items tab): the standard price in dappers, a price in
-- dappers, or a price in the faction points of a faction (the server takes one currency per item)
BLD_PAY = {
	{ label = "uiBuilderPayStandard" },
	{ label = "uiBuilderPayDappers", dappers = true },
	{ label = "uiBuilderPayKami", faction = "kami" },
	{ label = "uiBuilderPayKaravan", faction = "karavan" },
	{ label = "uiBuilderPayFyros", faction = "fyros" },
	{ label = "uiBuilderPayMatis", faction = "matis" },
	{ label = "uiBuilderPayTryker", faction = "tryker" },
	{ label = "uiBuilderPayZorai", faction = "zorai" },
}

function game:builderInitCombos()
	local cp = bui("p_items:a_pay")
	-- filled once per window: an interface reload makes new, empty combos (a flag kept in Lua would skip them)
	if cp ~= nil and cp:getNumTexts() == 0 then
		for i = 1, #BLD_PAY do cp:addText(i18n.get(BLD_PAY[i].label)) end
		cp.selection = 0
		game:builderItemPayChanged()
	end
	local function fill(path, n, textOf, sel)
		local c = bui(path)
		if c ~= nil and c:getNumTexts() == 0 then
			for i = 1, n do c:addText(textOf(i)) end
			c.selection = sel
			return true
		end
		return false
	end
	if fill("p_shop:s_race", #BLD_RACES, function(i) return i18n.get(BLD_RACES[i].label) end, 0) then
		-- the shop page was rebuilt: its fields get their defaults
		bsetInput("p_shop:pf_val", "1")
		bsetInput("p_shop:b_factor", "1")
	end
	fill("p_shop:s_goods", #BLD_GOODS, function(i) return i18n.get("uiBuilderGoods_" .. BLD_GOODS[i].id) end, 0)
	fill("p_shop:s_level", #BLD_LEVELS, function(i) return i18n.get(BLD_LEVELS[i].label) end, BLD_LEVEL_DEFAULT)
	fill("p_shop:al_faction", 2, function(i) return i18n.get(i == 1 and "uiBuilderFactionKami" or "uiBuilderFactionKaravan") end, 0)
	fill("p_shop:al_neutral", 2, function(i) return i18n.get(i == 1 and "uiBuilderNeutralsNo" or "uiBuilderNeutralsYes") end, 0)
end

------------------------------------------------------------------------------------------------------------
-- the drag mode of the selected NPC (0 rotate, 1 move), chosen in the menu of a right click on it (commands.cpp)

local BLD_DRAG_DB = "UI:TEMP:BUILDER:DRAG_MOVE"

function game:builderDragMenu()
	local menu = getUI("ui:interface:builder_drag_menu")
	if menu == nil then return end
	local root = menu:getRootMenu()
	local cur = getDbProp(BLD_DRAG_DB)
	-- the current mode is marked
	root:reset()
	local rot, mov = i18n.get("uiBuilderDragRotate"), i18n.get("uiBuilderDragMove")
	if cur == 0 then rot = "> " .. rot else mov = "> " .. mov end
	root:addLine(rot, "lua", "game:builderDragMode(0)", "rotate")
	root:addLine(mov, "lua", "game:builderDragMode(1)", "move")
	root:addLine("Duplicate", "lua", "game:builderDuplicate()", "duplicate")
	root:addLine(game.Builder.Bot ~= nil and game.Builder.Bot.locked and "Unlock" or "Lock", "lua", "game:builderToggleLock()", "lock")
	-- the first click asks, the second one (the menu is opened again) deletes; the selection clears when the server says it is gone
	if game.Builder.PendingDelete then
		root:addLine("Delete? click again to confirm", "lua", "game:builderConfirmDelete()", "delete")
	else
		root:addLine("Delete", "lua", "game:builderDelete()", "delete")
	end
	runAH(nil, "active_menu", "menu=ui:interface:builder_drag_menu")
end

function game:builderDragMode(mode)
	setDbProp(BLD_DRAG_DB, mode)
	if mode == 1 then status(i18n.get("uiBuilderDragMoveOn")) else status(i18n.get("uiBuilderDragRotateOn")) end
end

local BLD_TAB_PAGES = { npc = 0, items = 1, objects = 2, mobs = 3, shop = 4, look = 5, saved = 6, decor = 7 }

function game:builderShowPage(page)
	-- opened from the code (not a click on the tab): the tab follows. Selecting a tab calls this again, hence the guard
	local tabs = bui("tabs")
	if tabs ~= nil and not game.Builder.InTabSelect and BLD_TAB_PAGES[page] ~= nil and tabs.selection ~= BLD_TAB_PAGES[page] then
		game.Builder.InTabSelect = true
		tabs.selection = BLD_TAB_PAGES[page]
		game.Builder.InTabSelect = false
	end
	bshow("p_npc", page == "npc")
	bshow("p_items", page == "items")
	bshow("p_objects", page == "objects")
	bshow("p_mobs", page == "mobs")
	bshow("p_shop", page == "shop")
	bshow("p_look", page == "look")
	bshow("p_saved", page == "saved")
	bshow("p_decor", page == "decor")
	if page == "decor" then game:builderDecorRefresh() end
	if page == "look" then game:builderLookShow() end
	if page == "saved" then game:builderSavedShow() end
	if page == "npc" then game:builderSavedFillCombo() end
	if page == "items" then game:builderItemsShow() end
	if page == "objects" then game:builderObjectsShow() end
	if page == "mobs" then game:builderMobsShow() end
end

------------------------------------------------------------------------------------------------------------
-- opening and server state

function game:builderOpen()
	local ui = getUI(BLD_ROOT)
	if ui == nil then return end
	game:builderInitCombos()
	game:builderSavedFillCombo()
	game:builderTrainFillCombo()
	-- the size saved in the interface config of an older version is not kept
	-- the window can be resized: its size is the saved one (builder.xml gives 900x560 the first time). Only a size below the
	-- minimum of the layout (an older version) is raised, and size and position are brought back inside the screen: the
	-- interface root is the screen in interface units (pixels / interface scale). The window is anchored top left: x grows to
	-- the right, y is 0 or negative, going down.
	local bw, bh = math.max(ui.w, BLD_MIN_W), math.max(ui.h, BLD_MIN_H)
	local root = getUI("ui:interface")
	local sw, sh = 0, 0
	if root ~= nil then sw, sh = root.w, root.h end
	if sw > 0 and sh > 0 then
		bw = math.min(bw, math.max(sw, BLD_MIN_W))
		bh = math.min(bh, math.max(sh, BLD_MIN_H))
		local x = math.max(0, math.min(ui.x, sw - bw))
		local y = math.min(0, math.max(ui.y, bh - sh))
		if ui.x ~= x then ui.x = x end
		if ui.y ~= y then ui.y = y end
	end
	if ui.w ~= bw then ui.w = bw end
	if ui.h ~= bh then ui.h = bh end
	ui.active = true
	setTopWindow(ui)
	game:builderRefreshNear()
	game:builderRefreshSelected()
	if not game.BuilderTitles.Ready then game:builderTitleSearch() end
	game:builderRefresh()
end

-- the state of the server (BUILDER:STATE), see the format at the top of this file
function game:builderState(text)
	local b = game.Builder
	local botChanged = false
	local chatChanged = false
	local nearChanged = false
	local decorChanged = false
	local decorSelected = false
	local msg = nil

	local pos = 1
	while pos <= string.len(text) do
		local e = string.find(text, NL, pos, true)
		if e == nil then e = string.len(text) + 1 end
		local line = string.sub(text, pos, e - 1)
		pos = e + 1

		if line ~= "" then
			local f = splitTab(line)
			local kind = f[1]
			if kind == "bot" then
				if b.Decor ~= nil then
					b.Decor = nil
					builderDecorSelect(0, false)
					decorChanged = true
				end
				b.Bot = { alias = f[2] or "", name = f[3] or "", sheet = f[4] or "", x = tonumber(f[5]) or 0, y = tonumber(f[6]) or 0,
					z = tonumber(f[7]) or 0, heading = tonumber(f[8]) or 0, file = f[9] or "", locked = (f[10] == "1") }
				b.Chat = {}
				b.BotLook = nil
				botChanged = true
				chatChanged = true
			elseif kind == "warn" then
				if b.Bot ~= nil then b.Bot.warn = f[2] or "" end
			elseif kind == "look" then
				b.BotLook = { sheet = f[2] or "", vpa = f[3] or "", vpb = f[4] or "", vpc = f[5] or "", ri = f[6] or "", li = f[7] or "", mode = f[8] or "", anims = f[9] or "",
					animwait = f[10] or "", animhold = f[11] or "",
					train = f[12] or "", traintarget = f[13] or "", targetok = (f[14] == "1"), hand = f[15] or "", silent = (f[16] == "1") }
			elseif kind == "chat" then
				local index = tonumber(f[2])
				if index ~= nil then
					b.Chat[index + 1] = table.concat(f, TAB, 3)
					chatChanged = true
				end
			elseif kind == "gone" then
				if b.Bot ~= nil and b.Bot.alias == f[2] then
					b.Bot = nil
					b.BotLook = nil
					b.Chat = {}
					botChanged = true
					chatChanged = true
				end
			elseif kind == "decor" then
				local sheet = f[3] or ""
				local name = builderDecorInfo(sheet)
				local isLight = (f[14] == "1")
				if isLight then name = "Light" end
				b.Decor = { light = isLight, r = tonumber(f[15]) or 255, g = tonumber(f[16]) or 200, b = tonumber(f[17]) or 140,
					radius = tonumber(f[18]) or 8, intensity = tonumber(f[19]) or 1, flicker = f[20] or "none", night = (f[21] ~= "0"), id = tonumber(f[2]) or 0, sheet = sheet, name = (name ~= nil and name ~= "") and name or sheet,
					x = tonumber(f[4]) or 0, y = tonumber(f[5]) or 0, z = tonumber(f[6]) or 0, yaw = tonumber(f[7]) or 0,
					pitch = tonumber(f[8]) or 0, roll = tonumber(f[9]) or 0, scale = tonumber(f[10]) or 1, color = tonumber(f[11]) or -1,
					region = f[12] or "", locked = (f[13] == "1") }
				if b.Bot ~= nil then
					b.Bot = nil
					b.BotLook = nil
					b.Chat = {}
					botChanged = true
					chatChanged = true
				end
				b.PendingDecorDelete = false
				builderDecorSelect(b.Decor.id, b.Decor.locked)
				decorChanged = true
				decorSelected = true
			elseif kind == "decorgone" then
				if b.Decor ~= nil and b.Decor.id == tonumber(f[2]) then
					b.Decor = nil
					builderDecorSelect(0, false)
					decorChanged = true
				end
			elseif kind == "nearbegin" then
				b.Near = {}
				nearChanged = true
			elseif kind == "near" then
				table.insert(b.Near, { alias = f[2] or "", name = f[3] or "", sheet = f[4] or "", dist = tonumber(f[5]) or 0,
					orig = (f[6] == "1"), file = f[7] or "", locked = (f[8] == "1") })
				nearChanged = true
			elseif kind == "msg" then
				msg = f[2] or ""
			end
		end
	end

	if nearChanged then game:builderRefreshNear() end
	if botChanged then game:builderRefreshSelected() end
	if chatChanged then
		game:builderParseChat()
		game:builderRefreshShop()
	end
	if decorChanged then
		game:builderDecorRefresh()
		-- a new decoration selection (placed, or clicked in the world): the Decor tab shows it
		if b.Decor ~= nil and decorSelected then game:builderShowPage("decor") end
	end
	if msg ~= nil then status(msg) end
	-- a new selection: the Look tab shows the look of that bot
	if botChanged and b.Bot ~= nil then game:builderLookLoad(true) end
	-- the Mobs tab, when it edits the animations of the selected NPC, follows the selection
	if botChanged and b.Bot ~= nil then game:builderMobsBotChanged() end
	-- the Training section of the NPC tab shows the training of the selected NPC
	if botChanged then game:builderTrainRefresh() end
end

------------------------------------------------------------------------------------------------------------
-- NPC section

function game:builderRefresh()
	adminCmd("builderList")
end

function game:builderSelectNear(i)
	local n = game.Builder.Near[game.Builder.NearPage * game.Builder.MaxNear + i + 1]
	if n == nil then return end
	adminCmd("builderInfo", n.alias)
end

-- select the NPC that the player targets (click it in the world first)
function game:builderSelectTarget()
	adminCmd("builderTarget")
end

-- select the NPC or prop under the cursor (builderToolDrag): the server gets its dataset index and place, no target is needed
function game:builderSelectEntity(row, x, y, z)
	adminCmd("builderTarget", string.format("%d", row), string.format("%.3f", x), string.format("%.3f", y), string.format("%.3f", z))
end

-- copy the selected NPC (a builder one or one of an original file) as a new builder NPC next to it; the copy becomes the selection
function game:builderDuplicate()
	if not requireBot() then return end
	adminCmd("builderDuplicate", game.Builder.Bot.alias)
end

function game:builderInfo()
	if not requireBot() then return end
	adminCmd("builderInfo", game.Builder.Bot.alias)
end

-- Rename: the name field has the base name only, the server keeps the title part of the old name
function game:builderRename()
	if not requireBot() then return end
	local name = trim(bgetInput("p_npc:e_name"))
	if name == "" then status(i18n.get("uiBuilderEmptyField")) return end
	if string.find(name, "$", 1, true) ~= nil then status("The name cannot have a $: use the Title fields") return end
	adminCmd("builderName", game.Builder.Bot.alias, name)
end

------------------------------------------------------------------------------------------------------------
-- Title of the selected NPC (NPC tab): the $id$ part of its name, shown by the client as the line under the name.
-- builderTitleList(filter, max) (C++, lua_ihm_ryzom.cpp) gives the title ids of the client with their localized text as
-- "<id>TAB<text>" lines and the number of matches. The list shows TITLE_ROWS at a time, a click on a row puts its id in the Id
-- field. Set title sends builderTitle <alias> <id>, No title sends builderTitle <alias> none. The id must be in the list of
-- the client (an unknown id would show as <NotExist:id>), unless the client has no title list at all.

local TITLE_ROWS = 3
local TITLE_MAX = 1000

game.BuilderTitles = { Filter = "", List = {}, Total = 0, Page = 0, Ready = false }

function game:builderTitleFillList()
	local T = game.BuilderTitles
	local pages = math.max(1, math.ceil(#T.List / TITLE_ROWS))
	if T.Page < 0 then T.Page = 0 end
	if T.Page > pages - 1 then T.Page = pages - 1 end
	for i = 0, TITLE_ROWS - 1 do
		local path = "p_npc:tr" .. tostring(i)
		local it = T.List[T.Page * TITLE_ROWS + i + 1]
		if it ~= nil then
			bshow(path, true)
			bsetText(path .. ":name", it.name ~= "" and it.name or "-")
			bsetText(path .. ":tid", it.id)
		else
			bshow(path, false)
		end
	end
	local count
	if T.Total > #T.List then
		count = string.format("%d found, first %d shown", T.Total, #T.List)
	else
		count = string.format("%d found", T.Total)
	end
	bsetText("p_npc:t_tcount", string.format("%s  (page %d/%d)", count, T.Page + 1, pages))
end

function game:builderTitleSearch()
	local T = game.BuilderTitles
	local text, total = builderTitleList(T.Filter, TITLE_MAX)
	T.List = {}
	local pos = 1
	while pos <= string.len(text) do
		local e = string.find(text, NL, pos, true)
		if e == nil then e = string.len(text) + 1 end
		local line = string.sub(text, pos, e - 1)
		pos = e + 1
		if line ~= "" then
			local f = splitTab(line)
			table.insert(T.List, { id = f[1] or "", name = f[2] or "" })
		end
	end
	T.Total = total
	T.Page = 0
	T.Ready = true
	game:builderTitleFillList()
end

function game:builderTitleFilterChanged()
	game.BuilderTitles.Filter = trim(bgetInput("p_npc:e_tfind"))
	game:builderTitleSearch()
end

function game:builderTitlePage(delta)
	local T = game.BuilderTitles
	T.Page = T.Page + delta
	game:builderTitleFillList()
end

function game:builderTitlePick(i)
	local T = game.BuilderTitles
	local it = T.List[T.Page * TITLE_ROWS + i + 1]
	if it ~= nil then bsetInput("p_npc:e_title", it.id) end
end

-- true if the id is a title of the client (or the client has no title list to check with)
local function titleKnown(id)
	local text, total = builderTitleList("", 100000)
	if total == 0 then return true end
	local low = string.lower(id)
	local pos = 1
	while pos <= string.len(text) do
		local e = string.find(text, NL, pos, true)
		if e == nil then e = string.len(text) + 1 end
		local line = string.sub(text, pos, e - 1)
		pos = e + 1
		local f = splitTab(line)
		if string.lower(f[1] or "") == low then return true end
	end
	return false
end

function game:builderTitleSet()
	if not requireBot() then return end
	local id = trim(bgetInput("p_npc:e_title"))
	if id == "" then status(i18n.get("uiBuilderEmptyField")) return end
	if string.match(id, "^[%w_]+$") == nil then status("A title id has letters, digits and _ only") return end
	if not titleKnown(id) then status("Unknown title id " .. id .. ": pick one from the list") return end
	adminCmd("builderTitle", game.Builder.Bot.alias, id)
end

function game:builderTitleNone()
	if not requireBot() then return end
	adminCmd("builderTitle", game.Builder.Bot.alias, "none")
end

function game:builderChangeSheet()
	if not requireBot() then return end
	local sheet = trim(bgetInput("p_npc:e_sheet"))
	if sheet == "" then status(i18n.get("uiBuilderEmptyField")) return end
	adminCmd("builderSheet", game.Builder.Bot.alias, sheet)
end

------------------------------------------------------------------------------------------------------------
-- Training section of the NPC tab: the selected NPC (a builder one or one of an original file) loops a training action with a
-- partner (equipment entries TRAIN and RI, the AIS reads them). The server (builderLook train= traintarget= hand=) checks the
-- partner and puts the item of the action in the hand; the "look" line of its answer says what the NPC does now.
-- Pick partner arms the next click on an NPC or object of the world (C++ builderpickpartner); builderTrainPicked then asks the
-- server (builderTrainPartner) to use it: the server knows the full name of the bot.

-- key: the action of the server, label: what the drop-down shows, hand: the item of the hand by default, partner: 0 none, 1 optional, 2 needed
local TRAIN_ACTIONS =
{
	{ key = "",          label = "none",          hand = "",              partner = 0 },
	{ key = "melee",     label = "fight",         hand = "icfm1ss.sitem", partner = 2 },
	{ key = "cast_off",  label = "attack spell",  hand = "icfm2ms.sitem", partner = 2 },
	{ key = "cast_heal", label = "heal",          hand = "icfm2ms.sitem", partner = 1 },
	{ key = "craft",     label = "craft",         hand = "itarmor.sitem", partner = 0 },
	{ key = "repair",    label = "repair",        hand = "ittool.sitem",  partner = 0 },
	{ key = "forage",    label = "forage",        hand = "itforage.sitem", partner = 1 },
}

local trainFilling = false   -- the drop-down is being set by the code: its change does nothing

local function trainActionIndex(key)
	for i, a in ipairs(TRAIN_ACTIONS) do
		if a.key == key then return i end
	end
	return 1
end

-- the action chosen in the drop-down
local function trainSelected()
	local cb = bui("p_npc:a_train")
	local i = (cb ~= nil and cb.selection or 0) + 1
	return TRAIN_ACTIONS[i] or TRAIN_ACTIONS[1]
end

function game:builderTrainFillCombo()
	local cb = bui("p_npc:a_train")
	if cb == nil or cb:getNumTexts() == #TRAIN_ACTIONS then return end
	trainFilling = true
	cb:resetTexts()
	for _, a in ipairs(TRAIN_ACTIONS) do cb:addText(a.label) end
	cb.selection = 0
	trainFilling = false
end

-- the section shows the training of the selected NPC (the warning: its partner is missing)
function game:builderTrainRefresh()
	local b = game.Builder
	game:builderTrainFillCombo()
	local look = b.BotLook
	trainFilling = true
	local cb = bui("p_npc:a_train")
	local idx = 1
	if b.Bot ~= nil and look ~= nil then idx = trainActionIndex(look.train) end
	if cb ~= nil then cb.selection = idx - 1 end
	trainFilling = false
	local def = TRAIN_ACTIONS[idx]
	bshow("p_npc:c_tsilent", def.key ~= "")
	bshow("p_npc:c_tsilent:tick", b.Bot ~= nil and look ~= nil and look.train ~= "" and look.silent == true)
	if b.Bot ~= nil and look ~= nil and look.train ~= "" then
		bsetInput("p_npc:e_tpartner", look.traintarget)
		bsetInput("p_npc:e_thand", look.hand ~= "" and look.hand or def.hand)
		local missing = (not look.targetok) and (def.partner == 2 or look.traintarget ~= "")
		if missing and look.traintarget == "" then
			bsetText("p_npc:t_twarn", "Partner not found: " .. def.label .. " needs a partner, pick one")
		elseif missing then
			bsetText("p_npc:t_twarn", "Partner not found: no bot named " .. look.traintarget .. " in its file or within 30 m")
		else
			bsetText("p_npc:t_twarn", "")
		end
	else
		bsetInput("p_npc:e_tpartner", "")
		bsetInput("p_npc:e_thand", def.hand)
		bsetText("p_npc:t_twarn", "")
	end
end

-- another action: its default item is put in the hand field, and a partner it does not take is cleared
function game:builderTrainActionChanged()
	if trainFilling then return end
	local def = trainSelected()
	bsetInput("p_npc:e_thand", def.hand)
	bshow("p_npc:c_tsilent", def.key ~= "")
	if def.partner == 0 then bsetInput("p_npc:e_tpartner", "") end
	bsetText("p_npc:t_twarn", "")
end

-- the training of the dialog: nil (the reason is shown) if it cannot be sent
local function trainArgs()
	local def = trainSelected()
	local partner = trim(bgetInput("p_npc:e_tpartner"))
	if def.partner == 0 then partner = "" end
	if def.key ~= "" and def.partner == 2 and partner == "" then
		bsetText("p_npc:t_twarn", "Partner not found: " .. def.label .. " needs a partner, pick one")
		status("Pick a partner for " .. def.label)
		return nil
	end
	return def, partner
end

function game:builderTrainApply()
	if not requireBot() then return end
	local def, partner = trainArgs()
	if def == nil then return end
	if def.key == "" then
		adminCmd("builderLook", game.Builder.Bot.alias, "train=")
		return
	end
	adminCmd("builderLook", game.Builder.Bot.alias, "train=" .. def.key, "traintarget=" .. partner, "hand=" .. trim(bgetInput("p_npc:e_thand")))
end

-- the Silent tick (no spell/weapon sounds): saved at once for the training the NPC has now (the server keeps it when the training changes)
function game:builderTrainSilentToggle()
	if not requireBot() then return end
	local look = game.Builder.BotLook
	if look == nil or look.train == "" or trainSelected().key == "" then status("Apply a training first") return end
	adminCmd("builderLook", game.Builder.Bot.alias, "trainsilent=" .. (look.silent and "0" or "1"))
end

-- arm the click on the partner (Escape or a right click cancels)
function game:builderTrainPick()
	if not requireBot() then return end
	local def = trainSelected()
	if def.key == "" then status("Choose a training action first") return end
	if def.partner == 0 then status(def.label .. " takes no partner") return end
	if game.Builder.Bot.locked then status("Locked: unlock it first") return end
	runCommand("builderpickpartner")
	status("Click the partner in the world (Escape cancels)")
end

-- called by the client (commands.cpp) when the click of Pick partner hit an NPC or object: the server turns it into its name
function game:builderTrainPicked(row, x, y, z)
	local b = game.Builder
	if b.Bot == nil then return end
	local def = trainSelected()
	if def.key == "" or def.partner == 0 then return end
	adminCmd("builderTrainPartner", b.Bot.alias, string.format("%d", row), string.format("%.3f", x), string.format("%.3f", y), string.format("%.3f", z),
		"train=" .. def.key, "hand=" .. trim(bgetInput("p_npc:e_thand")))
end

-- arm the click that moves the NPC (/buildermove)
function game:builderMove()
	if not requireBot() then return end
	if game.Builder.Bot.locked then status("Locked: unlock it first") return end
	runCommand("buildermove", game.Builder.Bot.alias)
end

-- the first click asks for a confirmation, the second one deletes
function game:builderDelete()
	if not requireBot() then return end
	if game.Builder.Bot.locked then status("Locked: unlock it first") return end
	game.Builder.PendingDelete = true
	bshow("p_npc:confirm_delete", true)
	status(string.format(i18n.get("uiBuilderConfirmDeleteMsg"), game.Builder.Bot.name))
end

function game:builderConfirmDelete()
	local b = game.Builder
	bshow("p_npc:confirm_delete", false)
	if not b.PendingDelete or b.Bot == nil then return end
	b.PendingDelete = false
	adminCmd("builderDelete", b.Bot.alias)
end

-- lock or unlock the selected bot: a locked one is refused every change (builder_locks.txt, on the server)
function game:builderToggleLock()
	if not requireBot() then return end
	local bot = game.Builder.Bot
	adminCmd(bot.locked and "builderUnlock" or "builderLock", "bot", bot.alias)
end

-- arm the click that places a new NPC (/builderclick); with a saved look chosen in the "Look" combo, the NPC gets that look
function game:builderPlace()
	local sheet = trim(bgetInput("p_npc:e_psheet"))
	local name = trim(bgetInput("p_npc:e_pname"))
	local look = game:builderSavedComboLook()
	if look ~= nil then
		if sheet == "" then sheet = look.sheet end
		if name == "" then name = look.name end
		game:builderLookPlaceCmd(name, sheet, look.vpa, look.vpb, look.vpc, look.mode, nil)
		return
	end
	if sheet == "" then status(i18n.get("uiBuilderEmptyField")) return end
	if name == "" then name = sheet end
	runCommand("builderclick", sheet, name)
end

------------------------------------------------------------------------------------------------------------
-- shop editor

local function comboSel(path)
	local c = bui(path)
	if c == nil then return 0 end
	return c.selection
end

local function chatAdd(text)
	adminCmd("builderChat", game.Builder.Bot.alias, "add", text)
end

-- the index of the first chat parameter of a list that starts with a prefix (lower case), nil if none
local function findChat(kind, prefix)
	for _, e in ipairs(game.Builder.Lists[kind]) do
		if string.lower(string.sub(trim(e.text), 1, string.len(prefix))) == prefix then return e.idx end
	end
	return nil
end

-- "Sells a standard range": shop:<goods>[:<level>]
function game:builderShopAddSells()
	if not requireBot() then return end
	local race = BLD_RACES[comboSel("p_shop:s_race") + 1]
	local goods = BLD_GOODS[comboSel("p_shop:s_goods") + 1]
	local level = BLD_LEVELS[comboSel("p_shop:s_level") + 1]
	if race == nil or goods == nil or level == nil then return end
	local alias
	if race.key == "" then
		alias = goods.any
		if alias == nil then status(i18n.get("uiBuilderShopNeedRace")) return end
	else
		if goods.race == nil then status(i18n.get("uiBuilderShopAnyRaceOnly")) return end
		alias = string.format(goods.race, race.key)
	end
	local text = "shop:" .. alias
	if not goods.nolevel and level.alias ~= "" then text = text .. ":" .. level.alias end
	chatAdd(text)
end

function game:builderShopAddGuild()
	if not requireBot() then return end
	if findChat("shops", "shop:guild_creator") ~= nil then status(i18n.get("uiBuilderAlreadyThere")) return end
	chatAdd("shop:guild_creator")
end

-- op:altar:<kami|karavan>[:neutral][:<fame %>]
function game:builderShopAddAltar()
	if not requireBot() then return end
	local text = "op:altar:" .. (comboSel("p_shop:al_faction") == 0 and "kami" or "karavan")
	if comboSel("p_shop:al_neutral") == 1 then text = text .. ":neutral" end
	local fame = trim(bgetInput("p_shop:al_fame"))
	if fame ~= "" then
		local n = tonumber(fame)
		if n == nil or n < 0 or n > 100 then status(i18n.get("uiBuilderBadFame")) return end
		text = text .. ":" .. fame
	end
	chatAdd(text)
	bsetInput("p_shop:al_fame", "")
end

-- op:PriceFactor:<number>: replaces the one the NPC has
function game:builderShopSetPrice()
	if not requireBot() then return end
	local v = trim(bgetInput("p_shop:pf_val"))
	local n = tonumber(v)
	if n == nil or n <= 0 then status(i18n.get("uiBuilderBadNumber")) return end
	local text = "op:PriceFactor:" .. v
	local idx = findChat("ops", "op:pricefactor")
	if idx ~= nil then
		adminCmd("builderChat", game.Builder.Bot.alias, "set", tostring(idx), text)
	else
		chatAdd(text)
	end
end

-- op:buy:<item sheet>:<factor>
function game:builderShopAddBuys()
	if not requireBot() then return end
	local sheet = trim(bgetInput("p_shop:b_sheet"))
	sheet = string.gsub(sheet, "%.sitem$", "")
	if sheet == "" then status(i18n.get("uiBuilderNeedItem")) return end
	local factor = trim(bgetInput("p_shop:b_factor"))
	local n = tonumber(factor)
	if n == nil or n < 0 then status(i18n.get("uiBuilderBadNumber")) return end
	chatAdd("op:buy:" .. sheet .. ":" .. factor)
	bsetInput("p_shop:b_sheet", "")
end

-- any chat parameter, as typed
function game:builderShopAddAdvanced()
	if not requireBot() then return end
	local value = trim(bgetInput("p_shop:adv_text"))
	if value == "" then status(i18n.get("uiBuilderEmptyField")) return end
	chatAdd(value)
	bsetInput("p_shop:adv_text", "")
end

-- remove the k-th entry (1 based) of a list of chat parameters
function game:builderChatRemove(kind, k)
	if not requireBot() then return end
	local entry = game.Builder.Lists[kind][k]
	if entry == nil then return end
	adminCmd("builderChat", game.Builder.Bot.alias, "del", tostring(entry.idx))
end

-- item:<sheet> <quality> [price] [faction] [faction points] from the fields; nil and a message if they are not valid
-- the pay choice of an item: index in BLD_PAY (1 based) and amount, from its price fields
local function itemPayOf(it)
	local f = string.lower(it.faction or "")
	if f ~= "" and f ~= "none" then
		for i = 1, #BLD_PAY do
			if BLD_PAY[i].faction == f then return i, it.points end
		end
	end
	if it.price ~= "" and it.price ~= "-1" then return 2, it.price end
	return 1, ""
end

-- the name of an item sheet ("ickamss_ep2_1" -> "Kamist Shield"), the sheet itself if it has none
itemName = function(sheet)
	local s = sheet
	if not string.find(s, "%.sitem$") then s = s .. ".sitem" end
	local ok, _, _, _, _, name = pcall(builderItemInfo, s)
	if ok and name ~= nil and name ~= "" then return name end
	return sheet
end

-- one line of the items for sale list
itemLine = function(it)
	local pay, amount = itemPayOf(it)
	local price
	if pay == 1 then
		price = i18n.get("uiBuilderPayStandardShort")
	elseif pay == 2 then
		price = string.format(i18n.get("uiBuilderPriceDappers"), amount)
	else
		price = string.format(i18n.get("uiBuilderPricePoints"), amount, i18n.get(BLD_PAY[pay].label))
	end
	return itemName(it.sheet) .. "   Q" .. it.q .. "   " .. price
end

-- the chat parameter of the form: item:<sheet> <quality> [<dappers> | -1 <faction> <points>], nil (and a status) if wrong
local function formItemText()
	local sheet = trim(bgetInput("p_items:a_sheet"))
	sheet = string.gsub(sheet, "%.sitem$", "")
	local q = trim(bgetInput("p_items:a_q"))
	local amount = trim(bgetInput("p_items:a_amount"))
	local cp = bui("p_items:a_pay")
	local pay = BLD_PAY[(cp ~= nil and cp.selection or 0) + 1] or BLD_PAY[1]
	if sheet == "" then status(i18n.get("uiBuilderNeedItem")) return nil end
	if tonumber(q) == nil or tonumber(q) < 1 then status(i18n.get("uiBuilderNeedQuality")) return nil end
	local text = "item:" .. sheet .. " " .. q
	if pay.dappers or pay.faction ~= nil then
		if tonumber(amount) == nil or tonumber(amount) < 0 then status(i18n.get("uiBuilderNeedAmount")) return nil end
		if pay.dappers then
			text = text .. " " .. amount
		else
			text = text .. " -1 " .. pay.faction .. " " .. amount
		end
	end
	return text
end

-- the form is in "add" mode, or in "change" mode for the item loaded with Edit (EditIdx: its chat parameter index)
local function itemFormMode(editIdx)
	game.Builder.EditIdx = editIdx
	bshow("p_items:add", editIdx == nil)
	bshow("p_items:save", editIdx ~= nil)
	bshow("p_items:new", editIdx ~= nil)
	if editIdx ~= nil then
		bsetText("p_items:t_add", i18n.get("uiBuilderChangeItem"))
	else
		bsetText("p_items:t_add", i18n.get("uiBuilderAddItem"))
	end
end

-- the amount field is only for a price that is not the standard one
function game:builderItemPayChanged()
	local cp = bui("p_items:a_pay")
	local std = cp == nil or cp.selection == 0
	bshow("p_items:a_amount", not std)
	bshow("p_items:l_aamount", not std)
end

function game:builderItemAdd()
	if not requireBot() then return end
	local text = formItemText()
	if text == nil then return end
	adminCmd("builderChat", game.Builder.Bot.alias, "add", text)
end

-- Edit on row k: the item goes in the form, Save changes replaces it
function game:builderItemEdit(k)
	local entry = game.Builder.Lists.items[k]
	if entry == nil then return end
	local it = parseItem(entry.text)
	local pay, amount = itemPayOf(it)
	bsetInput("p_items:a_sheet", it.sheet)
	bsetInput("p_items:a_q", it.q)
	bsetInput("p_items:a_amount", amount or "")
	local cp = bui("p_items:a_pay")
	if cp ~= nil then cp.selection = pay - 1 end
	game:builderItemPayChanged()
	itemFormMode(entry.idx)
end

function game:builderItemSave()
	if not requireBot() or game.Builder.EditIdx == nil then return end
	local text = formItemText()
	if text == nil then return end
	adminCmd("builderChat", game.Builder.Bot.alias, "set", tostring(game.Builder.EditIdx), text)
	itemFormMode(nil)
end

-- back to adding a new item (the fields are kept, to add a similar one)
function game:builderItemNew()
	itemFormMode(nil)
end

------------------------------------------------------------------------------------------------------------
-- Look tab: customise the look of an NPC with a 3D preview.
--
-- The preview is a character3d (builder.xml, p_look:scene:char) that reads the UI database branch BRANCH, like the character
-- creation does (PEOPLE, VPA:*, VPB:*, VPC:* sub fields): every control of the tab only writes these leaves and the
-- preview follows by itself. The server wants the three 64 bit visual properties as decimal numbers, which a Lua number
-- cannot hold: builderLookPack(BRANCH) (C++, lua_ihm_ryzom.cpp) builds the exact decimal strings from the leaves and
-- builderLookUnpack() writes the leaves from such strings. Hand items are the WEAPONRIGHTHAND / WEAPONLEFTHAND leaves, so
-- ri= / li= are never sent (the server ignores them as soon as vpa/vpb/vpc are set).
-- The items offered for a slot come from builderLookItems(kind, people, male), "<model index>TAB<item sheet>TAB<sheet id>"
-- lines built from the sheet manager (the model index is the index of the visual slot: what the VPA/VPB leaves hold).
------------------------------------------------------------------------------------------------------------

local LOOK_BRANCH = "UI:TEMP:BUILDER:LOOK"
local LOOK_ICONS = "UI:TEMP:BUILDER:ICON"
local LOOK_COLS = 6
local LOOK_ROWS = 4
local LOOK_PER_PAGE = LOOK_COLS * LOOK_ROWS

-- The base creature sheet of a race (0 fyros, 1 matis, 2 tryker, 3 zorai) and sex: the r2_editor NPC sheets, whose
-- visual properties come from the server as they are.
local LOOK_BASE_SHEETS =
{
	[0] = { male = "basic_fyros_male", female = "basic_fyros_female" },
	[1] = { male = "basic_matis_male", female = "basic_matis_female" },
	[2] = { male = "basic_tryker_male", female = "basic_tryker_female" },
	[3] = { male = "basic_zorai_male", female = "basic_zorai_female" }
}

local LOOK_MODE_KEYS = { [""] = "uiBuilderLookStand", SIT = "uiBuilderLookSit", REST = "uiBuilderLookRest" }
local LOOK_RACE_KEYS = { [0] = "uiBuilderLookFyros", [1] = "uiBuilderLookMatis", [2] = "uiBuilderLookTryker", [3] = "uiBuilderLookZorai" }

-- the worn slots: the leaves of the model and of the colour (nil: no colour), the number of colours
local LOOK_SLOTS =
{
	hair  = { model = "VPA:HATMODEL", color = "VPA:HATCOLOR", ncolor = 6 },
	hat   = { model = "VPA:HATMODEL", color = "VPA:HATCOLOR", ncolor = 8 },
	chest = { model = "VPA:JACKETMODEL", color = "VPA:JACKETCOLOR", ncolor = 8 },
	arms  = { model = "VPA:ARMMODEL", color = "VPA:ARMCOLOR", ncolor = 8 },
	hands = { model = "VPB:HANDSMODEL", color = "VPB:HANDSCOLOR", ncolor = 8 },
	legs  = { model = "VPA:TROUSERMODEL", color = "VPA:TROUSERCOLOR", ncolor = 8 },
	feet  = { model = "VPB:FEETMODEL", color = "VPB:FEETCOLOR", ncolor = 8 },
	right = { model = "VPA:WEAPONRIGHTHAND", color = nil, ncolor = 0 },
	left  = { model = "VPA:WEAPONLEFTHAND", color = nil, ncolor = 0 }
}

-- the face and body steppers, in the order of the rows q0..q14 of builder.xml: leaf, maximum (the ranges of the character
-- creation), label (uxt key, with the number n for the face features)
local LOOK_PARAMS =
{
	{ key = "VPC:MORPHTARGET1", max = 6, label = "uiBuilderLookFaceS", n = 1 },
	{ key = "VPC:MORPHTARGET2", max = 6, label = "uiBuilderLookFaceS", n = 2 },
	{ key = "VPC:MORPHTARGET3", max = 6, label = "uiBuilderLookFaceS", n = 3 },
	{ key = "VPC:MORPHTARGET4", max = 6, label = "uiBuilderLookFaceS", n = 4 },
	{ key = "VPC:MORPHTARGET5", max = 6, label = "uiBuilderLookFaceS", n = 5 },
	{ key = "VPC:MORPHTARGET6", max = 6, label = "uiBuilderLookFaceS", n = 6 },
	{ key = "VPC:MORPHTARGET7", max = 6, label = "uiBuilderLookFaceS", n = 7 },
	{ key = "VPC:MORPHTARGET8", max = 6, label = "uiBuilderLookFaceS", n = 8 },
	{ key = "VPC:CHARACTERHEIGHT", max = 14, label = "uiBuilderLookHeight" },
	{ key = "VPC:TORSOWIDTH", max = 14, label = "uiBuilderLookTorsoS" },
	{ key = "VPC:ARMSWIDTH", max = 14, label = "uiBuilderLookArmsWS" },
	{ key = "VPC:LEGSWIDTH", max = 14, label = "uiBuilderLookLegsWS" },
	{ key = "VPC:BREASTSIZE", max = 14, label = "uiBuilderLookBreastS" },
	{ key = "VPC:EYESCOLOR", max = 6, label = "uiBuilderLookEyesS" },
	{ key = "VPC:TATTOO", max = 31, label = "uiBuilderLookTattoo" }
}

game.BuilderLook =
{
	Ready = false,
	People = 0,
	Male = true,
	Slot = "hair",
	Page = 0,
	Rot = 0,
	Mode = "",    -- the posture of the NPC: "" (standing), "SIT" or "REST"
	Items = {}    -- the items of a slot for a race and sex, built once: ["kind:people:sex"] = { { index, sheet, id }, ... }
}

local function lget(key)
	return getDbProp(LOOK_BRANCH .. ":" .. key)
end

local function lset(key, value)
	setDbProp(LOOK_BRANCH .. ":" .. key, value)
end

local function lookSexNumber()
	if game.BuilderLook.Male then return 1 end
	return 0
end

local function lookBaseSheet()
	local L = game.BuilderLook
	local t = LOOK_BASE_SHEETS[L.People] or LOOK_BASE_SHEETS[0]
	if L.Male then return t.male end
	return t.female
end

-- the items of a slot kind for the current race and sex
local function lookItems(kind)
	local L = game.BuilderLook
	local ck = kind .. ":" .. tostring(L.People) .. ":" .. tostring(lookSexNumber())
	local list = L.Items[ck]
	if list == nil then
		list = {}
		local text = builderLookItems(kind, L.People, lookSexNumber())
		local pos = 1
		while pos <= string.len(text) do
			local e = string.find(text, NL, pos, true)
			if e == nil then e = string.len(text) + 1 end
			local line = string.sub(text, pos, e - 1)
			pos = e + 1
			if line ~= "" then
				local f = splitTab(line)
				table.insert(list, { index = tonumber(f[1]) or 0, sheet = f[2] or "", id = tonumber(f[3]) or 0,
					origin = f[4] or "", weight = f[5] or "", quality = tonumber(f[6]) or 0 })
			end
		end
		L.Items[ck] = list
	end
	return list
end

-- the filters of the grid (not for the hair): origin, armour weight, quality; index 0 of each is "all"
local LOOK_FILTER_ORIGINS = { "", "fyros", "matis", "tryker", "zorai", "common" }
local LOOK_FILTER_WEIGHTS = { "", "light", "medium", "heavy" }
local LOOK_FILTER_QUALITIES = { -1, 0, 1, 2 }

local function lookFilterValue(id, values)
	local cb = bui("p_look:" .. id)
	if cb == nil then return values[1] end
	return values[cb.selection + 1] or values[1]
end

-- the items of the slot that pass the filters
local function lookShownItems(kind)
	local items = lookItems(kind)
	if kind == "hair" then return items end
	local origin = lookFilterValue("f_origin", LOOK_FILTER_ORIGINS)
	local weight = lookFilterValue("f_weight", LOOK_FILTER_WEIGHTS)
	local quality = lookFilterValue("f_quality", LOOK_FILTER_QUALITIES)
	if origin == "" and weight == "" and quality < 0 then return items end
	local out = {}
	for i = 1, #items do
		local it = items[i]
		local ok = true
		if origin == "common" then
			-- common: everything that is not one of the four nations
			ok = it.origin ~= "fyros" and it.origin ~= "matis" and it.origin ~= "tryker" and it.origin ~= "zorai"
		elseif origin ~= "" then
			ok = it.origin == origin
		end
		if ok and weight ~= "" then ok = it.weight == weight end
		if ok and quality >= 0 then ok = it.quality == quality end
		if ok then table.insert(out, it) end
	end
	return out
end

-- a filter changed: back to the first page
function game:builderLookFilter()
	game.BuilderLook.Page = 0
	game:builderLookFillGrid()
end

-- the texts of the filter combos, once
function game:builderLookInitFilters()
	local L = game.BuilderLook
	local co, cw, cq = bui("p_look:f_origin"), bui("p_look:f_weight"), bui("p_look:f_quality")
	if co == nil or cw == nil or cq == nil then return end
	if co:getNumTexts() > 0 then return end
	co:resetTexts()
	for _, k in ipairs({ "uiBuilderLookAllRaces", "uiBuilderLookFyros", "uiBuilderLookMatis", "uiBuilderLookTryker", "uiBuilderLookZorai", "uiBuilderLookCommon" }) do co:addText(i18n.get(k)) end
	co.selection = 0
	cw:resetTexts()
	for _, k in ipairs({ "uiBuilderLookAllTypes", "uiBuilderLookLight", "uiBuilderLookMedium", "uiBuilderLookHeavy" }) do cw:addText(i18n.get(k)) end
	cw.selection = 0
	cq:resetTexts()
	for _, k in ipairs({ "uiBuilderLookAllQualities", "uiBuilderLookLow", "uiBuilderLookMediumQ", "uiBuilderLookHigh" }) do cq:addText(i18n.get(k)) end
	cq.selection = 0
end

local function lookClamp(v, lo, hi)
	if v < lo then return lo end
	if v > hi then return hi end
	return v
end

-- the page of the grid and the icons
function game:builderLookFillGrid()
	local L = game.BuilderLook
	game:builderLookInitFilters()
	local items = lookShownItems(L.Slot)
	local pages = math.max(1, math.ceil(#items / LOOK_PER_PAGE))
	L.Page = lookClamp(L.Page, 0, pages - 1)
	for i = 0, LOOK_PER_PAGE - 1 do
		local it = items[L.Page * LOOK_PER_PAGE + i + 1]
		if it ~= nil then
			setDbProp64(LOOK_ICONS .. ":" .. tostring(i) .. ":SHEET", it.id)
			bshow("p_look:g" .. tostring(i), true)
			-- the sheet name for the items that have no icon (the "?" ones)
			local g = bui("p_look:g" .. tostring(i))
			if g ~= nil then pcall(function() g.tooltip = it.sheet end) end
		else
			bshow("p_look:g" .. tostring(i), false)
		end
	end
	bsetText("p_look:page", string.format(i18n.get("uiBuilderLookPage"), L.Page + 1, pages))
end

-- the texts of the tab (race and sex, steppers, current model)
function game:builderLookRefresh()
	local L = game.BuilderLook
	local sexKey = "uiBuilderLookFemale"
	if L.Male then sexKey = "uiBuilderLookMale" end
	bsetText("p_look:who", i18n.get(LOOK_RACE_KEYS[L.People] or LOOK_RACE_KEYS[0]) .. " / " .. i18n.get(sexKey))
	-- the chosen worn slot is framed
	for s, _ in pairs(LOOK_SLOTS) do
		bshow("p_look:s_" .. s .. "_sel", s == L.Slot)
	end

	for i = 1, #LOOK_PARAMS do
		local p = LOOK_PARAMS[i]
		local label = i18n.get(p.label)
		if p.n ~= nil then label = string.format(label, p.n) end
		bsetText("p_look:q" .. tostring(i - 1) .. "_l", label)
		bsetText("p_look:q" .. tostring(i - 1) .. "_v", tostring(lget(p.key)))
	end

	local slot = LOOK_SLOTS[L.Slot]
	local model = lget(slot.model)
	local name = ""
	local items = lookItems(L.Slot)
	for i = 1, #items do
		if items[i].index == model then name = items[i].sheet break end
	end
	local text = string.format(i18n.get("uiBuilderLookModel"), model)
	if name ~= "" then text = text .. "  " .. name end
	if slot.color ~= nil then text = text .. "  (" .. tostring(lget(slot.color) + 1) .. ")" end
	bsetText("p_look:cur", text)
	for i = 0, 7 do
		bshow("p_look:c" .. tostring(i), i < slot.ncolor)
	end
	bshow("p_look:l_colour", slot.ncolor > 0)
	bsetText("p_look:l_posture", i18n.get("uiBuilderLookPosture") .. ": " .. i18n.get(LOOK_MODE_KEYS[L.Mode] or LOOK_MODE_KEYS[""]))
end

-- the posture of the NPC, sent with Place new and Apply ("" standing, "SIT", "REST": the idle postures of the humanoid animations)
function game:builderLookMode(mode)
	if LOOK_MODE_KEYS[mode] == nil then return end
	game.BuilderLook.Mode = mode
	game:builderLookRefresh()
end

-- the leaves of a new NPC of the race and sex: nothing worn, the first hair of the race, middle face and body
function game:builderLookDefaults()
	local L = game.BuilderLook
	lset("PEOPLE", L.People)
	lset("VPA:SEX", lookSexNumber() == 1 and 0 or 1)
	local zero = { "VPA:JACKETMODEL", "VPA:JACKETCOLOR", "VPA:TROUSERMODEL", "VPA:TROUSERCOLOR", "VPA:WEAPONRIGHTHAND", "VPA:WEAPONLEFTHAND",
		"VPA:ARMMODEL", "VPA:ARMCOLOR", "VPA:HATMODEL", "VPA:HATCOLOR", "VPB:NAME", "VPB:HANDSMODEL", "VPB:HANDSCOLOR", "VPB:FEETMODEL",
		"VPB:FEETCOLOR", "VPC:EYESCOLOR", "VPC:TATTOO" }
	for i = 1, #zero do lset(zero[i], 0) end
	for i = 1, 8 do lset("VPC:MORPHTARGET" .. tostring(i), 4) end
	local mid = { "VPC:CHARACTERHEIGHT", "VPC:TORSOWIDTH", "VPC:ARMSWIDTH", "VPC:LEGSWIDTH", "VPC:BREASTSIZE" }
	for i = 1, #mid do lset(mid[i], 7) end
	local hair = lookItems("hair")
	if hair[1] ~= nil then lset("VPA:HATMODEL", hair[1].index) end
end

local function lookPreviewObject(id)
	return bui("p_look:scene:" .. id)
end

-- body view or face view of the preview camera
function game:builderLookCamera(view)
	local cam = lookPreviewObject("cam")
	local char = lookPreviewObject("char")
	if cam == nil then return end
	if view == "face" and char ~= nil then
		local z = char.headz + 0.11
		cam.posy = -5
		cam.posz = z
		cam.tgtz = z
	else
		cam.posy = -22
		cam.posz = -0.85
		cam.tgtz = -0.85
	end
end

-- turn the character of the preview (degrees)
function game:builderLookRotate(delta)
	local L = game.BuilderLook
	L.Rot = (L.Rot + delta + 360) % 360
	local char = lookPreviewObject("char")
	if char ~= nil then char.rotz = L.Rot end
end

-- the first use of the tab: the leaves get their defaults
local function lookEnsureReady()
	local L = game.BuilderLook
	if not L.Ready then
		L.Ready = true
		game:builderLookDefaults()
		game:builderLookCamera("body")
	end
end

-- the tab is shown: the first time the leaves get their defaults
function game:builderLookShow()
	lookEnsureReady()
	game:builderLookFillGrid()
	game:builderLookRefresh()
end

function game:builderLookSlot(slot)
	local L = game.BuilderLook
	if LOOK_SLOTS[slot] == nil then return end
	L.Slot = slot
	L.Page = 0
	game:builderLookFillGrid()
	game:builderLookRefresh()
end

function game:builderLookPage(delta)
	local L = game.BuilderLook
	L.Page = L.Page + delta
	game:builderLookFillGrid()
end

-- a click on the icon i of the grid: wear it
function game:builderLookPick(i)
	local L = game.BuilderLook
	local it = lookShownItems(L.Slot)[L.Page * LOOK_PER_PAGE + i + 1]
	if it == nil then return end
	lset(LOOK_SLOTS[L.Slot].model, it.index)
	game:builderLookRefresh()
end

-- take the item of the slot off
function game:builderLookNone()
	local L = game.BuilderLook
	lset(LOOK_SLOTS[L.Slot].model, 0)
	game:builderLookRefresh()
end

function game:builderLookColor(c)
	local slot = LOOK_SLOTS[game.BuilderLook.Slot]
	if slot.color == nil then return end
	lset(slot.color, lookClamp(c, 0, slot.ncolor - 1))
	game:builderLookRefresh()
end

function game:builderLookStep(row, delta)
	local p = LOOK_PARAMS[row + 1]
	if p == nil then return end
	lset(p.key, lookClamp(lget(p.key) + delta, 0, p.max))
	bsetText("p_look:q" .. tostring(row) .. "_v", tostring(lget(p.key)))
end

-- a new race: its hair, the other leaves are kept
function game:builderLookRace(people)
	local L = game.BuilderLook
	L.People = people
	lset("PEOPLE", people)
	local hair = lookItems("hair")
	if hair[1] ~= nil then lset("VPA:HATMODEL", hair[1].index) else lset("VPA:HATMODEL", 0) end
	game:builderLookFillGrid()
	game:builderLookRefresh()
end

function game:builderLookSex(male)
	local L = game.BuilderLook
	L.Male = male
	lset("VPA:SEX", male and 0 or 1)
	game:builderLookFillGrid()
	game:builderLookRefresh()
end

-- a random name of the race, from the generators of the character creation (names_*.lua, loaded by builder.xml)
function game:builderLookRandomName()
	local L = game.BuilderLook
	local name = nil
	if L.People == 0 and fyrosFirstNames ~= nil then
		name = fyrosFirstNames[math.random(#fyrosFirstNames)]
	elseif L.People == 1 then
		if L.Male and matisMaleFirstNames ~= nil then
			name = matisMaleFirstNames[math.random(#matisMaleFirstNames)]
		elseif matisFemaleFirstNames ~= nil then
			name = matisFemaleFirstNames[math.random(#matisFemaleFirstNames)]
		end
	elseif L.People == 2 and trykerFirstNames ~= nil then
		name = trykerFirstNames[math.random(#trykerFirstNames)]
	elseif L.People == 3 and zoraiFirstNamesOne ~= nil and zoraiFirstNamesTwo ~= nil then
		name = zoraiFirstNamesOne[math.random(#zoraiFirstNamesOne)] .. "-" .. zoraiFirstNamesTwo[math.random(#zoraiFirstNamesTwo)]
	end
	if name == nil then status(i18n.get("uiBuilderLookNoNames")) return end
	bsetInput("p_look:e_lname", name)
end

-- the heading of a placement in degrees (empty: the NPC faces the player)
function game:builderLookHeadingStep(delta)
	local v = tonumber(trim(bgetInput("p_look:e_heading"))) or 0
	v = (v + delta + 360) % 360
	bsetInput("p_look:e_heading", string.format("%.0f", v))
end

-- turn the selected NPC where it stands (builderMove with its own position)
function game:builderLookApplyHeading()
	if not requireBot() then return end
	local deg = tonumber(trim(bgetInput("p_look:e_heading")))
	if deg == nil then status(i18n.get("uiBuilderBadNumber")) return end
	local bot = game.Builder.Bot
	adminCmd("builderMove", bot.alias, string.format("%.3f", bot.x), string.format("%.3f", bot.y), string.format("%.3f", bot.z), string.format("%.4f", deg * math.pi / 180))
end

-- arm the click that places a new NPC with a look (/builderclick): sheet, name, visual properties, posture, heading (nil: none)
function game:builderLookPlaceCmd(name, sheet, vpa, vpb, vpc, mode, heading)
	local args = { sheet, name, "vpa=" .. vpa, "vpb=" .. vpb, "vpc=" .. vpc }
	if mode ~= nil and mode ~= "" then args[#args + 1] = "mode=" .. mode end
	if heading ~= nil then args[#args + 1] = "heading=" .. tostring(heading) end
	runCommand("builderclick", (table.unpack or unpack)(args))
end

-- give a look to the selected NPC (a full replace: the old look entries are cleared)
function game:builderLookApplyCmd(sheet, vpa, vpb, vpc, mode)
	if not requireBot() then return end
	adminCmd("builderLook", game.Builder.Bot.alias, "clear", "sheet=" .. sheet, "vpa=" .. vpa, "vpb=" .. vpb, "vpc=" .. vpc, "mode=" .. (mode or ""))
end

-- arm the click that places a new NPC with the look of the tab
function game:builderLookPlace()
	local vpa, vpb, vpc = builderLookPack(LOOK_BRANCH)
	local name = trim(bgetInput("p_look:e_lname"))
	local sheet = lookBaseSheet()
	if name == "" then name = sheet end
	local heading = tonumber(trim(bgetInput("p_look:e_heading")))
	game:builderLookPlaceCmd(name, sheet, vpa, vpb, vpc, game.BuilderLook.Mode, heading)
end

-- give the look of the tab to the selected NPC
function game:builderLookApply()
	if not requireBot() then return end
	local vpa, vpb, vpc = builderLookPack(LOOK_BRANCH)
	game:builderLookApplyCmd(lookBaseSheet(), vpa, vpb, vpc, game.BuilderLook.Mode)
end

-- the race (0 fyros, 1 matis, 2 tryker, 3 zorai) from the first letters of a creature sheet, nil if unknown
local function lookRaceOfSheet(sheet)
	local p = string.sub(sheet, 1, 2)
	if p == "fy" then return 0 end
	if p == "ma" then return 1 end
	if p == "tr" then return 2 end
	if p == "zo" then return 3 end
	return nil
end

-- fill the tab with the look of the selected NPC (the "look" line of the server state); auto: after a selection
function game:builderLookLoad(auto)
	if not requireBot() then return end
	local b = game.Builder
	local L = game.BuilderLook
	if b.BotLook == nil then
		if not auto then
			game:builderInfo()
			status(i18n.get("uiBuilderLookNoLook"))
		end
		return
	end
	lookEnsureReady()
	-- its race and sex from its sheet, the current ones if it is not one of the base sheets
	local sheet = string.lower((string.gsub(b.BotLook.sheet, "%.creature$", "")))
	for people = 0, 3 do
		if LOOK_BASE_SHEETS[people].male == sheet then L.People = people L.Male = true end
		if LOOK_BASE_SHEETS[people].female == sheet then L.People = people L.Male = false end
	end
	if b.BotLook.vpa == "" and b.BotLook.vpb == "" and b.BotLook.vpc == "" then
		-- a sheet with its own look (no visual properties from the server): the look of the client creature sheet
		-- (race, sex, worn items, colours, hair), see builderLookFromSheet in lua_ihm_ryzom.cpp
		local people, male, vpa, vpb, vpc, note = builderLookFromSheet(sheet)
		if people ~= nil then
			if people < 0 or people > 3 then people = lookRaceOfSheet(sheet) or 0 end
			L.People = people
			L.Male = male ~= 0
			builderLookUnpack(LOOK_BRANCH, vpa, vpb, vpc, L.People)
			local msg
			if note ~= "" then
				msg = string.format(i18n.get("uiBuilderLookLoadedSheetNote"), b.BotLook.sheet, note)
			else
				msg = string.format(i18n.get("uiBuilderLookLoadedSheet"), b.BotLook.sheet)
			end
			status(msg)
		else
			local race = lookRaceOfSheet(sheet)
			if race ~= nil then L.People = race end
			game:builderLookDefaults()
			status(string.format(i18n.get("uiBuilderLookSheetUnknown"), b.BotLook.sheet))
		end
	else
		builderLookUnpack(LOOK_BRANCH, b.BotLook.vpa, b.BotLook.vpb, b.BotLook.vpc, L.People)
		L.Male = lget("VPA:SEX") == 0
	end
	L.Mode = b.BotLook.mode
	if LOOK_MODE_KEYS[L.Mode] == nil then L.Mode = "" end
	bsetInput("p_look:e_lname", b.Bot.name)
	game:builderLookFillGrid()
	game:builderLookRefresh()
end

------------------------------------------------------------------------------------------------------------
-- Items tab: pick the sheet of a shop item from a filterable list, with a 3D preview.
--
-- builderItemList(filter, category, max) (C++, lua_ihm_ryzom.cpp) gives the item sheets of the client whose sheet name or
-- localized name contains the filter, as "<sheet>TAB<name>TAB<sheet id>TAB<category>" lines and the number of matches. The
-- list is shown ITEM_ROWS at a time (icon, name, sheet; a click on a row picks it: its sheet goes in the "add item" row).
-- builderItemInfo(sheet) tells how to show an item: a worn / held item is put on a character of the preview (the database
-- branch ITEM_BRANCH of the character3d p_items:pscene:char, a basic body of the chosen race and sex, like the Look tab),
-- any other item is the shape of the scene p_items:pshape (its shape name is set at runtime), seen from a distance that fits
-- the bounding box of the shape.
------------------------------------------------------------------------------------------------------------

local ITEM_BRANCH = "UI:TEMP:BUILDER:ITEMPREVIEW"
local ITEM_ICONS = "UI:TEMP:BUILDER:ITEMLIST"
local ITEM_ROWS = 5
local ITEM_MAX = 500
local ITEM_FOV_FACTOR = 0.0873   -- 2 * tan(fov / 2) of the camera (fov 5)

game.BuilderItems =
{
	Ready = false,
	Cat = "all",
	Filter = "",
	List = {},     -- { sheet, name, id, cat }
	Total = 0,     -- the number of matches (the list is cut at ITEM_MAX)
	Page = 0,
	Sel = nil,     -- the picked entry
	Rot = 0,
	People = 0,
	Male = true
}

local function iset(key, value)
	setDbProp(ITEM_BRANCH .. ":" .. key, value)
end

-- a basic naked body of the race and sex in the preview branch (the first hair of the race)
local function itemBody()
	local I = game.BuilderItems
	iset("PEOPLE", I.People)
	iset("VPA:SEX", I.Male and 0 or 1)
	local zero = { "VPA:JACKETMODEL", "VPA:JACKETCOLOR", "VPA:TROUSERMODEL", "VPA:TROUSERCOLOR", "VPA:WEAPONRIGHTHAND", "VPA:WEAPONLEFTHAND",
		"VPA:ARMMODEL", "VPA:ARMCOLOR", "VPA:HATMODEL", "VPA:HATCOLOR", "VPB:NAME", "VPB:HANDSMODEL", "VPB:HANDSCOLOR", "VPB:FEETMODEL",
		"VPB:FEETCOLOR", "VPC:EYESCOLOR", "VPC:TATTOO" }
	for i = 1, #zero do iset(zero[i], 0) end
	for i = 1, 8 do iset("VPC:MORPHTARGET" .. tostring(i), 4) end
	local mid = { "VPC:CHARACTERHEIGHT", "VPC:TORSOWIDTH", "VPC:ARMSWIDTH", "VPC:LEGSWIDTH", "VPC:BREASTSIZE" }
	for i = 1, #mid do iset(mid[i], 7) end
	local hair = string.match(builderLookItems("hair", I.People, I.Male and 1 or 0), "^(%d+)")
	if hair ~= nil then iset("VPA:HATMODEL", tonumber(hair)) end
end

local function itemCategoryName(cat)
	return i18n.get("uiBuilderCat_" .. cat)
end

-- the list of the filter and category
function game:builderItemSearch()
	local I = game.BuilderItems
	local text, total = builderItemList(I.Filter, I.Cat, ITEM_MAX)
	I.List = {}
	local pos = 1
	while pos <= string.len(text) do
		local e = string.find(text, NL, pos, true)
		if e == nil then e = string.len(text) + 1 end
		local line = string.sub(text, pos, e - 1)
		pos = e + 1
		if line ~= "" then
			local f = splitTab(line)
			table.insert(I.List, { sheet = f[1] or "", name = f[2] or "", id = tonumber(f[3]) or 0, cat = f[4] or "" })
		end
	end
	I.Total = total
	I.Page = 0
	game:builderItemFillList()
end

-- the rows of the current page
function game:builderItemFillList()
	local I = game.BuilderItems
	local pages = math.max(1, math.ceil(#I.List / ITEM_ROWS))
	if I.Page < 0 then I.Page = 0 end
	if I.Page > pages - 1 then I.Page = pages - 1 end
	for i = 0, ITEM_ROWS - 1 do
		local path = "p_items:l" .. tostring(i)
		local it = I.List[I.Page * ITEM_ROWS + i + 1]
		if it ~= nil then
			setDbProp64(ITEM_ICONS .. ":" .. tostring(i) .. ":SHEET", it.id)
			bshow(path, true)
			bsetText(path .. ":name", it.name ~= "" and it.name or "-")
			bsetText(path .. ":sheet", it.sheet)
			bshow(path .. ":sel", I.Sel ~= nil and I.Sel.sheet == it.sheet)
		else
			bshow(path, false)
		end
	end
	bsetText("p_items:ipage", string.format(i18n.get("uiBuilderLookPage"), I.Page + 1, pages))
	local count
	if I.Total > #I.List then
		count = string.format(i18n.get("uiBuilderItemsCapped"), I.Total, #I.List)
	else
		count = string.format(i18n.get("uiBuilderItemsFound"), I.Total)
	end
	bsetText("p_items:f_count", itemCategoryName(I.Cat) .. ": " .. count)
end

function game:builderItemFilterChanged()
	game.BuilderItems.Filter = trim(bgetInput("p_items:f_text"))
	game:builderItemSearch()
end

function game:builderItemClear()
	bsetInput("p_items:f_text", "")
	game.BuilderItems.Filter = ""
	game:builderItemSearch()
end

function game:builderItemCategory(cat)
	game.BuilderItems.Cat = cat
	game:builderItemSearch()
end

function game:builderItemPage(delta)
	local I = game.BuilderItems
	I.Page = I.Page + delta
	game:builderItemFillList()
end

-- the camera and the shape of the shape-only preview, after a new shape or a rotation
local function itemFitShape()
	local I = game.BuilderItems
	local obj = bui("p_items:pshape:obj")
	local cam = bui("p_items:pshape:cam")
	if obj == nil or cam == nil then return end
	local size = obj.bsize
	local d = math.max(1.5, math.min(300, size * 1.3 / ITEM_FOV_FACTOR))
	cam.posy = -d
	-- the center of the bounding box stays on the point the camera looks at, whatever the rotation
	local th = I.Rot * math.pi / 180
	local cx, cy, cz = obj.bcx, obj.bcy, obj.bcz
	obj.rotz = I.Rot
	obj.posx = -(cx * math.cos(th) - cy * math.sin(th))
	obj.posy = -(cx * math.sin(th) + cy * math.cos(th))
	obj.posz = -0.85 - cz
end

-- which of the two scenes is shown: "char", "shape" or "none"
local function itemShowScene(which)
	bshow("p_items:pscene", which == "char")
	bshow("p_items:pshape", which == "shape")
	bshow("p_items:pnone", which == "none")
end

function game:builderItemRefreshPreview()
	local I = game.BuilderItems
	local sexKey = I.Male and "uiBuilderLookMale" or "uiBuilderLookFemale"
	bsetText("p_items:pwho", i18n.get(LOOK_RACE_KEYS[I.People] or LOOK_RACE_KEYS[0]) .. " / " .. i18n.get(sexKey))
	if I.Sel == nil then
		bsetText("p_items:pname", "")
		bsetText("p_items:psheet", "")
		itemShowScene("none")
		return
	end
	bsetText("p_items:pname", I.Sel.name)
	bsetText("p_items:psheet", I.Sel.sheet .. "  [" .. itemCategoryName(I.Sel.cat) .. "]")

	local kind, index, shapeMale, shapeFemale = builderItemInfo(I.Sel.sheet)
	local slot = LOOK_SLOTS[kind]
	if slot ~= nil and index > 0 then
		itemBody()
		iset(slot.model, index)
		if slot.color ~= nil then iset(slot.color, 0) end
		itemShowScene("char")
		local char = bui("p_items:pscene:char")
		if char ~= nil then char.rotz = I.Rot end
		return
	end
	local shape = I.Male and shapeMale or shapeFemale
	if shape == "" then shape = shapeMale end
	local obj = bui("p_items:pshape:obj")
	if shape ~= "" and obj ~= nil then
		obj.name = shape
		if obj.bsize > 0 then
			itemShowScene("shape")
			itemFitShape()
			return
		end
	end
	itemShowScene("none")
end

-- a click on the row i of the list: the item is picked, its sheet goes in the "add item" row
function game:builderItemPick(i)
	local I = game.BuilderItems
	local it = I.List[I.Page * ITEM_ROWS + i + 1]
	if it == nil then return end
	I.Sel = it
	bsetInput("p_items:a_sheet", (string.gsub(it.sheet, "%.sitem$", "")))
	-- the "Buys from players" field of the Shop tab gets it too
	bsetInput("p_shop:b_sheet", (string.gsub(it.sheet, "%.sitem$", "")))
	-- a quality to start with
	if trim(bgetInput("p_items:a_q")) == "" then bsetInput("p_items:a_q", "250") end
	game:builderItemFillList()
	game:builderItemRefreshPreview()
end

function game:builderItemRotate(delta)
	local I = game.BuilderItems
	I.Rot = (I.Rot + delta + 360) % 360
	local char = bui("p_items:pscene:char")
	if char ~= nil then char.rotz = I.Rot end
	if I.Sel ~= nil then
		local obj = bui("p_items:pshape:obj")
		if obj ~= nil and obj.bsize > 0 then itemFitShape() end
	end
end

function game:builderItemRace(people)
	game.BuilderItems.People = people
	game:builderItemRefreshPreview()
end

function game:builderItemSex(male)
	game.BuilderItems.Male = male
	game:builderItemRefreshPreview()
end

-- the tab is shown: the first time the list and the body of the preview are built
function game:builderItemsShow()
	game:builderInitCombos()
	local I = game.BuilderItems
	if not I.Ready then
		I.Ready = true
		itemBody()
		game:builderItemSearch()
	end
	game:builderItemRefreshPreview()
end

------------------------------------------------------------------------------------------------------------
-- Objects tab: the objects a level designer can place (signs, Kami / Karavan props, buildings, crates, vegetation, effects...).
--
-- An object is a bot whose creature sheet is an object sheet, so "Place here" is the server command builderPlace (through /a, like
-- the other buttons): it puts a bot with that sheet at the position and heading of the player and the reply selects it (it can then
-- be moved, rotated or deleted like any NPC). BLD_OBJECTS (builder_objects.lua, generated by gen_builder_objects.py) lists the
-- objects as { sheet, cat, name }. builderObjectInfo(sheet) (C++) gives the name of the sheet in the language of the client (used
-- when there is one) and its shape, shown in the scene p_objects:pshape from a distance that fits the bounding box.
------------------------------------------------------------------------------------------------------------

local OBJ_ROWS = 8
local OBJ_CATS = { "all", "signs", "kami", "karavan", "buildings", "props", "vegetation", "effects", "event", "rites", "spires", "corrupted" }

game.BuilderObjects =
{
	Ready = false,
	Cat = "all",
	Filter = "",
	All = {},      -- { sheet, cat, name (shown), shape }
	List = {},     -- the matches
	Page = 0,
	Sel = nil,
	Rot = 0
}

local function objectCatName(cat)
	return i18n.get("uiBuilderObjCat_" .. cat)
end

-- the objects with their shown name and shape, once
local function objectsLoad()
	local O = game.BuilderObjects
	O.All = {}
	if BLD_OBJECTS == nil then return end
	for _, o in ipairs(BLD_OBJECTS) do
		local ok, lname, shape = pcall(builderObjectInfo, o.sheet)
		if not ok then lname, shape = "", "" end
		table.insert(O.All, { sheet = o.sheet, cat = o.cat, name = (lname ~= nil and lname ~= "") and lname or o.name, base = o.name, shape = shape or "" })
	end
end

function game:builderObjectSearch()
	local O = game.BuilderObjects
	local f = string.lower(O.Filter)
	O.List = {}
	for _, o in ipairs(O.All) do
		if O.Cat == "all" or o.cat == O.Cat then
			if f == "" or string.find(string.lower(o.name), f, 1, true) ~= nil or string.find(string.lower(o.base), f, 1, true) ~= nil
				or string.find(o.sheet, f, 1, true) ~= nil then
				table.insert(O.List, o)
			end
		end
	end
	O.Page = 0
	game:builderObjectFillList()
end

function game:builderObjectFillList()
	local O = game.BuilderObjects
	local pages = math.max(1, math.ceil(#O.List / OBJ_ROWS))
	if O.Page < 0 then O.Page = 0 end
	if O.Page > pages - 1 then O.Page = pages - 1 end
	for i = 0, OBJ_ROWS - 1 do
		local path = "p_objects:l" .. tostring(i)
		local o = O.List[O.Page * OBJ_ROWS + i + 1]
		if o ~= nil then
			bshow(path, true)
			bsetText(path .. ":name", o.name)
			bsetText(path .. ":sheet", o.sheet .. "  [" .. objectCatName(o.cat) .. "]")
			bshow(path .. ":sel", O.Sel ~= nil and O.Sel.sheet == o.sheet)
		else
			bshow(path, false)
		end
	end
	bsetText("p_objects:page", string.format(i18n.get("uiBuilderLookPage"), O.Page + 1, pages))
	bsetText("p_objects:f_count", objectCatName(O.Cat) .. ": " .. string.format(i18n.get("uiBuilderObjFound"), #O.List))
end

function game:builderObjectFilterChanged()
	if not game.BuilderObjects.Ready then return end
	game.BuilderObjects.Filter = trim(bgetInput("p_objects:f_text"))
	game:builderObjectSearch()
end

function game:builderObjectClear()
	bsetInput("p_objects:f_text", "")
	game.BuilderObjects.Filter = ""
	game:builderObjectSearch()
end

function game:builderObjectCategoryChanged()
	local O = game.BuilderObjects
	if not O.Ready then return end
	local c = bui("p_objects:f_cat")
	if c == nil then return end
	local cat = OBJ_CATS[c.selection + 1]
	if cat == nil or cat == O.Cat then return end
	O.Cat = cat
	game:builderObjectSearch()
end

function game:builderObjectPage(delta)
	game.BuilderObjects.Page = game.BuilderObjects.Page + delta
	game:builderObjectFillList()
end

-- the camera and the shape of the preview, after a new shape or a rotation
local function objectFitShape()
	local O = game.BuilderObjects
	local obj = bui("p_objects:pshape:obj")
	local cam = bui("p_objects:pshape:cam")
	if obj == nil or cam == nil then return end
	local d = math.max(1.5, math.min(300, obj.bsize * 1.3 / ITEM_FOV_FACTOR))
	cam.posy = -d
	local th = O.Rot * math.pi / 180
	local cx, cy, cz = obj.bcx, obj.bcy, obj.bcz
	obj.rotz = O.Rot
	obj.posx = -(cx * math.cos(th) - cy * math.sin(th))
	obj.posy = -(cx * math.sin(th) + cy * math.cos(th))
	obj.posz = -0.85 - cz
end

local function objectShowScene(on)
	bshow("p_objects:pshape", on)
	bshow("p_objects:pnone", not on)
end

function game:builderObjectRefreshPreview()
	local O = game.BuilderObjects
	if O.Sel == nil then
		bsetText("p_objects:pname", "")
		bsetText("p_objects:psheet", "")
		objectShowScene(false)
		return
	end
	bsetText("p_objects:pname", O.Sel.name)
	bsetText("p_objects:psheet", O.Sel.sheet .. "  [" .. objectCatName(O.Sel.cat) .. "]")
	local obj = bui("p_objects:pshape:obj")
	if O.Sel.shape ~= "" and obj ~= nil then
		obj.name = O.Sel.shape
		if obj.bsize > 0 then
			objectShowScene(true)
			objectFitShape()
			return
		end
	end
	objectShowScene(false)
end

function game:builderObjectPick(i)
	local O = game.BuilderObjects
	local o = O.List[O.Page * OBJ_ROWS + i + 1]
	if o == nil then return end
	O.Sel = o
	game:builderObjectFillList()
	game:builderObjectRefreshPreview()
end

function game:builderObjectRotate(delta)
	local O = game.BuilderObjects
	O.Rot = (O.Rot + delta + 360) % 360
	if O.Sel ~= nil then
		local obj = bui("p_objects:pshape:obj")
		if obj ~= nil and obj.bsize > 0 then objectFitShape() end
	end
end

-- the name of the placed bot: the name of the object without spaces and signs (the server takes the name as one argument)
local function objectBotName(o)
	local n = string.gsub(o.name, "%s+", "_")
	n = string.gsub(n, "[^%w_%-\128-\255]", "")
	if n == "" then n = o.sheet end
	return string.sub(n, 1, 80)
end

-- put the picked object where the player stands, facing the player's direction
function game:builderObjectPlace()
	local O = game.BuilderObjects
	if O.Sel == nil then status(i18n.get("uiBuilderObjNone")) return end
	adminCmd("builderPlace", O.Sel.sheet, objectBotName(O.Sel))
	status(string.format(i18n.get("uiBuilderObjPlacing"), O.Sel.name))
end

-- the tab is shown: the list the first time, the texts of the category combo (once per window: an interface reload makes a new, empty one)
function game:builderObjectsShow()
	local O = game.BuilderObjects
	if not O.Ready then
		objectsLoad()
		O.Ready = true
		game:builderObjectSearch()
	end
	local c = bui("p_objects:f_cat")
	if c ~= nil and c:getNumTexts() == 0 then
		local keep = O.Cat
		O.Cat = "all"   -- the change events of the refill do nothing
		for i = 1, #OBJ_CATS do c:addText(objectCatName(OBJ_CATS[i])) end
		for i = 1, #OBJ_CATS do if OBJ_CATS[i] == keep then c.selection = i - 1 end end
		O.Cat = keep
	end
	game:builderObjectRefreshPreview()
end

------------------------------------------------------------------------------------------------------------
-- Mobs tab: the creatures (every fauna sheet: animals, kitins, bosses, named creatures...) a level designer can place.
--
-- Like an object, a mob is a builder NPC bot whose creature sheet is the picked one: the bot has no fauna behaviour (it stands where it
-- is placed) and its group is neither attackable nor vulnerable, so it is peaceful. BLD_MOBS (builder_mobs.lua, generated by
-- gen_builder_mobs.py) lists them as { sheet, eco, fam, lvl, name }. builderMobInfo(sheet) (C++) gives the name in the language of the
-- client, the shapes of the body parts (a creature is a skeleton and up to 7 parts: they are shown in their bind pose in the scene
-- p_mobs:pshape, from a distance that fits their bounding boxes) and the animations the creature has: the modes eat, rest, alert,
-- hungry and sit for which the client has the animation set "<creature>_<mode>__". The ticked ones are stored with the bot (look key
-- anims=, equipment entry ANIMS) and the AIS puts the bot in one of them at random every few seconds, for every player.
------------------------------------------------------------------------------------------------------------

local MOB_ROWS = 8
local MOB_ECOS = { "all", "desert", "forest", "jungle", "lacustre", "primes_racines", "goo", "invasion", "event", "slaughter", "corrupted_moor" }
local MOB_ECO_NAMES = { all = "All", desert = "Desert", forest = "Forest", jungle = "Jungle", lacustre = "Lakes", primes_racines = "Prime Roots",
	goo = "Goo", invasion = "Invasion", event = "Event", slaughter = "Kitin slaughter", corrupted_moor = "Corrupted Moor" }
local MOB_ANIM_NAMES = { eat = "Eat", rest = "Rest", alert = "Alert", hungry = "Hungry", sit = "Sit" }
local MOB_PARTS = 7

game.BuilderMobs =
{
	Ready = false,
	Eco = "all",
	Filter = "",
	All = {},      -- { sheet, eco, fam, lvl, name (shown), shapes (list), anims (list) }
	List = {},     -- the matches
	Page = 0,
	Sel = nil,     -- the picked creature
	Rot = 0,
	Subject = "pick",   -- the animations of the ticks are the ones of: "pick" (the creature to place) or "npc" (the selected NPC, changed at once)
	PickAnims = {},     -- the ticked animations of the picked creature { eat = true }
	NpcAnims = {},      -- the animations of the selected NPC
	NpcSheet = nil,
	NpcName = "",
	Avail = {}          -- the animations offered now (list of names)
}

local function mobEcoName(eco)
	return MOB_ECO_NAMES[eco] or eco
end

local function splitComma(text)
	local t = {}
	if text == nil then return t end
	for w in string.gmatch(text, "[^,]+") do
		table.insert(t, w)
	end
	return t
end

-- "eat,rest" from a set { eat = true }, in the order of the offered animations
local function mobAnimsText(set, avail)
	local t = {}
	for _, a in ipairs(avail) do
		if set[a] then table.insert(t, a) end
	end
	return table.concat(t, ",")
end

-- the wait and hold fields of the animation panel: "20-40" or "" (the default), false if the text is not valid
local function mobTimingArg(text, maxSeconds)
	local t = string.gsub(trim(text), "%s", "")
	if t == "" then return "" end
	local lo, hi = string.match(t, "^(%d+)%-(%d+)$")
	if lo == nil then lo = string.match(t, "^(%d+)$"); hi = lo end
	lo, hi = tonumber(lo), tonumber(hi)
	if lo == nil or hi == nil or lo < 1 or hi > maxSeconds or lo > hi then return false end
	return tostring(lo) .. "-" .. tostring(hi)
end

-- the two timing fields as the builderLook / builderPlace arguments (animwait=, animhold=), nil with the reason shown if one is bad
local function mobTimingArgs()
	local wait = mobTimingArg(bgetInput("p_mobs:e_wait"), 3600)
	local hold = mobTimingArg(bgetInput("p_mobs:e_hold"), 600)
	if wait == false then status("Wait must be min-max seconds, 1 to 3600 (like 20-40)") return nil end
	if hold == false then status("Hold must be min-max seconds, 1 to 600 (like 5-10)") return nil end
	return "animwait=" .. wait, "animhold=" .. hold
end

-- the creatures with their shown name, shapes and animations, once
local function mobsLoad()
	local M = game.BuilderMobs
	M.All = {}
	if BLD_MOBS == nil then return end
	for _, o in ipairs(BLD_MOBS) do
		local ok, lname, shapes, anims = pcall(builderMobInfo, o.sheet)
		if not ok then lname, shapes, anims = "", "", "" end
		local name = lname
		if name == nil or name == "" then name = o.name end
		table.insert(M.All, { sheet = o.sheet, eco = o.eco, fam = o.fam, lvl = o.lvl, name = name, shapes = splitComma(shapes or ""),
			rawshapes = shapes or "", anims = splitComma(anims or "") })
	end
end

local function mobTitle(m)
	return string.format("%s  (level %d)", m.name, m.lvl)
end

local function mobSubtitle(m)
	local s = m.sheet .. "  [" .. mobEcoName(m.eco)
	if m.fam ~= "" then s = s .. ", " .. m.fam end
	return s .. "]"
end

function game:builderMobSearch()
	local M = game.BuilderMobs
	local f = string.lower(M.Filter)
	local num = tonumber(f)
	M.List = {}
	for _, o in ipairs(M.All) do
		if M.Eco == "all" or o.eco == M.Eco then
			if f == "" or string.find(string.lower(o.name), f, 1, true) ~= nil or string.find(o.fam, f, 1, true) ~= nil
				or string.find(o.sheet, f, 1, true) ~= nil or (num ~= nil and o.lvl == num) then
				table.insert(M.List, o)
			end
		end
	end
	M.Page = 0
	game:builderMobFillList()
end

function game:builderMobFillList()
	local M = game.BuilderMobs
	local pages = math.max(1, math.ceil(#M.List / MOB_ROWS))
	if M.Page < 0 then M.Page = 0 end
	if M.Page > pages - 1 then M.Page = pages - 1 end
	for i = 0, MOB_ROWS - 1 do
		local path = "p_mobs:l" .. tostring(i)
		local o = M.List[M.Page * MOB_ROWS + i + 1]
		if o ~= nil then
			bshow(path, true)
			bsetText(path .. ":name", mobTitle(o))
			bsetText(path .. ":sheet", mobSubtitle(o))
			bshow(path .. ":sel", M.Sel ~= nil and M.Sel.sheet == o.sheet)
		else
			bshow(path, false)
		end
	end
	bsetText("p_mobs:page", string.format(i18n.get("uiBuilderLookPage"), M.Page + 1, pages))
	bsetText("p_mobs:f_count", mobEcoName(M.Eco) .. ": " .. tostring(#M.List) .. " creatures")
end

function game:builderMobFilterChanged()
	if not game.BuilderMobs.Ready then return end
	game.BuilderMobs.Filter = trim(bgetInput("p_mobs:f_text"))
	game:builderMobSearch()
end

function game:builderMobClear()
	bsetInput("p_mobs:f_text", "")
	game.BuilderMobs.Filter = ""
	game:builderMobSearch()
end

function game:builderMobCategoryChanged()
	local M = game.BuilderMobs
	if not M.Ready then return end
	local c = bui("p_mobs:f_cat")
	if c == nil then return end
	local eco = MOB_ECOS[c.selection + 1]
	if eco == nil or eco == M.Eco then return end
	M.Eco = eco
	game:builderMobSearch()
end

function game:builderMobPage(delta)
	game.BuilderMobs.Page = game.BuilderMobs.Page + delta
	game:builderMobFillList()
end

-- the camera and the shapes of the preview, after new shapes or a rotation: the parts share the space of the creature, so the box is the
-- union of their boxes (their half sizes and centers) and the parts turn around the same point
local function mobFitShapes()
	local M = game.BuilderMobs
	local cam = bui("p_mobs:pshape:cam")
	if cam == nil then return false end
	local minx, miny, minz, maxx, maxy, maxz
	local parts = {}
	for i = 0, MOB_PARTS - 1 do
		local obj = bui("p_mobs:pshape:obj" .. tostring(i))
		if obj ~= nil and obj.bsize > 0 then
			table.insert(parts, obj)
			local lx, hx = obj.bcx - obj.bhx, obj.bcx + obj.bhx
			local ly, hy = obj.bcy - obj.bhy, obj.bcy + obj.bhy
			local lz, hz = obj.bcz - obj.bhz, obj.bcz + obj.bhz
			if minx == nil then
				minx, miny, minz, maxx, maxy, maxz = lx, ly, lz, hx, hy, hz
			else
				minx, miny, minz = math.min(minx, lx), math.min(miny, ly), math.min(minz, lz)
				maxx, maxy, maxz = math.max(maxx, hx), math.max(maxy, hy), math.max(maxz, hz)
			end
		end
	end
	if #parts == 0 then return false end
	local size = math.max(maxx - minx, maxy - miny, maxz - minz)
	local cx, cy, cz = (minx + maxx) / 2, (miny + maxy) / 2, (minz + maxz) / 2
	cam.posy = -math.max(1.5, math.min(300, size * 1.3 / ITEM_FOV_FACTOR))
	local th = M.Rot * math.pi / 180
	for _, obj in ipairs(parts) do
		obj.rotz = M.Rot
		obj.posx = -(cx * math.cos(th) - cy * math.sin(th))
		obj.posy = -(cx * math.sin(th) + cy * math.cos(th))
		obj.posz = -0.85 - cz
	end
	return true
end

local function mobShowScene(on)
	bshow("p_mobs:pshape", on)
	bshow("p_mobs:pnone", not on)
end

-- the animation rows: the ones the creature has, ticked or not
function game:builderMobRefreshAnims()
	local M = game.BuilderMobs
	local set
	if M.Subject == "npc" then
		set = M.NpcAnims
		local sheet = M.NpcSheet
		M.Avail = {}
		if sheet ~= nil then
			local ok, _, _, anims = pcall(builderMobInfo, sheet)
			if ok then M.Avail = splitComma(anims or "") end
		end
		bsetText("p_mobs:a_for", "Editing: " .. string.gsub(M.NpcName, "%$.*$", ""))
	else
		set = M.PickAnims
		M.Avail = (M.Sel ~= nil) and M.Sel.anims or {}
		bsetText("p_mobs:a_for", M.Sel ~= nil and (M.Sel.name .. " (used when it is placed)") or "No creature picked")
	end
	for i = 0, 4 do
		local path = "p_mobs:a" .. tostring(i)
		local a = M.Avail[i + 1]
		if a ~= nil then
			bshow(path, true)
			bsetText(path .. ":name", MOB_ANIM_NAMES[a] or a)
			bshow(path .. ":tick", set[a] == true)
		else
			bshow(path, false)
		end
	end
	local none = (#M.Avail == 0)
	bshow("p_mobs:a_none", none)
	if none then
		local has = (M.Subject == "npc" and M.NpcSheet ~= nil) or (M.Subject == "pick" and M.Sel ~= nil)
		bsetText("p_mobs:a_none", has and "This creature has no other animation: it only stands." or "")
	end
end

function game:builderMobRefreshPreview()
	local M = game.BuilderMobs
	if M.Sel == nil then
		bsetText("p_mobs:pname", "")
		bsetText("p_mobs:psheet", "")
		mobShowScene(false)
		game:builderMobRefreshAnims()
		return
	end
	bsetText("p_mobs:pname", mobTitle(M.Sel))
	bsetText("p_mobs:psheet", mobSubtitle(M.Sel))
	local shown = false
	for i = 0, MOB_PARTS - 1 do
		local obj = bui("p_mobs:pshape:obj" .. tostring(i))
		if obj ~= nil then obj.name = M.Sel.shapes[i + 1] or "" end
	end
	if mobFitShapes() then shown = true end
	mobShowScene(shown)
	game:builderMobRefreshAnims()
end

function game:builderMobPick(i)
	local M = game.BuilderMobs
	local o = M.List[M.Page * MOB_ROWS + i + 1]
	if o == nil then return end
	if M.Sel == nil or M.Sel.sheet ~= o.sheet then M.PickAnims = {} end
	M.Sel = o
	M.Subject = "pick"
	game:builderMobFillList()
	game:builderMobRefreshPreview()
end

function game:builderMobRotate(delta)
	local M = game.BuilderMobs
	M.Rot = (M.Rot + delta + 360) % 360
	if M.Sel ~= nil then mobFitShapes() end
end

function game:builderMobBackToPick()
	game.BuilderMobs.Subject = "pick"
	game:builderMobRefreshAnims()
end

-- the animations of the selected NPC (from the "look" line of the server state) are the ones shown and changed
function game:builderMobEditSelected()
	local M = game.BuilderMobs
	local b = game.Builder
	if b.Bot == nil then status(i18n.get("uiBuilderNoSelection")) return end
	local sheet = (b.BotLook ~= nil and b.BotLook.sheet ~= "") and b.BotLook.sheet or b.Bot.sheet
	M.Subject = "npc"
	M.NpcSheet = sheet
	M.NpcName = b.Bot.name
	M.NpcAnims = {}
	bsetInput("p_mobs:e_wait", (b.BotLook ~= nil) and b.BotLook.animwait or "")
	bsetInput("p_mobs:e_hold", (b.BotLook ~= nil) and b.BotLook.animhold or "")
	if b.BotLook ~= nil then
		for _, a in ipairs(splitComma(b.BotLook.anims)) do M.NpcAnims[a] = true end
	end
	game:builderMobRefreshAnims()
end

-- a new selection (a click in the world, a placement, a reply of the server): while the tab edits the selected NPC, it follows it
function game:builderMobsBotChanged()
	local M = game.BuilderMobs
	if M.Subject == "npc" then game:builderMobEditSelected() end
end

function game:builderMobAnimToggle(i)
	local M = game.BuilderMobs
	local a = M.Avail[i + 1]
	if a == nil then return end
	if M.Subject == "npc" then
		local b = game.Builder
		if b.Bot == nil then status(i18n.get("uiBuilderNoSelection")) return end
		local set = M.NpcAnims
		set[a] = (not set[a]) or nil
		-- "anims=" with nothing after it removes them all
		adminCmd("builderLook", b.Bot.alias, "anims=" .. mobAnimsText(set, M.Avail))
	else
		M.PickAnims[a] = (not M.PickAnims[a]) or nil
	end
	game:builderMobRefreshAnims()
end

-- Apply: the timing of the selected NPC at once (the picked creature gets it when it is placed)
function game:builderMobApplyTiming()
	local M = game.BuilderMobs
	local wait, hold = mobTimingArgs()
	if wait == nil then return end
	if M.Subject == "npc" then
		local b = game.Builder
		if b.Bot == nil then status(i18n.get("uiBuilderNoSelection")) return end
		adminCmd("builderLook", b.Bot.alias, "anims=" .. mobAnimsText(M.NpcAnims, M.Avail), wait, hold)
	else
		status("The wait and hold times are used when the picked creature is placed")
	end
end

-- put the picked creature where the player stands, facing the player's direction, with its ticked animations
function game:builderMobPlace()
	local M = game.BuilderMobs
	if M.Sel == nil then status("No creature picked: click one in the list") return end
	local anims = mobAnimsText(M.PickAnims, M.Sel.anims)
	local wait, hold = mobTimingArgs()
	if wait == nil then return end
	if anims ~= "" then
		adminCmd("builderPlace", M.Sel.sheet, objectBotName(M.Sel), "anims=" .. anims, wait, hold)
	else
		adminCmd("builderPlace", M.Sel.sheet, objectBotName(M.Sel))
	end
	status(string.format(i18n.get("uiBuilderObjPlacing"), M.Sel.name))
end

-- the tab is shown: the list the first time, the texts of the ecosystem combo (once per window: an interface reload makes a new, empty one)
function game:builderMobsShow()
	local M = game.BuilderMobs
	if not M.Ready then
		mobsLoad()
		M.Ready = true
		game:builderMobSearch()
	end
	local c = bui("p_mobs:f_cat")
	if c ~= nil and c:getNumTexts() == 0 then
		local keep = M.Eco
		M.Eco = "all"   -- the change events of the refill do nothing
		for i = 1, #MOB_ECOS do c:addText(mobEcoName(MOB_ECOS[i])) end
		for i = 1, #MOB_ECOS do if MOB_ECOS[i] == keep then c.selection = i - 1 end end
		M.Eco = keep
	end
	game:builderMobRefreshPreview()
end

------------------------------------------------------------------------------------------------------------
-- Decor tab: decorations, static models of game items placed in the world (weapons, armour, tools... any item sheet), shown to every
-- player. They are not NPCs: the server keeps them in decor_<region>.txt (EGS builder_decor.cpp) and the client shows them
-- (decor_manager.cpp). An item is picked in the Items tab and placed with its "Place as decoration" button (the next click on the
-- ground places it). The selection is a decoration (game.Builder.Decor): in the world a click selects it, a drag moves it over the
-- ground (rotate mode: turns it; Alt: height, or roll and pitch), a right click opens its menu. The server commands are
-- builderDecorAdd, builderDecorMove, builderDecorDelete and builderDecorInfo; angles are degrees, the front of the model is +Y.
------------------------------------------------------------------------------------------------------------

local function decorRequire()
	if game.Builder.Decor == nil then
		status("No decoration selected: click one in the world (with this window open) or place one from the Items tab")
		return false
	end
	return true
end

local function decorNum(v)
	local t = string.format("%.3f", v)
	t = string.gsub(t, "0+$", "")
	t = string.gsub(t, "%.$", "")
	if t == "" or t == "-0" then t = "0" end
	return t
end

function game:builderDecorRefresh()
	local d = game.Builder.Decor
	if d == nil then
		bsetText("p_decor:sel_info", "No decoration selected")
		local fields = { "x", "y", "z", "yaw", "pitch", "roll", "scale", "color", "lr", "lg", "lb", "lradius", "lintensity", "lflicker" }
		for _, k in ipairs(fields) do bsetInput("p_decor:e_" .. k, "") end
		bshow("p_decor:confirm_delete", false)
		game:builderRefreshLock()
		return
	end
	if d.light then
		bsetText("p_decor:sel_info", string.format("Light   id %d   %s\n(%.2f, %.2f, %.2f)\ncolour %d %d %d  radius %.1f m  intensity %.2f  flicker %s  %s",
			d.id, d.region, d.x, d.y, d.z, d.r, d.g, d.b, d.radius, d.intensity, d.flicker, d.night and "night only" or "day and night") .. (d.locked and "\n[LOCKED]" or ""))
		bsetInput("p_decor:e_lr", tostring(d.r))
		bsetInput("p_decor:e_lg", tostring(d.g))
		bsetInput("p_decor:e_lb", tostring(d.b))
		bsetInput("p_decor:e_lradius", decorNum(d.radius))
		bsetInput("p_decor:e_lintensity", decorNum(d.intensity))
		bsetInput("p_decor:e_lflicker", d.flicker)
		game.Builder.LightNight = d.night
		game:builderLightRefreshNight()
	else
		bsetText("p_decor:sel_info", string.format("%s\n%s   id %d   %s\n(%.2f, %.2f, %.2f)  yaw %.1f  pitch %.1f  roll %.1f  scale %.2f  color %d",
			d.name, d.sheet, d.id, d.region, d.x, d.y, d.z, d.yaw, d.pitch, d.roll, d.scale, d.color) .. (d.locked and "\n[LOCKED]" or ""))
		local fields = { "lr", "lg", "lb", "lradius", "lintensity", "lflicker" }
		for _, k in ipairs(fields) do bsetInput("p_decor:e_" .. k, "") end
	end
	game:builderRefreshLock()
	bsetInput("p_decor:e_x", decorNum(d.x))
	bsetInput("p_decor:e_y", decorNum(d.y))
	bsetInput("p_decor:e_z", decorNum(d.z))
	bsetInput("p_decor:e_yaw", decorNum(d.yaw))
	bsetInput("p_decor:e_pitch", decorNum(d.pitch))
	bsetInput("p_decor:e_roll", decorNum(d.roll))
	bsetInput("p_decor:e_scale", decorNum(d.scale))
	bsetInput("p_decor:e_color", tostring(d.color))
	bshow("p_decor:confirm_delete", game.Builder.PendingDecorDelete)
	bsetText("sel_top", d.name .. " #" .. tostring(d.id))
end

-- a click on a decoration in the world (builderToolDrag, commands.cpp): the server tells its state
function game:builderDecorPicked(id)
	adminCmd("builderDecorInfo", string.format("%d", id))
end

-- send the pose of a decoration (the server answers with the state, the window and the world follow)
local function decorSend(d)
	adminCmd("builderDecorMove", string.format("%d", d.id), string.format("%.3f", d.x), string.format("%.3f", d.y), string.format("%.3f", d.z),
		string.format("%.2f", d.yaw), string.format("%.2f", d.pitch), string.format("%.2f", d.roll), string.format("%.3f", d.scale),
		string.format("%d", d.color))
end

local function decorCopy(d)
	return { light = d.light, r = d.r, g = d.g, b = d.b, radius = d.radius, intensity = d.intensity, flicker = d.flicker, night = d.night,
		id = d.id, sheet = d.sheet, x = d.x, y = d.y, z = d.z, yaw = d.yaw, pitch = d.pitch, roll = d.roll, scale = d.scale, color = d.color }
end

-- the values of the boxes
function game:builderDecorApply()
	if not decorRequire() then return end
	local n = decorCopy(game.Builder.Decor)
	local keys = { "x", "y", "z", "yaw", "pitch", "roll", "scale" }
	for _, k in ipairs(keys) do
		local v = tonumber(trim(bgetInput("p_decor:e_" .. k)))
		if v == nil then status("Bad number in the " .. k .. " box") return end
		n[k] = v
	end
	local c = tonumber(trim(bgetInput("p_decor:e_color")))
	if c == nil or c < -1 or c > 7 then status("The color is -1 (default) or 0 to 7") return end
	n.color = math.floor(c)
	if n.scale < 0.01 or n.scale > 100 then status("The scale is 0.01 to 100") return end
	decorSend(n)
end

-- add delta to a field (x y z yaw pitch roll), or multiply the scale by delta when field is "scale"
function game:builderDecorStep(field, delta)
	if not decorRequire() then return end
	local n = decorCopy(game.Builder.Decor)
	if field == "scale" then
		n.scale = math.max(0.01, math.min(100, n.scale * delta))
	else
		n[field] = n[field] + delta
	end
	decorSend(n)
end

-- arm the click that moves the decoration
function game:builderDecorMove()
	if not decorRequire() then return end
	if game.Builder.Decor.locked then status("Locked: unlock it first") return end
	runCommand("builderdecormove", string.format("%d", game.Builder.Decor.id))
end

-- a copy 1 m to the side, which becomes the selection
function game:builderDecorDuplicate()
	if not decorRequire() then return end
	local d = game.Builder.Decor
	if d.light then
		adminCmd("builderDecorAddLight", string.format("%.3f", d.x + 1), string.format("%.3f", d.y), string.format("%.3f", d.z),
			string.format("%d", d.r), string.format("%d", d.g), string.format("%d", d.b), string.format("%.2f", d.radius),
			string.format("%.3f", d.intensity), d.flicker, d.night and "1" or "0")
		return
	end
	adminCmd("builderDecorAdd", d.sheet, string.format("%.3f", d.x + 1), string.format("%.3f", d.y), string.format("%.3f", d.z),
		string.format("%.2f", d.yaw), string.format("%.2f", d.pitch), string.format("%.2f", d.roll), string.format("%.3f", d.scale),
		string.format("%d", d.color))
end

-- the first click asks, the second one deletes
function game:builderDecorDelete()
	if not decorRequire() then return end
	if game.Builder.Decor.locked then status("Locked: unlock it first") return end
	game.Builder.PendingDecorDelete = true
	bshow("p_decor:confirm_delete", true)
	status("Delete " .. game.Builder.Decor.name .. "? Click again to confirm")
end

function game:builderDecorConfirmDelete()
	local b = game.Builder
	bshow("p_decor:confirm_delete", false)
	if not b.PendingDecorDelete or b.Decor == nil then return end
	b.PendingDecorDelete = false
	adminCmd("builderDecorDelete", string.format("%d", b.Decor.id))
end

-- lock or unlock the selected decoration
function game:builderDecorToggleLock()
	if not decorRequire() then return end
	local d = game.Builder.Decor
	adminCmd(d.locked and "builderUnlock" or "builderLock", "decor", string.format("%d", d.id))
end

-- the menu of a right click on the selected decoration (commands.cpp)
function game:builderDecorMenu()
	local menu = getUI("ui:interface:builder_drag_menu")
	if menu == nil or game.Builder.Decor == nil then return end
	local root = menu:getRootMenu()
	local cur = getDbProp(BLD_DRAG_DB)
	root:reset()
	local mov, rot = "Move", "Rotate"
	if cur == 0 then rot = "> " .. rot else mov = "> " .. mov end
	root:addLine(mov, "lua", "game:builderDragMode(1)", "move")
	root:addLine(rot, "lua", "game:builderDragMode(0)", "rotate")
	root:addLine("Duplicate", "lua", "game:builderDecorDuplicate()", "duplicate")
	root:addLine(game.Builder.Decor.locked and "Unlock" or "Lock", "lua", "game:builderDecorToggleLock()", "lock")
	if game.Builder.PendingDecorDelete then
		root:addLine("Delete? click again to confirm", "lua", "game:builderDecorConfirmDelete()", "delete")
	else
		root:addLine("Delete", "lua", "game:builderDecorDelete()", "delete")
	end
	runAH(nil, "active_menu", "menu=ui:interface:builder_drag_menu")
end

-- Lights (Decor tab): point lights placed like decorations. "Add light" arms the click on the ground; the boxes of the selected light
-- (colour 0-255, radius 1-30 m, intensity 0-4, flicker none/candle/fire, night only) are sent by "Apply light".
local LIGHT_DEFAULT = { "255", "200", "140", "8", "1", "fire", "1" }

function game:builderLightAdd()
	runCommand("builderlightclick", LIGHT_DEFAULT[1], LIGHT_DEFAULT[2], LIGHT_DEFAULT[3], LIGHT_DEFAULT[4], LIGHT_DEFAULT[5], LIGHT_DEFAULT[6], LIGHT_DEFAULT[7])
end

function game:builderLightRefreshNight()
	bsetText("p_decor:light_night", game.Builder.LightNight and "[x] Night only" or "[ ] Night only")
end

function game:builderLightToggleNight()
	game.Builder.LightNight = not game.Builder.LightNight
	game:builderLightRefreshNight()
end

function game:builderLightApply()
	if not decorRequire() then return end
	local d = game.Builder.Decor
	if not d.light then status("The selected decoration is not a light") return end
	if d.locked then status("Locked: unlock it first") return end
	local r = tonumber(trim(bgetInput("p_decor:e_lr")))
	local g = tonumber(trim(bgetInput("p_decor:e_lg")))
	local b = tonumber(trim(bgetInput("p_decor:e_lb")))
	if r == nil or g == nil or b == nil or r < 0 or r > 255 or g < 0 or g > 255 or b < 0 or b > 255 then status("The colour is 3 numbers from 0 to 255") return end
	local radius = tonumber(trim(bgetInput("p_decor:e_lradius")))
	if radius == nil or radius < 1 or radius > 30 then status("The radius is 1 to 30 meters") return end
	local intensity = tonumber(trim(bgetInput("p_decor:e_lintensity")))
	if intensity == nil or intensity < 0 or intensity > 4 then status("The intensity is 0 to 4") return end
	local flicker = string.lower(trim(bgetInput("p_decor:e_lflicker")))
	if flicker ~= "none" and flicker ~= "candle" and flicker ~= "fire" then status("The flicker is none, candle or fire") return end
	adminCmd("builderDecorLight", string.format("%d", d.id), string.format("%d", math.floor(r + 0.5)), string.format("%d", math.floor(g + 0.5)),
		string.format("%d", math.floor(b + 0.5)), string.format("%.2f", radius), string.format("%.3f", intensity), flicker,
		game.Builder.LightNight and "1" or "0")
end

-- Items tab: the picked item is placed as a decoration with the next click on the ground
function game:builderItemPlaceDecor()
	local I = game.BuilderItems
	if I.Sel == nil then status("Pick an item in the list first") return end
	local c = tonumber(trim(bgetInput("p_items:d_color")))
	if c == nil then c = -1 end
	if c < -1 or c > 7 then status("The color is -1 (default) or 0 to 7") return end
	runCommand("builderdecorclick", I.Sel.sheet, "0", "0", "1", string.format("%d", math.floor(c)))
end

------------------------------------------------------------------------------------------------------------
-- Saved looks: the looks kept by the "Save look" button of the Look tab, in the file save/builder_looks.txt of the client.
--
-- One look per line, fields separated by TAB (the name never holds a TAB or a line break):
--   name  sheet  people  male  vpa  vpb  vpc  ri  li  mode
-- sheet: the base creature sheet of the look, people 0..3 (fyros matis tryker zorai), male 1 or 0, vpa vpb vpc the decimal visual
-- properties (builderLookPack), ri / li the hand items by sheet (always empty: the hands are in vpa), mode "", SIT or REST.
-- builderLooksLoad() / builderLooksSave(text) (C++) read and write the whole file, the second one through a .tmp file.
-- A saved look is a table { name, sheet, people, male (boolean), vpa, vpb, vpc, ri, li, mode }.
------------------------------------------------------------------------------------------------------------

local SAVED_BRANCH = "UI:TEMP:BUILDER:SAVED"
local SAVED_ROWS = 12

game.BuilderSaved =
{
	Loaded = false,
	List = {},          -- all the looks, sorted by name
	View = {},          -- the looks that match the filter (the same tables)
	Filter = "",
	Page = 0,
	Sel = nil,          -- the selected look (a table of List)
	Rot = 0,
	PendingDelete = false
}

local function savedClean(text)
	local r = string.gsub(text or "", "[\t\r\n]", " ")
	return trim(r)
end

local function savedSort()
	table.sort(game.BuilderSaved.List, function(a, b)
		local x, y = string.lower(a.name), string.lower(b.name)
		if x == y then return a.name < b.name end
		return x < y
	end)
end

local function savedLoad()
	local S = game.BuilderSaved
	S.List = {}
	S.Loaded = true
	local text = builderLooksLoad()
	local pos = 1
	while pos <= string.len(text) do
		local e = string.find(text, NL, pos, true)
		if e == nil then e = string.len(text) + 1 end
		local line = string.gsub(string.sub(text, pos, e - 1), "\r$", "")
		pos = e + 1
		if line ~= "" then
			local f = splitTab(line)
			if f[1] ~= nil and f[1] ~= "" and f[5] ~= nil and f[5] ~= "" and f[6] ~= nil and f[7] ~= nil then
				table.insert(S.List, { name = f[1], sheet = f[2] or "", people = tonumber(f[3]) or 0, male = f[4] ~= "0",
					vpa = f[5], vpb = f[6], vpc = f[7], ri = f[8] or "", li = f[9] or "", mode = f[10] or "" })
			end
		end
	end
	savedSort()
end

-- write the whole file, true if it worked
local function savedWrite()
	local lines = {}
	for _, l in ipairs(game.BuilderSaved.List) do
		table.insert(lines, table.concat({ l.name, l.sheet, tostring(l.people), l.male and "1" or "0", l.vpa, l.vpb, l.vpc, l.ri, l.li, l.mode }, TAB))
	end
	local text = ""
	if #lines > 0 then text = table.concat(lines, NL) .. NL end
	return builderLooksSave(text)
end

local function savedEnsureLoaded()
	if not game.BuilderSaved.Loaded then savedLoad() end
end

local function savedRaceSex(l)
	local sexKey = "uiBuilderLookFemale"
	if l.male then sexKey = "uiBuilderLookMale" end
	return i18n.get(LOOK_RACE_KEYS[l.people] or LOOK_RACE_KEYS[0]) .. " / " .. i18n.get(sexKey)
end

-- the "Look" combo of the NPCs tab: none, then the saved looks (same order as the list)
function game:builderSavedFillCombo()
	savedEnsureLoaded()
	local cb = bui("p_npc:a_look")
	if cb == nil then return end
	cb:resetTexts()
	cb:addText(i18n.get("uiBuilderNone"))
	for _, l in ipairs(game.BuilderSaved.List) do cb:addText(l.name) end
	cb.selection = 0
end

-- the saved look chosen in that combo, nil for none
function game:builderSavedComboLook()
	local cb = bui("p_npc:a_look")
	if cb == nil then return nil end
	local i = cb.selection
	if i == nil or i < 1 then return nil end
	return game.BuilderSaved.List[i]
end

-- the looks of the filter, the page, the rows
function game:builderSavedRefreshList()
	local S = game.BuilderSaved
	S.View = {}
	local f = S.Filter
	for _, l in ipairs(S.List) do
		if f == "" or string.find(string.lower(l.name), f, 1, true) ~= nil or string.find(string.lower(l.sheet), f, 1, true) ~= nil then
			table.insert(S.View, l)
		end
	end
	local pages = math.max(1, math.ceil(#S.View / SAVED_ROWS))
	if S.Page > pages - 1 then S.Page = pages - 1 end
	if S.Page < 0 then S.Page = 0 end
	for i = 0, SAVED_ROWS - 1 do
		local path = "p_saved:s" .. tostring(i)
		local l = S.View[S.Page * SAVED_ROWS + i + 1]
		if l ~= nil then
			bshow(path, true)
			bsetText(path .. ":name", l.name)
			bsetText(path .. ":info", savedRaceSex(l))
			bsetText(path .. ":sheet", l.sheet)
			bshow(path .. ":sel", S.Sel == l)
		else
			bshow(path, false)
		end
	end
	bsetText("p_saved:page", string.format(i18n.get("uiBuilderLookPage"), S.Page + 1, pages))
	bsetText("p_saved:f_count", string.format(i18n.get("uiBuilderSavedCount"), #S.List))
end

-- the preview and the texts of the selected look
function game:builderSavedRefreshSel()
	local S = game.BuilderSaved
	bshow("p_saved:confirm_delete", false)
	S.PendingDelete = false
	local l = S.Sel
	if l == nil then
		bsetText("p_saved:info", "")
		return
	end
	builderLookUnpack(SAVED_BRANCH, l.vpa, l.vpb, l.vpc, l.people)
	local char = bui("p_saved:scene:char")
	if char ~= nil then char.rotz = S.Rot end
	bsetText("p_saved:info", l.name .. NL .. savedRaceSex(l) .. NL .. l.sheet .. (l.mode ~= "" and (NL .. i18n.get(LOOK_MODE_KEYS[l.mode] or LOOK_MODE_KEYS[""])) or ""))
end

function game:builderSavedShow()
	savedEnsureLoaded()
	game:builderSavedRefreshList()
	game:builderSavedRefreshSel()
end

function game:builderSavedFilterChanged()
	local S = game.BuilderSaved
	S.Filter = string.lower(trim(bgetInput("p_saved:f_text")))
	S.Page = 0
	game:builderSavedRefreshList()
end

function game:builderSavedFilterClear()
	bsetInput("p_saved:f_text", "")
	game:builderSavedFilterChanged()
end

function game:builderSavedPage(delta)
	game.BuilderSaved.Page = game.BuilderSaved.Page + delta
	game:builderSavedRefreshList()
end

function game:builderSavedPick(i)
	local S = game.BuilderSaved
	local l = S.View[S.Page * SAVED_ROWS + i + 1]
	if l == nil then return end
	S.Sel = l
	bsetInput("p_saved:e_sname", l.name)
	game:builderSavedRefreshList()
	game:builderSavedRefreshSel()
end

function game:builderSavedRotate(delta)
	local S = game.BuilderSaved
	S.Rot = (S.Rot + delta + 360) % 360
	local char = bui("p_saved:scene:char")
	if char ~= nil then char.rotz = S.Rot end
end

local function savedRequireSel()
	if game.BuilderSaved.Sel == nil then
		status(i18n.get("uiBuilderSavedNone"))
		return nil
	end
	return game.BuilderSaved.Sel
end

-- the look goes in the Look tab, which is shown
function game:builderSavedUse()
	local l = savedRequireSel()
	if l == nil then return end
	lookEnsureReady()
	local L = game.BuilderLook
	L.People = l.people
	L.Male = l.male
	builderLookUnpack(LOOK_BRANCH, l.vpa, l.vpb, l.vpc, l.people)
	L.Mode = l.mode
	if LOOK_MODE_KEYS[L.Mode] == nil then L.Mode = "" end
	bsetInput("p_look:e_lname", l.name)
	game:builderShowPage("look")
	game:builderLookFillGrid()
	game:builderLookRefresh()
	status(string.format(i18n.get("uiBuilderSavedUsed"), l.name))
end

function game:builderSavedApply()
	local l = savedRequireSel()
	if l == nil then return end
	game:builderLookApplyCmd(l.sheet, l.vpa, l.vpb, l.vpc, l.mode)
end

function game:builderSavedPlace()
	local l = savedRequireSel()
	if l == nil then return end
	game:builderLookPlaceCmd(l.name, l.sheet, l.vpa, l.vpb, l.vpc, l.mode, nil)
end

local function savedFind(name)
	for _, l in ipairs(game.BuilderSaved.List) do
		if l.name == name then return l end
	end
	return nil
end

-- save the look of the Look tab under the name of its Name box (a look of that name is replaced)
function game:builderLookSave()
	savedEnsureLoaded()
	local S = game.BuilderSaved
	local L = game.BuilderLook
	local name = savedClean(bgetInput("p_look:e_lname"))
	if name == "" then status(i18n.get("uiBuilderEmptyField")) return end
	local vpa, vpb, vpc = builderLookPack(LOOK_BRANCH)
	local entry = { name = name, sheet = lookBaseSheet(), people = L.People, male = L.Male, vpa = vpa, vpb = vpb, vpc = vpc, ri = "", li = "", mode = L.Mode or "" }
	local old = savedFind(name)
	local replaced = old ~= nil
	if replaced then
		for i, l in ipairs(S.List) do
			if l == old then S.List[i] = entry break end
		end
		if S.Sel == old then S.Sel = entry end
	else
		table.insert(S.List, entry)
	end
	savedSort()
	if savedWrite() then
		status(string.format(i18n.get(replaced and "uiBuilderSavedReplaced" or "uiBuilderSavedSaved"), name))
	else
		status(i18n.get("uiBuilderSavedFail"))
	end
	game:builderSavedFillCombo()
end

function game:builderSavedRename()
	local l = savedRequireSel()
	if l == nil then return end
	local name = savedClean(bgetInput("p_saved:e_sname"))
	if name == "" then status(i18n.get("uiBuilderEmptyField")) return end
	local other = savedFind(name)
	if other ~= nil and other ~= l then status(string.format(i18n.get("uiBuilderSavedExists"), name)) return end
	l.name = name
	savedSort()
	if savedWrite() then
		status(string.format(i18n.get("uiBuilderSavedRenamed"), name))
	else
		status(i18n.get("uiBuilderSavedFail"))
	end
	game:builderSavedRefreshList()
	game:builderSavedRefreshSel()
	game:builderSavedFillCombo()
end

-- the first click asks for a confirmation (the "Confirm delete" button appears), the second one deletes
function game:builderSavedDelete()
	local l = savedRequireSel()
	if l == nil then return end
	game.BuilderSaved.PendingDelete = true
	bshow("p_saved:confirm_delete", true)
	status(string.format(i18n.get("uiBuilderSavedConfirm"), l.name))
end

function game:builderSavedConfirmDelete()
	local S = game.BuilderSaved
	bshow("p_saved:confirm_delete", false)
	if not S.PendingDelete or S.Sel == nil then return end
	S.PendingDelete = false
	local name = S.Sel.name
	for i, l in ipairs(S.List) do
		if l == S.Sel then table.remove(S.List, i) break end
	end
	S.Sel = nil
	if savedWrite() then
		status(string.format(i18n.get("uiBuilderSavedDeleted"), name))
	else
		status(i18n.get("uiBuilderSavedFail"))
	end
	game:builderSavedRefreshList()
	game:builderSavedRefreshSel()
	game:builderSavedFillCombo()
end
