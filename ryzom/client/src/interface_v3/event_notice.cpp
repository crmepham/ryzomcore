// Ryzom - MMORPG Framework <http://dev.ryzom.com/projects/ryzom/>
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

#include "event_notice.h"
#include "event_notice_math.h"

#include "group_compas.h"
#include "group_map.h"
#include "view_radar.h"

#include "nel/gui/action_handler.h"
#include "nel/gui/ctrl_button.h"
#include "nel/gui/db_manager.h"
#include "nel/gui/group_container.h"
#include "nel/gui/view_renderer.h"
#include "nel/gui/view_text.h"
#include "nel/gui/widget_manager.h"
#include "nel/misc/xml_auto_ptr.h"

#include "../client_sheets/world_sheet.h"
#include "../continent.h"
#include "../continent_manager.h"
#include "../entities.h"
#include "../sheet_manager.h"
#include "../spires_window.h"
#include "../string_manager_client.h"

#include "game_share/spire_defs.h"

using namespace std;
using namespace NLMISC;
using namespace NLGUI;
using STRING_MANAGER::CStringManagerClient;

#ifdef DEBUG_NEW
#define new DEBUG_NEW
#endif

extern NL3D::UCamera MainCam;
extern CContinentManager ContinentMngr;

NLMISC_REGISTER_OBJECT(CViewBase, CGroupEventNoticeRow, std::string, "event_notice_row");
NLMISC_REGISTER_OBJECT(CViewBase, CGroupEventNoticeMarkers, std::string, "event_notice_markers");

namespace
{

const TTime ReadPeriod = 500;
const TTime NoAnnounceTime = 15000;	// the events already there when the character comes in are not news
const TTime PopTime = 1000;
const TTime AnnounceTime = 5000;
const float PopGrowth = 0.35f;
const float ShowMapScale = 3.f;	// of the map opened on a place, 1 = all of it
const sint32 AnnounceMargin = 8;	// the frame of the window takes some of its width

CCDBNodeLeaf *dbLeaf(const string &path)
{
	return NLGUI::CDBManager::getInstance()->getDbProp(path, false);
}

bool optionOn(const char *path)
{
	CCDBNodeLeaf *leaf = dbLeaf(path);
	return leaf == nullptr || leaf->getValueBool();
}

CWorldSheet *worldSheet()
{
	return dynamic_cast<CWorldSheet *>(SheetMngr.get(CSheetId("ryzom.world")));
}

// smallest (largest: false) or largest continent map holding the position, or of a given continent
const SMap *findMap(const CVector2f &pos, const string &continent, bool largest)
{
	CWorldSheet *ws = worldSheet();
	if (ws == nullptr)
		return nullptr;
	const SMap *best = nullptr;
	float bestArea = 0.f;
	for (uint i = 0; i < ws->Maps.size(); ++i)
	{
		const SMap &map = ws->Maps[i];
		if (map.ContinentName.empty() || map.Name == "world")
			continue;
		if (!continent.empty() && map.ContinentName != continent)
			continue;
		const float minX = std::min(map.MinX, map.MaxX), maxX = std::max(map.MinX, map.MaxX);
		const float minY = std::min(map.MinY, map.MaxY), maxY = std::max(map.MinY, map.MaxY);
		if (pos.x < minX || pos.x > maxX || pos.y < minY || pos.y > maxY)
			continue;
		const float area = (maxX - minX) * (maxY - minY);
		if (best == nullptr || (largest ? area > bestArea : area < bestArea))
		{
			best = &map;
			bestArea = area;
		}
	}
	return best;
}

// name of the smallest region holding the position, else of the nearest one
string regionName(const string &continent, const CVector2f &pos)
{
	CContinent *cont = continent.empty() ? nullptr : ContinentMngr.get(continent);
	if (cont == nullptr)
		return string();
	const CContLandMark *inside = nullptr, *nearest = nullptr;
	float insideArea = 0.f, nearestDist = 0.f;
	for (uint i = 0; i < cont->ContLandMarks.size(); ++i)
	{
		const CContLandMark &lm = cont->ContLandMarks[i];
		if (lm.Type != CContLandMark::Region)
			continue;
		const float dist = (lm.Pos - pos).sqrnorm();
		if (nearest == nullptr || dist < nearestDist)
		{
			nearest = &lm;
			nearestDist = dist;
		}
		if (lm.Zone.VPoints.empty() || !lm.Zone.contains(CVector(pos.x, pos.y, 0.f)))
			continue;
		CVector zmin = lm.Zone.VPoints[0], zmax = zmin;
		for (uint p = 1; p < lm.Zone.VPoints.size(); ++p)
		{
			zmin.minof(zmin, lm.Zone.VPoints[p]);
			zmax.maxof(zmax, lm.Zone.VPoints[p]);
		}
		const float area = (zmax.x - zmin.x) * (zmax.y - zmin.y);
		if (inside == nullptr || area < insideArea)
		{
			inside = &lm;
			insideArea = area;
		}
	}
	const CContLandMark *lm = inside != nullptr ? inside : nearest;
	if (lm == nullptr)
		return string();
	return CStringManagerClient::getPlaceLocalizedName(lm->TitleTextID);
}

string timedText(const char *key, sint32 seconds)
{
	string text = CI18N::get(key);
	// no seconds in the last minute, as in the row
	strFindReplace(text, "%time", seconds < 60 ? EventNoticeMath::shortTimeText(seconds) : caravanTimeText(seconds));
	return text;
}

void describe(CEventNotice &notice)
{
	const bool started = notice.SecondsToStart <= 0;
	string name, state;
	string place = notice.HasPos ? regionName(notice.Continent, notice.Pos) : string();
	string announcePlace = place;

	switch (notice.Type)
	{
	case CEventNotice::Caravan:
		notice.Icon = "caravan_map_camp.tga";
		name = CI18N::get("uiEventCaravanName");
		state = started ? timedText("uiEventCaravanCamp", notice.SecondsToEnd) : timedText("uiEventCaravanComing", notice.SecondsToStart);
		break;
	case CEventNotice::OutpostWar:
		notice.Icon = "pvp_duel.tga";
		name = CI18N::get("uiEventOutpostName");
		state = started ? timedText("uiEventOutpostRunning", notice.SecondsToEnd) : timedText("uiEventOutpostSoon", notice.SecondsToStart);
		if (notice.Sheet != 0)
		{
			const string outpost = CStringManagerClient::getOutpostLocalizedName(CSheetId(notice.Sheet));
			if (!outpost.empty())
			{
				announcePlace = outpost;
				place = place.empty() ? outpost : outpost + ", " + place;
			}
		}
		break;
	case CEventNotice::SpireRaised:
	case CEventNotice::SpireTakeover:
	{
		const bool kami = (notice.Sheet >> 8) == SpireSideKami;
		const string spire = CSpires::title((notice.Sheet & 0xff) - 1);
		notice.Icon = kami ? "event_spire_kami.tga" : "event_spire_karavan.tga";
		if (!spire.empty())
			announcePlace = place = spire;
		if (notice.Type == CEventNotice::SpireRaised)
		{
			name = CI18N::get("uiEventSpireRaised");
			state = CI18N::get(kami ? "uiSpiresStateKami" : "uiSpiresStateKaravan");
		}
		else
		{
			name = CI18N::get(kami ? "uiSpiresBarKami" : "uiSpiresBarKaravan");
			state = timedText("uiEventSpireTakeover", std::max(notice.SecondsToStart, (sint32)0));
		}
		break;
	}
	default:
		notice.Icon = "ico_over_kitin.tga";
		name = CI18N::get("uiEventKitinName");
		state = started ? timedText("uiEventKitinRunning", notice.SecondsToEnd) : timedText("uiEventKitinSoon", notice.SecondsToStart);
		break;
	}

	const bool ownPlace = notice.Type == CEventNotice::OutpostWar || notice.Type == CEventNotice::SpireRaised || notice.Type == CEventNotice::SpireTakeover;
	notice.Title = ownPlace && !announcePlace.empty() ? announcePlace : name;
	notice.Announce = name;
	if (!announcePlace.empty())
	{
		notice.Announce = CI18N::get("uiEventAnnounce");
		strFindReplace(notice.Announce, "%name", name);
		strFindReplace(notice.Announce, "%place", announcePlace);
	}

	notice.Info = name;
	if (!place.empty())
		notice.Info += "\n" + place;
	notice.Info += "\n" + state;
	notice.Tooltip = notice.Info;
	if (notice.HasPos)
		notice.Tooltip += "\n" + CI18N::get("uiEventShowOnMap");
}

CCtrlButton *createButton(CInterfaceGroup *parent, uint slot, sint8 renderLayer)
{
	CCtrlButton *button = new CCtrlButton(CViewBase::TCtorParam());
	button->setId(parent->getId() + toString(":e%u", slot));
	button->setParent(parent);
	button->setParentPos(parent);
	button->setParentPosRef(Hotspot_BL);
	button->setPosRef(Hotspot_BL);
	button->setType(CCtrlBaseButton::PushButton);
	button->setScale(true);
	button->setModulateGlobalColorAll(false);
	button->setRenderLayer(renderLayer);
	button->setActionOnLeftClick("event_notice_show");
	button->setActive(false);
	parent->addCtrl(button);
	return button;
}

// show the icon of a notice in a button, its longer side of the given length, centred on (cx, cy) in the parent
void showIcon(CCtrlButton *button, const CEventNotice &notice, float size, sint32 cx, sint32 cy)
{
	CViewRenderer &rVR = *CViewRenderer::getInstance();
	CViewRenderer::CTextureId id;
	id.setTexture(notice.Icon.c_str());
	sint32 tw = 0, th = 0;
	rVR.getTextureSizeFromId(id, tw, th);
	if (tw <= 0 || th <= 0)
		tw = th = 1;
	// the picture of the kitin has a wide empty border
	if (notice.Type == CEventNotice::KitinInvasion)
		size *= 1.25f;
	const float scale = size / (float)std::max(tw, th);
	const sint32 w = (sint32)floorf(tw * scale + 0.5f);
	const sint32 h = (sint32)floorf(th * scale + 0.5f);

	button->setTexture(notice.Icon);
	button->setTexturePushed(notice.Icon);
	button->setParamsOnLeftClick(toString("%u", notice.Slot));
	string tooltip;
	button->getContextHelp(tooltip);
	if (tooltip != notice.Tooltip)
		button->setDefaultContextHelp(notice.Tooltip);
	button->setActive(true);
	button->setW(w);
	button->setH(h);
	button->setX(cx - w / 2);
	button->setY(cy - h / 2);
	button->updateCoords();
}

bool soonerNotice(const CEventNotice &a, const CEventNotice &b)
{
	return a.SecondsToStart < b.SecondsToStart || (a.SecondsToStart == b.SecondsToStart && a.Slot < b.Slot);
}

string xmlString(xmlNodePtr cur, const char *name, const string &def)
{
	CXMLAutoPtr prop((const char *)xmlGetProp(cur, (const xmlChar *)name));
	return prop ? string((const char *)prop) : def;
}

template <class T>
void xmlValue(xmlNodePtr cur, const char *name, T &value)
{
	CXMLAutoPtr prop((const char *)xmlGetProp(cur, (const xmlChar *)name));
	if (prop)
		fromString((const char *)prop, value);
}

void xmlColor(xmlNodePtr cur, const char *name, CRGBA &color)
{
	CXMLAutoPtr prop((const char *)xmlGetProp(cur, (const xmlChar *)name));
	if (prop)
		color = CViewBase::convertColor((const char *)prop);
}

} // namespace

// ***************************************************************************
CEventNoticeReader &CEventNoticeReader::getInstance()
{
	static CEventNoticeReader instance;
	return instance;
}

// ***************************************************************************
void CEventNoticeReader::update()
{
	const TTime now = CTime::getLocalTime();
	if (_LastUpdate != 0 && now - _LastUpdate < ReadPeriod)
		return;
	_LastUpdate = now;
	readNotices();
}

// ***************************************************************************
void CEventNoticeReader::readNotices()
{
	_Notices.clear();
	_HasCamp = false;
	CCDBNodeLeaf *tickLeaf = dbLeaf("UI:VARIABLES:CURRENT_SERVER_TICK");
	const uint32 tick = tickLeaf != nullptr ? (uint32)tickLeaf->getValue64() : 0;
	_Valid = tick != 0;
	if (!_Valid)
		return;

	for (uint slot = 0; slot < EventNoticeCount; ++slot)
	{
		const string path = toString("SERVER:EVENT_NOTICE:EV%u:", slot);
		CCDBNodeLeaf *type = dbLeaf(path + "TYPE");
		CCDBNodeLeaf *start = dbLeaf(path + "START");
		CCDBNodeLeaf *end = dbLeaf(path + "END");
		CCDBNodeLeaf *pos = dbLeaf(path + "POS");
		CCDBNodeLeaf *sheet = dbLeaf(path + "SHEET");
		if (type == nullptr || start == nullptr || end == nullptr || pos == nullptr || sheet == nullptr)
			continue;

		CEventNotice notice;
		notice.Slot = slot;
		notice.Type = (uint)type->getValue32();
		if (notice.Type < CEventNotice::Caravan || notice.Type > CEventNotice::SpireTakeover)
			continue;
		// ticks (10 per second), differences taken modulo 2^32
		notice.SecondsToStart = (sint32)((uint32)start->getValue32() - tick) / 10;
		const sint32 ticksToEnd = (sint32)((uint32)end->getValue32() - tick);
		if (ticksToEnd <= 0)
			continue;
		// the caravan is a notice while it walks in only
		if (notice.Type == CEventNotice::Caravan && notice.SecondsToStart <= 0)
			continue;
		notice.SecondsToEnd = ticksToEnd / 10;
		notice.Sheet = (uint32)sheet->getValue32();
		const sint64 packed = pos->getValue64();
		notice.HasPos = packed != 0;
		notice.Pos.set((sint32)(packed >> 32) * 0.001f, (sint32)packed * 0.001f);
		if (notice.HasPos)
			notice.Continent = continentAt(notice.Pos);
		describe(notice);
		_Notices.push_back(notice);
	}
	std::sort(_Notices.begin(), _Notices.end(), soonerNotice);
	readCamp(tick);
}

// ***************************************************************************
void CEventNoticeReader::readCamp(uint32 tick)
{
	CCDBNodeLeaf *state = dbLeaf("SERVER:CARAVAN:STATE");
	CCDBNodeLeaf *pos = dbLeaf("SERVER:CARAVAN:POS");
	CCDBNodeLeaf *end = dbLeaf("SERVER:CARAVAN:END");
	// STATE 2: camped
	if (state == nullptr || pos == nullptr || end == nullptr || state->getValue32() != 2 || pos->getValue64() == 0)
		return;
	const sint64 packed = pos->getValue64();
	_Camp.Slot = EventNoticeCampSlot;
	_Camp.Type = CEventNotice::Caravan;
	_Camp.Sheet = 0;
	_Camp.SecondsToStart = 0;
	_Camp.SecondsToEnd = std::max((sint32)((uint32)end->getValue32() - tick) / 10, (sint32)0);
	_Camp.HasPos = true;
	_Camp.Pos.set((sint32)(packed >> 32) * 0.001f, (sint32)packed * 0.001f);
	_Camp.Continent = continentAt(_Camp.Pos);
	describe(_Camp);
	_HasCamp = true;

	// the arrow that a click on the caravan walking there has set: the marker of the camp takes over
	CGroupCompas *compass = dynamic_cast<CGroupCompas *>(CWidgetManager::getInstance()->getElementFromId("ui:interface:compass"));
	if (compass != nullptr)
	{
		const CCompassTarget &target = compass->getTarget();
		if (target.getType() == CCompassTarget::UserLandMark && target.Name == _Camp.Title && (target.Pos - _Camp.Pos).norm() < 1.f)
			compass->setTarget(CCompassTarget());
	}
}

// ***************************************************************************
const CEventNotice *CEventNoticeReader::findSlot(uint slot) const
{
	if (slot == EventNoticeCampSlot)
		return getCamp();
	for (uint i = 0; i < _Notices.size(); ++i)
		if (_Notices[i].Slot == slot)
			return &_Notices[i];
	return nullptr;
}

// ***************************************************************************
string CEventNoticeReader::continentAt(const CVector2f &pos)
{
	const SMap *map = findMap(pos, string(), false);
	return map != nullptr ? map->ContinentName : string();
}

// ***************************************************************************
CGroupEventNoticeRow::CGroupEventNoticeRow(const TCtorParam &param)
	: CInterfaceGroup(param),
	_Announce(nullptr), _FirstRead(0), _AnnounceStart(0),
	_NbShown(0), _Width(0), _Height(0), _WasMoving(false), _MoveStartX(0), _MoveStartY(0),
	_IconSize(28), _Spacing(40), _Gap(0), _SoonSeconds(900), _FontSize(9),
	_ColorLater(255, 255, 255, 255), _ColorSoon(255, 224, 138, 255), _ColorRunning(255, 192, 74, 255),
	_CompassId("ui:interface:compass"), _PlayerId("ui:interface:player"), _MapId("ui:interface:map")
{
	for (uint i = 0; i < EventNoticeCount; ++i)
	{
		_Buttons[i] = nullptr;
		_Times[i] = nullptr;
		_SeenType[i] = 0;
		_SeenSheet[i] = 0;
		_PopStart[i] = 0;
		_Slots[i] = 0;
	}
}

// ***************************************************************************
bool CGroupEventNoticeRow::parse(xmlNodePtr cur, CInterfaceGroup *parentGroup)
{
	if (!CInterfaceGroup::parse(cur, parentGroup))
		return false;

	xmlValue(cur, "icon_size", _IconSize);
	xmlValue(cur, "spacing", _Spacing);
	xmlValue(cur, "gap", _Gap);
	xmlValue(cur, "soon_seconds", _SoonSeconds);
	xmlValue(cur, "font_size", _FontSize);
	xmlColor(cur, "color_later", _ColorLater);
	xmlColor(cur, "color_soon", _ColorSoon);
	xmlColor(cur, "color_running", _ColorRunning);
	_CompassId = xmlString(cur, "compass", _CompassId);
	_PlayerId = xmlString(cur, "player", _PlayerId);
	_MapId = xmlString(cur, "map", _MapId);

	for (uint i = 0; i <= EventNoticeCount; ++i)
	{
		CViewText *text = new CViewText(_Id + toString(":t%u", i), string(), _FontSize, _ColorLater, true);
		text->setParent(this);
		text->setParentPos(this);
		text->setParentPosRef(Hotspot_BL);
		text->setPosRef(Hotspot_BL);
		text->setModulateGlobalColor(false);
		text->setActive(false);
		addView(text);
		if (i < EventNoticeCount)
		{
			_Times[i] = text;
			_Buttons[i] = createButton(this, i, _RenderLayer);
		}
		else
			_Announce = text;
	}
	return true;
}

// ***************************************************************************
void CGroupEventNoticeRow::updateCoords()
{
	CInterfaceGroup::updateCoords();
	placeChildren();
}

// ***************************************************************************
void CGroupEventNoticeRow::checkCoords()
{
	refresh();
	placeWindow();
	CInterfaceGroup::checkCoords();
}

// ***************************************************************************
void CGroupEventNoticeRow::announce(const vector<CEventNotice> &notices, TTime now)
{
	uint types[EventNoticeCount] = { 0 };
	uint32 sheets[EventNoticeCount] = { 0 };
	for (uint i = 0; i < notices.size(); ++i)
	{
		const CEventNotice &notice = notices[i];
		const uint slot = notice.Slot;
		types[slot] = notice.Type;
		sheets[slot] = notice.Sheet;
		if ((types[slot] != _SeenType[slot] || sheets[slot] != _SeenSheet[slot])
			&& now - _FirstRead > NoAnnounceTime && optionOn("UI:SAVE:EVENT_ICONS"))
		{
			_PopStart[slot] = now;
			_AnnounceStart = now;
			_Announce->setText(notice.Announce);
		}
	}
	for (uint slot = 0; slot < EventNoticeCount; ++slot)
	{
		_SeenType[slot] = types[slot];
		_SeenSheet[slot] = sheets[slot];
	}
}

// ***************************************************************************
void CGroupEventNoticeRow::refresh()
{
	if (_Announce == nullptr)
		return;
	CEventNoticeReader &reader = CEventNoticeReader::getInstance();
	reader.update();
	const TTime now = CTime::getLocalTime();
	if (reader.isValid())
	{
		if (_FirstRead == 0)
			_FirstRead = now;
		announce(reader.getNotices(), now);
	}

	const bool enabled = optionOn("UI:SAVE:EVENT_ICONS");
	const vector<CEventNotice> &notices = reader.getNotices();
	const uint count = enabled ? (uint)std::min((size_t)EventNoticeCount, notices.size()) : 0;
	const bool announcing = count != 0 && _AnnounceStart != 0 && now - _AnnounceStart < AnnounceTime;

	for (uint i = 0; i < count; ++i)
	{
		const CEventNotice &notice = notices[i];
		_Slots[i] = notice.Slot;
		const string text = notice.SecondsToStart > 0 ? EventNoticeMath::shortTimeText(notice.SecondsToStart) : CI18N::get("uiEventNow");
		if (_Times[i]->getText() != text)
			_Times[i]->setText(text);
		_Times[i]->setColor(notice.SecondsToStart <= 0 ? _ColorRunning : (notice.SecondsToStart <= _SoonSeconds ? _ColorSoon : _ColorLater));
		_Times[i]->setActive(true);
		_Buttons[i]->setActive(true);
	}
	for (uint i = count; i < EventNoticeCount; ++i)
	{
		_Times[i]->setActive(false);
		_Buttons[i]->setActive(false);
	}
	_NbShown = count;

	_Announce->setActive(announcing);
	sint32 width = (sint32)count * _Spacing;
	const sint32 lineH = _FontSize + 6;
	const sint32 popMargin = (sint32)ceilf(_IconSize * PopGrowth * 0.5f) + 1;
	sint32 height = count != 0 ? popMargin + _IconSize + lineH : 0;
	if (announcing)
	{
		// fades in, stays, fades out
		const sint32 elapsed = (sint32)(now - _AnnounceStart);
		const float alpha = std::min(1.f, std::min(elapsed / 400.f, (float)((sint32)AnnounceTime - elapsed) / 750.f));
		CRGBA color = _ColorLater;
		color.A = (uint8)(std::max(0.f, alpha) * 255.f);
		_Announce->setColor(color);
		_Announce->updateCoords();
		width = std::max(width, _Announce->getW() + 2 * AnnounceMargin);
		height += lineH;
	}

	if (width != _Width || height != _Height)
	{
		_Width = width;
		_Height = height;
		setW(width);
		setH(height);
		if (_Parent != nullptr)
		{
			_Parent->setW(width);
			_Parent->invalidateCoords();
		}
	}
	placeChildren();
}

// ***************************************************************************
void CGroupEventNoticeRow::placeChildren()
{
	if (_Announce == nullptr)
		return;
	const vector<CEventNotice> &notices = CEventNoticeReader::getInstance().getNotices();
	const TTime now = CTime::getLocalTime();
	const sint32 lineH = _FontSize + 6;
	const sint32 popMargin = (sint32)ceilf(_IconSize * PopGrowth * 0.5f) + 1;
	const sint32 iconCenterY = _Height - popMargin - _IconSize / 2;

	for (uint i = 0; i < _NbShown; ++i)
	{
		const CEventNotice *notice = CEventNoticeReader::getInstance().findSlot(_Slots[i]);
		if (notice == nullptr)
		{
			_Buttons[i]->setActive(false);
			_Times[i]->setActive(false);
			continue;
		}
		// soonest rightmost
		const sint32 cx = _Width - _Spacing / 2 - (sint32)i * _Spacing;
		float size = (float)_IconSize;
		// a new event: the icon grows and shrinks twice
		if (_PopStart[notice->Slot] != 0 && now - _PopStart[notice->Slot] < PopTime)
			size *= 1.f + PopGrowth * fabsf(sinf((float)(now - _PopStart[notice->Slot]) / PopTime * 2.f * (float)Pi));
		showIcon(_Buttons[i], *notice, size, cx, iconCenterY);

		_Times[i]->updateCoords();
		_Times[i]->setX(cx - _Times[i]->getW() / 2);
		_Times[i]->setY(_Height - popMargin - _IconSize - lineH);
		_Times[i]->updateCoords();
	}

	if (_Announce->getActive())
	{
		_Announce->updateCoords();
		_Announce->setX(_Width - _Announce->getW() - AnnounceMargin);
		_Announce->setY(0);
		_Announce->updateCoords();
	}
}

// ***************************************************************************
void CGroupEventNoticeRow::placeWindow()
{
	CGroupContainer *window = dynamic_cast<CGroupContainer *>(_Parent);
	if (window == nullptr)
		return;
	CCDBNodeLeaf *savedDX = dbLeaf("UI:SAVE:EVENT_ICONS_DX");
	CCDBNodeLeaf *savedDY = dbLeaf("UI:SAVE:EVENT_ICONS_DY");
	if (savedDX == nullptr || savedDY == nullptr)
		return;
	uint32 screenW = 0, screenH = 0;
	CViewRenderer::getInstance()->getScreenSize(screenW, screenH);

	// the place the player gave the window is kept as the distance of its top right corner to that of the screen
	if (window->isMoving())
	{
		if (!_WasMoving)
		{
			_WasMoving = true;
			_MoveStartX = window->getX();
			_MoveStartY = window->getY();
		}
		return;
	}
	if (_WasMoving)
	{
		_WasMoving = false;
		if (window->getX() != _MoveStartX || window->getY() != _MoveStartY)
		{
			savedDX->setValue32(std::max((sint32)0, (sint32)screenW - window->getX() - _Width));
			savedDY->setValue32(std::max((sint32)0, (sint32)screenH - window->getY()));
		}
	}
	if (_Height == 0)
		return;

	sint32 right, top;
	if (savedDX->getValue32() >= 0)
	{
		right = (sint32)screenW - savedDX->getValue32();
		top = (sint32)screenH - savedDY->getValue32();
	}
	else
	{
		// docked: under the compass, right aligned with it
		CInterfaceGroup *compass = dynamic_cast<CInterfaceGroup *>(CWidgetManager::getInstance()->getElementFromId(_CompassId));
		if (compass == nullptr)
			return;
		right = compass->getX() + compass->getW();
		top = compass->getY() - compass->getH() - _Gap;
		// a window of the default layouts under the compass (the player window or the map): at the left of the compass instead
		const string *windows[] = { &_PlayerId, &_MapId };
		for (uint i = 0; i < 2; ++i)
		{
			CInterfaceGroup *other = dynamic_cast<CInterfaceGroup *>(CWidgetManager::getInstance()->getElementFromId(*windows[i]));
			if (other != nullptr && other->getActive()
				&& other->getX() < right && other->getX() + other->getW() > right - _Width
				&& other->getY() > top - _Height && other->getY() - other->getH() < top)
			{
				right = compass->getX() - 4;
				top = compass->getY();
				break;
			}
		}
		// compass at the bottom of the screen: above it
		if (top - _Height < 0)
			top = compass->getY() + _Height + _Gap;
	}

	const sint32 x = std::max((sint32)0, std::min(right, (sint32)screenW) - _Width);
	const sint32 y = std::max(_Height, std::min(top, (sint32)screenH));
	if (x != window->getX() || y != window->getY())
	{
		window->setX(x);
		window->setY(y);
		window->invalidateCoords();
	}
}

// ***************************************************************************
CGroupEventNoticeMarkers::CGroupEventNoticeMarkers(const TCtorParam &param)
	: CInterfaceGroup(param),
	_RadarId("ui:interface:compass:visuel:radar"),
	_RimRadius(57.f), _SizeFar(18.f), _SizeNear(28.f), _FarSeconds(7200.f)
{
	for (uint i = 0; i < EventNoticeMarkerCount; ++i)
		_Buttons[i] = nullptr;
}

// ***************************************************************************
bool CGroupEventNoticeMarkers::parse(xmlNodePtr cur, CInterfaceGroup *parentGroup)
{
	if (!CInterfaceGroup::parse(cur, parentGroup))
		return false;

	_RadarId = xmlString(cur, "radar", _RadarId);
	xmlValue(cur, "rim_radius", _RimRadius);
	xmlValue(cur, "size_far", _SizeFar);
	xmlValue(cur, "size_near", _SizeNear);
	xmlValue(cur, "far_seconds", _FarSeconds);
	// above the dots of the radar
	for (uint i = 0; i < EventNoticeMarkerCount; ++i)
		_Buttons[i] = createButton(this, i, (sint8)(_RenderLayer + 5));
	return true;
}

// ***************************************************************************
void CGroupEventNoticeMarkers::updateCoords()
{
	CInterfaceGroup::updateCoords();
	placeMarkers();
}

// ***************************************************************************
void CGroupEventNoticeMarkers::checkCoords()
{
	CEventNoticeReader::getInstance().update();
	// every frame: the markers turn with the radar
	placeMarkers();
	CInterfaceGroup::checkCoords();
}

// ***************************************************************************
void CGroupEventNoticeMarkers::placeMarkers()
{
	if (_Buttons[0] == nullptr)
		return;
	uint used = 0;
	CViewRadar *radar = dynamic_cast<CViewRadar *>(CWidgetManager::getInstance()->getElementFromId(_RadarId));
	CEntityCL *user = EntitiesMngr.entity(0);
	if (radar != nullptr && user != nullptr && radar->getWorldSize() > 0.f && optionOn("UI:SAVE:EVENT_MARKERS"))
	{
		// the angle of CViewRadar::draw
		float angle;
		CCDBNodeLeaf *useCamera = dbLeaf("UI:SAVE:RADAR:USE_CAMERA");
		if (useCamera != nullptr && useCamera->getValueBool())
		{
			CVector front = MainCam.getMatrix().getJ();
			if (front.norm() <= 0.01f)
			{
				front = MainCam.getMatrix().getK();
				front.z = 0.f;
			}
			front.normalize();
			angle = (float)(atan2(front.y, front.x) - (Pi / 2.0));
		}
		else
		{
			const CVector dir = user->front();
			angle = (float)(atan2(dir.y, dir.x) - (Pi / 2.0));
		}

		const CVector2f userPos((float)user->pos().x, (float)user->pos().y);
		const string continent = CEventNoticeReader::continentAt(userPos);
		const float pixelsPerMeter = radar->getWReal() / radar->getWorldSize();
		const float centerX = (float)(radar->getXReal() + radar->getWReal() / 2 - getXReal());
		const float centerY = (float)(radar->getYReal() + radar->getHReal() / 2 - getYReal());

		// what is there now, before what comes: the camp, not the caravan walking to the next one
		vector<CEventNotice> notices;
		const CEventNotice *camp = CEventNoticeReader::getInstance().getCamp();
		if (camp != nullptr)
			notices.push_back(*camp);
		const vector<CEventNotice> &coming = CEventNoticeReader::getInstance().getNotices();
		for (uint i = 0; i < coming.size(); ++i)
			if (coming[i].Type != CEventNotice::Caravan)
				notices.push_back(coming[i]);

		vector<const CEventNotice *> rim;
		vector<float> wanted, sizes;
		for (uint i = 0; i < notices.size() && used < EventNoticeMarkerCount; ++i)
		{
			const CEventNotice &notice = notices[i];
			// no direction to another continent
			if (!notice.HasPos || continent.empty() || notice.Continent != continent)
				continue;
			// the camp is always there: it stays small
			const bool spire = notice.Type == CEventNotice::SpireRaised || notice.Type == CEventNotice::SpireTakeover;
			const float size = notice.Slot == EventNoticeCampSlot || spire ? _SizeFar : EventNoticeMath::markerSize((float)notice.SecondsToStart, _SizeFar, _SizeNear, _FarSeconds);
			const float dx = notice.Pos.x - userPos.x;
			const float dy = notice.Pos.y - userPos.y;
			const float sx = cosf(angle) * dx + sinf(angle) * dy;
			const float sy = -sinf(angle) * dx + cosf(angle) * dy;
			if (sqrtf(dx * dx + dy * dy) <= radar->getWorldSize() * 0.5f)
			{
				// in range: at its true place
				showIcon(_Buttons[used++], notice, size, (sint32)floorf(centerX + sx * pixelsPerMeter + 0.5f),
					(sint32)floorf(centerY + sy * pixelsPerMeter + 0.5f));
			}
			else
			{
				rim.push_back(&notice);
				wanted.push_back(atan2f(sy, sx));
				sizes.push_back(size);
			}
		}

		vector<float> angles;
		EventNoticeMath::spreadAngles(wanted, sizes, _RimRadius, angles);
		for (uint i = 0; i < rim.size() && used < EventNoticeMarkerCount; ++i)
		{
			showIcon(_Buttons[used++], *rim[i], sizes[i], (sint32)floorf(centerX + cosf(angles[i]) * _RimRadius + 0.5f),
				(sint32)floorf(centerY + sinf(angles[i]) * _RimRadius + 0.5f));
		}
	}
	for (uint i = used; i < EventNoticeMarkerCount; ++i)
		_Buttons[i]->setActive(false);
}

// ***************************************************************************
// open the map on the place of a notice
class CHandlerEventNoticeShow : public IActionHandler
{
	virtual void execute(CCtrlBase * /* pCaller */, const string &params) NL_OVERRIDE
	{
		uint slot = 0;
		fromString(params, slot);
		const CEventNotice *found = CEventNoticeReader::getInstance().findSlot(slot);
		if (found == nullptr || !found->HasPos)
			return;
		const CEventNotice notice = *found;

		CWidgetManager *wm = CWidgetManager::getInstance();
		CInterfaceGroup *mapWindow = dynamic_cast<CInterfaceGroup *>(wm->getElementFromId("ui:interface:map"));
		CGroupMap *map = dynamic_cast<CGroupMap *>(wm->getElementFromId("ui:interface:map:content:map_content:actual_map"));
		if (mapWindow == nullptr || map == nullptr)
			return;
		mapWindow->setActive(true);
		wm->setTopWindow(mapWindow);
		mapWindow->updateCoords();

		// keep the map shown when it is one of that continent holding the place, else show the continent map
		const SMap *current = map->getCurMap();
		const bool holds = current != nullptr && current->ContinentName == notice.Continent
			&& notice.Pos.x >= std::min(current->MinX, current->MaxX) && notice.Pos.x <= std::max(current->MinX, current->MaxX)
			&& notice.Pos.y >= std::min(current->MinY, current->MaxY) && notice.Pos.y <= std::max(current->MinY, current->MaxY);
		if (!holds && !notice.Continent.empty())
		{
			const SMap *target = findMap(notice.Pos, notice.Continent, true);
			if (target != nullptr)
			{
				map->setMap(target->Name);
				mapWindow->updateCoords();
			}
		}
		// all zoomed out the map cannot be centred on the place
		if (map->getScale() < ShowMapScale)
		{
			map->setScale(ShowMapScale);
			mapWindow->updateCoords();
		}
		// on the continent of the player the compass points at it too, as after a search on the map (not at the camp: its marker does)
		CEntityCL *user = EntitiesMngr.entity(0);
		if (user != nullptr && !notice.Continent.empty()
			&& CEventNoticeReader::continentAt(CVector2f((float)user->pos().x, (float)user->pos().y)) == notice.Continent)
			map->showWorldPos(notice.Slot == EventNoticeCampSlot ? string() : notice.Title, notice.Pos);
		map->centerOnWorldPosLater(notice.Pos);
	}
};
REGISTER_ACTION_HANDLER(CHandlerEventNoticeShow, "event_notice_show");
