// Ryzom - MMORPG Framework <http://dev.ryzom.com/projects/ryzom/>
// Copyright (C) 2010-2019  Winch Gate Property Limited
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


#ifndef CL_GROUP_SPIRE_MAP_H
#define CL_GROUP_SPIRE_MAP_H

#include "nel/misc/vector_2f.h"
#include "nel/misc/geom_ext.h"
#include "nel/misc/triangle.h"
#include "nel/misc/quad.h"
#include "nel/gui/interface_group.h"
#include "nel/3d/u_material.h"
#include "../client_sheets/world_sheet.h"

namespace NLGUI
{
	class CViewText;
}

namespace NL3D
{
	class UTextureMem;
	class UTextureFile;
}

/**
 * Classic+ Spires window: the map of the 39 faction spires (group type "spire_map").
 *
 * It shows the world map or the map of one land and draws the spires and the links between them with animated effects, all
 * with its own batches of quads (a few driver calls for the whole map). The state comes straight from CSpires (spires_window.h).
 * Everything is laid out on a square of 600 x 600 units, the picture of the world map, centred in the element and scaled to fit.
 *
 * Xml attributes: on_select / params_select (action handler run after the user selected a spire), on_map_change /
 * params_map_change (after the user changed the map).
 * Lua: map (string, "world" or a land: fyros, matis, tryker, zorai, nexus, route_gouffre, terre, sources, bagne; read/write),
 * selected (1-based index in the list of getSpires(), 0 for none; read/write), back() (to the world map).
 */
class CGroupSpireMap : public CInterfaceGroup
{
public:
	REFLECT_EXPORT_START(CGroupSpireMap, CInterfaceGroup)
		REFLECT_STRING("map", getMapName, setMapName);
		REFLECT_SINT32("selected", getSelected, setSelected);
		REFLECT_LUA_METHOD("back", luaBack);
	REFLECT_EXPORT_END

	CGroupSpireMap(const TCtorParam &param);
	virtual ~CGroupSpireMap() NL_OVERRIDE;

	virtual bool parse(xmlNodePtr cur, CInterfaceGroup *parentGroup) NL_OVERRIDE;
	virtual void draw() NL_OVERRIDE;
	virtual bool handleEvent(const NLGUI::CEventDescriptor &event) NL_OVERRIDE;
	virtual void setActive(bool state) NL_OVERRIDE;

	std::string getMapName() const;
	void setMapName(const std::string &name);
	sint32 getSelected() const { return _Selected + 1; }
	void setSelected(sint32 index);
	int luaBack(CLuaState &ls);

	/// The overlay of the map window (CGroupMap): one element without parent or parse, which draws the links, the spires and their
	/// names over a map that is already on the screen. setOverlay chooses the map (false: no spires on it), drawOverlay draws,
	/// left/top/right are the edges of the picture of overlayBounds() on the screen (interface units, y up).
	bool setOverlay(const SMap *map);
	void overlayBounds(NLMISC::CVector2f &northWest, NLMISC::CVector2f &southEast) const;
	bool overlaySpire(uint i, NLMISC::CVector2f &pos) const;	// where the spire is drawn (meters of that map), false when it is not
	struct SRect { float X, Y, W, H; };							// the lower left corner and the size
	void drawOverlay(const SRect &element, const SRect &clip, float left, float top, float right, bool pointerIn, const std::vector<SRect> &labels);

protected:		// CGroupSpireMark draws one symbol with the same code
	// a point of a curve: where it is, the direction across it and how far along it is (0 to 1)
	struct SPt
	{
		float X, Y, Nx, Ny, U;
	};

	// a point of a line to draw
	struct SPt3
	{
		float X, Y, U;
	};

	// a curve in the unzoomed picture
	struct SCurve
	{
		std::vector<SPt>	P;
		float				L;
	};

	// a link between two spires shown, or from one to a spire of another land (a stub)
	struct SLink
	{
		uint		A, B;
		bool		Stub;
		sint		Seed;
		SCurve		Curve;
	};

	struct SLand
	{
		std::string							Key;		// the map name: fyros, matis, ...
		const SMap							*Map;
		float								X0, Y0, X1, Y1;		// bounds of the map (meters)
		float								Box[4];		// left, top, width, height on the world picture
		std::string							Title;
		std::vector<NLMISC::CVector2f>		Zone;		// click zone on the world picture
		std::vector<NLMISC::CVector2f>		Tris;		// the zone as triangles (three points each) on the world picture
		NLMISC::CVector2f					Center;
		SLand() : Map(NULL), X0(0), Y0(0), X1(1), Y1(1), Center(0.f, 0.f) { Box[0] = Box[1] = Box[2] = Box[3] = 0; }
	};

	// state of a spire for the drawing
	struct SState
	{
		enum { Later, Shut, Build, Open, On };
		sint		S;
		sint		Own;	// 0, 1 Kami, 2 Karavan
		float		K, R, Goal;
		bool		Hot;
	};

	struct SText
	{
		float			X, Y, Size;
		bool			Bold;
		bool			Fit;		// moved sideways so that it is not cut at the edge of the map
		NLMISC::CRGBA	Color;
		std::string		Text;
	};

	struct SLogo
	{
		float		X, Y, R;
		sint		Side;
	};

	// the three batches of quads, drawn in this order when there is a need
	enum TBatch { Nor = 0, Add, Top, NbBatches };

	// setup
	void createAssets();
	void releaseAssets();
	void unloadMapTexture();
	bool loadMapTexture(const SMap *map);
	void buildLands();
	void buildView();
	NL3D::UTextureMem *fogTexture(NLMISC::CUV &topLeft, NLMISC::CUV &bottomRight);
	void buildCurve(SCurve &c, float px, float py, float qx, float qy, float k) const;
	float chooseBend(uint a, uint b) const;
	void setView(sint view, bool byUser);
	void refreshStrings(uint32 fontPx);
	bool readStates();
	void fireAction(IActionHandler *ah, const std::string &params);

	// geometry
	void layout();
	void toScreen(float x, float y, float &sx, float &sy) const;
	float zoomX(float x) const { return x * _Zoom + _PanX; }
	float zoomY(float y) const { return y * _Zoom + _PanY; }
	void holdPan();
	sint hitSpire(float mx, float my) const;
	sint hitLand(float mx, float my) const;
	bool mouseToPicture(sint32 x, sint32 y, float &px, float &py) const;
	bool shown(uint i) const;

	// emitting
	void quad(sint batch, const float *xs, const float *ys, float u0, float v0, float u1, float v1, NLMISC::CRGBA c0, NLMISC::CRGBA c1, NLMISC::CRGBA c2, NLMISC::CRGBA c3);
	void glow(sint batch, float x, float y, float r, const NLMISC::CRGBA &col, float a);
	void disc(sint batch, float x, float y, float r, const NLMISC::CRGBA &col, float a);
	void ribbon(sint batch, const std::vector<SPt3> &pts, float w, const NLMISC::CRGBA &col, float a, bool fade);
	void arc(sint batch, float cx, float cy, float r, float a0, float a1, float w, const NLMISC::CRGBA &col, float a);
	void flushBatch(sint batch, NL3D::UMaterial &mat);
	void text(const std::string &s, float x, float y, float size, bool bold, const NLMISC::CRGBA &col, bool fit = false);
	void drawTexts();
	void drawLogos();

	// effects, on the curve _Cv
	void loadCurve(const SCurve &c, bool flip, std::vector<SPt> &dest);
	const SPt &at(float u) const;
	template<class F> void path(float a, float b, F offset);
	void kami(double t, float a, float b, float A, float seed);
	void kara(double t, float a, float b, float A, float seed);
	void motes(double t, float a, float b, float A, float seed);
	void drawLink(const SLink &link, double t, bool act);
	void drawMark(uint i, float x, float y, float r, double t, float seed);
	float						nameSize() const;
	void drawNames(float R);
	void drawSpires(double t, float R);

	// the map
	CWorldSheet					*_WorldSheet;
	const SMap					*_WorldMap;
	std::vector<SLand>			_Lands;
	sint						_LandOf[40];		// land of each spire, -1 when it has none
	float						_WorldX[40], _WorldY[40];	// place of each spire on the world picture
	bool						_Built;
	sint						_View;				// -1 world, else the index in _Lands
	std::string					_ViewName;
	sint						_Selected;			// 0-based, -1 none
	float						_Zoom, _PanX, _PanY;

	// the view
	float						_BaseX[40], _BaseY[40];
	std::vector<SLink>			_Links;
	NL3D::UTextureFile			*_MapTF;
	bool						_MapFailed;
	float						_URatio, _VRatio;
	float						_FitBox[4];
	bool						_Overlay;			// drawn over the map window: no picture of its own
	float						_VisL, _VisT, _VisR, _VisB;	// the part of the picture that is visible: the names stay in it
	float						_NamesZoom;			// from this zoom on the world map shows the names of the closed spires too
	std::vector<SRect>			_Labels;			// what the names keep clear of besides the spires (units of the picture, y down)

	// layout in the element
	float						_Sc;				// interface units per unit of the picture
	float						_OriginX, _OriginY;	// top left corner of the picture (interface units, y up)
	float						_ScaleUI;
	uint32						_ScreenW, _ScreenH;
	float						_Alpha;

	// the user
	sint						_Hover, _HoverLand;
	bool						_Dragging, _Moved;
	float						_DownX, _DownY, _DownPanX, _DownPanY;

	// the state of the spires
	SState						_State[40];

	// strings
	std::string					_Titles[40];
	NLMISC::TTime				_StringsStamp;
	float						_NameW[40];
	uint32						_NameFont;

	// drawing
	NL3D::UTextureMem			*_Atlas;
	NL3D::UMaterial				_MatNor, _MatAdd, _MatMap, _MatFog;
	bool						_HasLogos;		// holds the shared logo pictures
	std::vector<NLMISC::CQuadColorUV>		_Quads[NbBatches];
	std::vector<NLMISC::CTriangleColorUV>	_TrisOut;
	std::vector<SPt>			_Cur, _CurFlip;
	float						_CurL;
	const std::vector<SPt>		*_Cv;
	float						_CvL;
	std::vector<SPt3>			_Pts;
	std::vector<SText>			_Texts;
	std::vector<SLogo>			_Logos;
	std::vector<uint>			_Order;
	bool						_Fade;

	// xml
	IActionHandler				*_AHOnSelect;
	std::string					_AHOnSelectParams;
	IActionHandler				*_AHOnMapChange;
	std::string					_AHOnMapChangeParams;
};

/**
 * Classic+ Spires window: the symbol of one spire as the map draws it (group type "spire_mark"), for the window of a spire and the
 * legend. The lights reach over the edges of the element, which is laid out for the symbol itself.
 * Xml attributes and lua properties: spire (1-based index in the list of getSpires(), 0 for none), or for the legend state: later,
 * closed, open, building, kami, karavan or contested.
 */
class CGroupSpireMark : public CGroupSpireMap
{
public:
	REFLECT_EXPORT_START(CGroupSpireMark, CGroupSpireMap)
		REFLECT_SINT32("spire", getSpire, setSpire);
		REFLECT_STRING("state", getStateName, setStateName);
	REFLECT_EXPORT_END

	CGroupSpireMark(const TCtorParam &param);

	virtual bool parse(xmlNodePtr cur, CInterfaceGroup *parentGroup) NL_OVERRIDE;
	virtual void draw() NL_OVERRIDE;
	virtual bool handleEvent(const NLGUI::CEventDescriptor &/* event */) NL_OVERRIDE { return false; }

	sint32 getSpire() const { return _Spire; }
	void setSpire(sint32 spire) { _Spire = spire; }
	std::string getStateName() const { return _StateName; }
	void setStateName(const std::string &name) { _StateName = name; }

private:
	bool nameToState(SState &state) const;

	sint32			_Spire;
	std::string		_StateName;
};

/**
 * Classic+: the lights of the banner "a spire was raised" (group type "spire_banner_fx", spire_banner.h, the window "spire_banner" of
 * spires.xml). The window has two of them, layer="back" (behind the 3D plinth and spire: the shade, the glow of the ground) and
 * layer="front" (over them: the lights that stream in, the glowing edge of the growing spire, the flash, the beam, the ring, the embers).
 * The one of the back also advances the clock of the banner once a frame (CSpireBanner::tick) and places the other elements of the
 * window (the 3D scenes, the texts) from the screen size and the time. It never takes a click.
 */
class CGroupSpireBannerFx : public CGroupSpireMap
{
public:
	CGroupSpireBannerFx(const TCtorParam &param);

	virtual bool parse(xmlNodePtr cur, CInterfaceGroup *parentGroup) NL_OVERRIDE;
	virtual void checkCoords() NL_OVERRIDE;
	virtual void draw() NL_OVERRIDE;
	virtual bool handleEvent(const NLGUI::CEventDescriptor &/* event */) NL_OVERRIDE { return false; }

private:
	struct SGeom
	{
		float W, H, Cx;
		float SpireTop, SpireH, BaseY;		// the spire with its plinth on the screen (y down)
		float FrameTop, FrameH, FrameW, FrameX;	// the 3D frame
		float U;							// the width used for the sizes that follow it
		float S;							// scale of the sizes of the lights (screen height / 1027)
	};

	void geometry(SGeom &g) const;
	void layout(const SGeom &g, double t);
	void setup3D(const SGeom &g);
	void light3D(double t);
	void ellipse(sint batch, float x, float y, float rx, float ry, const NLMISC::CRGBA &col, float a);
	void ringOfLight(float x, float y, float r, float w, const NLMISC::CRGBA &col, float a);
	void drawBack(const SGeom &g, double t);
	void drawFront(const SGeom &g, double t);

	bool			_Front;
	uint			_Serial;
	float			_LastW, _LastH;
	bool			_FxStarted, _FxModels;
	CInterfaceGroup	*_Plinth, *_Reveal;
	NLGUI::CViewText *_Text[3];
};

#endif // CL_GROUP_SPIRE_MAP_H
