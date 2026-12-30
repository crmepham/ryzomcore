// Ryzom - MMORPG Framework <http://dev.ryzom.com/projects/ryzom/>
// Copyright (C) 2010-2019  Winch Gate Property Limited
//
// This source file has been modified by the following contributors:
// Copyright (C) 2013  Laszlo KIS-ADAM (dfighter) <dfighter1985@gmail.com>
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU Affero General Public License as
// published by the Free Software Foundation, either version 3 of the
// License, or (at your option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU Affero General Public License for more details.
//
// You should have received a copy of the GNU Affero General Public License
// along with this program.  If not, see <http://www.gnu.org/licenses/>.




#ifndef CL_GROUP_MAP_CL
#define CL_GROUP_MAP_CL

#include "nel/misc/vector_2f.h"
#include "nel/misc/ucstring.h"
#include "nel/misc/quad.h"
#include "nel/misc/triangle.h"

#include "../client_sheets/world_sheet.h"

#include "nel/gui/interface_group.h"
#include "nel/gui/ctrl_button.h"
#include "nel/gui/view_bitmap.h"
#include "nel/gui/view_text.h"
#include "animal_position_state.h"
#include "../continent.h"
//


class CContinent;

namespace NLMISC
{
	class CCDBNodeLeaf;
}

namespace NLGUI
{
	class CCtrlQuad;
}

class CWorldSheet;
struct SMap;

namespace NL3D
{
	class UMaterial;
	class UDriver;
	class UTextureFile;
}


#define MISSIONS_DB_PATH "SERVER:MISSIONS"
#define GROUP_MISSIONS_DB_PATH "SERVER:GROUP:MISSIONS"
#define COMPASS_DB_PATH "SERVER:COMPASS"
//
const float RYZOM_MAP_MAX_SCALE = 8.f;

// Classic+: "52m" / "4m 10s" / "30s" / "1h 05m", the time left of the caravan and of the event notices
std::string caravanTimeText(sint32 seconds);


class CLandMarkOptions
{
public:
	std::string			LandMarkTexNormal;
	std::string			LandMarkTexOver;
	std::string			LandMarkTexPushed;
	NLMISC::CRGBA		ColorNormal;
	NLMISC::CRGBA		ColorOver;
	NLMISC::CRGBA		ColorPushed;
	std::string			LandMarkMenu;
public:
	CLandMarkOptions()
	{
		ColorNormal = ColorOver = ColorPushed = NLMISC::CRGBA::White;
	}
};

/// Classic+: the entrance of an apartment of the player or of the hall of its guild, sent by the server (MAP_MARKS:SET)
struct CMapBuildingMark
{
	uint8		Type;		// 0 = apartment, 1 = guild hall
	sint32		X, Y;		// world position in millimeters
	std::string	Region;		// place name id of the region, "" if unknown
};
extern std::vector<CMapBuildingMark> MapBuildingMarks;
extern uint32 MapBuildingMarksGeneration; // changes each time MapBuildingMarks does

/// Classic+: a bot that has a mission the player could take now, sent by the server (MISSION:GIVERS_RESULT)
struct CMapGiverMark
{
	uint32		NameId;		// static string id: name of the bot
	uint16		Count;		// number of missions it offers to the player now
	sint32		X, Y;		// world position in millimeters
	bool		Rite;		// the mark is for the rites (encyclopedia) of the bot: Count of them, the first one is named by TitleId
	uint32		TitleId;	// string id of the title of the rite (0: none), Rite marks only
};
extern std::vector<CMapGiverMark> MapGiverMarks;
extern uint32 MapGiverMarksGeneration; // changes each time MapGiverMarks does

/**
 * Classic+: where to hunt the items a mission asks for (items looted from creatures).
 * Data: mission_loot_zones.bin, made by ryzom/tools/scripts/gen_mission_loot_zones.py: per item, the creatures
 * that drop it, per creature its level (the quality of what it drops, as the EGS does) and its spawn zones.
 * The nearest zones of the creatures able to drop the item at the quality asked are chosen for the mission selected
 * in the journal; the choice is only recomputed when the mission, its items or the 100 m cell of the player change.
 * Also the mission places: the TARGET entries of the selected mission that are the centre of a place of the file
 * (add_compass_place of the mission scripts) show the area of that place.
 */
class CMissionLootZones
{
public:
	struct CChosen
	{
		std::string					Continent;
		std::vector<NLMISC::CVector2f>	Pts;		// world coordinates
		NLMISC::CVector2f			Center;
		std::vector<NLMISC::CVector2f>	Tris;		// triangles of the fill, world coordinates
		bool						Deposit;	// zone of a forage deposit (green on the map), else of creatures
		CChosen() : Deposit(false) {}
	};
	/// an item of the mission that can be found in a zone under the pointer
	struct CItemHit
	{
		uint32		Sheet;
		bool		Deposit;		// forage deposit: the next two are valid
		uint16		MaxQuality;		// best quality a deposit zone here gives
		uint16		Mask;			// bit 0..3 spring..winter, 4..7 weather best..worst, 8 day, 9 night: when the zones here give it
		uint32		PlaceTitle;		// Sheet 0 = a mission place (area of a target of the mission): string id of its name
	};
	static CMissionLootZones &getInstance();
	/// the mission selection or its items may have changed (cheap)
	void markDirty() { _Dirty = true; }
	/// recompute the chosen zones if needed (loads the data file the first time it is needed)
	void update();
	/// changes each time the chosen zones change
	uint32 version() const { return _Version; }
	const std::vector<CChosen> &chosen() const { return _Chosen; }
	const NLMISC::CRGBA &color() const { return _Color; }
	/// DB path of the title of the mission the zones are for (empty if none)
	const std::string &titlePath() const { return _TitlePath; }
	/// the needed items that have a chosen zone containing this world position
	void itemsAt(const NLMISC::CVector2f &world, std::vector<CItemHit> &hits) const;
	/// the centre of the nearest chosen zone
	bool getNearest(NLMISC::CVector2f &pos) const;
	static bool continentMatches(const std::string &a, const std::string &b);

private:
	CMissionLootZones() : _Dirty(true), _Version(0), _CellX(0x7fffffff), _CellY(0x7fffffff), _Loaded(false), _Color(200, 50, 150, 255) {}
	void load();
	struct CZone
	{
		uint8			Continent;
		sint32			MinX, MinY, MaxX, MaxY;
		std::vector<NLMISC::CVector2f> Pts;
	};
	struct CCreature
	{
		uint16					Level;
		std::vector<uint32>		Zones;
	};
	bool						_Dirty;
	uint32						_Version;
	sint32						_CellX, _CellY;
	bool						_Loaded;
	std::vector<std::string>	_Continents;
	std::vector<CZone>			_Zones;
	std::vector<CCreature>		_Creatures;
	std::map<std::string, std::vector<uint16> > _Items;
	// forage deposits: a record = a zone that gives these materials up to a quality, at the times of the mask
	struct CDepRecord
	{
		uint32					Zone;
		uint16					MaxQuality;
		uint16					Mask;
	};
	std::map<std::string, uint16>	_DepItems;		// forage material sheet -> index
	std::vector<CDepRecord>		_DepRecords;
	std::vector<std::vector<uint32> > _DepByItem;	// per forage material, the records that give it
	// mission places (MLZ3): the area (a zone) of a place a mission step points at, found by the centre the server sends
	struct CPlace
	{
		uint32					Zone;
		sint32					X, Y;		// centre, millimetres (as SERVER:MISSIONS:i:TARGET:j:X/Y)
	};
	std::vector<CPlace>			_Places;
	std::vector<CChosen>		_Chosen;
	std::vector<uint32>			_ChosenIds;
	std::string					_TitlePath;
	std::vector<uint32>			_ItemSheets;
	std::vector<std::vector<uint32> > _ItemZoneIds;
	std::vector<uint8>			_ItemDeposit;		// per needed item: its zones are deposit zones (else creature zones)
	std::vector<std::vector<uint32> > _ItemZoneInfo;	// deposit zones: MaxQuality << 16 | Mask, parallel to _ItemZoneIds
	std::vector<uint32>			_ItemTitles;		// per group: string id of the name of the place (groups of sheet 0 = mission places)
	NLMISC::CRGBA				_Color;
};

/**
 * Classic+: the NPCs of the continents, for the search box of the map (by name or by job, in the language of the client).
 * Data: npc_index.bin, made by ryzom/tools/scripts/gen_npc_index.py: per NPC its continent, position, name and the key
 * of its title (translated here with the title words of the string manager). Loaded the first time it is searched.
 */
class CNpcIndex
{
public:
	struct CResult
	{
		NLMISC::CVector2f	Pos;
		ucstring			Title;	// "Name (Job)"
	};
	/// a merchant or trainer of a city
	struct CShop
	{
		NLMISC::CVector2f	Pos;
		std::string			Kind;	// "armor", "t_fight"... : the end of the name of its icon
		std::string			Title;	// "Name (Job)"
	};
	static CNpcIndex &getInstance();
	/// the NPCs of this continent (name of the world sheet, lower case) matching all the words (lower case), at most maxResults
	void search(const std::string &continent, const std::vector<ucstring> &words, uint maxResults, std::vector<CResult> &results);
	/// the merchants and trainers of this continent standing in the rectangle (world coordinates)
	void shops(const std::string &continent, float minX, float minY, float maxX, float maxY, std::vector<CShop> &results);

private:
	CNpcIndex() : _Loaded(false), _Ready(false) {}
	void load();
	void prepare();
	struct CEntry;
	std::string displayTitle(const CEntry &e) const;	// "Name (Job)"
	struct CEntry
	{
		uint8		Continent;
		uint16		Title;		// 0xffff: none
		sint32		X, Y;
		std::string	Name;
		ucstring	Lower;		// lower case "name job", set by prepare()
	};
	bool						_Loaded, _Ready;
	std::vector<std::string>	_Continents;
	std::vector<std::string>	_Titles;
	std::vector<CEntry>			_Npcs;
};

class CGroupSpireMap;

/**
 * Display of map and landmarks.
 *
 * There are several coordinate systems :
 *
 * - World coordinates : as usual
 * - Map coordinates : In the [0, 1] range. [0, 0] is the upper left of map, and [1, 1] is the lower right.
 *   the corners of the map in world coordinates are given by their zone names (in the continent sheet)
 * - Screen coordinates :  in pixels
 * - Window coordinates : the same as screen coordinate, but relative to that CInterfaceGroup
 *
 * \author Nicolas Vizerie
 * \author Nevrax France
 * \date 2003
 */

class CGroupMap : public CInterfaceGroup
{
public:
	// external element to be displayed on the map
	struct IDeco
	{
		/** called when the element is added to the map. If the deco is an interface element, it could
		  * add itself to this group child
		  */
		virtual void onAdd(CGroupMap &/* owner */) {}
		virtual void onRemove(CGroupMap &/* owner */) {}
		virtual void onPreRender(CGroupMap &/* owner */) {}
		/** Called when the map has been scrolled or scaled. The deco should update its pos here
		  *
		  */
		virtual void onUpdate(CGroupMap &/* owner */) {}
	};

	REFLECT_EXPORT_START(CGroupMap, CInterfaceGroup)
		REFLECT_STRING("continent", getContinentName, dummySet);
		REFLECT_STRING("texture", getMapTexture, dummySet);
		REFLECT_LUA_METHOD("isIsland", luaIsIsland);
		REFLECT_LUA_METHOD("reload", luaReload);
	REFLECT_EXPORT_END

	int luaReload(CLuaState &ls);
	int luaIsIsland(CLuaState &ls);

public:
	CGroupMap(const TCtorParam &param);
	virtual ~CGroupMap() NL_OVERRIDE;
	// Add a decoration to the map. The map will call the 'onAdd' method. When this object is destroyed, it will call the 'onRemove' method
	void addDeco(IDeco *deco);
	// Remove a decoration from the map. This will also call the 'onRemove' method. It is up to the owner to delete it.
	void removeDeco(IDeco *deco);

	virtual void setActive (bool state) NL_OVERRIDE;
	virtual void updateCoords() NL_OVERRIDE;
	virtual	void checkCoords() NL_OVERRIDE;
	virtual void draw () NL_OVERRIDE;
	virtual bool handleEvent (const NLGUI::CEventDescriptor &event) NL_OVERRIDE;
	virtual bool parse(xmlNodePtr cur, CInterfaceGroup * parentGroup) NL_OVERRIDE;
	virtual bool getCtrlsUnder (sint32 x, sint32 y, sint32 clipX, sint32 clipY, sint32 clipW, sint32 clipH, std::vector<CCtrlBase*> &vICL) NL_OVERRIDE;

	// Name of the map as filled in the ryzom.world file
	void setMap(const std::string &mapName);
	void setMap(SMap *map);

	// return current continent
	std::string getContinentName() const;
	// return currently displayed map texture
	std::string getMapTexture() const;

	// reload current map texture
	void reload();

	// pan the map of the given number of pixels
	void pan(sint32 dx, sint32 dy);

	// center the map on the player
	void centerOnPlayer();
	// center current map on world coords (if not out of map bounds)
	void centerOnWorldPos(const NLMISC::CVector2f &worldPos);
	/// Classic+: the same at the next update, for a map or a scale that has just been set (what it is centred with is not up to date before)
	void				centerOnWorldPosLater(const NLMISC::CVector2f &worldPos) { m_CenterPending = true; m_CenterPos = worldPos; }

	void setPlayerPos(const NLMISC::CVector2f &p) { _PlayerPos = p; }
	NLMISC::CVector2f getPlayerPos() const { return _PlayerPos; }
	// test if player is currently panning the map
	bool isPanning() const { return _Panning; }
	/** Change the scale. It will be clipped to the max possible value
	  * The center of the scale transformation must be given in the map coordinates.
	  */
	void				setScale(float newScale, const NLMISC::CVector2f &center);
	/** Change the scale. It will be clipped to the max possible value
	  * The center of the scale is the center of current window
	  */
	void				setScale(float newScale);
	//
	float				getScale() const { return _UserScale; }
	/// add a user landmark (returns a pointer on its button).Coordinate are in the current map (not world coordinates)
	CCtrlButton			*addUserLandMark(const NLMISC::CVector2f &pos, const ucstring &title, const CUserLandMark::EUserLandMarkType lmType);
	/// return current continent landmark by its index and type
	CCtrlButton*		getLandmarkCtrl(const std::string &lmType, uint lmIndex) const;
	// remove a user landmark from a pointer on its button
	void				removeUserLandMark(CCtrlButton *button);
	// update a user landmark from a pointer on its button
	void				updateUserLandMark(CCtrlButton *button, const ucstring &newName, const CUserLandMark::EUserLandMarkType lmType);
	// get a user landmark from a pointer on its button
	CUserLandMark			getUserLandMark(CCtrlButton *button) const;
	// get pos on the map of the last right click (in map coords)
	NLMISC::CVector2f		getRightClickLastPos() const { return _RightClickLastPos; }
	// get number of user landmarks
	uint				getNumUserLandMarks() const;
	// get the LandMarksOptions for a given landmark index
	CLandMarkOptions		getUserLandMarkOptions(uint32 lmindex) const;
	// target the given landmark
	void				targetLandmark(CCtrlButton *lm);
	void				targetLandmarkResult(uint32 index);
	// center the map on a world position (on the smallest map of the continent that holds it) and set the compass there
	void				showWorldPos(const std::string &name, const NLMISC::CVector2f &pos);
	// search matching landmark and target it. return true if landmark was targeted
	bool				targetLandmarkByName(const ucstring &search, bool startsWith) const;
	// get the world position of a landmark or return vector Null if not found
	void				getLandmarkPosition(const CCtrlButton *lm, NLMISC::CVector2f &worldPos);

	//Remove and re-create UserLandMarks
	void updateUserLandMarks();

	// set landmarks visibility based text query
	void setLandmarkFilter(const std::string &s);

	// set the selection axis pos & visibility
	void				setSelectionAxis(bool active, const NLMISC::CVector2f &worldPos = NLMISC::CVector2f::Null);

	// convert a pos in world to a pos in the window, snapped to the best pixel (-> all elements jump to the next pixel at the same time when the map is panned,
	// avoiding annoying flickering)
	void worldToWindowSnapped(sint32 &px, sint32 &py, const NLMISC::CVector2f &src) const;
	void worldToWindow(NLMISC::CVector2f &dest, const NLMISC::CVector2f &src) const;
	void mapToWindowSnapped(sint32 &px, sint32 &py, const NLMISC::CVector2f &src) const;
	// convert a pos in world to a pos in the map (in the [0, 1] range)
	void worldToMap(NLMISC::CVector2f &dest, const NLMISC::CVector2f &src) const;
	// convert a pos in world to a pos in map (coords are in [0, 1] in the map)
	void mapToWorld(NLMISC::CVector2f &dest, const NLMISC::CVector2f &src) const;
	// convert a pos in window in a pos in screen
	void windowToScreen(sint32 &destX, sint32 &destY, sint32 srcX, sint32 srcY) const;
	// convert a pos in the map to a pos on screen
	void mapToScreen(sint32 &px, sint32 &py, const NLMISC::CVector2f &src) const;
	//
	// convert a pos in the map to a pos relative to the current window (int result)
	void mapToWindow(sint32 &px, sint32 &py, const NLMISC::CVector2f &src) const;
	void mapToWindow(NLMISC::CVector2f &dest, const NLMISC::CVector2f &src) const;
	// convert a pos on screen to a pos in map
	void screenToMap(NLMISC::CVector2f &dest, sint32 px, sint32 py) const;
	// convert a pos on window to a pos in map
	void windowToMap(NLMISC::CVector2f &dest, sint32 px, sint32 py) const;
	float getMeterPerPixel() const { return _MeterPerPixel; }

	//
	const NLMISC::CVector2f &getVisibleWorldMin() const { return _VisibleWorldMin; }
	const NLMISC::CVector2f &getVisibleWorldMax() const { return _VisibleWorldMax; }

	// compute pos of displayed map relative to this group (may be equal are smaller than this group extent
	// depending on the scale.
	void computeMapRectInsideGroup(sint32 &x, sint32 &y, sint32 &w, sint32 &h) const;


	// From CInterfaceElement : scale and offset must persist between virtual desktops
	virtual bool wantSerialConfig() const NL_OVERRIDE { return true; }
	// From CInterfaceElement
	virtual void serialConfig(NLMISC::IStream &f) NL_OVERRIDE;


	// Server set all valid respawn points
	void addRespawnPoints(const CRespawnPointsMsg &rpm);

	bool isInDeathMode() { return _MapMode == MapMode_Death; }

	sint32 getRespawnSelected() const;
	void setRespawnSelected(sint32 nSpawnPointIndex);

	SMap *getCurMap() { return _CurMap; }
	SMap *getParentMap(SMap *map);

	const NLMISC::CVector2f &getWorldOffset() const { return _WorldOffset; }


	bool isIsland() const { return _IsIsland; }
	// Classic+: the fog of the world map as one texture, brought up to date (the Spires window draws it too); NULL: no fog
	NL3D::UTextureMem *updateWorldFog(const CWorldSheet *worldSheet, const SMap *world);

	void updateClosestLandMarkMenu(const std::string &menu, const NLMISC::CVector2f &pos) const;

///////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
private:
		// A non rectangular button to click on zone of the map
		class CPolyButton : public CCtrlBase
		{
		public:
			CPolyButton();
			virtual bool handleEvent (const NLGUI::CEventDescriptor &event) NL_OVERRIDE;
			virtual void updateCoords() NL_OVERRIDE;
			virtual void draw () NL_OVERRIDE {}
			void drawPolyButton();
			bool build(const NLLIGO::CPrimZone &concavePoly, CGroupMap *pMap, const std::string &sID);
			bool contains(const NLMISC::CVector2f &pos);
		public:
			NLLIGO::CPrimZone Zone;
			NLLIGO::CPrimZone ZoneReal;
			std::vector<NLMISC::CPolygon2D> Polys;		// Vertices in map pos
			std::vector<NLMISC::CPolygon2D> PolysReal;	// Vertices in screen pos
			CGroupMap *Map;
			std::string ID;
			static NL3D::UMaterial LineMat;
		};
		typedef std::vector<CPolyButton*> TPolyButtonVect;
		// invisible control that only carries the tooltip of a spawn zone under the pointer
		class CLootZoneTip : public CCtrlBase
		{
		public:
			CLootZoneTip() : CCtrlBase(TCtorParam()) {}
			virtual void draw () NL_OVERRIDE {}
			virtual bool wantInstantContextHelp() const { return true; }
		};
		// a button representing a location on the map
		class CLandMarkButton : public CCtrlButton
		{
			public:
				NLMISC::CVector2f Pos;
				CContLandMark::TContLMType Type;
				bool					   HandleEvents;
				bool					   SearchMatch;
				bool					   Fogged;		// Classic+: under the map fog, hidden
			public:
				virtual bool handleEvent (const NLGUI::CEventDescriptor& event) NL_OVERRIDE
				{
					if (!HandleEvents) return false;
					return CCtrlButton::handleEvent(event);
				}
				virtual	bool		isCapturable() const NL_OVERRIDE
				{
					return HandleEvents;
				}
				virtual bool	wantInstantContextHelp() const { return true; }	// from CCtrlBase : avoid delay when the mouse is over
				CLandMarkButton(const TCtorParam &param)
					: CCtrlButton(param)
				{
					Type = CContLandMark::Unknown;
					Pos.set(0.f, 0.f);
					HandleEvents = true;
					SearchMatch = false;
					Fogged = false;
				}
		};
		typedef std::vector<CLandMarkButton*> TLandMarkButtonVect;

		// Text in the map
		class CLandMarkText : public CViewText
		{
			public:
				NLMISC::CVector2f Pos;
				CContLandMark::TContLMType Type;
				bool SearchMatch;
				bool Fogged;		// Classic+: under the map fog, hidden
				sint32 OffsetY;		// Classic+: not 0 for the line under a region name (its levels)

				CLandMarkText(const TCtorParam &param)
					: CViewText(param)
				{
					Type = CContLandMark::Unknown;
					Pos.set(0.f, 0.f);
					SearchMatch = false;
					Fogged = false;
					OffsetY = 0;
				}
		};
		typedef std::vector<CLandMarkText*> TLandMarkTextVect;

		float getActualMaxScale() const;
private:

	///////////////////////
	// MULTIMAP HANDLING //
	///////////////////////

		// Logical information to display the map
		CWorldSheet			*_WorldSheet;
		SMap				*_CurMap;
		CContinent			*_CurContinent;	// the last continent for which the map was displayed (can be NULL if world)
		NLMISC::CVector2f	_MapMinCorner; // In world coordinates
		NLMISC::CVector2f	_MapMaxCorner;
		std::string			_MapTexture; // currently displayed map texture

		bool				_IsIsland;  // true if current map is an island (island bitmap need not to be raised to the next
									  // power of 2

		TPolyButtonVect		_PolyButtons;

	//////////////////////////////
	// MAP & PLAYER POS TEXTURE //
	//////////////////////////////

		std::string			_PlayerPosTexName;
		// min height of the window
		sint32				_MinH;
		//sint32			_MinW;
		// offset of the map view (offset is in uv coords)
		NLMISC::CVector2f	_Offset;
		float				_UserScale;			// user wanted scale
		float				_Scale;				// actual scale for drawing
		float				_ScaleMax;
		float				_ScaleMaxR2;
		float				_MeterPerPixel;
		uint32				_LMFogGeneration;	// Classic+: fog state the continent landmarks were hidden for
		//
		float				_WorldToMapDeltaX;
		float				_WorldToMapDeltaY;
		//
		NLMISC::CVector2f   _VisibleWorldMin;
		NLMISC::CVector2f   _VisibleWorldMax;
		// continent map material
		NL3D::UMaterial		_MapMaterial;
		// continent map texture
		NL3D::UTextureFile	*_MapTF;
		// player pos map material
		NL3D::UMaterial		_PlayerPosMaterial;
		// Classic+: fog of war overlay material for the world map
		NL3D::UMaterial		_FogMaterial;
		// Classic+: the fog of the whole world map, composited on the CPU from the fog of the continents
		NL3D::UTextureMem	*_WorldFogTx;
		std::vector<uint32>	_WorldFogSig;			// what the composite was built from (continent textures and their revisions)
		NLMISC::TTime		_WorldFogLastBuild;
		// player pos map texture
		NL3D::UTextureFile	*_PlayerPosTF;
		NL3D::UMaterial		_FrustumMaterial;
		// Classic+: outlines of the zones of the creatures dropping the items of the selected mission
		NL3D::UMaterial		_LootZoneMaterial;
		uint32				_LootZonesVersion;
		std::vector<NLMISC::CVector2f>	_LootZonesBMin, _LootZonesBMax;	// bounding boxes of the contours, screen
		CLootZoneTip		*_LootZoneTip;		// follows the pointer over a zone, gives its tooltip
		sint32				_LootZoneTipX, _LootZoneTipY;
		std::vector<std::vector<NLMISC::CVector2f> >	_LootZonesScreen;
		std::vector<std::vector<NLMISC::CVector2f> >	_LootZonesTrisScreen;
		// geometry of the outlines and of the fill, built when the map view changes, drawn with two calls
		std::vector<NLMISC::CQuadColorUV>		_LootZoneQuads;
		std::vector<NLMISC::CTriangleColorUV>	_LootZoneFill;
		std::vector<uint32>	_LootZoneTipKey, _LootZoneTipScratch;	// what the tooltip text was built for	// screen coordinates, updated with the map view

		// continent map dimensions
		uint32				_MapTexW;			// map texture width in pixels
		uint32				_MapTexH;			// map texture height in pixels
		uint32				_PlayerPosTexW;		// playerpos texture width in pixels
		uint32				_PlayerPosTexH;		// playerpos texture height in pixels
		float				_URatio;			// == _MapTexW / nextPowerOf2(_MapTexW)
		float				_VRatio;			// == _MapTexH / nextPowerOf2(_MapTexH)
		bool				_MapLoadFailure;	// load failure for the map
		bool				_PlayerPosLoadFailure; // load failure for the player pos sprite

		NLMISC::CVector2f	_PlayerPos;			// player pos ranging from 0.f to 1.f in the map
		NLMISC::CVector2f	_OldPlayerPos;		// old player pos in world

		// position of map relative to its parent. Maybe 0 unless the map is centred
		sint32				_MapX;
		sint32				_MapY;
		sint32				_MapW;
		sint32				_MapH;

		NLMISC::CRGBA		_FrustumViewColor;
		NLMISC::CRGBA		_FrustumViewColorOver;
		float				_FrustumOverBlendFactor;
		uint				_FrustumViewBlendTimeInMs;

		// selection axis
		CViewBitmap			*_SelectionAxisH;
		CViewBitmap			*_SelectionAxisV;



	////////////
	// EVENTS //
	////////////

		NLMISC::CVector2f	_RightClickLastPos;
		bool				_Panning;					// does the user currently 'pan' the map ?
		bool				_HasMoved;
		sint64				_PanStartDateInMs;
		sint64				_DeltaTimeBeforePanInMs;
		uint				_DeltaPosBeforePan;
		// Panning
		sint32				_StartXForPaning;			// start pos for panning (in map)
		sint32				_StartYForPaning;
		NLMISC::CVector2f	_StartWorldOffsetForPaning;	// World Offset Panning
		NLMISC::CVector2f	_WorldOffset;

	///////////////
	// LANDMARKS //
	///////////////

		// landmarks of continent
		TLandMarkButtonVect	_ContinentLM;
		TLandMarkTextVect	_ContinentText;
		// landmarks from user
		TLandMarkButtonVect	_UserLM;
		// landmarks for mission (one for each db entry)
		TLandMarkButtonVect	_MissionLM;
		// name of the target (npc) beside each mission landmark, only when its text has arrived
		TLandMarkTextVect	_MissionLMText;
		// landmark for target
		CLandMarkButton		*_TargetLM;
		// landmark for home (user flat)
		CLandMarkButton		*_HomeLM;
		// landmark for animals
		TLandMarkButtonVect	_AnimalLM;
		// landmark for teammates
		TLandMarkButtonVect	_TeammateLM;
		// Classic+: landmark of the caravan (SERVER:CARAVAN:STATE / POS / END), hidden while there is no caravan
		CLandMarkButton		*_CaravanLM;
		NLMISC::CCDBNodeLeaf *_CaravanStateDB, *_CaravanPosDB, *_CaravanEndDB;
		sint32				_CaravanShownState;		// state the icon and the tooltip were set for (-1: none yet)
		std::string			_CaravanShownTime;		// time text the tooltip was set for
		// Classic+: landmarks of the event notices, one for each slot of SERVER:EVENT_NOTICE (event_notice.h)
		TLandMarkButtonVect	_NoticeLM;
		// landmarks for the apartments and the guild hall of the player (Classic+, one for each MapBuildingMarks entry)
		TLandMarkButtonVect	_BuildingLM;
		uint32				_BuildingMarksGeneration;
		// Classic+: bots that have a mission for the player (MapGiverMarks), their name (when its string arrived) and when the list was last asked
		TLandMarkButtonVect	_GiverLM;
		std::vector<std::string> _GiverNames;
		uint32				_GiverMarksGeneration;
		NLMISC::TTime		_GiverAskTime;
		uint				_GiverNamesPending;		// marks whose name string did not arrive yet
		bool				_GiverPosDirty;			// the marks must be placed again (new list, new name, other map)
		NLMISC::CVector2f	_GiverMapMin, _GiverMapMax; // corners of the map they were placed on
		NLMISC::CCDBNodeLeaf *_GiverToggleDB;		// UI:SAVE:MAP_GIVERS (the toggle button of the toolbar)
		bool				_GiverToggleShown;		// the mission givers were shown when the marks were last placed (rites always are)
		// Classic+: the faction spires (one for each spireDefs() entry, made when they are first shown), what stood there when each was
		// last placed (TSpireWorld) and the corners of the map they were placed on
		TLandMarkButtonVect	_SpireLM;
		std::vector<uint8>	_SpireWhat;
		NLMISC::CVector2f	_SpireMapMin, _SpireMapMax;
		NLMISC::CCDBNodeLeaf *_SpireToggleDB;		// UI:SAVE:MAP_SPIRES (the toggle button of the toolbar)
		bool				_SpiresShown;
		CGroupSpireMap		*_SpireOverlay;		// draws the links and the spires over the map; the buttons of _SpireLM are not visible
		NLMISC::TTime		_SpireAskTime;
		void drawSpireOverlay(sint32 clipX, sint32 clipY, sint32 clipW, sint32 clipH);
		// Classic+: the merchants and trainers, on the maps of the cities only (createCityMarks)
		TLandMarkButtonVect	_CityLM;
		std::vector<NLMISC::CVector2f> _CityShift;	// pixels each icon is moved by, so that they do not cover each other
		float				_CityPlacedW, _CityPlacedH;	// size of the map (pixels) _CityShift was computed for, 0: compute it
		CLandMarkOptions	_GiverLMOptions;
		CLandMarkOptions	_RiteLMOptions;			// the amber cube of the rites the player could take
		CLandMarkOptions	_ApartmentLMOptions;
		CLandMarkOptions	_GuildHallLMOptions;

		//
		CLandMarkOptions	_ContinentLMOptions;
		CLandMarkOptions	_MissionLMOptions;
		CLandMarkOptions	_UserLMOptions;
		CLandMarkOptions    _TargetLMOptions;
		CLandMarkOptions    _HomeLMOptions;
		CLandMarkOptions    _AnimalLMOptions;
		CLandMarkOptions    _AnimalStableLMOptions;
		CLandMarkOptions    _AnimalDeadLMOptions;
		CLandMarkOptions    _CaravanLMOptions;
		CLandMarkOptions    _CaravanCampLMOptions;
		CLandMarkOptions    _TeammateLMOptions;

		//
		// last texts id for missions targets
		std::vector<sint32> _MissionTargetTextIDs;
		// have the texts been received for mission targets ?
		std::vector<bool>	_MissionTargetTextReceived;
		// ptr on db leaf for coordinates of special landmarks
		NLMISC::CCDBNodeLeaf		*_TargetPos;
		NLMISC::CCDBNodeLeaf		*_HomePos;
		// Animals State for landMarks
		std::vector<NLMISC::CSmartPtr<CAnimalPositionState> >	_AnimalPosStates;
		// Teammate State for landMarks
		std::vector<NLMISC::CSmartPtr<CTeammatePositionState> >	_TeammatePosStates;
		// Mission State for landMarks
		std::vector<NLMISC::CSmartPtr<CNamedEntityPositionState> >	_MissionPosStates;
		std::vector<NLMISC::CCDBNodeLeaf *>					_MissionNextTargetY;	// NEXT_TARGET:Y of the missions (personal and group, interleaved)

		// ui id  of compass for targetting
		std::string		_CompassId;

		// user decorations
		typedef std::set<IDeco *> TDecos;
		TDecos _Decos;

		// filter keywords
		std::vector<ucstring> _LandmarkFilter;
		struct SMatchedLandmark
		{
			SMatchedLandmark(const NLMISC::CVector2f pos, const ucstring &title, CLandMarkOptions opts)
				: Pos(pos), Title(title), Options(opts)
			{}
			NLMISC::CVector2f Pos;
			ucstring Title;

			CLandMarkOptions Options;
		};
		std::vector<SMatchedLandmark> _MatchedLandmarks;
		// clang-format off
		// a search result picked on another map of the continent, shown from checkCoords: switching the map rebuilds
		// the result list, and the button of the click with it
		SMap				*m_SearchTargetMap;
	// Classic+: centerOnWorldPosLater()
	bool m_CenterPending;
	NLMISC::CVector2f m_CenterPos;
		NLMISC::CVector2f	m_SearchTargetPos;
		std::string			m_SearchTargetName;
		// following the player between region and city maps: the map last chosen for the player's position (the
		// map is only switched while it is still the one shown), the pending choice and when it was first seen
		SMap				*m_AutoMap;
		SMap				*m_AutoCandidate;
		NLMISC::TTime		m_AutoCandidateSince;
		CContinent			*m_AutoContinent; // continent of the last check: a change resets the map, so following resumes
		bool				m_AutoSyncPending; // set when the window opens: switch at once, no delay
		// the zoom of each map when the player walked off it, put back when walking onto it again
		std::map<std::string, float> m_AutoMapScale;
		// clang-format on

	//////////////////////
	// Respawn handling //
	// //////////////// //

		enum TMapMode
		{
			MapMode_Normal = 0,
			MapMode_Death,
			MapMode_SpawnSquad
		};

		TMapMode			_MapMode;
		CLandMarkOptions	_RespawnLMOptions;
		// landmark for respawn
		TLandMarkButtonVect	_RespawnLM;
		sint32				_RespawnSelected;
		CViewBitmap			*_RespawnSelectedBitmap;
		std::string			_RespawnButton;
		// Positions are coming from server
		std::vector<CRespawnPointsMsg::SRespawnPoint> _RespawnPos;
		bool			_RespawnPosReseted;
		CCtrlQuad			*_FrustumView; // frustum on map for R2 editor

	// r2 islands
	std::vector<SMap>	_Islands;

	// guard against recursive calls
	bool				_LuaLoadMapEntered;

private:
	void loadPlayerPos();
	void loadMap();
	void unloadMap();
	//
	void updateContinentInfo();
	void updateLootZones();
	void updateLootZoneHover(sint32 x, sint32 y);
	void setMissionLMText(uint k, const std::string &text);
	void drawLootZones();
	/** update a list of landmarks
	  * This update their position on the map depending on offset and scale
	  */
	void updateLandMarkList(TLandMarkButtonVect &lm);
	void updateLandMarkTextList(TLandMarkTextVect &lm);
	void updateMatchedLandmarks();
	// point the compass to a search result
	void showSearchTarget(const std::string &name, const NLMISC::CVector2f &pos);
	//
	void removeLandMarks(TLandMarkButtonVect &lm);
	/// Remove the user landmark buttons; closes the landmark name dialog first, it may be renaming one of them
	void removeUserLandMarks();
	/** create landmarks from the continent (and remove previous ones)
	  * this includes fixed and user landmarks
	  */
	void createContinentLandMarks();
	// Classic+: hide the continent landmarks and names that are still under the map fog
	void updateLandMarkFog();
	bool isAreaExplored(const NLMISC::CVector2f &mapPos, float radius) const;
	void createLMWidgets(const std::vector<CContLandMark> &lms);

	// add a landmark in a list
	void addLandMark(TLandMarkButtonVect &destList, const NLMISC::CVector2f &pos, const ucstring &title, const CLandMarkOptions &options);
	// Create a landmark button, but do not add it to this group
	CLandMarkButton *createLandMarkButton(const CLandMarkOptions &options);
	// update a landmark button
	void updateLandMarkButton(CLandMarkButton *lmb, const CLandMarkOptions &options);

	// Test title against landmark filter
	bool filterLandmark(const ucstring &title) const;
	bool filterLandmark(const ucstring &title, const std::vector<ucstring> filter, bool startsWith = false) const;

	// return closest landmark which matches (case insensitive) search string
	// center position must be in world coordindates
	CLandMarkButton* findClosestLandmark(const NLMISC::CVector2f &center, const ucstring &search, bool startsWith, const TLandMarkButtonVect &landmarks, float &closest) const;
	CLandMarkText* findClosestLandmark(const NLMISC::CVector2f &center, const ucstring &search, bool startsWith, const TLandMarkTextVect &landmarks, float &closest) const;

	// update the scale depending on the window size and the user scale
	void updateScale();

	// compute real scale from user scale (this takes in account the size of the window)
	float computeRealScaleFromUserScale(float userScale) const;

	// compute the user scale needed to reach the given real scale on screen (this takes in account the size of the window)
	float computeUserScaleFromRealScale(float realScale) const;

	// eval map offset from its parent depending on scale
	void evalMapOffset(float userScale, float &scale, sint32 &x, sint32 &y) const;

	// compute _Offset from the _WorldOffset. Then clamp so that region outside the map can't be seen
	void computeOffsets(const NLMISC::CVector2f &centerPos);
	void computeOffsets();

	void updatePlayerPos();
	void followPlayerMap(const NLMISC::CVector &worldPos);
	// clamp offsets & change window size if necessary
	//void fitWindow();
	//
	void updateButtonPos(CLandMarkButton &dest) const;
	// Update a landmark position from position given from the db as two int32's (before they're divided by 1000)
	void updateLMPosFromDBPos(CLandMarkButton *dest, sint32 x, sint32 y);
	// Classic+: create / move the landmarks of the apartments and of the guild hall of the player (MapBuildingMarks)
	void updateBuildingMarks();
	// Classic+: ask the server for the bots that have a mission for the player (when the map opens, then every 30 s) and
	// create / move / name their landmarks (MapGiverMarks)
	void updateGiverMarks();
	// Classic+: create / move the landmarks of the faction spires while their toggle button is on
	void updateSpireMarks();
	// the merchants and trainers of the map of a city: create their icons / place them
	void createCityMarks();
	void updateCityMarks();
	// Classic+: bounding box (world map coordinates) of a continent's click zone on the world map
	bool worldMapZoneBox(const std::string &zoneName, NLMISC::CVector2f &zmin, NLMISC::CVector2f &zmax) const;
	// Classic+: draw each continent's fog of war over its zone when the world map is shown
	void drawWorldMapFog(uint8 alpha);
	// Classic+: place the caravan landmark (SERVER:CARAVAN:*): its icon (travelling / camped) and its tooltip with the time left
	void updateCaravanMark();
	/// Classic+: place the icons of the event notices (for the caravan that walks in: its next camp)
	void updateNoticeMarks();
	// Classic+: a position on a continent to the same place in that continent's click zone of the world map; false if it is on none
	bool caravanToWorldMap(NLMISC::CVector2f &pos) const;
	// compute uv rect for current map (not including cropping)
	void computeUVRect(float &minU, float &minV, float &maxU, float &maxV) const;

	void updateSelectionAxisSize();
	CViewBitmap *newSelectionAxis(NLMISC::CRGBA color);
	void computeFrustumQuad(NLMISC::CQuad &fruQuad) const;
};

#endif
