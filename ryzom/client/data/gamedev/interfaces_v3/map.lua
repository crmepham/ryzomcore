--
-- custom maps
--

if (game==nil) then
	game= {};
end

-- alternative textures for maps
game.mapTextures = {}
-- game.mapTextures["zorai_map.tga"] = "tryker_map.tga"

-- register alternative texture for map
function game:setAltMap(mapName, altMap)
	self.mapTextures[mapName] = altMap
end

-- remove alternative map texture
function game:removeAltMap(mapName)
	self.mapTextures[mapName] = nil
end

-- map = getUI("ui:interface:map:content:map_content:actual_map")
function game:onLoadMap(map)
	-- debugInfo("onLoadMap(id=".. map.id ..", texture=".. map.texture ..")");

	if map:isIsland() then
		return
	end

	-- Classic+: the real map (a render of the ground) when chosen and one exists for this map
	if getDbProp("UI:SAVE:MAP_REAL") ~= 0 and self.realMapTextures[map.texture] ~= nil then
		return self.realMapTextures[map.texture]
	end

	-- if alt view not enabled
	if getDbProp("UI:VARIABLES:SHOW_ALT_MAP") == 0 then
		return
	end

	local texture = map.texture
	if self.mapTextures[texture] ~= nil then
		-- debugInfo("-- using ".. self.mapTextures[texture] .." for " .. texture)
		return self.mapTextures[texture]
	end
end

-- register map overrride
-- game:setAltMap("fyros_map.tga", "fyros_map_sp.tga")

-- Classic+: real maps, renders of the ground cut to each map's rectangle (ryzom_modding_maps
-- tools/map_render/make_game_map.py), shown instead of the drawn map while UI:SAVE:MAP_REAL is set
game.realMapTextures = {}
for _, name in ipairs({ "fyros_map", "matis_map", "tryker_map", "zorai_map", "nexus_map", "newbieland_map",
		"pr_terre_map", "pr_route_gouffre_map", "pr_bagne_map", "pr_source_map" }) do
	game.realMapTextures[name .. ".tga"] = name .. "_real.tga"
end

-- the real map button of the map window
function game:toggleRealMap()
	setDbProp("UI:SAVE:MAP_REAL", 1 - getDbProp("UI:SAVE:MAP_REAL"))
	local map = getUI("ui:interface:map:content:map_content:actual_map")
	if map then
		map:reload()
	end
end

-- the mission givers button of the map window (the map shows or hides the markers by itself)
function game:toggleMissionGivers()
	setDbProp("UI:SAVE:MAP_GIVERS", 1 - getDbProp("UI:SAVE:MAP_GIVERS"))
end

-- the spires button of the map window (the map shows or hides the markers by itself)
function game:toggleMapSpires()
	setDbProp("UI:SAVE:MAP_SPIRES", 1 - getDbProp("UI:SAVE:MAP_SPIRES"))
end


