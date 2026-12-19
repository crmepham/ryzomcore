-- Classic+ achievements window (achievements.xml). The data comes from the server (ACHIEVEMENTS:LIST / UPDATE);
-- getAchievements() returns it as { categories = { {id,name,icon,done,total}, ... },
-- entries = { {id,name,description,category,icon,progress,target,done,doneDate,doneDateText,doneBy,title,titleName,share,points}, ... },
-- done, total }. share is in tenths of a percent (-1 if the server did not say). C++ calls game:achRefresh() when new data arrives while the window is open.
-- The tabs of the window are the categories, in the order the server sends them.

local ACH_ROOT = "ui:interface:achievements"
local ACH_CONTENT = ACH_ROOT .. ":content"
local ACH_WHITE = "255 255 255 255"
local ACH_DIM = "255 255 255 110"

local achTab = 0             -- selected tab (remembered while the client runs)
local achSetting = false     -- the tab is being set by the script, not clicked

local function achUI(path)
	return getUI(ACH_CONTENT .. ":" .. path)
end

-- a whole number with thousands separators: 17960093 -> "17,960,093"
local function achNum(n)
	local s = tostring(math.floor(n or 0))
	local out = s:reverse():gsub("(%d%d%d)", "%1,"):reverse()
	return (out:gsub("^,", ""))
end

local function achPercent(done, total)
	if total <= 0 then return 0 end
	return math.floor(done * 100 / total)
end

local function achFormat(key, a, b)
	local s = i18n.get(key)
	s = findReplaceAll(s, "%1", tostring(a))
	if b ~= nil then s = findReplaceAll(s, "%2", tostring(b)) end
	return s
end

-- the share of the players that unlocked it (permille from the server): "0.5%" below 10%, a whole number above
local function achShareText(permille)
	if permille == nil or permille < 0 then return "" end
	local text
	if permille < 100 then
		text = string.format("%.1f%%", permille / 10)
	else
		text = math.floor(permille / 10 + 0.5) .. "%"
	end
	return achFormat("uiAchPercentPlayers", text)
end

-- a bar of the ach_bar template (104 wide): the width of its gauge
local function achBar(bar, done, total, text)
	if bar == nil then return end
	local w = 0
	if total > 0 then w = math.floor(104 * math.min(done, total) / total) end
	bar.fill.w = w
	bar.text.hardtext = text or ""
end

local function achBuildEntries(data, cat)
	local list = achUI("entries")
	if list == nil then return end
	list:clear()
	if cat == nil then return end
	-- 6 entries fit (the list is 6 steps high): with no more there is no scroll bar, and they take its place too
	local count = 0
	for _, e in ipairs(data.entries) do
		if e.category == cat.id then count = count + 1 end
	end
	local w = 558
	if count <= 6 then w = 572 end
	-- the list clips its entries at max_w: it follows w
	list.w = w
	list.max_w = w
	local n = 0
	for _, e in ipairs(data.entries) do
		if e.category == cat.id then
			n = n + 1
			local g = createGroupInstance("ach_entry", ACH_CONTENT .. ":entries", { id = "e" .. n, w = tostring(w), maxw = tostring(w - 162) })
			if g ~= nil then
				g.icon.texture = e.icon
				if e.points ~= nil and e.points > 0 then
					g.points.hardtext = achFormat("uiAchRowPoints", achNum(e.points))
				else
					g.points.hardtext = ""
				end
				g.share.hardtext = achShareText(e.share)
				-- a completed one: its icon and description go grey, its title stays gold
				g.icon.color = e.done and ACH_DIM or ACH_WHITE
				g.desc.hardtext = e.description
				g.desc.color = e.done and "150 150 150 255" or ACH_WHITE
				if e.done then
					g.status.hardtext = i18n.get("uiAchUnlocked")
					g.status.color = "214 170 40 255"
					g.date.hardtext = e.doneDateText
					-- the character of the account that unlocked it
					if e.doneBy ~= nil and e.doneBy ~= "" then
						g.doneby.hardtext = achFormat("uiAchUnlockedBy", e.doneBy)
					else
						g.doneby.hardtext = ""
					end
					g.bar.active = false
					-- the title it gave, only once unlocked
					if e.titleName ~= nil and e.titleName ~= "" then
						g.title.hardtext = e.titleName
					end
				else
					-- large amounts (money, HP healed, seconds) read better as a percentage; counts of things stay as numbers
					-- (the percentage goes in the middle of the bar, as the category's)
					local barText = nil
					-- (and the trainer actions of the scholars and their meta, the regions of the explorers, and the named creatures
					-- and bosses to defeat, and the rites, whose counts mean little)
					local id = e.id or ""
					if e.target >= 100000 or string.find(id, "_scholar$") or id == "sage_of_atys" or string.find(id, "^explore")
						or string.find(id, "^named_") or string.find(id, "^bosses_") or id == "ritualist_of_atys" then
						local pct = achPercent(e.progress or 0, e.target)
						if pct == 0 and (e.progress or 0) > 0 then
							barText = "<1%"
						else
							barText = pct .. "%"
						end
						g.status.hardtext = ""
					else
						g.status.hardtext = achNum(e.progress) .. " / " .. achNum(e.target)
					end
					g.status.color = "190 190 190 255"
					g.date.hardtext = ""
					g.doneby.hardtext = ""
					g.bar.active = true
					achBar(g.bar, e.progress, e.target, barText)
				end
				list:addChild(g)
			end
		end
	end
end

-- (re)draw everything from the stored list
function game:achRefresh()
	local data = getAchievements()
	if achTab >= #data.categories then achTab = 0 end

	local tabs = getUI(ACH_ROOT .. ":header_opened:tabs")
	if tabs ~= nil and tabs.selection ~= achTab then
		achSetting = true
		tabs.selection = achTab
		achSetting = false
	end

	-- the achievement points of the account: the points of the achievements that are done
	local points = 0
	for _, e in ipairs(data.entries) do
		if e.done and e.points ~= nil then points = points + e.points end
	end
	local totalText = achUI("total_points")
	if totalText ~= nil then totalText.hardtext = achFormat("uiAchTotalPoints", achNum(points)) end

	-- the tab names the category: above the list only how many of it are unlocked
	local cat = data.categories[achTab + 1]
	local count = achUI("cat_count")
	if cat ~= nil then
		if count ~= nil then
			count.hardtext = achFormat("uiAchCount", achNum(cat.done), achNum(cat.total))
		end
		achBar(achUI("cat"), cat.done, cat.total, achPercent(cat.done, cat.total) .. "%")
	else
		if count ~= nil then count.hardtext = "" end
		achBar(achUI("cat"), 0, 0)
	end
	achBuildEntries(data, cat)
end

-- a tab was clicked (or selected by the script): each tab passes its index from its onclick_l, which the tab group
-- runs before it records the new selection, and its onchange runs only when it hides tabs that do not fit
function game:achTabChanged(index)
	if achSetting then return end
	if index == nil or index == achTab then return end
	achTab = index
	game:achRefresh()
end

-- the window was opened: show what we have, ask the server for fresh data
function game:achOpen()
	game:achRefresh()
	sendMsgToServer("ACHIEVEMENTS:REQUEST")
end
