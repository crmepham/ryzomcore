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



// Classic+: event notices (SERVER:EVENT_NOTICE): what happens soon or now on Atys, as a row of icons under the compass and as
// markers on its edge

#ifndef CL_EVENT_NOTICE_H
#define CL_EVENT_NOTICE_H

#include "nel/misc/rgba.h"
#include "nel/misc/vector_2f.h"
#include "nel/gui/interface_group.h"

#include <string>
#include <vector>

namespace NLGUI
{
	class CCtrlButton;
	class CViewText;
}

enum
{
	EventNoticeCount = 8,
	EventNoticeCampSlot = EventNoticeCount,		// not a slot of the database: the caravan camp that is up now
	EventNoticeMarkerCount = EventNoticeCount + 1
};

/// One event notice, as shown
struct CEventNotice
{
	enum TType { None = 0, Caravan = 1, OutpostWar = 2, KitinInvasion = 3, SpireRaised = 4, SpireTakeover = 5 };

	uint				Slot;
	uint				Type;
	uint32				Sheet;			// outpost war: the outpost; spire: index + 1, side in bits 8 and up
	sint32				SecondsToStart;	// <= 0: under way
	sint32				SecondsToEnd;
	bool				HasPos;
	NLMISC::CVector2f	Pos;			// meters
	std::string			Continent;		// of Pos, empty when unknown
	std::string			Icon;
	std::string			Title;			// for the compass: "Malmont Farm", "Atys Gift Caravan"
	std::string			Announce;		// "Outpost war: Malmont Farm"
	std::string			Info;			// what it is, where and when
	std::string			Tooltip;		// Info, and that a click shows it on the map
};

/** Reads the notices of the database for both displays, twice a second at most. Nothing is kept of the database itself, its
  * leaves do not outlive a session.
  */
class CEventNoticeReader
{
public:
	static CEventNoticeReader &getInstance();

	/// Read the database again when the last read is old enough
	void update();
	/// The notices to show, soonest first
	const std::vector<CEventNotice> &getNotices() const { return _Notices; }
	/// The caravan camp that is up now (SERVER:CARAVAN), nullptr when there is none. The notices only have the caravan walking to its
	/// next camp: the row shows what comes, the compass the camp that is there
	const CEventNotice *getCamp() const { return _HasCamp ? &_Camp : nullptr; }
	/// False while the server tick is unknown: nothing can be said then
	bool isValid() const { return _Valid; }
	const CEventNotice *findSlot(uint slot) const;
	/// Continent holding the position (meters), empty when none does
	static std::string continentAt(const NLMISC::CVector2f &pos);

private:
	CEventNoticeReader() : _LastUpdate(0), _Valid(false), _HasCamp(false) {}
	void readNotices();
	void readCamp(uint32 tick);

	std::vector<CEventNotice>	_Notices;
	NLMISC::TTime				_LastUpdate;
	bool						_Valid;
	CEventNotice				_Camp;
	bool						_HasCamp;
};

/** The icons under the compass, one button per notice with its time under it, soonest rightmost. The group is the header of
  * its own window, which it sizes (nothing to catch the mouse when there is nothing to show) and keeps under the compass until
  * the player moves it.
  */
class CGroupEventNoticeRow : public NLGUI::CInterfaceGroup
{
public:
	CGroupEventNoticeRow(const TCtorParam &param);

	bool parse(xmlNodePtr cur, NLGUI::CInterfaceGroup *parentGroup) NL_OVERRIDE;
	void updateCoords() NL_OVERRIDE;
	void checkCoords() NL_OVERRIDE;

private:
	void refresh();
	void announce(const std::vector<CEventNotice> &notices, NLMISC::TTime now);
	void placeChildren();
	void placeWindow();

	NLGUI::CCtrlButton	*_Buttons[EventNoticeCount];
	NLGUI::CViewText	*_Times[EventNoticeCount];
	NLGUI::CViewText	*_Announce;

	// what was seen in each slot: a new type or outpost there is a new event
	uint				_SeenType[EventNoticeCount];
	uint32				_SeenSheet[EventNoticeCount];
	NLMISC::TTime		_PopStart[EventNoticeCount];
	NLMISC::TTime		_FirstRead;
	NLMISC::TTime		_AnnounceStart;

	// layout: button size and place of each notice shown
	uint				_NbShown;
	uint				_Slots[EventNoticeCount];
	sint32				_Width;
	sint32				_Height;
	bool				_WasMoving;
	sint32				_MoveStartX;
	sint32				_MoveStartY;

	// XML parameters
	sint32				_IconSize;
	sint32				_Spacing;
	sint32				_Gap;
	sint32				_SoonSeconds;
	sint32				_FontSize;
	NLMISC::CRGBA		_ColorLater;
	NLMISC::CRGBA		_ColorSoon;
	NLMISC::CRGBA		_ColorRunning;
	std::string			_CompassId;
	std::string			_PlayerId;
	std::string			_MapId;
};

/** The markers on the compass: the caravan camp that is up, and the icon of each other notice of the continent of the player, in its direction on the edge of the radar
  * (at its true place when in range), growing as the start gets close.
  */
class CGroupEventNoticeMarkers : public NLGUI::CInterfaceGroup
{
public:
	CGroupEventNoticeMarkers(const TCtorParam &param);

	bool parse(xmlNodePtr cur, NLGUI::CInterfaceGroup *parentGroup) NL_OVERRIDE;
	void updateCoords() NL_OVERRIDE;
	void checkCoords() NL_OVERRIDE;

private:
	void placeMarkers();

	NLGUI::CCtrlButton	*_Buttons[EventNoticeMarkerCount];

	// XML parameters
	std::string			_RadarId;
	float				_RimRadius;
	float				_SizeFar;
	float				_SizeNear;
	float				_FarSeconds;
};

#endif // CL_EVENT_NOTICE_H
