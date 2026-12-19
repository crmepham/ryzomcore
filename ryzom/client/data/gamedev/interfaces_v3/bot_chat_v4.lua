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
--   game.requestResaleSets(page)  asks the merchant for a page (20 sets); the answer calls ResaleSets:onList()
--   game.getResaleSetsInfo()      { total, page, count, hasNext }
--   game.getResaleSet(i)          i from 0: { id, name, price, seller, type 0..3, mine, image, expiresIn, pieces = { {sheet, quality, name}, ... } }
--   game.buyResaleSet(id)         buys the set, or takes it back when it is the player's own; the list refreshes itself
--   game.sellResaleSet(type, name, imagePiece, price, { bagSlot, ... })  true, or false and a text id (the reason); then ResaleSets:onSold()
--   game.openResaleSetPiece(i, piece)  the item window of a piece (i: index in the page, piece from 0)
-- and fills the DB UI:TEMP:RESALE_SETS:<i>:IMAGE / PIECE:<k> (SHEET, QUALITY) the icons are bound to (native tooltips).
-- Indexes are 0-based: the set in the page, the piece in its list, the image (the piece in the list passed to sellResaleSet).

ResaleSets = ResaleSets or {}

local RS_TAB = "ui:interface:bot_chat_trade:header_opened:trade_content:buy:sets_buy"
local RS_VIEW = "ui:interface:resale_set"
local RS_NEW = "ui:interface:resale_set_new"
local RS_NEW_DB = "UI:TEMP:RESALE_SET_NEW"
local RS_BAG = "SERVER:INVENTORY:BAG"

-- the pieces of each type (0 jewels, 1 light, 2 medium, 3 heavy armour), in the order of the slots of the window. The list
-- passed to sellResaleSet holds the filled slots in this order.
local RS_PIECES = {
	[0] = { "Anklet", "Bracelet", "Diadem", "Earring", "Pendant", "Ring" },
	[1] = { "Boots", "Gloves", "Pants", "Sleeves", "Vest" },
	[2] = { "Boots", "Gloves", "Pants", "Sleeves", "Vest" },
	[3] = { "Boots", "Gloves", "Pants", "Sleeves", "Vest", "Helmet" },
}

local rs = {
	page = 0,        -- the page asked for
	info = nil,      -- game.getResaleSetsInfo() of the last list
	sets = {},       -- the sets of the page, index 0..count-1
	viewId = nil,    -- id of the set shown in the window resale_set
	viewIndex = nil, -- its index in the page
	new = { type = 0, bag = {}, image = nil }, -- the window to create a set: bag slot of each slot (1-based), the slot chosen as image
	setting = false, -- the tab of the window is being set by the script, not by the player
}

local function rsFormat(key, a, b)
	local s = i18n.get(key)
	s = findReplaceAll(s, "%1", tostring(a))
	if b ~= nil then s = findReplaceAll(s, "%2", tostring(b)) end
	return s
end

-- a whole number with thousands separators: 1234567 -> "1,234,567"
local function rsNum(n)
	local s = tostring(math.floor(n or 0))
	local out = s:reverse():gsub("(%d%d%d)", "%1,"):reverse()
	return (out:gsub("^,", ""))
end

local function rsPriceText(price)
	return rsFormat("uiResaleSetPrice", rsNum(price))
end

local function rsRequest(page)
	if game.requestResaleSets then game.requestResaleSets(page) end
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
	for i = 0, count - 1 do
		local st = game.getResaleSet(i)
		if st ~= nil then
			rs.sets[i] = st
			local bg = "0 0 0 70"
			if st.mine then bg = "40 70 30 110"
			elseif i % 2 == 1 then bg = "255 255 255 14" end
			local g = createGroupInstance("rs_row", RS_TAB .. ":list", { id = "r" .. i, idx = tostring(i), bg = bg })
			if g ~= nil then
				g.name.hardtext = st.name
				g.price.hardtext = rsPriceText(st.price)
				if st.mine then g.mine.hardtext = i18n.get("uiResaleSetMine") else g.mine.hardtext = "" end
				local n = #(st.pieces or {})
				for k = 0, 5 do g["p" .. k].active = (k < n) end
				list:addChild(g)
			end
		end
	end
	local page = 0
	local hasNext = false
	if rs.info ~= nil then
		page = rs.info.page or 0
		hasNext = rs.info.hasNext and true or false
	end
	rs.page = page
	getUI(RS_TAB .. ":empty").active = (count == 0)
	getUI(RS_TAB .. ":page").hardtext = rsFormat("uiResaleSetPage", page + 1)
	getUI(RS_TAB .. ":prev").active = (page > 0)
	getUI(RS_TAB .. ":next").active = hasNext
end

-- the tab was shown (the tab was clicked, or the window opened on it): ask for the page
function game:rsTabShown()
	rsRequest(rs.page)
end

-- the Prev / Next buttons
function game:rsPage(delta)
	local page = rs.page + delta
	if page < 0 then return end
	if delta > 0 and not (rs.info ~= nil and rs.info.hasNext) then return end
	rs.page = page
	rsRequest(page)
end

-- the C++ calls it when a page arrives
function ResaleSets:onList()
	game:rsRender()
	-- a page that emptied (the last set of it bought): go back one page
	if rs.info ~= nil and (rs.info.count or 0) == 0 and (rs.info.page or 0) > 0 then
		rs.page = rs.info.page - 1
		rsRequest(rs.page)
	end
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
	getUI(c .. ":name").hardtext = st.name
	getUI(c .. ":seller").hardtext = rsFormat("uiResaleSetSeller", st.seller or "")
	if st.mine then getUI(c .. ":mine").hardtext = i18n.get("uiResaleSetMine") else getUI(c .. ":mine").hardtext = "" end
	getUI(c .. ":price").hardtext = rsPriceText(st.price)
	if st.mine then getUI(c .. ":buy").hardtext = "uiResaleSetTakeBack" else getUI(c .. ":buy").hardtext = "uiResaleSetBuy" end
	local list = getUI(c .. ":pieces")
	list:clear()
	for k = 0, #(st.pieces or {}) - 1 do
		local p = st.pieces[k + 1]
		local bg = "0 0 0 70"
		if k % 2 == 1 then bg = "255 255 255 14" end
		local g = createGroupInstance("rs_piece_row", c .. ":pieces", { id = "r" .. k, idx = tostring(rs.viewIndex), k = tostring(k), bg = bg })
		if g ~= nil then
			g.name.hardtext = p.name
			g.quality.hardtext = rsFormat("uiResaleSetQuality", p.quality)
			list:addChild(g)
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

-- a piece of the window was clicked (k from 0): the normal item window
function game:rsOpenPiece(k)
	if rs.viewIndex ~= nil and game.openResaleSetPiece then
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

-- show the state: the slots of the type, their names, the item in each, the image piece
local function rsNewUpdate()
	local n = rsNewSlotCount()
	for k = 0, 5 do
		local slot = getUI(RS_NEW .. ":content:slot" .. k)
		if slot ~= nil then
			slot.active = (k < n)
			if k < n then
				slot.label.hardtext = i18n.get("uiResaleSetPiece" .. RS_PIECES[rs.new.type][k + 1])
				slot.hl.active = (rs.new.image == k + 1 and rs.new.bag[k + 1] ~= nil)
			end
		end
	end
end

local function rsNewClearSlot(k)
	rs.new.bag[k + 1] = nil
	setDbProp64(rsSlotDb(k, "SHEET"), 0)
	setDbProp64(rsSlotDb(k, "QUALITY"), 0)
end

-- the image is the first filled slot when the one chosen is empty
local function rsNewFixImage()
	if rs.new.image ~= nil and rs.new.bag[rs.new.image] ~= nil then return end
	rs.new.image = nil
	for k = 1, rsNewSlotCount() do
		if rs.new.bag[k] ~= nil then rs.new.image = k; break end
	end
end

local function rsNewError(text)
	getUI(RS_NEW .. ":content:error").hardtext = text or ""
end

local function rsNewReset(t)
	rs.new.type = t
	rs.new.image = nil
	for k = 0, 5 do rsNewClearSlot(k) end
	rsNewError("")
	rsNewUpdate()
end

function game:rsCreateOpen()
	rsNewReset(0)
	rs.setting = true
	getUI(RS_NEW .. ":header_opened:types").selection = 0
	rs.setting = false
	getUI(RS_NEW .. ":content:name").input_string = ""
	getUI(RS_NEW .. ":content:price").input_string = ""
	getUI(RS_NEW).active = true
end

function game:rsCloseNew()
	local win = getUI(RS_NEW)
	if win ~= nil then win.active = false end
end

-- the tab of the type was clicked: the slots change, so they are emptied
function game:rsTypeChanged(t)
	if rs.setting then return end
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

-- the item was dropped on slot k
function game:rsDrop(k, src)
	if k >= rsNewSlotCount() then return end
	local bag, branch = rsBagSlotOf(src)
	if bag == nil then return end
	-- the same item cannot be in two slots: it moves
	for j = 0, 5 do
		if j ~= k and rs.new.bag[j + 1] == bag then rsNewClearSlot(j) end
	end
	rs.new.bag[k + 1] = bag
	setDbProp64(rsSlotDb(k, "SHEET"), getDbProp64(branch .. ":SHEET"))
	setDbProp64(rsSlotDb(k, "QUALITY"), getDbProp64(branch .. ":QUALITY"))
	rsNewFixImage()
	rsNewError("")
	rsNewUpdate()
end

-- right click: empties the slot
function game:rsClear(k)
	rsNewClearSlot(k)
	rsNewFixImage()
	rsNewUpdate()
end

-- left click on a filled slot: this piece is the image of the set
function game:rsPickImage(k)
	if rs.new.bag[k + 1] == nil then return end
	rs.new.image = k + 1
	rsNewUpdate()
end

function game:rsSell()
	rsNewError("")
	local bags = {}
	local image = nil
	for k = 1, rsNewSlotCount() do
		if rs.new.bag[k] ~= nil then
			bags[#bags + 1] = rs.new.bag[k]
			if rs.new.image == k then image = #bags - 1 end
		end
	end
	if #bags < 2 then rsNewError(i18n.get("uiResaleSetErrPieces")); return end
	if image == nil then image = 0 end
	local name = getUI(RS_NEW .. ":content:name").input_string or ""
	name = name:gsub("[\r\n]", " "):gsub("^%s+", ""):gsub("%s+$", "")
	if name == "" then rsNewError(i18n.get("uiResaleSetErrName")); return end
	local price = tonumber(getUI(RS_NEW .. ":content:price").input_string or "")
	if price == nil or price < 1 then rsNewError(i18n.get("uiResaleSetErrPrice")); return end
	if not game.sellResaleSet then return end
	local ok, reason = game.sellResaleSet(rs.new.type, name, image, math.floor(price), bags)
	if not ok then
		if type(reason) == "string" and reason ~= "" then rsNewError(i18n.get(reason)) end
	end
end

-- the C++ calls it when the server accepted the set
function ResaleSets:onSold()
	game:rsCloseNew()
	rsRequest(rs.page)
end

-- the trade window closes: the windows of the sets go with it
function game:rsCloseAll()
	game:rsCloseSet()
	game:rsCloseNew()
	rs.page = 0
end
