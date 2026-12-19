-- Classic+ Hall of Fame window (hall_of_fame.xml). The server keeps the records (a skill of a character reaching 100, 150, 200
-- or 250) and sends the list the window asked for (HALL_OF_FAME:LIST). getHallOfFame() returns the last list as
-- { level, kind, skill, race, cult, rows = { {rank,name,race,raceName,cult,cultName,skill,skillName,date,dateText,played}, ... },
-- skills = { {id,name}, ... } } (skills: the ones that have a record). sendHallOfFameRequest(skill, race, cult, level, kind) asks
-- for another one: skill name ("" any), race (0 any, 1 Fyros .. 4 Zorai), cult (0 any, 1 Kami, 2 Karavan, 3 Neutral), level, kind
-- (0 the first to reach, 1 the fastest). C++ calls game:hofRefresh() when a list arrives while the window is open.

local HOF_ROOT = "ui:interface:hall_of_fame"
local HOF_CONTENT = HOF_ROOT .. ":content"
local HOF_LEVELS = { 100, 150, 200, 250 }

-- what the window shows, remembered while the client runs
local hof = {
	tab = 0,              -- 0 the first to reach, 1 the fastest
	level = 4,            -- index in HOF_LEVELS (250)
	skill = "",           -- skill name, "" for any
	race = 0,
	cult = 0,
	skillIds = { "" },    -- the skill of each text of the skill drop-down ("" for the first: any)
	skillsKey = "",       -- the skills the drop-down was built from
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

-- "52 h 10 min", "7 min"
local function hofPlayed(seconds)
	local h = math.floor((seconds or 0) / 3600)
	local m = math.floor(((seconds or 0) % 3600) / 60)
	if h > 0 then return hofFormat("uiHofPlayedHM", h, m) end
	return hofFormat("uiHofPlayedM", m)
end

-- a drop-down filled once with its texts
local function hofFill(path, texts, selection)
	local c = hofUI(path)
	if c == nil then return end
	if c:getNumTexts() == 0 then
		for i = 1, #texts do c:addText(texts[i]) end
		c.selection = selection
	end
end

-- the drop-downs that do not change; the skill one follows the list of the skills that have a record
local function hofFillStatic()
	hofSetting = true
	local levels = {}
	for i = 1, #HOF_LEVELS do levels[i] = tostring(HOF_LEVELS[i]) end
	hofFill("c_level", levels, hof.level - 1)
	hofFill("c_race", { i18n.get("uiHofAny"), i18n.get("ioFyros"), i18n.get("ioMatis"), i18n.get("ioTryker"), i18n.get("ioZorai") }, hof.race)
	hofFill("c_cult", { i18n.get("uiHofAny"), i18n.get("ioKami"), i18n.get("ioKaravan"), i18n.get("uiPvpClanNeutral") }, hof.cult)
	hofSetting = false
end

-- the skill drop-down: any, then the skills that have a record, in the order of the skill tree
local function hofFillSkills(skills)
	local key = ""
	for _, s in ipairs(skills) do key = key .. s.id .. "," end
	local c = hofUI("c_skill")
	if c == nil then return end
	if key == hof.skillsKey and c:getNumTexts() > 0 then return end
	hof.skillsKey = key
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

-- (re)draw everything from the stored list
function game:hofRefresh()
	hofFillStatic()
	local data = getHallOfFame()

	-- the answer is the one that was asked for
	local mine = data.level == HOF_LEVELS[hof.level] and data.kind == hof.tab and data.skill == hof.skill
		and data.race == hof.race and data.cult == hof.cult
	if mine then hof.waiting = false end
	hofFillSkills(data.skills)

	local tabs = getUI(HOF_ROOT .. ":header_opened:tabs")
	if tabs ~= nil and tabs.selection ~= hof.tab then
		hofSetting = true
		tabs.selection = hof.tab
		hofSetting = false
	end

	-- the played time only for the fastest
	local heads = hofUI("heads")
	if heads ~= nil then heads.played.active = hof.tab == 1 end

	local list = hofUI("entries")
	if list == nil then return end
	list:clear()
	local rows = {}
	if mine then rows = data.rows end

	local empty = hofUI("empty")
	if empty ~= nil then
		if #rows > 0 then
			empty.hardtext = ""
		elseif hof.waiting or not mine then
			empty.hardtext = i18n.get("uiHofLoading")
		else
			empty.hardtext = i18n.get("uiHofEmpty")
		end
	end

	-- 17 rows fit: with no more there is no scroll bar, and the rows take its place too
	local w = 632
	if #rows <= 17 then w = 650 end
	list.w = w
	list.max_w = w
	for i, r in ipairs(rows) do
		local bg = "0 0 0 70"
		if i % 2 == 0 then bg = "255 255 255 14" end
		local g = createGroupInstance("hof_row", HOF_CONTENT .. ":entries", { id = "r" .. i, w = tostring(w), bg = bg })
		if g ~= nil then
			g.rank.hardtext = tostring(r.rank)
			g.name.hardtext = r.name
			g.race.hardtext = r.raceName
			g.cult.hardtext = r.cultName
			g.skill.hardtext = r.skillName
			g.date.hardtext = r.dateText
			if hof.tab == 1 then g.played.hardtext = hofPlayed(r.played) else g.played.hardtext = "" end
			list:addChild(g)
		end
	end
end

-- ask the server for the list of the filters
local function hofRequest()
	hof.waiting = true
	sendHallOfFameRequest(hof.skill, hof.race, hof.cult, HOF_LEVELS[hof.level], hof.tab)
	game:hofRefresh()
end

-- a drop-down changed
function game:hofChanged()
	if hofSetting then return end
	local level = hofUI("c_level")
	local skill = hofUI("c_skill")
	local race = hofUI("c_race")
	local cult = hofUI("c_cult")
	if level == nil or skill == nil or race == nil or cult == nil then return end
	local l = level.selection + 1
	if HOF_LEVELS[l] == nil then l = #HOF_LEVELS end
	local s = hof.skillIds[skill.selection + 1] or ""
	if l == hof.level and s == hof.skill and race.selection == hof.race and cult.selection == hof.cult then return end
	hof.level = l
	hof.skill = s
	hof.race = race.selection
	hof.cult = cult.selection
	hofRequest()
end

-- a tab was clicked (each tab passes its index from its onclick_l)
function game:hofTabChanged(index)
	if hofSetting then return end
	if index == nil or index == hof.tab then return end
	hof.tab = index
	hofRequest()
end

-- the window was opened: show what we have, ask the server for fresh data
function game:hofOpen()
	hofFillStatic()
	hofRequest()
end
