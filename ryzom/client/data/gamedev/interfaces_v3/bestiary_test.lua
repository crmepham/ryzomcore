-- Classic+ dev window bestiary_test (bestiary_test.xml): shows one creature of the world (the <creature> element of a scene3d)
-- with its skeleton, its body parts and its idle animation. Base of the future Bestiary window.

local BEST_ROOT = "ui:interface:bestiary_test"
local BEST_FOV_FACTOR = 0.0873   -- 2 * tan(fov / 2) of the camera (fov 5)
local BEST_TARGET_Z = -0.85      -- height of the point the camera looks at (target of the camera of the xml)

local function bestUI(path)
	return getUI(BEST_ROOT .. ":content:" .. path)
end

-- the camera and the position of the creature, so that it is centered and fills the view whatever its size
local function bestiaryFit()
	local beast = bestUI("scene:beast")
	local cam = bestUI("scene:cam")
	if beast == nil or cam == nil then return end
	if beast.bsize <= 0 then return end
	game.bestiaryFitVersion = beast.bver
	-- the camera looks along y: only the width (x) and the height (z) of the bones' box are seen; the skin goes beyond the bones
	local size = 2 * math.max(beast.bhx, beast.bhz)
	local d = math.max(1.5, math.min(300, size * 1.1 / BEST_FOV_FACTOR))
	cam.posy = -d
	-- the center of the bounding box goes on the point the camera looks at
	beast.posx = -beast.bcx
	beast.posy = -beast.bcy
	beast.posz = BEST_TARGET_Z - beast.bcz
end

-- opens the window on a creature sheet ("chdfa1.creature"); an empty or unknown sheet shows an empty view
function game:bestiaryTestShow(sheetName)
	local ui = getUI(BEST_ROOT)
	if ui == nil then return end
	local beast = bestUI("scene:beast")
	if beast == nil then return end
	if sheetName == nil then sheetName = "" end
	beast.sheet = sheetName
	local shown = beast.bsize > 0
	bestUI("scene").active = shown
	local none = bestUI("none")
	none.active = not shown
	none.hardtext = "No 3D view for this creature"
	bestUI("name").hardtext = sheetName
	if shown then bestiaryFit() end
	-- the creature measures itself again once drawn: refit then
	setOnDraw(ui, "game:bestiaryTestOnDraw()")
	ui.active = true
	setTopWindow(ui)
end

-- each frame while the window is open: refit when the creature has a new measure
function game:bestiaryTestOnDraw()
	local beast = bestUI("scene:beast")
	if beast ~= nil and beast.bver ~= game.bestiaryFitVersion then bestiaryFit() end
end
