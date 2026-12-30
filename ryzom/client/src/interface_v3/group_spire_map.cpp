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


#include "stdpch.h"
#include "group_spire_map.h"
#include "group_map.h"
#include "interface_manager.h"
#include "../continent_manager.h"
#include "../continent.h"
#include "../spires_window.h"
#include "../spire_banner.h"
#include "interface_3d_scene.h"
#include "../string_manager_client.h"
#include "../sheet_manager.h"
#include "../global.h"
#include "game_share/spire_defs.h"

#include "nel/gui/action_handler.h"
#include "nel/gui/widget_manager.h"
#include "nel/gui/view_renderer.h"
#include "nel/gui/lua_ihm.h"
#include "nel/gui/view_text.h"
#include "nel/gui/group_container.h"
#include "nel/misc/path.h"
#include "nel/misc/bitmap.h"
#include "nel/misc/polygon.h"
#include "nel/misc/time_nl.h"
#include "nel/misc/i18n.h"
#include "nel/3d/u_driver.h"
#include "nel/3d/u_texture.h"
#include "nel/3d/u_text_context.h"

#include <algorithm>
#include <cmath>

using namespace NLMISC;
using namespace NL3D;
using namespace std;

extern CContinentManager ContinentMngr;

NLMISC_REGISTER_OBJECT(CViewBase, CGroupSpireMap, std::string, "spire_map");
NLMISC_REGISTER_OBJECT(CViewBase, CGroupSpireMark, std::string, "spire_mark");
NLMISC_REGISTER_OBJECT(CViewBase, CGroupSpireBannerFx, std::string, "spire_banner_fx");

// The map is laid out on a square picture of this size, like the world map picture
static const float Pic = 600.f;
static const float Tau = 6.28318530718f;
// how wide the links are drawn: the glow and the spread, and the fine lines (which must stay visible)
static const float LinkW = 1.f, LineW = 1.f;
// the same for the purple ones, whose spires both sleep
static const float SleepW = 1.f;

// where each land is on the world picture: left, top, width, height
struct SLandBox
{
	const char *Key;
	float L, T, W, H;
};
static const SLandBox LandBoxes[] =
{
	{ "fyros", 116.f, 17.f, 200.f, 143.f },
	{ "matis", 321.3f, 7.8f, 270.f, 323.7f },
	{ "tryker", 324.f, 349.f, 274.f, 239.f },
	{ "zorai", 6.f, 379.f, 242.f, 215.f },
	{ "nexus", 344.f, 233.f, 90.f, 106.f },
	{ "route_gouffre", 236.f, 161.f, 88.f, 337.f },
	{ "terre", 91.f, 206.f, 134.f, 127.f },
	{ "sources", 20.f, 295.f, 58.f, 72.f },
	{ "bagne", 354.f, 150.f, 54.f, 70.f }
};
static const uint NbLandBoxes = sizeof(LandBoxes) / sizeof(LandBoxes[0]);

// the picture of everything drawn here: a soft glow, a disc, the cross-section of a line and a white spot
static const float AtlasSize = 128.f;
static const float GlowU0 = 0.f, GlowV0 = 0.f, GlowU1 = 64.f / 128.f, GlowV1 = 64.f / 128.f;
static const float DiscU0 = 64.f / 128.f, DiscV0 = 0.f, DiscU1 = 1.f, DiscV1 = 64.f / 128.f;
static const float LineU = 32.f / 128.f, LineV0 = 64.5f / 128.f, LineV1 = 95.5f / 128.f;
static const float WhiteU = 96.f / 128.f, WhiteV = 112.f / 128.f;

// the links of each spire, as indices (from the table of spire_defs.h)
static const std::vector<uint> &spireLinks(uint i)
{
	static std::vector<uint> table[NbSpireDefs];
	static bool done = false;
	if (!done)
	{
		done = true;
		const SSpireDef *defs = spireDefs();
		for (uint a = 0; a < NbSpireDefs; ++a)
			for (uint k = 0; k < SSpireDef::MaxLinks && defs[a].Links[k] != NULL; ++k)
				for (uint b = 0; b < NbSpireDefs; ++b)
					if (strcmp(defs[b].Name, defs[a].Links[k]) == 0)
					{
						table[a].push_back(b);
						break;
					}
	}
	return table[i];
}

// a noise in 0..1 from a number
static float rnd(double n)
{
	const double s = sin(n * 127.1 + 31.7) * 43758.5453;
	return (float)(s - floor(s));
}

static float env(float u)
{
	return (float)pow(sin(3.14159265f * std::min(1.f, std::max(0.f, u))), 0.6);
}

static float clamp01(float v)
{
	return std::min(1.f, std::max(0.f, v));
}

static bool inPoly(float px, float py, const std::vector<CVector2f> &o)
{
	bool r = false;
	for (uint i = 0, j = (uint)o.size() - 1; i < o.size(); j = i++)
		if ((o[i].y > py) != (o[j].y > py) && px < (o[j].x - o[i].x) * (py - o[i].y) / (o[j].y - o[i].y) + o[i].x)
			r = !r;
	return r;
}

//============================================================================================================
// the logos of both sides (128 x 128, with mipmaps), shared by the map and the single symbols and kept as long as one of them is there
static UTextureFile *LogoTF[2] = { NULL, NULL };
static UMaterial LogoMat[2];		// Kami, Karavan; empty: not loaded
static uint LogoUsers = 0;

static void acquireLogos(bool &has)
{
	if (has || Driver == NULL)
		return;
	has = true;
	if (LogoUsers++ > 0)
		return;
	static const char *const logos[2] = { "spire_logo_kami.png", "spire_logo_karavan.png" };
	for (uint i = 0; i < 2; ++i)
	{
		const std::string fullName = CPath::lookup(logos[i], false, false);
		LogoTF[i] = fullName.empty() ? NULL : Driver->createTextureFile(fullName);
		if (LogoTF[i] == NULL)
		{
			nlwarning("Spires: can't load %s", logos[i]);
			continue;	// no material: flushBatch() skips it
		}
		LogoTF[i]->setWrapS(UTexture::Clamp);
		LogoTF[i]->setWrapT(UTexture::Clamp);
		LogoTF[i]->setFilterMode(UTexture::Linear, UTexture::LinearMipMapLinear);
		LogoMat[i] = Driver->createMaterial();
		UMaterial &m = LogoMat[i];
		if (m.empty())
			continue;
		m.initUnlit();
		m.setSrcBlend(UMaterial::srcalpha);
		m.setDstBlend(UMaterial::invsrcalpha);
		m.setBlend(true);
		m.setZFunc(UMaterial::always);
		m.setZWrite(false);
		m.setDoubleSided(true);
		m.setColor(CRGBA::White);
		m.setTexture(LogoTF[i]);
	}
}

static void releaseLogos(bool &has)
{
	if (!has)
		return;
	has = false;
	if (--LogoUsers > 0 || Driver == NULL)
		return;
	for (uint i = 0; i < 2; ++i)
	{
		if (!LogoMat[i].empty())
		{
			LogoMat[i].setTexture(0, NULL);
			Driver->deleteMaterial(LogoMat[i]);
		}
		if (LogoTF[i] != NULL)
			Driver->deleteTextureFile(LogoTF[i]);
		LogoTF[i] = NULL;
	}
}

//============================================================================================================
CGroupSpireMap::CGroupSpireMap(const TCtorParam &param)
: CInterfaceGroup(param)
{
	_WorldSheet = dynamic_cast<CWorldSheet *>(SheetMngr.get(CSheetId("ryzom.world")));
	_WorldMap = NULL;
	_Built = false;
	_View = -1;
	_ViewName = "world";
	_Selected = -1;
	_Zoom = 1.f;
	_PanX = _PanY = 0.f;
	_MapTF = NULL;
	_MapFailed = false;
	_URatio = _VRatio = 1.f;
	_Sc = 1.f;
	_OriginX = _OriginY = 0.f;
	_ScaleUI = 1.f;
	_ScreenW = _ScreenH = 1;
	_Alpha = 1.f;
	_Hover = _HoverLand = -1;
	_Dragging = _Moved = false;
	_DownX = _DownY = _DownPanX = _DownPanY = 0.f;
	_StringsStamp = -1;
	_NameFont = 0;
	_Atlas = NULL;
	_Cv = NULL;
	_CvL = 0.f;
	_Fade = false;
	_AHOnSelect = NULL;
	_AHOnMapChange = NULL;
	for (uint i = 0; i < 40; ++i)
	{
		_LandOf[i] = -1;
		_BaseX[i] = _BaseY[i] = _WorldX[i] = _WorldY[i] = 0.f;
		_NameW[i] = 0.f;
		_State[i].S = SState::Later;
		_State[i].Own = 0;
		_State[i].K = _State[i].R = _State[i].Goal = 0.f;
		_State[i].Hot = false;
	}
	_FitBox[0] = _FitBox[1] = 0.f;
	_FitBox[2] = _FitBox[3] = Pic;
	_Overlay = false;
	_VisL = _VisT = 0.f;
	_VisR = _VisB = Pic;
	_NamesZoom = 1.5f;
	_HasLogos = false;
}

//============================================================================================================
CGroupSpireMap::~CGroupSpireMap()
{
	releaseAssets();
}

//============================================================================================================
bool CGroupSpireMap::parse(xmlNodePtr cur, CInterfaceGroup *parentGroup)
{
	if (!CInterfaceGroup::parse(cur, parentGroup))
		return false;
	CAHManager::getInstance()->parseAH(cur, "on_select", "params_select", _AHOnSelect, _AHOnSelectParams);
	CAHManager::getInstance()->parseAH(cur, "on_map_change", "params_map_change", _AHOnMapChange, _AHOnMapChangeParams);
	createAssets();
	return true;
}

//============================================================================================================
void CGroupSpireMap::setActive(bool state)
{
	CInterfaceGroup::setActive(state);
	if (!state)
	{
		_Dragging = false;
		_Hover = _HoverLand = -1;
		// the map picture is only kept while the window is open
		unloadMapTexture();
	}
}

//============================================================================================================
void CGroupSpireMap::createAssets()
{
	if (Driver == NULL || _Atlas != NULL)
		return;
	_Atlas = Driver->createTextureMem((uint)AtlasSize, (uint)AtlasSize, CBitmap::RGBA);
	if (_Atlas == NULL)
		return;
	uint8 *d = _Atlas->getPointer();
	const sint n = (sint)AtlasSize;
	for (sint y = 0; y < n; ++y)
		for (sint x = 0; x < n; ++x)
		{
			float a = 1.f;
			if (y < 64)
			{
				// x < 64: the glow, else the disc
				const float dx = ((float)(x % 64) + 0.5f - 32.f) / 32.f, dy = ((float)y + 0.5f - 32.f) / 32.f;
				const float r = sqrt(dx * dx + dy * dy);
				if (x < 64)
					a = r >= 1.f ? 0.f : r < 0.25f ? 1.f - 0.45f * r / 0.25f : 0.55f * (1.f - (r - 0.25f) / 0.75f);
				else
					a = clamp01((1.f - r) * 16.f);
			}
			else if (y < 96)
			{
				// the line: full in the middle, soft towards its sides
				const float v = ((float)(y - 64) + 0.5f) / 32.f;
				const float e = fabs(2.f * v - 1.f);
				a = e <= 0.7f ? 1.f : (float)pow(cos((e - 0.7f) / 0.3f * 1.5707963f), 2.0);
			}
			uint8 *p = d + ((size_t)y * n + x) * 4;
			p[0] = p[1] = p[2] = 255;
			p[3] = (uint8)(clamp01(a) * 255.f + 0.5f);
		}
	_Atlas->setWrapS(UTexture::Clamp);
	_Atlas->setWrapT(UTexture::Clamp);
	_Atlas->setFilterMode(UTexture::Linear, UTexture::LinearMipMapOff);
	_Atlas->touch();

	UMaterial *mats[3] = { &_MatNor, &_MatAdd, &_MatMap };
	for (uint i = 0; i < 3; ++i)
	{
		UMaterial &m = *mats[i];
		m = Driver->createMaterial();
		if (m.empty())
			continue;
		m.initUnlit();
		m.setSrcBlend(UMaterial::srcalpha);
		m.setDstBlend(i == 1 ? UMaterial::one : UMaterial::invsrcalpha);
		m.setBlend(true);
		m.setZFunc(UMaterial::always);
		m.setZWrite(false);
		m.setDoubleSided(true);
		m.setColor(CRGBA::White);	// the colours are in the vertices
		if (i < 2)
			m.setTexture(_Atlas);
	}

	// the fog of war, as on the map window: the colour of the texture, opaque where its alpha is 0 (unexplored)
	_MatFog = Driver->createMaterial();
	if (!_MatFog.empty())
	{
		_MatFog.initUnlit();
		_MatFog.setSrcBlend(UMaterial::srcalpha);
		_MatFog.setDstBlend(UMaterial::invsrcalpha);
		_MatFog.setBlend(true);
		_MatFog.setZFunc(UMaterial::always);
		_MatFog.setZWrite(false);
		_MatFog.setDoubleSided(true);
		_MatFog.setColor(CRGBA::White);
		_MatFog.texEnvOpRGB(0, UMaterial::Replace);
		_MatFog.texEnvArg0RGB(0, UMaterial::Texture, UMaterial::SrcColor);
		_MatFog.texEnvOpAlpha(0, UMaterial::Modulate);
		_MatFog.texEnvArg0Alpha(0, UMaterial::Texture, UMaterial::InvSrcAlpha);
		_MatFog.texEnvArg1Alpha(0, UMaterial::Diffuse, UMaterial::SrcAlpha);
	}

	acquireLogos(_HasLogos);
}

//============================================================================================================
void CGroupSpireMap::releaseAssets()
{
	unloadMapTexture();
	releaseLogos(_HasLogos);
	if (Driver == NULL)
		return;
	UMaterial *mats[4] = { &_MatNor, &_MatAdd, &_MatMap, &_MatFog };
	for (uint i = 0; i < 4; ++i)
		if (!mats[i]->empty())
		{
			mats[i]->setTexture(0, NULL);
			Driver->deleteMaterial(*mats[i]);
		}
	if (_Atlas != NULL)
		Driver->deleteTextureMem(_Atlas);
	_Atlas = NULL;
}

//============================================================================================================
void CGroupSpireMap::unloadMapTexture()
{
	if (Driver == NULL)
		return;
	if (!_MatMap.empty())
		_MatMap.setTexture(0, NULL);
	if (_MapTF != NULL)
		Driver->deleteTextureFile(_MapTF);
	_MapTF = NULL;
}

//============================================================================================================
bool CGroupSpireMap::loadMapTexture(const SMap *map)
{
	if (map == NULL || Driver == NULL || _MatMap.empty())
		return false;
	const std::string fullName = CPath::lookup(map->BitmapName, false, false);
	if (fullName.empty())
	{
		nlwarning("Spires: can't find map %s", map->BitmapName.c_str());
		return false;
	}
	uint32 w = 0, h = 0;
	try
	{
		CBitmap::loadSize(fullName, w, h);
	}
	catch (const NLMISC::Exception &e)
	{
		nlwarning("Spires: %s", e.what());
		return false;
	}
	if (w == 0 || h == 0)
		return false;
	_MapTF = Driver->createTextureFile(fullName);
	if (_MapTF == NULL)
		return false;
	_MapTF->setWrapS(UTexture::Clamp);
	_MapTF->setWrapT(UTexture::Clamp);
	_MapTF->setEnlargeCanvasNonPOW2Tex(true);
	_URatio = (float)w / (float)raiseToNextPowerOf2(w);
	_VRatio = (float)h / (float)raiseToNextPowerOf2(h);
	_MatMap.setTexture(0, _MapTF);
	return true;
}

//============================================================================================================
// the lands, from the map descriptions of ryzom.world and the click zones of the world map
void CGroupSpireMap::buildLands()
{
	if (_WorldSheet == NULL || ContinentMngr.WorldMap.empty())
		return;
	const SMap *world = NULL;
	for (uint i = 0; i < _WorldSheet->Maps.size(); ++i)
		if (_WorldSheet->Maps[i].Name == "world")
			world = &_WorldSheet->Maps[i];
	if (world == NULL)
		return;
	_WorldMap = world;
	float wx0 = std::min(world->MinX, world->MaxX), wx1 = std::max(world->MinX, world->MaxX);
	float wy0 = std::min(world->MinY, world->MaxY), wy1 = std::max(world->MinY, world->MaxY);
	if (wx1 <= wx0 || wy1 <= wy0)
		return;

	_Lands.clear();
	for (uint c = 0; c < world->Children.size(); ++c)
	{
		const SMap::SChild &child = world->Children[c];
		const SMap *map = NULL;
		for (uint j = 0; j < _WorldSheet->Maps.size(); ++j)
			if (_WorldSheet->Maps[j].Name == child.Name)
				map = &_WorldSheet->Maps[j];
		if (map == NULL)
			continue;
		// the land: a map names its continent by the selection name (matis), whose continent has another name (lesfalaises)
		const std::string key = map->ContinentName;
		const SLandBox *box = NULL;
		for (uint j = 0; j < NbLandBoxes; ++j)
			if (key == LandBoxes[j].Key)
				box = &LandBoxes[j];
		if (box == NULL)
			continue;

		SLand land;
		land.Key = key;
		land.Map = map;
		land.X0 = std::min(map->MinX, map->MaxX);
		land.X1 = std::max(map->MinX, map->MaxX);
		land.Y0 = std::min(map->MinY, map->MaxY);
		land.Y1 = std::max(map->MinY, map->MaxY);
		if (land.X1 <= land.X0 || land.Y1 <= land.Y0)
			continue;
		land.Box[0] = box->L;
		land.Box[1] = box->T;
		land.Box[2] = box->W;
		land.Box[3] = box->H;
		const char *title = STRING_MANAGER::CStringManagerClient::getPlaceLocalizedName(child.ZoneName);
		land.Title = (title != NULL && title[0] != 0 && child.ZoneName != title) ? title : std::string();
		if (land.Title.empty())
		{
			title = STRING_MANAGER::CStringManagerClient::getPlaceLocalizedName("continent_" + key);
			land.Title = (title != NULL && title[0] != 0) ? title : key;
		}

		// the click zone, on the world picture
		for (uint k = 0; k < ContinentMngr.WorldMap.size(); ++k)
		{
			const CContLandMark &lm = ContinentMngr.WorldMap[k];
			if (lm.TitleTextID != child.ZoneName || lm.Zone.VPoints.size() < 3)
				continue;
			CPolygon poly;
			CVector2f sum(0.f, 0.f);
			for (uint p = 0; p < lm.Zone.VPoints.size(); ++p)
			{
				const CVector2f q(Pic * (lm.Zone.VPoints[p].x - wx0) / (wx1 - wx0), Pic * (wy1 - lm.Zone.VPoints[p].y) / (wy1 - wy0));
				land.Zone.push_back(q);
				sum += q;
				poly.Vertices.push_back(CVector(q.x, q.y, 0.f));
			}
			land.Center = sum / (float)land.Zone.size();
			std::list<CPolygon> pieces;
			CMatrix id;
			id.identity();
			if (poly.toConvexPolygons(pieces, id))
				for (std::list<CPolygon>::const_iterator it = pieces.begin(); it != pieces.end(); ++it)
					for (uint v = 2; v < it->Vertices.size(); ++v)
					{
						land.Tris.push_back(CVector2f(it->Vertices[0].x, it->Vertices[0].y));
						land.Tris.push_back(CVector2f(it->Vertices[v - 1].x, it->Vertices[v - 1].y));
						land.Tris.push_back(CVector2f(it->Vertices[v].x, it->Vertices[v].y));
					}
			break;
		}
		_Lands.push_back(land);
	}
	if (_Lands.empty())
		return;

	// the land and the place on the world picture of each spire
	const SSpireDef *defs = spireDefs();
	for (uint i = 0; i < NbSpireDefs; ++i)
	{
		_LandOf[i] = -1;
		for (uint l = 0; l < _Lands.size(); ++l)
			if (_Lands[l].Key == defs[i].Map)
			{
				_LandOf[i] = (sint)l;
				const SLand &land = _Lands[l];
				_WorldX[i] = land.Box[0] + land.Box[2] * (defs[i].X - land.X0) / (land.X1 - land.X0);
				_WorldY[i] = land.Box[1] + land.Box[3] * (land.Y1 - defs[i].Y) / (land.Y1 - land.Y0);
				break;
			}
		if (_LandOf[i] < 0)
			nlwarning("Spires: no map for the spire %s (%s)", defs[i].Name, defs[i].Map);
	}
	_Built = true;
	// a map asked for before the lands were known
	_View = -1;
	for (uint l = 0; l < _Lands.size(); ++l)
		if (_Lands[l].Key == _ViewName)
			_View = (sint)l;
	if (_View < 0)
		_ViewName = "world";
	buildView();
}

//============================================================================================================
bool CGroupSpireMap::shown(uint i) const
{
	return i < NbSpireDefs && _LandOf[i] >= 0 && (_View < 0 || _LandOf[i] == _View);
}

//============================================================================================================
// A curve from p to q: points with the direction across it and how far along they are
void CGroupSpireMap::buildCurve(SCurve &c, float px, float py, float qx, float qy, float k) const
{
	const float dx = qx - px, dy = qy - py;
	float L = sqrt(dx * dx + dy * dy);
	if (L < 1e-3f)
		L = 1.f;
	const sint n = std::max(8, std::min(70, (sint)floor(L / 6.f + 0.5f)));
	c.P.resize(n + 1);
	for (sint i = 0; i <= n; ++i)
	{
		const float u = (float)i / (float)n, m = 4.f * u * (1.f - u) * k;
		SPt &p = c.P[i];
		p.X = px + dx * u - dy * m;
		p.Y = py + dy * u + dx * m;
		p.Nx = -dy / L;
		p.Ny = dx / L;
		p.U = u;
	}
	c.L = L;
}

//============================================================================================================
// The bend of a link keeps it clear of the other spires
float CGroupSpireMap::chooseBend(uint a, uint b) const
{
	const float dx = _BaseX[b] - _BaseX[a], dy = _BaseY[b] - _BaseY[a];
	static const float ks[] = { 0.f, 0.07f, -0.07f, 0.14f, -0.14f, 0.22f, -0.22f, 0.3f, -0.3f };
	float best = 0.f, bestScore = 1e9f;
	for (uint ki = 0; ki < sizeof(ks) / sizeof(ks[0]); ++ki)
	{
		const float k = ks[ki];
		float v = fabs(k) * 14.f;
		for (sint i = 1; i < 40; ++i)
		{
			const float u = (float)i / 40.f, m = 4.f * u * (1.f - u) * k;
			const float x = _BaseX[a] + dx * u - dy * m, y = _BaseY[a] + dy * u + dx * m;
			for (uint z = 0; z < NbSpireDefs; ++z)
				if (z != a && z != b && shown(z))
				{
					const float ex = x - _BaseX[z], ey = y - _BaseY[z];
					if (sqrt(ex * ex + ey * ey) < 15.f)
						v += 8.f;
				}
			if (x < 5.f || x > Pic - 5.f || y < 5.f || y > Pic - 5.f)
				v += 30.f;
		}
		if (v < bestScore)
		{
			bestScore = v;
			best = k;
		}
	}
	return best;
}

//============================================================================================================
// everything that depends on the map shown: the picture, the places and the links
void CGroupSpireMap::buildView()
{
	_Links.clear();
	unloadMapTexture();
	_MapFailed = true;
	if (!_Built)
		return;
	const SSpireDef *defs = spireDefs();

	// the box of the map
	if (_View < 0)
	{
		_FitBox[0] = _FitBox[1] = 0.f;
		_FitBox[2] = _FitBox[3] = Pic;
	}
	else
	{
		const SLand &l = _Lands[_View];
		const float w = l.X1 - l.X0, h = l.Y1 - l.Y0, f = std::min(Pic / w, Pic / h);
		_FitBox[0] = (Pic - w * f) / 2.f;
		_FitBox[1] = (Pic - h * f) / 2.f;
		_FitBox[2] = w * f;
		_FitBox[3] = h * f;
	}

	// the places, kept clear of the border of the picture
	for (uint i = 0; i < NbSpireDefs; ++i)
	{
		if (_LandOf[i] < 0)
			continue;
		float x = _WorldX[i], y = _WorldY[i];
		if (_View >= 0 && _LandOf[i] == _View)
		{
			const SLand &l = _Lands[_View];
			x = _FitBox[0] + _FitBox[2] * (defs[i].X - l.X0) / (l.X1 - l.X0);
			y = _FitBox[1] + _FitBox[3] * (l.Y1 - defs[i].Y) / (l.Y1 - l.Y0);
		}
		_BaseX[i] = std::min(Pic - 18.f, std::max(18.f, x));
		_BaseY[i] = std::min(Pic - 18.f, std::max(18.f, y));
	}

	// the links
	sint seed = 0;
	for (uint a = 0; a < NbSpireDefs; ++a)
	{
		if (!shown(a))
			continue;
		const std::vector<uint> &links = spireLinks(a);
		for (uint k = 0; k < links.size(); ++k)
		{
			const uint b = links[k];
			++seed;
			if (_LandOf[b] < 0)
				continue;
			SLink link;
			link.A = a;
			link.B = b;
			link.Seed = seed;
			if (shown(b))
			{
				if (a > b)
					continue;
				link.Stub = false;
				buildCurve(link.Curve, _BaseX[a], _BaseY[a], _BaseX[b], _BaseY[b], chooseBend(a, b));
			}
			else
			{
				// towards the other spire, as far as it is on the world map
				link.Stub = true;
				float dx = _WorldX[b] - _WorldX[a], dy = _WorldY[b] - _WorldY[a];
				float L = sqrt(dx * dx + dy * dy);
				if (L < 1e-3f)
					L = 1.f;
				buildCurve(link.Curve, _BaseX[a], _BaseY[a], _BaseX[a] + dx / L * 78.f, _BaseY[a] + dy / L * 78.f, 0.f);
			}
			_Links.push_back(link);
		}
	}

	// the map picture
	if (_Overlay)
		return;
	const SMap *map = _View < 0 ? _WorldMap : _Lands[_View].Map;
	_MapFailed = !loadMapTexture(map);
}

//============================================================================================================
// The fog of war of the map shown, the same as on the map window, and where the top left and bottom right corners of the picture are in
// it; NULL when there is no fog
NL3D::UTextureMem *CGroupSpireMap::fogTexture(CUV &topLeft, CUV &bottomRight)
{
	if (!_Built || _MatFog.empty())
		return NULL;
	if (_View < 0)
	{
		CGroupMap *map = dynamic_cast<CGroupMap *>(CWidgetManager::getInstance()->getElementFromId("ui:interface:map:content:map_content:actual_map"));
		if (map == NULL)
			return NULL;
		topLeft.set(0.f, 0.f);
		bottomRight.set(1.f, 1.f);
		return map->updateWorldFog(_WorldSheet, _WorldMap);
	}
	const SLand &land = _Lands[_View];
	CContinent *continent = ContinentMngr.get(land.Map->ContinentName);
	if (continent == NULL)
		return NULL;
	CFogOfWar &fow = continent->FoW;
	if (!fow.Loaded)
		fow.load(continent->SelectionName.empty() ? continent->Name : continent->SelectionName);
	const float w = fow.getMaxX() - fow.getMinX(), h = fow.getMaxY() - fow.getMinY();
	if (!fow.fogActive() || w <= 0.f || h <= 0.f || fow.getRealWidth() <= 0 || fow.getRealHeight() <= 0)
		return NULL;
	fow.animate();
	// the first row of the texture is the south
	const float ku = (float)fow.getMapWidth() / (float)fow.getRealWidth() / w, kv = (float)fow.getMapHeight() / (float)fow.getRealHeight() / h;
	topLeft.set((land.X0 - fow.getMinX()) * ku, (land.Y1 - fow.getMinY()) * kv);
	bottomRight.set((land.X1 - fow.getMinX()) * ku, (land.Y0 - fow.getMinY()) * kv);
	return fow.Tx;
}

//============================================================================================================
std::string CGroupSpireMap::getMapName() const
{
	return _ViewName;
}

//============================================================================================================
void CGroupSpireMap::setMapName(const std::string &name)
{
	if (name == "world")
		setView(-1, false);
	else
		for (uint l = 0; l < _Lands.size(); ++l)
			if (_Lands[l].Key == name)
				setView((sint)l, false);
	// before the lands are known the name is kept for later
	if (!_Built)
		_ViewName = name;
}

//============================================================================================================
void CGroupSpireMap::setView(sint view, bool byUser)
{
	const std::string name = view < 0 ? std::string("world") : _Lands[view].Key;
	if (view == _View && name == _ViewName)
		return;
	_View = view;
	_ViewName = name;
	_Zoom = 1.f;
	_PanX = _PanY = 0.f;
	_Hover = _HoverLand = -1;
	_Dragging = false;
	buildView();
	if (byUser)
		fireAction(_AHOnMapChange, _AHOnMapChangeParams);
}

//============================================================================================================
void CGroupSpireMap::setSelected(sint32 index)
{
	_Selected = (index >= 1 && index <= (sint32)NbSpireDefs) ? index - 1 : -1;
}

//============================================================================================================
int CGroupSpireMap::luaBack(CLuaState &ls)
{
	CLuaIHM::checkArgCount(ls, "back", 0);
	setView(-1, false);
	return 0;
}

//============================================================================================================
void CGroupSpireMap::fireAction(IActionHandler *ah, const std::string &params)
{
	if (ah != NULL)
		CAHManager::getInstance()->runActionHandler(ah, this, params);
}

//============================================================================================================
// the place of the picture in the element
void CGroupSpireMap::layout()
{
	const float side = (float)std::min(_WReal, _HReal);
	_Sc = std::max(0.01f, side / Pic);
	_OriginX = (float)_XReal + ((float)_WReal - side) * 0.5f;
	_OriginY = (float)_YReal + (float)_HReal - ((float)_HReal - side) * 0.5f;
}

//============================================================================================================
void CGroupSpireMap::toScreen(float x, float y, float &sx, float &sy) const
{
	sx = _OriginX + x * _Sc;
	sy = _OriginY - y * _Sc;
}

//============================================================================================================
bool CGroupSpireMap::mouseToPicture(sint32 x, sint32 y, float &px, float &py) const
{
	px = ((float)x - _OriginX) / _Sc;
	py = (_OriginY - (float)y) / _Sc;
	return px >= 0.f && px <= Pic && py >= 0.f && py <= Pic;
}

//============================================================================================================
void CGroupSpireMap::holdPan()
{
	_PanX = std::min(0.f, std::max(Pic - Pic * _Zoom, _PanX));
	_PanY = std::min(0.f, std::max(Pic - Pic * _Zoom, _PanY));
}

//============================================================================================================
sint CGroupSpireMap::hitSpire(float mx, float my) const
{
	sint best = -1;
	float d = 20.f;
	for (uint i = 0; i < NbSpireDefs; ++i)
		if (shown(i))
		{
			const float dx = zoomX(_BaseX[i]) - mx, dy = zoomY(_BaseY[i]) - my;
			const float e = sqrt(dx * dx + dy * dy);
			if (e < d)
			{
				d = e;
				best = (sint)i;
			}
		}
	return best;
}

//============================================================================================================
sint CGroupSpireMap::hitLand(float mx, float my) const
{
	if (_View >= 0)
		return -1;
	const float x = (mx - _PanX) / _Zoom, y = (my - _PanY) / _Zoom;
	for (uint l = 0; l < _Lands.size(); ++l)
		if (!_Lands[l].Zone.empty() && inPoly(x, y, _Lands[l].Zone))
			return (sint)l;
	return -1;
}

//============================================================================================================
bool CGroupSpireMap::handleEvent(const NLGUI::CEventDescriptor &event)
{
	if (CInterfaceGroup::handleEvent(event))
		return true;
	if (!_Active || event.getType() != NLGUI::CEventDescriptor::mouse)
		return false;
	const NLGUI::CEventDescriptorMouse &ev = (const NLGUI::CEventDescriptorMouse &)event;
	const sint32 x = ev.getX(), y = ev.getY();
	CWidgetManager *wm = CWidgetManager::getInstance();
	layout();
	float px = 0.f, py = 0.f;

	switch (ev.getEventTypeExtended())
	{
	case NLGUI::CEventDescriptorMouse::mouseleftdown:
		if (isIn(x, y) && mouseToPicture(x, y, px, py))
		{
			wm->setCapturePointerLeft(this);
			_Dragging = true;
			_Moved = false;
			_DownX = px;
			_DownY = py;
			_DownPanX = _PanX;
			_DownPanY = _PanY;
			return true;
		}
		break;
	case NLGUI::CEventDescriptorMouse::mousemove:
		if (_Dragging && wm->getCapturePointerLeft() == this)
		{
			mouseToPicture(x, y, px, py);
			// a drag is not a click
			if (!_Moved && fabs(px - _DownX) + fabs(py - _DownY) > 4.f)
				_Moved = true;
			if (_Moved)
			{
				_PanX = _DownPanX + (px - _DownX);
				_PanY = _DownPanY + (py - _DownY);
				holdPan();
			}
			return true;
		}
		break;
	case NLGUI::CEventDescriptorMouse::mouseleftup:
		if (_Dragging && wm->getCapturePointerLeft() == this)
		{
			const bool click = !_Moved;
			_Dragging = false;
			_Moved = false;
			wm->setCapturePointerLeft(NULL);
			mouseToPicture(x, y, px, py);
			if (click)
			{
				const sint i = CSpires::get() != NULL ? hitSpire(px, py) : -1;
				if (i >= 0)
				{
					_Selected = i;
					fireAction(_AHOnSelect, _AHOnSelectParams);
				}
				else
				{
					const sint l = hitLand(px, py);
					if (l >= 0)
						setView(l, true);
				}
			}
			return true;
		}
		break;
	case NLGUI::CEventDescriptorMouse::mouserightdown:
		if (isIn(x, y))
		{
			wm->setCapturePointerRight(this);
			return true;
		}
		break;
	case NLGUI::CEventDescriptorMouse::mouserightup:
		if (wm->getCapturePointerRight() == this)
		{
			wm->setCapturePointerRight(NULL);
			if (isIn(x, y) && _View >= 0)
				setView(-1, true);
			return true;
		}
		break;
	case NLGUI::CEventDescriptorMouse::mousewheel:
		if (isIn(x, y) && mouseToPicture(x, y, px, py))
		{
			sint32 wheel = ev.getWheel();
			float s = _Zoom;
			while (wheel > 0)
			{
				s *= 1.2f;
				--wheel;
			}
			while (wheel < 0)
			{
				s /= 1.2f;
				++wheel;
			}
			s = std::min(5.f, std::max(1.f, s));
			_PanX = px - (px - _PanX) * s / _Zoom;
			_PanY = py - (py - _PanY) * s / _Zoom;
			_Zoom = s;
			holdPan();
			return true;
		}
		break;
	default:
		break;
	}
	return false;
}

//============================================================================================================
// the state of each spire as the drawing wants it; false until a list has arrived
bool CGroupSpireMap::readStates()
{
	const CSpireListMsg *list = CSpires::get();
	if (list == NULL || list->Spires.size() != NbSpireDefs)
		return false;
	const SSpireDef *defs = spireDefs();
	for (uint i = 0; i < NbSpireDefs; ++i)
	{
		const CSpireListMsg::SSpire &s = list->Spires[i];
		SState &o = _State[i];
		o.K = (float)s.Kami;
		o.R = (float)s.Karavan;
		o.Goal = std::max(1.f, (float)(defs[i].Capital ? list->GoalCapital : list->GoalLinked));
		o.Own = 0;
		o.Hot = false;
		switch (s.Stage)
		{
		case SpireOnline:
			o.S = SState::On;
			o.Own = s.Owner == SpireSideKaravan ? 2 : s.Owner == SpireSideKami ? 1 : (s.Kami >= s.Karavan ? 1 : 2);
			o.Hot = s.TakeoverLeft > 0;
			break;
		case SpireOpen:
			o.S = s.Kami + s.Karavan > 0 ? SState::Build : SState::Open;
			break;
		case SpireClosed:
			o.S = SState::Shut;
			break;
		default:
			o.S = SState::Later;
			break;
		}
	}
	return true;
}

//============================================================================================================
// the names and their widths, when the list or the size of the letters changed
void CGroupSpireMap::refreshStrings(uint32 fontPx)
{
	TTime stamp = CSpires::arrivedAt();
	UTextContext *tc = TextContext;
	if (stamp != _StringsStamp)
	{
		_StringsStamp = stamp;
		for (uint i = 0; i < NbSpireDefs; ++i)
			_Titles[i] = CSpires::title(i);
		_NameFont = 0;
		for (uint l = 0; l < _Lands.size(); ++l)
			if (_Lands[l].Title.empty())
				_Lands[l].Title = _Lands[l].Key;
	}
	if (tc != NULL && fontPx != _NameFont)
	{
		_NameFont = fontPx;
		const uint32 oldSize = tc->getFontSize();
		const bool oldEmbolden = tc->getEmbolden();
		tc->setFontSize(fontPx);
		tc->setEmbolden(false);
		const float k = 1.f / (_Sc * _ScaleUI);
		for (uint i = 0; i < NbSpireDefs; ++i)
			_NameW[i] = tc->getStringInfo(CUtfStringView(_Titles[i])).StringWidth * k;
		tc->setFontSize(oldSize);
		tc->setEmbolden(oldEmbolden);
	}
}

//============================================================================================================
// emitting: the points are in the zoomed picture, 600 x 600
void CGroupSpireMap::quad(sint batch, const float *xs, const float *ys, float u0, float v0, float u1, float v1, CRGBA c0, CRGBA c1, CRGBA c2, CRGBA c3)
{
	CQuadColorUV q;
	CVector *vs[4] = { &q.V0, &q.V1, &q.V2, &q.V3 };
	for (uint i = 0; i < 4; ++i)
	{
		float sx, sy;
		toScreen(xs[i], ys[i], sx, sy);
		vs[i]->set(sx / (float)_ScreenW, sy / (float)_ScreenH, 0.f);
	}
	q.Uv0.set(u0, v0);
	q.Uv1.set(u1, v0);
	q.Uv2.set(u1, v1);
	q.Uv3.set(u0, v1);
	q.Color0 = c0;
	q.Color1 = c1;
	q.Color2 = c2;
	q.Color3 = c3;
	_Quads[batch].push_back(q);
}

static CRGBA withAlpha(const CRGBA &c, float a, float window)
{
	return CRGBA(c.R, c.G, c.B, (uint8)(clamp01(a) * window * 255.f + 0.5f));
}

//============================================================================================================
void CGroupSpireMap::glow(sint batch, float x, float y, float r, const CRGBA &col, float a)
{
	if (r <= 0.f || a <= 0.f)
		return;
	const float xs[4] = { x - r, x + r, x + r, x - r }, ys[4] = { y + r, y + r, y - r, y - r };
	const CRGBA c = withAlpha(col, a, _Alpha);
	// the uvs: the top left corner of the picture is the top of the square, which is drawn upwards (y up)
	quad(batch, xs, ys, GlowU0, GlowV0, GlowU1, GlowV1, c, c, c, c);
}

//============================================================================================================
void CGroupSpireMap::disc(sint batch, float x, float y, float r, const CRGBA &col, float a)
{
	if (r <= 0.f || a <= 0.f)
		return;
	const float xs[4] = { x - r, x + r, x + r, x - r }, ys[4] = { y + r, y + r, y - r, y - r };
	const CRGBA c = withAlpha(col, a, _Alpha);
	quad(batch, xs, ys, DiscU0, DiscV0, DiscU1, DiscV1, c, c, c, c);
}

//============================================================================================================
// a line along the points, with its alpha fading from the start when asked
void CGroupSpireMap::ribbon(sint batch, const std::vector<SPt3> &pts, float w, const CRGBA &col, float a, bool fade)
{
	const uint n = (uint)pts.size();
	if (n < 2 || a <= 0.f || w <= 0.f)
		return;
	const float h = w * 0.715f;
	float lx0 = 0.f, ly0 = 0.f, rx0 = 0.f, ry0 = 0.f;
	CRGBA c0;
	for (uint i = 0; i < n; ++i)
	{
		const SPt3 &p0 = pts[i > 0 ? i - 1 : 0], &p1 = pts[i + 1 < n ? i + 1 : n - 1];
		float dx = p1.X - p0.X, dy = p1.Y - p0.Y;
		float l = sqrt(dx * dx + dy * dy);
		if (l < 1e-4f)
		{
			dx = 1.f;
			dy = 0.f;
			l = 1.f;
		}
		const float nx = -dy / l * h, ny = dx / l * h;
		const float lx = pts[i].X + nx, ly = pts[i].Y + ny, rx = pts[i].X - nx, ry = pts[i].Y - ny;
		float fa = a;
		if (fade)
			fa *= (float)pow(std::max(0.f, 1.f - pts[i].U / 0.75f), 1.3);
		const CRGBA c1 = withAlpha(col, fa, _Alpha);
		if (i > 0)
		{
			// the left side takes the first row of the line's picture, the right side the last
			const float xs[4] = { lx0, lx, rx, rx0 }, ys[4] = { ly0, ly, ry, ry0 };
			quad(batch, xs, ys, LineU, LineV0, LineU, LineV1, c0, c1, c1, c0);
		}
		lx0 = lx;
		ly0 = ly;
		rx0 = rx;
		ry0 = ry;
		c0 = c1;
	}
}

//============================================================================================================
void CGroupSpireMap::arc(sint batch, float cx, float cy, float r, float a0, float a1, float w, const CRGBA &col, float a)
{
	if (a1 <= a0 || r <= 0.f)
		return;
	const sint n = std::max(3, (sint)ceil((a1 - a0) * r * std::max(1.f, _Sc) / 4.f));
	_Pts.resize(n + 1);
	for (sint i = 0; i <= n; ++i)
	{
		const float g = a0 + (a1 - a0) * (float)i / (float)n;
		_Pts[i].X = cx + cos(g) * r;
		_Pts[i].Y = cy + sin(g) * r;
		_Pts[i].U = (float)i / (float)n;
	}
	ribbon(batch, _Pts, w, col, a, false);
}

//============================================================================================================
void CGroupSpireMap::flushBatch(sint batch, UMaterial &mat)
{
	std::vector<CQuadColorUV> &q = _Quads[batch];
	if (!q.empty() && !mat.empty())
		Driver->drawQuads(q, mat);
	q.clear();
}

//============================================================================================================
void CGroupSpireMap::text(const std::string &s, float x, float y, float size, bool bold, const CRGBA &col, bool fit)
{
	SText t;
	t.X = x;
	t.Y = y;
	t.Size = size;
	t.Bold = bold;
	t.Fit = fit;
	t.Color = col;
	t.Text = s;
	_Texts.push_back(t);
}

//============================================================================================================
// the strings, after everything else: the text context draws at once
void CGroupSpireMap::drawTexts()
{
	UTextContext *tc = TextContext;
	if (tc == NULL || _Texts.empty())
		return;
	const UTextContext::THotSpot oldHot = tc->getHotSpot();
	const bool oldShaded = tc->getShaded(), oldOutline = tc->getShadeOutline(), oldEmbolden = tc->getEmbolden();
	const CRGBA oldShade = tc->getShadeColor();
	const uint32 oldSize = tc->getFontSize();
	float oow = 1.f / (float)_ScreenW, ooh = 1.f / (float)_ScreenH;
	tc->setHotSpot(UTextContext::MiddleMiddle);
	tc->setShaded(true);
	tc->setShadeOutline(true);
	tc->setShadeExtent(oow, ooh);
	tc->setShadeColor(CRGBA(12, 9, 6, (uint8)(230.f * _Alpha)));
	for (uint i = 0; i < _Texts.size(); ++i)
	{
		const SText &t = _Texts[i];
		float sx, sy;
		toScreen(t.X, t.Y, sx, sy);
		tc->setFontSize(std::max<uint32>(6, (uint32)floor(t.Size * _Sc * _ScaleUI + 0.5f)));
		tc->setEmbolden(t.Bold);
		tc->setColor(CRGBA(t.Color.R, t.Color.G, t.Color.B, (uint8)(t.Color.A * _Alpha)));
		if (t.Fit)
		{
			const float half = tc->getStringInfo(CUtfStringView(t.Text)).StringWidth * 0.5f / _ScaleUI + 6.f;
			sx = std::max(_OriginX + half, std::min(_OriginX + Pic * _Sc - half, sx));
		}
		tc->printAt(floor(sx + 0.5f) * oow, floor(sy + 0.5f) * ooh, CUtfStringView(t.Text));
	}
	tc->setHotSpot(oldHot);
	tc->setShaded(oldShaded);
	tc->setShadeOutline(oldOutline);
	tc->setShadeColor(oldShade);
	tc->setEmbolden(oldEmbolden);
	tc->setFontSize(oldSize);
	_Texts.clear();
}

//============================================================================================================
// the faction logos as round medallions: wedges of the logo's own picture (128 x 128 with mipmaps, so it stays sharp at every
// size; the one of the interface atlas is only 32 x 32 when the interface is not enlarged)
void CGroupSpireMap::drawLogos()
{
	const sint wedges = 12;
	const CRGBA c(255, 255, 255, (uint8)(255.f * _Alpha));
	for (uint side = 0; side < 2; ++side)
	{
		for (uint i = 0; i < _Logos.size(); ++i)
		{
			const SLogo &lg = _Logos[i];
			if ((lg.Side == 2 ? 1u : 0u) != side)
				continue;
			for (sint k = 0; k < wedges; ++k)
			{
				CQuadColorUV q;
				CVector *vs[4] = { &q.V0, &q.V1, &q.V2, &q.V3 };
				CUV *uvs[4] = { &q.Uv0, &q.Uv1, &q.Uv2, &q.Uv3 };
				for (uint j = 0; j < 4; ++j)
				{
					float dx = 0.f, dy = 0.f;
					if (j > 0)
					{
						const float g = Tau * ((float)k + 0.5f * (float)(j - 1)) / (float)wedges;
						dx = cos(g);
						dy = sin(g);
					}
					float sx, sy;
					toScreen(lg.X + dx * lg.R, lg.Y + dy * lg.R, sx, sy);
					vs[j]->set(sx / (float)_ScreenW, sy / (float)_ScreenH, 0.f);
					uvs[j]->set(0.5f + dx * 0.463f, 0.5f + dy * 0.463f);
				}
				q.Color0 = q.Color1 = q.Color2 = q.Color3 = c;
				_Quads[Nor].push_back(q);	// empty here; the rings wait in Top
			}
		}
		flushBatch(Nor, LogoMat[side]);
	}
	_Logos.clear();
}

//============================================================================================================
// the curve of a link in the zoomed picture, from its first spire (or from the other one)
void CGroupSpireMap::loadCurve(const SCurve &c, bool flip, std::vector<SPt> &dest)
{
	const uint n = (uint)c.P.size();
	dest.resize(n);
	for (uint i = 0; i < n; ++i)
	{
		const SPt &s = c.P[flip ? n - 1 - i : i];
		SPt &d = dest[i];
		d.X = zoomX(s.X);
		d.Y = zoomY(s.Y);
		d.Nx = flip ? -s.Nx : s.Nx;
		d.Ny = flip ? -s.Ny : s.Ny;
		d.U = flip ? 1.f - s.U : s.U;
	}
}

//============================================================================================================
const CGroupSpireMap::SPt &CGroupSpireMap::at(float u) const
{
	const sint n = (sint)_Cv->size();
	const sint i = std::max(0, std::min(n - 1, (sint)floor(u * (float)(n - 1) + 0.5f)));
	return (*_Cv)[i];
}

// the points of the current curve between a and b, moved across it by offset(point)
template<class F>
void CGroupSpireMap::path(float a, float b, F offset)
{
	_Pts.clear();
	for (uint i = 0; i < _Cv->size(); ++i)
	{
		const SPt &p = (*_Cv)[i];
		if (p.U < a - 1e-6f || p.U > b + 1e-6f)
			continue;
		const float o = offset(p);
		SPt3 q;
		q.X = p.X + p.Nx * o;
		q.Y = p.Y + p.Ny * o;
		q.U = p.U;
		_Pts.push_back(q);
	}
}

static const CRGBA GlowGold(255, 196, 40), GlowGreen(130, 235, 70), GlowTeal(40, 225, 235), GlowLilac(165, 130, 255), WhiteGlow(255, 250, 225), GlowFire(255, 125, 40);

//============================================================================================================
// Kami: living strands that wind round each other, with drifting spores
void CGroupSpireMap::kami(double t, float a, float b, float A, float seed)
{
	const float L = _CvL;
	for (uint m = 0; m < 2; ++m)
	{
		path(a, b, [](const SPt &) { return 0.f; });
		ribbon(Add, _Pts, 9.f * LinkW * (m ? 0.8f : 1.5f), CRGBA(255, 190, 40), A * 0.28f, _Fade);
	}
	const struct { CRGBA Col; float W, Ph; } strands[3] = { { CRGBA(255, 214, 80), 2.4f, 0.f }, { CRGBA(140, 235, 80), 1.8f, 2.1f }, { CRGBA(255, 246, 190), 1.1f, 4.2f } };
	for (uint s = 0; s < 3; ++s)
	{
		const float ph = strands[s].Ph;
		path(a, b, [&](const SPt &p) { return (float)((sin(p.U * L / 15.f - t * 1.7 + ph + seed) * 4.6 + sin(p.U * L / 37.f + t * 0.9 + ph) * 2.4) * LinkW * env(p.U)); });
		ribbon(Add, _Pts, strands[s].W * LineW, strands[s].Col, 0.9f * A, _Fade);
	}
	const sint n = std::max(2, (sint)floor(L * (b - a) / 26.f + 0.5f));
	for (sint i = 0; i < n; ++i)
	{
		const float v = (float)fmod((double)i / n + t * 0.055 + rnd(seed + i) * 0.1, 1.0), u = a + v * (b - a);
		const SPt &p = at(u);
		const float o = (float)(sin(t * 1.3 + i * 2.4 + seed) * 7.0) * LinkW * env(u);
		const float fd = _Fade ? (float)pow(std::max(0.f, 1.f - u / 0.75f), 1.3) : 1.f;
		glow(Add, p.X + p.Nx * o, p.Y + p.Ny * o, (4.5f + 2.f * (float)sin(t * 3.0 + i)) * LineW, (i % 3) ? GlowGold : GlowGreen, A * fd * (float)pow(sin(3.14159265f * v), 0.5));
	}
}

//============================================================================================================
// Karavan: a taut beam with arcs jumping along it and pulses sent at a steady pace
void CGroupSpireMap::kara(double t, float a, float b, float A, float seed)
{
	const float L = _CvL;
	for (uint m = 0; m < 2; ++m)
	{
		path(a, b, [](const SPt &) { return 0.f; });
		ribbon(Add, _Pts, 8.f * LinkW * (m ? 0.8f : 1.5f), CRGBA(30, 215, 230), A * 0.34f, _Fade);
	}
	for (sint side = -1; side <= 1; side += 2)
	{
		const float o = 3.f * LinkW * (float)side;
		path(a, b, [&](const SPt &) { return o; });
		ribbon(Add, _Pts, 1.f * LineW, CRGBA(70, 225, 235), 0.5f * A, _Fade);
	}
	path(a, b, [](const SPt &) { return 0.f; });
	ribbon(Add, _Pts, 1.7f * LineW, CRGBA(205, 255, 255), 0.95f * A, _Fade);
	// an arc that jumps along the beam, new ones 14 times a second
	const double f = floor(t * 14.0);
	if (rnd(f * 0.7 + seed) > 0.35f)
	{
		const float s = a + rnd(f + seed) * (b - a) * 0.7f, e = std::min(b, s + (26.f + 30.f * rnd(f * 3 + seed)) / L);
		sint k = 0;
		path(s, e, [&](const SPt &p) { return (p.U <= s + 0.01f || p.U >= e - 0.01f) ? 0.f : (rnd(f * 13 + seed + k++) - 0.5f) * 15.f * LinkW; });
		ribbon(Add, _Pts, 1.3f, CRGBA(170, 245, 255), A, _Fade);
	}
	// pulses
	const sint n = std::max(1, (sint)floor(L * (b - a) / 48.f + 0.5f));
	const float l = 9.f / L;
	for (sint i = 0; i < n; ++i)
	{
		const float u = a + (float)fmod((double)i / n + t * 0.3, 1.0) * (b - a), e = std::min(b, u + l);
		const SPt &p0 = at(u), &p1 = at(u + l * 0.5f), &p2 = at(e);
		_Pts.resize(3);
		_Pts[0].X = p0.X;
		_Pts[0].Y = p0.Y;
		_Pts[0].U = u;
		_Pts[1].X = p1.X;
		_Pts[1].Y = p1.Y;
		_Pts[1].U = u + l * 0.5f;
		_Pts[2].X = p2.X;
		_Pts[2].Y = p2.Y;
		_Pts[2].U = e;
		ribbon(Add, _Pts, 4.2f * LinkW, CRGBA(235, 255, 255), A, _Fade);
		const float fd = _Fade ? (float)pow(std::max(0.f, 1.f - u / 0.75f), 1.3) : 1.f;
		glow(Add, p1.X, p1.Y, 7.f * LinkW, GlowTeal, A * 0.8f * fd);
	}
}

//============================================================================================================
// A sleeping link: a barely visible purple line, with motes that light up one after the other
void CGroupSpireMap::motes(double t, float a, float b, float A, float seed)
{
	path(a, b, [](const SPt &) { return 0.f; });
	ribbon(Add, _Pts, 6.f * SleepW, GlowLilac, 0.10f * A, false);
	ribbon(Add, _Pts, 1.8f * SleepW, GlowLilac, 0.22f * A, false);
	const sint n = std::max(3, (sint)floor(_CvL * (b - a) / 11.f + 0.5f));
	for (sint i = 0; i <= n; ++i)
	{
		const float u = a + (b - a) * (float)i / (float)n;
		const SPt &p = at(u);
		const float w = 0.35f + 0.65f * (float)pow(std::max(0.0, sin(u * 9.0 - t * 1.5 + seed)), 3.0);
		glow(Add, p.X, p.Y, (2.6f + 3.2f * w) * SleepW, GlowLilac, A * w);
	}
}

//============================================================================================================
void CGroupSpireMap::drawLink(const SLink &link, double t, bool act)
{
	const SState &sa = _State[link.A];
	const SState &sb = _State[link.B];
	const sint a = sa.S == SState::On ? sa.Own : 0;
	const sint b = (!link.Stub && sb.S == SState::On) ? sb.Own : 0;
	const float k = act ? 1.f : 0.86f, seed = (float)link.Seed;

	loadCurve(link.Curve, false, _Cur);
	_CurL = link.Curve.L * _Zoom;
	loadCurve(link.Curve, true, _CurFlip);

	// the dark bed under the effects
	_Cv = &_Cur;
	_CvL = _CurL;
	path(0.f, 1.f, [](const SPt &) { return 0.f; });
	ribbon(Nor, _Pts, ((a && b) ? 11.f : (a || b) ? 6.f : 5.f * SleepW) * LinkW, CRGBA(8, 6, 16), (a && b) ? 0.5f : (a || b) ? 0.22f : act ? 0.5f : 0.34f, false);

	_Fade = false;
	if (a && a == b)
	{
		if (a == 1)
			kami(t, 0.f, 1.f, k, seed);
		else
			kara(t, 0.f, 1.f, k, seed);
	}
	else if (a && b)
	{
		// the two sides meet in the middle
		const float m = 0.5f + 0.035f * (float)sin(t * 1.1 + seed);
		const SPt p = at(m);
		const float s = 1.f + 0.25f * (float)sin(t * 9.0 + seed);
		if (a == 1)
			kami(t, 0.f, m, k, seed);
		else
			kara(t, 0.f, m, k, seed);
		_Cv = &_CurFlip;
		if (b == 1)
			kami(t, 0.f, 1.f - m, k, seed + 3.f);
		else
			kara(t, 0.f, 1.f - m, k, seed + 3.f);
		glow(Add, p.X, p.Y, 13.f * LineW * s, GlowFire, 0.8f);
		glow(Add, p.X, p.Y, 7.f * LineW * s, WhiteGlow, 1.f);
	}
	else if (a || b)
	{
		// only one end stands: its reach fades along the link
		_Cv = a ? &_Cur : &_CurFlip;
		_Fade = true;
		if ((a ? a : b) == 1)
			kami(t, 0.f, 1.f, k, seed);
		else
			kara(t, 0.f, 1.f, k, seed);
		_Fade = false;
		motes(t, 0.6f, 1.f, 0.6f, seed);
	}
	else
		motes(t, 0.f, 1.f, act ? 1.f : 0.6f, seed);
	_Cv = &_Cur;
}

//============================================================================================================
// A symbol: the dark base (Nor), the lights (Add), then the ring on top (Top); the logo goes between the last two
void CGroupSpireMap::drawMark(uint i, float x, float y, float R, double t, float seed)
{
	const SState &o = _State[i];
	const float tt = (float)fmod(t, 100000.0);
	if (o.Hot)
	{
		for (uint d = 0; d < 2; ++d)
		{
			const float v = (float)fmod(t * 0.55 + d * 0.5 + seed, 1.0);
			arc(Add, x, y, R * (1.1f + v * 1.3f), 0.f, Tau, 2.2f, CRGBA(255, 130, 40), 1.f - v);
		}
		glow(Add, x, y, R * 2.6f, GlowFire, 0.6f);
	}
	if (o.S == SState::On)
	{
		const bool K = o.Own == 1;
		disc(Nor, x, y, R * 1.25f, CRGBA(8, 10, 8), 0.6f);
		glow(Add, x, y, R * (2.35f + 0.18f * (float)sin(t * 1.6 + seed)), K ? GlowGold : GlowTeal, 0.85f);
		if (K)
			for (uint p = 0; p < 9; ++p)
			{
				const float g = tt * 0.22f + (float)p * Tau / 9.f, cg = cos(g), sg = sin(g);
				const float l = R * (1.42f + 0.16f * (float)sin(t * 2.0 + p * 1.9));
				// a leaf: the base, the shoulder, the tip
				const float lx[4] = { R * 0.8f, R * 1.2f, l, R * 0.8f }, ly[4] = { -R * 0.2f, -R * 0.17f, R * 0.12f, R * 0.2f };
				float xs[4], ys[4];
				for (uint j = 0; j < 4; ++j)
				{
					xs[j] = x + lx[j] * cg - ly[j] * sg;
					ys[j] = y + lx[j] * sg + ly[j] * cg;
				}
				const CRGBA c = (p % 3) ? withAlpha(CRGBA(255, 200, 60), 0.8f, _Alpha) : withAlpha(CRGBA(140, 230, 80), 0.8f, _Alpha);
				quad(Add, xs, ys, WhiteU, WhiteV, WhiteU, WhiteV, c, c, c, c);
			}
		else
		{
			for (uint p = 0; p < 6; ++p)
				arc(Add, x, y, R * 1.3f, -tt * 0.5f + p * Tau / 6.f + 0.12f, -tt * 0.5f + (p + 1) * Tau / 6.f - 0.12f, R * 0.16f, CRGBA(90, 240, 245), 0.95f);
			for (uint p = 0; p < 3; ++p)
				arc(Add, x, y, R * 1.52f, tt * 0.9f + p * Tau / 3.f, tt * 0.9f + p * Tau / 3.f + 0.5f, R * 0.09f, CRGBA(220, 255, 255), 0.9f);
		}
		SLogo lg;
		lg.X = x;
		lg.Y = y;
		lg.R = R;
		lg.Side = o.Own;
		_Logos.push_back(lg);
		arc(Top, x, y, R, 0.f, Tau, R * 0.12f, K ? CRGBA(91, 61, 0) : CRGBA(6, 60, 64), 1.f);
	}
	else if (o.S == SState::Build)
	{
		disc(Nor, x, y, R * 1.12f, CRGBA(12, 16, 16), 0.92f);
		glow(Add, x, y, R * 2.f, WhiteGlow, 0.35f);
		const float f = std::min(Tau, o.K / o.Goal * Tau), r = std::min(Tau - f, o.R / o.Goal * Tau), e = f + r - Tau / 4.f;
		arc(Nor, x, y, R * 0.95f, 0.f, Tau, R * 0.26f, CRGBA(72, 83, 90), 1.f);
		arc(Add, x, y, R * 0.95f, -Tau / 4.f, -Tau / 4.f + f, R * 0.28f, CRGBA(255, 201, 58), 1.f);
		arc(Add, x, y, R * 0.95f, -Tau / 4.f + f, -Tau / 4.f + f + r, R * 0.28f, CRGBA(47, 216, 222), 1.f);
		glow(Add, x + cos(e) * R * 0.95f, y + sin(e) * R * 0.95f, R * (0.6f + 0.12f * (float)sin(t * 6.0)), WhiteGlow, 1.f);
		for (uint p = 0; p < 3; ++p)
		{
			const float v = (float)fmod(t * 0.5 + p / 3.0, 1.0), g = tt * 1.2f + p * 2.1f;
			glow(Add, x + cos(g) * R * (2.f - v), y + sin(g) * R * (2.f - v), R * 0.3f, o.K >= o.R ? GlowGold : GlowTeal, (float)sin(3.14159265f * v));
		}
		if (R >= 12.f)
			text(toString("%d", (sint)std::min(100.f, floor(100.f * (o.K + o.R) / o.Goal))), x, y + R * 0.05f, R * 0.86f, true, CRGBA(255, 255, 255));
	}
	else if (o.S == SState::Open)
	{
		disc(Nor, x, y, R * 0.95f, CRGBA(16, 18, 20), 0.85f);
		glow(Add, x, y, R * (1.9f + 0.2f * (float)sin(t * 2.4 + seed)), WhiteGlow, 0.8f);
		for (uint p = 0; p < 4; ++p)
			arc(Add, x, y, R * 0.95f, tt * 0.8f + p * Tau / 4.f, tt * 0.8f + p * Tau / 4.f + 1.f, R * 0.16f, CRGBA(255, 250, 220), 1.f);
		for (uint p = 0; p < 3; ++p)
			arc(Add, x, y, R * 0.62f, -tt * 1.1f + p * Tau / 3.f, -tt * 1.1f + p * Tau / 3.f + 1.1f, R * 0.12f, CRGBA(255, 225, 140), 0.95f);
		for (uint p = 0; p < 4; ++p)
		{
			const float v = (float)fmod(t * 0.45 + p / 4.0 + seed, 1.0);
			glow(Add, x + (float)sin(p * 2.3 + t) * R * 0.7f, y + R * (0.6f - v * 2.2f), R * 0.26f, WhiteGlow, (float)sin(3.14159265f * v));
		}
	}
	else
	{
		// a seal: closed (its phase has come) or smaller (a later phase)
		const bool shut = o.S == SState::Shut;
		const float q = shut ? 1.f : 0.72f, m = shut ? 5.f : 3.f, b = 0.6f + 0.4f * (float)sin(t * 1.1 + seed * 3);
		disc(Nor, x, y, R * 0.92f * q, CRGBA(22, 14, 40), 0.88f);
		glow(Add, x, y, R * 1.75f * q, GlowLilac, 0.32f + 0.3f * b);
		for (uint p = 0; p < (uint)m; ++p)
		{
			const float g = tt * 0.25f + seed + p * Tau / m;
			arc(Add, x, y, R * 0.85f * q, g, g + Tau / m * 0.62f, R * 0.12f, CRGBA(188, 160, 255), 0.55f + 0.35f * b);
		}
		if (shut)
			for (uint z = 0; z < 2; ++z)
			{
				_Pts.resize(4);
				for (uint p = 0; p < 4; ++p)
				{
					const float g = -tt * 0.18f + z * 3.14159265f + p * Tau / 3.f;
					_Pts[p].X = x + cos(g) * R * 0.52f;
					_Pts[p].Y = y + sin(g) * R * 0.52f;
					_Pts[p].U = (float)p / 3.f;
				}
				ribbon(Add, _Pts, R * 0.09f, CRGBA(188, 160, 255), 0.5f + 0.5f * b, false);
			}
		glow(Add, x, y, R * 0.45f * q, GlowLilac, 0.5f + 0.5f * b);
	}
}

//============================================================================================================
// the letters of the names, in the units of the picture: they keep their size in the interface when the map is small
float CGroupSpireMap::nameSize() const
{
	return (_View < 0 ? 10.f : 11.f) / _Sc;
}

//============================================================================================================
// names, where they don't cover a spire or another name
void CGroupSpireMap::drawNames(float R)
{
	static std::vector<SRect> used;
	used = _Labels;
	const float f = nameSize(), g = f * 1.2f, top = _Overlay ? _VisT + 2.f : 36.f / _Sc;	// top: under the box with the name of the map
	for (uint i = 0; i < NbSpireDefs; ++i)
		if (shown(i))
			used.push_back({ zoomX(_BaseX[i]) - R * 1.3f, zoomY(_BaseY[i]) - R * 1.3f, R * 2.6f, R * 2.6f });
	_Order.clear();
	for (uint i = 0; i < NbSpireDefs; ++i)
		if (shown(i) && (_View >= 0 || _Zoom > _NamesZoom || (sint)i == _Selected || (sint)i == _Hover || _State[i].S == SState::On || _State[i].S == SState::Build || _State[i].S == SState::Open))
			_Order.push_back(i);
	const SSpireDef *defs = spireDefs();
	const sint hov = _Hover, sel = _Selected;
	std::sort(_Order.begin(), _Order.end(), [&](uint a, uint b)
	{
		if (((sint)a == hov) != ((sint)b == hov))
			return (sint)a == hov;
		if (((sint)a == sel) != ((sint)b == sel))
			return (sint)a == sel;
		if (defs[a].Phase != defs[b].Phase)
			return defs[a].Phase < defs[b].Phase;
		if (defs[a].Capital != defs[b].Capital)
			return defs[a].Capital;
		return a < b;
	});
	for (uint n = 0; n < _Order.size(); ++n)
	{
		const uint i = _Order[n];
		const float w = _NameW[i] + 4.f, x = zoomX(_BaseX[i]), y = zoomY(_BaseY[i]), d = R * 1.45f + 2.f;
		// (zoomed in on the map window: the name of a spire outside of what is visible would stay at the edge)
		if (_Overlay && (x < _VisL || x > _VisR || y < _VisT || y > _VisB))
			continue;
		const float cand[8][2] = { { x - w / 2, y + d }, { x - w / 2, y - d - g }, { x + d, y - f * 0.6f }, { x - d - w, y - f * 0.6f },
			{ x - w + R, y + d }, { x - R, y + d }, { x - w + R, y - d - g }, { x - R, y - d - g } };
		// the last try is for the selected spire: when nothing is free its name is over it all the same
		for (uint c = 0; c < ((sint)i == sel ? 9u : 8u); ++c)
		{
			const float a = std::min(_VisR - 2.f - w, std::max(_VisL + 2.f, c < 8 ? cand[c][0] : cand[1][0])), b = c < 8 ? cand[c][1] : std::max(top, cand[1][1]);
			bool bad = false;
			if ((sint)i != hov && c < 8)
			{
				bad = a < _VisL + 2.f || a + w > _VisR - 2.f || b < top || b + g > _VisB - 2.f;
				for (uint u = 0; u < used.size() && !bad; ++u)
					bad = a < used[u].X + used[u].W && a + w > used[u].X && b < used[u].Y + used[u].H && b + g > used[u].Y;
			}
			if (bad)
				continue;
			used.push_back({ a, b, w, g });
			text(_Titles[i], a + w / 2, b + f * 0.6f, f, (sint)i == sel || (sint)i == hov, CRGBA(255, 255, 255));
			break;
		}
	}
}

//============================================================================================================
// the links, the symbols and the names
void CGroupSpireMap::drawSpires(double t, float R)
{
	// the links, the dark bed of all of them, then the lights
	for (uint k = 0; k < _Links.size(); ++k)
	{
		const SLink &link = _Links[k];
		const bool act = (sint)link.A == _Selected || (sint)link.A == _Hover || (!link.Stub && ((sint)link.B == _Selected || (sint)link.B == _Hover));
		drawLink(link, t, act);
	}
	flushBatch(Nor, _MatNor);
	flushBatch(Add, _MatAdd);

	// the symbols: bases, lights, logos, rings
	for (uint i = 0; i < NbSpireDefs; ++i)
		if (shown(i))
			drawMark(i, zoomX(_BaseX[i]), zoomY(_BaseY[i]), R, t, (float)i * 0.37f);
	flushBatch(Nor, _MatNor);
	flushBatch(Add, _MatAdd);
	drawLogos();
	// the selection, in four corners that blink once a second
	if (_Selected >= 0 && shown(_Selected))
	{
		const float x = zoomX(_BaseX[_Selected]), y = zoomY(_BaseY[_Selected]), r = R * 1.9f, l = R * 0.7f;
		const float blink = 0.5f + 0.5f * (float)cos(t * Tau);
		const float sgn[4][2] = { { -1, -1 }, { 1, -1 }, { 1, 1 }, { -1, 1 } };
		for (uint k = 0; k < 4; ++k)
		{
			const float a = sgn[k][0], b = sgn[k][1];
			_Pts.resize(3);
			_Pts[0].X = x + a * r;
			_Pts[0].Y = y + b * (r - l);
			_Pts[1].X = x + a * r;
			_Pts[1].Y = y + b * r;
			_Pts[2].X = x + a * (r - l);
			_Pts[2].Y = y + b * r;
			_Pts[0].U = _Pts[1].U = _Pts[2].U = 0.f;
			ribbon(Top, _Pts, 2.f, CRGBA(255, 255, 255), blink, false);
		}
	}
	flushBatch(Top, _MatNor);

	// the names
	refreshStrings((uint32)std::max(6.f, floor(nameSize() * _Sc * _ScaleUI + 0.5f)));
	drawNames(R);
}

//============================================================================================================
// the overlay of the map window
//============================================================================================================
bool CGroupSpireMap::setOverlay(const SMap *map)
{
	if (map == NULL)
		return false;
	_Overlay = true;
	_NamesZoom = 3.f;
	// as large as in the spires window (420 for the picture): the zoom does the rest, so the lines keep their widths
	_Sc = 0.7f;
	if (!_Built)
		buildLands();
	if (!_Built)
		return false;
	if (map->Name == "world")
	{
		setView(-1, false);
		return true;
	}
	// the map of a town is a part of the map of its land
	for (uint l = 0; l < _Lands.size(); ++l)
		if (_Lands[l].Key == map->ContinentName)
		{
			setView((sint)l, false);
			if (_Lands[l].Map == map)
				return true;
			// a town without a spire stays as it is
			for (uint i = 0; i < NbSpireDefs; ++i)
			{
				CVector2f pos(0.f, 0.f);
				if (overlaySpire(i, pos) && pos.x >= std::min(map->MinX, map->MaxX) && pos.x <= std::max(map->MinX, map->MaxX)
					&& pos.y >= std::min(map->MinY, map->MaxY) && pos.y <= std::max(map->MinY, map->MaxY))
					return true;
			}
			return false;
		}
	return false;
}

//============================================================================================================
void CGroupSpireMap::overlayBounds(CVector2f &northWest, CVector2f &southEast) const
{
	if (_View >= 0)
	{
		const SLand &l = _Lands[_View];
		northWest.set(l.X0, l.Y1);
		southEast.set(l.X1, l.Y0);
	}
	else if (_WorldMap != NULL)
	{
		northWest.set(std::min(_WorldMap->MinX, _WorldMap->MaxX), std::max(_WorldMap->MinY, _WorldMap->MaxY));
		southEast.set(std::max(_WorldMap->MinX, _WorldMap->MaxX), std::min(_WorldMap->MinY, _WorldMap->MaxY));
	}
}

//============================================================================================================
bool CGroupSpireMap::overlaySpire(uint i, CVector2f &pos) const
{
	if (!_Built || !shown(i))
		return false;
	CVector2f nw(0.f, 0.f), se(0.f, 0.f);
	overlayBounds(nw, se);
	pos.x = nw.x + (se.x - nw.x) * (_BaseX[i] - _FitBox[0]) / _FitBox[2];
	pos.y = nw.y + (se.y - nw.y) * (_BaseY[i] - _FitBox[1]) / _FitBox[3];
	return true;
}

//============================================================================================================
void CGroupSpireMap::drawOverlay(const SRect &element, const SRect &clip, float left, float top, float right, bool pointerIn, const std::vector<SRect> &labels)
{
	if (Driver == NULL || !_Built || right <= left || !readStates())
		return;
	createAssets();
	if (_MatNor.empty() || _MatAdd.empty())
		return;
	CViewRenderer &vr = *CViewRenderer::getInstance();
	vr.getScreenSize(_ScreenW, _ScreenH);
	_ScaleUI = vr.getInterfaceScale();
	_Alpha = (float)CWidgetManager::getInstance()->getGlobalColorForContent().A / 255.f;

	// the picture lies on the map that is shown
	_OriginX = element.X;
	_OriginY = element.Y + element.H;
	_Zoom = (right - left) / (_FitBox[2] * _Sc);
	_PanX = (left - _OriginX) / _Sc - _FitBox[0] * _Zoom;
	_PanY = (_OriginY - top) / _Sc - _FitBox[1] * _Zoom;

	// clipped to what is visible of the map
	const float bottom = top - _FitBox[3] * _Zoom * _Sc;
	const float x0 = std::max(clip.X, left), x1 = std::min(clip.X + clip.W, right);
	const float y0 = std::max(clip.Y, bottom), y1 = std::min(clip.Y + clip.H, top);
	if (x1 <= x0 || y1 <= y0)
		return;
	_VisL = (x0 - _OriginX) / _Sc;
	_VisR = (x1 - _OriginX) / _Sc;
	_VisT = (_OriginY - y1) / _Sc;
	_VisB = (_OriginY - y0) / _Sc;
	vr.flush();
	const CScissor oldScissor = Driver->getScissor();
	CScissor sc;
	sc.X = x0 / (float)_ScreenW;
	sc.Y = y0 / (float)_ScreenH;
	sc.Width = (x1 - x0) / (float)_ScreenW;
	sc.Height = (y1 - y0) / (float)_ScreenH;
	Driver->setScissor(sc);

	_Hover = -1;
	CViewPointerBase *pointer = CWidgetManager::getInstance()->getPointer();
	if (pointerIn && pointer != NULL)
	{
		sint32 px = 0, py = 0;
		pointer->getPointerPos(px, py);
		_Hover = hitSpire(((float)px - _OriginX) / _Sc, (_OriginY - (float)py) / _Sc);
	}

	_Texts.clear();
	_Logos.clear();
	for (uint b = 0; b < NbBatches; ++b)
		_Quads[b].clear();
	_Labels.clear();
	for (uint i = 0; i < labels.size(); ++i)
	{
		const SRect r = { (labels[i].X - _OriginX) / _Sc, (_OriginY - labels[i].Y - labels[i].H) / _Sc, labels[i].W / _Sc, labels[i].H / _Sc };
		_Labels.push_back(r);
	}

	// the shade that makes the lights stand out, as in the spires window
	{
		const float xs[4] = { _VisL, _VisR, _VisR, _VisL }, ys[4] = { _VisB, _VisB, _VisT, _VisT };
		const CRGBA c(14, 10, 24, (uint8)(255.f * (_View < 0 ? 0.42f : 0.3f) * _Alpha));
		quad(Nor, xs, ys, WhiteU, WhiteV, WhiteU, WhiteV, c, c, c, c);
		flushBatch(Nor, _MatNor);
	}
	const double t = (double)(CTime::getLocalTime() % 100000000) * 0.001;
	drawSpires(t, 8.f / _Sc * std::min(1.7f, (float)pow(std::max(1.f, _Zoom), 0.6f)));
	drawTexts();
	Driver->setScissor(oldScissor);
}

//============================================================================================================
void CGroupSpireMap::draw()
{
	CViewRenderer &vr = *CViewRenderer::getInstance();
	// nothing to draw when the screen is minimized
	if (vr.isMinimized() || Driver == NULL)
		return;
	createAssets();
	if (_MatNor.empty() || _MatAdd.empty() || _MatMap.empty())
		return;
	if (!_Built)
		buildLands();

	sint32 oldX, oldY, oldW, oldH;
	makeNewClip(oldX, oldY, oldW, oldH);

	vr.getScreenSize(_ScreenW, _ScreenH);
	_ScaleUI = vr.getInterfaceScale();
	_Alpha = (float)CWidgetManager::getInstance()->getGlobalColorForContent().A / 255.f;
	layout();

	// what is behind and the children first, so that everything is flushed before the drawing here
	CInterfaceGroup::draw();
	vr.flush();

	// the picture, clipped to the clip of the element
	sint32 cx, cy, cw, ch;
	vr.getClipWindow(cx, cy, cw, ch);
	const float side = Pic * _Sc;
	const float x0 = std::max((float)cx, _OriginX), x1 = std::min((float)(cx + cw), _OriginX + side);
	const float y0 = std::max((float)cy, _OriginY - side), y1 = std::min((float)(cy + ch), _OriginY);
	if (x1 > x0 && y1 > y0)
	{
		const CScissor oldScissor = Driver->getScissor();
		CScissor sc;
		sc.X = x0 / (float)_ScreenW;
		sc.Y = y0 / (float)_ScreenH;
		sc.Width = (x1 - x0) / (float)_ScreenW;
		sc.Height = (y1 - y0) / (float)_ScreenH;
		Driver->setScissor(sc);

		if (_MapTF == NULL && !_MapFailed && _Built)
			_MapFailed = !loadMapTexture(_View < 0 ? _WorldMap : _Lands[_View].Map);
		const bool haveList = readStates();
		const double t = (double)(CTime::getLocalTime() % 100000000) * 0.001;

		// what is under the pointer
		_Hover = _HoverLand = -1;
		CViewPointerBase *pointer = CWidgetManager::getInstance()->getPointer();
		if (pointer != NULL && _Built && !(_Dragging && _Moved))
		{
			float mx, my;
			sint32 pointerX = 0, pointerY = 0;
			pointer->getPointerPos(pointerX, pointerY);
			if (isIn(pointerX, pointerY) && mouseToPicture(pointerX, pointerY, mx, my)
				&& CWidgetManager::getInstance()->getCurrentWindowUnder() == CWidgetManager::getInstance()->getWindow(this))
			{
				if (haveList)
					_Hover = hitSpire(mx, my);
				if (_Hover < 0)
					_HoverLand = hitLand(mx, my);
			}
		}

		const float R = 8.f / _Sc * std::min(1.7f, (float)pow(_Zoom, 0.6));	// 8 of the interface, the same on every map
		_Texts.clear();
		_Logos.clear();
		for (uint b = 0; b < NbBatches; ++b)
			_Quads[b].clear();

		// the background and the map
		{
			const float xs[4] = { 0.f, Pic, Pic, 0.f }, ys[4] = { Pic, Pic, 0.f, 0.f };
			const CRGBA c(18, 13, 8, (uint8)(255.f * _Alpha));
			quad(Nor, xs, ys, WhiteU, WhiteV, WhiteU, WhiteV, c, c, c, c);
			flushBatch(Nor, _MatNor);
		}
		if (_MapTF != NULL)
		{
			const float bx = zoomX(_FitBox[0]), by = zoomY(_FitBox[1]), bw = _FitBox[2] * _Zoom, bh = _FitBox[3] * _Zoom;
			const float xs[4] = { bx, bx + bw, bx + bw, bx }, ys[4] = { by + bh, by + bh, by, by };
			const CRGBA c(255, 255, 255, (uint8)(255.f * _Alpha));
			quad(Nor, xs, ys, 0.f, 0.f, _URatio, _VRatio, c, c, c, c);
			// the quad is drawn upside down in uv terms: the top of the picture has v = 0
			CQuadColorUV &q = _Quads[Nor].back();
			q.Uv0.set(0.f, _VRatio);
			q.Uv1.set(_URatio, _VRatio);
			q.Uv2.set(_URatio, 0.f);
			q.Uv3.set(0.f, 0.f);
			flushBatch(Nor, _MatMap);
		}
		// the fog of war over the map; the links and the spires are drawn later, above it
		CUV fogTL, fogBR;
		UTextureMem *fogTx = _MapTF != NULL ? fogTexture(fogTL, fogBR) : NULL;
		if (fogTx != NULL)
		{
			const float bx = zoomX(_FitBox[0]), by = zoomY(_FitBox[1]), bw = _FitBox[2] * _Zoom, bh = _FitBox[3] * _Zoom;
			const float xs[4] = { bx, bx + bw, bx + bw, bx }, ys[4] = { by + bh, by + bh, by, by };
			const CRGBA c(255, 255, 255, (uint8)(255.f * _Alpha));
			quad(Nor, xs, ys, 0.f, 0.f, 1.f, 1.f, c, c, c, c);
			CQuadColorUV &q = _Quads[Nor].back();
			q.Uv0.set(fogTL.U, fogBR.V);
			q.Uv1.set(fogBR.U, fogBR.V);
			q.Uv2.set(fogBR.U, fogTL.V);
			q.Uv3.set(fogTL.U, fogTL.V);
			_MatFog.setTexture(0, fogTx);
			flushBatch(Nor, _MatFog);
		}
		{
			const float xs[4] = { 0.f, Pic, Pic, 0.f }, ys[4] = { Pic, Pic, 0.f, 0.f };
			const CRGBA c(14, 10, 24, (uint8)(255.f * (_View < 0 ? 0.42f : 0.3f) * _Alpha));
			quad(Nor, xs, ys, WhiteU, WhiteV, WhiteU, WhiteV, c, c, c, c);
			flushBatch(Nor, _MatNor);
		}
		// the land under the pointer on the world map: the map again, brighter, with its outline and its name
		if (_HoverLand >= 0 && _MapTF != NULL)
		{
			const SLand &land = _Lands[_HoverLand];
			if (!land.Tris.empty())
			{
				_TrisOut.resize(land.Tris.size() / 3);
				for (uint k = 0; k < _TrisOut.size(); ++k)
				{
					CTriangleColorUV &tr = _TrisOut[k];
					CVector *vs[3] = { &tr.V0, &tr.V1, &tr.V2 };
					CUV *uvs[3] = { &tr.Uv0, &tr.Uv1, &tr.Uv2 };
					CRGBA *cs[3] = { &tr.Color0, &tr.Color1, &tr.Color2 };
					for (uint j = 0; j < 3; ++j)
					{
						const CVector2f &p = land.Tris[k * 3 + j];
						float sx, sy;
						toScreen(zoomX(p.x), zoomY(p.y), sx, sy);
						vs[j]->set(sx / (float)_ScreenW, sy / (float)_ScreenH, 0.f);
						uvs[j]->set(p.x / Pic * _URatio, p.y / Pic * _VRatio);
						*cs[j] = CRGBA(255, 255, 255, (uint8)(255.f * _Alpha));
					}
				}
				Driver->drawTriangles(_TrisOut, _MatMap);
				if (fogTx != NULL)
				{
					// its fog again (the texture covers the whole world map)
					for (uint k = 0; k < _TrisOut.size(); ++k)
					{
						CTriangleColorUV &tr = _TrisOut[k];
						CUV *uvs[3] = { &tr.Uv0, &tr.Uv1, &tr.Uv2 };
						for (uint j = 0; j < 3; ++j)
							uvs[j]->set(land.Tris[k * 3 + j].x / Pic, land.Tris[k * 3 + j].y / Pic);
					}
					Driver->drawTriangles(_TrisOut, _MatFog);
				}
				// the 12% of darkness the picture keeps
				for (uint k = 0; k < _TrisOut.size(); ++k)
				{
					CTriangleColorUV &tr = _TrisOut[k];
					tr.Uv0.set(WhiteU, WhiteV);
					tr.Uv1.set(WhiteU, WhiteV);
					tr.Uv2.set(WhiteU, WhiteV);
					tr.Color0 = tr.Color1 = tr.Color2 = CRGBA(14, 10, 24, (uint8)(255.f * 0.12f * _Alpha));
				}
				Driver->drawTriangles(_TrisOut, _MatNor);
			}
			_Pts.clear();
			for (uint k = 0; !land.Zone.empty() && k <= land.Zone.size(); ++k)
			{
				SPt3 p;
				p.X = zoomX(land.Zone[k % land.Zone.size()].x);
				p.Y = zoomY(land.Zone[k % land.Zone.size()].y);
				p.U = 0.f;
				_Pts.push_back(p);
			}
			ribbon(Nor, _Pts, 1.6f, CRGBA(255, 255, 255), 1.f, false);
		}
		flushBatch(Nor, _MatNor);
		// (the texture can be deleted while this window is closed)
		if (fogTx != NULL)
			_MatFog.setTexture(0, NULL);

		if (haveList && _Built)
			drawSpires(t, R);
		if (_HoverLand >= 0)
		{
			const SLand &land = _Lands[_HoverLand];
			text(land.Title, zoomX(land.Center.x), std::max(48.f / _Sc, zoomY(land.Center.y)), 14.f / _Sc, true, CRGBA(255, 238, 194), true);
		}
		drawTexts();

		Driver->setScissor(oldScissor);
	}
	restoreClip(oldX, oldY, oldW, oldH);
}

//============================================================================================================
// CGroupSpireMark
//============================================================================================================
CGroupSpireMark::CGroupSpireMark(const TCtorParam &param)
: CGroupSpireMap(param), _Spire(0)
{
}

bool CGroupSpireMark::parse(xmlNodePtr cur, CInterfaceGroup *parentGroup)
{
	if (!CGroupSpireMap::parse(cur, parentGroup))
		return false;
	CXMLAutoPtr spire((const char *)xmlGetProp(cur, (xmlChar *)"spire"));
	if (spire)
		fromString((const char *)spire, _Spire);
	CXMLAutoPtr state((const char *)xmlGetProp(cur, (xmlChar *)"state"));
	if (state)
		_StateName = (const char *)state;
	return true;
}

// a state to show without a spire
bool CGroupSpireMark::nameToState(SState &o) const
{
	static const struct { const char *Name; sint S, Own; float K, R; bool Hot; } states[] =
	{
		{ "later", SState::Later, 0, 0.f, 0.f, false },
		{ "closed", SState::Shut, 0, 0.f, 0.f, false },
		{ "open", SState::Open, 0, 0.f, 0.f, false },
		{ "building", SState::Build, 0, 4.f, 2.f, false },
		{ "kami", SState::On, 1, 0.f, 0.f, false },
		{ "karavan", SState::On, 2, 0.f, 0.f, false },
		{ "contested", SState::On, 1, 0.f, 0.f, true },
	};
	for (uint i = 0; i < sizeof(states) / sizeof(states[0]); ++i)
		if (_StateName == states[i].Name)
		{
			o.S = states[i].S;
			o.Own = states[i].Own;
			o.K = states[i].K;
			o.R = states[i].R;
			o.Goal = 10.f;
			o.Hot = states[i].Hot;
			return true;
		}
	return false;
}

void CGroupSpireMark::draw()
{
	CViewRenderer &vr = *CViewRenderer::getInstance();
	if (vr.isMinimized() || Driver == NULL)
		return;
	createAssets();
	if (_MatNor.empty() || _MatAdd.empty())
		return;
	uint i = 0;
	if (_Spire > 0)
	{
		i = (uint)_Spire - 1;
		if (i >= NbSpireDefs || !readStates())
			return;
	}
	else if (!nameToState(_State[0]))
		return;

	vr.flush();		// what is behind it first
	vr.getScreenSize(_ScreenW, _ScreenH);
	_ScaleUI = vr.getInterfaceScale();
	_Alpha = (float)CWidgetManager::getInstance()->getGlobalColorForContent().A / 255.f;
	// one unit of the drawing is one of the interface, its origin is the middle of the element
	_Sc = 1.f;
	_OriginX = (float)_XReal + (float)_WReal * 0.5f;
	_OriginY = (float)_YReal + (float)_HReal * 0.5f;
	_Texts.clear();
	_Logos.clear();
	for (uint b = 0; b < NbBatches; ++b)
		_Quads[b].clear();

	// the clip of what it is in, not its own: the lights are larger than the symbol
	sint32 cx, cy, cw, ch;
	vr.getClipWindow(cx, cy, cw, ch);
	const CScissor oldScissor = Driver->getScissor();
	CScissor sc;
	sc.X = (float)cx / (float)_ScreenW;
	sc.Y = (float)cy / (float)_ScreenH;
	sc.Width = (float)cw / (float)_ScreenW;
	sc.Height = (float)ch / (float)_ScreenH;
	Driver->setScissor(sc);

	const double t = (double)(CTime::getLocalTime() % 100000000) * 0.001;
	drawMark(i, 0.f, 0.f, (float)std::min(_WReal, _HReal) * 0.4f, t, (float)i * 0.37f);
	flushBatch(Nor, _MatNor);
	flushBatch(Add, _MatAdd);
	drawLogos();
	flushBatch(Top, _MatNor);

	Driver->setScissor(oldScissor);
}

//============================================================================================================
// CGroupSpireBannerFx: the lights of the banner "a spire was raised" (spire_banner.h)
//============================================================================================================
namespace
{
	namespace B = CSpireBanner::Banner;

	// the elements of the window spire_banner (spires.xml)
	const char *BannerScenePlinth = "ui:interface:spire_banner:header_opened:plinth:scene";
	const char *BannerSceneReveal = "ui:interface:spire_banner:header_opened:reveal:scene";

	float smooth(double a, double b, double x)
	{
		const double v = std::min(1.0, std::max(0.0, (x - a) / (b - a)));
		return (float)(v * v * (3.0 - 2.0 * v));
	}

	CRGBA sideLight(uint side)
	{
		return side == SpireSideKaravan ? B::KaravanLight : B::KamiLight;
	}
}

CGroupSpireBannerFx::CGroupSpireBannerFx(const TCtorParam &param)
: CGroupSpireMap(param), _Front(false), _Serial(0), _LastW(0.f), _LastH(0.f), _FxStarted(false), _FxModels(false), _Plinth(NULL), _Reveal(NULL)
{
	for (uint i = 0; i < 3; ++i)
		_Text[i] = NULL;
}

bool CGroupSpireBannerFx::parse(xmlNodePtr cur, CInterfaceGroup *parentGroup)
{
	if (!CGroupSpireMap::parse(cur, parentGroup))
		return false;
	CXMLAutoPtr layer((const char *)xmlGetProp(cur, (xmlChar *)"layer"));
	_Front = layer && std::string((const char *)layer) == "front";
	return true;
}

//============================================================================================================
// the geometry of the banner from the size of the screen (interface units)
void CGroupSpireBannerFx::geometry(SGeom &g) const
{
	uint32 w = 0, h = 0;
	CViewRenderer::getInstance()->getScreenSize(w, h);
	g.W = (float)std::max<uint32>(w, 1);
	g.H = (float)std::max<uint32>(h, 1);
	g.Cx = g.W * 0.5f;
	g.SpireTop = B::SpireTop * g.H;
	g.SpireH = B::SpireHeight * g.H;
	g.BaseY = g.SpireTop + g.SpireH;
	g.FrameH = g.SpireH / B::FrameFill;
	g.FrameW = g.FrameH * B::FrameAspect;
	g.FrameX = g.Cx - g.FrameW * 0.5f;
	g.FrameTop = g.SpireTop + g.SpireH * 0.5f - g.FrameH * 0.5f;
	g.U = std::max(g.W, B::MinWidth);
	g.S = g.H / 1027.f;
}

//============================================================================================================
// once a frame, by the layer at the back: the clock, the window, the 3D scenes, the texts
void CGroupSpireBannerFx::checkCoords()
{
	if (!_Front && CSpireBanner::active())
	{
		CSpireBanner::tick();
		if (CSpireBanner::active())
		{
			SGeom g;
			geometry(g);
			layout(g, CSpireBanner::time());
		}
	}
	CGroupSpireMap::checkCoords();
}

//============================================================================================================
// the scenes of the window: the shapes of the side (the other waits out of sight)
void CGroupSpireBannerFx::setup3D(const SGeom & /* g */)
{
	const bool karavan = CSpireBanner::show().Side == SpireSideKaravan;
	const std::string reveal = BannerSceneReveal;
	CInterface3DShape *kami = dynamic_cast<CInterface3DShape *>(CWidgetManager::getInstance()->getElementFromId(reveal + ":kami"));
	CInterface3DShape *kara = dynamic_cast<CInterface3DShape *>(CWidgetManager::getInstance()->getElementFromId(reveal + ":karavan"));
	if (kami != NULL)
		kami->setPosX(karavan ? 5000.f : 0.f);
	if (kara != NULL)
		kara->setPosX(karavan ? 0.f : 5000.f);
	// the effect of the bonus waits for the Hit (light3D)
	CInterface3DFX *fx = dynamic_cast<CInterface3DFX *>(CWidgetManager::getInstance()->getElementFromId(reveal + ":fx"));
	if (fx != NULL && fx->getStarted())
		fx->setStarted(false);
	_FxStarted = false;
	_FxModels = false;
}

//============================================================================================================
// the light on the models: dim while the spire is built, very bright at the Hit, then the light of a spire that stands; and the
// effect of its bonus from the Hit on, the one it has in the world (as in spires.lua)
void CGroupSpireBannerFx::light3D(double t)
{
	const CSpireBanner::SShow &show = CSpireBanner::show();
	const bool karavan = show.Side == SpireSideKaravan;
	const float lit = smooth(B::Hit - 0.3, B::Hit + 0.1, t);
	const float burst = t > B::Hit ? (float)exp(-(t - B::Hit) * B::GlowDecay) : 0.f;
	const CRGBA stands = karavan ? B::KaravanStands : B::KamiStands;
	const float build[3] = { (float)B::BuildLight.R, (float)B::BuildLight.G, (float)B::BuildLight.B };
	const float full[3] = { (float)stands.R, (float)stands.G, (float)stands.B };
	sint32 c[3];
	for (uint k = 0; k < 3; ++k)
		c[k] = std::min(255, (sint32)(build[k] + (full[k] - build[k]) * lit + 60.f * burst));
	const char *scenes[2] = { BannerScenePlinth, BannerSceneReveal };
	for (uint i = 0; i < 2; ++i)
	{
		CInterface3DLight *l = dynamic_cast<CInterface3DLight *>(CWidgetManager::getInstance()->getElementFromId(std::string(scenes[i]) + ":lgt"));
		if (l == NULL)
			continue;
		l->setColR(c[0]);
		l->setColG(c[1]);
		l->setColB(c[2]);
	}
	if (!_FxStarted && t >= B::Hit && show.Spire < NbSpireDefs)
	{
		_FxStarted = true;
		static const char *const names[] = { "TotemStatsHP", "TotemStatsSap", "TotemStatsSta", "TotemStatsFoc", "TotemRegenHP", "TotemRegenSap",
			"TotemRegenSta", "TotemRegenFoc", "TotemHarvestAgg", "TotemHarvestQty", "TotemHarvestZRs", "TotemCraftSuc", "TotemMiscMov", "TotemCombatRes",
			"TotemCombatPar", "TotemCombatCri", "TotemCombatMagOff", "TotemCombatMagDef", "TotemCombatMROff", "TotemCombatMRSpd", "TotemCombatDS", "TotemCombatArm" };
		const std::string bonus = spireDefs()[show.Spire].Bonus;
		uint number = bonus == "TotemCombatPoZ" ? 21 : 0;
		for (uint i = 0; i < sizeof(names) / sizeof(names[0]); ++i)
			if (bonus == names[i])
				number = i + 1;
		CInterface3DFX *fx = dynamic_cast<CInterface3DFX *>(CWidgetManager::getInstance()->getElementFromId(std::string(BannerSceneReveal) + ":fx"));
		if (fx != NULL && number != 0)
		{
			fx->setName(NLMISC::toString("spire_fx_%s_%02u.ps", karavan ? "ca" : "ka", number));
			fx->setStarted(true);
			// the effect has its own spire and plinth in it (as in the world): it takes over from ours, behind the flash
			_FxModels = fx->getStarted();
			if (_FxModels)
			{
				const char *shapes[2] = { ":kami", ":karavan" };
				for (uint i = 0; i < 2; ++i)
				{
					CInterface3DShape *shape = dynamic_cast<CInterface3DShape *>(CWidgetManager::getInstance()->getElementFromId(std::string(BannerSceneReveal) + shapes[i]));
					if (shape != NULL)
						shape->setPosX(5000.f);
				}
			}
		}
	}
}

void CGroupSpireBannerFx::layout(const SGeom &g, double t)
{
	CInterfaceGroup *root = _Parent;
	if (root == NULL)
		return;
	const CSpireBanner::SShow &show = CSpireBanner::show();
	const double hit = show.Fight ? B::FightHit : B::Hit;
	const float out = 1.f - smooth(B::FadeOutStart, B::End, t);
	const bool on = t >= 0.0 && t < B::End;
	// the models cannot fade: a light swells over them at the end and they are gone behind it
	const bool models = on && !show.Fight && t < B::Vanish;

	if (_Plinth == NULL)
		_Plinth = root->getGroup("plinth");
	if (_Reveal == NULL)
		_Reveal = root->getGroup("reveal");
	for (uint i = 0; i < 3; ++i)
		if (_Text[i] == NULL)
		{
			static const char *ids[3] = { "ta", "tb", "tc" };
			_Text[i] = dynamic_cast<NLGUI::CViewText *>(root->getView(ids[i]));
		}

	const sint32 sw = (sint32)g.W, sh = (sint32)g.H;
	// the window and its content cover the screen (the interface centres a window that it opens for the first time)
	if (root->getParent() != NULL)
	{
		CInterfaceGroup *win = root->getParent();
		// a container is placed from the bottom of the screen once it has been laid out
		const sint32 y = (win->getParentPosRef() & Hotspot_Bx) ? sh : 0;
		if (win->getX() != 0 || win->getY() != y)
		{
			win->setX(0);
			win->setY(y);
			win->invalidateCoords();
		}
	}

	const bool resized = g.W != _LastW || g.H != _LastH;
	if (resized)
	{
		_LastW = g.W;
		_LastH = g.H;
		root->setW(sw);
		root->setH(sh);
		root->invalidateCoords();
		if (root->getParent() != NULL)
		{
			root->getParent()->setW(sw);
			root->getParent()->setH(sh);
			root->getParent()->invalidateCoords();
		}
	}

	// the 3D plinth and spire: appear and grow from the bottom of their frame up, and vanish in a light at the end
	if (_Plinth != NULL && _Reveal != NULL)
	{
		const sint32 fx = (sint32)g.FrameX, fw = (sint32)g.FrameW, fh = (sint32)g.FrameH, ftop = (sint32)g.FrameTop;
		const float plinth = on && !show.Fight ? smooth(B::PlinthIn0, B::PlinthIn1, t) : 0.f;
		const float grow = on && !show.Fight ? smooth(B::GrowStart, B::Hit, t) : 0.f;
		// the plinth shows the bottom of its frame up to the top of the plinth, the spire the rest
		const float plinthTop = B::RevealFrom;
		const sint32 ph = (sint32)(g.FrameH * B::PlinthShow * plinth);
		const sint32 rh = (sint32)(g.FrameH * (plinthTop + (1.f - plinthTop) * grow));

		const bool plinthOn = models && !_FxModels && plinth > 0.001f && ph > 0;
		const bool revealOn = models && grow > 0.001f && rh > 0;
		if (_Plinth->getActive() != plinthOn)
			_Plinth->setActive(plinthOn);
		if (_Reveal->getActive() != revealOn)
			_Reveal->setActive(revealOn);

		if (plinthOn)
		{
			// anchored at the bottom of the frame: its top moves up
			_Plinth->setX(fx);
			_Plinth->setY(-(ftop + fh - ph));
			_Plinth->setW(fw);
			_Plinth->setH(ph);
			_Plinth->invalidateCoords();
		}
		if (revealOn)
		{
			_Reveal->setX(fx);
			_Reveal->setY(-(ftop + fh - rh));
			_Reveal->setW(fw);
			_Reveal->setH(rh);
			_Reveal->invalidateCoords();
		}
		if (resized || _Serial != CSpireBanner::serial())
		{
			// the scenes keep the size of the whole frame, anchored at the bottom of their group (what is above the group is cut)
			CInterfaceGroup *scenes[2] = { dynamic_cast<CInterfaceGroup *>(CWidgetManager::getInstance()->getElementFromId(BannerScenePlinth)), dynamic_cast<CInterfaceGroup *>(CWidgetManager::getInstance()->getElementFromId(BannerSceneReveal)) };
			for (uint i = 0; i < 2; ++i)
				if (scenes[i] != NULL)
				{
					scenes[i]->setW(fw);
					scenes[i]->setH(fh);
					scenes[i]->invalidateCoords();
				}
		}
		if (plinthOn || revealOn)
			light3D(t);
		// the models turn
		const float rot = (float)(B::SpinPerSecond * std::max(0.0, t));
		const char *shapes[3] = { "ui:interface:spire_banner:header_opened:plinth:scene:socle", "ui:interface:spire_banner:header_opened:reveal:scene:kami", "ui:interface:spire_banner:header_opened:reveal:scene:karavan" };
		if (plinthOn || revealOn)
			for (uint i = 0; i < 3; ++i)
			{
				CInterface3DShape *shape = dynamic_cast<CInterface3DShape *>(CWidgetManager::getInstance()->getElementFromId(shapes[i]));
				if (shape != NULL)
					shape->setRotZ(rot);
			}
	}

	// the texts
	const bool newBanner = _Serial != CSpireBanner::serial();
	if (newBanner)
	{
		_Serial = CSpireBanner::serial();
		setup3D(g);
		const float sizes[3] = { B::FontA, B::FontB, B::FontC };
		const sint mins[3] = { B::FontMinA, B::FontMinB, B::FontMinC };
		const float gaps[3] = { 0.f, B::GapAB, B::GapBC };
		const float top = (show.Fight ? B::FightTextTop : B::TextTop) * g.H;
		float centre = 0.f;
		for (uint i = 0; i < 3; ++i)
		{
			if (_Text[i] == NULL)
				continue;
			const sint size = std::max(mins[i], (sint)floor(sizes[i] * g.U + 0.5f));
			if (i == 0)
				centre = top + 0.5f * (float)size;
			else
				centre += gaps[i] * g.U;
			_Text[i]->setFontName("title");
			_Text[i]->setFontSize(size, false);
			_Text[i]->setText(CSpireBanner::line(i));
			_Text[i]->setX(0);
			_Text[i]->setY(-(sint32)(centre - 0.6f * (float)size));
			_Text[i]->invalidateCoords();
		}
	}
	const NLMISC::CRGBA text = show.Side == SpireSideKaravan ? B::KaravanText : B::KamiText;
	for (uint i = 0; i < 3; ++i)
	{
		if (_Text[i] == NULL)
			continue;
		const float a = on ? smooth(hit + B::TextDelay[i], hit + B::TextDelay[i] + B::TextFade, t) * out : 0.f;
		NLMISC::CRGBA c = i == 1 ? text : B::TextWhite;
		c.A = (uint8)(std::min(1.f, std::max(0.f, a)) * 255.f + 0.5f);
		_Text[i]->setColor(c);
		_Text[i]->setShadowColor(NLMISC::CRGBA(0, 0, 0, (uint8)((uint)c.A * c.A / 255)));
	}
}

//============================================================================================================
// an ellipse of light (the picture of glow())
void CGroupSpireBannerFx::ellipse(sint batch, float x, float y, float rx, float ry, const CRGBA &col, float a)
{
	if (rx <= 0.f || ry <= 0.f || a <= 0.f)
		return;
	const float xs[4] = { x - rx, x + rx, x + rx, x - rx }, ys[4] = { y + ry, y + ry, y - ry, y - ry };
	const CRGBA c = withAlpha(col, a, 1.f);
	quad(batch, xs, ys, GlowU0, GlowV0, GlowU1, GlowV1, c, c, c, c);
}

//============================================================================================================
// a flat ring seen from the side, w wide (the picture of ribbon())
void CGroupSpireBannerFx::ringOfLight(float x, float y, float r, float w, const CRGBA &col, float a)
{
	if (a <= 0.f)
		return;
	const float flat = 0.26f, r0 = std::max(0.f, r - w), r1 = r + w;
	const CRGBA c = withAlpha(col, a, 1.f);
	const uint n = 64;
	for (uint i = 0; i < n; ++i)
	{
		const float a0 = Tau * (float)i / (float)n, a1 = Tau * (float)(i + 1) / (float)n;
		const float xs[4] = { x + cosf(a0) * r1, x + cosf(a1) * r1, x + cosf(a1) * r0, x + cosf(a0) * r0 };
		const float ys[4] = { y + sinf(a0) * r1 * flat, y + sinf(a1) * r1 * flat, y + sinf(a1) * r0 * flat, y + sinf(a0) * r0 * flat };
		quad(Add, xs, ys, LineU, LineV0, LineU, LineV1, c, c, c, c);
	}
}

//============================================================================================================
void CGroupSpireBannerFx::draw()
{
	if (!CSpireBanner::active())
		return;
	CViewRenderer &vr = *CViewRenderer::getInstance();
	if (vr.isMinimized() || Driver == NULL)
		return;
	const double t = CSpireBanner::time();
	if (t < 0.0 || t >= B::End)
		return;
	createAssets();
	if (_MatNor.empty() || _MatAdd.empty())
		return;

	vr.flush();		// what is behind it first
	SGeom g;
	geometry(g);
	_ScreenW = (uint32)g.W;
	_ScreenH = (uint32)g.H;
	_Alpha = 1.f;
	_Sc = 1.f;
	// the drawing is in interface units from the top left corner of the screen, y down
	_OriginX = 0.f;
	_OriginY = g.H;
	_Texts.clear();
	for (uint b = 0; b < NbBatches; ++b)
		_Quads[b].clear();

	if (_Front)
		drawFront(g, t);
	else
		drawBack(g, t);
	flushBatch(Nor, _MatNor);
	flushBatch(Add, _MatAdd);
}

//============================================================================================================
// behind the 3D models: the dark shade behind the spire, the light on the ground
void CGroupSpireBannerFx::drawBack(const SGeom &g, double t)
{
	const CSpireBanner::SShow &show = CSpireBanner::show();
	if (show.Fight)
		return;
	const float out = 1.f - smooth(B::FadeOutStart, B::End, t);
	const CRGBA shade(8, 6, 18);
	const float a = smooth(0.0, B::ShadeIn, t) * out;
	// strongest behind the spire, fading to nothing at its edges: stacked soft ellipses, no rectangle
	const float cy = B::ShadeCentreY * g.H;
	ellipse(Nor, g.Cx, cy, B::ShadeRadiusX * g.W, B::ShadeRadiusY * g.H, shade, B::ShadeStrength * a);
	ellipse(Nor, g.Cx, cy, B::ShadeRadiusX * g.W * 0.55f, B::ShadeRadiusY * g.H * 0.6f, shade, 0.5f * a);
	// and a band from the top of the screen that fades down
	{
		const float bandH = B::ShadeTopEnd * g.H;
		const CRGBA c0(shade.R, shade.G, shade.B, (uint8)(B::ShadeTopStrength * a * 255.f + 0.5f)), c1(shade.R, shade.G, shade.B, 0);
		const float xs[4] = { 0.f, g.W, g.W, 0.f }, ys[4] = { 0.f, 0.f, bandH, bandH };
		quad(Nor, xs, ys, WhiteU, WhiteV, WhiteU, WhiteV, c0, c0, c1, c1);
	}
	// the light on the ground under the plinth
	const CRGBA light = sideLight(show.Side);
	const float ground = smooth(B::PlinthIn0, B::PlinthIn1, t) * out;
	ellipse(Add, g.Cx, g.BaseY, g.SpireH * 0.42f, g.SpireH * 0.07f, light, 0.30f * ground);
}

//============================================================================================================
// over the 3D models: the lights that stream in, the glowing edge, the flash, the beam, the ring, the embers
void CGroupSpireBannerFx::drawFront(const SGeom &g, double t)
{
	const CSpireBanner::SShow &show = CSpireBanner::show();
	const bool kami = show.Side != SpireSideKaravan;
	const CRGBA light = sideLight(show.Side);
	const float out = 1.f - smooth(B::FadeOutStart, B::End, t);
	const double hit = show.Fight ? B::FightHit : B::Hit;
	const double h = t - hit;

	// the flash, in the colour of the side: a soft ellipse over the upper middle of the screen
	if (h >= 0.0)
	{
		const float strength = (show.Fight ? B::FightFlash : 1.f) * B::FlashStrength * (float)exp(-h * B::FlashDecay) * out;
		const float cy = show.Fight ? (B::FightTextTop + 0.05f) * g.H : 0.25f * g.H;
		const float k = show.Fight ? 0.7f : 1.f;
		ellipse(Add, g.Cx, cy, 0.42f * g.W * k, 0.52f * g.H * k, light, 0.95f * strength);
		ellipse(Add, g.Cx, cy, 0.20f * g.W * k, 0.26f * g.H * k, CRGBA(255, 250, 225), 0.55f * strength);
	}
	if (show.Fight)
		return;

	const float p = smooth(B::GrowStart, B::Hit, t);
	const float frameBottom = g.FrameTop + g.FrameH;
	const float edgeY = frameBottom - g.FrameH * (B::RevealFrom + (1.f - B::RevealFrom) * p);
	const float topY = g.SpireTop;

	// the lights that stream in to the plinth, and to the growing edge, along curves that wind in
	const float flow = smooth(B::FlowStart, B::FlowStart + B::FlowFadeIn, t) * (1.f - smooth(B::Hit - 0.5, B::Hit, t)) * out;
	if (flow > 0.f)
	{
		const float baseX = g.Cx, plinthY = g.BaseY - g.SpireH * 0.07f;
		for (uint i = 0; i < B::Motes; ++i)
		{
			const float seed = (float)i * 7.13f;
			const float speed = 0.30f + 0.25f * rnd(seed);
			const float u = (float)fmod(t * speed + rnd(seed + 1.f), 1.0);
			const float ang = 3.14159265f * (-0.1f + 1.2f * rnd(seed + 2.f));
			const float r0 = (0.10f + 0.14f * rnd(seed + 3.f)) * g.U;
			const float tx = baseX, ty = (i & 1) ? std::min(plinthY, edgeY + g.SpireH * 0.05f) : plinthY;
			const float sx = baseX + cos(ang) * r0, sy = ty - sin(ang) * r0 * 0.55f;
			const float k = (float)pow(1.f - u, 1.7f);
			// winds in: the offset from the target turns as it shrinks
			const float turn = u * 1.7f * ((i % 3) ? 1.f : -1.f);
			const float ox = (sx - tx) * k, oy = (sy - ty) * k;
			const float cr = cos(turn), sr = sin(turn);
			const float x = tx + ox * cr - oy * sr, y = ty + (ox * sr + oy * cr) * 0.8f;
			const float a = env(u) * flow;
			const CRGBA col = kami ? ((i % 3) ? B::KamiLight : B::KamiGreen) : ((i % 3) ? B::KaravanLight : CRGBA(220, 255, 255));
			const float size = (3.f + 3.f * rnd(seed + 4.f)) * g.S;
			ellipse(Add, x, y, size * 3.f, size * 3.f, col, 0.35f * a);
			ellipse(Add, x, y, size, size, CRGBA(255, 250, 225), 0.9f * a);
		}
	}

	// the edge of light at the top of what is shown, while it grows
	if (p > 0.004f && p < 0.996f)
	{
		const float e = smooth(0.0, 0.08, p) * (1.f - smooth(0.92, 1.0, p));
		ellipse(Add, g.Cx, edgeY, g.SpireH * 0.30f, g.SpireH * 0.045f, light, 0.85f * e);
		ellipse(Add, g.Cx, edgeY, g.SpireH * 0.12f, g.SpireH * 0.02f, CRGBA(255, 250, 225), 0.9f * e);
	}

	// around the spire: a faint glow while it grows, a burst of it at the Hit
	{
		const float gl = 0.12f + 0.95f * smooth(B::Hit - 0.4, B::Hit + 0.1, t) + (h > 0.0 ? 0.9f * (float)exp(-h * B::GlowDecay) : 0.f);
		const float cy = topY + g.SpireH * 0.42f;
		ellipse(Add, g.Cx, cy, g.SpireH * 0.32f * (0.8f + 0.5f * gl), g.SpireH * 0.5f * (0.8f + 0.5f * gl), light, std::min(1.f, 0.30f * gl) * std::min(1.f, p * 3.f) * out);
	}

	if (h < 0.0)
		return;

	// the light in which the models vanish at the end
	{
		const float v = t < B::Vanish ? smooth(B::Vanish - B::VanishIn, B::Vanish, t) : 1.f - smooth(B::Vanish, B::Vanish + 0.6, t);
		const float cy = topY + g.SpireH * 0.5f;
		const float thin = t < B::Vanish ? 1.f : 0.35f + 0.65f * v;		// it closes to a thin line of light
		ellipse(Add, g.Cx, cy, g.SpireH * 0.55f * thin, g.SpireH * 0.75f, light, 0.8f * v);
		ellipse(Add, g.Cx, cy, g.SpireH * 0.26f * thin, g.SpireH * 0.62f, CRGBA(255, 250, 225), 0.75f * v);
	}

	// the beam of light upwards from the top of the spire
	const float b = (float)(h / B::RingLength);
	const float beamEnd = B::BeamLength / B::RingLength;
	if (b < beamEnd)
	{
		const float bm = std::min(1.f, std::min(1.f, b * 6.f) * (float)pow(1.f - b / beamEnd, 1.3f) * 1.25f) * out;
		// from the top of the screen down into the spire, where it fades out
		const uint n = 16;
		const float y0 = -g.H * 0.05f, y1 = topY + g.SpireH * 0.55f;
		_Pts.resize(n + 1);
		for (uint i = 0; i <= n; ++i)
		{
			const float u = (float)i / (float)n;
			_Pts[i].X = g.Cx;
			_Pts[i].Y = y0 + (y1 - y0) * u;
			_Pts[i].U = 0.75f * u;
		}
		ribbon(Add, _Pts, 0.075f * g.H, light, 0.30f * bm, true);
		ribbon(Add, _Pts, 0.026f * g.H, light, 0.55f * bm, true);
		ribbon(Add, _Pts, 0.009f * g.H, CRGBA(255, 250, 225), 0.80f * bm, true);
	}

	// the ring on the ground
	if (b < 1.f)
	{
		for (uint k = 0; k < 2; ++k)
		{
			const float bk = b - 0.12f * (float)k;
			if (bk <= 0.f)
				continue;
			const float r = (float)pow(bk, 0.6f) * B::RingRadius * g.U;
			const float ra = B::RingStrength * (k ? 0.6f : 1.f) * (float)pow(1.f - bk, 1.6f) * out;
			// a wide soft glow and a fine line in it (between two ellipses, so that the narrow sides stay clean)
			ringOfLight(g.Cx, g.BaseY, r, 0.030f * g.H, light, 0.40f * ra);
			ringOfLight(g.Cx, g.BaseY, r, 0.007f * g.H, light, ra);
		}
	}

	// embers that drift up and fade
	const float emberOn = (0.5f + 0.5f * smooth(B::Hit, B::Hit + 0.3, t)) * out;
	for (uint i = 0; i < B::Embers; ++i)
	{
		const float seed = (float)i * 3.77f + 11.f;
		const float life = 3.5f + 3.f * rnd(seed);
		const float age = (float)h - rnd(seed + 1.f) * 1.2f;
		if (age <= 0.f || age >= life)
			continue;
		const float u = age / life;
		const float x = g.Cx + (rnd(seed + 2.f) - 0.5f) * 0.14f * g.U + sin(age * 1.3f + seed) * 0.012f * g.U;
		const float y = g.BaseY - g.SpireH * (0.08f + 0.85f * rnd(seed + 3.f)) - u * g.SpireH * (0.35f + 0.6f * rnd(seed + 4.f));
		const float size = (2.f + 3.f * rnd(seed + 5.f)) * g.S;
		const CRGBA col = kami ? ((i % 3) ? B::KamiLight : B::KamiGreen) : ((i % 3) ? B::KaravanLight : CRGBA(220, 255, 255));
		ellipse(Add, x, y, size * 3.f, size * 3.f, col, 0.30f * env(u) * emberOn);
		ellipse(Add, x, y, size, size, CRGBA(255, 250, 225), 0.85f * env(u) * emberOn);
	}
}
