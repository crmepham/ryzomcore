-- In this file we define functions that serves for bot_chat windows


------------------------------------------------------------------------------------------------------------
-- create the game namespace without reseting if already created in an other file.
if (game==nil) then
	game = {}
end


------------------------------------------------------------------------------------------------------------
-- called to construct guild flags background in the modal window
function game:bcCreateGuildInitFlags()

	local ui = getUICaller()

	for i = 0,14 do
		local uiBack = getUI(getUIId(ui) .. ':back' .. i)
		uiBack.image1.back = i+1
		uiBack.image1.symbol = 0
		uiBack.image1.color1 = runExpr('makeRGB(255,255,255)')
		uiBack.image1.color2 = runExpr('makeRGB(0,0,0)')
	end
end

------------------------------------------------------------------------------------------------------------
-- called when UI:TEMP:MISSION:MISSION_TYPE changed
-- trap some parts should be deprecated ... try to clean it up
function game:bcMissionsUpdate()

	local mt = getDbProp('UI:TEMP:MISSION:MISSION_TYPE')

	-- init bot_chat_missions title
	local title = 'uiBotChatMissions'
	if (mt == 3) then		title = 'uiBotChatZCCharges'
	elseif (mt == 4) then	title = 'uiBotChatBuilding'
	elseif (mt == 5) then	title = 'uiBotChatRMBuy'
	elseif (mt == 6) then	title = 'uiBotChatRMUpgrade'
	end
	local ui = getUI('ui:interface:bot_chat_missions')
	ui.title = title

	-- init desc
	title = 'uiSelectMission'
	if (mt == 3) then		title = 'uiSelectZCCharge'
	elseif (mt == 4) then	title = 'uiSelectBuilding'
	elseif (mt == 5) then	title = 'uiSelectRMBuy'
	elseif (mt == 6) then	title = 'uiSelectRMUpgrade'
	end
	ui.header_opened.mission_title.hardtext = title

	ui.header_opened.zc_duty.active = (mt == 3)
	ui.header_opened.xp_guild.active = ((mt == 5) or (mt == 6))

	-- init bot_chat_accept_mission title
	title = 'uiAcceptMission'
	if (mt == 3) then		title = 'uiAcceptZCCharge'
	elseif (mt == 4) then	title = 'uiAcceptBuilding'
	elseif (mt == 5) then	title = 'uiAcceptRMBuy'
	elseif (mt == 6) then	title = 'uiAcceptRMUpgrade'
	end
	ui = getUI('ui:interface:bot_chat_accept_mission')
	ui.title = title;
end


------------------------------------------------------------------------------------------------------------
-- Classic+ RESALE SETS (bot_chat_v4.xml: the RESALE SETS tab of bot_chat_trade, the windows resale_set and resale_set_new).
-- A set is several pieces (jewels or armour of one weight) sold together at one price. The client C++ provides
--   game.requestResaleSets()      asks the merchant for all its sets (up to 100, no paging; the page argument is ignored, 0 is passed);
--                                 the answer calls ResaleSets:onList() once
--   game.getResaleSetsInfo()      { count, types } (types: 1-based array of the set types the merchant trades: 0 jewel, 1 light, 2 medium, 3 heavy)
--   game.getResaleSet(i)          i from 0: { id, name, price, seller, type 0..3, mine, image, expiresIn, pieces = { {sheet, quality, name}, ... } }
--   game.buyResaleSet(id)         buys the set, or takes it back when it is the player's own; the list refreshes itself
--   game.sellResaleSet(type, name, imagePiece, price, { bagSlot, ... })  true, or false and a text id (the reason); then ResaleSets:onSold()
--   game.openResaleSetPiece(i, piece)  the item window of a piece (i: index in the list, piece from 0)
--   game.getResaleSetSlotItems(type, slot)  1-based array of the bag slots that fit a slot of the window to create a set
-- and fills the DB UI:TEMP:RESALE_SETS:<i>:IMAGE / PIECE:<k> (SHEET, QUALITY), i from 0 to 99, the icons are bound to (native tooltips).
-- Indexes are 0-based: the set in the page, the piece in its list, the image (the piece in the list passed to sellResaleSet).

ResaleSets = ResaleSets or {}

local RS_TAB = "ui:interface:bot_chat_trade:header_opened:trade_content:buy:sets_buy"
local RS_VIEW = "ui:interface:resale_set"
local RS_NEW = "ui:interface:resale_set_new"
local RS_NEW_DB = "UI:TEMP:RESALE_SET_NEW"
local RS_BAG = "SERVER:INVENTORY:BAG"
local RS_CHOOSE = "ui:interface:rs_choose"
-- the title of the window to create a set follows the type
local RS_TITLE_KEYS = { [0] = "uiResaleSetNewTitleJewel", "uiResaleSetNewTitleLight", "uiResaleSetNewTitleMedium", "uiResaleSetNewTitleHeavy" }
local RS_TYPE_KEYS = { [0] = "uiResaleSetTypeJewel", "uiResaleSetTypeLight", "uiResaleSetTypeMedium", "uiResaleSetTypeHeavy" }

-- the pieces of each type (0 jewels, 1 light, 2 medium, 3 heavy armour), in the order of the slots of the window. The list
-- passed to sellResaleSet holds the filled slots in this order.
local RS_PIECES = {
	[0] = { "Anklet", "Bracelet", "Diadem", "Earring", "Pendant", "Ring", "Anklet", "Bracelet", "Earring", "Ring" }, -- 6..9: the right hand
	[1] = { "Boots", "Gloves", "Pants", "Sleeves", "Vest" },
	[2] = { "Boots", "Gloves", "Pants", "Sleeves", "Vest" },
	[3] = { "Boots", "Gloves", "Pants", "Sleeves", "Vest", "Helmet" },
}

local rs = {
	info = nil,      -- game.getResaleSetsInfo() of the last list
	sets = {},       -- the sets of the list, index 0..count-1
	viewId = nil,    -- id of the set shown in the window resale_set
	viewIndex = nil, -- its index in the page
	new = { type = 0, bag = {}, types = { 0, 1, 2, 3 } }, -- the window to create a set: bag slot of each slot (1-based), the types offered (those of the merchant)
	setting = false, -- the drop-down of the window is being set by the script, not by the player
	choosing = nil,  -- the slot the pop-up of items is open for
}

-- a number as a whole number ("3", never "3.0"); other values as they are
RS_PIECE_DETAIL_ENABLED = true -- set to false to switch off the piece detail window

-- "Resale Time Left: 29 days, 23 hours." as the YOURS tab (uiBotChatResaleTimeLeft), from the seconds left of a set
local function rsTimeLeft(seconds)
	if seconds == nil then return "" end
	local s = math.max(0, math.floor(seconds))
	local txt = i18n.get("uiBotChatResaleTimeLeft")
	txt = string.gsub(txt, "%%d", string.format("%d", math.floor(s / 86400)))
	txt = string.gsub(txt, "%%h", string.format("%d", math.floor((s % 86400) / 3600)))
	return txt
end

local function rsStr(v)
	if type(v) == "number" then return string.format("%d", math.floor(v)) end
	return tostring(v)
end

-- a name cut to max characters with "..." (UTF-8 aware: never cuts inside a character)
local function rsTrunc(str, max)
	str = tostring(str or "")
	local starts = {}
	for i = 1, #str do
		local b = string.byte(str, i)
		if b < 128 or b >= 194 then starts[#starts + 1] = i end
	end
	if #starts <= max then return str end
	return string.sub(str, 1, starts[max - 3 + 1] - 1) .. "..."
end

local function rsFormat(key, a, b)
	local s = i18n.get(key)
	s = findReplaceAll(s, "%1", rsStr(a))
	if b ~= nil then s = findReplaceAll(s, "%2", rsStr(b)) end
	return s
end

-- a whole number with thousands separators: 1234567 -> "1,234,567"
local function rsNum(n)
	local s = string.format("%d", math.floor(n or 0))
	local out = s:reverse():gsub("(%d%d%d)", "%1,"):reverse()
	return (out:gsub("^,", ""))
end

local function rsPriceText(price)
	return rsFormat("uiResaleSetPrice", rsNum(price))
end

local function rsRequest()
	if game.requestResaleSets then game.requestResaleSets(0) end
end

-- the set types the merchant trades (getResaleSetsInfo().types, 1-based: 0 jewel, 1 light, 2 medium, 3 heavy); all four when it says nothing
local function rsTypesOffered()
	local out = {}
	local info = rs.info
	if game.getResaleSetsInfo then info = game.getResaleSetsInfo() end
	local types = nil
	if info ~= nil then types = info.types end
	if types == nil then return { 0, 1, 2, 3 } end
	for i = 1, #types do
		local t = math.floor(types[i])
		if RS_PIECES[t] ~= nil then out[#out + 1] = t end
	end
	return out
end

-- ---------------------------------------------------------------- the list in the tab

function game:rsRender()
	local list = getUI(RS_TAB .. ":list")
	if list == nil then return end
	list:clear()
	rs.sets = {}
	rs.info = nil
	if game.getResaleSetsInfo then rs.info = game.getResaleSetsInfo() end
	local count = 0
	if rs.info ~= nil then count = rs.info.count or 0 end
	local total = 0 -- height of the rows with the 2 px between them: no scrollbar when they all fit (3 jewel sets fit in 388)
	for i = 0, count - 1 do
		local st = game.getResaleSet(i)
		if st ~= nil then
			rs.sets[i] = st
			local bg = "255 255 255 0" -- as the RESALE list: no row background, only the hover and pushed highlight
			local g = createGroupInstance("rs_row", RS_TAB .. ":list", { id = "r" .. i, idx = rsStr(i), bg = bg, h = (#(st.pieces or {}) > 6) and "128" or "84" })
			if g ~= nil then
				g.name.hardtext = rsTrunc(st.name, 40)
				g.price.hardtext = rsPriceText(st.price)
				if st.mine then g.mine.hardtext = i18n.get("uiResaleSetMine") else g.mine.hardtext = "" end
				g.left.hardtext = rsTimeLeft(st.expiresIn)
				local n = #(st.pieces or {})
				for k = 0, 9 do g["p" .. k].active = (k < n) end
				list:addChild(g)
				if total > 0 then total = total + 2 end
				total = total + ((n > 6) and 128 or 84)
			end
		end
	end
	getUI(RS_TAB .. ":scroll_list").active = (total > 388)
	getUI(RS_TAB .. ":empty").active = (count == 0)
	-- the kinds of set this merchant trades: no Sell a set button when it trades none (types missing: all four, an older client)
	local sell = getUI(RS_TAB .. ":sell")
	if sell ~= nil then sell.active = (#rsTypesOffered() > 0) end
end

-- the tab was shown (the tab was clicked, or the window opened on it): ask for the list
function game:rsTabShown()
	rsRequest()
end

-- the SETS tab: only at merchants that trade sets. Hidden when the trade window opens, shown when the answer names set types
local RS_TAB_BUTTON = "ui:interface:bot_chat_trade:header_opened:trade_content:inventory_select_buy:tab"
local function rsShowTab(show)
	local tabs = getUI(RS_TAB_BUTTON)
	local button = getUI(RS_TAB_BUTTON .. ":tab3")
	if button == nil then return end
	if not show and tabs ~= nil and tabs.selection == 3 then tabs.selection = 0 end
	button.active = show
end

-- the MERCHANT tab: a Dye Master sells only what players sell, so the tab would always be empty there
local BOTCHAT_DYE_FLAG = 2 ^ 20 -- BOTCHATTYPE::DyeFlag (bot_chat_types.h)
local function rsShowMerchantTab()
	local first, second = getUI(RS_TAB_BUTTON .. ":tab0"), getUI(RS_TAB_BUTTON .. ":tab1")
	if first == nil or second == nil then return end
	local programs = getDbProp("LOCAL:TARGET:CONTEXT_MENU:PROGRAMMES")
	local dyeMaster = math.floor(programs / BOTCHAT_DYE_FLAG) % 2 == 1
	getUI(RS_TAB_BUTTON):updateCoords() -- the width of the tab is not known before its first layout
	first.active = not dyeMaster
	-- the tabs stand in a row, each at the right of the one before: the next one takes the place of the hidden one
	second.x = dyeMaster and -first.w_real or 0
end

function game:rsTradeOpened()
	rsShowMerchantTab()
	-- the server sends the set types of the merchant before it opens the trade page (the C++ clears them when a trade ends):
	-- the tab is right from the start; the list answer confirms it
	local info = game.getResaleSetsInfo and game.getResaleSetsInfo() or nil
	rsShowTab(info ~= nil and info.types ~= nil and #info.types > 0)
	rsRequest()
end

-- the C++ calls it when the list is in
function ResaleSets:onList()
	local info = game.getResaleSetsInfo and game.getResaleSetsInfo() or nil
	rsShowTab(info ~= nil and info.types ~= nil and #info.types > 0)
	game:rsRender()
	game:rsViewRefresh()
end

-- ---------------------------------------------------------------- the window of a set

local function rsViewSet()
	if rs.viewIndex == nil then return nil end
	return rs.sets[rs.viewIndex]
end

local function rsFillView()
	local st = rsViewSet()
	local win = getUI(RS_VIEW)
	if st == nil or win == nil then return end
	local c = RS_VIEW .. ":content"
	getUI(c .. ":name").hardtext = rsTrunc(st.name, 26)
	-- the name without its home shard: "Xymoros(mainland)" -> "Xymoros"
	local seller = string.gsub(st.seller or "", "%s*%(.-%)%s*$", "")
	getUI(c .. ":seller").hardtext = rsFormat("uiResaleSetSeller", seller)
	if st.mine then getUI(c .. ":mine").hardtext = i18n.get("uiResaleSetMine") else getUI(c .. ":mine").hardtext = "" end
	getUI(c .. ":price").hardtext = rsPriceText(st.price)
	if st.mine then getUI(c .. ":buy").hardtext = "uiResaleSetTakeBack" else getUI(c .. ":buy").hardtext = "uiResaleSetBuy" end
	-- the pieces in the slots of the equipment layout: the slot of the piece (0-based, as in the window to create a set), or the list order
	local t = st.type
	if RS_PIECES[t] == nil then t = 0 end
	local n = #RS_PIECES[t]
	rs.viewMap = {}
	local pieces = st.pieces or {}
	for i = 0, 9 do
		setDbProp64("UI:TEMP:RESALE_SET_VIEW:" .. i .. ":SHEET", 0)
		setDbProp64("UI:TEMP:RESALE_SET_VIEW:" .. i .. ":QUALITY", 0)
	end
	local function put(idx, slot)
		local p = pieces[idx + 1]
		rs.viewMap[slot + 1] = idx
		setDbProp64("UI:TEMP:RESALE_SET_VIEW:" .. rsStr(slot) .. ":SHEET", p.sheet or 0)
		setDbProp64("UI:TEMP:RESALE_SET_VIEW:" .. rsStr(slot) .. ":QUALITY", p.quality or 0)
	end
	-- first the pieces that say their slot, then (slot nil or -1, or taken) the others in list order in the first free slot
	local rest = {}
	for idx = 0, #pieces - 1 do
		local slot = pieces[idx + 1].slot
		if slot ~= nil then slot = math.floor(slot) end -- a number from C++ (0.0): "0.0" would name another DB node
		if slot ~= nil and slot >= 0 and slot < n and rs.viewMap[slot + 1] == nil then
			put(idx, slot)
		else
			rest[#rest + 1] = idx
		end
	end
	for _, idx in ipairs(rest) do
		for j = 0, n - 1 do
			if rs.viewMap[j + 1] == nil then put(idx, j); break end
		end
	end
	for _, jewel in ipairs({ true, false }) do
		for k = 0, (jewel and 9 or 5) do -- 10 jewel slots, 6 armour slots
			local ui = getUI(c .. ":" .. (jewel and "j" or "a") .. k)
			if ui ~= nil then
				-- the helmet slot of light and medium armour is shown greyed out
				ui.active = (jewel == (t == 0)) and (k < n or (not jewel and k == 5))
				if ui.off ~= nil then ui.off.active = (k >= n) end
			end
		end
	end
end

-- a set of the list was clicked (i from 0)
function game:rsOpenSet(i)
	local st = rs.sets[i]
	if st == nil then return end
	rs.viewId = st.id
	rs.viewIndex = i
	rsFillView()
	getUI(RS_VIEW).active = true
end

-- the list changed while the window is open: follow the set (its index may have changed), close when it is gone
function game:rsViewRefresh()
	if rs.viewId == nil then return end
	local win = getUI(RS_VIEW)
	if win == nil or not win.active then return end
	rs.viewIndex = nil
	for i = 0, (rs.info ~= nil and (rs.info.count or 0) or 0) - 1 do
		if rs.sets[i] ~= nil and rs.sets[i].id == rs.viewId then rs.viewIndex = i end
	end
	if rs.viewIndex == nil then
		game:rsCloseSet()
	else
		rsFillView()
	end
end

function game:rsCloseSet()
	rs.viewId = nil
	rs.viewIndex = nil
	local win = getUI(RS_VIEW)
	if win ~= nil then win.active = false end
end

-- a slot of the window of a set was clicked: the item window of the piece in it (nothing for an empty slot)
function game:rsViewClick(k)
	local idx = (rs.viewMap or {})[k + 1]
	if idx ~= nil then game:rsOpenPiece(idx) end
end

-- a piece of the window was clicked (idx from 0 in the list of the set): the normal item window
function game:rsOpenPiece(k)
	if RS_PIECE_DETAIL_ENABLED and rs.viewIndex ~= nil and game.openResaleSetPiece then
		game.openResaleSetPiece(rs.viewIndex, k)
	end
end

-- the Buy / Take back button: ask first
function game:rsBuyAsk()
	local st = rsViewSet()
	if st == nil then return end
	local text
	if st.mine then
		text = rsFormat("uiResaleSetConfirmTakeBack", st.name)
	else
		text = rsFormat("uiResaleSetConfirmBuy", st.name, rsNum(st.price))
	end
	validMessageBox(text, "lua", "game:rsBuyDo()", "", "", "ui:interface")
end

function game:rsBuyDo()
	if rs.viewId == nil then return end
	local id = rs.viewId
	game:rsCloseSet()
	if game.buyResaleSet then game.buyResaleSet(id) end
end

-- ---------------------------------------------------------------- the window to create a set

local function rsNewSlotCount()
	return #RS_PIECES[rs.new.type]
end

local function rsSlotDb(k, leaf)
	return RS_NEW_DB .. ":" .. k .. ":" .. leaf
end

-- the slot k of the window: a row of armour slots (a0..a5) or of jewel slots (j0..j5) according to the type
local function rsSlotUI(k, jewel)
	if jewel == nil then jewel = (rs.new.type == 0) end
	return getUI(RS_NEW .. ":content:" .. (jewel and "j" or "a") .. k)
end

-- show the state: the slots of the type, and the Sell button only when every slot is filled (full sets only)
local function rsNewUpdate()
	local n = rsNewSlotCount()
	local full = true
	for _, jewel in ipairs({ true, false }) do
		for k = 0, (jewel and 9 or 5) do
			local slot = rsSlotUI(k, jewel)
			if slot ~= nil then
				-- the helmet slot of light and medium armour is shown greyed out (no click, no drop: k >= the slot count)
				slot.active = (jewel == (rs.new.type == 0)) and (k < n or (not jewel and k == 5))
				if slot.off ~= nil then slot.off.active = (k >= n) end
			end
		end
	end
	for k = 0, n - 1 do
		if rs.new.bag[k + 1] == nil then full = false end
	end
	local sell = getUI(RS_NEW .. ":content:sell")
	if sell ~= nil then sell.frozen = not full end
end

local function rsNewClearSlot(k)
	rs.new.bag[k + 1] = nil
	setDbProp64(rsSlotDb(k, "SHEET"), 0)
	setDbProp64(rsSlotDb(k, "QUALITY"), 0)
	setDbProp64(rsSlotDb(k, "CHARAC_BUFFS"), 0)
end

local function rsNewError(text)
	getUI(RS_NEW .. ":content:error").hardtext = text or ""
end

local function rsTypeSelect(t)
	rs.setting = true
	getUI(RS_NEW .. ":content:type").selection = t
	rs.setting = false
end

-- the name/price/Sell column starts 20 px right of the slots: armour has 2 columns of slots, jewels 3 (slots 50 wide from x=8)
local function rsNewPlaceFields(t)
	local x = 8 + ((t == 0) and 3 or 2) * 50 + 20
	local c = RS_NEW .. ":content:"
	for _, id in ipairs({ "l_name", "name", "l_price", "coin", "sell", "error" }) do
		local ui = getUI(c .. id)
		if ui ~= nil then ui.x = x end
	end
	local price = getUI(c .. "price")
	if price ~= nil then price.x = x + 18 end
	local name = getUI(c .. "name")
	if name ~= nil then name.w = 440 - 20 - x end
	local win = getUI(RS_NEW)
	if win ~= nil then win:invalidateCoords() end
end

local function rsNewReset(t)
	rs.new.type = t
	for k = 0, 9 do rsNewClearSlot(k) end
	rsNewError("")
	getUI(RS_NEW).title = RS_TITLE_KEYS[t]
	rsNewPlaceFields(t)
	rsNewUpdate()
end

function game:rsCreateOpen()
	local combo = getUI(RS_NEW .. ":content:type")
	rs.setting = true
	combo:resetTexts()
	local types = rsTypesOffered()
	if #types == 0 then return end
	rs.new.types = types
	for i = 1, #types do combo:addText(i18n.get(RS_TYPE_KEYS[types[i]])) end
	-- one type only: no choice to make
	combo.active = (#types > 1)
	rs.setting = false
	rsTypeSelect(0)
	rsNewReset(types[1])
	getUI(RS_NEW .. ":content:name:eb").input_string = ""
	getUI(RS_NEW .. ":content:price:eb").input_string = ""
	getUI(RS_NEW).active = true
end

function game:rsCloseNew()
	local win = getUI(RS_NEW)
	if win ~= nil then win.active = false end
end

-- another type was chosen in the drop-down: the slots change, so they are emptied
function game:rsTypeChanged()
	if rs.setting then return end
	local t = rs.new.types[getUI(RS_NEW .. ":content:type").selection + 1]
	if t == nil or RS_PIECES[t] == nil then return end
	rsNewReset(t)
end

-- the bag slot (number) an item dragged on a slot comes from, nil when it is not a bag item
local function rsBagSlotOf(src)
	local ctrl = getUI(src)
	if ctrl == nil then return nil end
	local branch = ctrl.sheet
	if type(branch) ~= "string" then return nil end
	local n = branch:match("^" .. RS_BAG .. ":(%d+)$")
	if n == nil then return nil end
	if getDbProp64(branch .. ":SHEET") == 0 then return nil end
	return tonumber(n), branch
end

-- an item is dragged over slot k: only the items of the bag, only the slots of the type
function game:rsCanDrop(k, src)
	if k >= rsNewSlotCount() then return end
	if rsBagSlotOf(src) ~= nil then getUICaller().can_drop = true end
end

-- put the bag item (bag slot number, DB branch) in slot k
local function rsFill(k, bag, branch)
	-- the same item cannot be in two slots: it moves
	for j = 0, 9 do
		if j ~= k and rs.new.bag[j + 1] == bag then rsNewClearSlot(j) end
	end
	rs.new.bag[k + 1] = bag
	setDbProp64(rsSlotDb(k, "SHEET"), getDbProp64(branch .. ":SHEET"))
	setDbProp64(rsSlotDb(k, "QUALITY"), getDbProp64(branch .. ":QUALITY"))
	setDbProp64(rsSlotDb(k, "CHARAC_BUFFS"), getDbProp64(branch .. ":CHARAC_BUFFS"))
	rsNewError("")
	rsNewUpdate()
end

-- the item was dropped on slot k
function game:rsDrop(k, src)
	if k >= rsNewSlotCount() then return end
	local bag, branch = rsBagSlotOf(src)
	if bag == nil then return end
	rsFill(k, bag, branch)
end

-- the bag slots whose item fits slot k: the C++ list, or (without it) the armor or jewel items of the bag
local function rsSlotItems(k)
	local out = {}
	if game.getResaleSetSlotItems then
		local list = game.getResaleSetSlotItems(rs.new.type, k) or {}
		for i = 1, #list do out[#out + 1] = list[i] end
	else
		local family = "ARMOR"
		if rs.new.type == 0 then family = "JEWELRY" end
		for n = 0, 499 do
			local sheet = getDbProp64(RS_BAG .. ":" .. n .. ":SHEET")
			if sheet ~= 0 and getSheetFamily(getSheetName(sheet)) == family then out[#out + 1] = n end
		end
	end
	-- not those already in another slot
	local res = {}
	for i = 1, #out do
		local used = false
		for j = 0, 9 do
			if j ~= k and rs.new.bag[j + 1] == out[i] then used = true end
		end
		if not used then res[#res + 1] = out[i] end
	end
	return res
end

-- click on an empty slot: the pop-up of the items that fit (as the one of the empty slots of the equipment, bag_choose)
local function rsChooseOpen(k)
	local items = rsSlotItems(k)
	local list = getUI(RS_CHOOSE .. ":list")
	list:clear()
	rs.choosing = k
	-- the first cell is the empty choice, then the items, 4 cells a row
	local cells = { -1 }
	for i = 1, #items do cells[#cells + 1] = items[i] end
	local rows = math.floor((#cells + 3) / 4)
	for r = 0, rows - 1 do
		local args = { id = "r" .. r }
		for c = 0, 3 do args["n" .. c] = rsStr(cells[r * 4 + c + 1] or 0) end
		local g = createGroupInstance(r == 0 and "rs_choice_row0" or "rs_choice_row", RS_CHOOSE .. ":list", args)
		if g ~= nil then
			for c = 0, 3 do
				if not (r == 0 and c == 0) then g["c" .. c].active = (cells[r * 4 + c + 1] ~= nil) end
			end
			list:addChild(g)
		end
	end
	local shown = math.min(rows, 6)
	-- a list's visible height is its max_h (taken from the xml h when loaded); its h follows its rows
	list.max_h = shown * 44
	getUI(RS_CHOOSE).h = shown * 44 + 8
	getUI(RS_CHOOSE .. ":scroll_list").active = (rows > 6)
	runAH(getUI(RS_NEW .. ":content:" .. (rs.new.type == 0 and "j" or "a") .. k .. ":s"), "enter_modal", "group=" .. RS_CHOOSE)
end

-- an item of the pop-up was chosen (bag slot number)
function game:rsChoose(bag)
	local k = rs.choosing
	runAH(nil, "leave_modal", "")
	rs.choosing = nil
	if k == nil or k >= rsNewSlotCount() then return end
	if bag == -1 then
		-- the empty choice
		rsNewClearSlot(k)
		rsNewUpdate()
		return
	end
	if bag == nil or getDbProp64(RS_BAG .. ":" .. bag .. ":SHEET") == 0 then return end
	rsFill(k, bag, RS_BAG .. ":" .. bag)
end

-- click on a slot, empty or filled: the pop-up (its first choice empties the slot)
function game:rsSlotClick(k)
	if k >= rsNewSlotCount() then return end
	rsChooseOpen(k)
end

function game:rsSell()
	rsNewError("")
	local bags = {}
	for k = 1, rsNewSlotCount() do
		if rs.new.bag[k] ~= nil then bags[#bags + 1] = rs.new.bag[k] end
	end
	-- full sets only
	if #bags < rsNewSlotCount() then rsNewError(i18n.get("uiResaleSetErrTooFew")); return end
	local name = getUI(RS_NEW .. ":content:name:eb").input_string or ""
	name = name:gsub("[\r\n]", " "):gsub("^%s+", ""):gsub("%s+$", "")
	if name == "" then rsNewError(i18n.get("uiResaleSetErrName")); return end
	local price = tonumber(getUI(RS_NEW .. ":content:price:eb").input_string or "")
	if price == nil or price < 1 then rsNewError(i18n.get("uiResaleSetErrPrice")); return end
	if not game.sellResaleSet then return end
	local ok, reason = game.sellResaleSet(rs.new.type, name, 0, math.floor(price), bags)
	if not ok then
		if type(reason) == "string" and reason ~= "" then rsNewError(i18n.get(reason)) end
	end
end

-- the C++ calls it when the server accepted the set
function ResaleSets:onSold()
	game:rsCloseNew()
	rsRequest()
end

-- the trade window closes: the windows of the sets go with it
function game:rsCloseAll()
	game:rsCloseSet()
	game:rsCloseNew()
end
