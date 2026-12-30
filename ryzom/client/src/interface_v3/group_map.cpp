// Ryzom - MMORPG Framework <http://dev.ryzom.com/projects/ryzom/>
// Copyright (C) 2010-2020  Winch Gate Property Limited
//
// This source file has been modified by the following contributors:
// Copyright (C) 2013  Laszlo KIS-ADAM (dfighter) <dfighter1985@gmail.com>
// Copyright (C) 2014-2020  Jan BOON (Kaetemi) <jan.boon@kaetemi.be>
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
//
#include "group_map.h"
#include "interface_manager.h"
#include "../continent_manager.h"
#include "../continent.h"
#include "../client_map_fog.h"
#include "game_share/map_fog.h"
#include "game_share/region_levels.h"
#include "../zone_util.h"
#include "../user_entity.h"
#include "nel/gui/ctrl_button.h"
#include "nel/gui/group_editbox.h"
#include "nel/gui/dbgroup_combo_box.h"
#include "../string_manager_client.h"
#include "nel/gui/group_container.h"
#include "nel/gui/action_handler.h"
#include "../dummy_progress.h"
#include "group_compas.h"
#include "event_notice.h"
#include "group_spire_map.h"
#include "../spires_window.h"
#include "../spires_world.h"
#include "game_share/spire_defs.h"
#include "group_html_cs.h"
#include "../connection.h"
#include "../net_manager.h"
#include "people_interraction.h" // for MaxNumPeopleInTeam
#include "../sheet_manager.h" // for MaxNumPeopleInTeam
#include "../global.h"
#include "nel/gui/ctrl_quad.h"
#include "nel/gui/lua_ihm.h"
//
#include "nel/misc/xml_auto_ptr.h"
#include "game_share/mission_desc.h"
#include "game_share/inventories.h"
#include "game_share/animal_type.h"
//
#include "nel/3d/u_material.h"
#include "nel/3d/material.h"
#include "nel/3d/u_texture.h"
#include "nel/3d/u_scene.h"
#include "../entities.h"
//
#include "nel/misc/vector_2f.h"
#include "nel/misc/bitmap.h"
#include "nel/misc/path.h"
#include "nel/misc/file.h"
#include "nel/misc/uv.h"
#include "nel/misc/i18n.h"
#include "../r2/editor.h"
//
#include "game_share/scenario_entry_points.h"

#include <list>

#ifdef DEBUG_NEW
#define new DEBUG_NEW
#endif

extern CContinentManager ContinentMngr;
extern NL3D::UDriver *Driver;
extern NL3D::UScene *Scene;
extern CEntityManager EntitiesMngr;

using namespace NLMISC;
using NLMISC::CUV;
using NLMISC::CI18N;
using NLMISC::CRGBA;
using NLMISC::CBitMemStream;
using namespace STRING_MANAGER;

// /////// //
// STATICS //
// /////// //
// the map whose menu asked for a new landmark; a CRefPtr, so that it nulls itself when the map is deleted under the dialog
static NLMISC::CRefPtr<CGroupMap> LastClickedMap;
// the landmark being renamed; a CRefPtr, so that it nulls itself when the button is deleted under the dialog
static NLMISC::CRefPtr<CCtrlButton> LastSelectedLandMark;
static bool		   UseUserPositionForLandMark = false;
static const char  *WIN_LANDMARK_NAME="ui:interface:enter_landmark_name";

// Loaded position of user landmark types
static std::vector<uint>  LoadedPosition;

////////////
// GLOBAL //
////////////
NLMISC::CRGBA	CUserLandMark::_LandMarksColor[CUserLandMark::UserLandMarkTypeCount];

std::vector<CMapBuildingMark> MapBuildingMarks;
uint32 MapBuildingMarksGeneration = 0;
std::vector<CMapGiverMark> MapGiverMarks;
uint32 MapGiverMarksGeneration = 0;



const uint32 ISLAND_PIXEL_PER_METER = 2;

static void setupFromZoom(CViewBase *pVB, CContLandMark::TContLMType t, float fMeterPerPixel);

// calculate distance (squared) between two points
static float distsqr(const CVector2f a, const CVector2f b)
{
	return pow(a.x - b.x, 2) + pow(a.y - b.y, 2);
}

// popup the landmark name dialog

static void popupLandMarkNameDialog()
{
	// pop the rename dialog
	CInterfaceManager *im = CInterfaceManager::getInstance();
	CGroupContainer *gc = dynamic_cast<CGroupContainer *>(CWidgetManager::getInstance()->getElementFromId(WIN_LANDMARK_NAME));
	if (!gc) return;

	gc->setActive(true);
	gc->updateCoords();
	gc->center();
	CWidgetManager::getInstance()->setTopWindow(gc);
	gc->enableBlink(1);

	CGroupEditBox *eb = dynamic_cast<CGroupEditBox *>(gc->getGroup("eb"));
	if (!eb) return;

	// Load ComboBox for Landmarks & sort entries
	CDBGroupComboBox *cb = dynamic_cast<CDBGroupComboBox *>(gc->getGroup("landmarktypes"));
	cb->sortText();

	if (LastSelectedLandMark)
	{
		CGroupMap *map = dynamic_cast<CGroupMap *>(LastSelectedLandMark->getParent());
		if (!map) return;

		const CUserLandMark userLM = map->getUserLandMark(LastSelectedLandMark);

		NLGUI::CDBManager::getInstance()->getDbProp( "UI:TEMP:LANDMARKTYPE" )->setValue8(cb->getTextPos(userLM.Type));
		eb->setInputString(userLM.Title.toUtf8());
	}
	else
	{
		NLGUI::CDBManager::getInstance()->getDbProp( "UI:TEMP:LANDMARKTYPE" )->setValue8(cb->getTextPos(CUserLandMark::Misc));
		eb->setInputString(string());
	}

	CWidgetManager::getInstance()->setCaptureKeyboard(eb);
	eb->setSelectionAll();
}

static void closeLandMarkNameDialog()
{
	LoadedPosition.clear();
	CInterfaceManager *im = CInterfaceManager::getInstance();
	CGroupContainer *gc = dynamic_cast<CGroupContainer *>(CWidgetManager::getInstance()->getElementFromId(WIN_LANDMARK_NAME));
	if (!gc) return;
	gc->setActive(false);
	LastSelectedLandMark = nullptr;
}

//============================================================================================================
// CPolyButton
//============================================================================================================

NL3D::UMaterial CGroupMap::CPolyButton::LineMat;

//============================================================================================================
CGroupMap::CPolyButton::CPolyButton()
: CCtrlBase(TCtorParam())
{
	if (Driver != nullptr)
	{
		// create material for displaying the button
		if (LineMat.empty())
		{
			// create material for the world map
			LineMat = Driver->createMaterial();
			if (!LineMat.empty())
			{
				LineMat.initUnlit();
				LineMat.setSrcBlend(NL3D::UMaterial::srcalpha);
				LineMat.setDstBlend(NL3D::UMaterial::invsrcalpha);
				LineMat.setBlend(true);
				LineMat.setZFunc(NL3D::UMaterial::always);
				LineMat.setZWrite(false);
				LineMat.setColor(CRGBA::Red);
			}
		}
	}
}


//============================================================================================================
bool CGroupMap::CPolyButton::handleEvent (const NLGUI::CEventDescriptor &event)
{
	if (CCtrlBase::handleEvent(event)) return true;
	if (event.getType() == NLGUI::CEventDescriptor::mouse)
	{
		CInterfaceManager *im = CInterfaceManager::getInstance();
		const NLGUI::CEventDescriptorMouse &eventDesc = (const NLGUI::CEventDescriptorMouse &)event;

		if (eventDesc.getEventTypeExtended() == NLGUI::CEventDescriptorMouse::mouseleftup)
		{
			if (CWidgetManager::getInstance()->getCapturePointerLeft() != this)
				return false;

			// Set the map !!!
			if (contains(CVector2f((float)eventDesc.getX(), (float)eventDesc.getY())))
			{
				bool bFound = false;
				uint32 i;
				for (i = 0; i < Map->getCurMap()->Children.size(); ++i)
				{
					if (ID == Map->getCurMap()->Children[i].ZoneName)
					{
						bFound = true;
						break;
					}
				}

				CWidgetManager::getInstance()->setCapturePointerLeft(nullptr);
				if (bFound)
					Map->setMap(Map->getCurMap()->Children[i].Name);
				return true;
			}
		}

		if (eventDesc.getEventTypeExtended() == NLGUI::CEventDescriptorMouse::mouseleftdown)
		{
			if (contains(CVector2f((float)eventDesc.getX(), (float)eventDesc.getY())))
			{
				CWidgetManager::getInstance()->setCapturePointerLeft(this);
				return true;
			}
		}

	}
	return false;
}

//============================================================================================================
void CGroupMap::CPolyButton::updateCoords()
{
	uint32 i, p;
	PolysReal.resize(Polys.size());
	for (p = 0; p < Polys.size(); ++p)
	{
		PolysReal[p].Vertices.resize(Polys[p].Vertices.size());
		for (i = 0; i < Polys[p].Vertices.size(); ++i)
		{
			sint32 x, y;
			CVector2f mapCoords;
			Map->worldToMap(mapCoords, Polys[p].Vertices[i]);
			Map->mapToScreen(x, y, mapCoords);
			PolysReal[p].Vertices[i] = CVector2f((float)x,(float)y);
		}
	}

	ZoneReal.VPoints.resize(Zone.VPoints.size());
	for (i = 0; i < Zone.VPoints.size(); ++i)
	{
		sint32 x, y;
		CVector2f mapCoords;
		Map->worldToMap(mapCoords, Zone.VPoints[i]);
		Map->mapToScreen(x, y, mapCoords);
		ZoneReal.VPoints[i] = NLLIGO::CPrimVector(CVector2f((float)x,(float)y));
	}
}

//============================================================================================================
float CGroupMap::getActualMaxScale() const
{
	return ClientCfg.R2EDEnabled ? _ScaleMaxR2 : _ScaleMax;
}

//============================================================================================================
void CGroupMap::CPolyButton::drawPolyButton()
{
	CInterfaceManager *pIM = CInterfaceManager::getInstance();
	CViewRenderer &rVR = *CViewRenderer::getInstance();

	float oow, ooh;
	rVR.getScreenOOSize(oow, ooh);

	bool bOver = false;
	const std::vector<CCtrlBase*> &rCUP = CWidgetManager::getInstance()->getCtrlsUnderPointer();
	for (uint32 i = 0; i < rCUP.size(); ++i)
		if (rCUP[i] == this)
		{
			bOver = true;
			break;
		}

/*	// Wireframe !!!
	for (uint32 p = 0; p < PolysReal.size(); ++p)
	{
		for (uint32 i = 0; i < PolysReal[p].Vertices.size(); ++i)
		{
			NLMISC::CLine l;
			l.V0 = PolysReal[p].Vertices[i];
			if (i != (PolysReal[p].Vertices.size()-1))
				l.V1 = PolysReal[p].Vertices[i+1];
			else
				l.V1 = PolysReal[p].Vertices[0];

			l.V0.x *= oow;
			l.V0.y *= ooh;
			l.V1.x *= oow;
			l.V1.y *= ooh;

			Driver->drawLine(l, LineMat);
		}
	}
*/

	if (bOver)
		LineMat.setColor(CRGBA(255,255,255,64)); // LineMat.setColor(CRGBA(165,38,6,128));
	else
		return; // LineMat.setColor(CRGBA(255,255,255,64));

	for (uint32 p = 0; p < PolysReal.size(); ++p)
	{
		for (uint32 i = 0; i < (PolysReal[p].Vertices.size()-2); ++i)
		{
			NLMISC::CTriangle t;
			t.V0 = PolysReal[p].Vertices[0];
			t.V1 = PolysReal[p].Vertices[i+1];
			t.V2 = PolysReal[p].Vertices[i+2];

			t.V0.x *= oow;
			t.V0.y *= ooh;
			t.V1.x *= oow;
			t.V1.y *= ooh;
			t.V2.x *= oow;
			t.V2.y *= ooh;

			Driver->drawTriangle(t, LineMat);
		}
	}
}

//============================================================================================================
bool CGroupMap::CPolyButton::build(const NLLIGO::CPrimZone &concavePoly, CGroupMap *pMap, const string &sID)
{
	static int gStat = 0;
	_Id = pMap->getId() + ":polybut" + toString(gStat++);

	Map = pMap;
	ID = sID;
	Zone = concavePoly;

	CPolygon p;
	for (uint32 i = 0; i < concavePoly.VPoints.size(); ++i)
		p.Vertices.push_back(CVector(concavePoly.VPoints[i].x, concavePoly.VPoints[i].y, 0));

	std::list<CPolygon> outputPolygons;
	CMatrix id;
	id.identity();
	if (p.toConvexPolygons (outputPolygons, id))
	{
		std::list<CPolygon>::iterator it = outputPolygons.begin();
		while (it != outputPolygons.end())
		{
			CPolygon2D poly;
			for (uint32 i = 0; i < it->Vertices.size(); ++i)
				poly.Vertices.push_back(CVector2f(it->Vertices[i].x, it->Vertices[i].y));
			Polys.push_back(poly);
			it++;
		}
	}
	else
	{
		nlwarning("cannot convert to convex poly");
		return false;
	}
	return true;
}

//============================================================================================================
bool CGroupMap::CPolyButton::contains(const NLMISC::CVector2f &pos)
{
/* // Not precise
	for (uint32 p = 0; p < PolysReal.size(); ++p)
	{
		if (PolysReal[p].contains(pos))
			return true;
	}
	return false;
*/
	return ZoneReal.contains(pos);
}

//============================================================================================================
// CMissionLootZones
//============================================================================================================

CMissionLootZones &CMissionLootZones::getInstance()
{
	static CMissionLootZones instance;
	return instance;
}

//============================================================================================================
bool CMissionLootZones::continentMatches(const std::string &a, const std::string &b)
{
	if (a == b) return true;
	// the name in ryzom.world and the one of the continent
	static const char *names[][2] = { { "zorai", "lepaysmalade" }, { "matis", "lesfalaises" }, { "nexus", "lecarrefour" } };
	for (uint i = 0; i < sizeof(names) / sizeof(names[0]); ++i)
		if ((a == names[i][0] && b == names[i][1]) || (a == names[i][1] && b == names[i][0])) return true;
	return false;
}

//============================================================================================================
namespace
{
	struct CLootReader
	{
		const uint8 *Data;
		size_t Size, Pos;
		bool Ok;
		CLootReader(const uint8 *data, size_t size) : Data(data), Size(size), Pos(0), Ok(true) {}
		uint32 get(uint n)
		{
			if (Pos + n > Size) { Ok = false; return 0; }
			uint32 v = 0;
			for (uint i = 0; i < n; ++i) v |= (uint32) Data[Pos + i] << (8 * i);
			Pos += n;
			return v;
		}
		uint32 varint()
		{
			uint32 v = 0;
			for (uint shift = 0; shift < 35; shift += 7)
			{
				uint32 b = get(1);
				if (!Ok) return 0;
				v |= (b & 0x7f) << shift;
				if (!(b & 0x80)) return v;
			}
			Ok = false;
			return 0;
		}
		std::string str()
		{
			uint32 n = get(1);
			if (!Ok || Pos + n > Size) { Ok = false; return std::string(); }
			std::string r((const char *) Data + Pos, n);
			Pos += n;
			return r;
		}
	};
}

//============================================================================================================
void CMissionLootZones::load()
{
	_Loaded = true; // once: a missing file is not looked for again
	std::string path = CPath::lookup("mission_loot_zones.bin", false, false);
	if (path.empty()) return;
	CIFile f;
	if (!f.open(path)) return;
	std::vector<uint8> buf(f.getFileSize());
	if (buf.empty()) return;
	f.serialBuffer(&buf[0], (uint) buf.size());

	CLootReader r(&buf[0], buf.size());
	const uint32 magic = r.get(4);
	const bool hasPlaces = (magic == 0x335a4c4d);	// 'MLZ3': 'MLZ2' + the mission places
	const bool hasDeposits = (magic == 0x325a4c4d) || hasPlaces;	// 'MLZ2': 'MLZ1' + the forage deposits
	if (magic != 0x315a4c4d && !hasDeposits) return;
	const uint nbCont = r.get(1);
	for (uint i = 0; i < nbCont && r.Ok; ++i)
		_Continents.push_back(r.str());
	const uint32 nbZones = r.get(4);
	if (!r.Ok || nbZones > 1000000) return;
	_Zones.resize(nbZones);
	for (uint32 z = 0; z < nbZones && r.Ok; ++z)
	{
		CZone &zone = _Zones[z];
		zone.Continent = (uint8) r.get(1);
		const uint n = r.get(1);
		sint32 x = (sint32) r.get(4), y = (sint32) r.get(4);
		zone.Pts.reserve(n);
		zone.MinX = zone.MaxX = x;
		zone.MinY = zone.MaxY = y;
		for (uint i = 0; i < n && r.Ok; ++i)
		{
			if (i > 0)
			{
				x += (sint16) r.get(2);
				y += (sint16) r.get(2);
			}
			zone.Pts.push_back(CVector2f((float) x, (float) y));
			zone.MinX = std::min(zone.MinX, x); zone.MaxX = std::max(zone.MaxX, x);
			zone.MinY = std::min(zone.MinY, y); zone.MaxY = std::max(zone.MaxY, y);
		}
	}
	const uint nbCreatures = r.get(2);
	_Creatures.resize(nbCreatures);
	for (uint c = 0; c < nbCreatures && r.Ok; ++c)
	{
		r.str(); // sheet name of the creature
		_Creatures[c].Level = (uint16) r.get(2);
		const uint32 n = r.get(4);
		if (n > nbZones) { r.Ok = false; break; }
		_Creatures[c].Zones.resize(n);
		uint32 prev = 0;
		for (uint32 i = 0; i < n && r.Ok; ++i)
		{
			prev += r.varint();
			if (prev >= nbZones) { r.Ok = false; break; }
			_Creatures[c].Zones[i] = prev;
		}
	}
	const uint nbItems = r.get(2);
	for (uint i = 0; i < nbItems && r.Ok; ++i)
	{
		std::string name = r.str();
		const uint n = r.get(2);
		std::vector<uint16> &ids = _Items[name];
		for (uint k = 0; k < n && r.Ok; ++k)
		{
			uint16 id = (uint16) r.get(2);
			if (id >= nbCreatures) { r.Ok = false; break; }
			ids.push_back(id);
		}
	}
	if (hasDeposits && r.Ok)
	{
		// per forage material its sheet; then the records: a deposit zone, the best quality it gives, when, what
		const uint nbDepItems = r.get(2);
		for (uint i = 0; i < nbDepItems && r.Ok; ++i)
			_DepItems[r.str()] = (uint16) i;
		_DepByItem.resize(nbDepItems);
		const uint32 nbRecords = r.get(4);
		if (nbRecords > 1000000) r.Ok = false;
		_DepRecords.reserve(r.Ok ? nbRecords : 0);
		uint32 zone = 0;
		for (uint32 i = 0; i < nbRecords && r.Ok; ++i)
		{
			CDepRecord rec;
			zone += r.varint();
			rec.Zone = zone;
			rec.MaxQuality = (uint16) r.get(2);
			rec.Mask = (uint16) r.get(2);
			const uint32 n = r.varint();
			if (!r.Ok || zone >= nbZones || n > nbDepItems) { r.Ok = false; break; }
			uint32 item = 0;
			for (uint32 k = 0; k < n && r.Ok; ++k)
			{
				item += r.varint();
				if (item >= nbDepItems) { r.Ok = false; break; }
				_DepByItem[item].push_back((uint32) _DepRecords.size());
			}
			_DepRecords.push_back(rec);
		}
	}
	if (!r.Ok)
	{
		nlwarning("mission_loot_zones.bin: bad data");
		_Zones.clear();
		_Creatures.clear();
		_Items.clear();
		_DepItems.clear();
		_DepRecords.clear();
		_DepByItem.clear();
		_Places.clear();
	}
}

//============================================================================================================
// CNpcIndex
//============================================================================================================

CNpcIndex &CNpcIndex::getInstance()
{
	static CNpcIndex instance;
	return instance;
}

//============================================================================================================
void CNpcIndex::load()
{
	_Loaded = true; // once: a missing file is not looked for again
	std::string path = CPath::lookup("npc_index.bin", false, false);
	if (path.empty()) return;
	CIFile f;
	if (!f.open(path)) return;
	std::vector<uint8> buf(f.getFileSize());
	if (buf.empty()) return;
	f.serialBuffer(&buf[0], (uint) buf.size());

	CLootReader r(&buf[0], buf.size());
	if (r.get(4) != 0x3149504e) return; // 'NPI1'
	const uint nbCont = r.get(1);
	for (uint i = 0; i < nbCont && r.Ok; ++i)
		_Continents.push_back(r.str());
	const uint nbTitles = r.get(2);
	for (uint i = 0; i < nbTitles && r.Ok; ++i)
		_Titles.push_back(r.str());
	const uint32 nbNpcs = r.get(4);
	if (!r.Ok || nbNpcs > 1000000) { _Continents.clear(); _Titles.clear(); return; }
	_Npcs.resize(nbNpcs);
	for (uint32 i = 0; i < nbNpcs && r.Ok; ++i)
	{
		CEntry &e = _Npcs[i];
		e.Continent = (uint8) r.get(1);
		e.Title = (uint16) r.get(2);
		e.X = (sint32) r.get(4);
		e.Y = (sint32) r.get(4);
		e.Name = r.str();
		if (e.Continent >= _Continents.size() || (e.Title != 0xffff && e.Title >= _Titles.size())) r.Ok = false;
	}
	if (!r.Ok)
	{
		nlwarning("npc_index.bin: bad data");
		_Continents.clear();
		_Titles.clear();
		_Npcs.clear();
	}
}

//============================================================================================================
// the job texts come from the string manager, in the language of the client, so this waits for the first search
void CNpcIndex::prepare()
{
	_Ready = true;
	std::vector<ucstring> jobs(_Titles.size());
	for (uint i = 0; i < _Titles.size(); ++i)
	{
		std::string t = CStringManagerClient::getTitleLocalizedName(_Titles[i], false);
		// " (Bartender)" -> "Bartender": the brackets are not worth a search word
		std::string::size_type b = t.find_first_not_of(" ()");
		std::string::size_type e = t.find_last_not_of(" ()");
		t = (b == std::string::npos) ? std::string() : t.substr(b, e - b + 1);
		jobs[i] = ucstring::makeFromUtf8(t);
	}
	for (uint i = 0; i < _Npcs.size(); ++i)
	{
		CEntry &e = _Npcs[i];
		ucstring l = ucstring::makeFromUtf8(e.Name);
		if (e.Title != 0xffff)
		{
			l += ucstring(" ");
			l += jobs[e.Title];
		}
		e.Lower = toLower(l);
	}
}

//============================================================================================================
void CNpcIndex::search(const std::string &continent, const std::vector<ucstring> &words, uint maxResults, std::vector<CResult> &results)
{
	if (words.empty()) return;
	if (!_Loaded) load();
	if (_Npcs.empty()) return;
	if (!_Ready) prepare();

	for (uint i = 0; i < _Npcs.size() && results.size() < maxResults; ++i)
	{
		const CEntry &e = _Npcs[i];
		if (!CMissionLootZones::continentMatches(_Continents[e.Continent], continent)) continue;
		bool ok = true;
		for (uint w = 0; w < words.size() && ok; ++w)
			ok = e.Lower.find(words[w]) != ucstring::npos;
		if (!ok) continue;

		CResult res;
		res.Pos.set((float) e.X, (float) e.Y);
		res.Title = ucstring::makeFromUtf8(displayTitle(e));
		results.push_back(res);
	}
}

//============================================================================================================
std::string CNpcIndex::displayTitle(const CEntry &e) const
{
	std::string title = e.Name;
	if (e.Title != 0xffff)
	{
		std::string job = CStringManagerClient::getTitleLocalizedName(_Titles[e.Title], false);
		std::string::size_type b = job.find_first_not_of(' ');
		job = (b == std::string::npos) ? std::string() : job.substr(b);
		if (!job.empty())
		{
			if (!title.empty()) title += (job[0] == '(') ? " " : " - ";
			title += job;
		}
	}
	return title;
}

//============================================================================================================
void CNpcIndex::shops(const std::string &continent, float minX, float minY, float maxX, float maxY, std::vector<CShop> &results)
{
	// title key of the NPC -> kind of icon
	static const char *kinds[][2] =
	{
		{ "fct_larmor_merchant", "armor" }, { "fct_marmor_merchant", "armor" }, { "fct_harmor_merchant", "armor" },
		{ "fct_meleeweapon_merchant", "melee" }, { "fct_rangeweapon_merchant", "range" }, { "fct_jewel_merchant", "jewel" },
		{ "fct_tool_merchant", "tools" }, { "fct_rm_merchant", "materials" }, { "fct_stableboy_merchant", "stable" },
		{ "fct_dye_master", "dye" }, { "fct_f_hairdresser", "hair" }, { "fct_h_hairdresser", "hair" },
		{ "fct_f_tattooer", "tattoo" }, { "fct_h_tattooer", "tattoo" }, { "fct_f_trainer", "t_fight" },
		{ "fct_m_trainer", "t_magic" }, { "fct_c_trainer", "t_craft" }, { "fct_h_trainer", "t_harvest" }, { "fct_t_trainer", "t_tame" },
		// allegiance of the player and of the guild to the nation
		{ "fct_imperial_magistrate", "civic" }, { "fct_imperial_magistrate_guild", "civic" },
		{ "fct_royal_magistrate", "civic" }, { "fct_royal_magistrate_guild", "civic" },
		{ "fct_federal_magistrate", "civic" }, { "fct_federal_magistrate_guild", "civic" },
		{ "fct_dynastic_magistrate", "civic" }, { "fct_dynastic_magistrate_guild", "civic" },
		{ "fct_registar", "clerk" }, // Guild Clerk
		{ "fct_p_caretaker", "home" } // Homin Apartment Caretaker
	};
	if (!_Loaded) load();
	std::vector<const char *> titleKinds(_Titles.size(), (const char *) nullptr);
	for (uint t = 0; t < _Titles.size(); ++t)
		for (uint k = 0; k < sizeof(kinds) / sizeof(kinds[0]); ++k)
			if (_Titles[t] == kinds[k][0])
				titleKinds[t] = kinds[k][1];

	for (uint i = 0; i < _Npcs.size(); ++i)
	{
		const CEntry &e = _Npcs[i];
		if (e.Title == 0xffff || titleKinds[e.Title] == nullptr) continue;
		if (e.X < minX || e.X > maxX || e.Y < minY || e.Y > maxY) continue;
		if (!CMissionLootZones::continentMatches(_Continents[e.Continent], continent)) continue;
		CShop shop;
		shop.Pos.set((float) e.X, (float) e.Y);
		shop.Kind = titleKinds[e.Title];
		shop.Title = displayTitle(e);
		results.push_back(shop);
	}
}

//============================================================================================================
static void lootDP(const std::vector<CVector2f> &pts, uint a, uint b, float tol, std::vector<uint8> &keep)
{
	if (b <= a + 1) return;
	float dmax = 0.f;
	uint imax = a;
	const CVector2f &p = pts[a], &q = pts[b];
	const float dx = q.x - p.x, dy = q.y - p.y, l2 = dx * dx + dy * dy;
	for (uint i = a + 1; i < b; ++i)
	{
		float d;
		if (l2 < 1e-6f)
			d = (pts[i] - p).norm();
		else
		{
			const float t = std::max(0.f, std::min(1.f, ((pts[i].x - p.x) * dx + (pts[i].y - p.y) * dy) / l2));
			d = (pts[i] - CVector2f(p.x + t * dx, p.y + t * dy)).norm();
		}
		if (d > dmax) { dmax = d; imax = i; }
	}
	if (dmax > tol)
	{
		keep[imax] = 1;
		lootDP(pts, a, imax, tol, keep);
		lootDP(pts, imax, b, tol, keep);
	}
}

// closed ring: split at the vertex 0 and the one farthest from it
static std::vector<CVector2f> simplifyLootRing(const std::vector<CVector2f> &ring, float tol)
{
	if (ring.size() < 6) return ring;
	uint farIdx = 0;
	float best = -1.f;
	for (uint i = 1; i < ring.size(); ++i)
	{
		const float d = (ring[i] - ring[0]).norm();
		if (d > best) { best = d; farIdx = i; }
	}
	std::vector<CVector2f> doubled(ring);
	doubled.push_back(ring[0]);
	std::vector<uint8> keep(doubled.size(), 0);
	keep[0] = keep[farIdx] = keep[doubled.size() - 1] = 1;
	lootDP(doubled, 0, farIdx, tol, keep);
	lootDP(doubled, farIdx, (uint) doubled.size() - 1, tol, keep);
	std::vector<CVector2f> out;
	for (uint i = 0; i + 1 < doubled.size(); ++i)
		if (keep[i]) out.push_back(doubled[i]);
	return out.size() >= 3 ? out : ring;
}

//============================================================================================================
// ear clipping of a simple counter-clockwise ring into non-overlapping triangles (3 vertices each)
static void earClipLootRing(const std::vector<CVector2f> &ring, std::vector<CVector2f> &tris)
{
	// ears are counter-clockwise: walk a clockwise ring backwards
	float area2 = 0.f;
	for (uint i = 0, j = (uint) ring.size() - 1; i < ring.size(); j = i++)
		area2 += ring[j].x * ring[i].y - ring[i].x * ring[j].y;
	std::vector<uint> idx(ring.size());
	for (uint i = 0; i < idx.size(); ++i) idx[i] = (area2 >= 0.f) ? i : (uint) (idx.size() - 1 - i);
	uint guard = 0;
	while (idx.size() > 3 && guard++ < 100000)
	{
		bool clipped = false;
		const uint n = (uint) idx.size();
		for (uint k = 0; k < n && !clipped; ++k)
		{
			const CVector2f &a = ring[idx[(k + n - 1) % n]], &b = ring[idx[k]], &c = ring[idx[(k + 1) % n]];
			if ((b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x) <= 1e-4f) continue;	// reflex or flat
			bool empty = true;
			for (uint m = 0; m < n && empty; ++m)
			{
				const uint v = idx[m];
				if (m == k || m == (k + n - 1) % n || m == (k + 1) % n) continue;
				const CVector2f &p = ring[v];
				if (p == a || p == b || p == c) continue;
				const float d1 = (b.x - a.x) * (p.y - a.y) - (b.y - a.y) * (p.x - a.x);
				const float d2 = (c.x - b.x) * (p.y - b.y) - (c.y - b.y) * (p.x - b.x);
				const float d3 = (a.x - c.x) * (p.y - c.y) - (a.y - c.y) * (p.x - c.x);
				if (d1 >= 0.f && d2 >= 0.f && d3 >= 0.f) empty = false;
			}
			if (!empty) continue;
			tris.push_back(a); tris.push_back(b); tris.push_back(c);
			idx.erase(idx.begin() + k);
			clipped = true;
		}
		if (!clipped) return;	// degenerate: keep what was triangulated
	}
	if (idx.size() == 3)
	{
		tris.push_back(ring[idx[0]]); tris.push_back(ring[idx[1]]); tris.push_back(ring[idx[2]]);
	}
}

//============================================================================================================
// Outer contours of the union of polygons: the polygons are rasterized on a coarse grid, the boundary of the
// filled cells is traced, then simplified and smoothed (Chaikin). Holes are dropped.
static void buildLootContours(const std::vector<const std::vector<CVector2f> *> &polys, std::vector<std::vector<CVector2f> > &out)
{
	if (polys.empty()) return;
	float minX = 1e30f, minY = 1e30f, maxX = -1e30f, maxY = -1e30f;
	for (uint p = 0; p < polys.size(); ++p)
		for (uint i = 0; i < polys[p]->size(); ++i)
		{
			const CVector2f &v = (*polys[p])[i];
			minX = std::min(minX, v.x); maxX = std::max(maxX, v.x);
			minY = std::min(minY, v.y); maxY = std::max(maxY, v.y);
		}
	const float cell = std::max(8.f, std::max(maxX - minX, maxY - minY) / 120.f);
	const sint32 W = (sint32) ceilf((maxX - minX) / cell) + 1, H = (sint32) ceilf((maxY - minY) / cell) + 1;
	std::vector<uint8> fill((size_t) W * H, 0);
	std::vector<float> xs;
	for (sint32 row = 0; row < H; ++row)
	{
		const float y = minY + ((float) row + 0.5f) * cell;
		for (uint p = 0; p < polys.size(); ++p)
		{
			const std::vector<CVector2f> &pts = *polys[p];
			xs.clear();
			for (uint i = 0; i < pts.size(); ++i)
			{
				const CVector2f &a = pts[i], &b = pts[(i + 1) % pts.size()];
				if ((a.y <= y) != (b.y <= y))
					xs.push_back(a.x + (y - a.y) / (b.y - a.y) * (b.x - a.x));
			}
			std::sort(xs.begin(), xs.end());
			for (uint k = 0; k + 1 < xs.size(); k += 2)
			{
				sint32 c0 = (sint32) ceilf((xs[k] - minX) / cell - 0.5f), c1 = (sint32) floorf((xs[k + 1] - minX) / cell - 0.5f);
				for (sint32 c = std::max(c0, 0); c <= std::min(c1, W - 1); ++c)
					fill[(size_t) row * W + c] = 1;
			}
		}
	}
	// directed boundary edges, interior on the left: bit d of edges[vertex] = edge leaving it towards E, N, W, S
	const sint32 VW = W + 1;
	std::vector<uint8> edges((size_t) VW * (H + 1), 0);
	static const sint32 DX[4] = { 1, 0, -1, 0 }, DY[4] = { 0, 1, 0, -1 };
	for (sint32 j = 0; j < H; ++j)
		for (sint32 i = 0; i < W; ++i)
		{
			if (!fill[(size_t) j * W + i]) continue;
			if (j == 0 || !fill[(size_t) (j - 1) * W + i]) edges[(size_t) j * VW + i] |= 1;				// bottom, going east
			if (i == W - 1 || !fill[(size_t) j * W + i + 1]) edges[(size_t) j * VW + i + 1] |= 2;		// right, going north
			if (j == H - 1 || !fill[(size_t) (j + 1) * W + i]) edges[(size_t) (j + 1) * VW + i + 1] |= 4;	// top, going west
			if (i == 0 || !fill[(size_t) j * W + i - 1]) edges[(size_t) (j + 1) * VW + i] |= 8;			// left, going south
		}
	for (sint32 sj = 0; sj <= H; ++sj)
		for (sint32 si = 0; si <= W; ++si)
		{
			while (edges[(size_t) sj * VW + si])
			{
				std::vector<CVector2f> ring;
				sint32 x = si, y = sj, dir = 0;
				{
					const uint8 e = edges[(size_t) y * VW + x];
					while (!(e & (1 << dir))) ++dir;
				}
				double area = 0;
				for (;;)
				{
					edges[(size_t) y * VW + x] &= ~(1 << dir);
					ring.push_back(CVector2f(minX + (float) x * cell, minY + (float) y * cell));
					const sint32 nx = x + DX[dir], ny = y + DY[dir];
					area += (double) x * ny - (double) nx * y;
					x = nx; y = ny;
					if (x == si && y == sj)
						break;
					const uint8 e = edges[(size_t) y * VW + x];
					sint32 nd = -1;
					const sint32 order[3] = { (dir + 1) & 3, dir, (dir + 3) & 3 };
					for (uint t = 0; t < 3; ++t)
						if (e & (1 << order[t])) { nd = order[t]; break; }
					if (nd < 0) break;
					dir = nd;
				}
				if (area <= 0 || ring.size() < 4 || area * 0.5 * cell * cell < 4.0 * cell * cell) continue;
				// drop collinear vertices
				std::vector<CVector2f> r2;
				for (uint k = 0; k < ring.size(); ++k)
				{
					const CVector2f &a = ring[(k + ring.size() - 1) % ring.size()], &b = ring[k], &c = ring[(k + 1) % ring.size()];
					if (fabsf((b.x - a.x) * (c.y - b.y) - (b.y - a.y) * (c.x - b.x)) > 1e-3f) r2.push_back(b);
				}
				if (r2.size() < 3) continue;
				// Douglas-Peucker on the ring (kills the raster steps of diagonal edges), then Chaikin, two passes
				r2 = simplifyLootRing(r2, cell * 1.3f);
				for (uint pass = 0; pass < 2; ++pass)
				{
					std::vector<CVector2f> sm;
					sm.reserve(r2.size() * 2);
					for (uint k = 0; k < r2.size(); ++k)
					{
						const CVector2f &a = r2[k], &b = r2[(k + 1) % r2.size()];
						sm.push_back(a * 0.75f + b * 0.25f);
						sm.push_back(a * 0.25f + b * 0.75f);
					}
					r2.swap(sm);
				}
				out.push_back(r2);
			}
		}
}

//============================================================================================================
void CMissionLootZones::update()
{
	if (UserEntity == nullptr) return;
	const sint32 cellX = (sint32) floorf((float) UserEntity->pos().x / 100.f);
	const sint32 cellY = (sint32) floorf((float) UserEntity->pos().y / 100.f);
	if (!_Dirty && cellX == _CellX && cellY == _CellY) return;
	_Dirty = false;
	_CellX = cellX;
	_CellY = cellY;

	std::vector<std::vector<uint32> > groups;	// per needed item and kind of zone, the zones chosen
	std::vector<uint32> groupSheets;
	std::vector<uint8> groupDeposit;			// the group is made of forage deposit zones
	std::vector<std::vector<uint32> > groupInfo;	// deposit zones: MaxQuality << 16 | Mask
	std::vector<uint32> groupTitles;			// mission places (sheet 0): string id of the name, else 0
	_TitlePath.clear();
	do
	{
		// the selected mission of the journal: 0..14 personal, 15..29 group
		NLGUI::CDBManager *db = NLGUI::CDBManager::getInstance();
		CCDBNodeLeaf *sel = db->getDbProp("UI:SAVE:MISSION_SELECTED", false);
		const sint32 selected = sel ? sel->getValue32() : -1;
		if (selected < 0 || selected >= 30) break;
		const std::string path = (selected < 15) ? "SERVER:MISSIONS:" + toString(selected) : "SERVER:GROUP:MISSIONS:" + toString(selected - 15);

		struct CNeed { std::string Item; uint32 Quality; uint32 Sheet; };
		std::vector<CNeed> needs;
		for (uint k = 0; k < 4; ++k)
		{
			const std::string ip = path + ":ITEMS:" + toString(k) + ":";
			CCDBNodeLeaf *leaf = db->getDbProp(ip + "SHEET", false);
			const sint32 sheet = leaf ? leaf->getValue32() : 0;
			if (sheet == 0) continue;
			leaf = db->getDbProp(ip + "QUANTITY", false);
			const sint32 quantity = leaf ? leaf->getValue32() : 0;
			leaf = db->getDbProp(ip + "DONE", false);
			const sint32 done = leaf ? leaf->getValue32() : 0;
			if (quantity <= 0 || done >= quantity) continue;
			leaf = db->getDbProp(ip + "QUALITY", false);
			CNeed need;
			need.Item = NLMISC::toLowerAscii(CSheetId((uint32) sheet).toString());
			need.Quality = leaf ? (uint32) leaf->getValue32() : 0;
			need.Sheet = (uint32) sheet;
			needs.push_back(need);
		}
		_TitlePath = path + ":TITLE";

		if (!_Loaded) load();
		if (_Zones.empty()) break;

		// continent of the player
		CContinent *cont = ContinentMngr.cur();
		if (cont == nullptr) break;
		const std::string names[2] = { NLMISC::toLowerAscii(cont->Name), NLMISC::toLowerAscii(cont->SelectionName) };
		sint32 playerCont = -1;
		for (uint i = 0; i < _Continents.size() && playerCont < 0; ++i)
			if (continentMatches(_Continents[i], names[0]) || (!names[1].empty() && continentMatches(_Continents[i], names[1])))
				playerCont = (sint32) i;
		if (playerCont < 0) break;

		CCDBNodeLeaf *col = db->getDbProp("UI:SAVE:LANDMARK:COLORS:MISSION", false);
		if (col) _Color = col->getValueRGBA();

		// the areas of the places the steps of the mission point at: a TARGET entry (millimetres) that is the centre of a
		// place of the file (the server sends the centre of the bounding box of the place for add_compass_place)
		for (uint k = 0; k < 8 && !_Places.empty(); ++k)
		{
			const std::string tp = path + ":TARGET:" + toString(k) + ":";
			CCDBNodeLeaf *lx = db->getDbProp(tp + "X", false), *ly = db->getDbProp(tp + "Y", false);
			const sint32 tx = lx ? lx->getValue32() : 0, ty = ly ? ly->getValue32() : 0;
			if (tx == 0 && ty == 0) continue;
			static const sint32 placeTolerance = 2000;	// 2 m
			float best = 1e30f;
			sint32 bestPlace = -1;
			for (uint i = 0; i < _Places.size(); ++i)
			{
				if ((sint32) _Zones[_Places[i].Zone].Continent != playerCont) continue;
				const sint32 dx = _Places[i].X - tx, dy = _Places[i].Y - ty;
				if (abs(dx) > placeTolerance || abs(dy) > placeTolerance) continue;
				const float d = (float) dx * (float) dx + (float) dy * (float) dy;
				if (d < best) { best = d; bestPlace = (sint32) i; }
			}
			if (bestPlace < 0) continue;
			const uint32 zone = _Places[bestPlace].Zone;
			bool known = false;
			for (uint g = 0; g < groups.size() && !known; ++g)
				known = (groupSheets[g] == 0 && groups[g][0] == zone);
			if (known) continue;
			CCDBNodeLeaf *lt = db->getDbProp(tp + "TITLE", false);
			groups.push_back(std::vector<uint32>(1, zone));
			groupSheets.push_back(0);
			groupDeposit.push_back(0);
			groupInfo.push_back(std::vector<uint32>(1, 0));
			groupTitles.push_back(lt ? (uint32) lt->getValue32() : 0);
		}

		if (needs.empty()) break;
		if (_Items.empty() && _DepItems.empty()) break;

		const float px = (float) UserEntity->pos().x, py = (float) UserEntity->pos().y;
		static const uint maxPerItem = 6;
		for (uint n = 0; n < needs.size(); ++n)
		{
			// forage: the nearest deposit zones that give the material at the quality asked
			std::map<std::string, uint16>::const_iterator dit = _DepItems.find(needs[n].Item);
			if (dit != _DepItems.end())
			{
				const std::vector<uint32> &recs = _DepByItem[dit->second];
				std::vector<std::pair<float, uint32> > depCand;	// distance, record
				for (uint i = 0; i < recs.size(); ++i)
				{
					const CDepRecord &rec = _DepRecords[recs[i]];
					if (rec.MaxQuality < needs[n].Quality) continue;
					const CZone &z = _Zones[rec.Zone];
					if ((sint32) z.Continent != playerCont) continue;
					const float dx = std::max(std::max((float) z.MinX - px, 0.f), px - (float) z.MaxX);
					const float dy = std::max(std::max((float) z.MinY - py, 0.f), py - (float) z.MaxY);
					depCand.push_back(std::make_pair(dx * dx + dy * dy, recs[i]));
				}
				std::sort(depCand.begin(), depCand.end());
				std::vector<uint32> depIds, depInfo;
				for (uint i = 0; i < depCand.size() && depIds.size() < maxPerItem; ++i)
				{
					const CDepRecord &rec = _DepRecords[depCand[i].second];
					if (std::find(depIds.begin(), depIds.end(), rec.Zone) != depIds.end()) continue;
					depIds.push_back(rec.Zone);
					depInfo.push_back(((uint32) rec.MaxQuality << 16) | rec.Mask);
				}
				if (!depIds.empty())
				{
					groups.push_back(depIds);
					groupSheets.push_back(needs[n].Sheet);
					groupDeposit.push_back(1);
					groupInfo.push_back(depInfo);
					groupTitles.push_back(0);
				}
			}

			std::map<std::string, std::vector<uint16> >::const_iterator it = _Items.find(needs[n].Item);
			if (it == _Items.end()) continue;
			std::vector<std::pair<float, uint32> > cand;
			for (uint i = 0; i < it->second.size(); ++i)
			{
				const CCreature &c = _Creatures[it->second[i]];
				if (c.Level < needs[n].Quality) continue;	// the creature drops at its level
				for (uint j = 0; j < c.Zones.size(); ++j)
				{
					const CZone &z = _Zones[c.Zones[j]];
					if ((sint32) z.Continent != playerCont) continue;
					const float dx = std::max(std::max((float) z.MinX - px, 0.f), px - (float) z.MaxX);
					const float dy = std::max(std::max((float) z.MinY - py, 0.f), py - (float) z.MaxY);
					cand.push_back(std::make_pair(dx * dx + dy * dy, c.Zones[j]));
				}
			}
			std::sort(cand.begin(), cand.end());
			std::vector<uint32> ids;
			for (uint i = 0; i < cand.size() && ids.size() < maxPerItem; ++i)
			{
				if (i > 0 && cand[i].second == cand[i - 1].second) continue;
				ids.push_back(cand[i].second);
			}
			if (!ids.empty())
			{
				groups.push_back(ids);
				groupSheets.push_back(needs[n].Sheet);
				groupDeposit.push_back(0);
				groupInfo.push_back(std::vector<uint32>(ids.size(), 0));
				groupTitles.push_back(0);
			}
		}
	}
	while (false);

	std::vector<uint32> flat;
	for (uint g = 0; g < groups.size(); ++g)
	{
		flat.push_back(groupDeposit[g] ? 0xfffffffe : (groupSheets[g] == 0 ? 0xfffffffc : 0xfffffffd));
		flat.push_back(groupSheets[g]);
		if (groupSheets[g] == 0) flat.push_back(groupTitles[g]);
		flat.insert(flat.end(), groups[g].begin(), groups[g].end());
		flat.push_back(0xffffffff);
	}
	if (flat == _ChosenIds) return;
	_ChosenIds = flat;

	// the union of all the chosen zones (of all the items of the mission): its outer contours, the nearest first
	const float px = UserEntity ? (float) UserEntity->pos().x : 0.f, py = UserEntity ? (float) UserEntity->pos().y : 0.f;
	std::vector<std::pair<float, uint32> > order;
	_Chosen.clear();
	_ItemSheets = groupSheets;
	_ItemZoneIds = groups;
	_ItemDeposit = groupDeposit;
	_ItemZoneInfo = groupInfo;
	_ItemTitles = groupTitles;
	// the zones of the creatures and the zones of the deposits are two unions, drawn in two colours
	for (uint pass = 0; pass < 2; ++pass)
	{
	std::vector<uint32> all;
	for (uint g = 0; g < groups.size(); ++g)
		if ((groupDeposit[g] != 0) == (pass == 1))
			for (uint i = 0; i < groups[g].size(); ++i)
				if (std::find(all.begin(), all.end(), groups[g][i]) == all.end())
					all.push_back(groups[g][i]);
	if (!all.empty())
	{
		std::vector<const std::vector<CVector2f> *> polys;
		for (uint i = 0; i < all.size(); ++i)
			polys.push_back(&_Zones[all[i]].Pts);
		std::vector<std::vector<CVector2f> > contours;
		buildLootContours(polys, contours);
		const std::string &continent = _Continents[_Zones[all[0]].Continent];
		for (uint c = 0; c < contours.size(); ++c)
		{
			CChosen ch;
			ch.Deposit = (pass == 1);
			ch.Continent = continent;
			ch.Pts.swap(contours[c]);
			float minX = 1e30f, minY = 1e30f, maxX = -1e30f, maxY = -1e30f;
			for (uint i = 0; i < ch.Pts.size(); ++i)
			{
				minX = std::min(minX, ch.Pts[i].x); maxX = std::max(maxX, ch.Pts[i].x);
				minY = std::min(minY, ch.Pts[i].y); maxY = std::max(maxY, ch.Pts[i].y);
			}
			ch.Center.set(0.5f * (minX + maxX), 0.5f * (minY + maxY));
			// triangles of the fill, once: a real triangulation, so that the alpha is uniform
			earClipLootRing(ch.Pts, ch.Tris);
			const float dx = std::max(std::max(minX - px, 0.f), px - maxX), dy = std::max(std::max(minY - py, 0.f), py - maxY);
			order.push_back(std::make_pair(dx * dx + dy * dy, (uint32) _Chosen.size()));
			_Chosen.push_back(ch);
		}
	}
	}
	std::sort(order.begin(), order.end());
	std::vector<CChosen> sorted;
	for (uint i = 0; i < order.size(); ++i)
		sorted.push_back(_Chosen[order[i].second]);
	_Chosen.swap(sorted);
	++_Version;
}

//============================================================================================================
void CMissionLootZones::itemsAt(const NLMISC::CVector2f &w, std::vector<CItemHit> &hits) const
{
	hits.clear();
	for (uint g = 0; g < _ItemZoneIds.size(); ++g)
	{
		CItemHit hit;
		hit.Sheet = _ItemSheets[g];
		hit.Deposit = _ItemDeposit[g] != 0;
		hit.MaxQuality = 0;
		hit.Mask = 0;
		hit.PlaceTitle = (hit.Sheet == 0) ? _ItemTitles[g] : 0;
		bool inside = false;
		for (uint k = 0; k < _ItemZoneIds[g].size(); ++k)
		{
			const CZone &z = _Zones[_ItemZoneIds[g][k]];
			if (w.x < (float) z.MinX || w.x > (float) z.MaxX || w.y < (float) z.MinY || w.y > (float) z.MaxY) continue;
			const std::vector<CVector2f> &pts = z.Pts;
			bool in = false;
			for (uint a = 0, b = (uint) pts.size() - 1; a < pts.size(); b = a++)
				if ((pts[a].y > w.y) != (pts[b].y > w.y) && w.x < (pts[b].x - pts[a].x) * (w.y - pts[a].y) / (pts[b].y - pts[a].y) + pts[a].x)
					in = !in;
			if (!in) continue;
			inside = true;
			if (!hit.Deposit) break;
			// several deposit zones may overlap here: the best quality, and the times of any of them
			const uint32 info = _ItemZoneInfo[g][k];
			hit.MaxQuality = std::max(hit.MaxQuality, (uint16) (info >> 16));
			hit.Mask |= (uint16) (info & 0xffff);
		}
		if (inside) hits.push_back(hit);
	}
}

//============================================================================================================
bool CMissionLootZones::getNearest(NLMISC::CVector2f &pos) const
{
	if (_Chosen.empty()) return false;
	pos = _Chosen[0].Center;
	return true;
}

//============================================================================================================
// CGroupMap
//============================================================================================================

//============================================================================================================

NLMISC_REGISTER_OBJECT(CViewBase, CGroupMap, std::string, "map");

CGroupMap::CGroupMap(const TCtorParam &param)
: CInterfaceGroup(param)
{
	_Offset.x = 0.f;
	_Offset.y = 0.f;
	_WorldOffset.x = 0.f;
	_WorldOffset.y = 0.f;
	_Scale = 1.f;
	_UserScale = 1.f;
	_LMFogGeneration = ~0u;
	_LootZonesVersion = ~0u;
	_LootZoneTip = nullptr;
	_LootZoneTipX = _LootZoneTipY = 0;
	_MinH = 50;
	_MaxH = 2000;
	//_MinW = 50;
	_MapTF = nullptr;
	_MapTexture.clear();
	_PlayerPosMaterial = nullptr;
	_PlayerPosTF = nullptr;
	_MapTexW = 0;
	_MapTexH = 0;
	_PlayerPosTexW = 0;
	_PlayerPosTexH = 0;
	_MapLoadFailure = false;
	_PlayerPosLoadFailure = false;
	_WorldSheet = dynamic_cast<CWorldSheet*>(SheetMngr.get(CSheetId("ryzom.world")));
	_CurMap = nullptr;
	_CurContinent = nullptr;
	_Panning = false;
	_HasMoved = false;
	_RightClickLastPos.set(0.f, 0.f);
	// make room for mission targets
	// the targets of the missions, then one more pin per mission for its NEXT_TARGET (see checkCoords)
	_MissionLM.resize(2 * MAX_NUM_MISSIONS * (MAX_NUM_MISSION_TARGETS + 1), nullptr);
	_MissionLMText.resize(2 * MAX_NUM_MISSIONS * (MAX_NUM_MISSION_TARGETS + 1), nullptr);
	_MissionTargetTextIDs.resize(2 * MAX_NUM_MISSIONS * (MAX_NUM_MISSION_TARGETS + 1), 0);
	_MissionTargetTextReceived.resize(2 * MAX_NUM_MISSIONS * (MAX_NUM_MISSION_TARGETS + 1), false);
	_OldPlayerPos.set(0.f, 0.f);
	_PlayerPos.set(0.f, 0.f);
	//
	_TargetLM = nullptr;
	_HomeLM = nullptr;
	_CaravanLM = nullptr;
	_CaravanStateDB = _CaravanPosDB = _CaravanEndDB = nullptr;
	_CaravanShownState = -1;
	_BuildingMarksGeneration = ~0u;
	_GiverMarksGeneration = ~0u;
	_GiverAskTime = 0;
	_GiverNamesPending = 0;
	_GiverPosDirty = true;
	_GiverMapMin.set(0.f, 0.f);
	_GiverMapMax.set(0.f, 0.f);
	_GiverToggleDB = NULL;
	_GiverToggleShown = true;
	_SpireMapMin.set(0.f, 0.f);
	_SpireMapMax.set(0.f, 0.f);
	_SpireToggleDB = NULL;
	_SpiresShown = false;
	_SpireOverlay = NULL;
	_SpireAskTime = 0;
	_CityPlacedW = _CityPlacedH = 0.f;
	_LandmarkFilter.clear();
	_MatchedLandmarks.clear();
	//
	_ScaleMax = 8.f;
	_ScaleMaxR2 = 8.f;
	//
	_TargetPos = nullptr;
	_HomePos = nullptr;
	//
	_MapX = 0;
	_MapY = 0;
	//
	_MapMode = MapMode_Normal;
	_RespawnSelected = 0;
	_RespawnPosReseted = false;
	_RespawnSelectedBitmap = nullptr;
	//
	_WorldToMapDeltaX = 0.f;
	_WorldToMapDeltaY = 0.f;
	//
	_VisibleWorldMin.set(0.f, 0.f);
	_VisibleWorldMax.set(0.f, 0.f);
	//
	_MeterPerPixel = 0.f;
	_FrustumView = nullptr;
	_FrustumViewColor = CRGBA(255, 255, 255, 255);
	_FrustumViewColorOver = CRGBA(255, 255, 255, 127);
	_FrustumOverBlendFactor = 0.f;
	_FrustumViewBlendTimeInMs = 300;
	_SelectionAxisH = nullptr;
	_SelectionAxisV = nullptr;
	//
	_IsIsland = false;
	_WorldFogTx = nullptr;
	_WorldFogLastBuild = 0;
	//
	_PanStartDateInMs = 0;
	_DeltaTimeBeforePanInMs = 0;
	_DeltaPosBeforePan = 0;
	//
	_LuaLoadMapEntered = false;
	m_SearchTargetMap = nullptr;
	m_CenterPending = false;
	m_AutoMap = nullptr;
	m_AutoCandidate = nullptr;
	m_AutoCandidateSince = 0;
	m_AutoContinent = nullptr;
	m_AutoSyncPending = true;
}

//============================================================================================================
CGroupMap::~CGroupMap()
{
	delete _SpireOverlay;
	if (Driver)
	{
		if (!_MapMaterial.empty())
			Driver->deleteMaterial(_MapMaterial);
		if (!_PlayerPosMaterial.empty())
			Driver->deleteMaterial(_PlayerPosMaterial);
		if (!_FogMaterial.empty())
			Driver->deleteMaterial(_FogMaterial);
		if (_WorldFogTx != nullptr)
			Driver->deleteTextureMem(_WorldFogTx);
	}
	for(TDecos::iterator it = _Decos.begin(); it != _Decos.end(); ++it)
	{
		(*it)->onRemove(*this);
	}
}


//============================================================================================================
void CGroupMap::addDeco(IDeco *deco)
{
	if (!deco) return;
	if (_Decos.count(deco))
	{
		nlwarning("Deco added twice.");
		return;
	}
	_Decos.insert(deco);
	deco->onAdd(*this);
	deco->onUpdate(*this);
}

//============================================================================================================
void CGroupMap::removeDeco(IDeco *deco)
{
	if (!deco) return;
	TDecos::iterator it = _Decos.find(deco);
	if (it != _Decos.end())
	{
		deco->onRemove(*this);
		_Decos.erase(it);
	}
	else
	{
		nlwarning("Deco not found");
	}
}

//============================================================================================================
/** Load infos about a landmark
  */
static void loadLandmarkInfo(xmlNodePtr cur, const std::string &prefix, CLandMarkOptions &dest)
{
	CXMLAutoPtr ptr;
	ptr = (char*) xmlGetProp( cur, (xmlChar*)(prefix + "_landmark_tex_normal").c_str());
	if (ptr) dest.LandMarkTexNormal = (const char *) ptr;
	ptr = (char*) xmlGetProp( cur, (xmlChar*)(prefix + "_landmark_tex_over").c_str());
	if (ptr) dest.LandMarkTexOver = (const char *) ptr;
	ptr = (char*) xmlGetProp( cur, (xmlChar*)(prefix + "_landmark_tex_pushed").c_str());
	if (ptr) dest.LandMarkTexPushed = (const char *) ptr;
	ptr = (char*) xmlGetProp( cur, (xmlChar*)(prefix + "_landmark_menu").c_str());
	if (ptr) dest.LandMarkMenu = (const char *) ptr;
	ptr = (char*) xmlGetProp( cur, (xmlChar*)(prefix + "_landmark_color_normal").c_str());
	if (ptr) dest.ColorNormal = CCtrlBase::convertColor(ptr);
	ptr = (char*) xmlGetProp( cur, (xmlChar*)(prefix + "_landmark_color_over").c_str());
	if (ptr) dest.ColorOver = CCtrlBase::convertColor(ptr);
	ptr = (char*) xmlGetProp( cur, (xmlChar*)(prefix + "_landmark_color_pushed").c_str());
	if (ptr) dest.ColorPushed = CCtrlBase::convertColor(ptr);
}


//============================================================================================================
CViewBitmap *CGroupMap::newSelectionAxis(NLMISC::CRGBA color)
{
	CViewBitmap *axis = new CViewBitmap(TCtorParam());
	axis->setActive(false);
	axis->setTexture("blank.tga");
	axis->setModulateGlobalColor(false);
	addView(axis);
	axis->setParent(this);
	axis->setColor(color);
	axis->setScale(true);
	return axis;
}

//============================================================================================================
bool CGroupMap::parse(xmlNodePtr cur, CInterfaceGroup * parentGroup)
{
	if (!CInterfaceGroup::parse(cur, parentGroup)) return false;
	CXMLAutoPtr ptr((const char*) xmlGetProp( cur, (xmlChar*)"min_h" ));
	if (ptr) fromString((const char*) ptr, _MinH);
	ptr = (char*) xmlGetProp( cur, (xmlChar*)"max_h" );
	if (ptr) fromString((const char*)ptr, _MaxH);
	/*ptr = (char*) xmlGetProp( cur, (xmlChar*)"min_w" );
	if (ptr) fromString((const char*)ptr, _MinW);*/

	ptr = (char*) xmlGetProp( cur, (xmlChar*)"map_mode" );
	if (ptr)
	{
		string sTmp = ptr.str();
		if (sTmp == "normal")
			_MapMode = MapMode_Normal;
		else if (sTmp == "death")
			_MapMode = MapMode_Death;
		else if (sTmp == "spawn_squad")
			_MapMode = MapMode_SpawnSquad;
	}

	ptr = (char*) xmlGetProp( cur, (xmlChar*)"frustum_view_color" );
	if (ptr)
	{
		_FrustumViewColor = convertColor (ptr);
	}
	ptr = (char*) xmlGetProp( cur, (xmlChar*)"frustum_view_color_over" );
	if (ptr)
	{
		_FrustumViewColorOver = convertColor (ptr);
	}
	ptr = (char*) xmlGetProp( cur, (xmlChar*)"frustum_view_blend_time_in_ms" );
	if (ptr)
	{
		fromString((const char*)ptr, _FrustumViewBlendTimeInMs);
	}


	if (Driver)
	{
		if (_MapMaterial.empty())
		{
			// create material for the world map
			_MapMaterial = Driver->createMaterial();
			if (!_MapMaterial.empty())
			{
				_MapMaterial.initUnlit();
				_MapMaterial.setSrcBlend(NL3D::UMaterial::srcalpha);
				_MapMaterial.setDstBlend(NL3D::UMaterial::invsrcalpha);
				_MapMaterial.setBlend(true);
				_MapMaterial.setZFunc(NL3D::UMaterial::always);
				_MapMaterial.setZWrite(false);
				// Setup stage 0
				_MapMaterial.texEnvOpRGB(0, NL3D::UMaterial::Modulate);
				_MapMaterial.texEnvArg0RGB(0, NL3D::UMaterial::Texture, NL3D::UMaterial::SrcColor);
				_MapMaterial.texEnvArg1RGB(0, NL3D::UMaterial::Diffuse, NL3D::UMaterial::SrcColor);
				_MapMaterial.texEnvOpAlpha(0, NL3D::UMaterial::Modulate);
				_MapMaterial.texEnvArg0Alpha(0, NL3D::UMaterial::Texture, NL3D::UMaterial::SrcAlpha);
				_MapMaterial.texEnvArg1Alpha(0, NL3D::UMaterial::Diffuse, NL3D::UMaterial::SrcAlpha);
				// Setup stage 1
				// Classic+ fog of war: the fog texture holds the cloud colour in RGB and the explored mask in alpha
				// (255 keeps the map); the fog is fully opaque, also over the transparent parts of the map
				// out = arg0 * texAlpha + arg1 * (1 - texAlpha)
				_MapMaterial.texEnvOpRGB(1, NL3D::UMaterial::InterpolateTexture);
				_MapMaterial.texEnvArg0RGB(1, NL3D::UMaterial::Previous, NL3D::UMaterial::SrcColor);
				_MapMaterial.texEnvArg1RGB(1, NL3D::UMaterial::Texture, NL3D::UMaterial::SrcColor);
				_MapMaterial.texEnvOpAlpha(1, NL3D::UMaterial::InterpolateTexture);
				_MapMaterial.texEnvArg0Alpha(1, NL3D::UMaterial::Previous, NL3D::UMaterial::SrcAlpha);
				_MapMaterial.texEnvArg1Alpha(1, NL3D::UMaterial::Constant, NL3D::UMaterial::SrcAlpha);
				_MapMaterial.getObjectPtr()->texConstantColor(1, NLMISC::CRGBA(255, 255, 255, 255));
			}
		}
		if (_FogMaterial.empty())
		{
			// Classic+: fog overlay for the world map: the fog texture's RGB, opaque where the fog texture alpha is 0 (unexplored)
			_FogMaterial = Driver->createMaterial();
			if (!_FogMaterial.empty())
			{
				_FogMaterial.initUnlit();
				_FogMaterial.setSrcBlend(NL3D::UMaterial::srcalpha);
				_FogMaterial.setDstBlend(NL3D::UMaterial::invsrcalpha);
				_FogMaterial.setBlend(true);
				_FogMaterial.setZFunc(NL3D::UMaterial::always);
				_FogMaterial.setZWrite(false);
				_FogMaterial.texEnvOpRGB(0, NL3D::UMaterial::Replace);
				_FogMaterial.texEnvArg0RGB(0, NL3D::UMaterial::Texture, NL3D::UMaterial::SrcColor);
				_FogMaterial.texEnvOpAlpha(0, NL3D::UMaterial::Modulate);
				_FogMaterial.texEnvArg0Alpha(0, NL3D::UMaterial::Texture, NL3D::UMaterial::InvSrcAlpha);
				_FogMaterial.texEnvArg1Alpha(0, NL3D::UMaterial::Diffuse, NL3D::UMaterial::SrcAlpha);
			}
		}
		if (_PlayerPosMaterial.empty())
		{
			// create material for the world map
			_PlayerPosMaterial = Driver->createMaterial();
			if (!_PlayerPosMaterial.empty())
			{
				_PlayerPosMaterial.initUnlit();
				_PlayerPosMaterial.setSrcBlend(NL3D::UMaterial::srcalpha);
				_PlayerPosMaterial.setDstBlend(NL3D::UMaterial::invsrcalpha);
				_PlayerPosMaterial.setBlend(true);
				_PlayerPosMaterial.setZFunc(NL3D::UMaterial::always);
				_PlayerPosMaterial.setZWrite(false);
			}
		}
	}
	// continent landmarks
	loadLandmarkInfo(cur, "continent", _ContinentLMOptions);
	loadLandmarkInfo(cur, "mission", _MissionLMOptions);
	loadLandmarkInfo(cur, "user",   _UserLMOptions);
	loadLandmarkInfo(cur, "target", _TargetLMOptions);
	// home aspect depends on race
	EGSPD::CPeople::TPeople people = EGSPD::CPeople::Fyros;
	if (PlayerSelectedSlot < CharacterSummaries.size())
	{
		people = CharacterSummaries[people].People;
	}
	switch(people)
	{
		case EGSPD::CPeople::Fyros: loadLandmarkInfo(cur, "home_fyros", _HomeLMOptions); break;
		case EGSPD::CPeople::Matis: loadLandmarkInfo(cur, "home_matis", _HomeLMOptions); break;
		case EGSPD::CPeople::Zorai: loadLandmarkInfo(cur, "home_zorai", _HomeLMOptions); break;
		case EGSPD::CPeople::Tryker: loadLandmarkInfo(cur, "home_tryker", _HomeLMOptions); break;
		default: break;
	}
	loadLandmarkInfo(cur, "respawn", _RespawnLMOptions);
	// animal landmark
	loadLandmarkInfo(cur, "animal", _AnimalLMOptions);
	// animal(in stable) landmark
	loadLandmarkInfo(cur, "animal_stable", _AnimalStableLMOptions);
	// animal(dead) landmark
	loadLandmarkInfo(cur, "animal_dead", _AnimalDeadLMOptions);
	// teammate landmark
	loadLandmarkInfo(cur, "teammate", _TeammateLMOptions);
	// apartments and guild hall of the player (Classic+)
	loadLandmarkInfo(cur, "apartment", _ApartmentLMOptions);
	loadLandmarkInfo(cur, "guildhall", _GuildHallLMOptions);
	// bots that have a mission for the player (Classic+)
	loadLandmarkInfo(cur, "giver", _GiverLMOptions);
	loadLandmarkInfo(cur, "rite", _RiteLMOptions);
	// Classic+: the caravan, travelling and camped
	loadLandmarkInfo(cur, "caravan", _CaravanLMOptions);
	loadLandmarkInfo(cur, "caravan_camp", _CaravanCampLMOptions);

	// player pos
	ptr = (char*) xmlGetProp( cur, (xmlChar*)"player_pos_tex" );
	if (ptr) _PlayerPosTexName = (const char *) ptr;
	// name of compass for targeting
	ptr = (char*) xmlGetProp( cur, (xmlChar*)"compass" );
	if (ptr) _CompassId = (const char *) ptr;

	if (_MapMode == MapMode_Normal)
	{
		// create home, target & respawn landmarks
		_TargetLM = createLandMarkButton(_TargetLMOptions);
		if (_TargetLM)
		{
			_TargetLM->setParent(this);
			addCtrl(_TargetLM);
		}
		_HomeLM = createLandMarkButton(_HomeLMOptions);
		if (_HomeLM)
		{
			_HomeLM->setParent(this);
			addCtrl(_HomeLM);
			_HomeLM->setDefaultContextHelp(NLMISC::CI18N::get("uiHome"));
		}

		// create animals Landmark: pack Animals.
		_AnimalLM.resize(MAX_INVENTORY_ANIMAL);
		for(uint i=0;i<_AnimalLM.size();i++)
		{
			_AnimalLM[i] = createLandMarkButton(_AnimalLMOptions);
			if(_AnimalLM[i])
			{
				_AnimalLM[i]->setParent(this);
				addCtrl(_AnimalLM[i]);
				_AnimalLM[i]->setDefaultContextHelp(NLMISC::CI18N::get(NLMISC::toString("uiPATitleMount%d", i+1)));
			}
		}

		// Classic+: the caravan (hidden until the server sends a caravan)
		_CaravanLM = createLandMarkButton(_CaravanLMOptions);
		if (_CaravanLM)
		{
			_CaravanLM->setScale(true);
			_CaravanLM->setW(32); // the procession is shown at full size, the camp at half size
			_CaravanLM->setH(32);
			_CaravanLM->setActive(false);
			_CaravanLM->setParent(this);
			addCtrl(_CaravanLM);
		}

		// Classic+: the event notices (hidden while their slot is free)
		_NoticeLM.resize(EventNoticeCount);
		for (uint i = 0; i < _NoticeLM.size(); ++i)
		{
			_NoticeLM[i] = createLandMarkButton(_CaravanCampLMOptions);
			if (_NoticeLM[i] == nullptr)
				continue;
			_NoticeLM[i]->setScale(true);
			_NoticeLM[i]->setW(32);
			_NoticeLM[i]->setH(32);
			_NoticeLM[i]->setTextureOver("");
			_NoticeLM[i]->setRenderLayer(_RenderLayer + 1); // above their glow
			_NoticeLM[i]->setActionOnLeftClick("event_notice_show");
			_NoticeLM[i]->setParamsOnLeftClick(toString("%u", i));
			_NoticeLM[i]->setActive(false);
			_NoticeLM[i]->setParent(this);
			addCtrl(_NoticeLM[i]);
		}

		// create teammates Landmark
		_TeammateLM.resize(MaxNumPeopleInTeam);
		for(uint i=0; i < MaxNumPeopleInTeam; i++)
		{
			_TeammateLM[i] = createLandMarkButton(_TeammateLMOptions);
			if(_TeammateLM[i])
			{
				_TeammateLM[i]->setParent(this);
				addCtrl(_TeammateLM[i]);
				_TeammateLM[i]->setDefaultContextHelp(NLMISC::CI18N::get(NLMISC::toString("uittLMTeam%d",i)));
			}
		}
	}

	//
	_ScaleMax = ClientCfg.MaxMapScale;
	ptr = (char*) xmlGetProp( cur, (xmlChar*)"scale_max" );
	if (ptr) fromString((const char *) ptr, _ScaleMax);
	//
	_ScaleMaxR2 = ClientCfg.R2EDMaxMapScale;
	ptr = (char*) xmlGetProp( cur, (xmlChar*)"scale_max_r2" );
	if (ptr) fromString((const char *) ptr, _ScaleMaxR2);
	//
	if ((_MapMode == MapMode_Death) || (_MapMode == MapMode_SpawnSquad))
	{
		string stmp = "w_answer_16_valid.tga";
		ptr = (char*) xmlGetProp( cur, (xmlChar*)"respawn_selected" );
		if (ptr) stmp = (const char*)ptr;
		ptr = (char*) xmlGetProp( cur, (xmlChar*)"respawn_button" );
		if (ptr) _RespawnButton = (const char*)ptr;
		_RespawnSelectedBitmap = new CViewBitmap(CViewBase::TCtorParam());
		static int statRP = 0;
		_RespawnSelectedBitmap->setId(getId()+":rp"+toString(statRP++));
		_RespawnSelectedBitmap->setTexture(stmp);
		_RespawnSelectedBitmap->setParent(this);
		_RespawnSelectedBitmap->setParentPosRef(Hotspot_MM);
		_RespawnSelectedBitmap->setPosRef(Hotspot_MM);
		addView(_RespawnSelectedBitmap);

		//CCtrlBaseButton *pCB = dynamic_cast<CCtrlBaseButton*>(CWidgetManager::getInstance()->getElementFromId(_RespawnButton));
		//if (pCB != NULL) pCB->setActive(false);
	}
	nlassert(!_FrustumView);
	CViewBase::TCtorParam param;
	_FrustumView = new CCtrlQuad( param );
	_FrustumView->setActive(false);
	addView(_FrustumView);
	_FrustumView->setParent(this);
	ptr = (char*) xmlGetProp( cur, (xmlChar*)"frustum_view_texture" );

	const char* value;
	if (ptr)
	{
		value = ptr;
	}
	else
	{
		value = "r2_frustum.tga";
	}
	_FrustumView->setTexture(value);
	_FrustumView->setModulateGlobalColor(false);
	//
	nlassert(!_SelectionAxisH);
	nlassert(!_SelectionAxisV);
	CRGBA axisColor = CRGBA(0, 0, 0, 127);
	ptr = (char*) xmlGetProp( cur, (xmlChar*)"selection_axis_color" );
	if (ptr)
	{
		axisColor = convertColor(ptr);
	}
	_SelectionAxisH = newSelectionAxis(axisColor);
	_SelectionAxisV = newSelectionAxis(axisColor);

	// load all islands
	R2::CScenarioEntryPoints &sep = R2::CScenarioEntryPoints::getInstance();
	try
	{
		sep.loadCompleteIslands();
		const R2::CScenarioEntryPoints::TCompleteIslands &completeIslands = sep.getCompleteIslands();
		_Islands.reserve(completeIslands.size());
		for(uint k = 0; k < completeIslands.size(); ++k)
		{
			SMap island;
			island.Name = completeIslands[k].Island;
			island.ContinentName.clear(); // no access to world map for now ...
			island.MinX = (float) completeIslands[k].XMin;
			island.MinY = (float) completeIslands[k].YMin;
			island.MaxX = (float) completeIslands[k].XMax;
			island.MaxY = (float) completeIslands[k].YMax;
			// post fix with current season
			island.BitmapName = completeIslands[k].Island + "_sp.tga";
			_Islands.push_back(island);
		}
	}
	catch(const NLMISC::EFile &e)
	{
		nlwarning("%s", e.what());
	}
	return true;
}

//============================================================================================================
void CGroupMap::updateSelectionAxisSize()
{
	if (_SelectionAxisH->getActive())
	{
		_SelectionAxisH->setW(_WReal);
		_SelectionAxisH->setH(1);
		_SelectionAxisV->setW(1);
		_SelectionAxisV->setH(_HReal);
	}
}

//============================================================================================================
void CGroupMap::setSelectionAxis(bool active, const NLMISC::CVector2f &pos /*=NLMISC::CVector2f::Null*/)
{
	_SelectionAxisH->setActive(active);
	_SelectionAxisV->setActive(active);
	if (active)
	{
		sint32 x, y;
		worldToWindowSnapped(x, y, pos);
		_SelectionAxisH->setX(0);
		_SelectionAxisH->setY(y);
		_SelectionAxisV->setX(x);
		_SelectionAxisV->setY(0);
		updateSelectionAxisSize();
		_SelectionAxisH->invalidateCoords();
		_SelectionAxisV->invalidateCoords();
	}
}

//============================================================================================================
bool CGroupMap::getCtrlsUnder (sint32 x, sint32 y, sint32 clipX, sint32 clipY, sint32 clipW, sint32 clipH, std::vector<CCtrlBase*> &vICL)
{
	if (!((x >= _XReal) &&
		(x < (_XReal + _WReal))&&
		(y > _YReal) &&
		(y <= (_YReal+ _HReal))))
		return false;
	// test against current clip
	computeCurrentClipContribution(clipX, clipY, clipW, clipH,
								   clipX, clipY, clipW, clipH);

	if (!((x > clipX) &&
		(x < (clipX + clipW))&&
		(y > clipY) &&
		(y < (clipY + clipH))))
		return false;

//	bool bFound = false;
	for (uint32 i = 0; i < _PolyButtons.size(); ++i)
	{
		if (_PolyButtons[i]->contains(CVector2f((float)x,(float)y)))
		{
			vICL.push_back(_PolyButtons[i]);
//			bFound = true;
		}
	}
	return CInterfaceGroup::getCtrlsUnder(x, y, clipX, clipY, clipW, clipH, vICL);
}

//============================================================================================================
inline void CGroupMap::updateButtonPos(CLandMarkButton &dest) const
{
	sint32 x, y;
	mapToWindowSnapped(x, y, dest.Pos);
	dest.setX(x);
	dest.setY(y);
}


//============================================================================================================
void CGroupMap::updateCoords()
{
	updateSelectionAxisSize();
	//
	CGroupContainer *enclosingContainer = static_cast< CGroupContainer* >( getEnclosingContainer() );

	if (!enclosingContainer || !enclosingContainer->getActive()) return;
	// update position of landmarks
	updateScale();
	// Look if we want to display some details info
	// Show / Hide details with the ratio indicating the meter per pixel of screen
	//
	float denomU = _MapTexW * _Scale;
	_WorldToMapDeltaX = denomU != 0 ? 1.f / denomU : 0.f;
	//

	float denomV = _MapTexH * _Scale;
	_WorldToMapDeltaY = denomV != 0 ? 1.f / denomV : 0.f;
	//
	CInterfaceGroup::updateCoords();
	//
	if (_MapMode == MapMode_Normal)
	{
		//
		float minU, minV, maxU, maxV;
		computeUVRect(minU, minV, maxU, maxV);
		mapToWorld(_VisibleWorldMin, CVector2f(minU,maxV));
		mapToWorld(_VisibleWorldMax, CVector2f(maxU,minV));
		sint32 mapW = std::min(_MapW, _WReal);
		_MeterPerPixel = (_VisibleWorldMax.x - _VisibleWorldMin.x) / mapW;
//		bool newLandMarkShown = false;
		uint i;
		updateLandMarkFog();
		for (i = 0; i < _ContinentLM.size(); ++i)
		{
			if (_ContinentLM[i]->Fogged)
				_ContinentLM[i]->setActive(false);
			else if (_ContinentLM[i]->SearchMatch)
				_ContinentLM[i]->setActive(true);
			else
				setupFromZoom(_ContinentLM[i], _ContinentLM[i]->Type, _MeterPerPixel);
		}
		// Classic+: on the map of a city the street and place names would cover the icons: they show once zoomed in (two steps)
		const bool hideStreets = !_CityLM.empty() && _UserScale < 1.6f;
		for (i = 0; i < _ContinentText.size(); ++i)
		{
			if (_ContinentText[i]->Fogged)
				_ContinentText[i]->setActive(false);
			else if (_ContinentText[i]->SearchMatch)
				_ContinentText[i]->setActive(true);
			else if (hideStreets && (_ContinentText[i]->Type == CContLandMark::Street || _ContinentText[i]->Type == CContLandMark::Place))
				_ContinentText[i]->setActive(false);
			else
				setupFromZoom(_ContinentText[i], _ContinentText[i]->Type, _MeterPerPixel);
		}
		//
		updateLandMarkList(_ContinentLM);
		updateLandMarkTextList(_ContinentText);
		updateLandMarkList(_UserLM);
		updateLandMarkList(_MissionLM);
		for (i = 0; i < _MissionLMText.size(); ++i)
		{
			CLandMarkText *t = _MissionLMText[i];
			if (t == nullptr) continue;
			t->setActive(_MissionLM[i] != nullptr && _MissionLM[i]->getActive());
			sint32 x, y;
			mapToWindowSnapped(x, y, _MissionLM[i]->Pos);
			t->setX(x + 10);
			t->setY(y);
		}
		// target
		if (_TargetLM && _TargetLM->getActive()) updateButtonPos(*_TargetLM);
		// home
		if (_HomeLM && _HomeLM->getActive()) updateButtonPos(*_HomeLM);
		// animals
		updateLandMarkList(_AnimalLM);
		// caravan (Classic+)
		if (_CaravanLM && _CaravanLM->getActive()) updateButtonPos(*_CaravanLM);
		// event notices (Classic+)
		updateLandMarkList(_NoticeLM);
		// teammates
		updateLandMarkList(_TeammateLM);
		// apartments and guild hall (never fogged)
		updateLandMarkList(_BuildingLM);
		updateLandMarkList(_GiverLM);
		updateLandMarkList(_SpireLM);
		updateCityMarks();

		for (uint32 i = 0; i < _PolyButtons.size(); ++i)
			_PolyButtons[i]->updateCoords();
		updateLootZones();
	}
	//
	updateLandMarkList(_RespawnLM);

	// user decorations
	for(TDecos::iterator it = _Decos.begin(); it != _Decos.end(); ++it)
	{
		(*it)->onUpdate(*this);
	}
	//
	CInterfaceGroup::updateCoords(); // must update coords twice : first is to get map size and meter per pixel -> this allow to know which landmark are visible
	                                 //second is to update (possibly newly visible) landmarks position
}


//============================================================================================================
void CGroupMap::worldToMap(NLMISC::CVector2f &dest,const NLMISC::CVector2f &src) const
{
	dest.x = _MapMinCorner.x != _MapMaxCorner.x ? (src.x - _MapMinCorner.x) / (_MapMaxCorner.x - _MapMinCorner.x) : _MapMinCorner.x;
	dest.y = _MapMinCorner.y != _MapMaxCorner.y ? 1.f - (src.y - _MapMinCorner.y) / (_MapMaxCorner.y - _MapMinCorner.y) : 1.f - _MapMinCorner.y;
}

//============================================================================================================
void CGroupMap::mapToWorld(NLMISC::CVector2f &dest,const NLMISC::CVector2f &src) const
{
	dest.x = src.x * (_MapMaxCorner.x - _MapMinCorner.x) + _MapMinCorner.x;
	dest.y = (1.f - src.y) *  (_MapMaxCorner.y - _MapMinCorner.y) +  _MapMinCorner.y;
}


/*
//============================================================================================================
void CGroupMap::mapToScreen(sint32 &px, sint32 &py, const NLMISC::CVector2f &src) const
{
	px = (sint32) (_XReal + (src.x - (_PlayerPos.x + _Offset.x)) * _MapTexW * _Scale);
	py = (sint32) (_YReal + _HReal - (src.y - (_PlayerPos.y + _Offset.y)) * _MapTexH * _Scale);
}

//============================================================================================================
void CGroupMap::mapToWindow(sint32 &px, sint32 &py, const NLMISC::CVector2f &src) const
{
	px = (sint32) ((src.x - (_PlayerPos.x + _Offset.x)) * _MapTexW * _Scale);
	py = (sint32) (_HReal - (src.y - (_PlayerPos.y + _Offset.y)) * _MapTexH * _Scale);
}
*/

//============================================================================================================
void CGroupMap::worldToWindow(NLMISC::CVector2f &dest, const NLMISC::CVector2f &src) const
{
	worldToMap(dest, src);
	mapToWindow(dest, dest);
}

//============================================================================================================
void CGroupMap::worldToWindowSnapped(sint32 &px,sint32 &py, const NLMISC::CVector2f &src) const
{
	NLMISC::CVector2f snappedPos;
	snappedPos.x = _WorldToMapDeltaX != 0.f ? (src.x - fmodf(src.x, _WorldToMapDeltaX)) : src.x;
	snappedPos.y = _WorldToMapDeltaY != 0.f ? (src.y - fmodf(src.y, _WorldToMapDeltaY)) : src.y;
	worldToMap(snappedPos, snappedPos);
	mapToWindow(px, py, snappedPos);
}

//============================================================================================================
void CGroupMap::mapToWindowSnapped(sint32 &px,sint32 &py, const NLMISC::CVector2f &src) const
{
	NLMISC::CVector2f snappedPos;
	snappedPos.x = _WorldToMapDeltaX != 0.f ? (src.x - fmodf(src.x, _WorldToMapDeltaX)) : src.x;
	snappedPos.y = _WorldToMapDeltaY != 0.f ? (src.y - fmodf(src.y, _WorldToMapDeltaY)) : src.y;
	mapToWindow(px, py, snappedPos);
}

//============================================================================================================
void CGroupMap::mapToScreen(sint32 &px, sint32 &py, const NLMISC::CVector2f &src) const
{
	px = (sint32) (_XReal + _MapX + (src.x - (_PlayerPos.x + _Offset.x)) * _MapTexW * _Scale);
	py = (sint32) (_YReal + _MapY + _HReal - (src.y - (_PlayerPos.y + _Offset.y)) * _MapTexH * _Scale);
}

//============================================================================================================
void CGroupMap::windowToScreen(sint32 &destX, sint32 &destY, sint32 srcX, sint32 srcY) const
{
	destX = srcX + _XReal;
	destY = srcY + _YReal;
}

//============================================================================================================
void CGroupMap::mapToWindow(sint32 &px, sint32 &py, const NLMISC::CVector2f &src) const
{
	px = (sint32) ((src.x - (_PlayerPos.x + _Offset.x)) * _MapTexW * _Scale) + _MapX;
	py = (sint32) (_HReal - (src.y - (_PlayerPos.y + _Offset.y)) * _MapTexH * _Scale) + _MapY;
}

//============================================================================================================
void CGroupMap::mapToWindow(NLMISC::CVector2f &dest,const NLMISC::CVector2f &src) const
{
	dest.x = ((src.x - (_PlayerPos.x + _Offset.x)) * _MapTexW * _Scale) + (float) _MapX;
	dest.y = (sint32) (_HReal - (src.y - (_PlayerPos.y + _Offset.y)) * _MapTexH * _Scale) + (float) _MapY;
}

//============================================================================================================
void CGroupMap::screenToMap(NLMISC::CVector2f &dest, sint32 px, sint32 py) const
{
	if (_MapTexW == 0 || _MapTexH == 0)
	{
		dest.set(0.f, 0.f);
		return;
	}
	dest.x = (px - (_XReal + _MapX)) / (_MapTexW * _Scale) + _PlayerPos.x + _Offset.x;
	dest.y = (_YReal + _HReal + _MapY - py) / (_MapTexH * _Scale) + _PlayerPos.y + _Offset.y;
}

//============================================================================================================
void CGroupMap::windowToMap(NLMISC::CVector2f &dest,sint32 px,sint32 py) const
{
	if (_MapTexW == 0 || _MapTexH == 0)
	{
		dest.set(0.f, 0.f);
		return;
	}
	dest.x = ((px + 0.5f) -  _MapX) / (_MapTexW * _Scale) + _PlayerPos.x + _Offset.x;
	dest.y = (_HReal + _MapY - (py - 0.5f)) / (_MapTexH * _Scale) + _PlayerPos.y + _Offset.y;
}

//============================================================================================================
void CGroupMap::updateBuildingMarks()
{
	if (_MapMode != MapMode_Normal)
		return;

	// (re)create the landmarks when the server sent a new list
	if (_BuildingMarksGeneration != MapBuildingMarksGeneration)
	{
		_BuildingMarksGeneration = MapBuildingMarksGeneration;
		removeLandMarks(_BuildingLM);
		for (uint i = 0; i < MapBuildingMarks.size(); ++i)
		{
			const CMapBuildingMark &mark = MapBuildingMarks[i];
			const bool guildHall = (mark.Type == 1);
			CLandMarkButton *lmb = createLandMarkButton(guildHall ? _GuildHallLMOptions : _ApartmentLMOptions);
			// the building icons are 32x32: shown at half size
			lmb->setScale(true);
			lmb->setW(16);
			lmb->setH(16);
			lmb->setParent(this);
			addCtrl(lmb);
			std::string tooltip = CI18N::get(guildHall ? "uiMapGuildHall" : "uiMapApartment");
			if (!mark.Region.empty())
			{
				const std::string region = CStringManagerClient::getPlaceLocalizedName(mark.Region);
				if (!region.empty())
					tooltip += " - " + region;
			}
			lmb->setDefaultContextHelp(tooltip);
			_BuildingLM.push_back(lmb);
		}
	}

	// position them; one outside the area of this map (another continent) is hidden
	for (uint i = 0; i < _BuildingLM.size() && i < MapBuildingMarks.size(); ++i)
	{
		const CMapBuildingMark &mark = MapBuildingMarks[i];
		NLMISC::CVector2f mapPos;
		worldToMap(mapPos, NLMISC::CVector2f(mark.X * 0.001f, mark.Y * 0.001f));
		if (mapPos.x < 0.f || mapPos.x > 1.f || mapPos.y < 0.f || mapPos.y > 1.f)
		{
			_BuildingLM[i]->setActive(false);
			continue;
		}
		updateLMPosFromDBPos(_BuildingLM[i], mark.X, mark.Y);
	}
}

//============================================================================================================
// Classic+: "52m" / "4m 10s" / "30s" / "1h 05m"
std::string caravanTimeText(sint32 seconds)
{
	if (seconds < 0)
		seconds = 0;
	if (seconds >= 3600)
		return NLMISC::toString("%dh %02dm", seconds / 3600, (seconds % 3600) / 60);
	if (seconds >= 600)
		return NLMISC::toString("%dm", seconds / 60);
	if (seconds >= 60)
		return NLMISC::toString("%dm %02ds", seconds / 60, seconds % 60);
	return NLMISC::toString("%ds", seconds);
}

//============================================================================================================
// Classic+: the caravan on the map. STATE: 0 none, 1 arriving, 2 camped, 3 leaving; POS: X << 32 | Y in millimeters (like the pack
// animals); END: server tick the phase ends at. Hidden when there is none or when it is outside the map shown (another continent).
void CGroupMap::updateCaravanMark()
{
	if (_CaravanLM == nullptr)
		return;
	if (_CaravanStateDB == nullptr || _CaravanPosDB == nullptr || _CaravanEndDB == nullptr)
	{
		_CaravanStateDB = NLGUI::CDBManager::getInstance()->getDbProp("SERVER:CARAVAN:STATE", false);
		_CaravanPosDB = NLGUI::CDBManager::getInstance()->getDbProp("SERVER:CARAVAN:POS", false);
		_CaravanEndDB = NLGUI::CDBManager::getInstance()->getDbProp("SERVER:CARAVAN:END", false);
		if (_CaravanStateDB == nullptr || _CaravanPosDB == nullptr || _CaravanEndDB == nullptr)
			return;
	}

	const sint32 state = _CaravanStateDB->getValue32();
	sint32 px = 0, py = 0;
	if (state != 0 && !_IsIsland)
	{
		const sint64 pos = _CaravanPosDB->getValue64();
		px = (sint32)(pos >> 32);
		py = (sint32)pos;
		// the world map: the camp only (not the walking procession, which the continent maps keep under their fog), at its place in
		// its continent's click zone
		if (_CurMap != nullptr && _CurMap->Name == "world")
		{
			NLMISC::CVector2f worldMapPos(px * 0.001f, py * 0.001f);
			if (state == 2 && caravanToWorldMap(worldMapPos))
			{
				px = (sint32)(worldMapPos.x * 1000.f);
				py = (sint32)(worldMapPos.y * 1000.f);
			}
			else
				px = py = 0;
		}
		NLMISC::CVector2f mapPos;
		worldToMap(mapPos, NLMISC::CVector2f(px * 0.001f, py * 0.001f));
		if (mapPos.x < 0.f || mapPos.x > 1.f || mapPos.y < 0.f || mapPos.y > 1.f)
			px = py = 0;
		// the camp shows through the map fog (everyone hears where it is); the walking procession only where the map is explored
		else if (state != 2 && _CurContinent != nullptr && _CurContinent->FoW.fogActive() && !isAreaExplored(mapPos, 10.f))
			px = py = 0;
	}
	updateLMPosFromDBPos(_CaravanLM, px, py);
	if (!_CaravanLM->getActive())
	{
		// back to the procession icon for the next time
		if (_CaravanShownState == 2)
		{
			_CaravanLM->setTexture(_CaravanLMOptions.LandMarkTexNormal);
			_CaravanLM->setTexturePushed(_CaravanLMOptions.LandMarkTexPushed);
			_CaravanLM->setW(32);
			_CaravanLM->setH(32);
		}
		_CaravanShownState = -1;
		return;
	}

	// the icon (camp fire / procession) and the tooltip (what it is and the time left), set when one of them changes
	const bool camped = (state == 2);
	std::string timeText;
	if (state != 3)
	{
		NLMISC::CCDBNodeLeaf *tick = NLGUI::CDBManager::getInstance()->getDbProp("UI:VARIABLES:CURRENT_SERVER_TICK", false);
		const sint64 left = _CaravanEndDB->getValue64() - (tick ? tick->getValue64() : 0);
		timeText = caravanTimeText((sint32)(left / 10));
	}
	if (state == _CaravanShownState && timeText == _CaravanShownTime)
		return;
	if ((state == 2) != (_CaravanShownState == 2))
	{
		const CLandMarkOptions &options = camped ? _CaravanCampLMOptions : _CaravanLMOptions;
		_CaravanLM->setTexture(options.LandMarkTexNormal);
		_CaravanLM->setTexturePushed(options.LandMarkTexPushed);
		_CaravanLM->setW(camped ? 16 : 32);
		_CaravanLM->setH(camped ? 16 : 32);
		_CaravanLM->invalidateCoords();
	}
	_CaravanShownState = state;
	_CaravanShownTime = timeText;
	std::string tooltip = CI18N::get(camped ? "uiCaravanMapCamp" : (state == 3 ? "uiCaravanMapLeave" : "uiCaravanMapArrive"));
	strFindReplace(tooltip, "%time", timeText);
	_CaravanLM->setDefaultContextHelp(tooltip);
}

//============================================================================================================
// Classic+: the event notices on the map, through its fog as the caravan camp: everyone hears where they are
void CGroupMap::updateNoticeMarks()
{
	CEventNoticeReader &reader = CEventNoticeReader::getInstance();
	reader.update();
	for (uint i = 0; i < _NoticeLM.size(); ++i)
	{
		CLandMarkButton *lm = _NoticeLM[i];
		if (lm == nullptr)
			continue;
		const CEventNotice *notice = reader.findSlot(i);
		bool shown = notice != nullptr && notice->HasPos && _CurMap != nullptr && !_IsIsland;
		NLMISC::CVector2f pos;
		if (shown)
		{
			pos = notice->Pos;
			if (_CurMap->Name == "world")
				shown = caravanToWorldMap(pos);
			NLMISC::CVector2f mapPos;
			worldToMap(mapPos, pos);
			shown = shown && mapPos.x >= 0.f && mapPos.x <= 1.f && mapPos.y >= 0.f && mapPos.y <= 1.f;
		}
		if (!shown)
		{
			lm->setActive(false);
			continue;
		}
		updateLMPosFromDBPos(lm, (sint32)(pos.x * 1000.f), (sint32)(pos.y * 1000.f));
		if (lm->getTexture() != notice->Icon)
		{
			lm->setTexture(notice->Icon);
			lm->setTexturePushed(notice->Icon);
		}
		string tooltip;
		lm->getContextHelp(tooltip);
		if (tooltip != notice->Info)
			lm->setDefaultContextHelp(notice->Info);
	}
}

//============================================================================================================
// Classic+: the world map draws each continent as a click zone of its own; a position on a continent map (metres) is scaled from
// that map's bounding box to the bounding box of its click zone
bool CGroupMap::caravanToWorldMap(NLMISC::CVector2f &pos) const
{
	if (_WorldSheet == nullptr || _CurMap == nullptr)
		return false;
	for (uint i = 0; i < _CurMap->Children.size(); ++i)
	{
		const SMap::SChild &child = _CurMap->Children[i];
		const SMap *cont = nullptr;
		for (uint j = 0; j < _WorldSheet->Maps.size() && cont == nullptr; ++j)
			if (_WorldSheet->Maps[j].Name == child.Name)
				cont = &_WorldSheet->Maps[j];
		if (cont == nullptr || cont->MaxX <= cont->MinX || cont->MaxY <= cont->MinY
			|| pos.x < cont->MinX || pos.x > cont->MaxX || pos.y < cont->MinY || pos.y > cont->MaxY)
			continue;
		for (uint k = 0; k < ContinentMngr.WorldMap.size(); ++k)
		{
			const CContLandMark &lm = ContinentMngr.WorldMap[k];
			if (lm.TitleTextID != child.ZoneName || lm.Zone.VPoints.empty())
				continue;
			NLMISC::CVector2f zmin(lm.Zone.VPoints[0].x, lm.Zone.VPoints[0].y), zmax = zmin;
			for (uint p = 1; p < lm.Zone.VPoints.size(); ++p)
			{
				zmin.x = std::min(zmin.x, lm.Zone.VPoints[p].x);
				zmin.y = std::min(zmin.y, lm.Zone.VPoints[p].y);
				zmax.x = std::max(zmax.x, lm.Zone.VPoints[p].x);
				zmax.y = std::max(zmax.y, lm.Zone.VPoints[p].y);
			}
			pos.x = zmin.x + (pos.x - cont->MinX) / (cont->MaxX - cont->MinX) * (zmax.x - zmin.x);
			pos.y = zmin.y + (pos.y - cont->MinY) / (cont->MaxY - cont->MinY) * (zmax.y - zmin.y);
			return true;
		}
	}
	return false;
}

//============================================================================================================
void CGroupMap::updateGiverMarks()
{
	if (_MapMode != MapMode_Normal)
		return;

	// the toggle button of the toolbar hides the mission givers only: the rites stay on the map
	if (_GiverToggleDB == NULL)
		_GiverToggleDB = NLGUI::CDBManager::getInstance()->getDbProp("UI:SAVE:MAP_GIVERS", false);
	const bool giversShown = _GiverToggleDB == NULL || _GiverToggleDB->getValue32() != 0;
	if (giversShown != _GiverToggleShown)
	{
		_GiverToggleShown = giversShown;
		_GiverPosDirty = true;
	}

	// ask when the map opens (the ask time is reset when it closes), then every 30 s while it stays open
	const NLMISC::TTime now = NLMISC::CTime::getLocalTime();
	if (!ClientCfg.Local && (_GiverAskTime == 0 || now - _GiverAskTime >= 30000))
	{
		CBitMemStream out;
		if (GenericMsgHeaderMngr.pushNameToStream("MISSION:GIVERS_ASK", out))
		{
			NetMngr.push(out);
			_GiverAskTime = now;
		}
	}

	// (re)create the landmarks when the server sent a new list
	if (_GiverMarksGeneration != MapGiverMarksGeneration)
	{
		_GiverMarksGeneration = MapGiverMarksGeneration;
		removeLandMarks(_GiverLM);
		_GiverNames.assign(MapGiverMarks.size(), std::string());
		_GiverNamesPending = (uint)MapGiverMarks.size();
		_GiverPosDirty = true;
		for (uint i = 0; i < MapGiverMarks.size(); ++i)
		{
			CLandMarkButton *lmb = createLandMarkButton(!MapGiverMarks[i].Rite ? _GiverLMOptions : _RiteLMOptions);
			// the icon is shown at half size, like the buildings
			lmb->setScale(true);
			lmb->setW(16);
			lmb->setH(16);
			// Classic+: the amber cube of a rite is drawn above every other icon of the map (they are on layer 0, 1 while
			// the mouse is over them; a button draws its over state one layer above its own)
			if (MapGiverMarks[i].Rite)
				lmb->setRenderLayer(2);
			lmb->setParent(this);
			addCtrl(lmb);
			_GiverLM.push_back(lmb);
		}
	}

	// the name of a bot is its static string (cached by the string manager), maybe a little after the list: the tooltip is
	// set when it is there. Nothing is done once all the names are known.
	if (_GiverNamesPending > 0)
	{
		STRING_MANAGER::CStringManagerClient *sm = STRING_MANAGER::CStringManagerClient::instance();
		for (uint i = 0; i < _GiverLM.size() && i < MapGiverMarks.size(); ++i)
		{
			if (!_GiverNames[i].empty())
				continue;
			std::string name;
			if (sm->getString(MapGiverMarks[i].NameId, name))
			{
				name = CEntityCL::removeTitleAndShardFromName(name);
				if (name.empty())
					continue;
				// a rite is named by its title (a dynamic string, maybe a little after the name of the bot)
				std::string title;
				if (MapGiverMarks[i].Rite && MapGiverMarks[i].TitleId != 0 && !sm->getDynString(MapGiverMarks[i].TitleId, title))
					continue;
				_GiverNames[i] = name;
				--_GiverNamesPending;
				_GiverPosDirty = true;
				std::string tooltip = CI18N::get(!MapGiverMarks[i].Rite ? "uiMapMissionGiver" : "uiMapRite");
				strFindReplace(tooltip, "%title", title);
				strFindReplace(tooltip, "%name", name);
				strFindReplace(tooltip, "%count", NLMISC::toString("%u", (uint)MapGiverMarks[i].Count));
				_GiverLM[i]->setDefaultContextHelp(tooltip);
			}
		}
	}

	// the position on the map only changes with the list, a name or the map shown (pan and zoom move the buttons in
	// updateCoords through updateLandMarkList)
	if (_GiverMapMin != _MapMinCorner || _GiverMapMax != _MapMaxCorner)
	{
		_GiverMapMin = _MapMinCorner;
		_GiverMapMax = _MapMaxCorner;
		_GiverPosDirty = true;
	}
	if (!_GiverPosDirty)
		return;
	_GiverPosDirty = false;

	// position them; one outside the area of this map (another continent) is hidden
	for (uint i = 0; i < _GiverLM.size() && i < MapGiverMarks.size(); ++i)
	{
		const CMapGiverMark &mark = MapGiverMarks[i];
		NLMISC::CVector2f mapPos;
		worldToMap(mapPos, NLMISC::CVector2f(mark.X * 0.001f, mark.Y * 0.001f));
		if (_GiverNames[i].empty() || (!mark.Rite && !giversShown) || mapPos.x < 0.f || mapPos.x > 1.f || mapPos.y < 0.f || mapPos.y > 1.f)
		{
			_GiverLM[i]->setActive(false);
			continue;
		}
		updateLMPosFromDBPos(_GiverLM[i], mark.X, mark.Y);
	}
}

//============================================================================================================
void CGroupMap::updateSpireMarks()
{
	if (_MapMode != MapMode_Normal)
		return;

	if (_SpireToggleDB == NULL)
		_SpireToggleDB = NLGUI::CDBManager::getInstance()->getDbProp("UI:SAVE:MAP_SPIRES", false);
	bool on = _SpireToggleDB != NULL && _SpireToggleDB->getValue32() != 0 && _CurMap != nullptr && !_IsIsland;
	if (on)
	{
		if (_SpireOverlay == NULL)
			_SpireOverlay = new CGroupSpireMap(CViewBase::TCtorParam());
		on = _SpireOverlay->setOverlay(_CurMap);
	}
	if (!on)
	{
		if (_SpiresShown)
			for (uint i = 0; i < _SpireLM.size(); ++i)
				_SpireLM[i]->setActive(false);
		_SpiresShown = false;
		return;
	}

	// the batches come from the list of the spires window: ask for it, and again every 30 s, as that window does (sooner while
	// there is none: the server does not answer while the character is still entering)
	const NLMISC::TTime now = NLMISC::CTime::getLocalTime();
	if (!ClientCfg.Local && (_SpireAskTime == 0 || now - _SpireAskTime >= (CSpires::get() != NULL ? 30000 : 3000)))
	{
		_SpireAskTime = now;
		CSpires::request();
	}

	if (_SpireLM.empty())
	{
		CLandMarkOptions options;
		_SpireWhat.assign(NbSpireDefs, (uint8)SpireWorldNothing);
		for (uint i = 0; i < NbSpireDefs; ++i)
		{
			CLandMarkButton *lmb = createLandMarkButton(options);
			lmb->setScale(true);
			lmb->setW(22);
			lmb->setH(22);
			// only the tooltip and the click: the overlay draws the spire
			lmb->setTexture("event_spire_ready.tga");
			lmb->setTextureOver("event_spire_ready.tga");
			lmb->setTexturePushed("event_spire_ready.tga");
			lmb->setColor(CRGBA(255, 255, 255, 0));
			lmb->setColorOver(CRGBA(255, 255, 255, 0));
			lmb->setColorPushed(CRGBA(255, 255, 255, 0));
			lmb->setActive(false);
			lmb->setParent(this);
			addCtrl(lmb);
			_SpireLM.push_back(lmb);
		}
	}

	// a mark only changes when the map shown or what stands there does (pan and zoom move the buttons in updateCoords through
	// updateLandMarkList)
	const bool all = !_SpiresShown || _SpireMapMin != _MapMinCorner || _SpireMapMax != _MapMaxCorner;
	_SpiresShown = true;
	_SpireMapMin = _MapMinCorner;
	_SpireMapMax = _MapMaxCorner;
	for (uint i = 0; i < _SpireLM.size(); ++i)
	{
		const uint8 what = CSpiresWorld::what(i);
		if (!all && what == _SpireWhat[i])
			continue;
		_SpireWhat[i] = what;
		NLMISC::CVector2f pos;
		bool shown = what != SpireWorldNothing && _SpireOverlay->overlaySpire(i, pos);
		if (shown)
		{
			NLMISC::CVector2f mapPos;
			worldToMap(mapPos, pos);
			shown = mapPos.x >= 0.f && mapPos.x <= 1.f && mapPos.y >= 0.f && mapPos.y <= 1.f;
		}
		if (!shown)
		{
			_SpireLM[i]->setActive(false);
			continue;
		}
		const char *state = what == SpireWorldKami ? "uiSpiresStateKami" : what == SpireWorldKaravan ? "uiSpiresStateKaravan" :
			what == SpireWorldReady ? "uiSpiresStateOpen" : "uiSpiresStateLater";
		_SpireLM[i]->setDefaultContextHelp(CSpires::title(i) + "\n" + CI18N::get(state));
		updateLMPosFromDBPos(_SpireLM[i], (sint32)(pos.x * 1000.f), (sint32)(pos.y * 1000.f));
	}
}

//============================================================================================================
void CGroupMap::updateLMPosFromDBPos(CLandMarkButton *dest ,sint32 px, sint32 py)
{
	nlassert(dest);
	if (px == 0 && py == 0)
	{
		dest->setActive(false);
	}
	else
	{
		NLMISC::CVector2f worldPos(px * 0.001f, py * 0.001f);
		NLMISC::CVector2f mapPos;
		worldToMap(mapPos, worldPos);
		if (mapPos.x != dest->Pos.x)
		{
			dest->Pos.x = mapPos.x;
			dest->invalidateCoords();
		}
		if (mapPos.y != dest->Pos.y)
		{
			dest->Pos.y = mapPos.y;
			dest->invalidateCoords();
		}
		dest->setActive(true);
	}
}
//============================================================================================================
// create mission position state object from base db path
static CSmartPtr<CNamedEntityPositionState> buildMissionPositionState(CInterfaceManager *im, const std::string &baseDBpath, uint missionIndex, uint targetIndex)
{
	nlassert(im);
	CCDBNodeLeaf *name = NLGUI::CDBManager::getInstance()->getDbProp(baseDBpath + NLMISC::toString(":%d:TARGET%d:TITLE", (int) missionIndex, (int) targetIndex));
	CCDBNodeLeaf *x = NLGUI::CDBManager::getInstance()->getDbProp(baseDBpath + NLMISC::toString(":%d:TARGET%d:X", (int) missionIndex, (int) targetIndex));
	CCDBNodeLeaf *y = NLGUI::CDBManager::getInstance()->getDbProp(baseDBpath +NLMISC::toString(":%d:TARGET%d:Y", (int) missionIndex, (int) targetIndex));
	CSmartPtr<CNamedEntityPositionState> ps = new CNamedEntityPositionState;
	ps->build(name, x, y);
	return ps;
}

//============================================================================================================
// name of the target beside the landmark of a mission; an empty text removes it. Called when the text changes only.
void CGroupMap::setMissionLMText(uint k, const std::string &text)
{
	if (k >= _MissionLMText.size()) return;
	CLandMarkText *t = _MissionLMText[k];
	if (text.empty() || _MissionLM[k] == nullptr)
	{
		if (t != nullptr)
		{
			delView(t);
			_MissionLMText[k] = nullptr;
		}
		return;
	}
	if (t == nullptr)
	{
		t = new CLandMarkText(CViewBase::TCtorParam());
		t->setParent(this);
		t->setParentPosRef(Hotspot_BL);
		t->setPosRef(Hotspot_ML);
		t->setFontSize(10);
		t->setColor(CRGBA(255, 255, 255, 255));
		t->setShadow(true);
		t->setShadowOutline(false);
		t->setShadowColor(CRGBA(0, 0, 0, 255));
		t->setModulateGlobalColor(false);
		_MissionLMText[k] = t;
		addView(t);
	}
	t->setText(text);
	invalidateCoords();
}

//============================================================================================================
void CGroupMap::checkCoords()
{
	if (!_Active) return;
	if (m_SearchTargetMap != nullptr)
	{
		// the new map opens zoomed out to show all of it, the result with it: no centering
		SMap *map = m_SearchTargetMap;
		m_SearchTargetMap = nullptr;
		setMap(map);
		// an empty name only switches the map (the mission AREAS button: the zones are drawn already)
		if (!m_SearchTargetName.empty())
			showSearchTarget(m_SearchTargetName, m_SearchTargetPos);
	}
	updatePlayerPos();
	if (!_MapTF && !_MapLoadFailure)
	{
		loadMap();
		invalidateCoords();
	}
	if (m_CenterPending && _MapTexW != 0 && _MapTexH != 0)
	{
		// as centerOnPlayer(), at another place
		m_CenterPending = false;
		updateScale();
		NLMISC::CVector2f mapPos;
		worldToMap(mapPos, m_CenterPos);
		const float lx = std::max(_MapTexW * _Scale, 0.01f), ly = std::max(_MapTexH * _Scale, 0.01f);
		_WorldOffset.x = (_MapMaxCorner.x - _MapMinCorner.x) * (mapPos.x - _PlayerPos.x + (_MapX - _WReal * 0.5f) / lx);
		_WorldOffset.y = (_MapMaxCorner.y - _MapMinCorner.y) * (mapPos.y - _PlayerPos.y + (- _MapY - _HReal * 0.5f) / ly);
		computeOffsets();
		_WorldOffset.x = _Offset.x * (_MapMaxCorner.x - _MapMinCorner.x);
		_WorldOffset.y = _Offset.y * (_MapMaxCorner.y - _MapMinCorner.y);
		invalidateCoords();
	}
	updateContinentInfo();

	CInterfaceManager *pIM = CInterfaceManager::getInstance();

	// **** update landmark for missions from the database
	if (_MissionPosStates.empty()) // pointers on db node initialised ?
	{
		_MissionPosStates.resize(2 * MAX_NUM_MISSIONS * (MAX_NUM_MISSION_TARGETS + 1)); // 2 is because of group missions
		_MissionNextTargetY.resize(2 * MAX_NUM_MISSIONS, nullptr);
		uint targetIndex = 0;
		for(uint k = 0; k < MAX_NUM_MISSIONS; ++k)
		{
			for(uint l = 0; l <MAX_NUM_MISSION_TARGETS; ++l)
			{
				_MissionPosStates[targetIndex++] = buildMissionPositionState(pIM, MISSIONS_DB_PATH, k, l);
				_MissionPosStates[targetIndex++] = buildMissionPositionState(pIM, GROUP_MISSIONS_DB_PATH, k, l);
			}
		}
		// one more pin per mission: its NEXT_TARGET, for the missions without any target
		for(uint k = 0; k < MAX_NUM_MISSIONS; ++k)
		{
			for(uint g = 0; g < 2; ++g)
			{
				const std::string base = std::string(g ? GROUP_MISSIONS_DB_PATH : MISSIONS_DB_PATH) + NLMISC::toString(":%d:NEXT_TARGET:", (int) k);
				CSmartPtr<CNamedEntityPositionState> ps = new CNamedEntityPositionState;
				ps->build(NLGUI::CDBManager::getInstance()->getDbProp(base + "TITLE"),
					NLGUI::CDBManager::getInstance()->getDbProp(base + "X"),
					NLGUI::CDBManager::getInstance()->getDbProp(base + "Y"));
				_MissionPosStates[2 * MAX_NUM_MISSIONS * MAX_NUM_MISSION_TARGETS + 2 * k + g] = ps;
				_MissionNextTargetY[2 * k + g] = NLGUI::CDBManager::getInstance()->getDbProp(base + "Y");
			}
		}
		// also fill ptr for special landmarks (target, home & respawn)
		_TargetPos = NLGUI::CDBManager::getInstance()->getDbProp(COMPASS_DB_PATH ":TARGET");
		_HomePos = NLGUI::CDBManager::getInstance()->getDbProp(COMPASS_DB_PATH ":HOME_POINT");
	}
	//
//	bool mustInvalidateCoords = false;
	const uint nextTargetBase = 2 * MAX_NUM_MISSIONS * MAX_NUM_MISSION_TARGETS;
	for(uint k = 0; k < _MissionPosStates.size(); ++k)
	{
		sint32 nameID = _MissionPosStates[k]->getNameNode()->getValue32();
		if (k >= nextTargetBase)
		{
			// pin of NEXT_TARGET, only for a mission without any target of its own; no title: -1, a pin without a tooltip
			const uint m = (k - nextTargetBase) / 2, g = (k - nextTargetBase) % 2;
			bool hasTarget = false;
			for(uint l = 0; l < MAX_NUM_MISSION_TARGETS && !hasTarget; ++l)
				hasTarget = _MissionPosStates[(m * MAX_NUM_MISSION_TARGETS + l) * 2 + g]->getNameNode()->getValue32() != 0;
			const bool hasPos = _MissionPosStates[k]->getXNode()->getValue32() != 0 || _MissionNextTargetY[k - nextTargetBase]->getValue32() != 0;
			if (hasTarget || !hasPos)
				nameID = 0;
			else if (nameID == 0)
				nameID = -1;
		}
		if (nameID != _MissionTargetTextIDs[k])
		{
			_MissionTargetTextIDs[k] = nameID;
			if (_MissionTargetTextIDs[k] == 0)
			{
				if (_MissionLM[k] != nullptr)
				{
					delCtrl(_MissionLM[k]);
					_MissionLM[k] = nullptr;
				}
				setMissionLMText(k, std::string());
			}
			else
			{
				// create a new button if necessary
				if (_MissionLM[k] == nullptr)
				{
					_MissionLM[k] = createLandMarkButton(_MissionLMOptions);
					_MissionLM[k]->setParent(this);
					addCtrl(_MissionLM[k]);
				}
			}
			// text must be received
			_MissionTargetTextReceived[k] = false;
			setMissionLMText(k, std::string());
		}
		if (_MissionLM[k])
		{
			// update text if needed
			if (!_MissionTargetTextReceived[k])
			{
				string result;
				// (-1 is EmptyDynStringId: found at once, empty; real ids use the whole 32 bits, so they read negative)
				if (STRING_MANAGER::CStringManagerClient::instance()->getDynString(_MissionTargetTextIDs[k], result))
				{
					_MissionLM[k]->setDefaultContextHelp(result);
					_MissionTargetTextReceived[k] = true;
					setMissionLMText(k, result);
				}
			}
		}
	}

	// **** retrieve pos of target and update it, or hide it if there's no target
	if (_TargetLM)
	{
		sint32 px = (sint32) (_TargetPos->getValue64() >> 32);
		sint32 py = _TargetPos->getValue32();
		updateLMPosFromDBPos(_TargetLM, px, py);
		if (_TargetLM->getActive())
		{
			if (UserEntity)
			{
				if (UserEntity->selection() != CLFECOMMON::INVALID_SLOT && UserEntity->selection() != 0)
				{
					CEntityCL *sel = EntitiesMngr.entity(UserEntity->selection());
					if (sel)
					{
						_TargetLM->setDefaultContextHelp(NLMISC::CI18N::get("uiTargetTwoPoint") + sel->removeTitleAndShardFromName(sel->getEntityName()));
					}
				}
			}
		}
	}

	// **** retrieve pos of home and update it, or hide it if there's no target
	if (_HomeLM)
	{
		sint32 px = (sint32) (_HomePos->getValue64() >> 32);
		sint32 py = _HomePos->getValue32();
		updateLMPosFromDBPos(_HomeLM, px, py);
	}

	// **** retrieve pos of respawn and update it, or hide it if there's no target
	uint i;
	if (_RespawnPos.size() < _RespawnLM.size())
	{
		for (i = (uint)_RespawnPos.size(); i < _RespawnLM.size(); i++)
		{
			delCtrl(_RespawnLM[i]);
			_RespawnLM[i] = nullptr;
		}
	}
	_RespawnLM.resize(_RespawnPos.size(), nullptr);
	for(i = 0; i < _RespawnPos.size(); ++i)
	{
		if (_RespawnLM[i] == nullptr)
		{
			_RespawnLM[i] = createLandMarkButton(_RespawnLMOptions);
			_RespawnLM[i]->setId(this->getId() + ":rplm_" + NLMISC::toString(i));
			_RespawnLM[i]->setParent(this);
			if (_MapMode == MapMode_SpawnSquad)
				_RespawnLM[i]->setDefaultContextHelp(NLMISC::CI18N::get("uiSquadSpawnPoint") + NLMISC::toString(" %u", i+1));
			else
			{
				if (isIsland())
				{
					_RespawnLM[i]->setDefaultContextHelp(NLMISC::CI18N::get("uiR2EntryPoint"));
				}
				else
				{
					_RespawnLM[i]->setDefaultContextHelp(NLMISC::CI18N::get("uiRespawnPoint"));
				}
				_RespawnLM[i]->HandleEvents = R2::getEditor().getMode() != R2::CEditor::EditionMode;
			}
			addCtrl(_RespawnLM[i]);
		}
		if (_RespawnLM[i])
			updateLMPosFromDBPos(_RespawnLM[i], _RespawnPos[i].x, _RespawnPos[i].y);
	}
	if ((_MapMode == MapMode_Death) || (_MapMode == MapMode_SpawnSquad))
	{
		bool resetSelection = _RespawnPosReseted;
		_RespawnPosReseted = false;
		if (!resetSelection)
		{
			_RespawnSelected = getRespawnSelected();
			// the saved value may not match the current list, a point must always be selected to be able to respawn
			if (!_RespawnLM.empty() && (_RespawnSelected < 0 || _RespawnSelected >= (sint32)_RespawnLM.size()))
				resetSelection = true;
		}
		if (resetSelection)
		{
			// Reset selection
			_RespawnSelected = 0;
			// Classic+: on death every point can be chosen, the one closest to where the player died is selected first
			if (_MapMode == MapMode_Death && UserEntity)
			{
				const CVectorD &upos = UserEntity->pos();
				double bestDist = 0.0;
				for (i = 0; i < _RespawnPos.size(); ++i)
				{
					const double dx = _RespawnPos[i].x * 0.001 - upos.x;
					const double dy = _RespawnPos[i].y * 0.001 - upos.y;
					const double dist = dx * dx + dy * dy;
					if (i == 0 || dist < bestDist)
					{
						bestDist = dist;
						_RespawnSelected = (sint32)i;
					}
				}
			}
			if (_MapMode == MapMode_Death)
				NLGUI::CDBManager::getInstance()->getDbProp("UI:SAVE:RESPAWN_PT")->setValue32(_RespawnSelected);
			else if (_MapMode == MapMode_SpawnSquad)
				NLGUI::CDBManager::getInstance()->getDbProp("UI:TEMP:OUTPOST:SQUAD_RESPAWN_PT")->setValue32(_RespawnSelected);
		}
		if (!_RespawnLM.empty())
			_RespawnSelectedBitmap->setParentPos(_RespawnLM[_RespawnSelected]);
	}

	// **** Animal Landmarks
	// initialize DB if not done
	if(_AnimalPosStates.empty() && !_AnimalLM.empty())
	{
		_AnimalPosStates.resize(_AnimalLM.size());
		// pack animals
		nlassert(_AnimalPosStates.size()<=MAX_INVENTORY_ANIMAL);
		for(uint i=0;i<MAX_INVENTORY_ANIMAL;i++)
		{
			_AnimalPosStates[i] = new CAnimalPositionState;
			_AnimalPosStates[i]->build(NLMISC::toString("SERVER:PACK_ANIMAL:BEAST%d",i));
		}
	}
	// update DB pos & tooltip text
	for(i=0;i<_AnimalLM.size();i++)
	{
		if( _AnimalLM[i] )
		{
			// update pos
			sint32	px, py;
			_AnimalPosStates[i]->getPos(px, py);
			updateLMPosFromDBPos(_AnimalLM[i], px, py);

			if (_IsIsland)
			{
				_AnimalLM[i]->setActive(false);
			}
			else if (_AnimalLM[i]->getActive())
			{
				// update texture from animal status
				CCDBNodeLeaf	*statusNode = NLGUI::CDBManager::getInstance()->getDbProp(toString("SERVER:PACK_ANIMAL:BEAST%d", i) + ":STATUS", false);
				if (statusNode && ANIMAL_STATUS::isInStable((ANIMAL_STATUS::EAnimalStatus)statusNode->getValue32()) )
				{
					_AnimalLM[i]->setTexture(_AnimalStableLMOptions.LandMarkTexNormal);
					_AnimalLM[i]->setScale(true); // hardcoded because chosen icon is too big (bad...)
				}
				else
				if (statusNode && ANIMAL_STATUS::isDead((ANIMAL_STATUS::EAnimalStatus)statusNode->getValue32()) )
				{
					_AnimalLM[i]->setTexture(_AnimalDeadLMOptions.LandMarkTexNormal);
					_AnimalLM[i]->setScale(true); // hardcoded because chosen icon is too big (bad...)
				}
				else
				{
					_AnimalLM[i]->setTexture(_AnimalLMOptions.LandMarkTexNormal);
				}

				// update tooltip text
				ANIMAL_TYPE::EAnimalType at;
				at = (ANIMAL_TYPE::EAnimalType)NLGUI::CDBManager::getInstance()->getDbProp("SERVER:PACK_ANIMAL:BEAST"+toString(i)+":TYPE")->getValue32();
				string sPrefix;
				switch(at)
				{
					default:
					case ANIMAL_TYPE::All:	  sPrefix = "uiPATitleMount";  break;
					case ANIMAL_TYPE::Mount:  sPrefix = "uiPATitleMount";  break;
					case ANIMAL_TYPE::Packer: sPrefix = "uiPATitlePacker"; break;
					case ANIMAL_TYPE::Demon:  sPrefix = "uiPATitleDemon";  break;
				}
				_AnimalLM[i]->setDefaultContextHelp(NLMISC::CI18N::get(sPrefix+toString(i+1)));
			}
		}
	}

	// **** Classic+: Caravan Landmark
	updateCaravanMark();
	updateNoticeMarks();

	// **** Teammate Landmarks
	// initialize DB if not done
	if(_TeammatePosStates.empty() && !_TeammateLM.empty())
	{
		_TeammatePosStates.resize(MaxNumPeopleInTeam);
		for(uint i=0; i < MaxNumPeopleInTeam; i++)
		{
			_TeammatePosStates[i] = new CTeammatePositionState;
			_TeammatePosStates[i]->build(NLMISC::toString("SERVER:GROUP:%d",i));
		}
	}
	// update DB pos.
	for(i=0; i < _TeammateLM.size(); i++)
	{

		if (_TeammateLM[i])
		{
			sint32	px, py;

			if (_TeammatePosStates[i]->getPos(px, py))
			{
				CInterfaceManager *im = CInterfaceManager::getInstance();
				uint32 val = NLGUI::CDBManager::getInstance()->getDbProp(NLMISC::toString("SERVER:GROUP:%d:NAME",i))->getValue32();
				STRING_MANAGER::CStringManagerClient *pSMC = STRING_MANAGER::CStringManagerClient::instance();
				string res;

				if (pSMC->getString(val, res))
				{
						std::string res2 = CEntityCL::removeTitleAndShardFromName(res);
						_TeammateLM[i]->setDefaultContextHelp(res2);
				}
			}
			updateLMPosFromDBPos(_TeammateLM[i], px, py);
		}
	}

	// Classic+: apartments and guild hall
	updateBuildingMarks();
	updateGiverMarks();
	updateSpireMarks();

	// update position for mission landmarks
	// TODO : try to factor behaviour between anim / treamate / missions (they are all dynamic)
	// TODO : make just one list of landmark with a CCompassTarget would be better ?
	std::vector<NLMISC::CVector2f> missionWorldPos(_MissionPosStates.size(), NLMISC::CVector2f(0.f, 0.f));
	for(i=0; i < _MissionPosStates.size(); i++)
	{
		if (_MissionLM[i])
		{
			sint32	px, py;
			if (_MissionPosStates[i]->getPos(px, py))
			{
				updateLMPosFromDBPos(_MissionLM[i], px, py);
				missionWorldPos[i].set(px * 0.001f, py * 0.001f);
			}
		}
	}
	// Classic+: one pin per place: several missions (or a target and a NEXT_TARGET) on the same NPC show it once
	for(i=0; i < _MissionPosStates.size(); i++)
	{
		CLandMarkButton *lm = _MissionLM[i];
		if (lm == nullptr || !lm->getActive()) continue;
		for(uint j = 0; j < i; j++)
		{
			const CLandMarkButton *other = _MissionLM[j];
			if (other == nullptr || !other->getActive()) continue;
			// the positions of one NPC sent for several missions may differ by a few meters (taken at other times)
			if ((missionWorldPos[j] - missionWorldPos[i]).sqrnorm() < 100.f && (_MissionTargetTextIDs[j] == _MissionTargetTextIDs[i] || _MissionTargetTextIDs[i] == -1 || _MissionTargetTextIDs[j] == -1 || other->getDefaultContextHelp() == lm->getDefaultContextHelp()))
			{
				// keep the one with a name: a NEXT_TARGET pin has none (-1)
				const uint hide = (_MissionTargetTextIDs[j] == -1 && _MissionTargetTextIDs[i] != -1) ? j : i;
				_MissionLM[hide]->setActive(false);
				if (_MissionLMText[hide]) _MissionLMText[hide]->setActive(false);
				if (hide == i) break;
			}
		}
	}


	// Classic+: zones of the creatures that drop the items of the selected mission
	{
		CMissionLootZones &lz = CMissionLootZones::getInstance();
		lz.update();
		if (lz.version() != _LootZonesVersion)
		{
			_LootZonesVersion = lz.version();
			invalidateCoords();
		}
	}

	// **** check if player has moved
	if (!EntitiesMngr.entities().empty())
	{
		if (EntitiesMngr.entity(0))
		{
			const NLMISC::CVectorD &playerPos = EntitiesMngr.entity(0)->pos();
			CVector2f newPlayerPos((float) playerPos.x, (float) playerPos.y);
			if (newPlayerPos != _OldPlayerPos)
			{
				_OldPlayerPos = newPlayerPos;
				invalidateCoords();
			}
		}
	}
	CInterfaceGroup::checkCoords();
}

//============================================================================================================
static void setupFromZoom(CViewBase *pVB, CContLandMark::TContLMType t, float fMeterPerPixel)
{
	bool active = false;
	// Icon
	if ((t == CContLandMark::Capital) && (fMeterPerPixel <= 5.0f))	active = true;
	if ((t == CContLandMark::Village) && (fMeterPerPixel <= 4.0f))	active = true;
	if ((t == CContLandMark::Outpost) && (fMeterPerPixel <= 4.0f))	active = true;
	if ((t == CContLandMark::Stable)  && (fMeterPerPixel <= 3.5f))	active = true;
	// Just a text
	if ((t == CContLandMark::Region)  && (fMeterPerPixel <= 50.0f))	active = true;
	if ((t == CContLandMark::Place)   && (fMeterPerPixel <= 6.0f))	active = true;
	if ((t == CContLandMark::Street)  && (fMeterPerPixel <= 2.0f))	active = true;
	if (t == CContLandMark::Unknown)								active = true;
	pVB->setActive(active);
}


//============================================================================================================
void CGroupMap::computeUVRect(float &minU, float &minV, float &maxU, float &maxV) const
{
	minU = _Offset.x + _PlayerPos.x;
	minV = _Offset.y + _PlayerPos.y;
	// delta U & V for a pixel on screen
	float deltaU = 1.f / favoid0(_MapTexW * _Scale);
	float deltaV = 1.f / favoid0(_MapTexH * _Scale);
	//
	if (_MapX < 0)
	{
		minU -= deltaU * _MapX;
	}
	//
	if (_MapY > 0)
	{
		minV += deltaV * _MapY;
	}
	// ensure that UV displacement results in moves pixel by pixel on screen (landmarks move pixel by pixel, so the map may appear not to follow them because it moves smoothly)
	minU -= fmodf(minU, deltaU);
	minV -= fmodf(minV, deltaV);
	//
	sint32 mapW = std::min(_MapW, _WReal);
	sint32 mapH = std::min(_MapH, _HReal);
	//
	maxU = minU + ((float) mapW / favoid0(_Scale * (float) _MapTexW));
	maxV = minV + ((float) mapH / favoid0(_Scale * (float) _MapTexH));
}


//============================================================================================================
// Classic+: the bounding box (world map coordinates) of the click zone of a continent on the world map
bool CGroupMap::worldMapZoneBox(const std::string &zoneName, NLMISC::CVector2f &zmin, NLMISC::CVector2f &zmax) const
{
	for (uint k = 0; k < ContinentMngr.WorldMap.size(); ++k)
	{
		const CContLandMark &lm = ContinentMngr.WorldMap[k];
		if (lm.TitleTextID != zoneName || lm.Zone.VPoints.empty())
			continue;
		zmin.set(lm.Zone.VPoints[0].x, lm.Zone.VPoints[0].y);
		zmax = zmin;
		for (uint p = 1; p < lm.Zone.VPoints.size(); ++p)
		{
			zmin.x = std::min(zmin.x, lm.Zone.VPoints[p].x);
			zmin.y = std::min(zmin.y, lm.Zone.VPoints[p].y);
			zmax.x = std::max(zmax.x, lm.Zone.VPoints[p].x);
			zmax.y = std::max(zmax.y, lm.Zone.VPoints[p].y);
		}
		return true;
	}
	return false;
}

//============================================================================================================
// Classic+: the fog of war on the world map: ONE texture for the whole map, composited on the CPU from the fog of the continents
// (each continent's fog is laid over its click zone: the continent map's box scaled to the zone's box). Where zones meet or
// overlap the fogs are blended with smooth weights, so there are no rectangles; the fog fades out a little beyond the outer
// zones. Drawn right after the map, so the landmarks and the player arrow (the child views, drawn after) stay above it.
// The composite is rebuilt only when a continent's fog texture was recomposed (the clouds drift about 13 times a second).
// The map of the Spires window (CGroupSpireMap) draws the same texture. NULL: no fog.
NL3D::UTextureMem *CGroupMap::updateWorldFog(const CWorldSheet *worldSheet, const SMap *world)
{
	if (worldSheet == nullptr || world == nullptr || Driver == nullptr)
		return nullptr;
	const NLMISC::CVector2f mapMin(std::min(world->MinX, world->MaxX), std::min(world->MinY, world->MaxY));
	const NLMISC::CVector2f mapMax(std::max(world->MinX, world->MaxX), std::max(world->MinY, world->MaxY));
	if (mapMax.x <= mapMin.x || mapMax.y <= mapMin.y)
		return nullptr;
	const uint cw = 512, ch = 512;	// the composite covers the whole world map

	struct SFogZone
	{
		CFogOfWar *Fow;
		const uint8 *Data;
		NLMISC::CVector2f ZMin, ZMax;	// zone box on the world map
		NLMISC::CVector2f CMin, CMax;	// the continent map's box, mapped on the zone box
		float Grow;						// half width of the blending band around the zone box
	};
	std::vector<SFogZone> zones;
	std::vector<uint32> sig;
	for (uint i = 0; i < world->Children.size(); ++i)
	{
		const SMap::SChild &child = world->Children[i];
		const SMap *cont = nullptr;
		for (uint j = 0; j < worldSheet->Maps.size() && cont == nullptr; ++j)
			if (worldSheet->Maps[j].Name == child.Name)
				cont = &worldSheet->Maps[j];
		if (cont == nullptr || cont->MaxX <= cont->MinX || cont->MaxY <= cont->MinY)
			continue;
		CContinent *continent = ContinentMngr.get(cont->ContinentName);
		if (continent == nullptr)
			continue;
		CFogOfWar &fow = continent->FoW;
		// set up like the continent map does (once)
		if (!fow.Loaded)
			fow.load(continent->SelectionName.empty() ? continent->Name : continent->SelectionName);
		if (!fow.fogActive() || fow.getMaxX() == fow.getMinX() || fow.getMaxY() == fow.getMinY()
			|| fow.getRealWidth() <= 0 || fow.getRealHeight() <= 0)
			continue;
		SFogZone z;
		if (!worldMapZoneBox(child.ZoneName, z.ZMin, z.ZMax) || z.ZMax.x <= z.ZMin.x || z.ZMax.y <= z.ZMin.y)
			continue;
		fow.animate();
		if (fow.Tx == nullptr)
			continue;
		z.Fow = &fow;
		z.Data = fow.Tx->getPointer();
		z.CMin.set(cont->MinX, cont->MinY);
		z.CMax.set(cont->MaxX, cont->MaxY);
		z.Grow = 0.10f * std::min(z.ZMax.x - z.ZMin.x, z.ZMax.y - z.ZMin.y);
		zones.push_back(z);
		sig.push_back((uint32)(size_t)fow.Tx);
		sig.push_back(fow.ComposeCount);
	}
	if (zones.empty())
		return nullptr;

	// (re)build the composite if a continent's fog changed
	if (_WorldFogTx == nullptr)
	{
		_WorldFogTx = Driver->createTextureMem(cw, ch, NLMISC::CBitmap::RGBA);
		if (_WorldFogTx == nullptr)
			return nullptr;
		_WorldFogTx->setWrapS(NL3D::UTexture::Clamp);
		_WorldFogTx->setWrapT(NL3D::UTexture::Clamp);
		_WorldFogSig.clear();
	}
	// at most about 10 times a second (the clouds drift slowly)
	const NLMISC::TTime now = NLMISC::CTime::getLocalTime();
	if (sig != _WorldFogSig && (_WorldFogSig.empty() || now - _WorldFogLastBuild >= 100))
	{
		_WorldFogLastBuild = now;
		uint8 *data = _WorldFogTx->getPointer();
		memset(data, 255, (size_t)cw * ch * 4);	// alpha 255 = explored = no fog, where no zone has fog
		const float wx0 = mapMin.x, wy1 = mapMax.y;
		const float sx = (mapMax.x - mapMin.x) / (float)cw, sy = (mapMax.y - mapMin.y) / (float)ch;
		// per zone and column: the distance to the zone box sides and the fog texel column (clamped, as a float)
		std::vector<float> colDist(zones.size() * cw), colFu(zones.size() * cw);
		for (uint k = 0; k < zones.size(); ++k)
		{
			const SFogZone &z = zones[k];
			const CFogOfWar &fow = *z.Fow;
			for (uint x = 0; x < cw; ++x)
			{
				const float px = wx0 + ((float)x + 0.5f) * sx;
				colDist[k * cw + x] = std::min(px - z.ZMin.x, z.ZMax.x - px);
				const float fu = (z.CMin.x + (px - z.ZMin.x) / (z.ZMax.x - z.ZMin.x) * (z.CMax.x - z.CMin.x) - fow.getMinX())
					/ (fow.getMaxX() - fow.getMinX()) * (float)fow.getMapWidth() - 0.5f;
				colFu[k * cw + x] = std::min(std::max(fu, 0.f), (float)(fow.getMapWidth() - 1));
			}
		}
		for (uint y = 0; y < ch; ++y)
		{
			const float py = wy1 - ((float)y + 0.5f) * sy;
			uint8 *row = data + (size_t)y * cw * 4;
			// the zones covering this row, with their distance to the top/bottom sides and their fog texel row
			const SFogZone *rowZones[32];
			uint rowIndex[32];
			float rowDist[32], rowFv[32];
			uint nbRowZones = 0;
			for (uint k = 0; k < zones.size() && nbRowZones < 32; ++k)
			{
				const SFogZone &z = zones[k];
				if (py <= z.ZMin.y - z.Grow || py >= z.ZMax.y + z.Grow)
					continue;
				const CFogOfWar &fow = *z.Fow;
				const float fv = (z.CMin.y + (py - z.ZMin.y) / (z.ZMax.y - z.ZMin.y) * (z.CMax.y - z.CMin.y) - fow.getMinY())
					/ (fow.getMaxY() - fow.getMinY()) * (float)fow.getMapHeight() - 0.5f;
				rowZones[nbRowZones] = &z;
				rowIndex[nbRowZones] = k;
				rowDist[nbRowZones] = std::min(py - z.ZMin.y, z.ZMax.y - py);
				rowFv[nbRowZones] = std::min(std::max(fv, 0.f), (float)(fow.getMapHeight() - 1));
				++nbRowZones;
			}
			if (nbRowZones == 0)
				continue;
			for (uint x = 0; x < cw; ++x)
			{
				float sumW = 0.f, sumF = 0.f, sumC[3] = { 0.f, 0.f, 0.f };
				for (uint n = 0; n < nbRowZones; ++n)
				{
					const SFogZone &z = *rowZones[n];
					// signed distance to the zone box (positive inside), smoothstep over the band
					const float d = std::min(colDist[rowIndex[n] * cw + x], rowDist[n]);
					if (d <= -z.Grow)
						continue;
					float wt = std::min(1.f, (d + z.Grow) / (2.f * z.Grow));
					wt = wt * wt * (3.f - 2.f * wt);
					// the continent's fog texel (bilinear; clamped: its rim is unexplored)
					const float cu = colFu[rowIndex[n] * cw + x], cv = rowFv[n];
					const sint32 mw = z.Fow->getMapWidth(), mh = z.Fow->getMapHeight(), stride = z.Fow->getRealWidth();
					const sint32 u0 = (sint32)cu, v0 = (sint32)cv, u1 = std::min(u0 + 1, mw - 1), v1 = std::min(v0 + 1, mh - 1);
					const float fx = cu - (float)u0, fy = cv - (float)v0;
					const uint8 *p00 = z.Data + ((size_t)v0 * stride + u0) * 4, *p10 = z.Data + ((size_t)v0 * stride + u1) * 4;
					const uint8 *p01 = z.Data + ((size_t)v1 * stride + u0) * 4, *p11 = z.Data + ((size_t)v1 * stride + u1) * 4;
					// the texel's alpha is the explored amount: the colours are weighted by the fog amount (1 - alpha)
					const float f00 = (255 - p00[3]) * (1.f - fx) * (1.f - fy), f10 = (255 - p10[3]) * fx * (1.f - fy);
					const float f01 = (255 - p01[3]) * (1.f - fx) * fy, f11 = (255 - p11[3]) * fx * fy;
					const float fogSum = f00 + f10 + f01 + f11;
					if (fogSum <= 0.f)
					{
						sumW += wt;
						continue;
					}
					sumW += wt;
					sumF += wt * fogSum * (1.f / 255.f);	// 0..1 fog amount
					for (uint c = 0; c < 3; ++c)
						sumC[c] += wt * (f00 * p00[c] + f10 * p10[c] + f01 * p01[c] + f11 * p11[c]) * (1.f / 255.f);
				}
				if (sumW <= 0.f || sumF <= 0.f)
					continue;
				// coverage: 1 where the zones' weights add up to 1 (inside, or two zones meeting), less in the outer band
				const float coverage = std::min(1.f, sumW);
				const float fogA = sumF / sumW * coverage;		// the fog amount of the texel
				uint8 *px4 = row + x * 4;
				for (uint c = 0; c < 3; ++c)
					px4[c] = (uint8)std::min(255.f, sumC[c] / sumF + 0.5f);
				px4[3] = (uint8)(255.f - fogA * 255.f + 0.5f);	// alpha = explored amount (the material draws 1 - alpha)
			}
		}
		_WorldFogTx->touch();
		_WorldFogSig = sig;
	}
	return _WorldFogTx;
}

//============================================================================================================
// Classic+: draws the fog of the world map over it
void CGroupMap::drawWorldMapFog(uint8 alpha)
{
	if (_CurMap == nullptr || _CurMap->Name != "world" || _FogMaterial.empty())
		return;
	NL3D::UTextureMem *fogTx = updateWorldFog(_WorldSheet, _CurMap);
	if (fogTx == nullptr)
		return;
	CViewRenderer &vr = *CViewRenderer::getInstance();

	// one quad over the visible part of the map, like the map itself
	float minU, minV, maxU, maxV;
	computeUVRect(minU, minV, maxU, maxV);
	const sint32 mapW = std::min(_MapW, _WReal);
	const sint32 mapH = std::min(_MapH, _HReal);
	_FogMaterial.setTexture(0, fogTx);
	vr.drawCustom(_XReal + std::max(_MapX, (sint32) 0), _YReal - std::min(_MapY, (sint32) 0), mapW, mapH,
		CUV(minU, minV), CUV(maxU, maxV), CUV(0.f, 0.f), CUV(1.f, 1.f),
		CRGBA(255, 255, 255, alpha), _FogMaterial);
	_FogMaterial.setTexture(0, nullptr);
}

//============================================================================================================
void CGroupMap::computeFrustumQuad(CQuad &fruQuad) const
{

	CVector2f winPos;
	const NLMISC::CVector &camPos = MainCam.getMatrix().getPos();
	worldToWindow(winPos, camPos);
	fruQuad.V0.set(winPos.x, winPos.y, 0.f);
	CVector projectedFront = MainCam.getMatrix().getJ();
	projectedFront.z = 0.f;
	if (projectedFront.norm() <= 0.01f)
	{
		projectedFront = MainCam.getMatrix().getK();
		projectedFront.z = 0.f;
	}
	CVector front = projectedFront.normed();
	CVector right(- front.y, front.x, 0.f);
	const NL3D::CFrustum &fru = MainCam.getFrustum();
	float farRight = fru.Right * (fru.Far / fru.Near);
	float farLeft  = fru.Left * (fru.Far / fru.Near);
	worldToWindow(winPos, camPos  + farRight * right + fru.Far * front);;
	fruQuad.V1.set(winPos.x, winPos.y, 0.f);
	worldToWindow(winPos, camPos + farLeft * right + fru.Far * front);;
	fruQuad.V3.set(winPos.x, winPos.y, 0.f);
	CVector middle = 0.5f * (fruQuad.V1 + fruQuad.V3);
	fruQuad.V2 = fruQuad.V0 + 2.f * (middle - fruQuad.V0);
}

//============================================================================================================
void CGroupMap::drawSpireOverlay(sint32 clipX, sint32 clipY, sint32 clipW, sint32 clipH)
{
	if (!_SpiresShown || _SpireOverlay == NULL)
		return;
	NLMISC::CVector2f nw(0.f, 0.f), se(0.f, 0.f);
	_SpireOverlay->overlayBounds(nw, se);
	worldToWindow(nw, nw);
	worldToWindow(se, se);
	// the names of the spires keep clear of the names on the map
	std::vector<CGroupSpireMap::SRect> labels;
	for (uint i = 0; i < _ContinentText.size(); ++i)
		if (_ContinentText[i] != nullptr && _ContinentText[i]->getActive())
		{
			const CViewText &v = *_ContinentText[i];
			const CGroupSpireMap::SRect r = { (float)v.getXReal(), (float)v.getYReal(), (float)v.getWReal(), (float)v.getHReal() };
			labels.push_back(r);
		}
	const CGroupSpireMap::SRect element = { (float)_XReal, (float)_YReal, (float)_WReal, (float)_HReal };
	const CGroupSpireMap::SRect clip = { (float)clipX, (float)clipY, (float)clipW, (float)clipH };
	CWidgetManager *wm = CWidgetManager::getInstance();
	bool over = false;
	if (wm->getPointer() != NULL && !_Panning)
	{
		sint32 x = 0, y = 0;
		wm->getPointer()->getPointerPos(x, y);
		over = isIn(x, y) && wm->getCurrentWindowUnder() == wm->getWindow(this);
	}
	_SpireOverlay->drawOverlay(element, clip, (float)_XReal + nw.x, (float)_YReal + nw.y, (float)_XReal + se.x, over, labels);
}

//============================================================================================================
void CGroupMap::draw()
{
	// user decorations
	for(TDecos::iterator it = _Decos.begin(); it != _Decos.end(); ++it)
	{
		(*it)->onPreRender(*this);
	}
	// TMP TMP for debug
	static volatile bool clearAll = false;
	if (clearAll)
	{
		removeLandMarks(_ContinentLM);
		removeLandMarks(_MissionLM);
		removeLandMarks(_AnimalLM);
		removeLandMarks(_TeammateLM);
		for (uint k = 0; k < _ContinentText.size(); ++k)
		delView(_ContinentText[k]);
		_ContinentText.clear();
		for (uint k = 0; k < _PolyButtons.size(); ++k)
		delCtrl(_PolyButtons[k]);
		_PolyButtons.clear();
	}

	sint32 oldSciX, oldSciY, oldSciW, oldSciH;
	makeNewClip (oldSciX, oldSciY, oldSciW, oldSciH);
	CInterfaceManager *im = CInterfaceManager::getInstance();
	CViewRenderer &vr = *CViewRenderer::getInstance();
	uint8 alpha = CWidgetManager::getInstance()->getGlobalColorForContent().A;
	updateScale();

	// No Op if screen minimized
	if(vr.isMinimized())
		return;

	// compute scissors
	uint32 sw, sh;
	vr.getScreenSize(sw, sh);

	NL3D::CScissor oldScissor;
	oldScissor = Driver->getScissor();
	sint32 sciX, sciY, sciW, sciH;
	vr.getClipWindow(sciX, sciY, sciW, sciH);
	NL3D::CScissor newScissor;
	newScissor.X = sciX / (float) sw;
	newScissor.Width = sciW / (float) sw;
	newScissor.Y = sciY / (float) sh;
	newScissor.Height = sciH / (float) sh;
	//
	if (!_PlayerPosTF && !_PlayerPosLoadFailure)
	{
		loadPlayerPos();
	}
	if (!_MapLoadFailure)
	{
		if (_MapTexW != 0 && _MapTexH != 0)
		{
			float minU, minV, maxU, maxV;
			computeUVRect(minU, minV, maxU, maxV);
			// draw the map
			sint32 mapW = std::min(_MapW, _WReal);
			sint32 mapH = std::min(_MapH, _HReal);
			// Display fog of war map
			CVector2f fowMin(0,0), fowMax(0,0);
			float fowURatio = 0.0f;
			float fowVRatio = 0.0f;
			// Convert u,v (from map coords) to world coordinates
			CVector2f worldMin, worldMax;
			mapToWorld(worldMin, CVector2f(minU,minV));
			mapToWorld(worldMax, CVector2f(maxU,maxV));

			// Classic+: fog of war only where the server gives the explored chunks, never on islands
			{
				NL3D::UTextureMem *fogTx = nullptr;
				// the fog of a continent is set up when the player enters it: set it up for the map of
				// another continent too (opened from the world map)
				if (_CurContinent != nullptr && !_IsIsland && !_CurContinent->FoW.Loaded)
					_CurContinent->FoW.load(_CurContinent->SelectionName.empty() ? _CurContinent->Name : _CurContinent->SelectionName);
				if (_CurContinent != nullptr && !_IsIsland && _CurContinent->FoW.fogActive())
				{
					_CurContinent->FoW.animate();
					fogTx = _CurContinent->FoW.Tx;
				}
				_MapMaterial.setTexture(1, fogTx);
			}

			if (_CurContinent != nullptr)
			{
				// Convert world coordinate to map coordinate in the fog of war map (the texture is clamped and
				// its outer texel ring is always unexplored, so outside of the continent rectangle is fogged)
				CFogOfWar &rFOW = _CurContinent->FoW;
				if (rFOW.getMaxX() != rFOW.getMinX()) fowMin.x = (worldMin.x - rFOW.getMinX()) / (rFOW.getMaxX() - rFOW.getMinX());
				if (rFOW.getMaxY() != rFOW.getMinY()) fowMin.y = (worldMin.y - rFOW.getMinY()) / (rFOW.getMaxY() - rFOW.getMinY());
				if (rFOW.getMaxX() != rFOW.getMinX()) fowMax.x = (worldMax.x - rFOW.getMinX()) / (rFOW.getMaxX() - rFOW.getMinX());
				if (rFOW.getMaxY() != rFOW.getMinY()) fowMax.y = (worldMax.y - rFOW.getMinY()) / (rFOW.getMaxY() - rFOW.getMinY());
				if (rFOW.getRealWidth() > 0 && rFOW.getRealHeight() > 0)
				{
					fowURatio = (float)rFOW.getMapWidth() / favoid0((float)rFOW.getRealWidth());
					fowVRatio = (float)rFOW.getMapHeight() / favoid0((float)rFOW.getRealHeight());
				}
			}

			vr.drawCustom(_XReal + std::max(_MapX, (sint32) 0), _YReal - std::min(_MapY, (sint32) 0), mapW, mapH,
						  CUV(minU * _URatio, minV * _VRatio), CUV(maxU * _URatio, maxV * _VRatio),
						  CUV(fowMin.x * fowURatio, fowMin.y * fowVRatio), CUV(fowMax.x * fowURatio, fowMax.y * fowVRatio),
						  CRGBA(255, 255, 255, alpha),
						  _MapMaterial );

			// Classic+: the world map has no fog of its own: draw each continent's fog over its zone
			drawWorldMapFog(alpha);

			// Classic+: the spires and their links, under the icons and the names of the map
			drawSpireOverlay(sciX, sciY, sciW, sciH);

			// Look if we want to display some details info
			// Show / Hide details with the ratio indicating the meter per pixel of screen
			/*
			{
				float fMeterPerPixel = (worldMax.x - worldMin.x) / mapW;

				uint32 i;
				for (i = 0; i < _ContinentLM.size(); ++i)
					setupFromZoom(_ContinentLM[i], _ContinentLM[i]->Type, fMeterPerPixel);
				for (i = 0; i < _ContinentText.size(); ++i)
					setupFromZoom(_ContinentText[i], _ContinentText[i]->Type, fMeterPerPixel);
			}
			*/


			/* if (_MapW < _WReal || _MapH < _HReal)
				vr.drawWiredQuad(_XReal + _MapX, _YReal - _MapY, _MapW, _MapH, CRGBA(0, 0, 0, alpha));*/
		}
	}

	// if editor is in edition mode, draw the frustum instead (for better visibility)
	CQuad fruQuad;
	CTriangle fruTri;

	CRGBA fruColor(0, 0, 0);

	if (_FrustumView)
	{
		if (R2::getEditor().getMode() == R2::CEditor::EditionMode)
		{
			static volatile bool wantFrustum = true;
			if (wantFrustum)
			{
				computeFrustumQuad(fruQuad);
				_FrustumView->setActive(true);
				//_FrustumView->setAdditif(true);
				_FrustumView->setQuad(fruQuad);
				_FrustumView->updateCoords();
				// handle mouse over
				if (CWidgetManager::getInstance()->getPointer())
				{
					sint32 originX, originY;
					getCorner(originX, originY, getPosRef());
					CVector delta((float) originX, (float) originY, 0.f);
					fruTri = CTriangle(fruQuad.V0, fruQuad.V1, fruQuad.V2);
					CVector mousePos((float) CWidgetManager::getInstance()->getPointer()->getXReal(), (float) CWidgetManager::getInstance()->getPointer()->getYReal(), 0.f);
					mousePos -= delta;
					CVector dummyHit;
					float deltaBlend = DT / (0.001f * (float) _FrustumViewBlendTimeInMs);
					bool hit = fruTri.intersect(mousePos + CVector::K, mousePos - CVector::K, dummyHit, CPlane(0.f, 0.f, 0.f, 1.f));
					NLMISC::incrementalBlend(_FrustumOverBlendFactor, hit ? 1.f : 0.f, deltaBlend);
					fruColor.blendFromui(_FrustumViewColor, _FrustumViewColorOver, (uint8) (255 * _FrustumOverBlendFactor));
				}
				else
				{
					fruColor = _FrustumViewColor;
				}
				//
				_FrustumView->setColorRGBA(fruColor);
			}
		}
		else
		{
			_FrustumView->setActive(false);
		}
	}

	//Driver->setScissor(oldScissor);
	// Classic+: a soft glow fading in and out behind the caravan camp pin and the event notices, so they stand out on the map
	TLandMarkButtonVect glowing = _NoticeLM;
	if (_CaravanShownState == 2)
		glowing.push_back(_CaravanLM);
	for (uint i = 0; i < glowing.size(); ++i)
	{
		const CLandMarkButton *lm = glowing[i];
		if (lm == nullptr || !lm->getActive())
			continue;
		static sint32 glowTex = -2;
		if (glowTex == -2)
			glowTex = vr.getTextureIdFromName("caravan_map_glow.tga");
		if (glowTex >= 0)
		{
			const double t = double(NLMISC::CTime::getLocalTime()) * 0.001;
			const float k = 0.5f + 0.5f * (float)sin(t * 2.0 * NLMISC::Pi / 1.6);
			const sint32 size = lm == _CaravanLM ? 44 : 60;
			const sint32 gx = lm->getXReal() + lm->getWReal() / 2 - size / 2;
			const sint32 gy = lm->getYReal() + lm->getHReal() / 2 - size / 2;
			vr.drawRotFlipBitmap(_RenderLayer, gx, gy, size, size, 0, false, glowTex,
				NLMISC::CRGBA(255, 255, 255, (uint8)((40.f + 200.f * k) * alpha / 255.f)));
		}
	}
	// let parent view draw continent, mission and user locations
	CInterfaceGroup::draw();
	// force the flush
	vr.flush();


	Driver->setScissor(newScissor);

	if (R2::getEditor().getMode() != R2::CEditor::EditionMode)
	{
		// Draw the player TODO : replace with a CViewQuad
		if (!_PlayerPosLoadFailure)
		{
			// draw rotated bitmap for player position
			const NLMISC::CVector &front3f = UserEntity->front();
			NLMISC::CVector2f front;
			NLMISC::CVector2f right;
			front.set(front3f.x, front3f.y);
			right.set(front3f.y, - front3f.x);
			// compute corners
			sint32 spx, spy;
			mapToScreen(spx, spy, _PlayerPos);
			NLMISC::CVector center;
			center.set((float) spx, (float) spy, 0.f);
			NLMISC::CQuadColorUV quv;
			quv.V0 = center - 0.5f * (float) _PlayerPosTexW * right - 0.5f * (float) _PlayerPosTexH * front;
			quv.V1 = center + 0.5f * (float) _PlayerPosTexW * right - 0.5f * (float) _PlayerPosTexH * front;
			quv.V2 = center + 0.5f * (float) _PlayerPosTexW * right + 0.5f * (float) _PlayerPosTexH * front;
			quv.V3 = center - 0.5f * (float) _PlayerPosTexW * right + 0.5f * (float) _PlayerPosTexH * front;
			quv.Uv0.set(0.f, 1.f);
			quv.Uv1.set(1.f, 1.f);
			quv.Uv2.set(1.f, 0.f);
			quv.Uv3.set(0.f, 0.f);
			quv.Color0 = quv.Color1 = quv.Color2 = quv.Color3 = CRGBA(255, 255, 255, alpha);
			quv.V0.x /= (float) sw;
			quv.V0.y /= (float) sh;
			quv.V1.x /= (float) sw;
			quv.V1.y /= (float) sh;
			quv.V2.x /= (float) sw;
			quv.V2.y /= (float) sh;
			quv.V3.x /= (float) sw;
			quv.V3.y /= (float) sh;
			Driver->drawQuads(&quv, 1, _PlayerPosMaterial);
		}
	}

	// draw border of frustum
	if (_FrustumView)
	{
		if (R2::getEditor().getMode() == R2::CEditor::EditionMode)
		{
			if (_FrustumMaterial.empty())
			{
				// create material for the world map
				_FrustumMaterial = Driver->createMaterial();
				if (!_FrustumMaterial.empty())
				{
					_FrustumMaterial.initUnlit();
					_FrustumMaterial.setZWrite(false);
					_FrustumMaterial.setZFunc(NL3D::UMaterial::always);
					_FrustumMaterial.setBlend (true);
					_FrustumMaterial.setBlendFunc (NL3D::UMaterial::srcalpha, NL3D::UMaterial::invsrcalpha);
					_FrustumMaterial.setDoubleSided();
				}
			}
			if (!_FrustumMaterial.empty())
			{
				fruColor.A /= 2;
				_FrustumMaterial.setColor(fruColor);
				//Driver->setScissor(newScissor);
				NL3D::UDriver::TPolygonMode oldPolygonMode = Driver->getPolygonMode();
				Driver->setPolygonMode(NL3D::UDriver::Line);
				//
				CTriangle fruTri;
				fruTri.V0.set((fruQuad.V0.x + _XReal) / sw, (fruQuad.V0.y + _YReal) / sh, 0.f);
				fruTri.V1.set((fruQuad.V1.x + _XReal) / sw, (fruQuad.V1.y + _YReal) / sh, 0.f);
				fruTri.V2.set((fruQuad.V3.x + _XReal) / sw, (fruQuad.V3.y + _YReal) / sh, 0.f);
				Driver->drawTriangle(fruTri, _FrustumMaterial);
				Driver->setPolygonMode(oldPolygonMode);
			}
		}
	}

	// Draw all poly buttons
	for (uint32 i = 0; i < _PolyButtons.size(); ++i)
	{
		_PolyButtons[i]->drawPolyButton();
	}

	// Classic+: spawn zones of the creatures dropping the mission items (after the fog, which is part of the map texture)
	drawLootZones();

	// Restore Old Scissor
	Driver->setScissor(oldScissor);

	restoreClip (oldSciX, oldSciY, oldSciW, oldSciH);
}

//============================================================================================================
// screen coordinates of the outlines, computed when the map view changes (updateCoords), not each frame
void CGroupMap::updateLootZones()
{
	const std::vector<CMissionLootZones::CChosen> &chosen = CMissionLootZones::getInstance().chosen();
	_LootZonesScreen.resize(chosen.size());
	_LootZonesTrisScreen.resize(chosen.size());
	_LootZonesBMin.resize(chosen.size());
	_LootZonesBMax.resize(chosen.size());
	const std::string mapCont = _CurMap ? NLMISC::toLowerAscii(_CurMap->ContinentName) : std::string();
	for (uint i = 0; i < chosen.size(); ++i)
	{
		std::vector<CVector2f> &dest = _LootZonesScreen[i];
		if (_CurMap == nullptr || isIsland() || !CMissionLootZones::continentMatches(chosen[i].Continent, mapCont))
		{
			dest.clear();
			_LootZonesTrisScreen[i].clear();
			continue;
		}
		dest.resize(chosen[i].Pts.size());
		for (uint j = 0; j < chosen[i].Pts.size(); ++j)
		{
			sint32 x, y;
			CVector2f mapCoords;
			worldToMap(mapCoords, chosen[i].Pts[j]);
			mapToScreen(x, y, mapCoords);
			dest[j].set((float) x, (float) y);
		}
		std::vector<CVector2f> &tris = _LootZonesTrisScreen[i];
		tris.resize(chosen[i].Tris.size());
		for (uint j = 0; j < tris.size(); ++j)
		{
			sint32 x, y;
			CVector2f mapCoords;
			worldToMap(mapCoords, chosen[i].Tris[j]);
			mapToScreen(x, y, mapCoords);
			tris[j].set((float) x, (float) y);
		}
		CVector2f &bmin = _LootZonesBMin[i], &bmax = _LootZonesBMax[i];
		bmin = bmax = dest[0];
		for (uint j = 1; j < dest.size(); ++j)
		{
			bmin.x = std::min(bmin.x, dest[j].x); bmin.y = std::min(bmin.y, dest[j].y);
			bmax.x = std::max(bmax.x, dest[j].x); bmax.y = std::max(bmax.y, dest[j].y);
		}
	}

	// outline and fill geometry, colours in the vertices: drawn each frame with two calls, nothing built then
	_LootZoneQuads.clear();
	_LootZoneFill.clear();
	float oow, ooh;
	CViewRenderer::getInstance()->getScreenOOSize(oow, ooh);
	// subtle, light grey: reads on the dark fogged map and on the light sand
	static const CRGBA fillCol(255, 255, 255, 45), wideCol(255, 255, 255, 70), coreCol(255, 255, 255, 220);
	// the zones of forage deposits are green, those of the creatures stay light grey
	static const CRGBA depFillCol(110, 235, 110, 55), depWideCol(110, 235, 110, 85), depCoreCol(140, 255, 140, 230);
	const float clipMinX = (float) _XReal - 8.f, clipMaxX = (float) (_XReal + _WReal) + 8.f;
	const float clipMinY = (float) _YReal - 8.f, clipMaxY = (float) (_YReal + _HReal) + 8.f;
	// the fill is made of one pixel high spans (even-odd rule on the outline): triangles of a translucent fill
	// showed their shared edges as thin straight lines
	static std::vector<float> crossings;
	for (uint i = 0; i < _LootZonesScreen.size(); ++i)
	{
		const std::vector<CVector2f> &p = _LootZonesScreen[i];
		const uint n = (uint) p.size();
		if (n < 3) continue;
		const sint32 y0 = (sint32) floorf(std::max(_LootZonesBMin[i].y, clipMinY));
		const sint32 y1 = (sint32) ceilf(std::min(_LootZonesBMax[i].y, clipMaxY));
		for (sint32 y = y0; y < y1; ++y)
		{
			const float sy = (float) y + 0.5f;
			crossings.clear();
			for (uint j = 0; j < n; ++j)
			{
				const CVector2f &a = p[j], &b = p[(j + 1) % n];
				if ((a.y <= sy) == (b.y <= sy)) continue;
				crossings.push_back(a.x + (sy - a.y) * (b.x - a.x) / (b.y - a.y));
			}
			std::sort(crossings.begin(), crossings.end());
			for (uint j = 0; j + 1 < crossings.size(); j += 2)
			{
				const float xa = floorf(std::max(crossings[j], clipMinX) + 0.5f), xb = floorf(std::min(crossings[j + 1], clipMaxX) + 0.5f);
				if (xb <= xa) continue;
				NLMISC::CTriangleColorUV tri;
				tri.Color0 = tri.Color1 = tri.Color2 = chosen[i].Deposit ? depFillCol : fillCol;
				tri.V0.set(xa * oow, y * ooh, 0.f);
				tri.V1.set(xb * oow, y * ooh, 0.f);
				tri.V2.set(xb * oow, (y + 1) * ooh, 0.f);
				_LootZoneFill.push_back(tri);
				tri.V1.set(xb * oow, (y + 1) * ooh, 0.f);
				tri.V2.set(xa * oow, (y + 1) * ooh, 0.f);
				_LootZoneFill.push_back(tri);
			}
		}
	}
	// dashes of a constant length on screen, the pattern continuous along each contour (a dash may span several
	// segments, one quad per piece); a wide faint pass under a narrower one. Points closer than 2 px are dropped first.
	static const float dashLen = 10.f, gapLen = 7.f, period = dashLen + gapLen, minDash = 3.f;
	static std::vector<CVector2f> poly;
	for (uint pass = 0; pass < 2; ++pass)
	{
		const float hw = (pass == 0) ? 2.6f : 1.3f;
		for (uint i = 0; i < _LootZonesScreen.size(); ++i)
		{
			const CRGBA &col = chosen[i].Deposit ? ((pass == 0) ? depWideCol : depCoreCol) : ((pass == 0) ? wideCol : coreCol);
			poly.clear();
			for (uint j = 0; j < _LootZonesScreen[i].size(); ++j)
				if (poly.empty() || (_LootZonesScreen[i][j] - poly.back()).norm() >= 2.f)
					poly.push_back(_LootZonesScreen[i][j]);
			const uint n = (uint) poly.size();
			if (n < 3) continue;
			float phase = 0.f, dashAcc = 0.f;
			size_t dashStart = _LootZoneQuads.size();
			for (uint j = 0; j < n; ++j)
			{
				const CVector2f &a = poly[j], &b = poly[(j + 1) % n];
				const float dx = b.x - a.x, dy = b.y - a.y;
				const float len = sqrtf(dx * dx + dy * dy);
				if (len < 0.01f) continue;
				const bool visible = std::max(a.x, b.x) >= clipMinX && std::min(a.x, b.x) <= clipMaxX && std::max(a.y, b.y) >= clipMinY && std::min(a.y, b.y) <= clipMaxY;
				const float ux = dx / len, uy = dy / len;
				float t = 0.f;
				while (t < len)
				{
					const bool inDash = phase < dashLen;
					const float step = std::min((inDash ? dashLen : period) - phase, len - t);
					if (inDash)
					{
						dashAcc += step;
						if (visible)
						{
							NLMISC::CQuadColorUV q;
							const float x0 = a.x + ux * t, y0 = a.y + uy * t, x1 = a.x + ux * (t + step), y1 = a.y + uy * (t + step);
							const float nx = -uy * hw, ny = ux * hw;
							q.V0.set((x0 + nx) * oow, (y0 + ny) * ooh, 0.f);
							q.V1.set((x1 + nx) * oow, (y1 + ny) * ooh, 0.f);
							q.V2.set((x1 - nx) * oow, (y1 - ny) * ooh, 0.f);
							q.V3.set((x0 - nx) * oow, (y0 - ny) * ooh, 0.f);
							q.Color0 = q.Color1 = q.Color2 = q.Color3 = col;
							_LootZoneQuads.push_back(q);
						}
					}
					t += step;
					phase += step;
					if (inDash && phase >= dashLen - 0.001f)
					{
						// the dash ends: a whole dash shorter than minDash is dropped, never its pieces
						if (dashAcc < minDash) _LootZoneQuads.resize(dashStart);
						dashStart = _LootZoneQuads.size();
						dashAcc = 0.f;
					}
					if (phase >= period - 0.001f) phase = 0.f;
				}
			}
			if (dashAcc < minDash && dashAcc > 0.f) _LootZoneQuads.resize(dashStart);
		}
	}
}

//============================================================================================================
// pointer over a zone: a small control follows it and gives the tooltip "Mission: <title>" (+ the item); only on mouse move
void CGroupMap::updateLootZoneHover(sint32 x, sint32 y)
{
	sint32 hit = -1;
	const float fx = (float) x, fy = (float) y;
	for (uint i = 0; i < _LootZonesScreen.size() && hit < 0; ++i)
	{
		const std::vector<CVector2f> &pts = _LootZonesScreen[i];
		if (pts.size() < 3) continue;
		if (fx < _LootZonesBMin[i].x || fx > _LootZonesBMax[i].x || fy < _LootZonesBMin[i].y || fy > _LootZonesBMax[i].y) continue;
		bool in = false;
		for (uint a = 0, b = (uint) pts.size() - 1; a < pts.size(); b = a++)
			if ((pts[a].y > fy) != (pts[b].y > fy) && fx < (pts[b].x - pts[a].x) * (fy - pts[a].y) / (pts[b].y - pts[a].y) + pts[a].x)
				in = !in;
		if (in) hit = (sint32) i;
	}
	if (hit < 0)
	{
		if (_LootZoneTip != nullptr && _LootZoneTip->getActive())
			_LootZoneTip->setActive(false);
		return;
	}
	if (_LootZoneTip == nullptr)
	{
		_LootZoneTip = new CLootZoneTip;
		_LootZoneTip->setParent(this);
		_LootZoneTip->setParentPosRef(Hotspot_BL);
		_LootZoneTip->setPosRef(Hotspot_MM);
		_LootZoneTip->setW(12);
		_LootZoneTip->setH(12);
		addCtrl(_LootZoneTip);
	}
	// the text, rebuilt only when the zone, the title or the items under the pointer change
	CCDBNodeLeaf *titleLeaf = NLGUI::CDBManager::getInstance()->getDbProp(CMissionLootZones::getInstance().titlePath(), false);
	const sint32 titleId = titleLeaf ? titleLeaf->getValue32() : 0;
	std::string title;
	const bool titleOk = titleId != 0 && STRING_MANAGER::CStringManagerClient::instance()->getDynString(titleId, title);
	CVector2f map, world;
	map.x = ((float) x - (float) (_XReal + _MapX)) / (_MapTexW * _Scale) + _PlayerPos.x + _Offset.x;
	map.y = ((float) (_YReal + _MapY + _HReal) - (float) y) / (_MapTexH * _Scale) + _PlayerPos.y + _Offset.y;
	mapToWorld(world, map);
	static std::vector<CMissionLootZones::CItemHit> hits;
	CMissionLootZones::getInstance().itemsAt(world, hits);
	_LootZoneTipScratch.clear();
	_LootZoneTipScratch.push_back((uint32) hit);
	_LootZoneTipScratch.push_back((uint32) titleId);
	_LootZoneTipScratch.push_back(titleOk ? 1 : 0);
	for (uint i = 0; i < hits.size(); ++i)
	{
		_LootZoneTipScratch.push_back(hits[i].Sheet);
		if (hits[i].Sheet == 0)
		{
			// a mission place: its name (a dynamic string, may arrive later)
			std::string placeName;
			_LootZoneTipScratch.push_back(hits[i].PlaceTitle);
			_LootZoneTipScratch.push_back(hits[i].PlaceTitle != 0 && STRING_MANAGER::CStringManagerClient::instance()->getDynString(hits[i].PlaceTitle, placeName) ? 1 : 0);
		}
		else if (hits[i].Deposit)
		{
			_LootZoneTipScratch.push_back(((uint32) hits[i].MaxQuality << 16) | hits[i].Mask);
			_LootZoneTipScratch.push_back(1);
		}
	}
	if (_LootZoneTipScratch != _LootZoneTipKey)
	{
		_LootZoneTipKey = _LootZoneTipScratch;
		std::string text = NLMISC::CI18N::get("uiMapMissionZone");
		const size_t pos = text.find("%s");
		if (pos != std::string::npos)
			text.replace(pos, 2, title);
		else
			text += title;
		for (uint i = 0; i < hits.size(); ++i)
		{
			if (hits[i].Sheet == 0)
			{
				std::string placeName;
				if (hits[i].PlaceTitle != 0 && STRING_MANAGER::CStringManagerClient::instance()->getDynString(hits[i].PlaceTitle, placeName) && !placeName.empty())
					text += std::string("\n") + placeName;
				continue;
			}
			const char *itemName = STRING_MANAGER::CStringManagerClient::getItemLocalizedName(CSheetId(hits[i].Sheet));
			if (itemName == nullptr || itemName[0] == 0)
				continue;
			text += std::string("\n") + itemName;
			if (!hits[i].Deposit)
				continue;
			// forage: the best quality the zones here give, and when (only what limits it)
			std::string quality = NLMISC::CI18N::get("uiMapForageQuality");
			const size_t q = quality.find("%q");
			if (q != std::string::npos)
				quality.replace(q, 2, toString(hits[i].MaxQuality));
			std::string when;
			if ((hits[i].Mask & 0xf) != 0xf)
				for (uint k = 0; k < 4; ++k)
					if (hits[i].Mask & (1 << k))
						when += std::string(when.empty() ? "" : ", ") + NLMISC::CI18N::get(toString("uiSeason%u", k));
			if (((hits[i].Mask >> 4) & 0xf) != 0xf)
				when += std::string(when.empty() ? "" : "; ") + NLMISC::CI18N::get("uiMapForageWeather");
			if (((hits[i].Mask >> 8) & 3) != 3)
				when += std::string(when.empty() ? "" : "; ") + NLMISC::CI18N::get((hits[i].Mask & 0x100) ? "uiMapForageDay" : "uiMapForageNight");
			text += " (" + quality + (when.empty() ? std::string() : "; " + when) + ")";
		}
		_LootZoneTip->setDefaultContextHelp(text);
	}
	if (!_LootZoneTip->getActive() || abs(x - _LootZoneTipX) > 4 || abs(y - _LootZoneTipY) > 4)
	{
		_LootZoneTipX = x;
		_LootZoneTipY = y;
		_LootZoneTip->setX(x - _XReal);
		_LootZoneTip->setY(y - _YReal);
		_LootZoneTip->setActive(true);
		_LootZoneTip->updateCoords();
	}
}

//============================================================================================================
// soft dashed outline with a faint fill, built in updateLootZones: two driver calls here
void CGroupMap::drawLootZones()
{
	if ((_LootZoneQuads.empty() && _LootZoneFill.empty()) || Driver == nullptr) return;
	if (_LootZoneMaterial.empty())
	{
		_LootZoneMaterial = Driver->createMaterial();
		if (_LootZoneMaterial.empty()) return;
		_LootZoneMaterial.initUnlit();
		_LootZoneMaterial.setSrcBlend(NL3D::UMaterial::srcalpha);
		_LootZoneMaterial.setDstBlend(NL3D::UMaterial::invsrcalpha);
		_LootZoneMaterial.setBlend(true);
		_LootZoneMaterial.setZFunc(NL3D::UMaterial::always);
		_LootZoneMaterial.setZWrite(false);
		_LootZoneMaterial.setDoubleSided(true);
		_LootZoneMaterial.setColor(CRGBA::White);	// the colours are in the vertices
	}
	if (!_LootZoneFill.empty())
		Driver->drawTriangles(_LootZoneFill, _LootZoneMaterial);
	if (!_LootZoneQuads.empty())
		Driver->drawQuads(_LootZoneQuads, _LootZoneMaterial);
}

//============================================================================================================
bool CGroupMap::handleEvent(const NLGUI::CEventDescriptor &event)
{
	CInterfaceManager *im = CInterfaceManager::getInstance();
	// if R2 editor editor is on, give it a chance to handle the event first
	if (ClientCfg.R2EDEnabled && R2::getEditor().getCurrentTool())
	{
		bool handled = false;
		bool panEnd = false;
		// handle standard clicks
		if (event.getType() == NLGUI::CEventDescriptor::mouse)
		{
			const NLGUI::CEventDescriptorMouse &eventDesc = (const NLGUI::CEventDescriptorMouse &)event;
			panEnd = eventDesc.getEventTypeExtended() == NLGUI::CEventDescriptorMouse::mouseleftup && _Panning && _HasMoved;
			if (eventDesc.getEventTypeExtended() == NLGUI::CEventDescriptorMouse::mouseleftup && !panEnd)
			{
				//if (CWidgetManager::getInstance()->getCapturePointerLeft() == this)
				// NB : don't test capture of mouse here, because
				// some R2 tool may begin outside of this window
				// example : clicking in the palette window and doing a drag-and-drop to the
				// minimap
				{
					handled = R2::getEditor().getCurrentTool()->onMouseLeftButtonUp();
					if (!handled)
					{
						handled = R2::getEditor().getCurrentTool()->onMouseLeftButtonClicked();
					}
				}
				if (!handled && R2::getEditor().getMode() == R2::CEditor::EditionMode)
				{
					if (R2::getEditor().getCurrentTool())
					{
						if (!R2::getEditor().getCurrentTool()->getPreviousToolClickEndFlag())
						{
							if (CWidgetManager::getInstance()->getCapturePointerLeft() == this)
							{
								// unselected unless tool has been changed before last mouse left up (happens when one's finish a route using double click -> should not unselect then)
								R2::getEditor().setSelectedInstance(nullptr);
							}
						}
					}
				}
			}
			else if (eventDesc.getEventTypeExtended() == NLGUI::CEventDescriptorMouse::mouserightup)
			{
				if (CWidgetManager::getInstance()->getCapturePointerRight() == this)
				{
					if (isIn(eventDesc.getX(), eventDesc.getY()))
					{
						NLMISC::CVector2f clickPos;
						screenToMap(clickPos, eventDesc.getX(), eventDesc.getY());
						if (clickPos.x >= 0.f &&
							clickPos.y >= 0.f &&
							clickPos.x <= 1.f &&
							clickPos.y <= 1.f
						   )
						{
							handled = R2::getEditor().getCurrentTool()->onMouseRightButtonClicked();
						}
					}
				}
			}
		}
		if (!panEnd)
		{
			handled = handled || R2::getEditor().getCurrentTool()->handleEvent(event);
		}

		if (handled)
		{
			_Panning = false;
			_HasMoved = false;
			return true;
		}
	}

	for (uint32 i = 0; i < _PolyButtons.size(); ++i)
		if (_PolyButtons[i]->handleEvent(event))
			return true;

	// left button can be used to 'pan' the map
	// mouse wheel can be used to zoom in/out
	if (event.getType() == NLGUI::CEventDescriptor::mouse)
	{
		if (!_Active)
			return false;
		const NLGUI::CEventDescriptorMouse &eventDesc = (const NLGUI::CEventDescriptorMouse &)event;

		if (eventDesc.getEventTypeExtended() == NLGUI::CEventDescriptorMouse::mouseleftup)
		{
			if (CWidgetManager::getInstance()->getCapturePointerLeft() != this)
			{
				return false;
			}
			_Panning = false;
			_HasMoved = false;
			return true;
		}

		if (eventDesc.getEventTypeExtended() == NLGUI::CEventDescriptorMouse::mouserightdown)
		{
			CWidgetManager::getInstance()->setCapturePointerRight(this);
			return true;
		}

		if (eventDesc.getEventTypeExtended() == NLGUI::CEventDescriptorMouse::mouseleftdown)
		{
			if (isIn(eventDesc.getX(), eventDesc.getY()))
			{
				CWidgetManager::getInstance()->setCapturePointerLeft(this);
				_StartXForPaning = eventDesc.getX();
				_StartYForPaning = eventDesc.getY();
				_StartWorldOffsetForPaning = _WorldOffset;

				// Clamp the start WorldOffset on the Move start. NB: not clamped on a scale
				computeOffsets();
				_StartWorldOffsetForPaning.x= _Offset.x * (_MapMaxCorner.x - _MapMinCorner.x);
				_StartWorldOffsetForPaning.y= _Offset.y * (_MapMaxCorner.y - _MapMinCorner.y);

				_PanStartDateInMs = T1;
				/** If in editor, and current tool is a creation tool, only handle panning after a small delta pos / delta time
				  * for better ergonomy
				  */
				if (ClientCfg.R2EDEnabled && R2::getEditor().getCurrentTool() &&
					R2::getEditor().getCurrentTool()->isCreationTool()
				   )
				{
					_DeltaPosBeforePan = 2;
					_DeltaTimeBeforePanInMs = 300;
				}
				else
				{
					// handle panning immediately
					_DeltaPosBeforePan = 0;
					_DeltaTimeBeforePanInMs = 0;
				}
				_Panning = true;
				return true;
			}
		}

		if (eventDesc.getEventTypeExtended() == NLGUI::CEventDescriptorMouse::mousemove)
		{
			if (CWidgetManager::getInstance()->getCapturePointerLeft() != this || !_Panning)
			{
				updateLootZoneHover(eventDesc.getX(), eventDesc.getY());
				return CInterfaceGroup::handleEvent(event);
			}

			if (_MapTexW != 0 && _MapTexH != 0)
			{
				if (_HasMoved || (T1 - _PanStartDateInMs) > _DeltaTimeBeforePanInMs ||
					(uint) abs(eventDesc.getX() - _StartXForPaning) > _DeltaPosBeforePan ||
					(uint) abs(eventDesc.getY() - _StartYForPaning) > _DeltaPosBeforePan)
				{
					_HasMoved = true;
					NLMISC::CVector2f	dWorld;
					dWorld.x= - (_MapMaxCorner.x - _MapMinCorner.x) * (eventDesc.getX() - _StartXForPaning) / (_MapTexW * _Scale);
					dWorld.y= + (_MapMaxCorner.y - _MapMinCorner.y) * (eventDesc.getY() - _StartYForPaning) / (_MapTexH * _Scale);
					_WorldOffset= _StartWorldOffsetForPaning + dWorld;

					// Clamp the WorldOffset on a Move. NB: not clamped on a scale
					computeOffsets();
					_WorldOffset.x= _Offset.x * (_MapMaxCorner.x - _MapMinCorner.x);
					_WorldOffset.y= _Offset.y * (_MapMaxCorner.y - _MapMinCorner.y);

					computeOffsets();
					invalidateCoords();
				}
			}
			return true;
		}


		if (eventDesc.getEventTypeExtended() == NLGUI::CEventDescriptorMouse::mousewheel && !_Panning)
		{
			sint32 wheel = eventDesc.getWheel();
			float newScale = _UserScale;
			while (wheel != 0)
			{
				if (wheel < 0)
				{
					newScale *= 0.7f;
					if (newScale < 1.f)
					{
						newScale = 1.f;
						break;
					}
					++ wheel;
				}
				else
				{
					newScale *= 1.3f;
					float realScale = computeRealScaleFromUserScale(newScale);
					if (realScale > getActualMaxScale())
					{
						newScale = computeUserScaleFromRealScale(getActualMaxScale());
						break;
					}
					-- wheel;
				}
			}
			NLMISC::CVector2f mapPos;
			screenToMap(mapPos, eventDesc.getX(), eventDesc.getY());
			setScale(newScale, mapPos);
			return true;
		}

		if (eventDesc.getEventTypeExtended() == NLGUI::CEventDescriptorMouse::mouserightup)
		{
			// convert click pos into map pos
			if (_MapTexW == 0 || _MapTexH == 0)
			{
				_RightClickLastPos.set(0.f, 0.f);
			}
			else
			{
				NLMISC::CVector2f clickPos;
				screenToMap(clickPos, eventDesc.getX(), eventDesc.getY());
				if (clickPos.x < 0.f ||
					clickPos.y < 0.f ||
					clickPos.x > 1.f ||
					clickPos.y > 1.f
				   )
				{
					return false;
				}
				_RightClickLastPos = clickPos;
				return CInterfaceGroup::handleEvent(event);
			}
		}
	}
	if (event.getType() == NLGUI::CEventDescriptor::system)
	{
		NLGUI::CEventDescriptorSystem &es = (NLGUI::CEventDescriptorSystem &) event;
		if (es.getEventTypeExtended() == NLGUI::CEventDescriptorSystem::activecalledonparent)
		{
			bool visible = getActive();
			if (visible)
			{
				CInterfaceElement *curr = this->getParent();
				while (curr)
				{
					if (!curr->getActive())
					{
						visible = false;
						break;
					}
					curr = curr->getParent();
				}
			}
			if (visible)
			{
				checkCoords();
			}
			else
			{
				unloadMap();
			}
		}
	}

	return CInterfaceGroup::handleEvent(event);
}

//============================================================================================================
void CGroupMap::pan(sint32 dx, sint32 dy)
{
	if (_MapTexW * _Scale != 0.f) _WorldOffset.x += dx * (_MapMaxCorner.x - _MapMinCorner.x) / (_MapTexW * _Scale);
	if (_MapTexH * _Scale != 0.f) _WorldOffset.y -= dy * (_MapMaxCorner.y - _MapMinCorner.y) / (_MapTexH * _Scale);
	computeOffsets();
	_WorldOffset.x= _Offset.x * (_MapMaxCorner.x - _MapMinCorner.x);
	_WorldOffset.y= _Offset.y * (_MapMaxCorner.y - _MapMinCorner.y);
	invalidateCoords();
}

//============================================================================================================
void CGroupMap::setActive(bool active)
{
	bool visible = active;
	CInterfaceElement *curr = this->getParent();
	while (curr)
	{
		if (!curr->getActive())
		{
			visible = false;
			break;
		}
		curr = curr->getParent();
	}
	if (!visible)
	{
		unloadMap();
		_GiverAskTime = 0; // asked again when the map opens
	}
	CInterfaceGroup::setActive(active);
	if (visible)
	{
		m_AutoSyncPending = true; // opening the map shows the map the player is in, without delay
		checkCoords();
	}
}

//============================================================================================================
void CGroupMap::loadPlayerPos()
{
	if (_PlayerPosLoadFailure) return;
	_PlayerPosLoadFailure = true;
	if (_PlayerPosMaterial.empty())
		return;
	std::string fullName = NLMISC::CPath::lookup(_PlayerPosTexName, false, false);
	if (fullName.empty())
	{
		nlwarning("Can't player pos texture %s", _PlayerPosTexName.c_str());
		return;
	}
	uint32 w, h;
	NLMISC::CIFile bm;
	if (bm.open(fullName))
	{
		try
		{
			NLMISC::CBitmap::loadSize(fullName, w, h);
		}
		catch(const NLMISC::Exception &e)
		{
			nlwarning("%s", e.what());
			return;
		}
	}
	else
	{
		nlwarning("Can't open player pos texture %s", fullName.c_str());
		return;
	}
	_PlayerPosTF = Driver->createTextureFile(fullName);
	if (!_PlayerPosTF) return;
	_PlayerPosLoadFailure = false;
	_PlayerPosTF->setWrapS(NL3D::UTexture::Clamp);
	_PlayerPosTF->setWrapT(NL3D::UTexture::Clamp);
	_PlayerPosTexW = w;
	_PlayerPosTexH = h;
	_PlayerPosMaterial.setTexture(_PlayerPosTF);
}

//============================================================================================================
void CGroupMap::reload()
{
	if (!_CurMap || !getActive()) return;

	SMap* current = _CurMap;
	_CurMap = nullptr;

	// Classic+: the same map with another texture (real map / drawn map): keep the zoom and the place
	// looked at. Both are relative to the map's world rectangle, not to the texture's pixels
	float userScale = _UserScale;
	NLMISC::CVector2f worldOffset = _WorldOffset;

	setMap(current);

	setScale(userScale, NLMISC::CVector2f(0.f, 0.f));
	_WorldOffset = worldOffset;
	updateScale();
	invalidateCoords();
}

//============================================================================================================
void CGroupMap::loadMap()
{
	_MapLoadFailure = true;
	if (!_CurMap) return;

	_MapTexture = _CurMap->BitmapName;

	// call lua game:onLoadMap() function if present
	// avoid deadlock if called recursively
	if (!_LuaLoadMapEntered)
	{
		_LuaLoadMapEntered = true;
		CLuaState *ls = CLuaManager::getInstance().getLuaState();

		CLuaStackRestorer lsr(ls, ls->getTop());
		ls->pushGlobalTable();

		CLuaObject game(*ls);
		game = game["game"];
		if (!game["onLoadMap"].isNil())
		{
			uint numArg = 1;
			uint numResult = 1;

			CLuaIHM::pushReflectableOnStack(*ls, this);
			if (game.callMethodByNameNoThrow("onLoadMap", numArg, numResult))
			{
				// the result is on top of the stack: index 1 is the first argument of the caller when this
				// runs inside a call from Lua
				if (ls->isString(-1))
				{
					if (!NLMISC::CPath::lookup(ls->toString(-1), false, false).empty())
						_MapTexture = ls->toString(-1);
					else
						nlwarning("Custom map texture not found '%s' for map '%s'", ls->toString(-1), _MapTexture.c_str());
				}
			}
		}

		_LuaLoadMapEntered = false;
	}

	std::string fullName = NLMISC::CPath::lookup(_MapTexture, false, false);
	if (fullName.empty())
	{
		nlwarning("Can't find map %s", _MapTexture.c_str());
		return;
	}
	uint32 w, h;
	NLMISC::CIFile bm;
	if (bm.open(fullName))
	{
		try
		{
			NLMISC::CBitmap::loadSize(fullName, w, h);
		}
		catch(const NLMISC::Exception &e)
		{
			nlwarning("%s", e.what());
			return;
		}
	}
	else
	{
		nlwarning("Can't open map %s", _MapTexture.c_str());
		return;
	}
	_MapTF = Driver->createTextureFile(fullName);
	if (_MapTF)
	{
		_MapMaterial.setTexture(0, _MapTF);
		_MapTF->setWrapS(NL3D::UTexture::Clamp);
		_MapTF->setWrapT(NL3D::UTexture::Clamp);
		_MapTF->setEnlargeCanvasNonPOW2Tex(true);
		if (_IsIsland)
		{
			// island are already pow2 textures
			// compute the real size
			// (1 pixel per metter, hardcoded for now)
			_MapTexW = (uint32) (ISLAND_PIXEL_PER_METER * (_CurMap->MaxX - _CurMap->MinX));
			_MapTexH = (uint32) (ISLAND_PIXEL_PER_METER * (_CurMap->MaxY - _CurMap->MinY));
			if (_MapTexW > w)
			{
				nlwarning("Island real width > texture width, snapshot not up-to-date ? (island = %s)", _CurMap->Name.c_str());
				_MapTexW = w;
			}
			if (_MapTexH > h)
			{
				nlwarning("Island real height > texture height, snapshot not up-to-date ? (island = %s)", _CurMap->Name.c_str());
				_MapTexH = h;
			}
			_URatio = w != 0 ? (float) _MapTexW / w : 0.f;
			_VRatio = h != 0 ? (float) _MapTexH / h : 0.f;
		}
		else
		{
			// must raise to next power of 2 & scale uvs accordingly
			_MapTexW = w;
			_MapTexH = h;
			_URatio = (float) w / (float) NLMISC::raiseToNextPowerOf2(w);
			_VRatio = (float) h / (float) NLMISC::raiseToNextPowerOf2(h);
			// Classic+: a power-of-two texture is stretched over the map's rectangle (the real maps are made
			// power-of-two so they have mipmaps): show it at the rectangle's proportions, its longest side kept
			float worldW = _CurMap->MaxX - _CurMap->MinX;
			float worldH = _CurMap->MaxY - _CurMap->MinY;
			if (NLMISC::isPowerOf2((sint32) w) && NLMISC::isPowerOf2((sint32) h) && worldW > 0.f && worldH > 0.f)
			{
				float aspect = worldW / worldH;
				if (fabs((float) w / (float) h - aspect) > 0.02f * aspect)
				{
					uint32 longest = std::max(w, h);
					if (aspect >= 1.f)
					{
						_MapTexW = longest;
						_MapTexH = (uint32) ((float) longest / aspect + 0.5f);
					}
					else
					{
						_MapTexH = longest;
						_MapTexW = (uint32) ((float) longest * aspect + 0.5f);
					}
				}
			}
		}
		_MapLoadFailure = false;
	}
}

//============================================================================================================
void CGroupMap::unloadMap()
{
	// remove texture from the material
	if (_MapTF) Driver->deleteTextureFile(_MapTF);
	_MapTF = nullptr;
	if (_PlayerPosTF) Driver->deleteTextureFile(_PlayerPosTF);
	_PlayerPosTF = nullptr;
	_MapMaterial.setTexture(0, nullptr);
	_MapMaterial.setTexture(1, nullptr);
	_MapTexW = 0;
	_MapTexH = 0;
	_MapLoadFailure = false;
}

//============================================================================================================
void CGroupMap::updateContinentInfo()
{
	return;
}


//============================================================================================================
void CGroupMap::setMap(SMap *map)
{
	nlassert(map);
	if ((_CurMap != nullptr) && (_CurMap->Name == map->Name)) return;

	// Unload and reset all stuff
	unloadMap();

	_CurMap = map;
	_CurContinent = ContinentMngr.get(_CurMap->ContinentName);
	_MapMinCorner.x = _CurMap->MinX;
	_MapMinCorner.y = _CurMap->MinY;
	_MapMaxCorner.x = _CurMap->MaxX;
	_MapMaxCorner.y = _CurMap->MaxY;
	if (_MapMinCorner.x > _MapMaxCorner.x) std::swap(_MapMinCorner.x, _MapMaxCorner.x);
	if (_MapMinCorner.y > _MapMaxCorner.y) std::swap(_MapMinCorner.y, _MapMaxCorner.y);

	loadMap();
	centerOnPlayer();
	centerOnPlayer();
	invalidateCoords();
	createContinentLandMarks();

	// the fog texture of stage 1 is set in draw()
	_MapMaterial.setTexture(1, nullptr);

	// disable the map_back button for islands (islands can't be seen on the world map)
	CInterfaceGroup *gc = getParentContainer();
	if (gc)
	{
		CCtrlBase *mapBack = gc->getCtrl("map_back");
		if (mapBack) mapBack->setActive(!_IsIsland);
	}

	centerOnPlayer();
	setScale(0);
}

//============================================================================================================
void CGroupMap::setMap(const string &mapName)
{
	if ((_CurMap != nullptr) && (_CurMap->Name == mapName)) return;

	// Unload and reset all stuff
	unloadMap();

	_IsIsland = false;

	// Acquire new map
	uint32 i;
	for (i = 0; i < _WorldSheet->Maps.size(); ++i)
		if (_WorldSheet->Maps[i].Name == mapName)
			break;

	if (i == _WorldSheet->Maps.size())
	{
		nlwarning("Unknown map to set : %s", mapName.c_str());
		return;
	}
	setMap(&_WorldSheet->Maps[i]);

	centerOnPlayer();
	setScale(0);
}

//============================================================================================================
void CGroupMap::centerOnPlayer()
{
	if (_MapTexW == 0 || _MapTexH == 0) return;

	// Ensure good scale computed
	updateScale();

	// Here, in some case (init, if the map is not displayed), scale is 0. Avoid div by 0.
	float	lx= (_MapTexW * _Scale);
	float	ly= (_MapTexH * _Scale);
	if(lx==0.f) lx= 0.01f;
	if(ly==0.f) ly= 0.01f;
	_WorldOffset.x = (_MapMaxCorner.x - _MapMinCorner.x) * (_MapX - _WReal * 0.5f) / lx;
	_WorldOffset.y = (_MapMaxCorner.y - _MapMinCorner.y) * (- _MapY - _HReal * 0.5f) / ly;

	computeOffsets();
	invalidateCoords();
}
//============================================================================================================
void CGroupMap::centerOnWorldPos(const CVector2f &worldPos)
{
	CVector2f mapPos;
	worldToMap(mapPos, worldPos);

	sint32 sx, sy;
	mapToScreen(sx, sy, mapPos);

	sint32 x, y, w, h;
	computeMapRectInsideGroup(x, y, w, h);

	sint32 dx, dy;
	if (sx < getXReal())
		dx = -(getXReal() - sx + w/2);
	else
		dx = sx - getXReal() - w/2;

	if (sy < getYReal())
		dy = -(getYReal() - sy + h/2);
	else
		dy = sy - getYReal() - h/2;

	pan(dx, dy);
}

//============================================================================================================
void CGroupMap::setScale(float newUserScale, const NLMISC::CVector2f &/* center */)
{
	NLMISC::clamp(newUserScale, 1.f, computeUserScaleFromRealScale(getActualMaxScale()));

	_UserScale = newUserScale;
	computeOffsets();
	//fitWindow();
	invalidateCoords();
}

//============================================================================================================
void CGroupMap::setScale(float newScale)
{
	sint32 centerX = (2 * (_XReal + _MapX) + std::min(_WReal, _MapW)) / 2;
	sint32 centerY = (2 * (_YReal + _MapY) + std::min(_HReal, _MapH)) / 2;
	NLMISC::CVector2f mapCoords;
	screenToMap(mapCoords, centerX, centerY);
	setScale(newScale, mapCoords);
}

//============================================================================================================
void CGroupMap::updateLandMarkList(TLandMarkButtonVect &lmVect)
{
	uint numLM = (uint)lmVect.size();
	for(uint k = 0; k < numLM; ++k)
	{
		CLandMarkButton *lmb = lmVect[k];
		if (lmb)
		{
			updateButtonPos(*lmb);
		}
	}
}

//============================================================================================================
void CGroupMap::updateLandMarkTextList(TLandMarkTextVect &lmVect)
{
	uint numLM = (uint)lmVect.size();
	for(uint k = 0; k < numLM; ++k)
	{
		CLandMarkText *lmt = lmVect[k];
		if (lmt != nullptr)
		{
			sint32 x, y;
			mapToWindowSnapped(x, y, lmt->Pos);
			lmt->setX(x);
			lmt->setY(y + lmt->OffsetY);
		}
	}
}

//============================================================================================================
void CGroupMap::updateMatchedLandmarks()
{
	CInterfaceGroup *gc = getParentContainer();
	if (!gc) return;

	// visible landmark count
	CViewText *pVT = dynamic_cast<CViewText *>(gc->getView("lm_count"));
	if (pVT)
	{
		// show total landmark count if search filter has not been set
		uint c = _MatchedLandmarks.size();
		if (c == 0 && _LandmarkFilter.size() == 0)
			c = _UserLM.size();

		pVT->setText(toString(c));
	}

	// list of matched landmarks
	CGroupList *pL = dynamic_cast<CGroupList *>(gc->getGroup("lm_result"));
	if (!pL) return;

	pL->clearGroups();

	if (_LandmarkFilter.size() == 0) return;

	// create result list
	for(uint k = 0; k < _MatchedLandmarks.size(); ++k)
	{
		std::vector<std::pair<string,string> > params;
		params.clear();
		params.push_back(std::pair<string,string>("id", toString("lm%d", k)));
		params.push_back(std::pair<string,string>("tooltip", _MatchedLandmarks[k].Title.toUtf8()));
		params.push_back(std::pair<string,string>("index", toString(k)));

		CInterfaceGroup *g = CWidgetManager::getInstance()->getParser()->createGroupInstance("lm_search_result", pL->getId(), params);
		if (g)
		{
			pL->addChild(g);

			CViewText* t = dynamic_cast<CViewText *>(g->getView("title"));
			if (t)
			{
				t->setSingleLineTextFormatTaged(_MatchedLandmarks[k].Title.toUtf8());
			}

			CViewBitmap* b = dynamic_cast<CViewBitmap *>(g->getView("icon"));
			if (b)
			{
				b->setTexture(_MatchedLandmarks[k].Options.LandMarkTexNormal);
				b->setColor(_MatchedLandmarks[k].Options.ColorNormal);
			}
		}
	}
	pL->invalidateCoords();
}

//============================================================================================================
void CGroupMap::removeLandMarks(TLandMarkButtonVect &lm)
{
	uint numLM = (uint)lm.size();
	for(uint k = 0; k < numLM; ++k)
	{
		if (lm[k])
		{
			delCtrl(lm[k]);
		}
	}
	lm.clear();
}

//============================================================================================================
void CGroupMap::removeUserLandMarks()
{
	// the dialog may be renaming one of the buttons about to be deleted
	closeLandMarkNameDialog();
	removeLandMarks(_UserLM);
}

//============================================================================================================
void CGroupMap::createLMWidgets(const std::vector<CContLandMark> &lms)
{
	// disable any match in "world" mode
	bool notWorldMode = _CurMap->Name != "world";

	for (uint32 k = 0; k < lms.size(); ++k)
	{
		const CContLandMark &rCLM =lms[k];

		NLMISC::CVector2f mapPos;
		worldToMap(mapPos, rCLM.Pos);

		const char *ucsTmp = CStringManagerClient::getPlaceLocalizedName(rCLM.TitleTextID);
		const std::string lcTitle = toLower(ucsTmp);

		bool searchMatch = notWorldMode && _LandmarkFilter.size() > 0 && filterLandmark(lcTitle);
		if (searchMatch)
			_MatchedLandmarks.push_back(SMatchedLandmark(rCLM.Pos, ucstring::makeFromUtf8(ucsTmp), _ContinentLMOptions));

		// Add button if not a region nor a place
		if ((rCLM.Type != CContLandMark::Region) && (rCLM.Type != CContLandMark::Place) &&
			(rCLM.Type != CContLandMark::Street))
		{
			if (rCLM.Type != CContLandMark::Stable)
				addLandMark(_ContinentLM, mapPos, ucstring::makeFromUtf8(ucsTmp), _ContinentLMOptions);
			else
				addLandMark(_ContinentLM, mapPos, CI18N::get("uiStable"), _ContinentLMOptions);
			_ContinentLM.back()->Type = rCLM.Type;
			_ContinentLM.back()->SearchMatch = searchMatch;
		}
		else // just add a text
		{
			CLandMarkText *pNewText = new CLandMarkText(CViewBase::TCtorParam());
			pNewText->setText(ucsTmp);
			pNewText->Pos = mapPos;
			pNewText->setParent(this);
			pNewText->setParentPosRef(Hotspot_BL);
			pNewText->setPosRef(Hotspot_MM);
			if (rCLM.Type == CContLandMark::Region)
				pNewText->setFontSize(16);

			pNewText->setColor(CRGBA(255,255,255,255));
			pNewText->setShadow(true);
			pNewText->setShadowOutline(false);
			pNewText->setShadowColor(CRGBA(0,0,0,255));
			pNewText->setModulateGlobalColor(false);
			pNewText->Type = rCLM.Type;
			pNewText->SearchMatch = searchMatch;
			_ContinentText.push_back(pNewText);
			addView(pNewText);

			// Classic+: the levels of the region, in brackets under its name
			const CRegionLevels *levels = rCLM.Type == CContLandMark::Region ? getRegionLevels(rCLM.TitleTextID.c_str()) : NULL;
			if (levels != NULL)
			{
				CLandMarkText *pLevels = new CLandMarkText(CViewBase::TCtorParam());
				pLevels->setText(toString("(%u-%u)", levels->Min, levels->Max));
				pLevels->Pos = mapPos;
				pLevels->OffsetY = -13;
				pLevels->setParent(this);
				pLevels->setParentPosRef(Hotspot_BL);
				pLevels->setPosRef(Hotspot_MM);
				pLevels->setFontSize(9); // a little more than half the size of the name
				pLevels->setColor(CRGBA(255,255,255,255));
				pLevels->setShadow(true);
				pLevels->setShadowOutline(false);
				pLevels->setShadowColor(CRGBA(0,0,0,255));
				pLevels->setModulateGlobalColor(false);
				pLevels->Type = rCLM.Type;
				pLevels->SearchMatch = searchMatch;
				_ContinentText.push_back(pLevels);
				addView(pLevels);
			}
		}

		// If the name of the landmark is used as a click zone name of the current map, create a polybutton
		bool bFound = false;
		for (uint i = 0; i < _CurMap->Children.size(); ++i)
		{
			if (rCLM.TitleTextID == _CurMap->Children[i].ZoneName)
			{
				bFound = true;
				break;
			}
		}
		if (bFound)
		{
			CPolyButton *pPB = new CPolyButton;
			pPB->build(rCLM.Zone, this, rCLM.TitleTextID);
			_PolyButtons.push_back(pPB);
			addCtrl(pPB);
		}
	}
}

//============================================================================================================
bool CGroupMap::isAreaExplored(const NLMISC::CVector2f &mapPos, float radius) const
{
	NLMISC::CVector2f world;
	mapToWorld(world, mapPos);
	const sint32 x0 = mapFogCell(world.x - radius), x1 = mapFogCell(world.x + radius);
	const sint32 y0 = mapFogCell(world.y - radius), y1 = mapFogCell(world.y + radius);
	const float r2 = (radius + MAP_FOG_CELL_SIZE) * (radius + MAP_FOG_CELL_SIZE);
	CClientMapFog::CCache cache;
	for (sint32 cy = y0; cy <= y1; ++cy)
	{
		float dy = (cy + 0.5f) * MAP_FOG_CELL_SIZE - world.y;
		for (sint32 cx = x0; cx <= x1; ++cx)
		{
			float dx = (cx + 0.5f) * MAP_FOG_CELL_SIZE - world.x;
			if (dx * dx + dy * dy <= r2 && ClientMapFog.isExplored(cx, cy, cache))
				return true;
		}
	}
	return false;
}

//============================================================================================================
void CGroupMap::updateLandMarkFog()
{
	// the fog is set up when the map is drawn: set it up here too, the landmarks are placed first
	if (_CurContinent != nullptr && !_IsIsland && !_CurContinent->FoW.Loaded)
		_CurContinent->FoW.load(_CurContinent->SelectionName.empty() ? _CurContinent->Name : _CurContinent->SelectionName);
	const bool fog = _CurContinent != nullptr && !_IsIsland && _CurContinent->FoW.fogActive();
	const uint32 generation = fog ? (ClientMapFog.generation() & 0x7fffffff) : 0x80000000;
	if (generation == _LMFogGeneration) return;
	_LMFogGeneration = generation;

	// a pin or a place name shows once the ground near it is explored, a region name once any part
	// around its label is
	for (uint i = 0; i < _ContinentLM.size(); ++i)
		_ContinentLM[i]->Fogged = fog && !isAreaExplored(_ContinentLM[i]->Pos, 50.f);
	for (uint i = 0; i < _ContinentText.size(); ++i)
	{
		float radius = _ContinentText[i]->Type == CContLandMark::Region ? 400.f : 80.f;
		_ContinentText[i]->Fogged = fog && !isAreaExplored(_ContinentText[i]->Pos, radius);
	}
	for (uint i = 0; i < _CityLM.size(); ++i)
	{
		_CityLM[i]->Fogged = fog && !isAreaExplored(_CityLM[i]->Pos, 50.f);
		_CityLM[i]->setActive(!_CityLM[i]->Fogged);
	}
	_CityPlacedW = 0.f;
}

//============================================================================================================
// Classic+: an icon for the merchants and trainers, on the maps of the cities only. These maps are the ones with a bitmap
// "<people>_cit_<city>": the people gives the board of the icons. The NPCs of the same kind that stand together share one.
void CGroupMap::createCityMarks()
{
	removeLandMarks(_CityLM);
	_CityPlacedW = 0.f;
	if (_CurMap == nullptr || _CurContinent == nullptr || _IsIsland) return;

	const std::string bitmap = NLMISC::toLowerAscii(_CurMap->BitmapName);
	if (bitmap.size() < 7 || bitmap.compare(2, 5, "_cit_") != 0) return;
	const std::string code = bitmap.substr(0, 2);
	const char *people = code == "fy" ? "fyros" : code == "ma" ? "matis" : code == "tr" ? "tryker" : code == "zo" ? "zorai" : nullptr;
	if (people == nullptr) return;

	std::vector<CNpcIndex::CShop> shops;
	CNpcIndex::getInstance().shops(NLMISC::toLowerAscii(_CurMap->ContinentName), _MapMinCorner.x, _MapMinCorner.y, _MapMaxCorner.x, _MapMaxCorner.y, shops);

	const float together = 25.f; // meters
	std::vector<CNpcIndex::CShop> icons;
	std::vector<CVector2f> first, sum;
	std::vector<uint> count;
	for (uint i = 0; i < shops.size(); ++i)
	{
		uint k = 0;
		while (k < icons.size() && !(icons[k].Kind == shops[i].Kind && fabsf(first[k].x - shops[i].Pos.x) < together && fabsf(first[k].y - shops[i].Pos.y) < together))
			++k;
		if (k == icons.size())
		{
			icons.push_back(shops[i]);
			first.push_back(shops[i].Pos);
			sum.push_back(shops[i].Pos);
			count.push_back(1);
			continue;
		}
		icons[k].Title += "\n" + shops[i].Title;
		sum[k] += shops[i].Pos;
		++count[k];
	}

	for (uint k = 0; k < icons.size(); ++k)
	{
		const CVector2f worldPos = sum[k] / (float) count[k];
		CLandMarkOptions options;
		options.LandMarkTexNormal = options.LandMarkTexOver = options.LandMarkTexPushed = NLMISC::toString("city_%s_%s.tga", people, icons[k].Kind.c_str());
		options.ColorOver.set(255, 255, 190, 255);
		CLandMarkButton *lmb = createLandMarkButton(options);
		lmb->setScale(true);
		lmb->setW(19);
		lmb->setH(19);
		worldToMap(lmb->Pos, worldPos);
		lmb->setDefaultContextHelp(icons[k].Title);
		lmb->setParent(this);
		addCtrl(lmb, 0); // drawn first: the player's own marks, missions and target stay above
		_CityLM.push_back(lmb);

		// the plain pin of the stable is replaced by this icon (the pin stays when the search box found it)
		if (icons[k].Kind != "stable") continue;
		for (uint i = 0; i < _ContinentLM.size();)
		{
			CVector2f pin;
			mapToWorld(pin, _ContinentLM[i]->Pos);
			if (_ContinentLM[i]->Type == CContLandMark::Stable && !_ContinentLM[i]->SearchMatch && (pin - worldPos).norm() < 60.f)
			{
				delCtrl(_ContinentLM[i]);
				_ContinentLM.erase(_ContinentLM.begin() + i);
			}
			else
				++i;
		}
	}
}

//============================================================================================================
// Icons that would cover each other are moved apart. Only the zoom changes that: panning keeps the same shifts.
void CGroupMap::updateCityMarks()
{
	if (_CityLM.empty()) return;
	const float mapW = _MapTexW * _Scale, mapH = _MapTexH * _Scale;
	if (mapW != _CityPlacedW || mapH != _CityPlacedH || _CityShift.size() != _CityLM.size())
	{
		_CityPlacedW = mapW;
		_CityPlacedH = mapH;
		const uint nb = (uint) _CityLM.size();
		const float side = 19.5f;
		std::vector<CVector2f> pos(nb);
		uint i, j;
		for (i = 0; i < nb; ++i)
			pos[i].set(_CityLM[i]->Pos.x * mapW, _CityLM[i]->Pos.y * mapH);
		bool moved = true;
		for (uint pass = 0; pass < 200 && moved; ++pass)
		{
			moved = false;
			for (i = 0; i < nb; ++i)
			{
				if (_CityLM[i]->Fogged) continue;
				for (j = i + 1; j < nb; ++j)
				{
					if (_CityLM[j]->Fogged) continue;
					const float dx = pos[j].x - pos[i].x, dy = pos[j].y - pos[i].y;
					const float overX = side - fabsf(dx), overY = side - fabsf(dy);
					if (overX <= 0.05f || overY <= 0.05f) continue;
					moved = true;
					if (overX < overY)
					{
						const float d = dx < 0.f ? -overX * 0.5f : overX * 0.5f;
						pos[i].x -= d;
						pos[j].x += d;
					}
					else
					{
						const float d = dy < 0.f ? -overY * 0.5f : overY * 0.5f;
						pos[i].y -= d;
						pos[j].y += d;
					}
				}
			}
		}
		_CityShift.resize(nb);
		for (i = 0; i < nb; ++i)
			_CityShift[i].set(pos[i].x - _CityLM[i]->Pos.x * mapW, pos[i].y - _CityLM[i]->Pos.y * mapH);
	}

	for (uint i = 0; i < _CityLM.size(); ++i)
	{
		sint32 x, y;
		mapToWindowSnapped(x, y, _CityLM[i]->Pos);
		_CityLM[i]->setX(x + (sint32) floorf(_CityShift[i].x + 0.5f));
		_CityLM[i]->setY(y - (sint32) floorf(_CityShift[i].y + 0.5f)); // up in the window, down on the map
	}
}

//============================================================================================================
void CGroupMap::createContinentLandMarks()
{
	uint32 k;
	_MatchedLandmarks.clear();

	if (_MapMode != MapMode_Normal) return;
	if (_CurMap == nullptr) return;

	_LMFogGeneration = ~0u;	// the new landmarks get their fog state

	// Remove all
	removeLandMarks(_ContinentLM);
	for (k = 0; k < _ContinentText.size(); ++k)
		delView(_ContinentText[k]);
	_ContinentText.clear();
	removeUserLandMarks();
	for (k = 0; k < _PolyButtons.size(); ++k)
		delCtrl(_PolyButtons[k]);
	_PolyButtons.clear();

	// World map special case
	if (_CurMap->Name == "world")
	{
		createLMWidgets(ContinentMngr.WorldMap);
	}
	else if (_CurContinent)
	{
		// Continent Landmarks
		createLMWidgets(_CurContinent->ContLandMarks);
		// User Landmarks
		for(k = 0; k < _CurContinent->UserLandMarks.size(); ++k)
		{
			NLMISC::CVector2f mapPos;
			worldToMap(mapPos, _CurContinent->UserLandMarks[k].Pos);

			CLandMarkOptions options = getUserLandMarkOptions(k);
			addLandMark(_UserLM, mapPos, _CurContinent->UserLandMarks[k].Title, options);

			if (_LandmarkFilter.size() > 0)
			{
				if (filterLandmark(_CurContinent->UserLandMarks[k].Title))
				{
					_MatchedLandmarks.push_back(SMatchedLandmark(_CurContinent->UserLandMarks[k].Pos, _CurContinent->UserLandMarks[k].Title, options));
				}
				else
				{
					_UserLM.back()->setActive(false);
				}
			}
		}
	}

	// Classic+: the merchants and trainers, on the maps of the cities
	createCityMarks();

	// Classic+: the NPCs of the continent, by name or by job, after the places
	if (_LandmarkFilter.size() > 0 && _CurMap->Name != "world" && _CurContinent && !isIsland())
	{
		std::vector<CNpcIndex::CResult> npcs;
		CNpcIndex::getInstance().search(NLMISC::toLowerAscii(_CurMap->ContinentName), _LandmarkFilter, 50, npcs);
		for (uint i = 0; i < npcs.size(); ++i)
			_MatchedLandmarks.push_back(SMatchedLandmark(npcs[i].Pos, npcs[i].Title, _GiverLMOptions));
	}

	updateMatchedLandmarks();
	invalidateCoords();
}

static void hideTeleportButtonsInPopupMenuIfNotEnoughPriv()
{
	bool showTeleport = (hasPrivilegeDEV() || hasPrivilegeSGM() || hasPrivilegeGM() || hasPrivilegeVG() || hasPrivilegeSG() || hasPrivilegeEM() || hasPrivilegeEG());
	CInterfaceManager *im = CInterfaceManager::getInstance();

	CInterfaceElement *ie = CWidgetManager::getInstance()->getElementFromId("ui:interface:map_menu:teleport");
	if(ie) ie->setActive(showTeleport);

	ie = CWidgetManager::getInstance()->getElementFromId("ui:interface:land_mark_menu:lmteleport");
	if(ie) ie->setActive(showTeleport);

	ie = CWidgetManager::getInstance()->getElementFromId("ui:interface:user_land_mark_menu:lmteleport");
	if(ie) ie->setActive(showTeleport);

	ie = CWidgetManager::getInstance()->getElementFromId("ui:interface:user_land_mark_menu_base:lmteleport");
	if(ie) ie->setActive(showTeleport);
}

//============================================================================================================
void CGroupMap::setLandmarkFilter(const std::string &s)
{
	_LandmarkFilter.clear();

	if (!s.empty()) {
		splitUCString(ucstring(toLower(s)), ucstring(" "), _LandmarkFilter);
	}

	// recreate landmarks
	createContinentLandMarks();
}

//============================================================================================================
void CGroupMap::updateUserLandMarks()
{
	uint32 k;

	if (_MapMode != MapMode_Normal) return;
	if (_CurMap == nullptr || _CurMap->Name == "world" || _CurContinent == nullptr) return;

	// Remove all
	removeUserLandMarks();

	// Re create User Landmarks
	for(k = 0; k < _CurContinent->UserLandMarks.size(); ++k)
	{
		NLMISC::CVector2f mapPos;
		worldToMap(mapPos, _CurContinent->UserLandMarks[k].Pos);

		addLandMark(_UserLM, mapPos, _CurContinent->UserLandMarks[k].Title, getUserLandMarkOptions(k));

		// hide landmark if not matching filter
		if (!filterLandmark(_CurContinent->UserLandMarks[k].Title))
			_UserLM.back()->setActive(false);
	}
	invalidateCoords();

	hideTeleportButtonsInPopupMenuIfNotEnoughPriv();
}


//============================================================================================================
CGroupMap::CLandMarkButton *CGroupMap::createLandMarkButton(const CLandMarkOptions &options)
{
 	CLandMarkButton *lmb = new CLandMarkButton(CViewBase::TCtorParam());
	static int statFool = 0;
	lmb->setId(this->getId()+":lm"+toString(statFool++));
	lmb->setTexture(options.LandMarkTexNormal);
	lmb->setTextureOver(options.LandMarkTexOver);
	lmb->setTexturePushed(options.LandMarkTexPushed);
	lmb->setType(CCtrlButton::PushButton);
	lmb->setActionOnLeftClick("land_mark_selected");
	lmb->setColor(options.ColorNormal);
	lmb->setColorOver(options.ColorOver);
	lmb->setColorPushed(options.ColorPushed);
	lmb->setModulateGlobalColorAll(false);
	if (!options.LandMarkMenu.empty())
	{
		lmb->setActionOnRightClick("world_map_right_click");
		lmb->setParamsOnRightClick(NLMISC::toString("map=%s|menu=%s", _Id.c_str(), options.LandMarkMenu.c_str()));
	}
	lmb->setPosRef(Hotspot_MM);
	return lmb;
}
//============================================================================================================
void CGroupMap::updateLandMarkButton(CLandMarkButton *lmb, const CLandMarkOptions &options)
{
	lmb->setTexture(options.LandMarkTexNormal);
	lmb->setTextureOver(options.LandMarkTexOver);
	lmb->setTexturePushed(options.LandMarkTexPushed);

	lmb->setColor(options.ColorNormal);
	lmb->setColorOver(options.ColorOver);
	lmb->setColorPushed(options.ColorPushed);
}

//============================================================================================================
bool CGroupMap::filterLandmark(const ucstring &title, const std::vector<ucstring> filter, bool startsWith) const
{
	if (filter.size() > 0)
	{
		ucstring lcTitle = toLower(title);
		if (startsWith)
		{
			if (lcTitle.find(filter[0]) != 0)
			{
				return false;
			}
		}
		else
		{
			for(uint i = 0; i< filter.size(); ++i)
			{
				if (lcTitle.find(filter[i]) == ucstring::npos)
				{
					return false;
				}
			}
		}
	}
	return true;
}

//============================================================================================================
bool CGroupMap::filterLandmark(const ucstring &title) const
{
	return filterLandmark(title, _LandmarkFilter);
}

//============================================================================================================
void CGroupMap::addLandMark(TLandMarkButtonVect &destList, const NLMISC::CVector2f &pos, const ucstring &title, const CLandMarkOptions &options)
{
	// create a new button and add it to the list
	CLandMarkButton *lmb = createLandMarkButton(options);
	lmb->setParent(this);
	lmb->Pos = pos;
	lmb->setDefaultContextHelp(title.toUtf8());
	destList.push_back(lmb);
	addCtrl(lmb);
}

//============================================================================================================
CCtrlButton *CGroupMap::addUserLandMark(const NLMISC::CVector2f &pos, const ucstring &title, const CUserLandMark::EUserLandMarkType lmType)
{
	if (_CurContinent == nullptr) return nullptr;
	nlassert(_CurContinent->UserLandMarks.size() == _UserLM.size());
	// add the landmark in the current continent (for later save)
	// keep pos in world
	CUserLandMark ulm;
	mapToWorld(ulm.Pos, pos);
	ulm.Title = title;
	ulm.Type = (uint8)lmType;
	_CurContinent->UserLandMarks.push_back(ulm);

	// add a landmark with a menu to remove it
	addLandMark(_UserLM, pos, title, getUserLandMarkOptions((uint32)_CurContinent->UserLandMarks.size() - 1));

	// Save the config file each time a user landmark is created
	CInterfaceManager::getInstance()->saveLandmarks();

	return _UserLM.back();
}

//============================================================================================================
CCtrlButton* CGroupMap::getLandmarkCtrl(const std::string &lmType, uint lmIndex) const
{
	CCtrlButton *ctrl = nullptr;
	if (lmType == "user")
	{
		if (lmIndex < _UserLM.size())
		{
			ctrl = _UserLM[lmIndex];
		}
		else nlwarning("_UserLM index out of bounds (size:%u, index:%u)", (uint)_UserLM.size(), lmIndex);
	}
	else nlwarning("unsupported landmark type '%s'", lmType.c_str());

	return ctrl;
}

//============================================================================================================
void CGroupMap::removeUserLandMark(CCtrlButton *button)
{
	if (_CurContinent == nullptr) return;
	nlassert(_CurContinent->UserLandMarks.size() >= _UserLM.size());
	for(uint k = 0; k < _UserLM.size(); ++k)
	{
		if (_UserLM[k] == button)
		{
			delCtrl(_UserLM[k]);
			_UserLM.erase(_UserLM.begin() + k);
			_CurContinent->UserLandMarks.erase(_CurContinent->UserLandMarks.begin() + k);

			if (_CurContinent->UserLandMarks.size() > _UserLM.size())
			{
				// if user has over the limit landmarks, then rebuild visible markers
				updateUserLandMarks();
			}

			CInterfaceManager::getInstance()->saveLandmarks();
			return;
		}
	}
}

//============================================================================================================
void CGroupMap::updateUserLandMark(CCtrlButton *button, const ucstring &newTitle, const CUserLandMark::EUserLandMarkType lmType)
{
	if (_CurContinent == nullptr) return;
	nlassert(_CurContinent->UserLandMarks.size() >= _UserLM.size());
	for(uint k = 0; k < _UserLM.size(); ++k)
	{
		if (_UserLM[k] == button)
		{
			_CurContinent->UserLandMarks[k].Title =  newTitle;
			_CurContinent->UserLandMarks[k].Type =  (uint8)lmType;

			updateLandMarkButton(_UserLM[k], getUserLandMarkOptions(k));
			button->setDefaultContextHelp(newTitle.toUtf8());

			CInterfaceManager::getInstance()->saveLandmarks();
			return;
		}
	}
}

//============================================================================================================
CUserLandMark CGroupMap::getUserLandMark(CCtrlButton *button) const
{
	CUserLandMark ulm;
	if (_CurContinent == nullptr) return ulm;
	nlassert(_CurContinent->UserLandMarks.size() >= _UserLM.size());
	for(uint k = 0; k < _UserLM.size(); ++k)
	{
		if (_UserLM[k] == button)
		{
			return _CurContinent->UserLandMarks[k];
		}
	}


	return ulm;
}

//============================================================================================================
uint CGroupMap::getNumUserLandMarks() const
{
	if (_CurContinent == nullptr) return 0;
	return (uint)_CurContinent->UserLandMarks.size();
}
//============================================================================================================
CLandMarkOptions CGroupMap::getUserLandMarkOptions(uint32 lmindex) const
{
	if (_CurContinent == nullptr || _CurContinent->UserLandMarks.size() < lmindex)
		return _UserLMOptions;

	CLandMarkOptions clmo(_UserLMOptions);
	clmo.ColorNormal = clmo.ColorOver = clmo.ColorPushed = _CurContinent->UserLandMarks[lmindex].getColor();

	return clmo;

}


//============================================================================================================
void CGroupMap::updatePlayerPos()
{
	if (_MapMode != MapMode_SpawnSquad)
	{
		if (EntitiesMngr.entities().empty()) return;
		if (!EntitiesMngr.entity(0)) return;
		const NLMISC::CVectorD &playerPosD = EntitiesMngr.entity(0)->pos();
		NLMISC::CVector pos((float) playerPosD.x, (float) playerPosD.y, (float) playerPosD.z);
		// convert player pos into pos in map
		worldToMap(_PlayerPos, pos);
		// if player isn't in is last map anymore, see if in another island
		bool isInX = false;
		bool isInY = false;
		if(_CurMap)
		{
			isInX = (_CurMap->MinX <= pos.x) && (pos.x <= _CurMap->MaxX);
			isInY = (_CurMap->MinY <= pos.y) && (pos.y <= _CurMap->MaxY);
		}
		if(!isInX || !isInY)
		{
			_IsIsland = false;
			for(uint k = 0; k < _Islands.size(); ++k)
			{
				if (pos.x >= _Islands[k].MinX &&
					pos.y >= _Islands[k].MinY &&
					pos.x <= _Islands[k].MaxX &&
					pos.y <= _Islands[k].MaxY)
				{
					_IsIsland = true;
					setMap(&_Islands[k]);
					break;
				}
			}
		}
		if (_MapMode == MapMode_Normal && !_IsIsland)
			followPlayerMap(pos);
	}
}

//============================================================================================================
// Switch between the maps of the continent (region map, city maps) as the player leaves or enters them.
// The best map is the smallest map of the player's continent whose bounds contain the player. The window only
// follows while it still shows the map chosen last (m_AutoMap): when the user browsed to another map, or a search
// result opened one, it stays there until the window is reopened or the continent changes.
void CGroupMap::followPlayerMap(const NLMISC::CVector &pos)
{
	if (_WorldSheet == nullptr) return;
	CContinent *cont = ContinentMngr.cur();
	if (cont == nullptr) return;

	const float hysteresis = 2.f; // m a map is still kept outside its bounds
	auto area = [](const SMap &m) { return fabsf(m.MaxX - m.MinX) * fabsf(m.MaxY - m.MinY); };
	auto contains = [&](const SMap &m, float margin)
	{
		return pos.x >= std::min(m.MinX, m.MaxX) - margin && pos.x <= std::max(m.MinX, m.MaxX) + margin
			&& pos.y >= std::min(m.MinY, m.MaxY) - margin && pos.y <= std::max(m.MinY, m.MaxY) + margin;
	};

	SMap *best = nullptr;
	for (uint i = 0; i < _WorldSheet->Maps.size(); ++i)
	{
		SMap &m = _WorldSheet->Maps[i];
		if (m.ContinentName.empty() || ContinentMngr.get(m.ContinentName) != cont) continue;
		if (!contains(m, 0.f)) continue;
		if (best == nullptr || area(m) < area(*best)) best = &m;
	}
	if (best == nullptr) return; // outside every map of the continent: keep the current one

	// leaving a map: stay on it until the player is clearly outside
	if (m_AutoMap != nullptr && m_AutoMap != best && m_AutoMap->ContinentName == best->ContinentName
		&& area(*m_AutoMap) < area(*best) && contains(*m_AutoMap, hysteresis))
		best = m_AutoMap;

	bool follow = (m_AutoMap == nullptr) || (_CurMap == m_AutoMap) || (_CurMap == nullptr) || (cont != m_AutoContinent);
	if (cont != m_AutoContinent)
	{
		m_AutoContinent = cont;
		m_AutoSyncPending = true;
	}

	if (_CurMap == best)
	{
		m_AutoMap = best;
		m_AutoCandidate = nullptr;
		m_AutoSyncPending = false;
		return;
	}
	if (!follow)
	{
		m_AutoCandidate = nullptr;
		m_AutoSyncPending = false;
		return;
	}

	// the new map must stay the best one for a moment, so walking along a border does not flicker
	NLMISC::TTime now = NLMISC::CTime::getLocalTime();
	if (m_AutoCandidate != best)
	{
		m_AutoCandidate = best;
		m_AutoCandidateSince = now;
	}
	if (m_AutoSyncPending || now - m_AutoCandidateSince >= 500)
	{
		m_AutoSyncPending = false;
		m_AutoCandidate = nullptr;
		m_AutoMap = best;
		// the zoom of the map left is kept, and the one the player had on the new map is put back (setMap fits it)
		if (_CurMap != nullptr)
			m_AutoMapScale[_CurMap->Name] = _UserScale;
		setMap(best);
		std::map<std::string, float>::const_iterator it = m_AutoMapScale.find(best->Name);
		if (it != m_AutoMapScale.end())
		{
			setScale(it->second);
			centerOnPlayer();
		}
	}
}

//============================================================================================================
/*
void CGroupMap::fitWindow()
{

	if (!EntitiesMngr.entity(0)) return;
	CGroupContainer *parentCont = this->getEnclosingContainer();
	if (!parentCont) return;
	CCtrlBase::updateCoords();
	const NLMISC::CVectorD &playerPosD = EntitiesMngr.entity(0)->pos();
	NLMISC::CVector pos((float) playerPosD.x, (float) playerPosD.y, (float) playerPosD.z);
	// convert player pos into pos in map
	worldToMap(_PlayerPos, pos);
	// x coord
	if (_MapTexW != 0)
	{
		float mapWidthOnScreen = floorf(_MapTexW * _Scale);
		sint32 diffWReal = parentCont->getWReal() - _WReal;
		if ((float)_WReal >= mapWidthOnScreen)
		{
			_Offset.x = - _PlayerPos.x;
			// _W is given by parent, so must update parent W
			if ((float)_WReal > mapWidthOnScreen)
			{
				parentCont->setW((sint32) mapWidthOnScreen + diffWReal);
			}
		}
		else
		{
			NLMISC::clamp(_Offset.x, - _PlayerPos.x, - _PlayerPos.x + 1.f - _WReal / ((float) _MapTexW * _Scale));
		}
		sint32 maxW = (sint32) mapWidthOnScreen;
		sint32 minW = std::min((sint32) mapWidthOnScreen, _MinW);
		parentCont->setMaxW(maxW + diffWReal);
		parentCont->setMinW(minW + diffWReal);
		parentCont->setPopupMaxW(maxW + diffWReal);
		parentCont->setPopupMinW(minW + diffWReal);
		if ((float)_WReal < minW)
		{
			parentCont->setW((sint32) mapWidthOnScreen + diffWReal);
		}
	}
	// y coord
	if (_MapTexH != 0)
	{
		//sint32 diffHReal = parentCont->getHReal() - _HReal;
		float mapHeightOnScreen = floorf(_MapTexH * _Scale);
		// parentCont->setPopupMaxH((sint32) mapHeightOnScreen + diffHReal);
		// parentCont->setPopupMinH((sint32) std::min(_MinH, (sint32) mapHeightOnScreen) + diffHReal);

		if ((float)_HReal >= mapHeightOnScreen)
		{
			_Offset.y = - _PlayerPos.y;
			if ((float)_HReal > mapHeightOnScreen)
			{
				_H = (sint32) mapHeightOnScreen;
			}
		}
		else
		{
			_H = std::max(_H, std::min(_MinH, (sint32) mapHeightOnScreen));
			NLMISC::clamp(_Offset.y, - _PlayerPos.y, - _PlayerPos.y + 1.f - _H / ((float) mapHeightOnScreen));
		}
	}
}
*/

//============================================================================================================
void CGroupMap::evalMapOffset(float userScale, float &scale, sint32 &x, sint32 &y) const
{
	if (_MapTexW == 0 || _MapTexH == 0)
	{
		x = 0;
		y = 0;
		return;
	}
	float scaleX = (float) _WReal / (float) _MapTexW;
	float scaleY = (float) _HReal / (float) _MapTexH;
	scale = std::min(scaleX, scaleY) * userScale;
	// center the map if needed
	sint32 w = (sint32) (scale * _MapTexW);
	x = (_WReal - w) / 2;
	sint32 h = (sint32) (scale * _MapTexH);
	y = (h - _HReal) / 2;
}

//============================================================================================================
float CGroupMap::computeRealScaleFromUserScale(float userScale) const
{
	float scaleX = (float) _WReal / (float) _MapTexW;
	float scaleY = (float) _HReal / (float) _MapTexH;
	return std::min(scaleX, scaleY) * userScale;//
}

//============================================================================================================
float CGroupMap::computeUserScaleFromRealScale(float realScale) const
{
	float scaleX = (float) _WReal / (float) _MapTexW;
	float scaleY = (float) _HReal / (float) _MapTexH;
	if (scaleX <= 0.f || scaleY <= 0.f) return 1.f;
	return realScale / std::min(scaleX, scaleY);
}

//============================================================================================================
void CGroupMap::updateScale()
{
	if (_MapTexW == 0 || _MapTexH == 0)
	{
		_Scale = _UserScale;
		return;
	}
	else
	{
		_Scale = std::min(getActualMaxScale(), computeRealScaleFromUserScale(_UserScale));

		// center the map if needed
		sint32 w = (sint32) (_Scale * _MapTexW);
		_MapW = w;
		_MapX = (_WReal - w) / 2;
		sint32 h = (sint32) (_Scale * _MapTexH);
		_MapY = (h - _HReal) / 2;
		_MapH = h;
	}
	computeOffsets();
}

//=========================================================================================================
void CGroupMap::computeMapRectInsideGroup(sint32 &x, sint32 &y, sint32 &w, sint32 &h) const
{
	x = std::max((sint32) 0, _MapX);
	w = std::min(_WReal, _MapX + _MapW);
	y = std::max((sint32) 0, _MapY);
	h = std::min(_HReal, _MapY + _MapH);
	y = std::max((sint32) 0, (_HReal - _MapY));
}

//=========================================================================================================
void CGroupMap::computeOffsets()
{
	if (_MapTexW == 0 || _MapTexH == 0)
	{
		_WorldOffset.set(0.f, 0.f);
		_Offset.set(0.f, 0.f);
		return;
	}

	// avoid div by 0 (nb: duno if those values can be negative...)
	float	lx= _MapMaxCorner.x - _MapMinCorner.x;
	float	ly= _MapMaxCorner.y - _MapMinCorner.y;
	if(lx==0.f) lx= 0.01f;
	if(ly==0.f) ly= 0.01f;
	_Offset.x= _WorldOffset.x / lx;
	_Offset.y= _WorldOffset.y / ly;

	float startCornerX = _Offset.x + _PlayerPos.x;
	if (_MapX < 0) startCornerX -= _MapX  / (_MapTexW * _Scale);
	float startCornerY = _Offset.y + _PlayerPos.y;
	if (_MapY > 0) startCornerY += _MapY / (_MapTexH * _Scale);
	float endCornerX = startCornerX;
	float endCornerY = startCornerY;
	NLMISC::clamp(endCornerX, 0.f, 1.f - std::min(_MapW, _WReal) / ((float) _MapTexW * _Scale));
	NLMISC::clamp(endCornerY, 0.f, 1.f - std::min(_MapH, _HReal) / ((float) _MapTexH * _Scale));
	_Offset.x += endCornerX - startCornerX;
	_Offset.y += endCornerY - startCornerY;
}

//=========================================================================================================
void CGroupMap::targetLandmark(CCtrlButton *lm)
{
	if (!lm) return;
	// continent landmarks
	CCompassTarget ct;
	bool found = false;
	TLandMarkButtonVect::iterator it = std::find(_ContinentLM.begin(), _ContinentLM.end(),lm);
	{
		if (it != _ContinentLM.end())
		{
			ct.setType(CCompassTarget::ContinentLandMark);
			(*it)->getContextHelp(ct.Name);
			mapToWorld(ct.Pos, (*it)->Pos);
			found = true;
		}
	}
	if (!found)
	{
		// mission landmarks
		it = std::find(_MissionLM.begin(), _MissionLM.end(),lm);
		{
			if (it != _MissionLM.end())
			{
				ct.setPositionState(_MissionPosStates[it - _MissionLM.begin()]);
				(*it)->getContextHelp(ct.Name);
				mapToWorld(ct.Pos, (*it)->Pos);
				found = true;
			}
		}
	}
	if (!found)
	{
		// user landmarks
		it = std::find(_UserLM.begin(), _UserLM.end(),lm);
		{
			if (it != _UserLM.end())
			{
				ct.setType(CCompassTarget::UserLandMark);
				(*it)->getContextHelp(ct.Name);
				mapToWorld(ct.Pos, (*it)->Pos);
				found = true;
			}
		}
	}
	// home
	if (!found)
	{
		if (lm == _HomeLM)
		{
			// pos irrelevant for home, recomputed at each frame
			ct.setType(CCompassTarget::Home);
			ct.Name = CI18N::get("uiHome");
			found = true;
		}
	}
	// respawn point
	if (!found)
	{
		// if in island -> no effect when choosing entry point for now
		it = std::find(_RespawnLM.begin(), _RespawnLM.end(),lm);
		{
			if (it != _RespawnLM.end())
			{
				if (!isIsland())
				{
					ct.setType(CCompassTarget::Respawn);
					(*it)->getContextHelp(ct.Name);
					mapToWorld(ct.Pos, (*it)->Pos);
					found = true;
				}
				// pos irrelevant for respawn point, recomputed at each frame
				if ((_MapMode == MapMode_Death) || (_MapMode == MapMode_SpawnSquad))
				{
					_RespawnSelectedBitmap->setParentPos(*it);
					string sTmp = (*it)->getId();
					sTmp = sTmp.substr(sTmp.rfind('_')+1, sTmp.size());
					fromString(sTmp, _RespawnSelected);
					CInterfaceManager *pIM = CInterfaceManager::getInstance();
					if (_MapMode == MapMode_Death)
						NLGUI::CDBManager::getInstance()->getDbProp("UI:SAVE:RESPAWN_PT")->setValue32(_RespawnSelected);
					else if (_MapMode == MapMode_SpawnSquad)
					{
						NLGUI::CDBManager::getInstance()->getDbProp("UI:TEMP:OUTPOST:SQUAD_RESPAWN_PT")->setValue32(_RespawnSelected);
						// Close window containing the map
						CInterfaceGroup *pGrp = CWidgetManager::getInstance()->getWindow(this);
						if (pGrp != nullptr) pGrp->setActive(false);
					}
					invalidateCoords();
				}
			}
		}
	}
	// bots that have a mission for the player: the compass goes to the bot
	if (!found)
	{
		for (uint i = 0; i < _GiverLM.size() && i < MapGiverMarks.size(); ++i)
		{
			if (_GiverLM[i] == lm)
			{
				ct.setType(CCompassTarget::UserLandMark);
				ct.Name = _GiverNames[i];
				ct.Pos.set(MapGiverMarks[i].X * 0.001f, MapGiverMarks[i].Y * 0.001f);
				found = true;
				break;
			}
		}
	}
	// faction spires
	if (!found)
	{
		it = std::find(_SpireLM.begin(), _SpireLM.end(), lm);
		if (it != _SpireLM.end())
		{
			CSpires::setCompass((uint)(it - _SpireLM.begin()));
			return;
		}
	}
	// merchants and trainers of a city: the compass goes to them
	if (!found)
	{
		it = std::find(_CityLM.begin(), _CityLM.end(), lm);
		if (it != _CityLM.end())
		{
			ct.setType(CCompassTarget::UserLandMark);
			(*it)->getContextHelp(ct.Name);
			ct.Name = ct.Name.substr(0, ct.Name.find('\n'));
			mapToWorld(ct.Pos, (*it)->Pos);
			found = true;
		}
	}
	// target
	if (!found)
	{
		if (lm == _TargetLM)
		{
			// pos irrelevant for respwan, recomputed at each frame
			ct.setType(CCompassTarget::Selection);
			found = true;
		}
	}
	// animals
	if (!found)
	{
		// animals landmarks
		if(_AnimalLM.size() == _AnimalPosStates.size())
		{
			for(uint i=0;i<_AnimalLM.size();i++)
			{
				if(_AnimalLM[i]==lm)
				{
					_AnimalLM[i]->getContextHelp(ct.Name);
					// copy The Animal Pos retriever into the compass
					ct.setPositionState(_AnimalPosStates[i]);
					found = true;
				}
			}
		}
	}
	// teammates
	if (!found)
	{
		// teammates landmarks
		if(_TeammateLM.size() == _TeammatePosStates.size())
		{
			for(uint i=0;i<_TeammateLM.size();i++)
			{
				if(_TeammateLM[i]==lm)
				{
					_TeammateLM[i]->getContextHelp(ct.Name);
					// copy The Animal Pos retriever into the compass
					ct.setPositionState(_TeammatePosStates[i]);
					found = true;
				}
			}
		}
	}

	if (found)
	{
		CInterfaceManager *im = CInterfaceManager::getInstance();
		CGroupCompas *gc = dynamic_cast<CGroupCompas *>(CWidgetManager::getInstance()->getElementFromId(_CompassId));
		if (gc)
		{
			gc->setActive(true);
			gc->setTarget(ct);
			gc->blink();
			CWidgetManager::getInstance()->setTopWindow(gc);
		}
	}
}

//=========================================================================================================
void CGroupMap::targetLandmarkResult(uint32 index)
{
	if (index >= _MatchedLandmarks.size()) return;

	showWorldPos(_MatchedLandmarks[index].Title.toUtf8(), _MatchedLandmarks[index].Pos);
}

//=========================================================================================================
// Classic+: also used by the item help ("Used in" missions) to show the giver of a mission
void CGroupMap::showWorldPos(const std::string &name, const NLMISC::CVector2f &pos)
{

	// the search covers the whole continent: a result outside the city map shown now would only pan it to a corner,
	// show the smallest map of the continent that holds it
	if (_CurMap != nullptr && (pos.x < _MapMinCorner.x || pos.x > _MapMaxCorner.x || pos.y < _MapMinCorner.y || pos.y > _MapMaxCorner.y))
	{
		SMap *bestMap = nullptr;
		float bestArea = std::numeric_limits<float>::max();
		for (uint i = 0; i < _WorldSheet->Maps.size(); ++i)
		{
			SMap &map = _WorldSheet->Maps[i];
			if (map.ContinentName != _CurMap->ContinentName)
				continue;
			float minX = std::min(map.MinX, map.MaxX);
			float maxX = std::max(map.MinX, map.MaxX);
			float minY = std::min(map.MinY, map.MaxY);
			float maxY = std::max(map.MinY, map.MaxY);
			if (pos.x < minX || pos.x > maxX || pos.y < minY || pos.y > maxY)
				continue;
			float area = (maxX - minX) * (maxY - minY);
			if (area < bestArea)
			{
				bestArea = area;
				bestMap = &map;
			}
		}
		if (bestMap != nullptr)
		{
			// not from here: this runs from the click on the result, whose button the new map's results replace
			m_SearchTargetMap = bestMap;
			m_SearchTargetPos = pos;
			m_SearchTargetName = name;
			return;
		}
	}

	centerOnWorldPos(pos);
	if (!name.empty())
		showSearchTarget(name, pos);
}

//=========================================================================================================
void CGroupMap::showSearchTarget(const std::string &name, const NLMISC::CVector2f &pos)
{
	CCompassTarget ct;
	ct.Pos = pos;
	ct.Name = name;
	// type sets compass arrow color
	ct.setType(CCompassTarget::UserLandMark);

	CInterfaceManager *im = CInterfaceManager::getInstance();
	CGroupCompas *gc = dynamic_cast<CGroupCompas *>(CWidgetManager::getInstance()->getElementFromId(_CompassId));
	if (gc)
	{
		gc->setActive(true);
		gc->setTarget(ct);
		gc->blink();
		CWidgetManager::getInstance()->setTopWindow(gc);
	}
}

//=========================================================================================================
CGroupMap::CLandMarkButton* CGroupMap::findClosestLandmark(const CVector2f &center, const ucstring &search, bool startsWith, const TLandMarkButtonVect &landmarks, float &closest) const
{
	CLandMarkButton *ret = nullptr;

	std::vector<ucstring> keywords;
	if (startsWith)
		keywords.push_back(search);
	else
		splitUCString(toLower(search), ucstring(" "), keywords);

	closest = std::numeric_limits<float>::max();
	for(TLandMarkButtonVect::const_iterator it = landmarks.begin(); it != landmarks.end(); ++it)
	{
		std::string lc;
		(*it)->getContextHelp(lc);
		ucstring ulc = ucstring::makeFromUtf8(lc);
		if(filterLandmark(ulc, keywords, startsWith)) {
			CVector2f pos;
			mapToWorld(pos, (*it)->Pos);
			float dist = distsqr(center, pos);
			if (dist < closest)
			{
				ret = (*it);
				closest = dist;
			}
		}
	}

	return ret;
}

//=========================================================================================================
CGroupMap::CLandMarkText* CGroupMap::findClosestLandmark(const CVector2f &center, const ucstring &search, bool startsWith, const TLandMarkTextVect &landmarks, float &closest) const
{
	CLandMarkText *ret = nullptr;

	std::vector<ucstring> keywords;
	if (startsWith)
		keywords.push_back(search);
	else
		splitUCString(toLower(search), ucstring(" "), keywords);

	closest = std::numeric_limits<float>::max();
	for(TLandMarkTextVect::const_iterator it = landmarks.begin(); it != landmarks.end(); ++it)
	{
		if ((*it)->OffsetY != 0) continue; // the levels under a region name
		ucstring lc;
		lc = CUtfStringView((*it)->getText()).toUtf16();
		if(filterLandmark(lc, keywords, startsWith)) {
			CVector2f pos;
			mapToWorld(pos, (*it)->Pos);
			float dist = distsqr(center, pos);
			if (dist < closest)
			{
				ret = (*it);
				closest = dist;
			}
		}
	}

	return ret;
}

bool CGroupMap::targetLandmarkByName(const ucstring &search, bool startsWith) const
{
	CCompassTarget ct;
	CLandMarkButton* lm;
	float dist;
	float closest = std::numeric_limits<float>::max();
	bool found = false;
	CVector2f center;
	mapToWorld(center, _PlayerPos);

	lm = findClosestLandmark(center, search, startsWith, _UserLM, dist);
	if (lm && dist < closest)
	{
		ct.setType(CCompassTarget::UserLandMark);
		mapToWorld(ct.Pos, lm->Pos);
		lm->getContextHelp(ct.Name);
		closest = dist;
		found = true;
	}

	// only check other types if user landmark was not found
	if (!found)
	{
		lm = findClosestLandmark(center, search, startsWith, _ContinentLM, dist);
		if (lm && dist < closest)
		{
			ct.setType(CCompassTarget::ContinentLandMark);
			mapToWorld(ct.Pos, lm->Pos);
			lm->getContextHelp(ct.Name);
			closest = dist;
			found = true;
		}

		CLandMarkText* lmt;
		lmt = findClosestLandmark(center, search, startsWith, _ContinentText, dist);
		if (lmt && dist < closest)
		{
			ct.setType(CCompassTarget::ContinentLandMark);
			mapToWorld(ct.Pos, lmt->Pos);
			ct.Name = lmt->getText();
			closest = dist;
			found = true;
		}
	}

	if (found)
	{
		CInterfaceManager *im = CInterfaceManager::getInstance();
		CGroupCompas *gc = dynamic_cast<CGroupCompas *>(CWidgetManager::getInstance()->getElementFromId(_CompassId));
		if (gc)
		{
			gc->setActive(true);
			gc->setTarget(ct);
			gc->blink();
			CWidgetManager::getInstance()->setTopWindow(gc);
		}
	}

	return found;
}

//=========================================================================================================
void CGroupMap::getLandmarkPosition(const CCtrlButton *lm, NLMISC::CVector2f &worldPos)
{
	if (!lm) return;

	// continent landmarks
	CCompassTarget ct;
	TLandMarkButtonVect::iterator it = std::find(_ContinentLM.begin(), _ContinentLM.end(),lm);
	{
		if (it != _ContinentLM.end())
		{
			mapToWorld(worldPos, (*it)->Pos);
			return;
		}
	}

	// mission landmarks
	it = std::find(_MissionLM.begin(), _MissionLM.end(),lm);
	{
		if (it != _MissionLM.end())
		{
			mapToWorld(worldPos, (*it)->Pos);
			return;
		}
	}

	// user landmarks
	it = std::find(_UserLM.begin(), _UserLM.end(),lm);
	{
		if (it != _UserLM.end())
		{
			mapToWorld(worldPos, (*it)->Pos);
			return;
		}
	}

	// respawn point
	// if in island -> no effect when choosing entry point for now
	it = std::find(_RespawnLM.begin(), _RespawnLM.end(),lm);
	if (it != _RespawnLM.end())
	{
		if (!isIsland())
		{
			mapToWorld(worldPos, (*it)->Pos);
			return;
		}
	}

	worldPos = NLMISC::CVector2f::Null;
}

//=========================================================================================================
void CGroupMap::addRespawnPoints(const CRespawnPointsMsg &rpm)
{
	// A reset stays pending until checkCoords applies it (when the map is shown): the points the EGS adds one by one
	// after sending the whole list must not cancel it
	if (rpm.NeedToReset)
	{
		_RespawnPosReseted = true;
		_RespawnPos.clear();
	}
	for (uint32 i = 0; i < rpm.RespawnPoints.size(); ++i)
		_RespawnPos.push_back(rpm.RespawnPoints[i]);
	// Ensure there is at least one respawn point
//	nlassert(!_RespawnPos.empty());

	// Choose the good map ! (select the first respawn point and check for first matching bounding box map
	if (_MapMode != MapMode_Death) return;
	if (_RespawnPos.empty()) return;

	CWorldSheet *pWS = dynamic_cast<CWorldSheet*>(SheetMngr.get(CSheetId("ryzom.world")));
	if (pWS == nullptr) return;

	CInterfaceManager *pIM = CInterfaceManager::getInstance();
	if (pIM == nullptr) return;

	NLMISC::CVector2f rpWorldPos(_RespawnPos[0].x * 0.001f, _RespawnPos[0].y * 0.001f);

	for (uint32 i = 0; i < pWS->Maps.size(); ++i)
	{
		SMap &rMap = pWS->Maps[i];
		if (rMap.ContinentName.empty()) continue;

		if ((rpWorldPos.x >= rMap.MinX) &&
			(rpWorldPos.x <= rMap.MaxX) &&
			(rpWorldPos.y >= rMap.MinY) &&
			(rpWorldPos.y <= rMap.MaxY))
		{
			setMap(rMap.Name);
			break;
		}
	}
}

//=========================================================================================================
void CGroupMap::serialConfig(NLMISC::IStream &f)
{
	sint ver = f.serialVersion(3);
	f.serial(_UserScale);
	if (ver == 0)
	{
		_UserScale = 1.f;
	}

	if (ver < 2)
	{
		// dummy read the old _Offset, and reset to 0.
		f.serial(_Offset);
		_WorldOffset.set(0.f, 0.f);
		_Offset.set(0.f, 0.f);
	}
	else
	{
		f.serial(_WorldOffset);
	}

	// Avoid bad saved WorldOffset
	if(f.isReading())
	{
		if(!isValidDouble(_WorldOffset.x) || !isValidDouble(_WorldOffset.y))
			_WorldOffset.set(0,0);
	}

	// In version 3 we do not read the _H anymore
	if (ver < 3)
	{
		f.serial(_H);
		// Yoyo: patch to avoid old "respawn map hid at second time" bug
		if (f.isReading())
			if (_H < 10)
				_H = 10;
	}
}

//=========================================================================================================
sint32 CGroupMap::getRespawnSelected() const
{
	CInterfaceManager *pIM = CInterfaceManager::getInstance();
	CCDBNodeLeaf *pNL = nullptr;
	if (_MapMode == MapMode_Death)
		pNL = NLGUI::CDBManager::getInstance()->getDbProp("UI:SAVE:RESPAWN_PT",false);
	else if (_MapMode == MapMode_SpawnSquad)
		pNL = NLGUI::CDBManager::getInstance()->getDbProp("UI:TEMP:OUTPOST:SQUAD_RESPAWN_PT",false);
	if (pNL != nullptr)
		return pNL->getValue32();
	return 0;
}

//=========================================================================================================
void CGroupMap::setRespawnSelected(sint32 nSpawnPointIndex)
{
	if (_RespawnPos.empty()) return;
	if (nSpawnPointIndex < 0) return;
	if ((uint32)nSpawnPointIndex >= _RespawnPos.size()) return;
	CInterfaceManager *pIM = CInterfaceManager::getInstance();
	CCDBNodeLeaf *pNL = nullptr;
	if (_MapMode == MapMode_Death)
		pNL = NLGUI::CDBManager::getInstance()->getDbProp("UI:SAVE:RESPAWN_PT",false);
	else if (_MapMode == MapMode_SpawnSquad)
		pNL = NLGUI::CDBManager::getInstance()->getDbProp("UI:TEMP:OUTPOST:SQUAD_RESPAWN_PT",false);
	if (pNL != nullptr)
		pNL->setValue32(nSpawnPointIndex);
	_RespawnSelected = nSpawnPointIndex;
	_RespawnPosReseted = false;
}


//=========================================================================================================
SMap *CGroupMap::getParentMap(SMap *map)
{
	if (map == nullptr) return nullptr;

	for (uint32 i = 0; i < _WorldSheet->Maps.size(); ++i)
	{
		bool bFound = false;
		SMap *pM = &_WorldSheet->Maps[i];
		for (uint32 j = 0; j < pM->Children.size(); ++j)
		{
			if (pM->Children[j].Name == map->Name)
			{
				bFound = true;
				break;
			}
		}
		if (bFound)
			return pM;
	}
	return nullptr;
}

//=========================================================================================================
std::string CGroupMap::getContinentName() const
{
	if (_CurMap == nullptr) return "";

	return toLowerAscii(_CurMap->ContinentName);
}

//=========================================================================================================
std::string CGroupMap::getMapTexture() const
{
	return toLowerAscii(_MapTexture);
}

//=========================================================================================================
int CGroupMap::luaReload(CLuaState &ls)
{
	CLuaIHM::checkArgCount(ls, "reload", 0);
	reload();
	return 0;
}

//=========================================================================================================
int CGroupMap::luaIsIsland(CLuaState &ls)
{
	CLuaIHM::checkArgCount(ls, "isIsland", 0);
	ls.push(_IsIsland);
	return 1;
}


/////////////////////
// ACTION HANDLERS //
/////////////////////

//=========================================================================================================
void CGroupMap::updateClosestLandMarkMenu(const std::string &menu, const NLMISC::CVector2f &pos) const
{
	static uint nbShowLandmarks = 5;
	static uint nbShowLandmarksMax = 5;

	const CGroupMenu *pMenu = dynamic_cast<CGroupMenu *>(CWidgetManager::getInstance()->getElementFromId(menu));
	if (!pMenu) return;

	CGroupSubMenu *rootMenu = pMenu->getRootMenu();
	if (!rootMenu) return;

	// remove previous markers from menu
	for(uint i = 0; i < nbShowLandmarksMax; ++i)
	{
		std::string lineId = toString("%s:lmcosest%d", menu.c_str(), i);
		sint index = rootMenu->getLineFromId(lineId);
		if (index < 0) break;
		rootMenu->removeLine(index);
	}

	// no continent selected (ie world map view)
	if (!_CurContinent) return;

	// sort landmarks, keep indices
	typedef std::pair<uint, float> TSortedDistPair;
	std::vector<TSortedDistPair> sortedIndices;
	for(uint i = 0; i < _CurContinent->UserLandMarks.size(); ++i)
	{
		float dist = distsqr(pos, _CurContinent->UserLandMarks[i].Pos);
		if (sortedIndices.empty())
		{
			sortedIndices.push_back(TSortedDistPair(i, dist));
		}
		else
		{
			bool found = false;
			for(uint j = 0; j< sortedIndices.size(); j++)
			{
				if (dist < sortedIndices[j].second)
				{
					sortedIndices.insert(sortedIndices.begin() + j, TSortedDistPair(i, dist));
					found = true;
					if (sortedIndices.size() > nbShowLandmarks)
					{
						sortedIndices.pop_back();
					}
					break;
				}
			}

			if (!found && sortedIndices.size() < nbShowLandmarks)
			{
				sortedIndices.push_back(TSortedDistPair(i, dist));
			}
		}
	}

	// add landmarks to menu
	uint lineIndex = rootMenu->getNumLines();
	for(uint i = 0; i< sortedIndices.size(); ++i)
	{
		uint32 index = sortedIndices[i].first;
		ucstring name = ucstring(toString("%.2fm ", sqrt(sortedIndices[i].second))) + _CurContinent->UserLandMarks[index].Title;
		std::string lineId = toString("%s:lmcosest%d", menu.c_str(), i);
		std::string ahParams = toString("type=user|map=%s|index=%d", _Id.c_str(), index);

		CViewTextMenu* vt = rootMenu->addLine(std::string(), "map_landmark_by_index", ahParams, lineId.c_str(), "", "", false, false, false);
		if (!vt) break;

		vt->setSingleLineTextFormatTaged(name.toUtf8());
		// TODO: should calculate from mouse pos and client width
		vt->setLineMaxW(800);

		CLandMarkOptions options = getUserLandMarkOptions(index);

		typedef std::pair<std::string, std::string> TTmplParams;
		std::vector<TTmplParams> vparams;
		vparams.push_back(TTmplParams("id", toString("lmicon%d", i)));
		vparams.push_back(TTmplParams("sizeref", ""));
		vparams.push_back(TTmplParams("icon_texture", options.LandMarkTexNormal));
		vparams.push_back(TTmplParams("icon_color", options.ColorNormal.toString()));

		CInterfaceGroup *pUGLeft = CWidgetManager::getInstance()->getParser()->createGroupInstance("landmark_row_icon", lineId, vparams);
		if (pUGLeft)
			rootMenu->setUserGroupLeft(lineIndex, pUGLeft, true);

		rootMenu->setRightClickHandler(lineIndex, "map_landmark_by_index");
		rootMenu->setRightClickHandlerParam(lineIndex, toString("%s|menu=%s_base", ahParams.c_str(), options.LandMarkMenu.c_str()));
		lineIndex++;
	}
}

//=========================================================================================================
// remap caller with landmark using index/type and call popup menu or set compass target if no menu is set
class CAHMapLandmarkByIndex : public IActionHandler
{
	virtual void execute (CCtrlBase* pCaller, const string &params ) NL_OVERRIDE
	{
		const std::string mapName = getParam(params, "map");
		const std::string lmType = getParam(params, "type");
		const std::string menuId = getParam(params, "menu");
		uint index;
		if (!fromString(getParam(params, "index"), index)) return;

		CGroupMap *map = dynamic_cast<CGroupMap *>(CWidgetManager::getInstance()->getElementFromId(mapName));
		if (!map) return;

		// remap caller to landmark from menu row
		CCtrlButton* pButton = map->getLandmarkCtrl(lmType, index);
		if (!pButton) return;

		if (menuId.empty())
			map->targetLandmark(pButton);
		else
			CAHManager::getInstance()->runActionHandler("active_menu", pButton, toString("pushmodal=true|popmodal=false|menu=%s", menuId.c_str()));
	}
};
REGISTER_ACTION_HANDLER(CAHMapLandmarkByIndex, "map_landmark_by_index");

//=========================================================================================================
// Set landmark filter
class CAHLandMarkFilter : public IActionHandler
{
	virtual void execute (CCtrlBase * /* pCaller */, const string &params ) NL_OVERRIDE
	{
		string id = getParam(params, "map");

		CGroupMap* map = dynamic_cast<CGroupMap*>(CWidgetManager::getInstance()->getElementFromId(id));
		if (!map) return;

		string text = getParam(params, "text");
		if (text.empty() && params.find("text=") == std::string::npos)
		{
			string group = getParam(params, "group");
			CGroupEditBox* eb = dynamic_cast<CGroupEditBox*>(CWidgetManager::getInstance()->getElementFromId(group));
			if (!eb) return;

			text = eb->getInputString();
		}

		map->setLandmarkFilter(text);
	}
};
REGISTER_ACTION_HANDLER(CAHLandMarkFilter, "land_mark_filter");

//=========================================================================================================
// Landmark selected from result list
class CAHLandMarkResultSelected : public IActionHandler
{
	virtual void execute (CCtrlBase * /* pCaller */, const string &params) NL_OVERRIDE
	{
		string id = getParam(params, "map");
		CGroupMap* map = dynamic_cast<CGroupMap*>(CWidgetManager::getInstance()->getElementFromId(id));
		if (!map) return;

		sint index;
		string nr = getParam(params, "index");
		if (!fromString(nr, index)) return;

		map->targetLandmarkResult(index);
	}
};
REGISTER_ACTION_HANDLER(CAHLandMarkResultSelected, "land_mark_result_selected");

//=========================================================================================================
// A land mark button has been pushed
class CAHLandMarkSelected : public IActionHandler
{
	virtual void execute (CCtrlBase *pCaller, const string &/* params */) NL_OVERRIDE
	{
		CCtrlButton *button = dynamic_cast<CCtrlButton *>(pCaller);
		if (!button) return;
		// Select the landmark as the current target
		CGroupMap *map = dynamic_cast<CGroupMap *>(button->getParent());
		if (!map) return;
		map->targetLandmark(button);
	}
};
REGISTER_ACTION_HANDLER(CAHLandMarkSelected, "land_mark_selected");

//=========================================================================================================
// Remove a user landmark
class CAHRemoveUserLandMark : public IActionHandler
{
	virtual void execute (CCtrlBase *pCaller, const string &/* params */) NL_OVERRIDE
	{
		CCtrlButton *button = dynamic_cast<CCtrlButton *>(pCaller);
		if (!button) return;
		CGroupMap *map = dynamic_cast<CGroupMap *>(button->getParent());
		if (!map) return;
		map->removeUserLandMark(button);
		// close the rename window & create window
		closeLandMarkNameDialog();
		LastSelectedLandMark = nullptr;
	}
};
REGISTER_ACTION_HANDLER(CAHRemoveUserLandMark, "remove_user_landmark");

//=========================================================================================================
// Rename a user land mark
class CAHRenameUserLandMark : public IActionHandler
{
	virtual void execute (CCtrlBase *pCaller, const string &/* params */) NL_OVERRIDE
	{
		LastSelectedLandMark = dynamic_cast<CCtrlButton *>(pCaller);
		if (!LastSelectedLandMark) return;

		popupLandMarkNameDialog();
	}
};
REGISTER_ACTION_HANDLER(CAHRenameUserLandMark, "rename_user_landmark");


//=========================================================================================================
// Validate user landmark name
class CAHValidateUserLandMarkName : public IActionHandler
{
	virtual void execute (CCtrlBase * /* pCaller */, const string &/* params */) NL_OVERRIDE
	{
		CInterfaceManager *im = CInterfaceManager::getInstance();
		CInterfaceGroup *ig = dynamic_cast<CInterfaceGroup *>(CWidgetManager::getInstance()->getElementFromId(WIN_LANDMARK_NAME));
		if (!ig) return;
		CGroupEditBox *eb = dynamic_cast<CGroupEditBox *>(ig->getGroup("eb"));
		if (!eb) return;
		ig->setActive(false);

		CGroupContainer *gc = dynamic_cast<CGroupContainer *>(CWidgetManager::getInstance()->getElementFromId(WIN_LANDMARK_NAME));
		if (!gc) return;
		// Retrieve ComboBox to get the position(ordered landmark type) of the selected item
		CDBGroupComboBox *cb = dynamic_cast<CDBGroupComboBox *>(gc->getGroup("landmarktypes"));

		CUserLandMark::EUserLandMarkType landMarkType = CUserLandMark::Misc;
		sint8 nLandMarkType = cb->getTextId( CDBManager::getInstance()->getDbProp( "UI:TEMP:LANDMARKTYPE" )->getValue8());
		if (nLandMarkType>=0 && nLandMarkType<=CUserLandMark::UserLandMarkTypeCount)
		{
			landMarkType = (CUserLandMark::EUserLandMarkType)nLandMarkType;
		}

		if (LastSelectedLandMark)
		{
			CGroupMap *map = dynamic_cast<CGroupMap *>(LastSelectedLandMark->getParent());
			if (!map) return;
			// update existing landmark
			map->updateUserLandMark(LastSelectedLandMark, ucstring::makeFromUtf8(eb->getInputString()), landMarkType);
		}
		else
		{
			// create a new landmark
			if (!LastClickedMap) return;
			if( UseUserPositionForLandMark )
			{
				LastClickedMap->addUserLandMark(LastClickedMap->getPlayerPos(), ucstring::makeFromUtf8(eb->getInputString()), landMarkType);
			}
			else
			{
				LastClickedMap->addUserLandMark(LastClickedMap->getRightClickLastPos(), ucstring::makeFromUtf8(eb->getInputString()), landMarkType);
			}
			LastClickedMap->invalidateCoords();
		}
	}
};
REGISTER_ACTION_HANDLER(CAHValidateUserLandMarkName, "validate_user_landmark_name");

//=========================================================================================================
void createUserLandMark(CCtrlBase * /* pCaller */, const string &/* params */)
{
	CInterfaceManager *im = CInterfaceManager::getInstance();
	// pop the rename dialog
	LastClickedMap = dynamic_cast<CGroupMap *>(CWidgetManager::getInstance()->getCtrlLaunchingModal());
	// the handler only makes sense from the menu of a map: there is no map when something else runs it
	if (!LastClickedMap || LastClickedMap->isInDeathMode()) return;
	LastSelectedLandMark = nullptr;
	popupLandMarkNameDialog();
}

// create a new landmark after giving its name
class CAHCreateUserLandMark : public IActionHandler
{
	virtual void execute (CCtrlBase *pCaller, const string &params) NL_OVERRIDE
	{
		UseUserPositionForLandMark = false;
		createUserLandMark(pCaller,params);
	}
};
REGISTER_ACTION_HANDLER(CAHCreateUserLandMark, "create_user_landmark");

// create a new landmark at user position after giving its name
class CAHCreateUserLandMarkAtUserPos: public IActionHandler
{
	virtual void execute (CCtrlBase *pCaller, const string &params) NL_OVERRIDE
	{
		UseUserPositionForLandMark = true;
		createUserLandMark(pCaller,params);
	}
};
REGISTER_ACTION_HANDLER(CAHCreateUserLandMarkAtUserPos, "create_user_landmark_at_user_pos");


//=========================================================================================================
// zoom in the map
class CAHMapZoomIn : public IActionHandler
{
	virtual void execute (CCtrlBase * /* pCaller */, const string &params) NL_OVERRIDE
	{
		std::string map = getParam(params, "map");
		CInterfaceManager *im = CInterfaceManager::getInstance();
		CGroupMap *gm = dynamic_cast<CGroupMap *>(CWidgetManager::getInstance()->getElementFromId(map));
		if (!gm) return;
		NLMISC::CVector2f center;
		gm->windowToMap(center, gm->getWReal() / 2, gm->getHReal() / 2);
		gm->setScale(gm->getScale() * 1.3f, center);
	}
};
REGISTER_ACTION_HANDLER(CAHMapZoomIn, "map_zoom_in");

//=========================================================================================================
// zoom out the map
class CAHMapZoomOut : public IActionHandler
{
	virtual void execute (CCtrlBase * /* pCaller */, const string &params) NL_OVERRIDE
	{
		std::string map = getParam(params, "map");
		CInterfaceManager *im = CInterfaceManager::getInstance();
		CGroupMap *gm = dynamic_cast<CGroupMap *>(CWidgetManager::getInstance()->getElementFromId(map));
		if (!gm) return;
		NLMISC::CVector2f center;
		gm->windowToMap(center, gm->getWReal() / 2, gm->getHReal() / 2);
		gm->setScale(gm->getScale() * 0.7f, center);
	}
};
REGISTER_ACTION_HANDLER(CAHMapZoomOut, "map_zoom_out");

//=========================================================================================================
// center map on the player
class CAHMapCenter : public IActionHandler
{
	virtual void execute (CCtrlBase * /* pCaller */, const string &params) NL_OVERRIDE
	{
		std::string map = getParam(params, "map");
		CInterfaceManager *im = CInterfaceManager::getInstance();
		CGroupMap *gm = dynamic_cast<CGroupMap *>(CWidgetManager::getInstance()->getElementFromId(map));
		if (!gm) return;
		gm->centerOnPlayer();
	}
};
REGISTER_ACTION_HANDLER(CAHMapCenter, "map_center");

//=========================================================================================================
// return to the parent map
class CAHMapBack : public IActionHandler
{
	virtual void execute (CCtrlBase * /* pCaller */, const string &params) NL_OVERRIDE
	{
		std::string map = getParam(params, "map");
		CInterfaceManager *im = CInterfaceManager::getInstance();
		CGroupMap *pGM = dynamic_cast<CGroupMap *>(CWidgetManager::getInstance()->getElementFromId(map));
		if (pGM == nullptr) return;
		SMap *pMap = pGM->getParentMap(pGM->getCurMap());
		if (pMap != nullptr)
			pGM->setMap(pMap->Name);
	}
};
REGISTER_ACTION_HANDLER(CAHMapBack, "map_back");

//=========================================================================================================
// valid the respawn location selected
class CAHRespawnMapValid : public IActionHandler
{
	virtual void execute (CCtrlBase * /* pCaller */, const string &params) NL_OVERRIDE
	{
		std::string map = getParam(params, "map");
		CInterfaceManager *im = CInterfaceManager::getInstance();
		CGroupMap *gm = dynamic_cast<CGroupMap *>(CWidgetManager::getInstance()->getElementFromId(map));
		if (!gm) return;
		if (gm->getRespawnSelected() == -1) return;

		CBitMemStream out;
		const string msgName = "DEATH:ASK_RESPAWN";
		if (!GenericMsgHeaderMngr.pushNameToStream(msgName, out))
		{
			nlwarning ("don't know message name %s", msgName.c_str());
		}
		else
		{
			uint16 respawnIndex = (uint16)gm->getRespawnSelected();
			out.serial(respawnIndex);
			NetMngr.push(out);
			//nlinfo("impulseCallBack : %s %d sent", msgName.c_str(), respawnIndex);
		}
		/*
			Yoyo: NO!!! don't do this!! leave the DB Player MBEHAV Mode drive this (laggy but correct)....
			Else Errors arise if the client MBEHAV Mode never reset to Normal==1 (for any lag reason)
			The following scenario else could cause a bug:
				- the player is dead, the respawn map is activated
				- the player click "respawn"
				- in the buggy version we close the window immediatly (no lag)
				- the server receive the ASK respawn, resapwn the player, and change the mode to NORMAL==1
				- the server decide that the PLAYER DIES AUTOMATICALLY in the same server tick (gingo in town for instance! :)  )
					NB: even if the DIE arise in following frame, lag and packet loss etc... can still cause problems
				- the server then reset the mode to DEATH
				- the client never receive the change Mode: 0-->1-->0 (always 0), hence the window is not reopened
				- the user cannot reswpan....
			Instead, I chose to hide the timer text in map.xml
		*/
		/*sint64 val = NLGUI::CDBManager::getInstance()->getDbProp("UI:VARIABLES:CURRENT_SERVER_TICK")->getValue64();
		NLGUI::CDBManager::getInstance()->getDbProp("UI:VARIABLES:RESPAWN:END_DATE")->setValue64(val+10*10);
		NLGUI::CDBManager::getInstance()->getDbProp("UI:VARIABLES:OPEN_RESPAWN_AT_TIME")->setValue64(0);
		// must hide the window which contains this map, not the map itself!!
		CInterfaceGroup		*rootWindow= gm->getRootWindow();
		if(rootWindow)	rootWindow->setActive(false);
		*/
		NLGUI::CDBManager::getInstance()->getDbProp("UI:VARIABLES:RESPAWN:MSG_SENT")->setValue64(1);
	}
};
REGISTER_ACTION_HANDLER(CAHRespawnMapValid, "respawn_map_valid");


//=========================================================================================================
// right click on the map
class CAHWorldMapRightClick : public IActionHandler
{
	virtual void execute (CCtrlBase *pCaller, const string &params) NL_OVERRIDE
	{
		std::string map = getParam(params, "map");
		std::string menu = getParam(params, "menu");

		hideTeleportButtonsInPopupMenuIfNotEnoughPriv();

		CGroupMap *gm = dynamic_cast<CGroupMap *>(CWidgetManager::getInstance()->getElementFromId(map));
		if (!gm) return;

		if (gm->isIsland())
		{
			menu = "ui:interface:map_menu_island";
		}
		else
		{
			CAHManager::getInstance()->runActionHandler("active_menu", pCaller, "menu=ui:interface:map_menu_island");
		}

		CAHManager::getInstance()->runActionHandler("active_menu", pCaller, "menu=" + menu);
	}
};
REGISTER_ACTION_HANDLER(CAHWorldMapRightClick, "world_map_right_click")

//=========================================================================================================
// A land mark button has been pushed
class CAHLandMarkTeleport : public IActionHandler
{
	virtual void execute (CCtrlBase *pCaller, const string &/* params */) NL_OVERRIDE
	{
		CCtrlButton *button = dynamic_cast<CCtrlButton *>(pCaller);
		if (!button) return;
		// Select the landmark as the current target
		CGroupMap *map = dynamic_cast<CGroupMap *>(button->getParent());
		if (!map) return;
		NLMISC::CVector2f pos;
		map->getLandmarkPosition(button, pos);

		// Check if the pos is ok
		if(pos == NLMISC::CVector2f::Null) return;

		closeLandMarkNameDialog();
		// Remove the selection.
		UserEntity->selection(CLFECOMMON::INVALID_SLOT);
		// Remove the target.
		UserEntity->targetSlot(CLFECOMMON::INVALID_SLOT);

		nlinfo("LM teleport to %f,%f", pos.x, pos.y);
		ICommand::execute(toString("a Position %f,%f", pos.x, pos.y), *InfoLog);
	}
};
REGISTER_ACTION_HANDLER(CAHLandMarkTeleport, "land_mark_teleport");


//=========================================================================================================
// Teleport player to the given location
class CAHMapTeleport : public IActionHandler
{
	virtual void execute (CCtrlBase * /* pCaller */, const string &/* params */) NL_OVERRIDE
	{
		CInterfaceManager *im = CInterfaceManager::getInstance();
		CGroupMap   *clickedMap = dynamic_cast<CGroupMap *>(CWidgetManager::getInstance()->getCtrlLaunchingModal());
		// the handler only makes sense from the menu of a map: there is no map when something else runs it
		if (!clickedMap) return;
		closeLandMarkNameDialog();
		NLMISC::CVector2f pos = clickedMap->getRightClickLastPos();
		clickedMap->mapToWorld(pos, pos);
		// Remove the selection.
		UserEntity->selection(CLFECOMMON::INVALID_SLOT);
		// Remove the target.
		UserEntity->targetSlot(CLFECOMMON::INVALID_SLOT);

		nlinfo("teleport to %f,%f", pos.x, pos.y);
		ICommand::execute(toString("a Position %f,%f", pos.x, pos.y), *InfoLog);

	}
};
REGISTER_ACTION_HANDLER(CAHMapTeleport, "map_teleport");

//=========================================================================================================
// update LandMarks Colors
class CUpdateLandMarksColor : public IActionHandler{public:	virtual void execute (CCtrlBase * /* pCaller */, const string &/* Params */) NL_OVERRIDE
{
	CInterfaceManager *pIM = CInterfaceManager::getInstance();

	CUserLandMark::_LandMarksColor[CUserLandMark::Misc] = NLGUI::CDBManager::getInstance()->getDbProp("UI:SAVE:LANDMARK:COLORS:MISC")->getValueRGBA();
	CUserLandMark::_LandMarksColor[CUserLandMark::Tribe] = NLGUI::CDBManager::getInstance()->getDbProp("UI:SAVE:LANDMARK:COLORS:TRIBE")->getValueRGBA();
	CUserLandMark::_LandMarksColor[CUserLandMark::Bandit] = NLGUI::CDBManager::getInstance()->getDbProp("UI:SAVE:LANDMARK:COLORS:BANDIT")->getValueRGBA();
	CUserLandMark::_LandMarksColor[CUserLandMark::Citizen] = NLGUI::CDBManager::getInstance()->getDbProp("UI:SAVE:LANDMARK:COLORS:CITIZEN")->getValueRGBA();
	CUserLandMark::_LandMarksColor[CUserLandMark::Fauna] = NLGUI::CDBManager::getInstance()->getDbProp("UI:SAVE:LANDMARK:COLORS:FAUNA")->getValueRGBA();
	CUserLandMark::_LandMarksColor[CUserLandMark::FaunaExcel] = NLGUI::CDBManager::getInstance()->getDbProp("UI:SAVE:LANDMARK:COLORS:FAUNAEXCEL")->getValueRGBA();
	CUserLandMark::_LandMarksColor[CUserLandMark::FaunaSup] = NLGUI::CDBManager::getInstance()->getDbProp("UI:SAVE:LANDMARK:COLORS:FAUNASUP")->getValueRGBA();
	CUserLandMark::_LandMarksColor[CUserLandMark::Forage] = NLGUI::CDBManager::getInstance()->getDbProp("UI:SAVE:LANDMARK:COLORS:FORAGE")->getValueRGBA();
	CUserLandMark::_LandMarksColor[CUserLandMark::ForageExcel] = NLGUI::CDBManager::getInstance()->getDbProp("UI:SAVE:LANDMARK:COLORS:FORAGEEXCEL")->getValueRGBA();
	CUserLandMark::_LandMarksColor[CUserLandMark::ForageSup] = NLGUI::CDBManager::getInstance()->getDbProp("UI:SAVE:LANDMARK:COLORS:FORAGESUP")->getValueRGBA();
	CUserLandMark::_LandMarksColor[CUserLandMark::Sap] = NLGUI::CDBManager::getInstance()->getDbProp("UI:SAVE:LANDMARK:COLORS:SAP")->getValueRGBA();
	CUserLandMark::_LandMarksColor[CUserLandMark::Amber] = NLGUI::CDBManager::getInstance()->getDbProp("UI:SAVE:LANDMARK:COLORS:AMBER")->getValueRGBA();
	CUserLandMark::_LandMarksColor[CUserLandMark::Node] = NLGUI::CDBManager::getInstance()->getDbProp("UI:SAVE:LANDMARK:COLORS:NODE")->getValueRGBA();
	CUserLandMark::_LandMarksColor[CUserLandMark::Fiber] = NLGUI::CDBManager::getInstance()->getDbProp("UI:SAVE:LANDMARK:COLORS:FIBER")->getValueRGBA();
	CUserLandMark::_LandMarksColor[CUserLandMark::Bark] = NLGUI::CDBManager::getInstance()->getDbProp("UI:SAVE:LANDMARK:COLORS:BARK")->getValueRGBA();
	CUserLandMark::_LandMarksColor[CUserLandMark::Seed] = NLGUI::CDBManager::getInstance()->getDbProp("UI:SAVE:LANDMARK:COLORS:SEED")->getValueRGBA();
	CUserLandMark::_LandMarksColor[CUserLandMark::Shell] = NLGUI::CDBManager::getInstance()->getDbProp("UI:SAVE:LANDMARK:COLORS:SHELL")->getValueRGBA();
	CUserLandMark::_LandMarksColor[CUserLandMark::Resin] = NLGUI::CDBManager::getInstance()->getDbProp("UI:SAVE:LANDMARK:COLORS:RESIN")->getValueRGBA();
	CUserLandMark::_LandMarksColor[CUserLandMark::Wood] = NLGUI::CDBManager::getInstance()->getDbProp("UI:SAVE:LANDMARK:COLORS:WOOD")->getValueRGBA();
	CUserLandMark::_LandMarksColor[CUserLandMark::Oil] = NLGUI::CDBManager::getInstance()->getDbProp("UI:SAVE:LANDMARK:COLORS:OIL")->getValueRGBA();
	CUserLandMark::_LandMarksColor[CUserLandMark::Mission] = NLGUI::CDBManager::getInstance()->getDbProp("UI:SAVE:LANDMARK:COLORS:MISSION")->getValueRGBA();
	CUserLandMark::_LandMarksColor[CUserLandMark::Food] = NLGUI::CDBManager::getInstance()->getDbProp("UI:SAVE:LANDMARK:COLORS:FOOD")->getValueRGBA();
	CUserLandMark::_LandMarksColor[CUserLandMark::Construction] = NLGUI::CDBManager::getInstance()->getDbProp("UI:SAVE:LANDMARK:COLORS:CONSTRUCTION")->getValueRGBA();
	CUserLandMark::_LandMarksColor[CUserLandMark::Goo] = NLGUI::CDBManager::getInstance()->getDbProp("UI:SAVE:LANDMARK:COLORS:GOO")->getValueRGBA();
	CUserLandMark::_LandMarksColor[CUserLandMark::Insect] = NLGUI::CDBManager::getInstance()->getDbProp("UI:SAVE:LANDMARK:COLORS:INSECT")->getValueRGBA();
	CUserLandMark::_LandMarksColor[CUserLandMark::Kitin] = NLGUI::CDBManager::getInstance()->getDbProp("UI:SAVE:LANDMARK:COLORS:KITIN")->getValueRGBA();
	CUserLandMark::_LandMarksColor[CUserLandMark::Nocive] = NLGUI::CDBManager::getInstance()->getDbProp("UI:SAVE:LANDMARK:COLORS:NOCIVE")->getValueRGBA();
	CUserLandMark::_LandMarksColor[CUserLandMark::Preservative] = NLGUI::CDBManager::getInstance()->getDbProp("UI:SAVE:LANDMARK:COLORS:PRESERVATIVE")->getValueRGBA();
	CUserLandMark::_LandMarksColor[CUserLandMark::Passage] = NLGUI::CDBManager::getInstance()->getDbProp("UI:SAVE:LANDMARK:COLORS:PASSAGE")->getValueRGBA();
	CUserLandMark::_LandMarksColor[CUserLandMark::Teleporter] = NLGUI::CDBManager::getInstance()->getDbProp("UI:SAVE:LANDMARK:COLORS:TELEPORTER")->getValueRGBA();



	CGroupMap *pGM = dynamic_cast<CGroupMap *>(CWidgetManager::getInstance()->getElementFromId("ui:interface:map:content:map_content:actual_map"));
	if (pGM == nullptr) return;
	pGM->updateUserLandMarks();

}};
REGISTER_ACTION_HANDLER (CUpdateLandMarksColor, "update_landmarks_color");


////////////////////
// DEBUG COMMANDS //
////////////////////


#if !FINAL_VERSION

NLMISC_COMMAND( testMapHome, "Debug : test display of home on map", "" )
{
	if (!args.empty()) return false;
	CInterfaceManager *im = CInterfaceManager::getInstance();
	NLGUI::CDBManager::getInstance()->getDbProp(COMPASS_DB_PATH ":HOME_POINT")->setValue64((((sint64) 4787 * 1000) << 32 )| (sint64) (uint32) ((sint64) -3661 * 1000));
	return true;
}
/*
NLMISC_COMMAND( testMapRespawn, "Debug : test display of respawn point on map", "" )
{
	if (!args.empty()) return false;
	CInterfaceManager *im = CInterfaceManager::getInstance();
	NLGUI::CDBManager::getInstance()->getDbProp(COMPASS_DB_PATH ":BIND_POINT")->setValue64((((sint64) 4687 * 1000) << 32 )| (sint64) (uint32) ((sint64) -3561 * 1000));
	return true;
}
*/
NLMISC_COMMAND( testRespawn, "Debug : test respawn map", "" )
{
	if (!args.empty()) return false;

	CRespawnPointsMsg rpm;
	rpm.NeedToReset = true;
	rpm.RespawnPoints.push_back(CRespawnPointsMsg::SRespawnPoint(4150*1000,-4350*1000));
	rpm.RespawnPoints.push_back(CRespawnPointsMsg::SRespawnPoint(4640*1000,-4320*1000));
	rpm.RespawnPoints.push_back(CRespawnPointsMsg::SRespawnPoint(4100*1000,-4120*1000));
	rpm.RespawnPoints.push_back(CRespawnPointsMsg::SRespawnPoint(4050*1000,-4200*1000));
	rpm.RespawnPoints.push_back(CRespawnPointsMsg::SRespawnPoint(4200*1000,-4150*1000));
	CInterfaceManager *pIM = CInterfaceManager::getInstance();
	CGroupMap *pMap = dynamic_cast<CGroupMap*>(CWidgetManager::getInstance()->getElementFromId("ui:interface:respawn_map:content:map_content:actual_map"));
	if (pMap == NULL)
	{
		nlwarning("problem cannot find ui:interface:respawn_map:content:map_content:actual_map");
		return false;
	}
	pMap->addRespawnPoints(rpm);


	pMap = dynamic_cast<CGroupMap*>(CWidgetManager::getInstance()->getElementFromId("ui:interface:map:content:map_content:actual_map"));
	if (pMap == NULL)
	{
		nlwarning("problem cannot find ui:interface:map:content:map_content:actual_map");
		return false;
	}
	pMap->addRespawnPoints(rpm);

/*
	CInterfaceManager *im = CInterfaceManager::getInstance();
	NLGUI::CDBManager::getInstance()->getDbProp(COMPASS_DB_PATH ":BIND_POINT")->setValue64((((sint64) 4687 * 1000) << 32 )| (sint64) (uint32) ((sint64) -3561 * 1000));
*/
	return true;
}

NLMISC_COMMAND( setMap, "Debug : test respawn map", "" )
{
	if (args.size() != 1) return false;

	CInterfaceManager *pIM = CInterfaceManager::getInstance();
	CGroupMap *pMap = dynamic_cast<CGroupMap*>(CWidgetManager::getInstance()->getElementFromId("ui:interface:map:content:map_content:actual_map"));
	if (pMap != NULL)
		pMap->setMap(args[0]);

	return true;
}

#endif

