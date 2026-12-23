-- Classic+ armour dyeing (dyeing.xml): the window of the Dye Master, tabs "Dye armour", "Make dyes", "Grind pigments" and "Dye book".
-- The C++ (dyeing_client.cpp) provides
--   game.dyeState()      { stamp, bookMask, vatSeconds, dippingSeconds, vat = { { slot, colour, left, text } } }
--   game.dyeColour(i)    { name, rgb, tier (0 basic, 1 mixed, 2 rare), recipe (basic colours), recipes (all of them), sheet (of the dye, 0 none),
--                          pigments (their sheets, by grade + 1) }
--   game.dyeBag()        { armour (part 0..5, colour, worn, locked), dyes (colour), pigments (colour, grade),
--                          materials (colour, grade, worn, locked) }, entries { slot, sheet, quantity, quality, name }
--   game.dyeMix, game.dyeFee, game.dyeDuration, game.dyeGradeName, game.dyePreview, game.dyeSend...
-- and calls DyeMaster:open(), DyeMaster:onState() and DyeMaster:onResult(...). The server checks everything again.

DyeMaster = DyeMaster or {}

local DM = "ui:interface:dye_master"
local DM_CONTENT = DM .. ":content"
local DM_P0 = DM_CONTENT .. ":page0"
local DM_P1 = DM_CONTENT .. ":page1"
local DM_P2 = DM_CONTENT .. ":page2"
local DM_P3 = DM_CONTENT .. ":page3"
local DM_QUANTITY = "ui:interface:dye_quantity"
local DM_CHOOSE = "ui:interface:dye_choose"
local DM_BAG = "SERVER:INVENTORY:BAG"
local DM_EMPTY = "UI:TEMP:DYE_EMPTY"
local DM_MAKE, DM_GRIND = 1, 2     -- the tabs with a pot
local DM_DIP_ACTION = 16          -- CLIENT_ACTION_TYPE::Dye
local DM_MAX_STACKS = 8           -- bag stacks of one grinding
local DM_PER_PIGMENT = 10
local DM_MAX_COLOURS = 3          -- of a dye
local DM_OUT_CELLS = 8            -- pigments of a grinding: one per basic colour
local DM_MAX_DYES = 99            -- a full stack
local DM_RARE_GRADE = 3           -- Excellent
local DM_RARE_LOW = 1             -- colours of a rare dye that may be of a lower grade
local DM_POT_CELLS = 12           -- slots of the pot
local DM_BOTTLES = { "basic", "mixed", "rare" }  -- by the number of colours
local DM_MAKE_TIMEOUT = 8000      -- ms without an answer of the server
local DM_PERIOD = 200             -- ms between two refreshes of the open window

local dm = {
	rows = { {}, {}, {}, {}, {}, {} },  -- { slot, sheet (of the piece), dye (bag slot), colour (of the dye) }
	pots = { {}, {} },            -- the pots of the tabs DM_MAKE and DM_GRIND: { slot, sheet, quantity }, in the order they were added
	make = nil,                   -- what is being made: { tab, grinds, step, batches, batch, sent, made, colour, deadline }
	bagPlace = nil,               -- where the bag was before it was put under this window
	bagMoved = nil,               -- where it was put
	asking = nil,                 -- the bag slot whose quantity is asked
	work = {},                    -- the pieces sent to be dyed: bag slot -> "dip" or "vat"
	tab = 0,
	nextRefresh = 0,
	msgUntil = 0,
	choosing = nil,               -- { what = "piece" | "dye", k }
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
	local msg = dmUI("content:msgbox:msg")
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
		r.slot, r.sheet, r.dye, r.colour = nil, nil, nil, nil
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

-- true when the slots of a row cannot be changed now: its piece is in the vat, or pieces are being dipped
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
	return dip.left, dip.done, "uiDyeDipping"
end

-- how long the chosen dyes would take: { dip, vat } seconds, vat with the pieces already in it. The pieces for the vat
-- wait for the end of the dipping
local function dmPlan(state, rows)
	local dipped, vat = 0, 0
	for _, d in ipairs(rows) do
		if dmColour(d.colour).tier == 0 then dipped = dipped + 1 else vat = vat + 1 end
	end
	return { dip = dipped > 0 and game.dyeTime("dip", dipped) or 0, vat = vat > 0 and game.dyeTime("vat", vat + #state.vat) or 0 }
end

-- the piece and the dye of a row. The page shows no names: they are in the tooltips
-- returns the seconds that the slot of the dye shows, or nil
local function dmRefreshRow(i, state, bag, vats, dip, plan)
	local left = getUI(DM_P0 .. ":armour:s" .. (i - 1))
	local right = getUI(DM_P0 .. ":dyes:s" .. (i - 1))
	local r = dm.rows[i]
	local e, vat = nil, nil
	if r.slot ~= nil then
		e = bag.armourBySlot[r.slot]
		vat = vats[r.slot]
	end
	dmBind(left.piece, r.slot)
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
	-- a dye that is only chosen shows its time already: it stands still until the Dye button is used
	local shown = left_s
	if shown == nil and e ~= nil and r.dye ~= nil then
		shown = dmColour(r.colour).tier == 0 and plan.dip or plan.dip + plan.vat
	end
	right.work.active = shown ~= nil
	if shown ~= nil then
		local width = math.floor(34 * math.max(0, math.min(1, done or 0)) + 0.5)
		right.work.fill.active = width > 0
		right.work.fill.w = math.max(1, width)
		right.work.left.hardtext = dmClock(shown)
	end

	local name = i18n.get("uiDyePiece" .. (i - 1))
	if e == nil then
		dmSetTip(left.piece, name .. "\n" .. i18n.get("uiDyeNoPiece"))
		dmSetTip(right.dye, name .. "\n" .. i18n.get("uiDyeSlotTipDye"))
		return nil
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
		local tip = name .. ": " .. bag.dyeBySlot[r.dye].name
		if after.tier ~= 0 then tip = tip .. "\n" .. dmFormat("uiDyeNeedsVat", { time = game.dyeDuration(plan.vat) }) end
		tip = tip .. "\n" .. i18n.get("uiDyeTotal") .. ": " .. dmNum(game.dyeFee("dye", r.colour, e.quality))
		if after.tier ~= 0 and e.worn then tip = tip .. "\n" .. i18n.get("uiDyeTakenOff") end
		dmSetTip(right.dye, tip)
	end
	return shown
end

local function dmRefreshDye(state, bag)
	local vats = dmBySlot(state.vat)
	local dipping, tend = dmDipping()
	local dip = nil
	if dipping then
		dip = { left = math.max(0, (tend - getDbProp("UI:VARIABLES:CURRENT_SERVER_TICK")) / 10),
			done = getDbProp("UI:PHRASE:ACT_BAR_LEN") / 92 }
	end
	local rows = dmDyeRows(vats, bag)
	local plan = dmPlan(state, rows)
	local preview, times = {}, {}
	for i = 1, 6 do
		times[i] = dmRefreshRow(i, state, bag, vats, dip, plan)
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
				others[#others + 1] = i18n.get("uiDyePiece" .. dmInt(e.part)) .. " (" .. dmColour(v.colour).name .. ", " .. dmClock(v.left) .. ")"
			end
		end
	end
	if #others > 0 then
		getUI(DM_P0 .. ":sum:alsovat").hardtext = dmFormat("uiDyeAlsoVat", { list = table.concat(others, ", ") })
	else
		getUI(DM_P0 .. ":sum:alsovat").hardtext = ""
	end
	-- the total and this note are together in the middle of their place
	local note = getUI(DM_P0 .. ":sum:alsovat")
	note.active = #others > 0
	local up = 0
	if #others > 0 then
		note:invalidateCoords()
		note:updateCoords()
		up = math.min(34, math.floor((note.h_real + 4) / 2))  -- 34: the line is at the top of the place
	end
	getUI(DM_P0 .. ":sum:line").y = up

	-- the time is that of the slot that takes longest: the dipping, then the vat
	local total, longest = 0, 0
	for _, d in ipairs(rows) do
		total = total + d.fee
		longest = math.max(longest, times[d.row] or 0)
	end
	getUI(DM_P0 .. ":sum:line:time").hardtext = #rows > 0 and "-  " .. dmClock(longest) or ""
	local money = dmMoney()
	local label = getUI(DM_P0 .. ":sum:line:total")
	label.hardtext = dmNum(total)
	if total > money then label.color = "255 80 60 255" else label.color = "135 243 28 255" end

	getUI(DM_P0 .. ":dipping").active = dipping
	getUI(DM_P0 .. ":buttons").active = not dipping
	if dipping then return end

	local buttons = DM_P0 .. ":buttons"
	getUI(buttons .. ":dye").frozen = #rows == 0 or total > money
	getUI(buttons .. ":clear").frozen = #rows == 0

	if total > money then
		dmError(i18n.get("uiDyeNotEnoughMoney"))
	end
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

-- ---------------------------------------------------------------- the pop-up and drag and drop

local DM_COLUMNS = 6
local DM_MAX_ROWS = 8
-- the silhouettes of the empty slots, helmet to boots, as in dyeing.xml (dye_set)
local DM_SILHOUETTES = { "W_AR_helmet.tga", "W_AR_gilet.tga", "W_AR_armpad.tga", "W_AR_hand.tga", "W_AR_pantabotte.tga", "W_AR_botte.tga" }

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
		if r == 0 then args.tx = what ~= "pigment" and DM_SILHOUETTES[k] or "" end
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
				r.dye, r.colour = free, colour
			else
				dmError(i18n.get("uiDyeNoDye"))
			end
		end
	end
end

function game:dyeChoose(slot)
	local c = dm.choosing
	runAH(nil, "leave_modal", "")
	dm.choosing = nil
	if c == nil then return end
	-- the dipping may have started, or the piece gone into the vat, while the pop-up was open
	if dmRowLocked(c.k, dmBySlot(game.dyeState().vat)) then return end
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
	if dmRowLocked(k, dmBySlot(game.dyeState().vat)) then return end
	local ok
	if what == "piece" then
		local e = bag.armourBySlot[slot]
		ok = e ~= nil and dmInt(e.part) == k - 1 and dmBySlot(game.dyeState().vat)[slot] == nil
	else
		ok = bag.dyeBySlot[slot] ~= nil and dmRowDyeable(k, dmBySlot(game.dyeState().vat))
	end
	if ok then getUICaller().can_drop = true end
end

local function dmDrop(what, k, src)
	local slot = dmBagSlotOf(src)
	if slot == nil then return end
	if dmRowLocked(k, dmBySlot(game.dyeState().vat)) then return end
	dmAssign(what, k, slot, dmBag())
	game:dyeRefresh()
end

-- the free raw material (of a dyeable colour) or pigment (not to grind) of a bag slot: the entry, true for a pigment
local function dmIngredient(bag, slot)
	local e = dm.tab ~= DM_GRIND and bag.pigmentBySlot[slot] or nil
	local pigment = e ~= nil
	if e == nil then e = bag.materialBySlot[slot] end
	if e == nil or e.locked or e.worn or dmInt(e.colour) > 7 then return nil end
	return e, pigment
end

function game:dyeCanDropPiece(p, src) dmCanDrop("piece", p + 1, src) end
function game:dyeDropPiece(p, src) dmDrop("piece", p + 1, src) end
function game:dyeCanDropDye(p, src) dmCanDrop("dye", p + 1, src) end
function game:dyeDropDye(p, src) dmDrop("dye", p + 1, src) end

-- ---------------------------------------------------------------- tab "Make dyes"
-- The player drags raw materials and pigments into the pot. The colours in it decide the dye, whatever their quantities; the
-- quantities decide how many dyes: each takes 10 units of raw material, or a pigment, of every colour. What is over stays in
-- the bag. "Make" grinds the materials colour by colour, then mixes.

-- the biggest and the smallest free stack of the pigments of a colour and grade; the smallest that holds "need" units
local function dmPigmentStacks(bag, colour, grade, need)
	local big, small, fit = nil, nil, nil
	for _, e in ipairs(bag.pigments) do
		if dmInt(e.colour) == colour and dmInt(e.grade) == grade and not e.locked then
			if big == nil or e.quantity > big.quantity then big = e end
			if small == nil or e.quantity < small.quantity then small = e end
			if need ~= nil and e.quantity >= need and (fit == nil or e.quantity < fit.quantity) then fit = e end
		end
	end
	return big, small, fit
end

-- the worst first: the worst material sets the grade of the pigments
local function dmWorstFirst(a, b)
	if a.grade ~= b.grade then return a.grade < b.grade end
	if a.quality ~= b.quality then return a.quality < b.quality end
	return a.slot < b.slot
end

local function dmRecipeText(recipe)
	local names = {}
	for i = 1, #recipe do names[i] = dmColour(recipe[i]).name end
	return table.concat(names, " + ")
end

-- the pot of the tab, or of the one that is shown
local function dmPot(tab)
	return dm.pots[tab or dm.tab] or {}
end

-- the pot without what left the bag: a list of colours { colour, units, pigments, pigmentUnits, materials, materialUnits }
local function dmPotColours(bag)
	local out, by, pot = {}, {}, dmPot()
	for i = #pot, 1, -1 do
		local p = pot[i]
		local e = dmIngredient(bag, p.slot)
		if e == nil or e.sheet ~= p.sheet then
			table.remove(pot, i)
		else
			p.quantity = math.min(p.quantity, dmInt(e.quantity))
		end
	end
	for _, p in ipairs(pot) do
		local e, pigment = dmIngredient(bag, p.slot)
		local c = dmInt(e.colour)
		local g = by[c]
		if g == nil then
			g = { colour = c, pigments = {}, pigmentUnits = 0, materials = {}, materialUnits = 0 }
			by[c] = g
			out[#out + 1] = g
		end
		local item = { slot = p.slot, quantity = p.quantity, grade = dmInt(e.grade), quality = dmInt(e.quality) }
		if pigment then
			g.pigments[#g.pigments + 1] = item
			g.pigmentUnits = g.pigmentUnits + p.quantity
		else
			g.materials[#g.materials + 1] = item
			g.materialUnits = g.materialUnits + p.quantity
		end
	end
	for _, g in ipairs(out) do
		table.sort(g.pigments, dmWorstFirst)
		table.sort(g.materials, dmWorstFirst)
		g.units = g.pigmentUnits * DM_PER_PIGMENT + g.materialUnits
		g.dyes = g.pigmentUnits + math.floor(g.materialUnits / DM_PER_PIGMENT)
	end
	return out
end

-- the dye of the colours in the pot, and whether it needs better ingredients than some of them
local function dmPotResult(colours)
	if #colours == 0 then return nil, false end
	local function mix(grade)
		local pigments = {}
		for i, g in ipairs(colours) do pigments[i] = { colour = g.colour, grade = grade } end
		local result, colour = game.dyeMix(pigments)
		return dmInt(result), dmInt(colour)
	end
	local result, colour = mix(0)
	if result == 0 then return colour, false end
	result, colour = mix(DM_RARE_GRADE)
	local low = 0
	for _, g in ipairs(colours) do
		-- the worst first in both lists
		local p, m = g.pigments[1], g.materials[1]
		if (p ~= nil and p.grade < DM_RARE_GRADE) or (m ~= nil and m.grade < DM_RARE_GRADE) then low = low + 1 end
	end
	return colour, low > DM_RARE_LOW
end

-- what is done to make "count" dyes: the grindings { colour, grade, stacks, count }, and the mixes { quantity, pigments }:
-- a mix takes one stack of pigments per colour, so stacks of several grades need several mixes
local function dmPotPlan(colours, count)
	local grinds, supplies = {}, {}
	for i, g in ipairs(colours) do
		local list, left = {}, count
		for _, p in ipairs(g.pigments) do
			local q = math.min(left, p.quantity)
			if q > 0 then list[#list + 1] = { colour = g.colour, grade = p.grade, slot = p.slot, quantity = q } end
			left = left - q
		end
		if left > 0 then
			local stacks, units, grade = {}, left * DM_PER_PIGMENT, nil
			for _, m in ipairs(g.materials) do
				local q = math.min(units, m.quantity)
				if q > 0 then
					stacks[#stacks + 1] = m.slot
					stacks[#stacks + 1] = q
					grade = grade or m.grade
				end
				units = units - q
			end
			grinds[#grinds + 1] = { colour = g.colour, grade = grade, stacks = stacks, count = left }
			list[#list + 1] = { colour = g.colour, grade = grade, quantity = left }
		end
		supplies[i] = list
	end
	local batches, left = {}, count
	while left > 0 do
		local q = left
		for _, list in ipairs(supplies) do q = math.min(q, list[1].quantity) end
		local pigments = {}
		for i, list in ipairs(supplies) do
			local p = list[1]
			pigments[i] = { colour = p.colour, grade = p.grade, slot = p.slot }
			p.quantity = p.quantity - q
			if p.quantity == 0 then table.remove(list, 1) end
		end
		batches[#batches + 1] = { quantity = q, pigments = pigments }
		left = left - q
	end
	return grinds, batches
end

local function dmMakeWait()
	dm.make.deadline = nltime.getLocalTime() + DM_MAKE_TIMEOUT
end

-- the next step of the dyes being made, called at every refresh: once the pigments are in the bag, they are mixed
local function dmMakeStep(bag)
	local m = dm.make
	if m == nil then return end
	if nltime.getLocalTime() > m.deadline then
		dm.make = nil
		dm.pots[m.tab] = {}
		dmError(i18n.get(m.tab == DM_GRIND and "uiDyeNotGround" or "uiDyeNotMade"))
		return
	end
	if m.sent or m.step <= #m.grinds then return end
	local batch = m.batches[m.batch]
	if batch == nil then return end
	local slots = {}
	for i, p in ipairs(batch.pigments) do
		local e = p.slot ~= nil and bag.pigmentBySlot[p.slot] or nil
		if e == nil or dmInt(e.colour) ~= p.colour or dmInt(e.grade) ~= p.grade or e.quantity < batch.quantity then
			local _, _, fit = dmPigmentStacks(bag, p.colour, p.grade, batch.quantity)
			e = fit
		end
		if e == nil then return end
		slots[i] = dmInt(e.slot)
	end
	m.sent = true
	dmMakeWait()
	game.dyeSendMix(slots, batch.quantity)
end

local function dmSendGrind()
	dmMakeWait()
	game.dyeSendGrind(dm.make.grinds[dm.make.step].stacks)
end

-- the bottle: the shape follows the number of colours, the level the number of dyes, the tint the dye
local function dmRefreshBottle(page, tier, colour, count)
	local b = page.product.bottle
	local shape = "dye_bottle_" .. DM_BOTTLES[tier]
	local function set(view, name)
		if view.texture ~= name then view.texture = name end
	end
	set(b.glass, shape .. ".tga")
	set(b.gloss, shape .. "_gloss.tga")
	b.dye.active = colour ~= nil
	b.cloth.active = colour ~= nil and tier == 2
	if colour == nil then return end
	local level = 1
	if count >= 10 then level = 4 elseif count >= 4 then level = 3 elseif count >= 1 then level = 2 end
	set(b.dye, shape .. "_" .. level .. ".tga")
	local rgb = dmColour(colour).rgb
	b.dye.color = rgb
	b.cloth.color = rgb
end

-- the pot of the tab, and what each colour holds
local function dmRefreshPot(page, colours, idle)
	local pot = idle and dmPot() or {}
	for i = 0, DM_POT_CELLS - 1 do
		local p, path = pot[i + 1], "UI:TEMP:DYE_POT:" .. i .. ":"
		setDbProp64(path .. "SHEET", p ~= nil and getDbProp64(DM_BAG .. ":" .. string.format("%d", p.slot) .. ":SHEET") or 0)
		setDbProp64(path .. "QUALITY", p ~= nil and getDbProp(DM_BAG .. ":" .. string.format("%d", p.slot) .. ":QUALITY") or 0)
		setDbProp64(path .. "QUANTITY", p ~= nil and p.quantity or 0)
	end
	page.start.active = #pot == 0 and idle
	page.help.active = #pot > 0
	for i = 0, 7 do
		local g = colours[i + 1]
		local sum = page.pot["sum" .. i]
		sum.active = g ~= nil
		if g ~= nil then
			dmSetSwatch(sum.sw, dmColour(g.colour).rgb)
			sum.name.hardtext = dmColour(g.colour).name
			local n = string.format("%d", g.units)
			if g.dyes == 0 then n = n .. " / " .. DM_PER_PIGMENT end
			sum.units.hardtext = n
			sum.units.color = g.dyes == 0 and "255 170 60 255" or "190 190 190 255"
		end
	end
end

local function dmNote(page, note, warning)
	page.note.hardtext = note
	page.note.color = warning and "255 170 60 255" or "190 190 190 255"
end

-- the fee, and whether the button can be used
local function dmRefreshFee(page, fee, ready, idle)
	local poor = fee > dmMoney() and idle
	page.product.feeline.fee.hardtext = dmNum(fee)
	page.product.feeline.fee.color = poor and "255 80 60 255" or "135 243 28 255"
	page.buttons.make.frozen = not idle or not ready or poor
	page.buttons.empty.frozen = not idle or #dmPot() == 0
end

local function dmRefreshMake(bag)
	local page = getUI(DM_P1)
	local making, idle = dm.make, dm.make == nil
	if making ~= nil and making.tab ~= DM_MAKE then making = nil end
	local colours = idle and dmPotColours(bag) or {}
	local colour, tooPoor = dmPotResult(colours)
	dmRefreshPot(page, colours, idle)

	-- how many dyes
	local count = #colours > 0 and DM_MAX_DYES or 0
	for _, g in ipairs(colours) do count = math.min(count, g.dyes) end

	-- one line below: what keeps the dye from being made, or what is left over
	local note, warning = "", true
	if #colours > 0 then
		if tooPoor then
			note = i18n.get("uiDyeRareGrade")
		elseif count == 0 then
			note = dmFormat("uiDyeNeedUnits", { n = DM_PER_PIGMENT })
		else
			warning = false
			local left = {}
			for _, g in ipairs(colours) do
				local over = g.units - count * DM_PER_PIGMENT
				if over > 0 then left[#left + 1] = string.format("%d ", over) .. dmColour(g.colour).name end
			end
			if #left > 0 then note = dmFormat("uiDyeLeftOver", { list = table.concat(left, ", ") }) end
		end
	end
	dmNote(page, note, warning)

	-- the dye
	local product = page.product
	if making ~= nil then
		colour, count = making.colour, making.count
		dmRefreshBottle(page, making.tier, colour, count)
	else
		dmRefreshBottle(page, math.max(1, #colours), colour, count)
	end
	local grinds, batches, fee = {}, {}, 0
	if making ~= nil then
		fee = making.fee
	elseif count > 0 and not tooPoor then
		grinds, batches = dmPotPlan(colours, count)
		local ground = 0
		for _, g in ipairs(grinds) do ground = ground + g.count end
		fee = game.dyeFee("grind", ground, 0) + game.dyeFee("mix", count, 0)
	end
	product.rname.hardtext = colour ~= nil and dmColour(colour).name or ""
	product.count.hardtext = colour ~= nil and "x " .. string.format("%d", tooPoor and 0 or count) or ""
	product.count.color = (count == 0 or tooPoor) and "255 170 60 255" or "255 255 255 255"
	product.rtext.hardtext = making ~= nil and i18n.get("uiDyeMaking") or ""
	dmRefreshFee(page, fee, #batches > 0, idle)
	dm.next = { tab = DM_MAKE, grinds = grinds, batches = batches, fee = fee, colour = colour, count = count, tier = math.max(1, #colours) }
end

-- ---------------------------------------------------------------- tab "Grind pigments"
-- The raw materials in the pot become pigments: 10 units of a colour give one, the worst material used sets their grade.

local function dmRefreshGrind(bag)
	local page = getUI(DM_P2)
	local idle = dm.make == nil
	local colours = idle and dmPotColours(bag) or {}
	dmRefreshPot(page, colours, idle)

	local grinds, left, mixed, count = {}, {}, nil, 0
	for _, g in ipairs(colours) do
		if g.dyes > 0 then
			local plan = dmPotPlan({ g }, g.dyes)[1]
			grinds[#grinds + 1] = plan
			count = count + g.dyes
			for _, m in ipairs(g.materials) do
				if m.grade > plan.grade then mixed = plan.grade end
			end
		end
		local over = g.materialUnits - g.dyes * DM_PER_PIGMENT
		if over > 0 then left[#left + 1] = string.format("%d ", over) .. dmColour(g.colour).name end
	end
	if #colours > 0 and count == 0 then
		dmNote(page, dmFormat("uiDyeGrindNeed", { n = DM_PER_PIGMENT }), true)
	elseif mixed ~= nil then
		dmNote(page, dmFormat("uiDyeLowGrade", { grade = game.dyeGradeName(mixed) }), true)
	else
		dmNote(page, #left > 0 and dmFormat("uiDyeLeftOver", { list = table.concat(left, ", ") }) or "", false)
	end

	-- the pigments: those being ground stay until they are in the bag
	local making = dm.make
	local shown = making ~= nil and making.tab == DM_GRIND and making.grinds or grinds
	for i = 0, DM_OUT_CELLS - 1 do
		local g, path = shown[i + 1], "UI:TEMP:DYE_OUT:" .. i .. ":"
		setDbProp64(path .. "SHEET", g ~= nil and dmColour(g.colour).pigments[g.grade + 1] or 0)
		setDbProp64(path .. "QUANTITY", g ~= nil and g.count or 0)
		page.product["o" .. i].active = g ~= nil
	end
	local fee = making ~= nil and making.fee or game.dyeFee("grind", count, 0)
	dmRefreshFee(page, fee, count > 0, idle)
	dm.next = { tab = DM_GRIND, grinds = grinds, batches = {}, fee = fee, count = count }
end

-- what the window takes of the bag: the items there show what is left of them
local function dmRefreshUse(bag)
	local use = {}
	local function add(slot, quantity)
		use[#use + 1] = slot
		use[#use + 1] = quantity
	end
	if dm.tab == 0 then
		local used = {}
		for i = 1, 6 do
			local r = dm.rows[i]
			if r.dye ~= nil then used[r.dye] = (used[r.dye] or 0) + 1 end
		end
		for slot, n in pairs(used) do add(slot, n) end
	elseif dm.make == nil then
		for _, p in ipairs(dmPot()) do
			if dmIngredient(bag, p.slot) ~= nil then add(p.slot, p.quantity) end
		end
	end
	game.dyeUse(use)
end

-- puts a quantity of a bag stack in the pot, 0 takes it out
local function dmPotSet(slot, quantity)
	if dm.make ~= nil then return end
	local bag, pot = dmBag(), dmPot()
	local e, pigment = dmIngredient(bag, slot)
	local at = nil
	for i, p in ipairs(pot) do
		if p.slot == slot then at = i end
	end
	if e == nil or quantity <= 0 then
		if at ~= nil then table.remove(pot, at) end
		game:dyeRefresh()
		return
	end
	quantity = math.min(quantity, dmInt(e.quantity))
	if at ~= nil then
		pot[at].quantity = quantity
	else
		local colours = dmPotColours(bag)
		local mine = nil
		for _, g in ipairs(colours) do
			if g.colour == dmInt(e.colour) then mine = g end
		end
		if mine == nil and dm.tab == DM_MAKE and #colours >= DM_MAX_COLOURS then
			dmError(dmFormat("uiDyeTooManyColours", { n = DM_MAX_COLOURS }))
		elseif #pot >= DM_POT_CELLS then
			dmError(i18n.get("uiDyePotFull"))
		elseif mine ~= nil and not pigment and #mine.materials >= DM_MAX_STACKS then
			dmError(dmFormat("uiDyeTooManyStacks", { n = DM_MAX_STACKS }))
		else
			pot[#pot + 1] = { slot = slot, sheet = e.sheet, quantity = quantity }
		end
	end
	game:dyeRefresh()
end

-- asks how many units of a stack go into the pot
local function dmAskQuantity(slot, caller, quantity)
	dm.asking = slot
	local win = getUI(DM_QUANTITY)
	dmBind(win.sheet, slot)
	runAH(caller, "enter_modal", "group=" .. DM_QUANTITY)
	getUI(DM_QUANTITY .. ":edit:eb").input_string = string.format("%d", quantity)
	runAH(nil, "set_keyboard_focus", "target=" .. DM_QUANTITY .. ":edit:eb|select_all=true")
end

function game:dyeQuantityOk()
	local slot = dm.asking
	local n = tonumber(getUI(DM_QUANTITY .. ":edit:eb").input_string or "")
	dm.asking = nil
	runAH(nil, "leave_modal", "")
	if slot ~= nil and n ~= nil then dmPotSet(slot, math.floor(n)) end
end

function game:dyeCanDropPot(src)
	local slot = dmBagSlotOf(src)
	if slot ~= nil and dm.make == nil and dmIngredient(dmBag(), slot) ~= nil then getUICaller().can_drop = true end
end

function game:dyeDropPot(src)
	local slot = dmBagSlotOf(src)
	if slot == nil or dm.make ~= nil then return end
	local e = dmIngredient(dmBag(), slot)
	if e == nil then return end
	if dmInt(e.quantity) == 1 then
		dmPotSet(slot, 1)
	else
		dmAskQuantity(slot, getUICaller(), dmInt(e.quantity))
	end
end

-- a click on an ingredient changes its quantity, a right click takes it out
function game:dyePotClick(i)
	local p = dmPot()[i + 1]
	if p ~= nil and dm.make == nil then dmAskQuantity(p.slot, getUICaller(), p.quantity) end
end

function game:dyePotOut(i)
	local p = dmPot()[i + 1]
	if p ~= nil then dmPotSet(p.slot, 0) end
end

function game:dyePotEmpty()
	if dm.make ~= nil or dm.pots[dm.tab] == nil then return end
	dm.pots[dm.tab] = {}
	game:dyeRefresh()
end

local function dmStart(tab)
	if dm.make ~= nil or dm.tab ~= tab then return end
	game:dyeRefresh()
	local n = dm.next
	if n == nil or n.tab ~= tab or #n.grinds + #n.batches == 0 or n.fee > dmMoney() then return end
	dm.make = { tab = tab, grinds = n.grinds, step = 1, batches = n.batches, batch = 1, sent = false, made = 0, new = false,
		fee = n.fee, colour = n.colour, count = n.count, tier = n.tier }
	dmMakeWait()
	if #n.grinds > 0 then dmSendGrind() end
	game:dyeRefresh()
end

function game:dyeMake() dmStart(DM_MAKE) end
function game:dyeGrind() dmStart(DM_GRIND) end

-- the ingredients are dragged from the bag: it is opened with the tab. This window makes room when the bag would cover it
local function dmOpenBag()
	local inventory = getUI("ui:interface:inventory")
	if inventory == nil then return end
	-- its page "Bag", not "Equip" or that of an animal
	local tabs = getUI("ui:interface:inventory:header_opened:inv_select", false)
	if tabs ~= nil and tabs.selection ~= 0 then tabs.selection = 0 end
	if inventory.active then return end
	inventory.active = true
	inventory:updateCoords()
	setTopWindow(inventory)
	local win, screen = getUI(DM), getUI("ui:interface")
	local x, w, bx, bw = win.x_real, win.w_real, inventory.x_real, inventory.w_real
	if x + w <= bx or bx + bw <= x or win.y_real + win.h_real <= inventory.y_real
		or inventory.y_real + inventory.h_real <= win.y_real then return end
	if bx - w - 4 >= 0 then
		win.x = win.x + bx - w - 4 - x
	elseif bx + bw + 4 + w <= screen.w_real then
		win.x = win.x + bx + bw + 4 - x
	elseif win.h_real + inventory.h_real + 4 <= screen.h_real then
		-- a narrow screen: the bag goes under this window, and back when it is closed
		dm.bagPlace = { x = inventory.x, y = inventory.y }
		local up = inventory.h_real + 4 - (win.y_real - screen.y_real)
		if up > 0 then win.y = win.y + up else up = 0 end
		inventory.y = inventory.y + win.y_real + up - 4 - (inventory.y_real + inventory.h_real)
		inventory.x = inventory.x + math.max(0, math.min(x, screen.w_real - bw)) - bx
		dm.bagMoved = { x = inventory.x, y = inventory.y }
	else
		setTopWindow(win)
	end
end

-- the bag goes back where it was, unless the player moved it since
local function dmBagBack()
	local inventory = getUI("ui:interface:inventory")
	local place, moved = dm.bagPlace, dm.bagMoved
	dm.bagPlace, dm.bagMoved = nil, nil
	if place == nil or inventory == nil or inventory.x ~= moved.x or inventory.y ~= moved.y then return end
	inventory.x, inventory.y = place.x, place.y
end

-- a pot for one dye of a colour, from the bag: a pigment, or 10 units of raw material in at most "cells" stacks, the lowest
-- grades first
local function dmPotFor(bag, colour, minGrade, cells)
	for grade = minGrade, 4 do
		local _, small = dmPigmentStacks(bag, colour, grade)
		if small ~= nil then return { { slot = dmInt(small.slot), sheet = small.sheet, quantity = 1 } } end
	end
	local all = {}
	for _, e in ipairs(bag.materials) do
		if dmInt(e.colour) == colour and e.grade >= minGrade and dmIngredient(bag, dmInt(e.slot)) ~= nil then all[#all + 1] = e end
	end
	local function fill()
		local out, left = {}, DM_PER_PIGMENT
		for i = 1, math.min(#all, cells) do
			local q = math.min(left, dmInt(all[i].quantity))
			if q > 0 then out[#out + 1] = { slot = dmInt(all[i].slot), sheet = all[i].sheet, quantity = q } end
			left = left - q
		end
		return left <= 0 and out or nil
	end
	table.sort(all, dmWorstFirst)
	local out = fill()
	if out == nil then
		-- many small stacks: the biggest ones
		table.sort(all, function(a, b)
			if a.quantity ~= b.quantity then return a.quantity > b.quantity end
			return a.slot < b.slot
		end)
		out = fill()
	end
	return out
end

-- ---------------------------------------------------------------- tab "Dye book"

-- where the card of a colour is, four per row: two rows of basic colours, four of mixed ones, two of rare ones
local function dmCardPos(c)
	local row = math.floor(c / 4)
	local gap = c < 8 and 0 or c < 24 and 6 or 12
	return 16 + c % 4 * 105, -10 - row * 37 - gap
end

local function dmBuildCards()
	if dm.cards then return end
	local group = getUI(DM_P3 .. ":cards")
	for c = 0, 31 do
		local x, y = dmCardPos(c)
		setDbProp64("UI:TEMP:DYE_BOOK:" .. c .. ":SHEET", dmColour(c).sheet)
		local card = createGroupInstance("dye_card", DM_P3 .. ":cards",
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
		local card = getUI(DM_P3 .. ":cards:c" .. c)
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
		local n = #colour.recipe
		for i = 1, 3 do
			local chip = card["r" .. i]
			chip.active = recipeShown and i <= n
			if i <= n then dmSetSwatch(chip, dmColour(colour.recipe[i]).rgb) end
		end
		card.more.active = recipeShown and #colour.recipes > 1
		card.more.hardtext = "+" .. (#colour.recipes - 1)
		card.more.x = 34 + n * 13
		local tip = colour.name
		if not recipeShown then
			tip = tip .. "\n" .. i18n.get("uiDyeRecipeUnknown")
		else
			if n > 1 then
				for i = 1, #colour.recipes do tip = tip .. "\n" .. dmRecipeText(colour.recipes[i]) end
			end
			if colour.tier == 2 then tip = tip .. "\n" .. i18n.get("uiDyeRareGrade") end
			tip = tip .. "\n" .. i18n.get("uiDyeBookHint")
		end
		dmSetTip(card.b, tip)
	end
	getUI(DM_P3 .. ":counter").hardtext = count .. " / 32"
end

-- a card was clicked: put the pigments of its recipe in the mix
function game:dyeRecipe(c)
	local state = game.dyeState()
	if not (c < 8 or dmHasBit(state.bookMask, c)) then
		dmError(i18n.get("uiDyeRecipeUnknown"))
		return
	end
	if dm.make ~= nil then return end
	-- the pigments count from here
	dm.tab = DM_MAKE
	local bag = dmBag()
	local info = dmColour(c)
	-- the first of its recipes that the bag has the ingredients of
	local pot = nil
	for r = 1, #info.recipes do
		local recipe, items = info.recipes[r], {}
		local low = info.tier == 2 and DM_RARE_LOW or 0
		for i = 1, #recipe do
			local cells = math.min(DM_MAX_STACKS, math.floor(DM_POT_CELLS / #recipe))
			local part = dmPotFor(bag, dmInt(recipe[i]), info.tier == 2 and DM_RARE_GRADE or 0, cells)
			if part == nil and low > 0 then
				low = low - 1
				part = dmPotFor(bag, dmInt(recipe[i]), 0, cells)
			end
			if part == nil then
				items = nil
				break
			end
			for _, p in ipairs(part) do items[#items + 1] = p end
		end
		if items ~= nil then
			pot = items
			break
		end
	end
	if pot == nil then
		dm.tab = 3
		dmError(i18n.get("uiDyeRecipeMissing"))
		return
	end
	dm.pots[DM_MAKE] = pot
	dmUI("header_opened:tabs").selection = DM_MAKE
	for i = 0, 3 do getUI(DM_CONTENT .. ":page" .. i).active = i == DM_MAKE end
	game:dyeTab(DM_MAKE)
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
	head.sepr.w = math.max(1, 433 - to)
end

function game:dyeRefresh()
	local win = getUI(DM)
	if win == nil or not win.active then return end
	local state = game.dyeState()
	local bag = dmBag()
	dmCheckRows(bag, state)
	dmRefreshTabLine()
	if dm.msgUntil ~= 0 and nltime.getLocalTime() > dm.msgUntil then
		dm.msgUntil = 0
		getUI(DM_CONTENT .. ":msgbox:msg").hardtext = ""
	end
	dmMakeStep(bag)
	if dm.tab == 0 then
		dmRefreshDye(state, bag)
	elseif dm.tab == DM_MAKE then
		dmRefreshMake(bag)
	elseif dm.tab == DM_GRIND then
		dmRefreshGrind(bag)
	else
		dmRefreshBook(state)
	end
	dmRefreshUse(bag)
end

function game:dyeOnDraw()
	local now = nltime.getLocalTime()
	if now < dm.nextRefresh then return end
	dm.nextRefresh = now + DM_PERIOD
	game:dyeRefresh()
end

function game:dyeTab(tab)
	dm.tab = tab
	if tab == DM_MAKE or tab == DM_GRIND then dmOpenBag() end
	game:dyeRefresh()
end

-- the C++ calls it when the player talks to a Dye Master
function DyeMaster:open()
	local win = getUI(DM)
	if win == nil then return end
	dm.rows = { {}, {}, {}, {}, {}, {} }
	dm.pots, dm.make = { {}, {} }, nil
	dm.msgUntil = 0
	getUI(DM_CONTENT .. ":msgbox:msg").hardtext = ""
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

-- action: 0 grind, 1 mix, 2 dye
function DyeMaster:onResult(action, ok, colour, firstDiscovery, quantity)
	if not ok then
		dmError(i18n.get("uiDyeRefused"))
	elseif action == 0 then
		-- a colour is ground: the next one; the mix follows when the bag shows the pigments (dmMakeStep)
		if dm.make ~= nil and dm.make.step <= #dm.make.grinds then
			dm.make.step = dm.make.step + 1
			dmMakeWait()
			if dm.make.step <= #dm.make.grinds then
				dmSendGrind()
			elseif dm.make.tab == DM_GRIND then
				dmMessage(dmFormat("uiDyeResultGrind", { n = dm.make.count }))
				dm.make = nil
				dm.pots[DM_GRIND] = {}
			end
		end
	elseif action == 1 then
		local m = dm.make
		if m ~= nil then
			m.made = m.made + dmInt(quantity)
			m.new = m.new or firstDiscovery
			m.batch = m.batch + 1
			m.sent = false
			dmMakeWait()
			if m.batch <= #m.batches then
				game:dyeRefresh()
				return
			end
			firstDiscovery, quantity = m.new, m.made
			dm.make = nil
			dm.pots[m.tab] = {}
		end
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
	end
	game:dyeRefresh()
end

-- the window was closed: a dipping in progress stops (nothing is paid)
function game:dyeClosed()
	dm.make = nil
	game.dyeUse({})
	dmBagBack()
	if dmDipping() then game.dyeSendCancel() end
end

-- the merchant of the Dye Master: the normal trade window
function game:dyeTrade()
	getUI(DM).active = false
	runAH(nil, "context_trade_item", "")
end
