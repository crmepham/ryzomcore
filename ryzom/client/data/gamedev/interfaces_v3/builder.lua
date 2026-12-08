------------------------------------------------------------------------------------------------------------
-- Classic+ dev Builder window (builder.xml): place and edit merchant NPCs, their shop included.
--
-- The window does no editing itself: every button sends one of the builder commands of the server through
-- "/a" (builderPlaceAt, builderMove, builderDelete, builderName, builderSheet, builderChat, builderList, builderInfo, see
-- builder_tool.cpp of the EGS), and the server answers with the new state of what was touched (BUILDER:STATE), that the
-- client gives to game:builderState(). The format of that text is described in builder_tool.cpp:
--   bot <alias> <name> <sheet> <x> <y> <z> <heading> <file>   the selected bot, starts a new selection
--   chat <index> <text>                                        a chat parameter of that bot (index from 0)
--   look <sheet> <vpa> <vpb> <vpc> <ri> <li> <mode>            the look of that bot (decimal visual properties, "" if unset; mode SIT, REST or "")
--   gone <alias>                                               the bot was deleted
--   nearbegin / near <alias> <name> <sheet> <distance>         the list of nearby bots
--   msg <text>                                                 status line
-- Lines end with LF, fields are separated by TAB.
------------------------------------------------------------------------------------------------------------

game.Builder =
{
	Bot = nil,            -- the selected bot: { alias, name, sheet, x, y, z, heading, file }
	Chat = {},            -- its chat parameters as sent by the server (1 based here, the server index is i - 1)
	Near = {},            -- the nearby bots: { alias, name, sheet, dist }
	Lists = { items = {}, shops = {}, ops = {}, others = {} },  -- the chat parameters by kind: { idx = server index, text, ... }
	PendingDelete = false,
	ComboInit = false,
	MaxNear = 8,
	MaxRows = { items = 12, shops = 3, ops = 4, others = 3 },
	ItemFactions = { "none", "kami", "karavan", "fyros", "matis", "tryker", "zorai" },
	AltarFactions = { "kami", "karavan", "neutral" }
}

local BLD_ROOT = "ui:interface:builder"
local BLD_MIN_W = 900   -- the size the window is raised to when opened (it can be dragged down to 320x160 meanwhile), default 900x560
local BLD_MIN_H = 490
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

function game:builderRefreshNear()
	local b = game.Builder
	for i = 0, b.MaxNear - 1 do
		local n = b.Near[i + 1]
		local path = "p_npc:n" .. tostring(i)
		if n ~= nil then
			bshow(path, true)
			bsetText(path .. ":name", n.name)
			bsetText(path .. ":sheet", n.sheet)
			bsetText(path .. ":dist", string.format("%.0f m", n.dist))
		else
			bshow(path, false)
		end
	end
end

function game:builderRefreshSelected()
	local b = game.Builder
	if b.Bot == nil then
		bsetText("p_npc:sel_info", i18n.get("uiBuilderNoSelection"))
		bsetInput("p_npc:e_name", "")
		bsetInput("p_npc:e_sheet", "")
	else
		local bot = b.Bot
		bsetText("p_npc:sel_info", string.format("%s  %s  %s  (%.1f, %.1f, %.1f)  %s", bot.alias, bot.name, bot.sheet, bot.x, bot.y, bot.z, bot.file))
		bsetInput("p_npc:e_name", bot.name)
		bsetInput("p_npc:e_sheet", bot.sheet)
	end
	if b.Bot == nil then
		bsetText("sel_top", "")
	else
		bsetText("sel_top", b.Bot.name .. " " .. b.Bot.alias)
	end
	b.PendingDelete = false
	bshow("p_npc:confirm_delete", false)
	-- the bot that a drag in the world turns or moves (builderToolDrag, commands.cpp)
	if b.Bot == nil then
		builderDragBot("", "", 0, 0, 0, 0)
	else
		builderDragBot(b.Bot.alias, b.Bot.name, b.Bot.x, b.Bot.y, b.Bot.z, b.Bot.heading)
	end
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
	b.Lists = { items = {}, shops = {}, ops = {}, others = {} }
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
	end
end

-- item:<sheet> <quality> [price] [faction] [faction points]
local function parseItem(text)
	local tail = string.match(text, "^%s*[^:]*:(.*)$") or ""
	local w = words(tail)
	return { sheet = w[1] or "", q = w[2] or "", price = w[3] or "", faction = w[4] or "", points = w[5] or "" }
end

function game:builderRefreshShop()
	local b = game.Builder
	local hidden = 0

	-- the items table
	for i = 1, b.MaxRows.items do
		local path = "p_items:r" .. tostring(i - 1)
		local entry = b.Lists.items[i]
		if entry ~= nil then
			local it = parseItem(entry.text)
			bshow(path, true)
			bsetInput(path .. ":sheet", it.sheet)
			bsetInput(path .. ":q", it.q)
			bsetInput(path .. ":price", it.price)
			bsetInput(path .. ":faction", it.faction)
			bsetInput(path .. ":points", it.points)
		else
			bshow(path, false)
		end
	end
	hidden = #b.Lists.items - b.MaxRows.items
	if hidden > 0 then
		bsetText("p_items:t_items", i18n.get("uiBuilderItems") .. "  " .. string.format(i18n.get("uiBuilderMoreHidden"), hidden))
	else
		bsetText("p_items:t_items", i18n.get("uiBuilderItems"))
	end

	-- the text lists: shop types, options, other parameters
	local blocks = { { "shops", "s" }, { "ops", "o" }, { "others", "x" } }
	for k = 1, 3 do
		local kind = blocks[k][1]
		local prefix = blocks[k][2]
		for i = 1, b.MaxRows[kind] do
			local path = "p_shop:" .. prefix .. tostring(i - 1)
			local entry = b.Lists[kind][i]
			if entry ~= nil then
				bshow(path, true)
				bsetText(path .. ":txt", entry.text)
			else
				bshow(path, false)
			end
		end
	end
end

function game:builderInitCombos()
	local b = game.Builder
	if b.ComboInit then return end
	local cf = bui("p_items:a_faction")
	local ca = bui("p_shop:a_altar")
	if cf == nil or ca == nil then return end
	b.ComboInit = true

	cf:resetTexts()
	for i = 1, #b.ItemFactions do
		if i == 1 then
			cf:addText(i18n.get("uiBuilderNone"))
		else
			cf:addText(b.ItemFactions[i])
		end
	end
	cf.selection = 0

	ca:resetTexts()
	for i = 1, #b.AltarFactions do
		ca:addText(b.AltarFactions[i])
	end
	ca.selection = 0
end

function game:builderShowPage(page)
	bshow("p_npc", page == "npc")
	bshow("p_items", page == "items")
	bshow("p_shop", page == "shop")
	bshow("p_look", page == "look")
	bshow("p_saved", page == "saved")
	if page == "look" then game:builderLookShow() end
	if page == "saved" then game:builderSavedShow() end
	if page == "npc" then game:builderSavedFillCombo() end
	if page == "items" then game:builderItemsShow() end
end

------------------------------------------------------------------------------------------------------------
-- opening and server state

function game:builderOpen()
	local ui = getUI(BLD_ROOT)
	if ui == nil then return end
	game:builderInitCombos()
	game:builderSavedFillCombo()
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
	game:builderRefresh()
end

-- the state of the server (BUILDER:STATE), see the format at the top of this file
function game:builderState(text)
	local b = game.Builder
	local botChanged = false
	local chatChanged = false
	local nearChanged = false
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
				b.Bot = { alias = f[2] or "", name = f[3] or "", sheet = f[4] or "", x = tonumber(f[5]) or 0, y = tonumber(f[6]) or 0,
					z = tonumber(f[7]) or 0, heading = tonumber(f[8]) or 0, file = f[9] or "" }
				b.Chat = {}
				b.BotLook = nil
				botChanged = true
				chatChanged = true
			elseif kind == "look" then
				b.BotLook = { sheet = f[2] or "", vpa = f[3] or "", vpb = f[4] or "", vpc = f[5] or "", ri = f[6] or "", li = f[7] or "", mode = f[8] or "" }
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
			elseif kind == "nearbegin" then
				b.Near = {}
				nearChanged = true
			elseif kind == "near" then
				table.insert(b.Near, { alias = f[2] or "", name = f[3] or "", sheet = f[4] or "", dist = tonumber(f[5]) or 0 })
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
	if msg ~= nil then status(msg) end
	-- a new selection: the Look tab shows the look of that bot
	if botChanged and b.Bot ~= nil then game:builderLookLoad(true) end
end

------------------------------------------------------------------------------------------------------------
-- NPC section

function game:builderRefresh()
	adminCmd("builderList")
end

function game:builderSelectNear(i)
	local n = game.Builder.Near[i + 1]
	if n == nil then return end
	adminCmd("builderInfo", n.alias)
end

-- select the NPC that the player targets (click it in the world first)
function game:builderSelectTarget()
	adminCmd("builderTarget")
end

function game:builderInfo()
	if not requireBot() then return end
	adminCmd("builderInfo", game.Builder.Bot.alias)
end

function game:builderRename()
	if not requireBot() then return end
	local name = trim(bgetInput("p_npc:e_name"))
	if name == "" then status(i18n.get("uiBuilderEmptyField")) return end
	adminCmd("builderName", game.Builder.Bot.alias, name)
end

function game:builderChangeSheet()
	if not requireBot() then return end
	local sheet = trim(bgetInput("p_npc:e_sheet"))
	if sheet == "" then status(i18n.get("uiBuilderEmptyField")) return end
	adminCmd("builderSheet", game.Builder.Bot.alias, sheet)
end

-- arm the click that moves the NPC (/buildermove)
function game:builderMove()
	if not requireBot() then return end
	runCommand("buildermove", game.Builder.Bot.alias)
end

-- the first click asks for a confirmation, the second one deletes
function game:builderDelete()
	if not requireBot() then return end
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

-- add a chat parameter: prefix .. the text of the edit box (the prefix is not repeated if it was typed)
function game:builderAddRaw(prefix, editId)
	if not requireBot() then return end
	local page = "p_shop:"
	local value = trim(bgetInput(page .. editId))
	if value == "" then status(i18n.get("uiBuilderEmptyField")) return end
	local text = value
	if prefix ~= "" and string.lower(string.sub(value, 1, string.len(prefix))) ~= prefix then
		text = prefix .. value
	end
	adminCmd("builderChat", game.Builder.Bot.alias, "add", text)
	bsetInput(page .. editId, "")
end

-- op:altar:<kami|karavan|neutral>[:<fame value>]
function game:builderAddAltar()
	if not requireBot() then return end
	local combo = bui("p_shop:a_altar")
	local faction = game.Builder.AltarFactions[combo.selection + 1]
	if faction == nil then return end
	local text = "op:altar:" .. faction
	local fame = trim(bgetInput("p_shop:a_altar_fame"))
	if fame ~= "" then
		if tonumber(fame) == nil then status(i18n.get("uiBuilderBadNumber")) return end
		text = text .. ":" .. fame
	end
	adminCmd("builderChat", game.Builder.Bot.alias, "add", text)
	bsetInput("p_shop:a_altar_fame", "")
end

-- remove the k-th entry (1 based) of a list of chat parameters
function game:builderChatRemove(kind, k)
	if not requireBot() then return end
	local entry = game.Builder.Lists[kind][k]
	if entry == nil then return end
	adminCmd("builderChat", game.Builder.Bot.alias, "del", tostring(entry.idx))
end

-- item:<sheet> <quality> [price] [faction] [faction points] from the fields; nil and a message if they are not valid
local function buildItem(sheet, q, price, faction, points)
	sheet = trim(sheet)
	q = trim(q)
	price = trim(price)
	faction = trim(faction)
	points = trim(points)
	if string.lower(faction) == "none" then faction = "" end
	if sheet == "" or q == "" then
		status(i18n.get("uiBuilderEmptyField"))
		return nil
	end
	if tonumber(q) == nil or (price ~= "" and tonumber(price) == nil) or (points ~= "" and tonumber(points) == nil) then
		status(i18n.get("uiBuilderBadNumber"))
		return nil
	end
	local text = "item:" .. sheet .. " " .. q
	if faction ~= "" then
		if points == "" then
			status(i18n.get("uiBuilderEmptyField"))
			return nil
		end
		-- the price comes before the faction: -1 is "the standard price"
		if price == "" then price = "-1" end
		text = text .. " " .. price .. " " .. faction .. " " .. points
	elseif price ~= "" then
		text = text .. " " .. price
	end
	return text
end

function game:builderItemAdd()
	if not requireBot() then return end
	local combo = bui("p_items:a_faction")
	local faction = game.Builder.ItemFactions[combo.selection + 1] or "none"
	local text = buildItem(bgetInput("p_items:a_sheet"), bgetInput("p_items:a_q"), bgetInput("p_items:a_price"), faction, bgetInput("p_items:a_points"))
	if text == nil then return end
	adminCmd("builderChat", game.Builder.Bot.alias, "add", text)
end

-- apply the fields of row k (1 based) of the items table
function game:builderItemSet(k)
	if not requireBot() then return end
	local entry = game.Builder.Lists.items[k]
	if entry == nil then return end
	local path = "p_items:r" .. tostring(k - 1)
	local text = buildItem(bgetInput(path .. ":sheet"), bgetInput(path .. ":q"), bgetInput(path .. ":price"), bgetInput(path .. ":faction"), bgetInput(path .. ":points"))
	if text == nil then return end
	adminCmd("builderChat", game.Builder.Bot.alias, "set", tostring(entry.idx), text)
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
				table.insert(list, { index = tonumber(f[1]) or 0, sheet = f[2] or "", id = tonumber(f[3]) or 0 })
			end
		end
		L.Items[ck] = list
	end
	return list
end

local function lookClamp(v, lo, hi)
	if v < lo then return lo end
	if v > hi then return hi end
	return v
end

-- the page of the grid and the icons
function game:builderLookFillGrid()
	local L = game.BuilderLook
	local items = lookItems(L.Slot)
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
	local it = lookItems(L.Slot)[L.Page * LOOK_PER_PAGE + i + 1]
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
	local I = game.BuilderItems
	if not I.Ready then
		I.Ready = true
		itemBody()
		game:builderItemSearch()
	end
	game:builderItemRefreshPreview()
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
