-- Classic+ armour dyeing (dyeing.xml): the window of the Dye Master, tabs "Dye armour", "Make dyes" and "Dye book".
-- The C++ (dyeing_client.cpp) provides
--   game.dyeState()      { stamp, bookMask, vatSeconds, dippingSeconds, vat = { { slot, colour, left, text } } }
--   game.dyeColour(i)    { name, rgb, tier (0 basic, 1 mixed, 2 rare), recipe (basic colours), sheet (of the dye, 0 none) }
--   game.dyeBag()        { armour (part 0..5, colour, worn, locked), dyes (colour), pigments (colour, grade),
--                          materials (colour, grade, worn, locked) }, entries { slot, sheet, quantity, quality, name }
--   game.dyeItemInfo(row, slot)  { dyed } or nil while the server is asked
--   game.dyeMix, game.dyeFee, game.dyeDuration, game.dyeGradeName, game.dyePreview, game.dyeSend...
-- and calls DyeMaster:open(), DyeMaster:onState() and DyeMaster:onResult(...). The server checks everything again.

DyeMaster = DyeMaster or {}

local DM = "ui:interface:dye_master"
local DM_CONTENT = DM .. ":content"
local DM_P0 = DM_CONTENT .. ":page0"
local DM_P1 = DM_CONTENT .. ":page1"
local DM_P2 = DM_CONTENT .. ":page2"
local DM_CHOOSE = "ui:interface:dye_choose"
local DM_BAG = "SERVER:INVENTORY:BAG"
local DM_EMPTY = "UI:TEMP:DYE_EMPTY"
local DM_DIP_ACTION = 16          -- CLIENT_ACTION_TYPE::Dye
local DM_MAX_STACKS = 8           -- bag stacks of one grinding
local DM_PER_PIGMENT = 10
local DM_PERIOD = 200             -- ms between two refreshes of the open window

local dm = {
	rows = { {}, {}, {}, {}, {}, {} },  -- { slot, sheet (of the piece), dye (bag slot), colour (of the dye), dyed }
	grind = { colour = nil, sel = {} },
	mix = { slots = {}, qty = 1 },
	work = {},                    -- the pieces sent to be dyed or stripped: bag slot -> "dip", "vat" or "strip"
	lastDye = nil,                -- colour of the dye chosen last (the "on all" button)
	tab = 0,
	nextRefresh = 0,
	msgUntil = 0,
	choosing = nil,               -- { what = "piece" | "dye" | "pigment", k }
	matSignature = nil,
	cards = false,
	colours = {},
}

local function dmUI(path)
	return getUI(DM .. ":" .. path)
end

local function dmInt(v)
	return math.floor(v or 0)
end

local function dmColour(c)
	c = dmInt(c)
	if dm.colours[c] == nil then dm.colours[c] = game.dyeColour(c) end
	return dm.colours[c]
end

local function dmFormat(key, values)
	local s = i18n.get(key)
	for name, value in pairs(values or {}) do
		if type(value) == "number" then value = string.format("%d", math.floor(value)) end
		s = findReplaceAll(s, "%" .. name, tostring(value))
	end
	return s
end

-- 1234567 -> "1,234,567"
local function dmNum(n)
	local s = string.format("%d", dmInt(n))
	local out = s:reverse():gsub("(%d%d%d)", "%1,"):reverse()
	return (out:gsub("^,", ""))
end

local function dmMoney()
	return getDbProp("SERVER:INVENTORY:MONEY")
end

local function dmHasBit(mask, bit)
	return math.floor(dmInt(mask) / (2 ^ bit)) % 2 == 1
end

local function dmMessage(text, color)
	local msg = dmUI("content:msg")
	if msg == nil then return end
	msg.hardtext = text
	msg.color = color or "214 170 40 255"
	dm.msgUntil = nltime.getLocalTime() + 8000
end

local function dmError(text)
	dmMessage(text, "255 110 90 255")
end

local function dmSetSwatch(swatch, rgb, alpha)
	swatch.c.color = rgb
	swatch.c.alpha = alpha or 255
end

-- binds an item slot control to a bag slot, or to the empty node
local function dmBind(ctrl, slot)
	local path = DM_EMPTY
	if slot ~= nil then path = DM_BAG .. ":" .. string.format("%d", slot) end
	if ctrl.sheet ~= path then ctrl.sheet = path end
end

local function dmBySlot(list)
	local out = {}
	for i = 1, #list do out[dmInt(list[i].slot)] = list[i] end
	return out
end

-- the bag, the entries by bag slot too
local function dmBag()
	local bag = game.dyeBag()
	bag.armourBySlot = dmBySlot(bag.armour)
	bag.dyeBySlot = dmBySlot(bag.dyes)
	bag.pigmentBySlot = dmBySlot(bag.pigments)
	bag.materialBySlot = dmBySlot(bag.materials)
	return bag
end

local function dmDipping()
	local tend = getDbProp("SERVER:USER:ACT_TEND")
	return tend ~= 0 and getDbProp("SERVER:USER:ACT_TYPE") == DM_DIP_ACTION, tend
end

-- ---------------------------------------------------------------- tab "Dye armour"

local function dmWornPiece(bag, part)
	for i = 1, #bag.armour do
		local e = bag.armour[i]
		if e.worn and dmInt(e.part) == part then return e end
	end
	return nil
end

-- a stack of dyes of a colour with one left after what the other rows take (the wanted one first): its bag slot, or nil
local function dmFreeDye(bag, colour, row, wanted)
	local used = {}
	for i = 1, 6 do
		local r = dm.rows[i]
		if i ~= row and r.dye ~= nil then used[r.dye] = (used[r.dye] or 0) + 1 end
	end
	local function free(e)
		return e ~= nil and dmInt(e.colour) == colour and e.quantity > (used[dmInt(e.slot)] or 0)
	end
	if wanted ~= nil and free(bag.dyeBySlot[wanted]) then return wanted end
	for i = 1, #bag.dyes do
		if free(bag.dyes[i]) then return dmInt(bag.dyes[i].slot) end
	end
	return nil
end

local function dmSetPiece(row, e)
	local r = dm.rows[row]
	if e == nil then
		r.slot, r.sheet, r.dye, r.colour, r.dyed = nil, nil, nil, nil, false
	else
		r.slot, r.sheet = dmInt(e.slot), e.sheet
	end
end

-- true when the piece of a row already has this colour: it cannot be dyed with it
local function dmHasColour(i, colour, bag)
	local r = dm.rows[i]
	return r.slot ~= nil and dmInt(bag.armourBySlot[r.slot].colour) == dmInt(colour)
end

-- the rows follow the bag: pieces that left their slot, dyes used up. An empty row shows the piece that is in the vat
local function dmCheckRows(bag, state)
	for _, v in ipairs(state.vat) do
		local e = bag.armourBySlot[dmInt(v.slot)]
		if e ~= nil and dm.rows[dmInt(e.part) + 1].slot == nil then dmSetPiece(dmInt(e.part) + 1, e) end
	end
	for i = 1, 6 do
		local r = dm.rows[i]
		if r.slot ~= nil then
			local e = bag.armourBySlot[r.slot]
			if e == nil or e.sheet ~= r.sheet or dmInt(e.part) ~= i - 1 then dmSetPiece(i, dmWornPiece(bag, i - 1)) end
		end
	end
	for i = 1, 6 do
		local r = dm.rows[i]
		if r.dye ~= nil then
			if dmHasColour(i, r.colour, bag) then r.dye = nil else r.dye = dmFreeDye(bag, r.colour, i, r.dye) end
			if r.dye == nil then r.colour = nil end
		end
	end
end

local function dmRowDyeable(i, vats)
	local r = dm.rows[i]
	return r.slot ~= nil and vats[r.slot] == nil
end

-- true when the slots of a row cannot be changed now: its piece is in the vat, or pieces are being dipped or stripped
local function dmRowLocked(i, vats)
	local slot = dm.rows[i].slot
	return dmDipping() or (slot ~= nil and vats[slot] ~= nil)
end

-- a click on a locked slot tells how long the vat still takes (the bar in the slot shows the dipping)
local function dmTellLocked(i, vats)
	local slot = dm.rows[i].slot
	local vat = slot ~= nil and vats[slot] or nil
	if vat ~= nil then dmError(dmFormat("uiDyeVatLeft", { time = vat.text })) end
end

local function dmDyeRows(vats, bag)
	local out = {}
	for i = 1, 6 do
		local r = dm.rows[i]
		if dmRowDyeable(i, vats) and r.dye ~= nil then
			local e = bag.armourBySlot[r.slot]
			out[#out + 1] = { row = i, slot = r.slot, dye = r.dye, colour = r.colour, worn = e.worn,
				fee = game.dyeFee("dye", r.colour, e.quality) }
		end
	end
	return out
end

local function dmDyedRows(vats)
	local out = {}
	for i = 1, 6 do
		if dmRowDyeable(i, vats) and dm.rows[i].dyed then out[#out + 1] = i end
	end
	return out
end

-- how long these pieces take together: the vat counts the pieces already in it too
local function dmDuration(state, rows)
	local dipped, vat = 0, 0
	for _, d in ipairs(rows) do
		if dmColour(d.colour).tier == 0 then dipped = dipped + 1 else vat = vat + 1 end
	end
	if vat > 0 then return dmFormat("uiDyeVatTime", { time = game.dyeDuration(game.dyeTime("vat", vat + #state.vat)) }) end
	return game.dyeDuration(game.dyeTime("dip", dipped))
end

-- seconds as 0:45, 12:05 or 1:00:00: short enough for a slot
local function dmClock(left)
	left = math.max(0, math.ceil(left))
	local h, m, sec = math.floor(left / 3600), math.floor(left / 60) % 60, left % 60
	if h > 0 then return string.format("%d:%02d:%02d", h, m, sec) end
	return string.format("%d:%02d", m, sec)
end

local function dmSetTip(ctrl, text)
	if ctrl.tooltip ~= text then ctrl.tooltip = text end
end

-- what is being done to the piece of a row: the seconds left, how far it is (0 to 1), the text for the tooltip; nil when nothing
-- dip: the dipping going on ({ left, done }), or nil. The pieces for the vat wait for its end
local function dmRowWork(slot, state, vat, dip)
	if vat ~= nil then
		local total = math.max(1, game.dyeTime("vat", #state.vat))
		return vat.left, 1 - math.min(vat.left, total) / total, "uiDyeVatLeft"
	end
	local work = dip ~= nil and dm.work[slot] or nil
	if work == nil then return nil end
	if work == "vat" then
		local n = #state.vat
		for _, w in pairs(dm.work) do
			if w == "vat" then n = n + 1 end
		end
		return dip.left + game.dyeTime("vat", n), 0, "uiDyeVatLeft"
	end
	return dip.left, dip.done, work == "strip" and "uiDyeStripping" or "uiDyeDipping"
end

-- the piece and the dye of a row. The page shows no names: they are in the tooltips
local function dmRefreshRow(i, state, bag, vats, dip)
	local left = getUI(DM_P0 .. ":armour:s" .. (i - 1))
	local right = getUI(DM_P0 .. ":dyes:s" .. (i - 1))
	local r = dm.rows[i]
	local e, vat, info = nil, nil, nil
	if r.slot ~= nil then
		e = bag.armourBySlot[r.slot]
		vat = vats[r.slot]
		info = game.dyeItemInfo(i - 1, r.slot)
	end
	r.dyed = info ~= nil and info.dyed == true
	dmBind(left.piece, r.slot)
	left.strip.active = r.dyed and not dmRowLocked(i, vats)
	if vat ~= nil then
		-- the dye itself is used up: the picture of its colour
		local path = "UI:TEMP:DYE_VAT:" .. (i - 1)
		setDbProp64(path .. ":SHEET", dmColour(vat.colour).sheet)
		if right.dye.sheet ~= path then right.dye.sheet = path end
	else
		dmBind(right.dye, e ~= nil and r.dye or nil)
	end
	local left_s, done, doing = nil, nil, nil
	if e ~= nil then left_s, done, doing = dmRowWork(r.slot, state, vat, dip) end
	right.work.active = left_s ~= nil
	if left_s ~= nil then
		right.work.fill.w = math.max(1, math.floor(34 * math.max(0, math.min(1, done)) + 0.5))
		right.work.left.hardtext = dmClock(left_s)
	end

	local name = i18n.get("uiDyePiece" .. (i - 1))
	if e == nil then
		dmSetTip(left.piece, name .. "\n" .. i18n.get("uiDyeNoPiece"))
		dmSetTip(right.dye, name .. "\n" .. i18n.get("uiDyeSlotTipDye"))
		return
	end
	dmSetTip(left.piece, name .. ": " .. dmColour(e.colour).name .. "\n" .. i18n.get("uiDyeSlotTipPiece"))

	if left_s ~= nil then
		local colour = vat ~= nil and vat.colour or r.colour
		if colour ~= nil then name = name .. ": " .. dmColour(colour).name end
		dmSetTip(right.dye, name .. "\n" .. dmFormat(doing, { time = game.dyeDuration(math.max(0, math.ceil(left_s))) }))
	elseif r.dye == nil then
		dmSetTip(right.dye, name .. "\n" .. i18n.get("uiDyeSlotTipDye"))
	else
		local after = dmColour(r.colour)
		local tip = name .. ": " .. after.name .. "\n" .. i18n.get("uiDyeTotal") .. ": " .. dmNum(game.dyeFee("dye", r.colour, e.quality))
		if after.tier ~= 0 and e.worn then tip = tip .. "\n" .. i18n.get("uiDyeTakenOff") end
		dmSetTip(right.dye, tip)
	end
end

local function dmRefreshDye(state, bag)
	local vats = dmBySlot(state.vat)
	local dipping, tend = dmDipping()
	local dip = nil
	if dipping then
		dip = { left = math.max(0, (tend - getDbProp("UI:VARIABLES:CURRENT_SERVER_TICK")) / 10),
			done = getDbProp("UI:PHRASE:ACT_BAR_LEN") / 92 }
	end
	local preview = {}
	for i = 1, 6 do
		dmRefreshRow(i, state, bag, vats, dip)
		local r = dm.rows[i]
		local colour = -1
		if r.slot ~= nil and vats[r.slot] ~= nil then
			colour = vats[r.slot].colour
		elseif r.colour ~= nil then
			colour = r.colour
		end
		preview[i] = { slot = r.slot or -1, colour = colour }
	end
	game.dyePreview(preview)

	-- the pieces in the vat that the rows do not show
	local shown = {}
	for i = 1, 6 do
		if dm.rows[i].slot ~= nil then shown[dm.rows[i].slot] = true end
	end
	local others = {}
	for _, v in ipairs(state.vat) do
		if not shown[dmInt(v.slot)] then
			local e = bag.armourBySlot[dmInt(v.slot)]
			if e ~= nil then
				others[#others + 1] = i18n.get("uiDyePiece" .. dmInt(e.part)) .. " (" .. dmColour(v.colour).name .. ", " .. v.text .. ")"
			end
		end
	end
	if #others > 0 then
		getUI(DM_P0 .. ":alsovat").hardtext = dmFormat("uiDyeAlsoVat", { list = table.concat(others, ", ") })
	else
		getUI(DM_P0 .. ":alsovat").hardtext = ""
	end

	local total = 0
	local rows = dmDyeRows(vats, bag)
	for _, d in ipairs(rows) do total = total + d.fee end
	getUI(DM_P0 .. ":time").hardtext = #rows > 0 and "-  " .. dmDuration(state, rows) or ""
	local money = dmMoney()
	local label = getUI(DM_P0 .. ":total")
	label.hardtext = dmNum(total)
	if total > money then label.color = "255 80 60 255" else label.color = "135 243 28 255" end

	getUI(DM_P0 .. ":dipping").active = dipping
	getUI(DM_P0 .. ":buttons").active = not dipping
	if dipping then return end

	local buttons = DM_P0 .. ":buttons"
	getUI(buttons .. ":dye").frozen = #rows == 0 or total > money
	getUI(buttons .. ":clear").frozen = #rows == 0
	getUI(buttons .. ":stripall").frozen = #dmDyedRows(vats) == 0

	-- "<colour> on all": enabled when the bag holds one dye per piece that does not have the colour yet
	local useAll = getUI(buttons .. ":useall")
	if dm.lastDye == nil then
		useAll.hardtext = "uiDyeButtonUseAll"
		useAll.frozen = true
	else
		useAll.hardtext = dmFormat("uiDyeButtonColourAll", { colour = dmColour(dm.lastDye).name })
		local have = 0
		for _, e in ipairs(bag.dyes) do
			if dmInt(e.colour) == dm.lastDye then have = have + e.quantity end
		end
		local need, missing = 0, false
		for i = 1, 6 do
			local r = dm.rows[i]
			if dmRowDyeable(i, vats) and not dmHasColour(i, dm.lastDye, bag) then
				need = need + 1
				if r.colour ~= dm.lastDye then missing = true end
			end
		end
		useAll.frozen = not (missing and have >= need)
	end

	if total > money then
		dmError(i18n.get("uiDyeNotEnoughMoney"))
	end
end

function game:dyeUseAll()
	if dm.lastDye == nil then return end
	local bag = dmBag()
	local vats = dmBySlot(game.dyeState().vat)
	for i = 1, 6 do
		dm.rows[i].dye, dm.rows[i].colour = nil, nil
	end
	for i = 1, 6 do
		local r = dm.rows[i]
		if dmRowDyeable(i, vats) and not dmHasColour(i, dm.lastDye, bag) then
			r.dye = dmFreeDye(bag, dm.lastDye, i)
			if r.dye ~= nil then r.colour = dm.lastDye end
		end
	end
	game:dyeRefresh()
end

function game:dyeClear()
	for i = 1, 6 do
		dm.rows[i].dye, dm.rows[i].colour = nil, nil
	end
	game:dyeRefresh()
end

function game:dyeDyeConfirmed()
	local bag = dmBag()
	local vats = dmBySlot(game.dyeState().vat)
	local list = {}
	dm.work = {}
	for _, d in ipairs(dmDyeRows(vats, bag)) do
		dm.work[d.slot] = dmColour(d.colour).tier == 0 and "dip" or "vat"
		list[#list + 1] = d.slot
		list[#list + 1] = d.dye
	end
	if #list > 0 then game.dyeSendDye(list) end
end

-- the Dye button: a confirmation when a piece goes into the vat (it stays unusable until it is ready)
function game:dyeDyeAsk()
	local bag = dmBag()
	local state = game.dyeState()
	local rows = dmDyeRows(dmBySlot(state.vat), bag)
	if #rows == 0 then return end
	local total, vat = 0, 0
	for _, d in ipairs(rows) do
		total = total + d.fee
		if dmColour(d.colour).tier ~= 0 then vat = vat + 1 end
	end
	if total > dmMoney() then
		dmError(i18n.get("uiDyeNotEnoughMoney"))
		return
	end
	if vat > 0 then
		validMessageBox(dmFormat("uiDyeConfirmVat", { fee = dmNum(total), time = game.dyeDuration(game.dyeTime("vat", vat + #state.vat)) }),
			"lua", "game:dyeDyeConfirmed()", "", "", "ui:interface")
	else
		game:dyeDyeConfirmed()
	end
end

function game:dyeCancel()
	game.dyeSendCancel()
end

-- the strip button of a row (row 0..5), or of the bottom (-1: every dyed piece)
function game:dyeStripAsk(row)
	local bag = dmBag()
	local rows = dmDyedRows(dmBySlot(game.dyeState().vat))
	if row >= 0 then rows = { row + 1 } end
	local slots, fee = {}, 0
	for _, i in ipairs(rows) do
		local r = dm.rows[i]
		if r.slot ~= nil then
			slots[#slots + 1] = r.slot
			fee = fee + game.dyeFee("strip", bag.armourBySlot[r.slot].quality, 0)
		end
	end
	if #slots == 0 then return end
	if fee > dmMoney() then
		dmError(i18n.get("uiDyeNotEnoughMoney"))
		return
	end
	dm.strip = slots
	validMessageBox(dmFormat("uiDyeConfirmStrip", { n = #slots, fee = dmNum(fee), time = game.dyeDuration(game.dyeTime("strip", #slots)) }), "lua", "game:dyeStripDo()", "", "", "ui:interface")
end

function game:dyeStripDo()
	dm.work = {}
	if dm.strip ~= nil then
		for _, slot in ipairs(dm.strip) do dm.work[slot] = "strip" end
		game.dyeSendStrip(dm.strip)
	end
	dm.strip = nil
end

-- ---------------------------------------------------------------- the pop-up and drag and drop

local DM_COLUMNS = 6
local DM_MAX_ROWS = 8

local function dmChooseOpen(what, k, items, ctrlPath)
	local list = getUI(DM_CHOOSE .. ":list")
	list:clear()
	dm.choosing = { what = what, k = k }
	-- the first cell empties the slot, then the items
	local cells = { -1 }
	for i = 1, math.min(#items, DM_COLUMNS * DM_MAX_ROWS - 1) do cells[#cells + 1] = items[i] end
	local rows = math.ceil(#cells / DM_COLUMNS)
	for r = 0, rows - 1 do
		local args = { id = "r" .. r }
		for c = 0, DM_COLUMNS - 1 do args["n" .. c] = string.format("%d", math.max(0, cells[r * DM_COLUMNS + c + 1] or 0)) end
		local g = createGroupInstance(r == 0 and "dye_choice_row0" or "dye_choice_row", DM_CHOOSE .. ":list", args)
		if g ~= nil then
			for c = 0, DM_COLUMNS - 1 do
				if not (r == 0 and c == 0) then g["c" .. c].active = cells[r * DM_COLUMNS + c + 1] ~= nil end
			end
			list:addChild(g)
		end
	end
	local popup = getUI(DM_CHOOSE)
	local width = rows > 1 and DM_COLUMNS * 44 or #cells * 44
	-- the maximum follows the last content of the list: without it only the first row is drawn
	list.max_h = rows * 44
	list.h = rows * 44
	popup.h = rows * 44 + 8
	popup.w = width + 8
	popup:updateCoords()
	runAH(getUI(ctrlPath), "enter_modal", "group=" .. DM_CHOOSE)
end

function game:dyeChoosePiece(p)
	local bag = dmBag()
	local vats = dmBySlot(game.dyeState().vat)
	if dmRowLocked(p + 1, vats) then
		dmTellLocked(p + 1, vats)
		return
	end
	local items = {}
	for _, e in ipairs(bag.armour) do
		local slot = dmInt(e.slot)
		if dmInt(e.part) == p and vats[slot] == nil and (e.worn or not e.locked) then items[#items + 1] = slot end
	end
	dmChooseOpen("piece", p + 1, items, DM_P0 .. ":armour:s" .. p .. ":piece")
end

function game:dyeChooseDye(p)
	local bag = dmBag()
	if dm.rows[p + 1].slot == nil then
		dmError(i18n.get("uiDyeNoPiece"))
		return
	end
	local vats = dmBySlot(game.dyeState().vat)
	if dmRowLocked(p + 1, vats) then
		dmTellLocked(p + 1, vats)
		return
	end
	local items = {}
	for colour = 0, 31 do
		if not dmHasColour(p + 1, colour, bag) then items[#items + 1] = dmFreeDye(bag, colour, p + 1) end
	end
	if #items == 0 and dm.rows[p + 1].dye == nil then
		dmError(i18n.get("uiDyeNoDye"))
		return
	end
	dmChooseOpen("dye", p + 1, items, DM_P0 .. ":dyes:s" .. p .. ":dye")
end

-- the pigments a mix slot can take: a colour the other slots do not have
local function dmPigmentFits(bag, k, slot)
	local e = bag.pigmentBySlot[slot]
	if e == nil then return false end
	for j = 0, 2 do
		local other = dm.mix.slots[j]
		if j ~= k and other ~= nil and bag.pigmentBySlot[other.slot] ~= nil
			and dmInt(bag.pigmentBySlot[other.slot].colour) == dmInt(e.colour) then
			return false
		end
	end
	return true
end

function game:dyeChoosePigment(k)
	local bag = dmBag()
	local found = {}
	for _, e in ipairs(bag.pigments) do
		local key = dmInt(e.colour) * 8 + dmInt(e.grade)
		-- the biggest stack of each colour and grade
		if dmPigmentFits(bag, k, dmInt(e.slot)) and (found[key] == nil or e.quantity > found[key].quantity) then found[key] = e end
	end
	local items = {}
	for key = 0, 63 do
		if found[key] ~= nil then items[#items + 1] = dmInt(found[key].slot) end
	end
	if #items == 0 and dm.mix.slots[k] == nil then
		dmError(i18n.get("uiDyeNoPigment"))
		return
	end
	dmChooseOpen("pigment", k, items, DM_P1 .. ":pig" .. k .. ":s")
end

-- puts the item of a bag slot (-1: nothing) in a slot of the window
local function dmAssign(what, k, slot, bag)
	if what == "piece" then
		local e = bag.armourBySlot[slot]
		if slot < 0 then
			dmSetPiece(k, nil)
		elseif e ~= nil and dmInt(e.part) == k - 1 then
			dm.rows[k].dye, dm.rows[k].colour = nil, nil
			dmSetPiece(k, e)
		end
	elseif what == "dye" then
		local r = dm.rows[k]
		local e = bag.dyeBySlot[slot]
		if slot < 0 then
			r.dye, r.colour = nil, nil
		elseif e ~= nil then
			local colour = dmInt(e.colour)
			local free = dmFreeDye(bag, colour, k, slot)
			if dmHasColour(k, colour, bag) then
				dmError(i18n.get("uiDyeSameAlready"))
			elseif free ~= nil then
				r.dye, r.colour, dm.lastDye = free, colour, colour
			else
				dmError(i18n.get("uiDyeNoDye"))
			end
		end
	else
		local e = bag.pigmentBySlot[slot]
		if slot < 0 then
			dm.mix.slots[k] = nil
		elseif e ~= nil and dmPigmentFits(bag, k, slot) then
			dm.mix.slots[k] = { slot = slot, sheet = e.sheet }
		end
	end
end

function game:dyeChoose(slot)
	local c = dm.choosing
	runAH(nil, "leave_modal", "")
	dm.choosing = nil
	if c == nil then return end
	-- the dipping may have started, or the piece gone into the vat, while the pop-up was open
	if c.what ~= "pigment" and dmRowLocked(c.k, dmBySlot(game.dyeState().vat)) then return end
	dmAssign(c.what, c.k, slot, dmBag())
	game:dyeRefresh()
end

-- the bag slot an item dragged on a slot comes from, nil when it is not a bag item
local function dmBagSlotOf(src)
	local ctrl = getUI(src)
	if ctrl == nil then return nil end
	local branch = ctrl.sheet
	if type(branch) ~= "string" then return nil end
	-- the bag window shows the LOCAL: copy of the bag, other windows the SERVER: branch: the same slots
	local n = branch:match("^SERVER:INVENTORY:BAG:(%d+)$") or branch:match("^LOCAL:INVENTORY:BAG:(%d+)$")
	if n == nil or getDbProp64(DM_BAG .. ":" .. n .. ":SHEET") == 0 then return nil end
	return tonumber(n)
end

local function dmCanDrop(what, k, src)
	local slot = dmBagSlotOf(src)
	if slot == nil then return end
	local bag = dmBag()
	if what ~= "pigment" and dmRowLocked(k, dmBySlot(game.dyeState().vat)) then return end
	local ok
	if what == "piece" then
		local e = bag.armourBySlot[slot]
		ok = e ~= nil and dmInt(e.part) == k - 1 and dmBySlot(game.dyeState().vat)[slot] == nil
	elseif what == "dye" then
		ok = bag.dyeBySlot[slot] ~= nil and dmRowDyeable(k, dmBySlot(game.dyeState().vat))
	else
		ok = dmPigmentFits(bag, k, slot)
	end
	if ok then getUICaller().can_drop = true end
end

local function dmDrop(what, k, src)
	local slot = dmBagSlotOf(src)
	if slot == nil then return end
	if what ~= "pigment" and dmRowLocked(k, dmBySlot(game.dyeState().vat)) then return end
	dmAssign(what, k, slot, dmBag())
	game:dyeRefresh()
end

function game:dyeCanDropPiece(p, src) dmCanDrop("piece", p + 1, src) end
function game:dyeDropPiece(p, src) dmDrop("piece", p + 1, src) end
function game:dyeCanDropDye(p, src) dmCanDrop("dye", p + 1, src) end
function game:dyeDropDye(p, src) dmDrop("dye", p + 1, src) end
function game:dyeCanDropPigment(k, src) dmCanDrop("pigment", k, src) end
function game:dyeDropPigment(k, src) dmDrop("pigment", k, src) end

-- ---------------------------------------------------------------- tab "Make dyes": grinding

local function dmPigmentName(colour, grade)
	return dmFormat("uiDyePigmentName", { colour = dmColour(colour).name, grade = game.dyeGradeName(grade) })
end

-- the raw materials of a colour that can be ground, the worst first
local function dmMaterials(bag, colour)
	local out = {}
	for _, e in ipairs(bag.materials) do
		if dmInt(e.colour) == colour and not e.locked and not e.worn then out[#out + 1] = e end
	end
	table.sort(out, function(a, b)
		if a.grade ~= b.grade then return a.grade < b.grade end
		if a.quality ~= b.quality then return a.quality < b.quality end
		return a.slot < b.slot
	end)
	return out
end

-- takes the worst materials up to count pigments (8 stacks at most)
local function dmAutoFill(materials, count)
	dm.grind.sel = {}
	local wanted, stacks = count * DM_PER_PIGMENT, 0
	for _, e in ipairs(materials) do
		if wanted <= 0 or stacks >= DM_MAX_STACKS then break end
		local take = math.min(wanted, dmInt(e.quantity))
		dm.grind.sel[dmInt(e.slot)] = take
		wanted = wanted - take
		stacks = stacks + 1
	end
end

-- the units the worst 8 stacks hold
local function dmAvailable(materials)
	local available = 0
	for i = 1, math.min(#materials, DM_MAX_STACKS) do available = available + dmInt(materials[i].quantity) end
	return available
end

-- what the selection gives: pigments, units selected, the units used of each stack (what is over a multiple of 10 stays
-- in the bag, taken off the best materials), the lowest and highest grade used
local function dmGrindResult(materials)
	local total = 0
	for _, e in ipairs(materials) do total = total + (dm.grind.sel[dmInt(e.slot)] or 0) end
	local pigments = math.floor(total / DM_PER_PIGMENT)
	local excess = total - pigments * DM_PER_PIGMENT
	local used = {}
	local low, high = nil, nil
	for i = #materials, 1, -1 do
		local e = materials[i]
		local q = dm.grind.sel[dmInt(e.slot)]
		if q ~= nil then
			local drop = math.min(q, excess)
			excess = excess - drop
			if q - drop > 0 then
				local grade = dmInt(e.grade)
				used[#used + 1] = { slot = dmInt(e.slot), quantity = q - drop }
				if low == nil or grade < low then low = grade end
				if high == nil or grade > high then high = grade end
			end
		end
	end
	return pigments, total, used, low, high
end

local function dmRefreshGrind(bag)
	local totals = {}
	for _, e in ipairs(bag.materials) do
		if not e.locked and not e.worn then
			local c = dmInt(e.colour)
			totals[c] = (totals[c] or 0) + dmInt(e.quantity)
		end
	end
	local g = dm.grind
	if g.colour == nil then
		for c = 0, 7 do
			if g.colour == nil and (totals[c] or 0) >= DM_PER_PIGMENT then g.colour = c end
		end
	end
	for c = 0, 7 do
		local chip = getUI(DM_P1 .. ":chip" .. c)
		local colour = dmColour(c)
		local held = totals[c] or 0
		chip.name.hardtext = colour.name
		dmSetSwatch(chip.sw, colour.rgb, held > 0 and 255 or 90)
		chip.count.hardtext = string.format("%d", held)
		if held > 0 then
			chip.count.color = "255 255 255 255"
			chip.name.color = "255 255 255 255"
		else
			chip.count.color = "130 130 130 255"
			chip.name.color = "130 130 130 255"
		end
		chip.sel.active = g.colour == c
	end

	local materials = {}
	if g.colour ~= nil then materials = dmMaterials(bag, g.colour) end
	local by = dmBySlot(materials)
	for slot, q in pairs(g.sel) do
		if by[slot] == nil then
			g.sel[slot] = nil
		elseif q > by[slot].quantity then
			g.sel[slot] = dmInt(by[slot].quantity)
		end
	end

	local slots = {}
	for i = 1, #materials do slots[i] = string.format("%d", dmInt(materials[i].slot)) end
	local signature = table.concat(slots, ",")
	local list = getUI(DM_P1 .. ":mats")
	if signature ~= dm.matSignature then
		dm.matSignature = signature
		list:clear()
		for r = 0, math.ceil(#materials / 14) - 1 do
			local args = { id = "r" .. r }
			for c = 0, 13 do args["n" .. c] = slots[r * 14 + c + 1] or "0" end
			local row = createGroupInstance("dye_matrow", DM_P1 .. ":mats", args)
			if row ~= nil then
				for c = 0, 13 do row["m" .. c].active = slots[r * 14 + c + 1] ~= nil end
				list:addChild(row)
			end
		end
	end
	getUI(DM_P1 .. ":scroll_mats").active = #materials > 28
	for i = 1, #materials do
		local row = list["r" .. math.floor((i - 1) / 14)]
		if row ~= nil then
			local mark = row["m" .. ((i - 1) % 14)].mark
			local q = g.sel[dmInt(materials[i].slot)]
			mark.active = q ~= nil
			if q ~= nil then mark.qty.hardtext = string.format("%d", q) end
		end
	end

	local hint = getUI(DM_P1 .. ":matshint")
	if g.colour == nil then
		hint.hardtext = "uiDyePickColour"
	elseif #materials == 0 then
		hint.hardtext = "uiDyeNoMaterials"
	else
		hint.hardtext = "uiDyeClickMaterials"
	end

	local pigments, total, used, low, high = dmGrindResult(materials)
	local result = getUI(DM_P1 .. ":gresult")
	local swatch = getUI(DM_P1 .. ":gsw")
	swatch.active = g.colour ~= nil
	if g.colour ~= nil then dmSetSwatch(swatch, dmColour(g.colour).rgb) end
	result.x = g.colour ~= nil and 34 or 16
	local notes = {}
	if pigments > 0 then
		result.hardtext = pigments .. " x " .. dmPigmentName(g.colour, low)
		if total % DM_PER_PIGMENT ~= 0 then
			notes[#notes + 1] = dmFormat("uiDyeMissing", { n = DM_PER_PIGMENT - total % DM_PER_PIGMENT })
		end
		if low < high then notes[#notes + 1] = dmFormat("uiDyeLowGrade", { grade = game.dyeGradeName(low) }) end
	elseif total > 0 then
		result.hardtext = dmFormat("uiDyeMissing", { n = DM_PER_PIGMENT - total % DM_PER_PIGMENT })
	else
		result.hardtext = "uiDyeNeedTen"
	end
	getUI(DM_P1 .. ":gnote").hardtext = table.concat(notes, "  ")
	getUI(DM_P1 .. ":gcount").hardtext = string.format("%d", pigments)
	local fee = game.dyeFee("grind", pigments, 0)
	local label = getUI(DM_P1 .. ":gfee")
	label.hardtext = dmNum(fee)
	if fee > dmMoney() then label.color = "255 80 60 255" else label.color = "135 243 28 255" end
	getUI(DM_P1 .. ":grind").frozen = pigments == 0 or fee > dmMoney()
	getUI(DM_P1 .. ":gclear").frozen = total == 0
	getUI(DM_P1 .. ":gfill").frozen = dmAvailable(materials) < DM_PER_PIGMENT
	g.used = used
end

function game:dyeGrindColour(k)
	if dm.grind.colour ~= k then
		dm.grind.colour = k
		dm.grind.sel = {}
	end
	game:dyeRefresh()
end

function game:dyeMaterial(slot)
	local g = dm.grind
	if g.sel[slot] ~= nil then
		g.sel[slot] = nil
	else
		local stacks = 0
		for _ in pairs(g.sel) do stacks = stacks + 1 end
		if stacks >= DM_MAX_STACKS then
			dmError(dmFormat("uiDyeTooManyStacks", { n = DM_MAX_STACKS }))
			return
		end
		local e = dmBag().materialBySlot[slot]
		if e ~= nil then g.sel[slot] = dmInt(e.quantity) end
	end
	game:dyeRefresh()
end

function game:dyeGrindStep(step)
	if dm.grind.colour == nil then return end
	local materials = dmMaterials(dmBag(), dm.grind.colour)
	local pigments = dmGrindResult(materials)
	local max = math.floor(dmAvailable(materials) / DM_PER_PIGMENT)
	dmAutoFill(materials, math.max(0, math.min(pigments + step, max)))
	game:dyeRefresh()
end

function game:dyeFill()
	if dm.grind.colour == nil then return end
	local materials = dmMaterials(dmBag(), dm.grind.colour)
	dmAutoFill(materials, math.floor(dmAvailable(materials) / DM_PER_PIGMENT))
	game:dyeRefresh()
end

function game:dyeGrindClear()
	dm.grind.sel = {}
	game:dyeRefresh()
end

function game:dyeGrind()
	local used = dm.grind.used
	if used == nil or #used == 0 then return end
	local list = {}
	for _, u in ipairs(used) do
		list[#list + 1] = u.slot
		list[#list + 1] = u.quantity
	end
	game.dyeSendGrind(list)
end

-- ---------------------------------------------------------------- tab "Make dyes": mixing

local function dmSameRecipe(recipe, colours)
	if #recipe ~= #colours then return false end
	local a = {}
	for i = 1, #recipe do a[i] = dmInt(recipe[i]) end
	table.sort(a)
	for i = 1, #a do
		if a[i] ~= colours[i] then return false end
	end
	return true
end

local function dmRecipeText(colour)
	local recipe = dmColour(colour).recipe
	local names = {}
	for i = 1, #recipe do names[i] = dmColour(recipe[i]).name end
	return table.concat(names, " + ")
end

local function dmRefreshMix(state, bag)
	local chosen, colours, max = {}, {}, 999
	for k = 0, 2 do
		local s = dm.mix.slots[k]
		local e = nil
		if s ~= nil then
			e = bag.pigmentBySlot[s.slot]
			if e == nil or e.sheet ~= s.sheet then
				dm.mix.slots[k] = nil
				e = nil
			end
		end
		local ui = getUI(DM_P1 .. ":pig" .. k)
		dmBind(ui.s, e ~= nil and e.slot or nil)
		ui.plus.active = e == nil
		if e ~= nil then
			chosen[#chosen + 1] = e
			colours[#colours + 1] = dmInt(e.colour)
			max = math.min(max, dmInt(e.quantity))
			ui.name.hardtext = dmColour(e.colour).name
			ui.grade.hardtext = game.dyeGradeName(e.grade)
		else
			ui.name.hardtext = ""
			ui.grade.hardtext = ""
		end
	end
	table.sort(colours)
	dm.mix.qty = math.max(1, math.min(dm.mix.qty, math.max(1, max)))

	local result, colour, known = nil, nil, false
	if #chosen > 0 then
		local pigments = {}
		for i, e in ipairs(chosen) do pigments[i] = { colour = e.colour, grade = e.grade } end
		result, colour = game.dyeMix(pigments)
		result, colour = dmInt(result), dmInt(colour)
		if result == 0 then
			known = (colour < 8 or dmHasBit(state.bookMask, colour)) and dmSameRecipe(dmColour(colour).recipe, colours)
		end
	end

	local name = getUI(DM_P1 .. ":rname")
	local text = getUI(DM_P1 .. ":rtext")
	local swatch = getUI(DM_P1 .. ":rsw")
	local sheet = 0
	swatch.active = false
	if #chosen == 0 then
		name.hardtext = ""
		text.hardtext = "uiDyePickPigment"
	elseif result == 1 then
		name.hardtext = "uiDyeUnknownMix"
		text.hardtext = "uiDyeSameColour"
	elseif result == 2 then
		name.hardtext = "uiDyeUnknownMix"
		text.hardtext = "uiDyeRareGrade"
	elseif known then
		local info = dmColour(colour)
		name.hardtext = info.name
		text.hardtext = dmRecipeText(colour)
		sheet = info.sheet
		if sheet == 0 then
			swatch.active = true
			dmSetSwatch(swatch, info.rgb)
		end
	else
		name.hardtext = "uiDyeUnknownMix"
		text.hardtext = "uiDyeTryIt"
	end
	setDbProp64("UI:TEMP:DYE_RESULT:SHEET", sheet)
	getUI(DM_P1 .. ":result").active = sheet ~= 0
	getUI(DM_P1 .. ":rq").active = #chosen > 0 and not known
	getUI(DM_P1 .. ":mcount").hardtext = string.format("%d", dm.mix.qty)
	getUI(DM_P1 .. ":mix").frozen = #chosen == 0 or result ~= 0
end

function game:dyeMixStep(step)
	dm.mix.qty = math.max(1, dm.mix.qty + step)
	game:dyeRefresh()
end

function game:dyeMixSend()
	local slots = {}
	for k = 0, 2 do
		if dm.mix.slots[k] ~= nil then slots[#slots + 1] = dm.mix.slots[k].slot end
	end
	if #slots > 0 then game.dyeSendMix(slots, dm.mix.qty) end
end

-- ---------------------------------------------------------------- tab "Dye book"

-- where the card of a colour is: basic one row, mixed two, rare one
local function dmCardPos(c)
	local col, y
	if c < 8 then
		col, y = c, -14
	elseif c < 24 then
		col = (c - 8) % 8
		y = -103 - math.floor((c - 8) / 8) * 73
	else
		col, y = c - 24, -265
	end
	return 18 + col * 78, y
end

local function dmBuildCards()
	if dm.cards then return end
	local group = getUI(DM_P2 .. ":cards")
	for c = 0, 31 do
		local x, y = dmCardPos(c)
		setDbProp64("UI:TEMP:DYE_BOOK:" .. c .. ":SHEET", dmColour(c).sheet)
		local card = createGroupInstance("dye_card", DM_P2 .. ":cards",
			{ id = "c" .. c, c = string.format("%d", c), x = string.format("%d", x), y = string.format("%d", y) })
		if card ~= nil then group:addGroup(card) end
	end
	dm.cards = true
	group:invalidateCoords()
end

local function dmRefreshBook(state)
	dmBuildCards()
	local count = 0
	for c = 0, 31 do
		local card = getUI(DM_P2 .. ":cards:c" .. c)
		local colour = dmColour(c)
		local known = dmHasBit(state.bookMask, c)
		if known then count = count + 1 end
		local recipeShown = known or c < 8
		card.name.hardtext = colour.name
		card.name.color = known and "255 255 255 255" or "150 150 150 255"
		local hasIcon = known and colour.sheet ~= 0
		card.icon.active = hasIcon
		card.sw.active = not hasIcon
		dmSetSwatch(card.sw, colour.rgb, known and 255 or 70)
		card.q.active = not known
		-- the pigments of the recipe, centred under the name
		local n = #colour.recipe
		local x = math.floor((74 - (n * 10 + (n - 1) * 3)) / 2)
		for i = 1, 3 do
			local chip = card["r" .. i]
			chip.active = recipeShown and i <= n
			if i <= n then
				dmSetSwatch(chip, dmColour(colour.recipe[i]).rgb)
				chip.x = x + (i - 1) * 13
			end
		end
		card.unknown.active = not recipeShown
		if recipeShown then
			card.b.tooltip = colour.name .. "\n" .. dmRecipeText(c)
		else
			card.b.tooltip = colour.name .. "\n" .. i18n.get("uiDyeRecipeUnknown")
		end
	end
	getUI(DM_P2 .. ":counter").hardtext = count .. " / 32"
end

-- a card was clicked: put the pigments of its recipe in the mix
function game:dyeRecipe(c)
	local state = game.dyeState()
	if not (c < 8 or dmHasBit(state.bookMask, c)) then
		dmError(i18n.get("uiDyeRecipeUnknown"))
		return
	end
	local bag = dmBag()
	local info = dmColour(c)
	local slots = {}
	for i = 1, #info.recipe do
		local best = nil
		for _, e in ipairs(bag.pigments) do
			-- the worst pigment that will do: a rare colour asks for Excellent or better
			if dmInt(e.colour) == dmInt(info.recipe[i]) and (info.tier ~= 2 or e.grade >= 3) then
				if best == nil or e.grade < best.grade then best = e end
			end
		end
		if best == nil then
			dmError(i18n.get("uiDyeRecipeMissing"))
			return
		end
		slots[i - 1] = { slot = dmInt(best.slot), sheet = best.sheet }
	end
	dm.mix.slots = slots
	dm.mix.qty = 1
	dmUI("header_opened:tabs").selection = 1
	getUI(DM_CONTENT .. ":page0").active = false
	getUI(DM_CONTENT .. ":page1").active = true
	getUI(DM_CONTENT .. ":page2").active = false
	game:dyeTab(1)
end

-- ---------------------------------------------------------------- the window

-- the line under the tabs stops at the active tab
local function dmRefreshTabLine()
	local head = dmUI("header_opened")
	local tab = dmUI("header_opened:tabs:tab" .. dmInt(dm.tab))
	if head == nil or tab == nil or tab.w_real <= 0 then return end
	local from, to = tab.x_real - head.x_real, tab.x_real - head.x_real + tab.w_real
	head.sepl.active = from > 16
	head.sepl.w = math.max(1, from - 16)
	head.sepr.x = to
	head.sepr.w = math.max(1, 632 - to)
end

function game:dyeRefresh()
	local win = getUI(DM)
	if win == nil or not win.active then return end
	local state = game.dyeState()
	local bag = dmBag()
	dmCheckRows(bag, state)
	dmRefreshTabLine()
	getUI(DM_CONTENT .. ":money").hardtext = dmNum(dmMoney())
	if dm.msgUntil ~= 0 and nltime.getLocalTime() > dm.msgUntil then
		dm.msgUntil = 0
		getUI(DM_CONTENT .. ":msg").hardtext = ""
	end
	if dm.tab == 0 then
		dmRefreshDye(state, bag)
	elseif dm.tab == 1 then
		dmRefreshGrind(bag)
		dmRefreshMix(state, bag)
	else
		dmRefreshBook(state)
	end
end

function game:dyeOnDraw()
	local now = nltime.getLocalTime()
	if now < dm.nextRefresh then return end
	dm.nextRefresh = now + DM_PERIOD
	game:dyeRefresh()
end

function game:dyeTab(tab)
	dm.tab = tab
	game:dyeRefresh()
end

-- the C++ calls it when the player talks to a Dye Master
function DyeMaster:open()
	local win = getUI(DM)
	if win == nil then return end
	dm.rows = { {}, {}, {}, {}, {}, {} }
	dm.grind = { colour = nil, sel = {} }
	dm.mix = { slots = {}, qty = 1 }
	dm.lastDye = nil
	dm.msgUntil = 0
	getUI(DM_CONTENT .. ":msg").hardtext = ""
	-- the pieces worn now
	local bag = dmBag()
	for i = 1, 6 do dmSetPiece(i, dmWornPiece(bag, i - 1)) end
	win.active = true
	setTopWindow(win)
	setOnDraw(win, "game:dyeOnDraw()")
	dm.tab = 0
	dmUI("header_opened:tabs").selection = 0
	game:dyeRefresh()
end

function DyeMaster:onState()
	game:dyeRefresh()
end

-- action: 0 grind, 1 mix, 2 dye, 3 strip
function DyeMaster:onResult(action, ok, colour, firstDiscovery, quantity)
	if not ok then
		dmError(i18n.get("uiDyeRefused"))
	elseif action == 0 then
		dm.grind.sel = {}
		dmMessage(dmFormat("uiDyeResultGrind", { n = quantity, colour = dmColour(colour).name }))
	elseif action == 1 then
		if firstDiscovery then
			dmMessage(dmFormat("uiDyeDiscovery", { colour = dmColour(colour).name }), "255 215 80 255")
		else
			dmMessage(dmFormat("uiDyeResultMix", { n = quantity, colour = dmColour(colour).name }))
		end
	elseif action == 2 then
		for i = 1, 6 do dm.rows[i].dye, dm.rows[i].colour = nil, nil end
		local dyed, vat = 0, 0
		for _, w in pairs(dm.work) do
			if w == "vat" then vat = vat + 1 else dyed = dyed + 1 end
		end
		if vat == 0 then
			dmMessage(i18n.get("uiDyeResultDye"))
		elseif dyed == 0 then
			dmMessage(dmFormat("uiDyeResultVat", { vat = vat }))
		else
			dmMessage(dmFormat("uiDyeResultBoth", { n = dyed, vat = vat }))
		end
	else
		dmMessage(i18n.get("uiDyeResultStrip"))
	end
	game:dyeRefresh()
end

-- the window was closed: a dipping in progress stops (nothing is paid)
function game:dyeClosed()
	if dmDipping() then game.dyeSendCancel() end
end

-- the merchant of the Dye Master: the normal trade window
function game:dyeTrade()
	getUI(DM).active = false
	runAH(nil, "context_trade_item", "")
end
