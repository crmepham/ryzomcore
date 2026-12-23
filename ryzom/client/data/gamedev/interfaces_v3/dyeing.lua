-- Classic+ armour dyeing (dyeing.xml): the window of the Dye Master, tabs "Dye armour", "Make dyes" and "Dye book".
-- The C++ (dyeing_client.cpp) provides
--   game.dyeState()      { stamp, bookMask, vatSeconds, dippingSeconds, vat = { { slot, colour, left, text } } }
--   game.dyeColour(i)    { name, rgb, tier (0 basic, 1 mixed, 2 rare), recipe (basic colours), sheet (of the dye, 0 none) }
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
local DM_CHOOSE = "ui:interface:dye_choose"
local DM_BAG = "SERVER:INVENTORY:BAG"
local DM_EMPTY = "UI:TEMP:DYE_EMPTY"
local DM_DIP_ACTION = 16          -- CLIENT_ACTION_TYPE::Dye
local DM_MAX_STACKS = 8           -- bag stacks of one grinding
local DM_PER_PIGMENT = 10
local DM_MAX_COLOURS = 3
local DM_MAX_DYES = 99            -- a full stack
local DM_RARE_GRADE = 3           -- Excellent
local DM_CELLS = 9                -- items shown for one colour: a pigment and 8 stacks
local DM_MAKE_TIMEOUT = 8000      -- ms without an answer of the server
local DM_PERIOD = 200             -- ms between two refreshes of the open window

local dm = {
	rows = { {}, {}, {}, {}, {}, {} },  -- { slot, sheet (of the piece), dye (bag slot), colour (of the dye) }
	chosen = {},                  -- the colours of the dye to make, in the order they were clicked
	qty = 1,                      -- dyes to make
	make = nil,                   -- the dye being made: { grinds, step, colours, mixing, deadline }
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

function game:dyeCanDropPiece(p, src) dmCanDrop("piece", p + 1, src) end
function game:dyeDropPiece(p, src) dmDrop("piece", p + 1, src) end
function game:dyeCanDropDye(p, src) dmCanDrop("dye", p + 1, src) end
function game:dyeDropDye(p, src) dmDrop("dye", p + 1, src) end

-- ---------------------------------------------------------------- tab "Make dyes"
-- The player chooses 1 to 3 colours and a number of dyes; what is used is chosen here: pigments in the bag first, then raw
-- materials, the lowest grades first, never a locked item. "Make" grinds what is missing, colour by colour, then mixes.

local function dmFree(e)
	return not e.locked and not e.worn
end

-- the free pigments of a colour and grade: units in the biggest and in the smallest stack, that smallest stack
local function dmPigmentStacks(bag, colour, grade)
	local big, small = nil, nil
	for _, e in ipairs(bag.pigments) do
		if dmInt(e.colour) == colour and dmInt(e.grade) == grade and dmFree(e) then
			if big == nil or e.quantity > big.quantity then big = e end
			if small == nil or e.quantity < small.quantity then small = e end
		end
	end
	return big, small
end

-- the free raw materials of a colour, of this grade or better, the worst first
local function dmMaterials(bag, colour, grade)
	local out = {}
	for _, e in ipairs(bag.materials) do
		if dmInt(e.colour) == colour and e.grade >= grade and dmFree(e) then out[#out + 1] = e end
	end
	table.sort(out, function(a, b)
		if a.grade ~= b.grade then return a.grade < b.grade end
		if a.quality ~= b.quality then return a.quality < b.quality end
		return a.slot < b.slot
	end)
	return out
end

-- stacks (8 at most, the worst first) that hold the units needed and give pigments of exactly this grade: { slot, quantity }
-- each; nil when they cannot. Second value: the units the 8 biggest stacks hold
local function dmPickMaterials(bag, colour, grade, units)
	local all = dmMaterials(bag, colour, grade)
	-- the worst material sets the grade: one of this grade has to be used
	if #all == 0 or dmInt(all[1].grade) ~= grade then return nil, 0 end
	local rank = {}
	for i, e in ipairs(all) do rank[e] = i end
	local big = {}
	for i, e in ipairs(all) do big[i] = e end
	table.sort(big, function(a, b)
		if a.quantity ~= b.quantity then return a.quantity > b.quantity end
		return rank[a] < rank[b]
	end)
	while #big > DM_MAX_STACKS do table.remove(big) end
	local has, held = false, 0
	for _, e in ipairs(big) do has = has or dmInt(e.grade) == grade end
	if not has then big[#big] = all[1] end
	for _, e in ipairs(big) do held = held + dmInt(e.quantity) end
	if held < units then return nil, held end

	local function take(list)
		local out, left = {}, units
		for _, e in ipairs(list) do
			if left > 0 and #out < DM_MAX_STACKS then
				local q = math.min(left, dmInt(e.quantity))
				out[#out + 1] = { slot = dmInt(e.slot), quantity = q }
				left = left - q
			end
		end
		return left == 0 and out or nil
	end
	-- the worst stacks when 8 of them are enough, otherwise the biggest ones
	local out = take(all)
	if out == nil then
		table.sort(big, function(a, b) return rank[a] < rank[b] end)
		out = take(big)
	end
	return out, held
end

-- how many dyes the bag allows for a colour
local function dmCapacity(bag, colour, minGrade)
	local best = 0
	for grade = minGrade, 4 do
		local big, small = dmPigmentStacks(bag, colour, grade)
		local _, held = dmPickMaterials(bag, colour, grade, 0)
		local n = math.floor(held / DM_PER_PIGMENT)
		if small ~= nil and n > 0 then n = n + dmInt(small.quantity) end
		if big ~= nil then n = math.max(n, dmInt(big.quantity)) end
		best = math.max(best, n)
	end
	return math.min(best, DM_MAX_DYES)
end

-- what a colour takes for some dyes: { grade, items = { { slot, quantity } } (what is shown), grind (stacks) or nil, ground }
local function dmPlan(bag, colour, minGrade, count)
	for grade = minGrade, 4 do
		local big = dmPigmentStacks(bag, colour, grade)
		if big ~= nil and big.quantity >= count then
			return { colour = colour, grade = grade, items = { { slot = dmInt(big.slot), quantity = count } }, ground = 0 }
		end
	end
	for grade = minGrade, 4 do
		-- the new pigments join a stack in the bag: with several, count on the smallest
		local _, small = dmPigmentStacks(bag, colour, grade)
		local held = small ~= nil and dmInt(small.quantity) or 0
		local ground = count - held
		local used = ground > 0 and dmPickMaterials(bag, colour, grade, ground * DM_PER_PIGMENT) or nil
		if used ~= nil then
			local items = {}
			if held > 0 then items[1] = { slot = dmInt(small.slot), quantity = held } end
			for _, u in ipairs(used) do items[#items + 1] = u end
			return { colour = colour, grade = grade, items = items, grind = used, ground = ground }
		end
	end
	return nil
end

-- units of raw material held of a colour
local function dmUnits(bag, colour, minGrade)
	local n = 0
	for _, e in ipairs(dmMaterials(bag, colour, minGrade)) do n = n + dmInt(e.quantity) end
	return n
end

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

local function dmIsChosen(colour)
	for i, c in ipairs(dm.chosen) do
		if c == colour then return i end
	end
	return nil
end

-- the dye the chosen colours make: colour, known to the player, the lowest grade it takes
local function dmMakeResult(state)
	if #dm.chosen == 0 then return nil, false, 0 end
	local function mix(grade)
		local pigments = {}
		for i, c in ipairs(dm.chosen) do pigments[i] = { colour = c, grade = grade } end
		local result, colour = game.dyeMix(pigments)
		return dmInt(result), dmInt(colour)
	end
	local minGrade = 0
	local result, colour = mix(0)
	if result ~= 0 then
		minGrade = DM_RARE_GRADE
		result, colour = mix(DM_RARE_GRADE)
	end
	local sorted = {}
	for i, c in ipairs(dm.chosen) do sorted[i] = c end
	table.sort(sorted)
	local known = (colour < 8 or dmHasBit(state.bookMask, colour)) and dmSameRecipe(dmColour(colour).recipe, sorted)
	return colour, known, minGrade
end

-- the next step of the dye being made, called at every refresh: once every pigment is in the bag, they are mixed
local function dmMakeStep(bag)
	local m = dm.make
	if m == nil then return end
	if nltime.getLocalTime() > m.deadline then
		dm.make = nil
		dmError(i18n.get("uiDyeNotMade"))
		return
	end
	if m.mixing or m.step <= #m.grinds then return end
	local slots = {}
	for i, p in ipairs(m.plans) do
		local big = dmPigmentStacks(bag, p.colour, p.grade)
		if big == nil or big.quantity < m.count then return end
		slots[i] = dmInt(big.slot)
	end
	m.mixing = true
	game.dyeSendMix(slots, m.count)
end

local function dmSendGrind()
	local list = {}
	for _, u in ipairs(dm.make.grinds[dm.make.step].grind) do
		list[#list + 1] = u.slot
		list[#list + 1] = u.quantity
	end
	dm.make.deadline = nltime.getLocalTime() + DM_MAKE_TIMEOUT
	game.dyeSendGrind(list)
end

local function dmRefreshMake(state, bag)
	dmMakeStep(bag)
	local colour, known, minGrade = dmMakeResult(state)
	local page = getUI(DM_P1)

	for c = 0, 7 do
		local chip = getUI(DM_P1 .. ":chip" .. c)
		local info = dmColour(c)
		local chosen = dmIsChosen(c) ~= nil
		local n = dmCapacity(bag, c, chosen and minGrade or 0)
		chip.name.hardtext = info.name
		if n > 0 then
			chip.count.hardtext = "x" .. string.format("%d", n)
		else
			chip.count.hardtext = string.format("%d / %d", math.min(dmUnits(bag, c, chosen and minGrade or 0), 9), DM_PER_PIGMENT)
		end
		local bright = n > 0 or chosen
		chip.name.color = bright and "255 255 255 255" or "130 130 130 255"
		chip.count.color = n > 0 and "135 243 28 255" or "130 130 130 255"
		dmSetSwatch(chip.sw, info.rgb, bright and 255 or 90)
		chip.sel.active = chosen
	end

	local max = DM_MAX_DYES
	for _, c in ipairs(dm.chosen) do max = math.min(max, dmCapacity(bag, c, minGrade)) end
	if #dm.chosen == 0 then max = 0 end
	if dm.make == nil then dm.qty = math.max(1, math.min(dm.qty, max)) end

	-- a row per chosen colour: what is used
	local plans, ground = {}, 0
	for r = 1, DM_MAX_COLOURS do
		local row = getUI(DM_P1 .. ":need" .. (r - 1))
		local c = dm.chosen[r]
		row.active = c ~= nil
		if c ~= nil then
			dmSetSwatch(row.sw, dmColour(c).rgb)
			row.name.hardtext = dmColour(c).name
			local plan = dm.make ~= nil and dm.make.plans[r] or dmPlan(bag, c, minGrade, dm.qty)
			if plan ~= nil then
				plans[#plans + 1] = plan
				ground = ground + plan.ground
			end
			row.missing.active = plan == nil
			if plan == nil then
				row.missing.hardtext = dmFormat(minGrade > 0 and "uiDyeNeedsRare" or "uiDyeNeeds", { n = dmUnits(bag, c, minGrade), total = DM_PER_PIGMENT })
			end
			for i = 1, DM_CELLS do
				local cell = row["c" .. (i - 1)]
				local item = plan ~= nil and dm.make == nil and plan.items[i] or nil
				cell.active = item ~= nil
				if item ~= nil then
					dmBind(cell.s, item.slot)
					cell.qty.hardtext = string.format("%d", item.quantity)
				end
			end
		end
	end
	local ready = #dm.chosen > 0 and #plans == #dm.chosen

	page.info.active = #dm.chosen > 0
	page.start.active = #dm.chosen == 0
	page.start2.active = #dm.chosen == 0
	page.product.active = #dm.chosen > 0
	if #dm.chosen == 0 then return end

	local product = page.product
	local sheet = 0
	product.rsw.active = false
	if known then
		product.rname.hardtext = dmColour(colour).name
		product.rtext.hardtext = #dm.chosen > 1 and dmRecipeText(colour) or ""
		sheet = dmColour(colour).sheet
		if sheet == 0 then
			product.rsw.active = true
			dmSetSwatch(product.rsw, dmColour(colour).rgb)
		end
	else
		product.rname.hardtext = "uiDyeUnknownMix"
		product.rtext.hardtext = "uiDyeTryIt"
	end
	if dm.make ~= nil then product.rtext.hardtext = "uiDyeMaking" end
	product.rname.y = product.rtext.hardtext == "" and -38 or -28
	setDbProp64("UI:TEMP:DYE_RESULT:SHEET", sheet)
	product.result.active = sheet ~= 0
	product.rq.active = not known
	product.amount.n.hardtext = string.format("%d", dm.qty)
	local fee = dm.make ~= nil and dm.make.fee or game.dyeFee("grind", ground, 0) + game.dyeFee("mix", dm.qty, 0)
	product.fee.hardtext = dmNum(fee)
	product.fee.color = fee > dmMoney() and dm.make == nil and "255 80 60 255" or "135 243 28 255"
	product.make.frozen = dm.make ~= nil or not ready or fee > dmMoney()
	product.max.frozen = dm.make ~= nil or dm.qty >= max
	dm.plans = ready and plans or nil
	dm.fee = fee
	dm.max = max
end

function game:dyePickColour(c)
	if dm.make ~= nil then return end
	local at = dmIsChosen(c)
	if at ~= nil then
		table.remove(dm.chosen, at)
	elseif #dm.chosen >= DM_MAX_COLOURS then
		dmError(dmFormat("uiDyeTooManyColours", { n = DM_MAX_COLOURS }))
		return
	else
		dm.chosen[#dm.chosen + 1] = c
	end
	dm.plans = nil
	game:dyeRefresh()
end

function game:dyeMakeCount(step)
	if dm.make ~= nil then return end
	dm.qty = math.max(1, dm.qty + step)
	game:dyeRefresh()
end

function game:dyeMakeMax()
	if dm.make ~= nil then return end
	dm.qty = math.max(1, dm.max or 1)
	game:dyeRefresh()
end

function game:dyeMake()
	if dm.make ~= nil then return end
	game:dyeRefresh()
	if dm.plans == nil or #dm.chosen == 0 or dm.fee > dmMoney() then return end
	local grinds = {}
	for _, p in ipairs(dm.plans) do
		if p.grind ~= nil then grinds[#grinds + 1] = p end
	end
	dm.make = { plans = dm.plans, grinds = grinds, step = 1, count = dm.qty, fee = dm.fee, mixing = false,
		deadline = nltime.getLocalTime() + DM_MAKE_TIMEOUT }
	if #grinds > 0 then dmSendGrind() end
	game:dyeRefresh()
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
	if dm.make ~= nil then return end
	dm.chosen = {}
	for i, colour in ipairs(dmColour(c).recipe) do dm.chosen[i] = dmInt(colour) end
	dm.qty = 1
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
	if dm.msgUntil ~= 0 and nltime.getLocalTime() > dm.msgUntil then
		dm.msgUntil = 0
		getUI(DM_CONTENT .. ":msgbox:msg").hardtext = ""
	end
	if dm.tab == 0 then
		dmRefreshDye(state, bag)
	elseif dm.tab == 1 then
		dmRefreshMake(state, bag)
	else
		dmRefreshBook(state)
	end
	if dm.tab ~= 1 then dmMakeStep(bag) end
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
	dm.chosen, dm.qty, dm.make = {}, 1, nil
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
		if dm.make ~= nil and not dm.make.mixing then
			dm.make.step = dm.make.step + 1
			dm.make.deadline = nltime.getLocalTime() + DM_MAKE_TIMEOUT
			if dm.make.step <= #dm.make.grinds then dmSendGrind() end
		end
	elseif action == 1 then
		dm.make = nil
		dm.qty = 1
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
	if dmDipping() then game.dyeSendCancel() end
end

-- the merchant of the Dye Master: the normal trade window
function game:dyeTrade()
	getUI(DM).active = false
	runAH(nil, "context_trade_item", "")
end
