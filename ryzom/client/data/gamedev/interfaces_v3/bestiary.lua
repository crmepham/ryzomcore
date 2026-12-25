-- Classic+ Bestiary (bestiary.xml): the list window of the companions the player stored in it (a tab per habitat, a completion block,
-- 3 cards per row) and the window of one companion (bestiary_detail) with its 3D view, roles and combat values.
-- The data comes from three functions of C++:
--   getCompanionTickets(): the one place that knows where the companions come from (the companion tickets of the Bestiary
--     inventory, INVENTORY:BESTIARY: the player stores a ticket by dragging it from the bag onto the list window, and takes it back
--     by dragging the icon of a card, or of the detail window, onto the bag): an array of { slot (in the Bestiary inventory), ticketSheet, beastSheet, name, speciesName, creatureLevel, roles, maxLevel, levels {3}, xp {3},
--     xpNext {3}, tamedDate, tamedDateText, habitat, kills, infoKnown }
--   getTameableSpecies(): every creature sheet the Tame action works on, { sheet, habitat, predator } (filtered here with
--     bestiary_species.lua: the ones the world spawns, up to the highest taming level)
--   getCreatureInfo(sheet): { speciesName, level, race, habitat, predator, damageTypes, protections, resists }
-- C++ calls game:bestiaryRefresh() when the info of a ticket arrives, or a ticket comes or leaves the Bestiary inventory, while one
-- of the windows is open.

local BEST_ROOT = "ui:interface:bestiary"
local BEST_CONTENT = BEST_ROOT .. ":content"
local DET_ROOT = "ui:interface:bestiary_detail"
local DET_CONTENT = DET_ROOT .. ":content"

-- the habitat of each tab (the first one shows all); a creature of another habitat is only in the first tab
local BEST_TAB_HABITATS = { "", "forest", "desert", "jungle", "lakes", "primeroots" }
-- the picture of each region's landscape shown behind the creature in the detail window (taken in the game at the camera's angle)
local BEST_BACKDROPS = { forest = "bestiary_bg_forest.jpg", desert = "bestiary_bg_desert.jpg", jungle = "bestiary_bg_jungle.jpg",
	lakes = "bestiary_bg_lakes.jpg", primeroots = "bestiary_bg_primeroots.jpg" }
local BEST_HABITAT_KEYS = {
	forest = "uiBestiaryHabForest", desert = "uiBestiaryHabDesert", jungle = "uiBestiaryHabJungle",
	lakes = "uiBestiaryHabLakes", primeroots = "uiBestiaryHabPrimeRoots",
}
-- the names of the roles (the ones of the companion tooltip): Guard is the role of a predator in the place of Heal
local BEST_ROLE_KEYS = { "uihelpCompanionRoleLoot", "uihelpCompanionRoleHeal", "uihelpCompanionRoleCare" }
local BEST_GUARD_KEY = "uihelpCompanionRoleGuard"
local BEST_PREDATOR_BIT = 128    -- bit 7 of the roles: the beast is a predator

-- widths of the bars of bestiary.xml
local BEST_CARD_BAR_W = 136
local BEST_DETAIL_BAR_W = 300
local BEST_COMP_BAR_W = 616

-- the camera of the detail window (fov 5) and its view (the scene is 298 x 255)
local BEST_FOV_FACTOR = 0.0873   -- 2 * tan(fov / 2): the width seen at a distance d is d * BEST_FOV_FACTOR
local BEST_ASPECT = 298 / 255    -- width / height of the scene: the height seen is the width / BEST_ASPECT
local BEST_TARGET_Z = -0.85      -- height of the point the camera looks at (target of the camera of the xml)
local BEST_FIT_MARGIN = 1.0      -- the creature fills the view (its box comes from the bone spheres, already generous)

local bestTab = 0                -- selected tab (remembered while the client runs)
local bestSetting = false        -- the tab is being set by the script, not clicked
local bestShown = {}             -- the tickets of the cards of the list, in order (a click gives an index in it)
local bestSignature = nil        -- what the list was built from: it is built again only when that changes
local bestDetail = nil           -- the ticket of the detail window: { slot, beastSheet }
local bestFitVersion = -1        -- measure of the creature of the detail window the camera was fitted to
local bestTameable = nil         -- getTameableSpecies(), kept: the sheets do not change while the client runs
local bestInfo = {}              -- getCreatureInfo(sheet), kept
local bestIconSlot = -1          -- the Bestiary slot the icon of the detail window is bound to

local function bestUI(path)
	return getUI(BEST_CONTENT .. ":" .. path)
end

local function detUI(path)
	return getUI(DET_CONTENT .. ":" .. path)
end

local function bestFormat(key, a, b, c)
	local s = findReplaceAll(i18n.get(key), "%1", tostring(a))
	if b ~= nil then s = findReplaceAll(s, "%2", tostring(b)) end
	if c ~= nil then s = findReplaceAll(s, "%3", tostring(c)) end
	return s
end

local function bestIsPredator(t)
	return math.floor(t.roles / BEST_PREDATOR_BIT) % 2 == 1
end

-- the number of roles of a ticket: 3 (loot, heal, care), 2 for a predator (loot, guard)
local function bestRoleCount(t)
	if bestIsPredator(t) then return 2 end
	return 3
end

-- the name of the role k (1 loot, 2 heal or guard, 3 care) of a ticket, nil when it has no such role (a predator has no care)
local function bestRoleName(t, k)
	if bestIsPredator(t) then
		if k == 2 then return i18n.get(BEST_GUARD_KEY) end
		if k == 3 then return nil end
	end
	return i18n.get(BEST_ROLE_KEYS[k])
end

-- a bar of the best_bar template of width w for the role k of a ticket; withMax adds the highest level ("Loot 37 / 60")
local function bestRoleBar(bar, t, k, withMax, w)
	local name = bestRoleName(t, k)
	if bar == nil then return end
	bar.active = name ~= nil
	if name == nil then return end
	local fill = bar:find("fill")
	local text = bar:find("text")
	if not t.infoKnown then
		fill.w = 0
		text.hardtext = name .. " ..."
		return
	end
	local level = t.levels[k]
	local fw = 0
	if t.maxLevel > 0 then fw = math.floor(w * math.min(level, t.maxLevel) / t.maxLevel) end
	fill.w = fw
	if withMax then
		text.hardtext = name .. " " .. level .. " / " .. t.maxLevel
	else
		text.hardtext = name .. " " .. level
	end
end

local function bestHabitatName(habitat)
	local key = BEST_HABITAT_KEYS[habitat]
	if key == nil then return i18n.get("uiBestiaryHabUnknown") end
	return i18n.get(key)
end

-- getCreatureInfo(sheet), kept (false when the sheet is unknown)
local function bestCreatureInfo(sheet)
	if bestInfo[sheet] == nil then bestInfo[sheet] = getCreatureInfo(sheet) or false end
	return bestInfo[sheet]
end

-- the companions, species by species
local function bestSortedTickets()
	local all = getCompanionTickets()
	-- the numbers come as floats ("5.0" once written): whole numbers for the texts and the db paths
	for _, t in ipairs(all) do
		for _, k in ipairs({ "slot", "creatureLevel", "roles", "maxLevel", "tamedDate" }) do t[k] = math.floor(t[k]) end
		for _, k in ipairs({ "levels", "xp", "xpNext" }) do
			for j = 1, #t[k] do t[k][j] = math.floor(t[k][j]) end
		end
	end
	-- species by species: the creatures of one kind together (all the Gingos), the weakest first, then by name
	for _, t in ipairs(all) do
		local info = getCreatureInfo(t.beastSheet)
		t.race = (info ~= nil and info.race) or ""
	end
	table.sort(all, function(a, b)
		if a.race ~= b.race then return a.race < b.race end
		if a.creatureLevel ~= b.creatureLevel then return a.creatureLevel < b.creatureLevel end
		if a.speciesName ~= b.speciesName then return a.speciesName < b.speciesName end
		if a.name ~= b.name then return a.name < b.name end
		return a.slot < b.slot
	end)
	return all
end

local function bestTicketSignature(t)
	return table.concat({ t.slot, t.beastSheet, t.name, t.creatureLevel, t.roles, t.maxLevel, t.levels[1], t.levels[2], t.levels[3],
		tostring(t.infoKnown) }, ",")
end

-- the species a player can tame, as an array of { sheet, habitat, predator } and by sheet: the sheets the Tame action works on
-- that the world spawns and that are not above the highest level of a taming action (bestiary_species.lua; without that
-- file every sheet the Tame action works on counts)
local function bestTameableSpecies()
	if bestTameable == nil then
		local list, by = {}, {}
		for _, s in ipairs(getTameableSpecies()) do
			local keep = true
			if BestiarySpawning ~= nil then
				local info = getCreatureInfo(s.sheet)
				keep = BestiarySpawning[s.sheet] == true and info ~= nil and info.level <= BestiaryMaxTameLevel
			end
			if keep then
				table.insert(list, s)
				by[s.sheet] = s
			end
		end
		bestTameable = { list = list, by = by }
	end
	return bestTameable
end

-- what a held companion is worth for the completion: 0.5 for the species, up to 1 with every role at its highest level
local function bestTicketProgress(t)
	local n = bestRoleCount(t)
	local sum = 0
	if t.infoKnown and t.maxLevel > 0 then
		for k = 1, n do sum = sum + math.min(t.levels[k], t.maxLevel) / t.maxLevel end
	end
	return 0.5 + 0.5 * sum / n
end

-- the completion of the species of a habitat ("" = all): { held, total, average (0 to 1), percent (whole, 100 only when complete) }.
-- Each species counts 0 when no ticket of it is held, else the progress of its best ticket.
local function bestCompletion(all, habitat)
	local species = bestTameableSpecies()
	local best = {}
	for _, t in ipairs(all) do
		if t.beastSheet ~= "" and species.by[t.beastSheet] ~= nil then
			local p = bestTicketProgress(t)
			if best[t.beastSheet] == nil or p > best[t.beastSheet] then best[t.beastSheet] = p end
		end
	end
	local held, total, sum, complete = 0, 0, 0, true
	for _, s in ipairs(species.list) do
		if habitat == "" or s.habitat == habitat then
			total = total + 1
			local p = best[s.sheet]
			if p ~= nil then
				held = held + 1
				sum = sum + p
			end
			if p == nil or p < 1 - 1e-9 then complete = false end
		end
	end
	local average = 0
	if total > 0 then average = sum / total end
	local percent = math.floor(average * 100)
	if total == 0 then
		percent = 0
	elseif complete then
		percent = 100
	elseif percent > 99 then
		percent = 99
	end
	return { held = held, total = total, average = average, percent = percent, complete = complete }
end

local function bestBuildRows(tickets)
	local list = bestUI("entries")
	if list == nil then return end
	list:clear()
	bestShown = tickets
	local rows = math.ceil(#tickets / 3)
	for r = 1, rows do
		local args = { id = "r" .. r }
		for c = 0, 2 do
			local i = (r - 1) * 3 + c + 1
			local t = tickets[i]
			args["s" .. c] = tostring(t ~= nil and t.slot or 0)
			args["i" .. c] = tostring(math.floor(i))
		end
		local g = createGroupInstance("best_row", BEST_CONTENT .. ":entries", args)
		if g ~= nil then
			for c = 0, 2 do
				local t = tickets[(r - 1) * 3 + c + 1]
				local card = g:find("c" .. c)
				if card ~= nil then
					card.active = t ~= nil
					if t ~= nil then
						-- the texts are cut with "..." by the gui at the right padding of the card
						card:find("name").hardtext = t.name
						-- a companion that kept the name of its species shows its kind on line 2 (no repeated name)
						if t.name == t.speciesName then
							local info = bestCreatureInfo(t.beastSheet)
							if info and info.predator then
								card:find("species").hardtext = i18n.get("uiBestiaryPredator")
							else
								card:find("species").hardtext = i18n.get("uiBestiaryHerbivore")
							end
						else
							card:find("species").hardtext = t.speciesName
						end
						for k = 1, 3 do bestRoleBar(card:find("b" .. (k - 1)), t, k, false, BEST_CARD_BAR_W) end
					end
				end
			end
			list:addChild(g)
		end
	end
end

-- the completion block of the list window for the tab: the companions the tab shows out of the kinds of mob a player can tame there
local function bestRefreshCompletion(comp, held)
	bestUI("comp_title").hardtext = i18n.get("uiBestiarySecCompletion")
	bestUI("comp_count").hardtext = bestFormat("uiBestiaryTamedCount", held, comp.total)
	local bar = bestUI("comp_bar")
	bar:find("fill").w = math.floor(BEST_COMP_BAR_W * comp.average)
	-- below 10% one decimal (floored: a beginning shows as 0.7%, not 0%)
	local shown = comp.percent .. "%"
	if not comp.complete and comp.average > 0 and comp.average < 0.1 then
		shown = string.format("%.1f%%", math.floor(comp.average * 1000) / 10)
	end
	bar:find("text").hardtext = shown
end

-- binds the icon of the detail window to the Bestiary slot of the companion (a best_icon in the list that holds it)
local function bestSetIcon(slot)
	if slot == bestIconSlot then return end
	local holder = detUI("icon_holder")
	if holder == nil then return end
	bestIconSlot = slot
	holder:clear()
	local g = createGroupInstance("best_icon", DET_CONTENT .. ":icon_holder", { id = "i", s = tostring(slot) })
	if g ~= nil then holder:addChild(g) end
end


-- the icons of the damage types (keys of getCreatureInfo) and of the resists
local BEST_TYPE_ICONS = {
	piercing = "ico_piercing.png", slashing = "ico_slashing.png", blunt = "ico_blunt.png", rot = "ico_rot.png",
	acid = "ico_acid.png", cold = "ico_cold.png", fire = "ico_fire.png", poison = "ico_poison.png",
	electricity = "ico_electric.png", shock = "ico_shockwave.png",
	fear = "ico_fear.png", sleep = "ico_mezz.png", stun = "ico_stunn.png", root = "ico_root.png", blind = "ico_blind.png",
	snare = "ico_speed.png", slow = "ico_slow.png",
}

-- the icon, label and value of a cell of the best_stat template
local function bestSetStat(cell, label, value, dim, icon)
	if cell == nil then return end
	local ic = cell:find("icon")
	ic.texture = icon or "blank.tga"
	ic.active = icon ~= nil
	cell:find("label").hardtext = label
	local v = cell:find("value")
	v.hardtext = value
	if dim then v.color = "120 120 120 255" else v.color = "255 255 255 255" end
end

-- the detail window from its ticket (nil: closes it, the companion is gone)
local function bestRefreshDetail(all)
	local ui = getUI(DET_ROOT)
	if ui == nil or not ui.active or bestDetail == nil then return end
	local t = nil
	for _, e in ipairs(all) do
		if e.slot == bestDetail.slot and e.beastSheet == bestDetail.beastSheet then t = e end
	end
	if t == nil then
		ui.active = false
		return
	end
	bestSetIcon(t.slot)

	detUI("hdr:name").hardtext = t.name
	local line = t.speciesName
	if t.habitat ~= "" then line = line .. " \194\183 " .. bestHabitatName(t.habitat) end
	detUI("hdr:species").hardtext = line
	if t.tamedDate > 0 then
		detUI("sec_roles:tamed").hardtext = findReplaceAll(i18n.get("uihelpCompanionTamed"), "%date", t.tamedDateText)
	else
		detUI("sec_roles:tamed").hardtext = ""
	end

	-- the section titles (uppercase in the texts)
	detUI("sec_roles:title").hardtext = i18n.get("uiBestiarySecRoles")
	detUI("sec_combat:title").hardtext = i18n.get("uiBestiarySecCombat")
	detUI("sec_resist:title").hardtext = i18n.get("uiResistances")

	-- the roles
	-- a predator: its kills in the place of the third role
	local kills = detUI("sec_roles:kills")
	if kills ~= nil then
		kills.active = bestIsPredator(t)
		if kills.active then
			local n = "..."
			if t.infoKnown then n = tostring(math.floor(t.kills or 0)) end
			bestSetStat(kills, i18n.get("uiBestiaryKills"), n, false, "ico_tame_killing_blow.png")
		end
	end
	for k = 1, 3 do
		bestRoleBar(detUI("sec_roles:b" .. (k - 1)), t, k, true, BEST_DETAIL_BAR_W)
		-- the tooltip of the bar: the experience towards the next level, or that the highest level is reached
		local tip = detUI("sec_roles:t" .. (k - 1))
		if tip ~= nil then
			tip.active = bestRoleName(t, k) ~= nil and t.infoKnown
			if t.maxLevel > 0 and t.levels[k] >= t.maxLevel then
				tip.tooltip = i18n.get("uiBestiaryXpMax")
			else
				tip.tooltip = bestFormat("uiBestiaryXpTip", t.xp[k], t.xpNext[k])
			end
		end
	end

	-- the combat values of the creature
	local info = bestCreatureInfo(t.beastSheet)
	local sec = detUI("sec_combat")
	sec:find("dmg_label").hardtext = i18n.get("uiBestiaryDamage")
	local damage = "-"
	if info and #info.damageTypes > 0 then damage = table.concat(info.damageTypes, ", ") end
	sec:find("dmg_value").hardtext = damage
	-- the icons of the damage types (found by the name of the protection of the same type), right to left before the text
	local icons = {}
	if info then
		for _, name in ipairs(info.damageTypes) do
			for _, p in ipairs(info.protections) do
				if p.name == name and BEST_TYPE_ICONS[p.key] ~= nil then table.insert(icons, BEST_TYPE_ICONS[p.key]) end
			end
		end
	end
	for k = 0, 2 do
		local d = sec:find("d" .. k)
		local tex = icons[#icons - k]
		d.active = tex ~= nil
		if tex ~= nil then d.texture = tex end
	end
	for i = 1, 10 do
		local p = info and info.protections[i] or nil
		if p ~= nil and math.floor(p.factor + 0.5) > 0 then
			bestSetStat(sec:find("p" .. (i - 1)), p.name, math.floor(p.factor + 0.5) .. "%", false, BEST_TYPE_ICONS[p.key])
		elseif p ~= nil then
			bestSetStat(sec:find("p" .. (i - 1)), p.name, "-", true, BEST_TYPE_ICONS[p.key])
		end
	end
	local res = detUI("sec_resist")
	for i = 1, 13 do
		local r = info and info.resists[i] or nil
		if r ~= nil and r.immune then
			bestSetStat(res:find("r" .. (i - 1)), r.name, i18n.get("uiBestiaryImmune"), false, BEST_TYPE_ICONS[r.key])
		elseif r ~= nil then
			bestSetStat(res:find("r" .. (i - 1)), r.name, tostring(math.floor(r.value)), false, BEST_TYPE_ICONS[r.key])
		end
	end
end

-- (re)draw the list from the companions held, and the detail window
-- the line under the tabs (x 16 .. 632 of the header) without the part under the selected tab: "sep" left of the tab, "sep_r"
-- right of it. Before the window is laid out the tabs have no width yet: the whole line then, and again at the next draw
local BEST_SEP_X0, BEST_SEP_X1 = 16, 632
local function bestPlaceTabLine()
	local header = getUI(BEST_ROOT .. ":header_opened")
	local tab = getUI(BEST_ROOT .. ":header_opened:tabs:tab" .. bestTab)
	if header == nil or tab == nil then return true end
	local left, right = header:find("sep"), header:find("sep_r")
	if left == nil or right == nil then return true end
	if tab.w_real <= 0 then
		left.w = BEST_SEP_X1 - BEST_SEP_X0
		right.w = 0
		return false
	end
	local x0 = math.max(BEST_SEP_X0, math.min(BEST_SEP_X1, tab.x_real - header.x_real))
	local x1 = math.max(x0, math.min(BEST_SEP_X1, tab.x_real + tab.w_real - header.x_real))
	left.w = x0 - BEST_SEP_X0
	left.active = left.w > 0
	right.x = x1
	right.w = BEST_SEP_X1 - x1
	right.active = right.w > 0
	return true
end

-- each frame until the tabs are laid out (the first opening): place the line under them
function game:bestiaryListOnDraw()
	local ui = getUI(BEST_ROOT)
	if bestPlaceTabLine() and ui ~= nil then setOnDraw(ui, "") end
end

function game:bestiaryRefresh()
	local all = bestSortedTickets()

	local tabs = getUI(BEST_ROOT .. ":header_opened:tabs")
	if tabs ~= nil and tabs.selection ~= bestTab then
		bestSetting = true
		tabs.selection = bestTab
		bestSetting = false
	end
	local listUI = getUI(BEST_ROOT)
	if listUI ~= nil and listUI.active and not bestPlaceTabLine() then setOnDraw(listUI, "game:bestiaryListOnDraw()") end

	-- the tickets of the tab
	local habitat = BEST_TAB_HABITATS[bestTab + 1]
	local tickets, sig = {}, { tostring(bestTab) }
	for _, t in ipairs(all) do
		if habitat == "" or t.habitat == habitat then
			table.insert(tickets, t)
			table.insert(sig, bestTicketSignature(t))
		end
	end
	local signature = table.concat(sig, ";")

	local ui = getUI(BEST_ROOT)
	if ui ~= nil and ui.active then
		bestRefreshCompletion(bestCompletion(all, habitat), #tickets)
		local none = bestUI("none")
		none.active = #tickets == 0
		if #all == 0 then
			-- nothing stored at all, whatever the tab: how to store a ticket
			none.hardtext = i18n.get("uiBestiaryDropHint")
		else
			none.hardtext = bestFormat("uiBestiaryEmptyHabitat", bestHabitatName(habitat))
		end
		if signature ~= bestSignature then
			bestSignature = signature
			bestBuildRows(tickets)
		end
	end
	bestRefreshDetail(all)
end

-- a tab was clicked (or selected by the script): each tab passes its index from its onclick_l
function game:bestiaryTabChanged(index)
	if bestSetting then return end
	if index == nil or index == bestTab then return end
	bestTab = index
	game:bestiaryRefresh()
end

-- opens the list window
function game:bestiaryOpen()
	local ui = getUI(BEST_ROOT)
	if ui == nil then return end
	bestSignature = nil
	ui.active = true
	setTopWindow(ui)
	game:bestiaryRefresh()
end

-- the camera and the position of the creature of the detail window, so that it is centered and fills the view whatever its size.
-- The box of the creature is the one of its shape, not turned (rot z of the view, in degrees): the width seen is its x and y
-- extents turned by that angle, the height its z extent; the camera looks along y, and the view is wider than high, so the
-- distance is the one at which the larger of the width and the height (with the aspect of the view) fits.
local function bestiaryFit()
	local beast = detUI("scene:beast")
	local cam = detUI("scene:cam")
	if beast == nil or cam == nil then return end
	if beast.bsize <= 0 then return end
	bestFitVersion = beast.bver
	local a = math.rad(beast.rotz)
	local c, s = math.cos(a), math.sin(a)
	local halfW = math.abs(c) * beast.bhx + math.abs(s) * beast.bhy
	local size = math.max(2 * halfW, 2 * beast.bhz * BEST_ASPECT)
	local d = math.max(1.5, math.min(300, size * BEST_FIT_MARGIN / BEST_FOV_FACTOR))
	cam.posy = -d
	-- the center of the bounding box (turned as the creature is) goes on the point the camera looks at
	beast.posx = -(beast.bcx * c - beast.bcy * s)
	beast.posy = -(beast.bcx * s + beast.bcy * c)
	beast.posz = BEST_TARGET_Z - beast.bcz
end

-- opens the detail window on the card i of the list shown
function game:bestiaryOpenDetail(i)
	local t = bestShown[tonumber(i)]
	local ui = getUI(DET_ROOT)
	if t == nil or ui == nil then return end
	bestDetail = { slot = t.slot, beastSheet = t.beastSheet }
	local beast = detUI("scene:beast")
	if beast == nil then return end
	beast.sheet = t.beastSheet
	local shown = beast.bsize > 0
	detUI("scene").active = shown
	-- the landscape of its region behind it (none for a creature of no known region)
	local bg = detUI("sbg")
	if bg ~= nil then
		bg.active = shown and BEST_BACKDROPS[t.habitat] ~= nil
		if bg.active then bg.texture = BEST_BACKDROPS[t.habitat] end
	end
	local none = detUI("none")
	none.active = not shown
	none.hardtext = i18n.get("uiBestiaryNoView")
	if shown then bestiaryFit() end
	-- the creature measures itself again once drawn: refit then
	setOnDraw(ui, "game:bestiaryDetailOnDraw()")
	-- first opening: beside the list (right of it, else left of it, else over it), top edges aligned
	if not ui.active then
		local list = getUI(BEST_ROOT)
		local screen = getUI("ui:interface")
		if list ~= nil and screen ~= nil then
			local gap = 8
			if list.x + list.w + gap + ui.w <= screen.w then
				ui.x = list.x + list.w + gap
				ui.y = list.y
			elseif list.x - gap - ui.w >= 0 then
				ui.x = list.x - gap - ui.w
				ui.y = list.y
			end
		end
	end
	ui.active = true
	setTopWindow(ui)
	bestIconSlot = -1
	game:bestiaryRefresh()
end

-- each frame while the detail window is open: refit when the creature has a new measure
function game:bestiaryDetailOnDraw()
	local beast = detUI("scene:beast")
	if beast ~= nil and beast.bver ~= bestFitVersion then bestiaryFit() end
end
