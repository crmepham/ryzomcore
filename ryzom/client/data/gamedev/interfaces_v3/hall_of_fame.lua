-- Classic+ Hall of Fame window (hall_of_fame.xml). Five tabs:
--  0, 1: the records of the skills (a skill of a character reaching 100, 150, 200 or 250): the first to reach and the fastest to reach.
--     The server sends the list the window asked for (HALL_OF_FAME:LIST). getHallOfFame() returns the last list as
--     { level, kind, skill, race, cult, rows = { {rank,name,race,raceName,cult,cultName,skill,skillName,date,dateText,played}, ... },
--     skills = { {id,name}, ... } } (skills: the ones that have a record). sendHallOfFameRequest(skill, race, cult, level, kind) asks
--     for another one: skill name ("" any), race (0 any, 1 Fyros .. 4 Zorai), cult (0 any, 1 Kami, 2 Karavan, 3 Neutral), level, kind
--     (0 the first to reach, 1 the fastest).
--  2: the achievement points (HALL_OF_FAME:POINTS_LIST): the ranking, or the first / fastest to reach 500, 1000, 2000, 3000 points.
--     getHallOfFamePoints() = { kind, level, race, cult, ownRank, ownPoints, rows = { {rank,name,race,raceName,cult,cultName,points,date,dateText,played}, ... } };
--     sendHallOfFamePointsRequest(race, cult, kind (0 ranking, 1 first, 2 fastest), level).
--  3: the totals of the month (HALL_OF_FAME:MONTHLY_LIST): levels gained, achievement points, missions, Kami, Karavan and all fame gained (value in raw fame, 6000 per point), and the champions of the last month that ended.
--     getHallOfFameMonthly() = { list, race, cult, month, monthName, ownRank, ownValue, championMonth, championMonthName,
--     rows = { {rank,name,race,raceName,cult,cultName,value}, ... }, champions = { the same } }; sendHallOfFameMonthlyRequest(race, cult, list).
--  4: the faction spires (HALL_OF_FAME:SPIRE_LIST): the top contributors (real batches handed in, all time or this month), the faction points
--     ever earned, and the history of the spires. Filters: the side (the cult drop-down: any, Kami, Karavan) and the spire (not for the points).
--     getHallOfFameSpires() = { list (0 batches all time, 1 batches this month, 2 faction points, 3 history), side, spire (0 any, else the index from 1),
--     month, monthName, ownRank, ownValue, rows = { {rank,name,race,raceName,cult,cultName,value}, ... },
--     events = { {spire,spireName,what (1 online, 2 owner changed, 3 takeover started, 4 takeover stopped),side,date,dateText}, ... },
--     spires = { {index,name,open}, ... } (the table of spires; open: its phase has come, true when the client does not know) };
--     sendHallOfFameSpiresRequest(side, spire, list).
-- C++ calls game:hofRefresh() when a list arrives while the window is open.

local HOF_ROOT = "ui:interface:hall_of_fame"
local HOF_CONTENT = HOF_ROOT .. ":content"
local HOF_LEVELS = { 100, 150, 200, 250 }
local HOF_POINT_LEVELS = { 500, 1000, 2000, 3000 }
local HOF_MONTH_LISTS = { "uiHofListProgress", "uiHofListAchPoints", "uiHofListMissions", "uiHofListFameKami", "uiHofListFameKaravan", "uiHofListFameAll" }
local HOF_POINT_LISTS = { "uiHofListRanking", "uiHofTabFirst", "uiHofTabFastest" }
local HOF_TAB_SKILLS_LAST = 1   -- tabs 0 and 1 are the skill lists
local HOF_TAB_POINTS = 2
local HOF_TAB_MONTHLY = 3
local HOF_TAB_SPIRES = 4
local HOF_SPIRE_LISTS = { "uiHofSpireListAll", "uiHofSpireListMonth", "uiHofSpireListPoints", "uiHofSpireListHistory" }
local HOF_SPIRE_POINTS = 3    -- index in HOF_SPIRE_LISTS of the faction points (no spire filter)
local HOF_SPIRE_HISTORY = 4   -- the history
local HOF_CULT_X = 460        -- the cult drop-down and its title; on the Spires tab they are further right to make room for the spire
local HOF_CULT_X_SPIRES = 540

-- what the window shows, remembered while the client runs
local hof = {
	tab = 0,              -- 0 the first to reach, 1 the fastest, 2 points, 3 monthly, 4 spires
	level = 4,            -- index in HOF_LEVELS (250)
	skill = "",           -- skill name, "" for any
	race = 0,
	cult = 0,
	skillIds = { "" },    -- the skill of each text of the skill drop-down ("" for the first: any)
	skillsKey = "",       -- the skills the drop-down was built from
	pointsList = 1,       -- index in HOF_POINT_LISTS
	pointsLevel = 1,      -- index in HOF_POINT_LEVELS
	monthList = 1,        -- index in HOF_MONTH_LISTS
	spiresList = 1,       -- index in HOF_SPIRE_LISTS
	spire = 0,            -- the spire of the Spires tab: 0 any, else its index in the table of spires (from 1); the side is cult (0 any, 1, 2)
	spireIds = { 0 },     -- the spire of each text of the spire drop-down
	spiresKey = "",       -- what the drop-down was built from
	modes = {},           -- what each drop-down holds now (c_level, c_skill)
	waiting = false,      -- a list was asked for and has not come yet
}
local hofSetting = false  -- a drop-down or the tab is being set by the script, not by the player

local function hofUI(path)
	return getUI(HOF_CONTENT .. ":" .. path)
end

local function hofFormat(key, a, b)
	local s = i18n.get(key)
	s = findReplaceAll(s, "%1", tostring(a))
	if b ~= nil then s = findReplaceAll(s, "%2", tostring(b)) end
	return s
end

-- a whole number with thousands separators: 17960093 -> "17,960,093"
local function hofNum(n)
	local s = tostring(math.floor(n or 0))
	local out = s:reverse():gsub("(%d%d%d)", "%1,"):reverse()
	return (out:gsub("^,", ""))
end

-- "52 h 10 min", "7 min"
local function hofPlayed(seconds)
	local h = math.floor((seconds or 0) / 3600)
	local m = math.floor(((seconds or 0) % 3600) / 60)
	if h > 0 then return hofFormat("uiHofPlayedHM", h, m) end
	return hofFormat("uiHofPlayedM", m)
end

-- a drop-down filled with its texts when what it holds changes (mode is a name for the texts)
local function hofFillMode(path, mode, texts, selection)
	local c = hofUI(path)
	if c == nil then return end
	if hof.modes[path] == mode and c:getNumTexts() > 0 then return end
	hof.modes[path] = mode
	hofSetting = true
	c:resetTexts()
	for i = 1, #texts do c:addText(texts[i]) end
	c.selection = selection
	hofSetting = false
end

local function hofSetActive(path, active)
	local g = hofUI(path)
	if g ~= nil then g.active = active end
end

-- the drop-downs that do not change: race and cult
local function hofFillStatic()
	hofFillMode("c_race", "race", { i18n.get("uiHofAny"), i18n.get("ioFyros"), i18n.get("ioMatis"), i18n.get("ioTryker"), i18n.get("ioZorai") }, hof.race)
	if hof.tab == HOF_TAB_SPIRES then
		-- no neutral side here: a spire has two
		hofFillMode("c_cult", "cultSpires", { i18n.get("uiHofAny"), i18n.get("ioKami"), i18n.get("ioKaravan") }, hof.cult)
	else
		hofFillMode("c_cult", "cult", { i18n.get("uiHofAny"), i18n.get("ioKami"), i18n.get("ioKaravan"), i18n.get("uiPvpClanNeutral") }, hof.cult)
	end
end

-- the spire drop-down: any, then the spires by name (only the ones whose phase has come, and the one selected)
local function hofFillSpires(spires)
	local list = {}
	for _, sp in ipairs(spires) do
		if sp.open or sp.index == hof.spire then table.insert(list, sp) end
	end
	table.sort(list, function(a, b) return a.name < b.name end)
	local key = ""
	for _, sp in ipairs(list) do key = key .. sp.index .. "," end
	local c = hofUI("c_spire")
	if c == nil then return end
	if key == hof.spiresKey and c:getNumTexts() > 0 then return end
	hof.spiresKey = key
	hofSetting = true
	c:resetTexts()
	hof.spireIds = { 0 }
	c:addText(i18n.get("uiHofAny"))
	local selection = 0
	for _, sp in ipairs(list) do
		c:addText(sp.name)
		table.insert(hof.spireIds, sp.index)
		if sp.index == hof.spire then selection = #hof.spireIds - 1 end
	end
	c.selection = selection
	hofSetting = false
end

-- the skill drop-down: any, then the skills that have a record, in the order of the skill tree
local function hofFillSkills(skills)
	local key = ""
	for _, s in ipairs(skills) do key = key .. s.id .. "," end
	local c = hofUI("c_skill")
	if c == nil then return end
	if key == hof.skillsKey and hof.modes.c_skill == "skills" and c:getNumTexts() > 0 then return end
	hof.skillsKey = key
	hof.modes.c_skill = "skills"
	hofSetting = true
	c:resetTexts()
	hof.skillIds = { "" }
	c:addText(i18n.get("uiHofAny"))
	local selection = 0
	for _, s in ipairs(skills) do
		c:addText(s.name)
		table.insert(hof.skillIds, s.id)
		if s.id == hof.skill then selection = #hof.skillIds - 1 end
	end
	if selection == 0 then hof.skill = "" end
	c.selection = selection
	hofSetting = false
end

local function hofText(path, text)
	local t = hofUI(path)
	if t ~= nil then t.hardtext = text or "" end
end

-- the drop-downs and the column titles of the selected tab
local function hofSetupTab()
	local tab = hof.tab
	local skills = tab <= HOF_TAB_SKILLS_LAST
	local heads = hofUI("heads")
	local history = tab == HOF_TAB_SPIRES and hof.spiresList == HOF_SPIRE_HISTORY
	-- the spire drop-down takes the place of the race on the Spires tab (not for the points), the cult moves to make room
	hofSetActive("c_race", tab ~= HOF_TAB_SPIRES)
	hofSetActive("l_race", tab ~= HOF_TAB_SPIRES)
	hofSetActive("c_spire", tab == HOF_TAB_SPIRES and hof.spiresList ~= HOF_SPIRE_POINTS)
	hofSetActive("l_spire", tab == HOF_TAB_SPIRES and hof.spiresList ~= HOF_SPIRE_POINTS)
	hofSetActive("heads", not history)
	hofSetActive("heads_event", history)
	for _, id in ipairs({ "c_cult", "l_cult" }) do
		local g = hofUI(id)
		local x = tab == HOF_TAB_SPIRES and HOF_CULT_X_SPIRES or HOF_CULT_X
		if g ~= nil and g.x ~= x then g.x = x end
	end
	if skills then
		hofFillMode("c_level", "levels", (function() local l = {} for i = 1, #HOF_LEVELS do l[i] = tostring(HOF_LEVELS[i]) end return l end)(), hof.level - 1)
		hofSetActive("c_level", true)
		hofSetActive("l_level", true)
		hofText("l_skill", i18n.get("uiHofSkill"))
		if heads ~= nil then
			heads.skill.hardtext = i18n.get("uiHofSkill")
			heads.date.active = true
			heads.played.active = tab == 1
		end
	elseif tab == HOF_TAB_POINTS then
		local texts = {}
		for i = 1, #HOF_POINT_LISTS do texts[i] = i18n.get(HOF_POINT_LISTS[i]) end
		hofFillMode("c_skill", "pointsList", texts, hof.pointsList - 1)
		local levels = {}
		for i = 1, #HOF_POINT_LEVELS do levels[i] = hofNum(HOF_POINT_LEVELS[i]) end
		hofFillMode("c_level", "pointLevels", levels, hof.pointsLevel - 1)
		-- the points to reach only for the first and the fastest
		hofSetActive("c_level", hof.pointsList > 1)
		hofSetActive("l_level", hof.pointsList > 1)
		hofText("l_level", i18n.get("uiHofTarget"))
		hofText("l_skill", i18n.get("uiHofList"))
		if heads ~= nil then
			heads.skill.hardtext = i18n.get("uiHofColPoints")
			heads.date.active = hof.pointsList > 1
			heads.played.active = hof.pointsList == 3
		end
	elseif tab == HOF_TAB_SPIRES then
		local texts = {}
		for i = 1, #HOF_SPIRE_LISTS do texts[i] = i18n.get(HOF_SPIRE_LISTS[i]) end
		hofFillMode("c_skill", "spireList", texts, hof.spiresList - 1)
		hofSetActive("c_level", false)
		hofSetActive("l_level", false)
		hofText("l_skill", i18n.get("uiHofList"))
		if heads ~= nil then
			heads.skill.hardtext = i18n.get(hof.spiresList == HOF_SPIRE_POINTS and "uiHofColFactionPoints" or "uiSpiresColBatches")
			heads.date.active = false
			heads.played.active = false
		end
	else
		local texts = {}
		for i = 1, #HOF_MONTH_LISTS do texts[i] = i18n.get(HOF_MONTH_LISTS[i]) end
		hofFillMode("c_skill", "monthList", texts, hof.monthList - 1)
		hofSetActive("c_level", false)
		hofSetActive("l_level", false)
		hofText("l_skill", i18n.get("uiHofList"))
		if heads ~= nil then
			heads.skill.hardtext = i18n.get(HOF_MONTH_LISTS[hof.monthList])
			heads.date.active = false
			heads.played.active = false
		end
	end
	if skills then hofText("l_level", i18n.get("uiHofLevel")) end
end

-- the rows to draw for the selected tab, the line under the list and the champions line; mine: the answer is the one that was asked for
-- (rows: { rank, name, raceName, cultName, col, date, played })
local function hofCollect()
	local tab = hof.tab
	local rows, own, champs = {}, "", ""
	local mine = false
	if tab <= HOF_TAB_SKILLS_LAST then
		local data = getHallOfFame()
		mine = data.level == HOF_LEVELS[hof.level] and data.kind == hof.tab and data.skill == hof.skill
			and data.race == hof.race and data.cult == hof.cult
		if mine then hof.waiting = false end
		hofFillSkills(data.skills)
		if mine then
			for _, r in ipairs(data.rows) do
				table.insert(rows, { rank = r.rank, name = r.name, raceName = r.raceName, cultName = r.cultName, col = r.skillName,
					date = r.dateText, played = tab == 1 and hofPlayed(r.played) or "" })
			end
		end
	elseif tab == HOF_TAB_POINTS then
		local data = getHallOfFamePoints()
		local kind = hof.pointsList - 1
		mine = data.kind == kind and data.level == (kind == 0 and 0 or HOF_POINT_LEVELS[hof.pointsLevel])
			and data.race == hof.race and data.cult == hof.cult
		if mine then
			hof.waiting = false
			for _, r in ipairs(data.rows) do
				if kind == 0 then
					table.insert(rows, { rank = r.rank, name = r.name, raceName = r.raceName, cultName = r.cultName, col = hofNum(r.points), date = "", played = "" })
				else
					table.insert(rows, { rank = r.rank, name = r.name, raceName = r.raceName, cultName = r.cultName, col = hofNum(data.level),
						date = r.dateText, played = kind == 2 and hofPlayed(r.played) or "" })
				end
			end
			if kind == 0 then
				if data.ownRank > 0 then
					own = hofFormat("uiHofYourRank", hofNum(data.ownRank), hofFormat("uiHofPointsCount", hofNum(data.ownPoints)))
				else
					own = i18n.get("uiHofYourRankNone")
				end
			end
		end
	elseif tab == HOF_TAB_SPIRES then
		local data = getHallOfFameSpires()
		hofFillSpires(data.spires)
		local list = hof.spiresList - 1
		mine = data.month ~= 0 and data.list == list and data.side == hof.cult and data.spire == (hof.spiresList == HOF_SPIRE_POINTS and 0 or hof.spire)
		if mine then
			hof.waiting = false
			if hof.spiresList == HOF_SPIRE_HISTORY then
				for _, e in ipairs(data.events) do
					local side = e.side == 1 and "Kami" or "Karavan"
					local what = ({ "Online", "Owner", "Started", "Stopped" })[e.what]
					table.insert(rows, { event = true, date = e.dateText, spire = e.spireName, what = what and i18n.get("uiHofEvent" .. what .. side) or "" })
				end
			else
				for _, r in ipairs(data.rows) do
					table.insert(rows, { rank = r.rank, name = r.name, raceName = r.raceName, cultName = r.cultName, col = hofNum(r.value), date = "", played = "" })
				end
				local count = hofFormat(hof.spiresList == HOF_SPIRE_POINTS and "uiHofFactionPointsCount" or "uiHofBatchesCount", hofNum(data.ownValue))
				if data.ownRank > 0 then
					own = hofFormat("uiHofYourRank", hofNum(data.ownRank), count)
				else
					own = i18n.get("uiHofYourRankNone")
				end
			end
		end
	else
		local data = getHallOfFameMonthly()
		mine = data.list == hof.monthList - 1 and data.race == hof.race and data.cult == hof.cult
		if mine then
			hof.waiting = false
			-- the fame lists (4 to 6) hold raw fame, 6000 to the point: shown in points with one decimal
			local fame = hof.monthList >= 4
			local function value(v) if fame then return string.format("%.1f", math.floor(v / 600) / 10) end return hofNum(v) end
			for _, r in ipairs(data.rows) do
				table.insert(rows, { rank = r.rank, name = r.name, raceName = r.raceName, cultName = r.cultName, col = value(r.value), date = "", played = "" })
			end
			if data.ownRank > 0 then
				own = hofFormat("uiHofYourRank", hofNum(data.ownRank), value(data.ownValue))
			else
				own = i18n.get("uiHofYourRankNone")
			end
			-- the top 3 of the last month that ended
			if #data.champions > 0 and data.championMonthName ~= "" then
				champs = hofFormat("uiHofChampions", data.championMonthName)
				for _, r in ipairs(data.champions) do
					champs = champs .. "   " .. hofNum(r.rank) .. " " .. r.name .. " (" .. value(r.value) .. ")"
				end
			end
		end
	end
	return mine, rows, own, champs
end

-- (re)draw everything from the stored list
function game:hofRefresh()
	hofFillStatic()
	hofSetupTab()
	local mine, rows, own, champs = hofCollect()

	local tabs = getUI(HOF_ROOT .. ":header_opened:tabs")
	if tabs ~= nil and tabs.selection ~= hof.tab then
		hofSetting = true
		tabs.selection = hof.tab
		hofSetting = false
	end

	local list = hofUI("entries")
	if list == nil then return end
	list:clear()

	hofText("own", own)
	hofText("champs", champs)

	local empty = hofUI("empty")
	if empty ~= nil then
		if #rows > 0 then
			empty.hardtext = ""
		elseif hof.waiting or not mine then
			empty.hardtext = i18n.get("uiHofLoading")
		elseif hof.tab == HOF_TAB_SPIRES and hof.spiresList == HOF_SPIRE_HISTORY then
			empty.hardtext = i18n.get("uiHofEmptyHistory")
		elseif hof.tab == HOF_TAB_POINTS and hof.pointsList == 1 or hof.tab == HOF_TAB_MONTHLY or hof.tab == HOF_TAB_SPIRES then
			empty.hardtext = i18n.get("uiHofEmptyData")
		else
			empty.hardtext = i18n.get("uiHofEmpty")
		end
	end

	-- 15 rows fit: with no more there is no scroll bar, and the rows take its place too
	local w = 632
	if #rows <= 15 then w = 650 end
	list.w = w
	list.max_w = w
	for i, r in ipairs(rows) do
		local bg = "0 0 0 70"
		if i % 2 == 0 then bg = "255 255 255 14" end
		local g
		if r.event then
			g = createGroupInstance("hof_event", HOF_CONTENT .. ":entries", { id = "r" .. i, w = tostring(w), bg = bg })
			if g ~= nil then
				g.date.hardtext = r.date
				g.spire.hardtext = r.spire
				g.what.hardtext = r.what
				list:addChild(g)
			end
		else
			g = createGroupInstance("hof_row", HOF_CONTENT .. ":entries", { id = "r" .. i, w = tostring(w), bg = bg })
		end
		if g ~= nil and not r.event then
			g.rank.hardtext = hofNum(r.rank)
			g.name.hardtext = r.name
			g.race.hardtext = r.raceName
			g.cult.hardtext = r.cultName
			g.skill.hardtext = r.col
			g.date.hardtext = r.date
			g.played.hardtext = r.played
			list:addChild(g)
		end
	end
end

-- ask the server for the list of the filters
local function hofRequest()
	hof.waiting = true
	if hof.tab <= HOF_TAB_SKILLS_LAST then
		sendHallOfFameRequest(hof.skill, hof.race, hof.cult, HOF_LEVELS[hof.level], hof.tab)
	elseif hof.tab == HOF_TAB_POINTS then
		local kind = hof.pointsList - 1
		sendHallOfFamePointsRequest(hof.race, hof.cult, kind, kind == 0 and 0 or HOF_POINT_LEVELS[hof.pointsLevel])
	elseif hof.tab == HOF_TAB_SPIRES then
		sendHallOfFameSpiresRequest(hof.cult, hof.spiresList == HOF_SPIRE_POINTS and 0 or hof.spire, hof.spiresList - 1)
	else
		sendHallOfFameMonthlyRequest(hof.race, hof.cult, hof.monthList - 1)
	end
	game:hofRefresh()
end

-- a drop-down changed
function game:hofChanged()
	if hofSetting then return end
	local level = hofUI("c_level")
	local skill = hofUI("c_skill")
	local race = hofUI("c_race")
	local cult = hofUI("c_cult")
	local spire = hofUI("c_spire")
	if level == nil or skill == nil or race == nil or cult == nil or spire == nil then return end
	if hof.tab <= HOF_TAB_SKILLS_LAST then
		local l = level.selection + 1
		if HOF_LEVELS[l] == nil then l = #HOF_LEVELS end
		local s = hof.skillIds[skill.selection + 1] or ""
		if l == hof.level and s == hof.skill and race.selection == hof.race and cult.selection == hof.cult then return end
		hof.level = l
		hof.skill = s
	elseif hof.tab == HOF_TAB_POINTS then
		local l = level.selection + 1
		if HOF_POINT_LEVELS[l] == nil then l = 1 end
		local p = skill.selection + 1
		if HOF_POINT_LISTS[p] == nil then p = 1 end
		if p == hof.pointsList and l == hof.pointsLevel and race.selection == hof.race and cult.selection == hof.cult then return end
		hof.pointsList = p
		hof.pointsLevel = l
	elseif hof.tab == HOF_TAB_SPIRES then
		local p = skill.selection + 1
		if HOF_SPIRE_LISTS[p] == nil then p = 1 end
		local sp = hof.spireIds[spire.selection + 1] or 0
		if cult.selection > 2 then return end
		if p == hof.spiresList and sp == hof.spire and cult.selection == hof.cult then return end
		hof.spiresList = p
		hof.spire = sp
	else
		local m = skill.selection + 1
		if HOF_MONTH_LISTS[m] == nil then m = 1 end
		if m == hof.monthList and race.selection == hof.race and cult.selection == hof.cult then return end
		hof.monthList = m
	end
	hof.race = race.selection
	hof.cult = cult.selection
	hofRequest()
end

-- a tab was clicked (each tab passes its index from its onclick_l)
function game:hofTabChanged(index)
	if hofSetting then return end
	if index == nil or index == hof.tab then return end
	hof.tab = index
	-- a spire has two sides: the neutral cult of the other tabs becomes any
	if index == HOF_TAB_SPIRES and hof.cult > 2 then hof.cult = 0 end
	hofRequest()
end

-- the window was opened: show what we have, ask the server for fresh data
function game:hofOpen()
	-- the saved window keeps its position only: a size saved by an older layout would cut it off
	local win = getUI("ui:interface:hall_of_fame")
	if win ~= nil then win.w = 680; win.h = 438 end -- the title bar (24) + header (48) + content (366)
	hofFillStatic()
	hofRequest()
end
