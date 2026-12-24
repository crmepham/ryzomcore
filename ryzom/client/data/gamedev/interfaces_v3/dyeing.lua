-- Classic+ armour dyeing (dyeing.xml): the window of the Dye Master, tabs "Dye armour", "Make dyes", "Grind pigments", "Dye book" and
-- "Pigment book".
-- The C++ (dyeing_client.cpp) provides
--   game.dyeState()      { stamp, recipes, vatSeconds, dippingSeconds, vat = { { slot, colour, left, text } } }
--   game.dyeColour(i)    { name, rgb, tier (0 basic, 1 mixed, 2 rare), recipe (basic colours), recipes (all of them), sheet (of the dye, 0 none),
--                          pigments (their sheets, by grade + 1) }
--   game.dyeBag()        { armour (part 0..5, colour, worn, locked), dyes (colour), pigments (colour, grade),
--                          materials (colour, grade, worn, locked) }, entries { slot, sheet, quantity, quality, name }
--   game.dyePigmentRecipes()  the recipes ground so far { { colour (0..7), grade (the worst), materials = { { sheet, grade } } } }
--   game.dyeMix, game.dyeFee, game.dyeDuration, game.dyeGradeName, game.dyeItemName(sheet), game.dyePreview, game.dyeSend...
-- and calls DyeMaster:open(), DyeMaster:onState() and DyeMaster:onResult(...). The server checks everything again.

DyeMaster = DyeMaster or {}

local DM = "ui:interface:dye_master"
local DM_CONTENT = DM .. ":content"
local DM_P0 = DM_CONTENT .. ":page0"
local DM_P1 = DM_CONTENT .. ":page1"
local DM_P2 = DM_CONTENT .. ":page2"
local DM_P3 = DM_CONTENT .. ":page3"
local DM_P4 = DM_CONTENT .. ":page4"
local DM_QUANTITY = "ui:interface:dye_quantity"
local DM_CHOOSE = "ui:interface:dye_choose"
local DM_BAG = "SERVER:INVENTORY:BAG"
local DM_EMPTY = "UI:TEMP:DYE_EMPTY"
local DM_MAKE, DM_GRIND = 1, 2     -- the tabs with a pot
local DM_BOOK, DM_PIGMENTS = 3, 4  -- the books
local DM_LAST_TAB = 4
local DM_CARD_GRADE = 2           -- the grade whose picture the cards of the Pigment book have (Choice)
local DM_RECIPE_ROWS = 5          -- recipes of a page of the Pigment book
local DM_DIP_ACTION = 16          -- CLIENT_ACTION_TYPE::Dye
local DM_MAX_STACKS = 8           -- bag stacks of one grinding
local DM_PER_PIGMENT = 10
local DM_OUT_CELLS = 8            -- pigments of a grinding: one per basic colour
local DM_MAX_DYES = 99            -- a full stack
local DM_RARE_GRADE = 3           -- Excellent
local DM_RARE_LOW = 1             -- colours of a rare dye that may be of a lower grade
local DM_ALSO_H = 29              -- room for the pieces in the vat that the slots do not show
local DM_POT_CELLS = { 3, 12 }    -- slots of the pots of the tabs DM_MAKE (one per colour of the dye) and DM_GRIND
local DM_BOTTLES = { "basic", "mixed", "rare" }  -- by the kind of the dye
local DM_MAKE_TIMEOUT = 8000      -- ms without an answer of the server
local DM_PERIOD = 200             -- ms between two refreshes of the open window

local dm = {
	rows = { {}, {}, {}, {}, {}, {} },  -- { slot, sheet (of the piece), dye (bag slot), colour (of the dye) }
	pots = { {}, {} },            -- the pots of the tabs DM_MAKE and DM_GRIND: { slot, sheet, quantity }, in the order they were added
	makes = {},                   -- what is being made, by tab: { steps (grindings or mixes), step, fee, count, colour, made, new, deadline }
	bagPlace = nil,               -- where the bag was before it was put under this window
	bagMoved = nil,               -- where it was put
	asking = nil,                 -- the bag slot whose quantity is asked
	askingCell = nil,             -- the slot of the pot it was dropped on
	askingMore = false,           -- the quantity is added to what the pot has, else it is what the pot is to have
	work = {},                    -- the pieces sent to be dyed: bag slot -> "dip" or "vat"
	tab = 0,
	nextRefresh = 0,
	msgUntil = 0,
	choosing = nil,               -- { what = "piece" | "dye", k }
	cards = false,
	colours = {},
	pigment = nil,                -- the colour chosen in the Pigment book (nil: the first known one)
	recipes = {},                 -- the recipes of that colour, in the order of the rows
	recipePage = 1,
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

-- the action bar of a dipping or of dyes being made: { left (seconds), done (0 to 1) }
local function dmProgress(tend)
	return { left = math.max(0, (tend - getDbProp("UI:VARIABLES:CURRENT_SERVER_TICK")) / 10),
		done = math.max(0, math.min(1, getDbProp("UI:PHRASE:ACT_BAR_LEN") / 92)) }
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
	-- (dyes being made have the same action bar)
	if dm.makes[DM_MAKE] ~= nil then dipping = false end
	local dip = dipping and dmProgress(tend) or nil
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
	-- the total and this note are together in the middle of their place
	local note = getUI(DM_P0 .. ":sum:alsovat")
	note.active = #others > 0
	local up = 0
	if #others > 0 then
		-- as many of them as there is room for
		local n = #others
		repeat
			local more = n < #others and " +" .. (#others - n) or ""
			note.hardtext = dmFormat("uiDyeAlsoVat", { list = table.concat(others, ", ", 1, n) .. more })
			note:invalidateCoords()
			note:updateCoords()
			n = n - 1
		until note.h_real <= DM_ALSO_H or n == 0
		up = math.min(16, math.floor((note.h_real + 4) / 2))  -- 16: the line is at the top of the place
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
	getUI(buttons .. ":dye").frozen = #rows == 0 or total > money or dm.makes[DM_MAKE] ~= nil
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

-- what the pot of the tab takes of a bag slot: a free pigment ("Make dyes"), or a free raw material of a dyeable colour
local function dmIngredient(bag, slot)
	local e
	if dm.tab == DM_MAKE then e = bag.pigmentBySlot[slot] else e = bag.materialBySlot[slot] end
	if e == nil or e.locked or e.worn or dmInt(e.colour) > 7 then return nil end
	return e
end

function game:dyeCanDropPiece(p, src) dmCanDrop("piece", p + 1, src) end
function game:dyeDropPiece(p, src) dmDrop("piece", p + 1, src) end
function game:dyeCanDropDye(p, src) dmCanDrop("dye", p + 1, src) end
function game:dyeDropDye(p, src) dmDrop("dye", p + 1, src) end

-- ---------------------------------------------------------------- tab "Make dyes"
-- The player drags up to three pigments over the bowl, one per colour. The same pigment again adds to its slot, also from another stack. The colours decide the dye, whatever the quantities; a
-- dye takes one pigment of every colour. What is over stays in the bag.

-- the free stacks of the same pigment as one of the pot, that one first: the server takes them in this order
local function dmSamePigment(bag, slot)
	local first, out = dmIngredient(bag, slot), {}
	if first == nil then return out end
	for _, e in ipairs(bag.pigments) do
		if e.sheet == first.sheet and e.slot ~= first.slot and not e.locked then out[#out + 1] = e end
	end
	table.sort(out, function(a, b) return a.slot < b.slot end)
	table.insert(out, 1, first)
	return out
end

-- what the pot takes of a pigment or a material at most: one mix makes no more than a full stack of dyes
local function dmMost(bag, e)
	if dm.tab ~= DM_MAKE then return dmInt(e.quantity) end
	local n = 0
	for _, s in ipairs(dmSamePigment(bag, e.slot)) do n = n + dmInt(s.quantity) end
	return math.min(n, DM_MAX_DYES)
end

-- the smallest free stack of the lowest grade of a colour, from a grade on
local function dmPigmentFor(bag, colour, minGrade)
	local best = nil
	for _, e in ipairs(bag.pigments) do
		if dmInt(e.colour) == colour and dmInt(e.grade) >= minGrade and not e.locked
			and (best == nil or e.grade < best.grade or (e.grade == best.grade and e.quantity < best.quantity)) then best = e end
	end
	return best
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

-- the pot without what left the bag: a list of colours { colour, items (the worst first), units, count (dyes or pigments they make) }
local function dmPotColours(bag)
	local out, by, pot = {}, {}, dmPot()
	for i = #pot, 1, -1 do
		local p = pot[i]
		-- (a locked stack stays: the server frees the pigments a moment after a making that was stopped)
		local e = dm.tab == DM_MAKE and bag.pigmentBySlot[p.slot] or dmIngredient(bag, p.slot)
		if e == nil or e.sheet ~= p.sheet then
			table.remove(pot, i)
		else
			if not e.locked then p.quantity = math.min(p.quantity, dmMost(bag, e)) end
		end
	end
	for _, p in ipairs(pot) do
		local e = dmIngredient(bag, p.slot)
		if e ~= nil then
			local c = dmInt(e.colour)
			local g = by[c]
			if g == nil then
				g = { colour = c, items = {}, units = 0 }
				by[c] = g
				out[#out + 1] = g
			end
			g.items[#g.items + 1] = { slot = p.slot, quantity = p.quantity, grade = dmInt(e.grade), quality = dmInt(e.quality) }
			g.units = g.units + p.quantity
		end
	end
	for _, g in ipairs(out) do
		table.sort(g.items, dmWorstFirst)
		g.count = dm.tab == DM_GRIND and math.floor(g.units / DM_PER_PIGMENT) or g.units
	end
	return out
end

-- the dye of the colours in the pot, and whether it needs better pigments than some of them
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
		if g.items[1].grade < DM_RARE_GRADE then low = low + 1 end
	end
	return colour, low > DM_RARE_LOW
end

-- the grinding of a colour: { colour, grade, stacks, count }
local function dmGrindPlan(g)
	local stacks, units = {}, g.count * DM_PER_PIGMENT
	for _, m in ipairs(g.items) do
		local q = math.min(units, m.quantity)
		if q > 0 then
			stacks[#stacks + 1] = m.slot
			stacks[#stacks + 1] = q
		end
		units = units - q
	end
	return { colour = g.colour, grade = g.items[1].grade, stacks = stacks, count = g.count }
end

local function dmMakeWait(m)
	m.deadline = nltime.getLocalTime() + DM_MAKE_TIMEOUT
end

-- the end of what is being made when the server does not answer, called at every refresh
local function dmMakeCheck()
	for tab = DM_MAKE, DM_GRIND do
		local m = dm.makes[tab]
		-- making dyes takes its time
		if m ~= nil and tab == DM_MAKE and dmDipping() then dmMakeWait(m) end
		if m ~= nil and nltime.getLocalTime() > m.deadline then
			dm.makes[tab] = nil
			dm.pots[tab] = {}
			dmError(i18n.get(tab == DM_GRIND and "uiDyeNotGround" or "uiDyeNotMade"))
		end
	end
end

-- the next grinding or mix
local function dmMakeStep(tab)
	local m = dm.makes[tab]
	local s = m.steps[m.step]
	dmMakeWait(m)
	if tab == DM_GRIND then game.dyeSendGrind(s.stacks) else game.dyeSendMix(s.slots, s.quantity) end
end

-- the bottle: the shape follows the kind of the dye (an empty one before there is any), the level the number of dyes, the tint the dye
local function dmRefreshBottle(page, colour, count)
	local tier = colour ~= nil and dmColour(colour).tier + 1 or 1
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

-- the pot of the tab; an empty slot tells what goes there
local function dmRefreshPot(page, idle, bag)
	local pot = (idle or dm.tab == DM_MAKE) and dmPot() or {}
	for i = 0, DM_POT_CELLS[dm.tab] - 1 do
		local p, path = pot[i + 1], "UI:TEMP:DYE_POT:" .. i .. ":"
		setDbProp64(path .. "SHEET", p ~= nil and getDbProp64(DM_BAG .. ":" .. string.format("%d", p.slot) .. ":SHEET") or 0)
		setDbProp64(path .. "QUALITY", p ~= nil and getDbProp(DM_BAG .. ":" .. string.format("%d", p.slot) .. ":QUALITY") or 0)
		setDbProp64(path .. "QUANTITY", p ~= nil and p.quantity or 0)
		dmSetTip(page.pot["s" .. i], p ~= nil and game.dyeItemName(p.sheet)
			or i18n.get(dm.tab == DM_GRIND and "uiDyeGrindTip" or "uiDyePotTip"))
		if dm.tab == DM_GRIND then
			-- a raw material does not show its colour: a drop on it does
			local e = p ~= nil and dmIngredient(bag, p.slot) or nil
			local drop = page.pot["d" .. i]
			drop.active = e ~= nil
			if e ~= nil then drop.c.color = dmColour(dmInt(e.colour)).rgb end
		end
	end
	page.start.active = #pot == 0 and idle
	page.help.active = #pot > 0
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
	local making = dm.makes[DM_MAKE]
	local idle = making == nil
	local colours = idle and dmPotColours(bag) or {}
	local colour, tooPoor = dmPotResult(colours)
	dmRefreshPot(page, idle, bag)

	-- how many dyes
	local count = #colours > 0 and DM_MAX_DYES or 0
	for _, g in ipairs(colours) do count = math.min(count, g.count) end

	-- one line below: what keeps the dye from being made, or what is left over
	local note = ""
	if tooPoor then
		note = i18n.get("uiDyeRareGrade")
	else
		local left = {}
		for _, g in ipairs(colours) do
			if g.units > count then left[#left + 1] = string.format("%d ", g.units - count) .. dmColour(g.colour).name end
		end
		if #left > 0 then note = dmFormat("uiDyeLeftOver", { list = table.concat(left, ", ") }) end
	end
	dmNote(page, note, tooPoor)
	-- (at the place of the help)
	if note ~= "" then page.help.active = false end

	-- the dye
	local product = page.product
	if making ~= nil then colour, count = making.colour, making.count end
	dmRefreshBottle(page, colour, count)
	page.pot.bowl.dye.active = colour ~= nil
	if colour ~= nil then page.pot.bowl.dye.color = dmColour(colour).rgb end
	local batches, fee = {}, making ~= nil and making.fee or 0
	if making == nil and count > 0 and not tooPoor then
		local slots = {}
		for i, g in ipairs(colours) do slots[i] = g.items[1].slot end
		batches = { { quantity = count, slots = slots } }
		fee = game.dyeFee("mix", count, 0)
	end
	product.rname.hardtext = colour ~= nil and game.dyeItemName(dmColour(colour).sheet) or ""
	product.count.hardtext = colour ~= nil and "x " .. string.format("%d", tooPoor and 0 or count) or ""
	product.count.color = (count == 0 or tooPoor) and "255 170 60 255" or "255 255 255 255"
	product.rtext.hardtext = making ~= nil and i18n.get("uiDyeMaking") or ""
	product.work.active = making ~= nil
	page.buttons.active = making == nil
	page.making.active = making ~= nil
	if making ~= nil then
		local running, tend = dmDipping()
		local bar = running and dmProgress(tend) or { left = 0, done = 0 }
		local width = math.floor(116 * bar.done + 0.5)
		product.work.fill.active = width > 0
		product.work.fill.w = math.max(1, width)
		product.work.left.hardtext = running and dmClock(bar.left) or ""
	end
	dmRefreshFee(page, fee, #batches > 0, idle)
	-- grinding is what costs: unless the server says otherwise, mixing is free
	product.feeline.active = fee > 0
	dm.next = { tab = DM_MAKE, steps = batches, fee = fee, colour = colour, count = count }
end

-- ---------------------------------------------------------------- tab "Grind pigments"
-- The raw materials in the pot become pigments: 10 units of a colour give one, the worst material used sets their grade.

local function dmRefreshGrind(bag)
	local page = getUI(DM_P2)
	local making = dm.makes[DM_GRIND]
	local idle = making == nil
	local colours = idle and dmPotColours(bag) or {}
	dmRefreshPot(page, idle, bag)

	local grinds, left, count = {}, {}, 0
	for _, g in ipairs(colours) do
		if g.count > 0 then
			grinds[#grinds + 1] = dmGrindPlan(g)
			count = count + g.count
		end
		local over = g.units - g.count * DM_PER_PIGMENT
		if over > 0 then left[#left + 1] = string.format("%d ", over) .. dmColour(g.colour).name end
	end
	if #colours > 0 and count == 0 then
		dmNote(page, dmFormat("uiDyeGrindNeed", { n = DM_PER_PIGMENT }), true)
	else
		dmNote(page, #left > 0 and dmFormat("uiDyeLeftOver", { list = table.concat(left, ", ") }) or "", false)
	end
	-- (at the place of the help)
	if page.note.hardtext ~= "" then page.help.active = false end

	-- the pigments: those being ground stay until they are in the bag
	local shown = making ~= nil and making.steps or grinds
	for i = 0, DM_OUT_CELLS - 1 do
		local g, path = shown[i + 1], "UI:TEMP:DYE_OUT:" .. i .. ":"
		setDbProp64(path .. "SHEET", g ~= nil and dmColour(g.colour).pigments[g.grade + 1] or 0)
		setDbProp64(path .. "QUANTITY", g ~= nil and g.count or 0)
		local name = g ~= nil and game.dyeItemName(dmColour(g.colour).pigments[g.grade + 1]) or ""
		page.product["o" .. i].active = g ~= nil and #shown > 4
		if g ~= nil then dmSetTip(page.product["o" .. i], name) end
		if i == 0 then
			page.product.one.active = #shown == 1
			page.product.onename.hardtext = #shown == 1 and name or ""
			if g ~= nil then dmSetTip(page.product.one, name) end
		end
		if i < 4 then
			local row = page.product["n" .. i]
			row.active = g ~= nil and #shown > 1 and #shown <= 4
			row.name.hardtext = name
			if g ~= nil then dmSetTip(row.sheet, name) end
		end
	end
	page.mill.dye.active = #shown > 0
	if #shown > 0 then page.mill.dye.color = dmColour(shown[1].colour).rgb end
	local fee = making ~= nil and making.fee or game.dyeFee("grind", count, 0)
	dmRefreshFee(page, fee, count > 0, idle)
	dm.next = { tab = DM_GRIND, steps = grinds, fee = fee, count = count }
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
	elseif dm.makes[dm.tab] == nil then
		for _, p in ipairs(dmPot()) do
			if dm.tab == DM_MAKE then
				local rest = p.quantity
				for _, s in ipairs(dmSamePigment(bag, p.slot)) do
					local n = math.min(rest, dmInt(s.quantity))
					if n > 0 then add(dmInt(s.slot), n) end
					rest = rest - n
				end
			elseif dmIngredient(bag, p.slot) ~= nil then
				add(p.slot, p.quantity)
			end
		end
	end
	game.dyeUse(use)
end

-- where a bag stack is in the pot: a pigment has one place for all its stacks
local function dmPotFind(slot, e)
	for i, p in ipairs(dmPot()) do
		if p.slot == slot or (dm.tab == DM_MAKE and e ~= nil and p.sheet == e.sheet) then return i end
	end
	return nil
end

-- puts a quantity of a bag stack in the pot, 0 takes it out. cell: the slot of the pot it was dropped on; more: added to what is there
local function dmPotSet(slot, quantity, cell, more)
	if dm.makes[dm.tab] ~= nil then return end
	local bag, pot = dmBag(), dmPot()
	local e = dmIngredient(bag, slot)
	local at = dmPotFind(slot, e)
	if e == nil or quantity <= 0 then
		if at ~= nil then table.remove(pot, at) end
		game:dyeRefresh()
		return
	end
	if more and at ~= nil then quantity = quantity + pot[at].quantity end
	quantity = math.min(quantity, dmMost(bag, e))
	if at ~= nil then
		pot[at].quantity = quantity
	elseif dm.tab == DM_MAKE then
		-- one pigment per colour: another grade of the same colour takes its place, and in a full pot the one of the slot it is dropped on
		local to = #pot + 1
		if to > DM_POT_CELLS[DM_MAKE] then to = (cell or 0) + 1 end
		for i, p in ipairs(pot) do
			local other = dmIngredient(bag, p.slot)
			if other ~= nil and dmInt(other.colour) == dmInt(e.colour) then to = i end
		end
		pot[to] = { slot = slot, sheet = e.sheet, quantity = quantity }
	else
		local colours = dmPotColours(bag)
		local mine = nil
		for _, g in ipairs(colours) do
			if g.colour == dmInt(e.colour) then mine = g end
		end
		if #pot >= DM_POT_CELLS[DM_GRIND] then
			dmError(i18n.get("uiDyePotFull"))
		elseif mine ~= nil and #mine.items >= DM_MAX_STACKS then
			dmError(dmFormat("uiDyeTooManyStacks", { n = DM_MAX_STACKS }))
		else
			pot[#pot + 1] = { slot = slot, sheet = e.sheet, quantity = quantity }
		end
	end
	game:dyeRefresh()
end

-- asks how many units of a stack go into the pot, or are to be in it (inPot)
local function dmAskQuantity(slot, caller, quantity, inPot)
	dm.asking = slot
	dm.askingMore = not inPot
	local win = getUI(DM_QUANTITY)
	dmBind(win.sheet, slot)
	win.remove.active = inPot
	win.ok.hardtext = i18n.get(inPot and "uittOK" or "uiDyeButtonAdd")
	runAH(caller, "enter_modal", "group=" .. DM_QUANTITY)
	getUI(DM_QUANTITY .. ":edit:eb").input_string = string.format("%d", quantity)
	runAH(nil, "set_keyboard_focus", "target=" .. DM_QUANTITY .. ":edit:eb|select_all=true")
end

function game:dyeQuantityOk()
	local slot = dm.asking
	local n = tonumber(getUI(DM_QUANTITY .. ":edit:eb").input_string or "")
	dm.asking = nil
	runAH(nil, "leave_modal", "")
	if slot ~= nil and n ~= nil then dmPotSet(slot, math.floor(n), dm.askingCell, dm.askingMore) end
end

-- a raw material may be dropped on the pot of the dyes: the player is told to grind it
local function dmToGrind(bag, slot)
	return dm.tab == DM_MAKE and bag.materialBySlot[slot] ~= nil
end

function game:dyeQuantityRemove()
	local slot = dm.asking
	dm.asking = nil
	runAH(nil, "leave_modal", "")
	if slot ~= nil then dmPotSet(slot, 0) end
end

function game:dyeCanDropPot(src)
	local slot = dmBagSlotOf(src)
	if slot == nil or dm.makes[dm.tab] ~= nil then return end
	local bag = dmBag()
	if dmIngredient(bag, slot) ~= nil or dmToGrind(bag, slot) then getUICaller().can_drop = true end
end

function game:dyeDropPot(src, cell)
	local slot = dmBagSlotOf(src)
	if slot == nil or dm.makes[dm.tab] ~= nil then return end
	local bag = dmBag()
	local e = dmIngredient(bag, slot)
	if e == nil then
		if dmToGrind(bag, slot) then dmError(i18n.get("uiDyeGrindFirst")) end
		return
	end
	-- what the pot does not have yet of it
	local at = dmPotFind(slot, e)
	local free = dmMost(bag, e) - (at ~= nil and dmPot()[at].quantity or 0)
	if free <= 1 then
		if free == 1 then dmPotSet(slot, 1, cell, true) end
	else
		dm.askingCell = cell
		dmAskQuantity(slot, getUICaller(), math.min(free, dmInt(e.quantity)), false)
	end
end

-- a click on a slot of the pot changes its quantity, a right click takes it out
function game:dyePotClick(i)
	local p = dmPot()[i + 1]
	if p ~= nil and dm.makes[dm.tab] == nil then dmAskQuantity(p.slot, getUICaller(), p.quantity, true) end
end

function game:dyePotOut(i)
	local p = dmPot()[i + 1]
	if p ~= nil then dmPotSet(p.slot, 0) end
end

-- a slot was dragged off the pot; one dropped on the pot stays
function game:dyePotDragOut(i)
	local pot = getUICaller().parent
	local x, y = getMousePos()
	if x >= pot.x_real and x < pot.x_real + pot.w_real and y >= pot.y_real and y < pot.y_real + pot.h_real then return end
	game:dyePotOut(i)
end

function game:dyePotEmpty()
	if dm.makes[dm.tab] ~= nil or dm.pots[dm.tab] == nil then return end
	dm.pots[dm.tab] = {}
	game:dyeRefresh()
end

local function dmStart(tab)
	if dm.makes[dm.tab] ~= nil or dm.tab ~= tab then return end
	game:dyeRefresh()
	local n = dm.next
	if n == nil or n.tab ~= tab or #n.steps == 0 or n.fee > dmMoney() then return end
	dm.makes[tab] = { steps = n.steps, step = 1, made = 0, new = false, fee = n.fee, colour = n.colour, count = n.count }
	dmMakeStep(tab)
	game:dyeRefresh()
end

function game:dyeMake() dmStart(DM_MAKE) end
function game:dyeGrind() dmStart(DM_GRIND) end

-- what goes into the pot is dragged from the bag: it is opened with the tab. This window makes room when the bag would cover it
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

-- ---------------------------------------------------------------- tab "Dye book"

-- the recipes of a dye that the player knows: that of a basic one is just its pigment, the others are found by making them
local function dmKnownRecipes(state, c)
	local known = {}
	for _, recipe in ipairs(dmColour(c).recipes) do
		local key = 0
		for _, pigment in ipairs(recipe) do key = key + 2 ^ pigment end
		if #recipe == 1 or state.recipes[key] then known[#known + 1] = recipe end
	end
	return known
end

-- where the card of a colour is, four per row, in the box of its group (dyeing.xml): basic, mixed, rare
local function dmCardPos(c)
	local first, top = 0, -21
	if c >= 24 then
		first, top = 24, -189
	elseif c >= 8 then
		first, top = 8, -83
	end
	return 9 + c % 4 * 104, top - math.floor((c - first) / 4) * 22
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
		local recipes = dmKnownRecipes(state, c)
		local known = #recipes > 0
		if known then count = count + 1 end
		-- a mixed or rare dye shows its name and its colour only once the player made it
		card.name.hardtext = known and colour.name or ""
		local hasIcon = known and colour.sheet ~= 0
		card.icon.active = hasIcon
		card.sw.active = known and not hasIcon
		dmSetSwatch(card.sw, colour.rgb)
		card.q.active = not known
		local tip = i18n.get("uiDyeRecipeUnknown")
		if known then
			tip = game.dyeItemName(colour.sheet)
			if colour.tier > 0 then
				for _, recipe in ipairs(recipes) do tip = tip .. "\n" .. dmRecipeText(recipe) end
			end
			if colour.tier == 2 then tip = tip .. "\n" .. i18n.get("uiDyeRareGrade") end
			tip = tip .. "\n" .. i18n.get("uiDyeBookHint")
		end
		dmSetTip(card.b, tip)
	end
	getUI(DM_P3 .. ":counter").hardtext = count .. " / 32"
end

-- goes to a tab, as a click on it does
local function dmShowTab(tab)
	dmUI("header_opened:tabs").selection = tab
	for i = 0, DM_LAST_TAB do getUI(DM_CONTENT .. ":page" .. i).active = i == tab end
	game:dyeTab(tab)
end

-- a card was clicked: put the pigments of its recipe in the mix
function game:dyeRecipe(c)
	local recipes = dmKnownRecipes(game.dyeState(), c)
	if #recipes == 0 then
		dmError(i18n.get("uiDyeRecipeUnknown"))
		return
	end
	if dm.makes[DM_MAKE] ~= nil then return end
	local bag = dmBag()
	local info = dmColour(c)
	local rare = info.tier == 2
	-- the first of its recipes that the bag has the pigments of, or what the nearest one still needs
	local pot, missing = nil, nil
	for _, recipe in ipairs(recipes) do
		local items, lacks, low = {}, {}, rare and DM_RARE_LOW or 0
		for _, colour in ipairs(recipe) do
			colour = dmInt(colour)
			local any = dmPigmentFor(bag, colour, 0)
			local e = rare and dmPigmentFor(bag, colour, DM_RARE_GRADE) or not rare and any or nil
			if e == nil and any ~= nil and low > 0 then
				low = low - 1
				e = any
			end
			if e ~= nil then
				items[#items + 1] = { slot = dmInt(e.slot), sheet = e.sheet, quantity = 1 }
			else
				lacks[#lacks + 1] = dmColour(colour).name .. (any ~= nil and " (" .. game.dyeGradeName(DM_RARE_GRADE) .. ")" or "")
			end
		end
		if #lacks == 0 then
			pot = items
			break
		end
		if missing == nil or #lacks < #missing then missing = lacks end
	end
	if pot == nil then
		dmError(dmFormat("uiDyeRecipeMissing", { list = table.concat(missing, ", ") }))
		return
	end
	dm.pots[DM_MAKE] = pot
	dmShowTab(DM_MAKE)
end

-- ---------------------------------------------------------------- tab "Pigment book"
-- Any raw materials of a colour make its pigment, the worst one sets the grade: the book remembers each set of materials
-- ground together, whatever the quantities.

-- the recipes ground so far by colour (0..7): each { grade, materials = { { sheet, grade, name } } }, the best grade first,
-- then the fewest materials, then by their names
local function dmGroundRecipes()
	local by = {}
	for c = 0, DM_OUT_CELLS - 1 do by[c] = {} end
	for _, r in ipairs(game.dyePigmentRecipes()) do
		local materials, names = {}, {}
		for i, m in ipairs(r.materials) do
			materials[i] = { sheet = m.sheet, grade = dmInt(m.grade), name = game.dyeItemName(m.sheet) }
		end
		table.sort(materials, function(a, b)
			if a.grade ~= b.grade then return a.grade > b.grade end
			if a.name ~= b.name then return a.name < b.name end
			return a.sheet < b.sheet
		end)
		for i, m in ipairs(materials) do names[i] = m.name end
		local list = by[dmInt(r.colour)]
		list[#list + 1] = { grade = dmInt(r.grade), materials = materials, key = table.concat(names, "\n") }
	end
	for c = 0, DM_OUT_CELLS - 1 do
		table.sort(by[c], function(a, b)
			if a.grade ~= b.grade then return a.grade > b.grade end
			if #a.materials ~= #b.materials then return #a.materials < #b.materials end
			return a.key < b.key
		end)
	end
	return by
end

-- shows a text, or hides it
local function dmSetText(view, text)
	view.active = text ~= ""
	view.hardtext = text
end

-- a row of the book: the materials of a recipe and the pigment they give
local function dmRefreshRecipe(row, i, colour, recipe)
	row.active = recipe ~= nil
	if recipe == nil then return end
	for k = 0, DM_MAX_STACKS - 1 do
		local m = recipe.materials[k + 1]
		setDbProp64("UI:TEMP:DYE_MAT:" .. (i * DM_MAX_STACKS + k) .. ":SHEET", m ~= nil and m.sheet or 0)
		local icon = row["m" .. k]
		icon.active = m ~= nil
		if m ~= nil then dmSetTip(icon, m.name .. "\n" .. game.dyeGradeName(m.grade)) end
		if k > 0 then row["p" .. k].active = m ~= nil end
	end
	local sheet = dmColour(colour).pigments[recipe.grade + 1]
	setDbProp64("UI:TEMP:DYE_REC:" .. i .. ":SHEET", sheet)
	local name = game.dyeItemName(sheet)
	row.name.hardtext = name
	dmSetTip(row.out, name)
	dmSetTip(row.b, recipe.key .. "\n" .. i18n.get("uiDyePigmentRecipeHint"))
end

local function dmRefreshPigments()
	local page = getUI(DM_P4)
	local by = dmGroundRecipes()
	local first, count = nil, 0
	for c = 0, DM_OUT_CELLS - 1 do
		if #by[c] > 0 then
			count = count + 1
			if first == nil then first = c end
		end
	end
	local chosen = dm.pigment
	if chosen == nil or #by[chosen] == 0 then chosen = first end

	for c = 0, DM_OUT_CELLS - 1 do
		local card = page["c" .. c]
		local colour = dmColour(c)
		local known = by[c][1] ~= nil
		-- one picture for every colour, the full bowl, whatever the grades: the recipes below show those
		local sheet = known and colour.pigments[DM_CARD_GRADE + 1] or 0
		setDbProp64("UI:TEMP:DYE_PIG:" .. c .. ":SHEET", sheet)
		card.name.hardtext = known and colour.name or ""
		card.icon.active = sheet ~= 0
		card.sw.active = known and sheet == 0
		dmSetSwatch(card.sw, colour.rgb)
		card.q.active = not known
		card.sel.active = c == chosen
		dmSetTip(card.b, known and colour.name or i18n.get("uiDyePigmentUnknown"))
	end
	page.counter.hardtext = string.format("%d / %d", count, DM_OUT_CELLS)

	dm.recipes = chosen ~= nil and by[chosen] or {}
	local pages = math.max(1, math.ceil(#dm.recipes / DM_RECIPE_ROWS))
	dm.recipePage = math.max(1, math.min(pages, dm.recipePage))
	for i = 0, DM_RECIPE_ROWS - 1 do
		dmRefreshRecipe(page["rec" .. i], i, chosen, dm.recipes[(dm.recipePage - 1) * DM_RECIPE_ROWS + i + 1])
	end
	dmSetText(page.title1, chosen ~= nil and dmFormat("uiDyeRecipesFor", { colour = dmColour(chosen).name }) or "")
	page.empty.active = chosen == nil
	page.pager.active = pages > 1
	page.pager.page.hardtext = string.format("%d / %d", dm.recipePage, pages)
	page.pager.prev.frozen = dm.recipePage == 1
	page.pager.next.frozen = dm.recipePage == pages
end

function game:dyePigmentColour(c)
	if #dmGroundRecipes()[c] == 0 then
		dmError(i18n.get("uiDyePigmentUnknown"))
		return
	end
	dm.pigment, dm.recipePage = c, 1
	game:dyeRefresh()
end

function game:dyeRecipePage(step)
	dm.recipePage = dm.recipePage + step
	game:dyeRefresh()
end

-- the stacks and quantities a recipe takes of the bag: every material, then more stacks, the largest first, up to the
-- stacks of one grinding; whole pigments only when there is enough. Or nil and the names of the materials that lack
local function dmRecipeStacks(bag, recipe)
	local function larger(a, b)
		if a.quantity ~= b.quantity then return a.quantity > b.quantity end
		return a.slot < b.slot
	end
	local chosen, more, lacks = {}, {}, {}
	for _, m in ipairs(recipe.materials) do
		local stacks = {}
		for _, e in ipairs(bag.materials) do
			if e.sheet == m.sheet and not e.locked and not e.worn then stacks[#stacks + 1] = e end
		end
		table.sort(stacks, larger)
		if #stacks == 0 then
			lacks[#lacks + 1] = m.name
		else
			chosen[#chosen + 1] = stacks[1]
			for k = 2, #stacks do more[#more + 1] = stacks[k] end
		end
	end
	if #lacks > 0 then return nil, lacks end
	-- one stack of each stays
	local needed = #chosen
	table.sort(more, larger)
	for k = 1, math.min(#more, DM_MAX_STACKS - needed) do chosen[#chosen + 1] = more[k] end

	local units = 0
	for _, e in ipairs(chosen) do units = units + dmInt(e.quantity) end
	local over = units >= DM_PER_PIGMENT and units % DM_PER_PIGMENT or 0
	-- what is over comes off the last stacks
	local out = {}
	for k = #chosen, 1, -1 do
		local e = chosen[k]
		local cut = math.min(over, dmInt(e.quantity) - (k <= needed and 1 or 0))
		over = over - cut
		local q = dmInt(e.quantity) - cut
		if q > 0 then table.insert(out, 1, { slot = dmInt(e.slot), sheet = e.sheet, quantity = q }) end
	end
	return out
end

-- a row was clicked: its materials are what the pot of "Grind pigments" has
function game:dyePigmentRecipe(i)
	local recipe = dm.recipes[(dm.recipePage - 1) * DM_RECIPE_ROWS + i + 1]
	if recipe == nil or dm.makes[DM_GRIND] ~= nil then return end
	local pot, lacks = dmRecipeStacks(dmBag(), recipe)
	if pot == nil then
		dmError(dmFormat("uiDyeRecipeNeed", { list = table.concat(lacks, ", ") }))
		return
	end
	dm.pots[DM_GRIND] = pot
	dmShowTab(DM_GRIND)
end

-- ---------------------------------------------------------------- the window

-- the line under the tabs stops at the active tab
local function dmRefreshTabLine()
	local head = dmUI("header_opened")
	local tab = dmUI("header_opened:tabs:tab" .. dmInt(dm.tab))
	if head == nil or tab == nil or tab.w_real <= 0 then return end
	local from, to = tab.x_real - head.x_real, tab.x_real - head.x_real + tab.w_real
	head.sepl.active = from > 6
	head.sepl.w = math.max(1, from - 6)
	head.sepr.x = to
	head.sepr.w = math.max(1, 423 - to)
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
	dmMakeCheck()
	if dm.tab == 0 then
		dmRefreshDye(state, bag)
	elseif dm.tab == DM_MAKE then
		dmRefreshMake(bag)
	elseif dm.tab == DM_GRIND then
		dmRefreshGrind(bag)
	elseif dm.tab == DM_BOOK then
		dmRefreshBook(state)
	else
		dmRefreshPigments()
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
	dm.pots, dm.makes = { {}, {} }, {}
	dm.pigment, dm.recipePage = nil, 1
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
		-- what was in the pot stays there
		if action == 0 then dm.makes[DM_GRIND] = nil elseif action == 1 then dm.makes[DM_MAKE] = nil end
	elseif action == 0 then
		-- a colour is ground: the next one
		local m = dm.makes[DM_GRIND]
		if m ~= nil then
			m.step = m.step + 1
			if m.step <= #m.steps then
				dmMakeStep(DM_GRIND)
			else
				dmMessage(dmFormat("uiDyeResultGrind", { n = m.count }))
				dm.makes[DM_GRIND] = nil
				dm.pots[DM_GRIND] = {}
			end
		end
	elseif action == 1 then
		local m = dm.makes[DM_MAKE]
		if m ~= nil then
			m.made = m.made + dmInt(quantity)
			m.new = m.new or firstDiscovery
			m.step = m.step + 1
			if m.step <= #m.steps then
				dmMakeStep(DM_MAKE)
				game:dyeRefresh()
				return
			end
			firstDiscovery, quantity = m.new, m.made
			dm.makes[DM_MAKE] = nil
			dm.pots[DM_MAKE] = {}
		end
		if firstDiscovery and colour >= 8 then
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
	dm.makes = {}
	game.dyeUse({})
	dmBagBack()
	if dmDipping() then game.dyeSendCancel() end
end

-- the merchant of the Dye Master: the normal trade window
function game:dyeTrade()
	getUI(DM).active = false
	runAH(nil, "context_trade_item", "")
end
