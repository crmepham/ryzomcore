-- In this file we define functions that serves for interaction windows


------------------------------------------------------------------------------------------------------------
-- create the game namespace without reseting if already created in an other file.
if (game==nil) then
	game= {};
end

------------------------------------------------------------------------------------------------------------
-- called when server send an invitaion we receive a text id containing the string to display (invitor name)
function game:onTeamInvation(textID)

	local ui = getUI('ui:interface:join_team_proposal');
	ui.content.inside.invitor_name.textid = textID;
	ui.active = true;
	setTopWindow(ui);
	ui:center();
	ui:blink(2);
end

------------------------------------------------------------------------------------------------------------
--
function game:teamInvitationAccept()

	local ui = getUI('ui:interface:join_team_proposal');
	ui.active = false;
	sendMsgToServer('TEAM:JOIN');
end

------------------------------------------------------------------------------------------------------------
--
function game:teamInvitationRefuse()

	local ui = getUI('ui:interface:join_team_proposal');
	ui.active = false;
	sendMsgToServer('TEAM:JOIN_PROPOSAL_DECLINE');
end

------------------------------------------------------------------------------------------------------------
-- Classic+: a player asks to be our friend. text is the full sentence to display
function game:onFriendRequest(text)

	local ui = getUI('ui:interface:friend_request_proposal');
	ui.content.inside.phrase.hardtext = text;
	ui.active = true;
	setTopWindow(ui);
	ui:center();
	ui:blink(2);
end

------------------------------------------------------------------------------------------------------------
--
function game:friendRequestAccept()

	local ui = getUI('ui:interface:friend_request_proposal');
	ui.active = false;
	sendMsgToServer('TEAM:FRIEND_ACCEPT');
end

------------------------------------------------------------------------------------------------------------
--
function game:friendRequestDecline()

	local ui = getUI('ui:interface:friend_request_proposal');
	ui.active = false;
	sendMsgToServer('TEAM:FRIEND_DECLINE');
end

------------------------------------------------------------------------------------------------------------
--
function game:switchChatTab(dbEntry)
	local	db= 'UI:SAVE:ISENABLED:' .. dbEntry;
	local	val= getDbProp(db);
	-- switch value
	if(val==0)	then
		setDbProp(db, 1);
	else
		setDbProp(db, 0);
	end
end

------------------------------------------------------------------------------------------------------------
-- Classic+: join or leave a permanent language channel ('fr', 'de', 'es', 'ru') from the chat menu.
-- Same command as typing /channel fr (leaving is /channel fr *). The tick is refreshed when the menu opens.
function game:toggleLangChannel(code)
	local	db= 'UI:VARIABLES:LANGCHAN:' .. string.upper(code);
	if getDbProp(db) == 0 then
		runCommand('channel', code);
		setDbProp(db, 1);
	else
		runCommand('channel', code, '*');
		setDbProp(db, 0);
	end
end

------------------------------------------------------------------------------------------------------------
--
function game:updateEmoteMenu(prop, tooltip, tooltip_pushed, name, param)
	for i=0,9 do
		-- Get key shortcut
		local text = i18n.get('uiTalkMemMsg0' .. i);
		local key = runExpr( "getKey('talk_message','0" .. i .. "',1)" );

		if (key ~= nil and key  ~= '') then
			key = ' @{T25}@{2F2F}(' .. key .. ')';
			text = concatString(text, key);
		end

		-- if we don't do the full getUI, it doesn't work (don't understand why)
		local	uiQC= getUI("ui:interface:user_chat_emote_menu:quick_chat:" .. "qc" .. i);
		uiQC.text_format= text;
	end

end

------------------------------------------------------------------------------------------------------------
--
if (ui_free_chat_h == nil) then
	ui_free_chat_h = {}
end

if (ui_free_chat_w == nil) then
	ui_free_chat_w = {}
end

------------------------------------------------------------------------------------------------------------
--
function game:closeTellHeader(uiID)
	local ui = getUI('ui:interface:' .. uiID);

	-- save size
	ui_free_chat_h[uiID] = ui.h;
	ui_free_chat_w[uiID] = ui.w;

	-- reduce window size
	ui.pop_min_h = 32;
	ui.h = 0;
	ui.w = 216;
end

------------------------------------------------------------------------------------------------------------
--
function game:openTellHeader(uiID)
	local ui = getUI('ui:interface:' .. uiID);
	ui.pop_min_h = 96;

	-- set size from saved values
	if (ui_free_chat_h[uiID] ~= nil) then
		ui.h = ui_free_chat_h[uiID];
	end

	 if (ui_free_chat_w[uiID] ~= nil) then
		ui.w = ui_free_chat_w[uiID];
	end

	-- set Header Color to normal values (when a tell is closed and the telled player say someone, header change to "UI:SAVE:WIN:COLORS:INFOS")
	ui:setHeaderColor('UI:SAVE:WIN:COLORS:COM');
end


--/////////////////////////
--// TARGET WINDOW SETUP //
--/////////////////////////

-- local functions for tests
local function levelToForceRegion(level)
	if level < 20 then
		return 1
	elseif level >= 250 then
		return 6
	else
		return math.floor(level / 50) + 2
	end
end

local function levelToLevelForce(level)
	return math.floor(math.fmod(level, 50) * 5 / 50) + 1
end



-- tmp var for tests in local mode
local twPlayerLevel = 10
local twTargetLevel = 19
local twTargetForceRegion = levelToForceRegion(twTargetLevel)
local twTargetLevelForce  = levelToLevelForce(twTargetLevel)
local twTargetPlayer = false
local twPlayerInPVPMode = false
local twTargetInPVPMode = false


-----------------------------------
local function twGetPlayerLevel()
	if config.Local == 1 then
		return twPlayerLevel
	else
		return getPlayerLevel()
	end
end

-----------------------------------
local function twGetTargetLevel()
	if config.Local == 1 then
		return twTargetLevel
	else
		return getTargetLevel()
	end
end

-----------------------------------
local function twGetTargetForceRegion()
	if config.Local == 1 then
		return twTargetForceRegion
	else
		return getTargetForceRegion()
	end
end

-----------------------------------
local function twGetTargetLevelForce()
	if config.Local == 1 then
		return twTargetLevelForce
	else
		return getTargetLevelForce()
	end
end

-----------------------------------
local function twIsTargetPlayer()
	if config.Local == 1 then
		return 	twTargetPlayer
	else
		return isTargetPlayer()
	end
end

-----------------------------------
local function twIsPlayerInPVPMode()
	if config.Local == 1 then
		return 	twPlayerInPVPMode
	else
		return isPlayerInPVPMode()
	end
end

-----------------------------------
local function twIsTargetInPVPMode()
	if config.Local == 1 then
		return 	twTargetInPVPMode
	else
		return isTargetInPVPMode()
	end
end



------------------------------------------------------------------------------------------------------------
-- This function is called when a new target is selected, it should update the 'consider' widget
-- Level of the creature
-- Is its level known (not too high ...)
-- Boss/Mini-bosses/Names colored ring
function game:updateTargetConsiderUI()
	-- debugInfo("Updating consider widget")

	local targetWindow = getUI("ui:interface:target")
	--
	local wgTargetSlotForce = targetWindow:find("slot_force")
	local wgTargetLevel = targetWindow:find("target_level")
	local wgImpossible  = targetWindow:find("impossible")
	local wgSlotRing    = targetWindow:find("slot_ring")
	local wgToolTip     = targetWindow:find("target_tooltip")
	local wgPvPTag      = targetWindow:find("pvp_tags")
	local wgHeader      = targetWindow:find("header_opened")
	local wgLock        = targetWindow:find("lock")

	wgTargetSlotForce.active = true
	wgImpossible.active = true

	-- no selection ?
	if twGetTargetLevel() == -1 then
		wgLock.active = false
		wgTargetSlotForce.active = false
		wgTargetLevel.active = false
		wgImpossible.active = false
		wgSlotRing.active  = false
		if (isTargetUser() and twIsPlayerInPVPMode()) then
			wgToolTip.tooltip = ""
			wgPvPTag.active = true
			wgHeader.h = 56;
		else
			wgPvPTag.active = false
			wgHeader.h = 34;
			wgToolTip.tooltip = i18n.get("uittConsiderTargetNoSelection")
		end
		return
	end

	local pvpMode = false
	wgPvPTag.active = false
	wgHeader.h = 34;


-- /luaScript getUI("ui:interface:target:header_opened:lock").active=true

	-- if the selection is a player, then both the local & targeted player must be in PVP mode for the level to be displayed
	if (twIsTargetPlayer()) then
		-- don't display anything ...
		wgLock.active = false
		wgTargetSlotForce.active = false
		wgTargetLevel.active = false
		wgImpossible.active = false
		wgSlotRing.active  = false
		wgToolTip.tooltip = ""
		if twIsTargetInPVPMode() then
			wgPvPTag.active = true
			wgHeader.h = 56;
		end
		return
	else
		wgLock.active = false
		local level = getDbProp(getDefine("target_player_level"))

		if level == 2 then -- Locked by team of player
			wgLock.active = true
			wgLock.color = "50 250 250 255"
		else
			if level == 1 then -- Locked by another team
				wgLock.active = true
				wgLock.color = "250 50 50 255"
			end
		end
	end

	-- depending on the number of people in the group, set the max diff for visibility between player level
	-- & creature level (x 10 per member)
	local maxDiffLevel = 10
	if not pvpMode then
		-- exception there : when "pvping", don't relate the levelof the target to the level of the group, but to thelocal
		-- player only
		for gm = 0, 7 do
			if getDbProp("SERVER:GROUP:" .. tostring(gm) .. ":PRESENT") ~= 0 then
				maxDiffLevel = maxDiffLevel + 10
			end
		end
	end

	--debugInfo("Max diff level= " .. tostring(maxDiffLevel))

	local impossible = (twGetTargetLevel() - twGetPlayerLevel() > maxDiffLevel)

	wgSlotRing.active = false

	-- Classic+: the level is always shown (a tamer looks for beasts of a level, whatever his fighting level): in red when the
	-- target is too strong for the player or his team, in the colour of its region otherwise
	wgTargetLevel.active = true
	wgImpossible.y = 6
	wgTargetLevel.hardtext = tostring(twGetTargetLevel())
	wgImpossible.color = "255 255 255 255"
	if impossible then
		wgTargetLevel.color = "255 50 50 255"
	else
		wgTargetLevel.color = getDefine("region_force_" .. tostring(levelToForceRegion(twGetTargetLevel())))
	end

	-- based on the 'level force', set a colored ring around the level
	local levelForce = twGetTargetLevelForce()
	wgTargetSlotForce.color = getDefine("region_force_" .. tostring(levelToForceRegion(twGetTargetLevel())))

	wgImpossible.texture = getDefine("force_level_" .. tostring(levelForce))
	wgImpossible.active = true
	if levelForce < 6 then
		-- Classic+: no strength stars for ordinary targets, the level says enough
		wgImpossible.active = false
		wgToolTip.tooltip = i18n.get("uittConsiderTargetLevel")
	elseif levelForce == 6 then
		-- Named creature
		wgImpossible.color = "117 132 126 255"
		wgSlotRing.color = "117 132 126 255"
		wgTargetSlotForce.color = "117 132 126 255"
		wgSlotRing.texture = "consider_ring.tga"
		wgToolTip.tooltip = i18n.get("uittConsiderNamedOrMiniBoss")
	elseif levelForce == 7 then
		-- Boss
		wgImpossible.color = "156 98 65 255"
		wgSlotRing.color = "156 98 65 255"
		wgTargetSlotForce.color = "156 98 65 255"
		wgSlotRing.texture = "consider_ring.tga"
		wgToolTip.tooltip = i18n.get("uittConsiderNamedOrMiniBoss")
	elseif levelForce == 8 then
		-- Mini-Boss
		wgImpossible.color = "213 212 9 255"
		wgSlotRing.texture = "consider_ring.tga"
		wgSlotRing.color = "213 212 9 255"
		if isTargetNPC() then
			wgTargetSlotForce.color = "255 255 255 255"
			wgToolTip.tooltip = i18n.get("uittConsiderBossNpc")
		else
			wgTargetSlotForce.color = "213 212 9 255"
			wgToolTip.tooltip = i18n.get("uittConsiderBoss")
		end
	end

	if impossible then
		wgToolTip.tooltip = concatString(wgToolTip.tooltip, "\n", i18n.get("uittConsiderTooStrong"))
	end
end

----------------------
-- MISC local tests function
-- no selection
function twTest0()
	twTargetLevel = -1
	twTargetPlayer = false
	game:updateTargetConsiderUI()
end
-- selection, not impossible
function twTest1()
	twTargetPlayer = false
	twPlayerLevel = 10
	twTargetLevel = 15
	twTargetForceRegion = levelToForceRegion(twTargetLevel)
	twTargetLevelForce  = levelToLevelForce(twTargetLevel)
	game:updateTargetConsiderUI()
end
-- selection, not impossible (limit)
function twTest2()
	twTargetPlayer = false
	twPlayerLevel = 10
	twTargetLevel = 20
	twTargetForceRegion = levelToForceRegion(twTargetLevel)
	twTargetLevelForce  = levelToLevelForce(twTargetLevel)
	game:updateTargetConsiderUI()
end
-- selection, impossible
function twTest3()
	twTargetPlayer = false
	twPlayerLevel = 10
	twTargetLevel = 21
	twTargetForceRegion = levelToForceRegion(twTargetLevel)
	twTargetLevelForce  = levelToLevelForce(twTargetLevel)
	game:updateTargetConsiderUI()
end
------ NAMED
------
-- selection, not impossible, named
function twTest4()
	twTargetPlayer = false
	twPlayerLevel = 10
	twTargetLevel = 15
	twTargetForceRegion = levelToForceRegion(twTargetLevel)
	twTargetLevelForce  = 6
	game:updateTargetConsiderUI()
end
-- selection, not impossible (limit), named
function twTest5()
	twTargetPlayer = false
	twPlayerLevel = 10
	twTargetLevel = 20
	twTargetForceRegion = levelToForceRegion(twTargetLevel)
	twTargetLevelForce  = 6
	game:updateTargetConsiderUI()
end
-- selection, impossible, named
function twTest6()
	twTargetPlayer = false
	twPlayerLevel = 10
	twTargetLevel = 21
	twTargetForceRegion = levelToForceRegion(twTargetLevel)
	twTargetLevelForce  = 6
	game:updateTargetConsiderUI()
end
------ BOSS
------
-- selection, not impossible, boss
function twTest7()
	twTargetPlayer = false
	twPlayerLevel = 10
	twTargetLevel = 15
	twTargetForceRegion = levelToForceRegion(twTargetLevel)
	twTargetLevelForce  = 7
	game:updateTargetConsiderUI()
end
-- selection, not impossible (limit), boss
function twTest8()
	twTargetPlayer = false
	twPlayerLevel = 10
	twTargetLevel = 20
	twTargetForceRegion = levelToForceRegion(twTargetLevel)
	twTargetLevelForce  = 7
	game:updateTargetConsiderUI()
end
-- selection, impossible, boss
function twTest9()
	twTargetPlayer = false
	twPlayerLevel = 10
	twTargetLevel = 21
	twTargetForceRegion = levelToForceRegion(twTargetLevel)
	twTargetLevelForce  = 7
	game:updateTargetConsiderUI()
end
------ MINI-BOSS
------
-- selection, not impossible, boss
function twTest10()
	twTargetPlayer = false
	twPlayerLevel = 10
	twTargetLevel = 15
	twTargetForceRegion = levelToForceRegion(twTargetLevel)
	twTargetLevelForce  = 8
	game:updateTargetConsiderUI()
end
-- selection, not impossible (limit), boss
function twTest11()
	twTargetPlayer = false
	twPlayerLevel = 10
	twTargetLevel = 20
	twTargetForceRegion = levelToForceRegion(twTargetLevel)
	twTargetLevelForce  = 8
	game:updateTargetConsiderUI()
end
-- selection, impossible, boss
function twTest12()
	twTargetPlayer = false
	twPlayerLevel = 10
	twTargetLevel = 21
	twTargetForceRegion = levelToForceRegion(twTargetLevel)
	twTargetLevelForce  = 8
	game:updateTargetConsiderUI()
end

------ PLAYER SELECTION
------ 2 players, no pvp
function twTest13()
	twTargetPlayer = true
	twPlayerInPVPMode = false
	twTargetInPVPMode = false

	twPlayerLevel = 10
	twTargetLevel = 15
	twTargetForceRegion = levelToForceRegion(twTargetLevel)
	twTargetLevelForce  = levelToLevelForce(twTargetLevel)
	game:updateTargetConsiderUI()
end

function twTest14()
	twTargetPlayer = true
	twPlayerInPVPMode = true
	twTargetInPVPMode = true

	twPlayerLevel = 10
	twTargetLevel = 15
	twTargetForceRegion = levelToForceRegion(twTargetLevel)
	twTargetLevelForce  = levelToLevelForce(twTargetLevel)
	game:updateTargetConsiderUI()
end


------ 2 players, pvp

-- groups
function twGroup(groupSize)
	for gm = 0, 7 do
		if gm < groupSize then
			setDbProp("SERVER:GROUP:" .. tostring(gm) .. ":PRESENT", 1)
		else
			setDbProp("SERVER:GROUP:" .. tostring(gm) .. ":PRESENT", 0)
		end
	end
end

------------------------------------------------------------------------------------------------------------
-- The menu of a link in the chat (the chat_url action handlers of chat_text_manager.cpp). titled is true for a link
-- shown by a title of the sender's choice: the menu then shows the address the link goes to first.
local SavedUrl = "";
function game:chatUrl(url, titled)
	SavedUrl = url
	local menu = getUI("ui:interface:chat_uri_action_menu")
	if menu ~= nil then
		local root = menu:getRootMenu()
		local line = root:getLineFromId("target")
		if line >= 0 then
			root:removeLine(line)
		end
		if titled then
			root:addLineAtIndex(0, url, "", "", "target")
		end
	end
	runAH(nil, "active_menu", "menu=ui:interface:chat_uri_action_menu");
end
function game:chatUrlCopy()
	runAH(nil, "copy_to_clipboard", SavedUrl)
end



------------------------------------------------------------------------------------------------------------
-- Skill tracker (merged into the player and target windows): shows the last skill that gained experience
-- (observers are declared per skill in interaction.xml, they call skillTrackerChanged(skillId))
local SkillTrackerSeen = {}
local SkillTrackerStartTick = nil
local SKILL_TRACKER_GRACE_TICKS = 50 -- ignore the initial database transfer after login (about 5 seconds)

-- Classic+: tooltip of the experience bars of a skill: "X / Y XP", the experience gained in the current level over the
-- experience needed for the next one (same unit as the chat messages). The server only sends the bar (0..255), so X is
-- rounded to Y / 255; Y comes from xp_table.txt (getSkillXpForNextLevel, 0 when the skill has no next level).
-- skill < 0: the skill of the skill tracker (player window); nothing is shown while the tracker shows the death penalty.
local function formatThousands(n)
	local s = tostring(math.floor(n))
	local r
	repeat
		s, r = string.gsub(s, "^(-?%d+)(%d%d%d)", "%1,%2")
	until r == 0
	return s
end

function game:tooltipSkillXp(skill)
	skill = tonumber(skill)
	if skill == nil then return end
	if skill < 0 then
		skill = getDbProp("UI:SAVE:SKILL_TRACKER:SKILL")
		local malus = getDbProp("SERVER:USER:DEATH_XP_MALUS")
		-- while the bar shows the death penalty (254 = all of it .. 1), the tooltip tells what is left of it
		if malus > 0 and malus < 255 then
			local text = i18n.get("uittSkillTrackerDeathPenalty")
			text = findReplaceAll(text, "%pct", tostring(math.max(1, math.ceil(malus * 100 / 254))) .. "%")
			setContextHelpText(text)
			return
		end
		if skill < 0 then return end
	end
	local total = getSkillXpForNextLevel(skill)
	if total <= 0 then return end
	local progress = getDbProp("SERVER:CHARACTER_INFO:SKILLS:" .. skill .. ":PROGRESS_BAR") -- 0..255
	local gained = math.floor(progress * total / 255)
	local text = i18n.get("uiSkillXpTooltip")
	text = findReplaceAll(text, "%x", formatThousands(gained))
	text = findReplaceAll(text, "%y", formatThousands(total))
	setContextHelpText(text)
end

-- Classic+: tooltip of the companion XP bar: "Loot: level 12" (k: 0 loot, 1 heal, 2 care; none: the role shown in the bar)
local COMPANION_ROLE_KEYS = { "uihelpCompanionRoleLoot", "uihelpCompanionRoleHeal", "uihelpCompanionRoleCare" }
local COMPANION_ROW_KEYS = { "uihelpCompanionRowLoot", "uihelpCompanionRowHeal", "uihelpCompanionRowCare" }
-- a predator companion has no Heal and no Care: its skill 1 is the Guard role (SERVER:COMPANION:PREDATOR), its skill 2 is unused
local function companionRoleKey(k)
	if k == 1 and getDbProp("SERVER:COMPANION:PREDATOR") ~= 0 then return "uihelpCompanionRoleGuard" end
	return COMPANION_ROLE_KEYS[k + 1]
end
local function companionRowKey(k)
	if k == 1 and getDbProp("SERVER:COMPANION:PREDATOR") ~= 0 then return "uihelpCompanionRowGuard" end
	return COMPANION_ROW_KEYS[k + 1]
end
function game:tooltipCompanionXp(k)
	k = tonumber(k) or getDbProp("UI:SAVE:COMPANION_XP_LAST")
	if k == 2 and getDbProp("SERVER:COMPANION:PREDATOR") ~= 0 then k = 1 end
	if companionRowKey(k) == nil then return end
	local text = i18n.get(companionRowKey(k))
	text = findReplaceAll(text, "%level", tostring(getDbProp("SERVER:COMPANION:SKILL" .. k .. ":LEVEL")))
	setContextHelpText(text)
end

-- Classic+: the level a companion role catches up to (the best level of the character in it, at most the cap), 0 when it is not
-- catching up (off, or the role is already there)
local function companionCatchUpLevel(k)
	if getDbProp("SERVER:COMPANION:CATCHUP") <= 1 then return 0 end
	local target = math.min(getDbProp("SERVER:COMPANION:SKILL" .. k .. ":BEST"), getDbProp("SERVER:COMPANION:CAP"))
	if getDbProp("SERVER:COMPANION:SKILL" .. k .. ":LEVEL") < target then return target end
	return 0
end

-- the role levels and XP last seen, to find the role that gained XP: reset when the companion changes (its cap with it), so
-- the values of a newly equipped companion don't count as a gain
local companionSeen = nil

-- Classic+: the companion window (player.xml, container "companion"): the name and the level of the role shown in its header,
-- the HP (UI:VARIABLES:BARS:ANIMAL:4:HP, 0..127, shown as a %) and the XP bar of the equipped companion (SERVER:COMPANION,
-- written by the server) for the role that gained XP last (UI:SAVE:COMPANION_XP_LAST, kept between sessions). The window is
-- shown by a link in player.xml; the XP row (group "comp") is hidden when UI:SAVE:SHOW_COMPANION_XP is off, and the content
-- group, which resizes to its children, shrinks with it.
local XP_BAR_W = 156 -- width in pixels of the XP bars at full (same as the health bars)

-- the name of the companion: its dynamic string can arrive after the database field, so while it is empty the window
-- tries again at every draw (companionNameOnDraw) until it is there
local function companionName()
	local nameId = getDbProp("SERVER:PACK_ANIMAL:BEAST4:NAME")
	if nameId == 0 then return nil, false end
	local name = getDynString(nameId)
	if name == nil or name == "" then return nil, true end
	local p = string.find(name, "$", 1, true) -- strip the title ($title$), as CEntityCL::removeTitleFromName
	if p ~= nil then name = string.sub(name, 1, p - 1) end
	if name == "" then return nil, false end
	return name, false
end

local function companionNameRefresh(ui)
	local name, pending = companionName()
	ui:find("companion_title").hardtext = name or i18n.get("uiPATitlePacker5")
	setOnDraw(ui, pending and "game:companionNameOnDraw()" or "")
end

function game:companionNameOnDraw()
	local ui = getUI("ui:interface:companion")
	if ui ~= nil then companionNameRefresh(ui) end
end

-- Classic+: the companion bag tab of the inventory (inventory.xml, tab8) shows the name of the companion, cut to
-- COMPANION_BAG_TAB_CHARS characters (whole UTF-8 characters); "Companion bag" while the companion has no name. Called by a
-- link on its NAME field; while the name's dynamic string has not arrived, it tries again at every draw of the tab row.
local COMPANION_BAG_TAB_CHARS = 6
-- the sell tab of the merchant window is wider
local COMPANION_BAG_TRADE_TAB_CHARS = 16

-- the first chars characters (UTF-8) of a name
local function cutName(name, chars)
	local count, cut = 0, string.len(name)
	for pos in string.gmatch(name, "()[%z\1-\127\194-\244][\128-\191]*") do
		count = count + 1
		if count > chars then cut = pos - 1; break end
	end
	return string.sub(name, 1, cut)
end

-- the bag's own window: the slot count stands right of its title
local COMPANION_BAG_TITLE_CHARS = 16

-- the companion bag tabs of the inventory and of the merchant window, and the title of the bag's own window (inv_pa4, player.xml), show
-- the companion's name, once it has one
function game:companionBagTabRefresh()
	local tabs = getUI("ui:interface:inventory:header_opened:inv_select", false)
	local name, pending = companionName()
	local targets = {
		{ tabs ~= nil and tabs:find("tab8") or nil, COMPANION_BAG_TAB_CHARS },
		{ getUI("ui:interface:bot_chat_trade:header_opened:trade_content:inventory_select_sell:tab:tab5", false), COMPANION_BAG_TRADE_TAB_CHARS },
	}
	for _, t in ipairs(targets) do
		if t[1] ~= nil then
			t[1].text = name ~= nil and cutName(name, t[2]) or i18n.get("uitabInvPADemon4")
		end
	end
	local again = pending and "game:companionBagTabRefresh()" or ""
	if tabs ~= nil then setOnDraw(tabs, again) end
	local bag = getUI("ui:interface:inv_pa4", false)
	if bag ~= nil then
		bag.title = name ~= nil and cutName(name, COMPANION_BAG_TITLE_CHARS) or "uiPABagTitlePacker9"
		setOnDraw(bag:find("header_opened"), again)
	end
end

-- Classic+: tooltip of the fear icon of the companion window: how much weaker the companion is in the Prime Roots
function game:tooltipCompanionFear()
	local text = i18n.get("uittCompanionFear")
	text = findReplaceAll(text, "%pct", tostring(getDbProp("SERVER:COMPANION:FEAR")) .. "%")
	setContextHelpText(text)
end

-- Classic+: the info window of the equipped companion, as Info on its item in the equipment does
function game:openCompanionInfo()
	for _, id in ipairs({ "ui:interface:inventory:content:equip:armors:companion", "ui:interface:inv_equip:content:equip:armors:companion" }) do
		local slot = getUI(id, false)
		if slot ~= nil then
			runAH(slot, "open_help_auto", "")
			return
		end
	end
end

local function skillTrackerCompanion()
	local ui = getUI("ui:interface:companion")
	if ui == nil then return end
	local cap = getDbProp("SERVER:COMPANION:CAP")
	local last = getDbProp("UI:SAVE:COMPANION_XP_LAST")
	if cap <= 0 then
		companionSeen = nil
	else
		local seen = { cap = cap, lv = {}, xp = {}, active = getDbProp("SERVER:COMPANION:ACTIVE") }
		for k = 0, 2 do
			seen.lv[k] = getDbProp("SERVER:COMPANION:SKILL" .. k .. ":LEVEL")
			seen.xp[k] = getDbProp("SERVER:COMPANION:SKILL" .. k .. ":XP")
		end
		if companionSeen ~= nil and companionSeen.cap == cap then
			for k = 0, 2 do
				if seen.lv[k] ~= companionSeen.lv[k] or seen.xp[k] ~= companionSeen.xp[k] then
					last = k
				end
			end
			-- the role that acts, also when it is at its cap and gains no XP
			if seen.active ~= companionSeen.active then
				last = seen.active
			end
			if last ~= getDbProp("UI:SAVE:COMPANION_XP_LAST") then
				setDbProp("UI:SAVE:COMPANION_XP_LAST", last) -- calls this again through the link: nothing changes then
			end
		end
		companionSeen = seen
	end
	if last < 0 or last > 2 then last = 0 end
	-- a predator has no Care: the bar of skill 2 (kept from a herbivore companion) is the one of its Guard
	if last == 2 and getDbProp("SERVER:COMPANION:PREDATOR") ~= 0 then last = 1 end

	companionNameRefresh(ui)

	-- header: the level of the role shown in the XP bar (the skull replaces it while the companion is dead: links in player.xml)
	local level = getDbProp("SERVER:COMPANION:SKILL" .. last .. ":LEVEL")
	local wgLevel = ui:find("comp_level")
	local forceColor = getDefine("region_force_" .. tostring(levelToForceRegion(level)))
	wgLevel.hardtext = tostring(level)
	wgLevel.color = forceColor
	ui:find("comp_lvl_bg").color = forceColor

	-- afraid in the Prime Roots: the fear icon in the header (tooltip: game:tooltipCompanionFear)
	local fear = ui:find("comp_fear")
	if fear ~= nil then fear.active = getDbProp("SERVER:COMPANION:FEAR") > 0 end

	-- HP: 0..127 from the server, shown as a %
	local hp = math.max(0, math.min(127, getDbProp("UI:VARIABLES:BARS:ANIMAL:4:HP")))
	ui:find("hp_pct").hardtext = tostring(math.floor(hp * 100 / 127 + 0.5)) .. "%"
	-- energy: 0..100 from the server
	ui:find("energy_pct").hardtext = tostring(math.max(0, math.min(100, getDbProp("SERVER:COMPANION:ENERGY")))) .. "%"

	local show = cap > 0 and getDbProp("UI:SAVE:SHOW_COMPANION_XP") ~= 0
	local row = ui:find("comp")
	if row ~= nil then
		row.active = show
		if show then
			local xp = getDbProp("SERVER:COMPANION:SKILL" .. last .. ":XP") -- 0..100
			row:find("cjauge").w = math.floor(XP_BAR_W * xp / 100)
			row:find("cpct").hardtext = tostring(xp) .. "%"
			row:find("crole").hardtext = i18n.get(companionRoleKey(last))
			row:find("ccatchup").active = companionCatchUpLevel(last) > 0
		end
	end
end

function game:skillTrackerRefresh()
	skillTrackerCompanion()

	local ui = getUI("ui:interface:player")
	if ui == nil then return end
	-- shows/hides the skill row (UI:SAVE:SHOW_SKILL_XP) and moves the action bar under it (player.lua)
	game:updatePlayerBars()

	local wgName = ui:find("skill_name")
	local wgLevel = ui:find("skill_level")
	local wgHint = ui:find("skill_hint")
	local wgLvlBg = ui:find("skill_lvl_bg")
	local wgPct = ui:find("skill_pct")
	local wgBar = ui:find("skill_bar")
	local wgJauge = ui:find("sk_jauge")
	local wgDeath = ui:find("skill_death")
	local wgGraph = ui:find("sk_graph")

	local skill = getDbProp("UI:SAVE:SKILL_TRACKER:SKILL")
	if skill < 0 or getDbProp("UI:SAVE:SHOW_SKILL_XP") == 0 then
		-- nothing tracked yet (hint instead of the name), or the skill row is hidden (the level circle goes with it)
		wgName.active = false
		wgLevel.active = false
		wgBar.active = false
		wgLvlBg.active = false
		wgDeath.active = false
		wgHint.active = skill < 0
		wgHint.hardtext = i18n.get("uiSkillTrackerHint")
		return
	end

	local base = getDbProp("SERVER:CHARACTER_INFO:SKILLS:" .. skill .. ":BaseSKILL")
	local progress = getDbProp("SERVER:CHARACTER_INFO:SKILLS:" .. skill .. ":PROGRESS_BAR") -- 0..255
	local pct = math.floor(progress * 100 / 255)


	wgHint.active = false
	wgName.active = true
	wgLevel.active = true
	wgBar.active = true
	wgLvlBg.active = true
	wgName.hardtext = getSkillLocalizedName(skill)
	wgLevel.hardtext = tostring(base)
	-- same colours as the level circle of the target window
	local forceColor = getDefine("region_force_" .. tostring(levelToForceRegion(base)))
	wgLvlBg.color = forceColor
	wgLevel.color = forceColor
	wgPct.hardtext = tostring(pct) .. "%"
	wgJauge.w = math.floor(XP_BAR_W * progress / 255)

	-- death penalty: SERVER:USER:DEATH_XP_MALUS is the part still to clear, 254 (all) .. 1; 0 or 255 when there is none.
	-- The skull replaces the level and the bar goes down from 100% as the penalty is cleared.
	local malus = getDbProp("SERVER:USER:DEATH_XP_MALUS")
	local dead = malus > 0 and malus < 255 -- as player.lua: 0 and 255 mean no penalty
	wgDeath.active = dead
	wgLevel.active = not dead
	-- the death penalty bar is grey-white, the skill progress one gold
	wgGraph.color = dead and "200 200 200 255" or "214 170 40 255"
	if dead then
		wgName.hardtext = i18n.get("uiSkillTrackerDeathPenalty")
		wgPct.hardtext = tostring(math.max(1, math.ceil(malus * 100 / 254))) .. "%"
		wgJauge.w = math.floor(XP_BAR_W * malus / 254)
	end
end

function game:skillTrackerChanged(skill)
	local base = getDbProp("SERVER:CHARACTER_INFO:SKILLS:" .. skill .. ":BaseSKILL")
	local progress = getDbProp("SERVER:CHARACTER_INFO:SKILLS:" .. skill .. ":PROGRESS_BAR")

	local tick = getDbProp("UI:VARIABLES:CURRENT_SERVER_TICK")
	if SkillTrackerStartTick == nil or tick < SkillTrackerStartTick then
		-- first event of this session (or a new connection)
		SkillTrackerStartTick = tick
		SkillTrackerSeen = {}
	end

	local prev = SkillTrackerSeen[skill]
	SkillTrackerSeen[skill] = { base, progress }

	local inGrace = (tick - SkillTrackerStartTick) < SKILL_TRACKER_GRACE_TICKS
	if inGrace then
		-- initial values: just refresh the display of the remembered skill
		if skill == getDbProp("UI:SAVE:SKILL_TRACKER:SKILL") then
			game:skillTrackerRefresh()
		end
		return
	end

	if prev ~= nil and prev[1] == base and prev[2] == progress then
		return
	end

	if getDbProp("UI:SAVE:SKILL_TRACKER:SKILL") ~= skill then
		setDbProp("UI:SAVE:SKILL_TRACKER:SKILL", skill) -- triggers the refresh
	else
		game:skillTrackerRefresh()
	end
end

-----------------------------------
-- Classic+ target weaknesses window: one line per percentage of damage taken, highest first, with the icons of
-- the damage types that have it. The values come from the server (TARGET_WEAKNESS:SET) in UI:VARIABLES:TARGET_WEAKNESS.
local WEAKNESS_ICONS = { "ico_slashing.tga", "ico_piercing.tga", "ico_blunt.tga", "ico_rot.tga", "ico_acid.tga",
	"ico_cold.tga", "ico_fire.tga", "ico_poison.tga", "ico_electric.tga", "ico_shockwave.tga" }
local WEAKNESS_NAMES = { "dtSLASHING", "dtPIERCING", "dtBLUNT", "dtROT", "dtACID", "dtCOLD", "dtFIRE", "dtPOISON",
	"dtELECTRICITY", "dtSHOCK" }

function game:updateTargetWeaknesses()
	local win = getUI("ui:interface:target_weakness")
	if win == nil then return end
	local rows = win:find("rows")

	-- only an attackable creature, whose values are the ones that were asked for
	local uid = getDbProp("UI:VARIABLES:TARGET:UID")
	local shown = uid == getDbProp("UI:VARIABLES:TARGET_WEAKNESS:UID") and not isTargetPlayer() and getTargetLevel() ~= -1

	-- group the damage types by percentage
	local groups = {}
	local percents = {}
	if shown then
		for i = 0, 9 do
			local p = getDbProp("UI:VARIABLES:TARGET_WEAKNESS:V" .. tostring(i))
			if groups[p] == nil then
				groups[p] = {}
				table.insert(percents, p)
			end
			table.insert(groups[p], i)
		end
		table.sort(percents, function(a, b) return a > b end)
	end

	for r = 0, 9 do
		local row = rows:find("r" .. tostring(r))
		local p = percents[r + 1]
		if p == nil then
			row.active = false
		else
			local types = groups[p]
			local names = ""
			for k = 0, 9 do
				local icon = row:find("i" .. tostring(k))
				local t = types[k + 1]
				if t == nil then
					icon.active = false
				else
					icon.texture = WEAKNESS_ICONS[t + 1]
					icon.active = true
					if names ~= "" then names = names .. ", " end
					names = names .. i18n.get(WEAKNESS_NAMES[t + 1])
				end
			end
			local val = row:find("val")
			val.x = 5 + 15 * #types
			val.hardtext = tostring(p) .. "%"
			row:find("tt").tooltip = names
			row.active = true
		end
	end
	rows.active = #percents > 0
end

-- Classic+: the skill progress and target weaknesses windows look like the target window (transparent frame, see reset.xml set_transparent)
function game:transparentWindowShown(win, var)
	setDbProp("UI:VARIABLES:ISACTIVE:" .. var, 1)
	runAH(nil, "set_transparent", "ui:interface:" .. win)
end
