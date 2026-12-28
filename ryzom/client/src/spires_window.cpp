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
#include "spires_window.h"
#include "spire_banner.h"

#include "game_share/generic_xml_msg_mngr.h"
#include "game_share/spire_defs.h"
#include "interface_v3/interface_manager.h"
#include "interface_v3/group_compas.h"
#include "net_manager.h"
#include "string_manager_client.h"
#include "global.h"
#include "user_entity.h"
#include "sound_manager.h"

#include "nel/gui/lua_manager.h"
#include "nel/gui/widget_manager.h"
#include "nel/gui/interface_group.h"
#include "nel/misc/i18n.h"
#include "nel/sound/u_audio_mixer.h"
#include "nel/sound/u_source.h"
#include "nel/misc/time_nl.h"
#include "nel/misc/string_mapper.h"

#include <algorithm>
#include <deque>
#include <vector>

using namespace NLMISC;

namespace CSpires
{
	static CSpireClientState State;
	// the last time a list was asked for because an update did not fit (no more than one request in a few seconds, so that it cannot loop)
	static TTime LastGapRequest = 0;
	static const TTime GapRequestMs = 3000;

	static const char *WindowId = "ui:interface:spires";

	// how long a message waited on its way
	static sint64 ageOf(uint32 sentTick)
	{
		return CSpireClientState::age(sentTick, NetMngr.getCurrentServerTick(), NetMngr.getMsPerTick());
	}

	static void refreshWindow()
	{
		CInterfaceGroup *win = dynamic_cast<CInterfaceGroup *>(CWidgetManager::getInstance()->getElementFromId(WindowId));
		if (win != NULL && win->getActive())
			CLuaManager::getInstance().executeLuaScript("game:spiresRefresh()", false);
	}

	void setList(const CSpireListMsg &msg)
	{
		// a list that does not fit the table is not shown
		if (State.setList(msg, CTime::getLocalTime(), ageOf(msg.SentTick)))
			refreshWindow();
	}

	void update(const CSpireUpdateMsg &msg)
	{
		const TTime now = CTime::getLocalTime();
		switch (State.update(msg, now, ageOf(msg.SentTick)))
		{
		case CSpireClientState::Applied:
			refreshWindow();
			break;
		case CSpireClientState::NeedList:
			// before any list, or another version than the one the update goes from: the server answers with the list
			if (now - LastGapRequest >= GapRequestMs || LastGapRequest == 0)
			{
				LastGapRequest = now;
				request();
			}
			break;
		default:
			break;
		}
	}

	void setSelf(const CSpireSelfMsg &msg)
	{
		if (State.setSelf(msg, CTime::getLocalTime()))
			refreshWindow();
	}

	const CSpireListMsg *get()
	{
		return State.has() ? &State.list() : NULL;
	}

	uint32 version()
	{
		return State.version();
	}

	TTime arrivedAt()
	{
		return State.changedAt();
	}

	uint32 secondsLeft()
	{
		return State.secondsLeft(CTime::getLocalTime());
	}

	uint32 takeoverLeft(uint index)
	{
		return State.takeoverLeft(index, CTime::getLocalTime());
	}

	uint32 calmLeft(uint index)
	{
		return State.calmLeft(index, CTime::getLocalTime());
	}

	void clear()
	{
		State.clear();
		LastGapRequest = 0;
	}

	void request()
	{
		CBitMemStream out;
		if (!GenericMsgHeaderMngr.pushNameToStream("SPIRES:REQUEST", out))
		{
			nlwarning("SPIRES:REQUEST: unknown message name");
			return;
		}
		uint32 held = State.version();
		out.serial(held);
		NetMngr.push(out);
	}

	void close()
	{
		CBitMemStream out;
		if (!GenericMsgHeaderMngr.pushNameToStream("SPIRES:CLOSE", out))
		{
			nlwarning("SPIRES:CLOSE: unknown message name");
			return;
		}
		NetMngr.push(out);
	}

	std::string title(uint index)
	{
		if (index >= NbSpireDefs)
			return std::string();
		// the names are looked up once (the words of the places never change while the client runs)
		static std::string cache[NbSpireDefs];
		if (!cache[index].empty())
			return cache[index];
		// "spire_libertylake" -> the place word "region_libertylake" (all 39 spires have one with that name)
		std::string name = spireDefs()[index].Name;
		if (name.compare(0, 6, "spire_") == 0)
			name.erase(0, 6);
		const std::string key = "region_" + name;
		const char *word = STRING_MANAGER::CStringManagerClient::getPlaceLocalizedName(key);
		if (word != NULL && word[0] != 0 && key != word)
		{
			cache[index] = word;
			return cache[index];
		}
		// no place word: the name, readable
		for (uint i = 0; i < name.size(); ++i)
			if (name[i] == '_')
				name[i] = ' ';
		return name;
	}

	void setCompass(uint index)
	{
		if (index >= NbSpireDefs)
			return;
		CGroupCompas *compass = dynamic_cast<CGroupCompas *>(CWidgetManager::getInstance()->getElementFromId("ui:interface:compass"));
		if (compass == NULL)
			return;
		CCompassTarget target;
		target.setType(CCompassTarget::ContinentLandMark);
		target.Name = title(index);
		target.Pos.set((float)spireDefs()[index].X, (float)spireDefs()[index].Y);
		compass->setActive(true);
		compass->setTarget(target);
		compass->blink();
		CWidgetManager::getInstance()->setTopWindow(compass);
	}
}

//=============================================================================================================
// The banner "a spire was raised" (spire_banner.h)
//=============================================================================================================
namespace CSpireBanner
{
	static const char *WindowId = "ui:interface:spire_banner";

	static bool Active = false;
	static SShow Current;
	static double Clock = 0.0;
	static uint Serial = 0;
	static TTime LastTick = 0;
	static std::deque<SShow> Queue;
	static bool Fired[Banner::MaxSounds];
	static std::vector<NLSOUND::USource *> Sources;

	static CInterfaceGroup *window()
	{
		return dynamic_cast<CInterfaceGroup *>(CWidgetManager::getInstance()->getElementFromId(WindowId));
	}

	// the user is fully in the game: its entity is there and the server has given its position
	static bool inGame()
	{
		return !PermanentlyBanned && UserEntity != NULL && (UserCharPosReceived || ClientCfg.Local) && ConnectionReadySent;
	}

	static void stopSounds()
	{
		for (size_t i = 0; i < Sources.size(); ++i)
		{
			Sources[i]->stop();
			delete Sources[i];
		}
		Sources.clear();
	}

	static const Banner::SSound *soundsOf(const SShow &s)
	{
		return s.Side == SpireSideKaravan ? Banner::KaravanSounds : Banner::KamiSounds;
	}

	// a sheet of the game, played at the listener: no distance, no direction, once
	static void playSheet(const Banner::SSound &sound)
	{
		if (SoundMngr == NULL || SoundMngr->getMixer() == NULL)
			return;
		NLSOUND::USource *source = SoundMngr->getMixer()->createSource(CStringMapper::map(sound.Sheet));
		if (source == NULL)
		{
			nlwarning("SPIRE BANNER: sound sheet '%s' not found", sound.Sheet);
			return;
		}
		source->setSourceRelativeMode(true);
		source->setPos(CVector::Null);
		source->setLooping(false);
		source->setGain(sound.Gain);
		source->setPitch(sound.Pitch);
		source->play();
		Sources.push_back(source);
	}

	static void begin(const SShow &show, double gap)
	{
		Current = show;
		++Serial;
		// in a fight: no spire, the texts higher
		Current.Fight = UserEntity != NULL && UserEntity->isFighting();
		Clock = -gap;
		LastTick = CTime::getLocalTime();
		for (uint i = 0; i < Banner::MaxSounds; ++i)
			Fired[i] = false;
		stopSounds();
		// the samples are in the bank "_ps": make sure it is loaded before the first of them plays (the mixer loads a missing one at the
		// first source too, but with a hitch); no effect when it is there
		if (SoundMngr != NULL && SoundMngr->getMixer() != NULL)
			SoundMngr->getMixer()->loadSampleBank(true, Banner::SampleBank);
		if (!Active)
		{
			Active = true;
			CInterfaceGroup *win = window();
			if (win != NULL)
				win->setActive(true);
		}
	}

	static void finish()
	{
		stopSounds();
		if (!Queue.empty())
		{
			const SShow next = Queue.front();
			Queue.pop_front();
			begin(next, Banner::GapBetween);
			return;
		}
		Active = false;
		CInterfaceGroup *win = window();
		if (win != NULL)
			win->setActive(false);
	}

	static void enqueue(const SShow &show)
	{
		if (!Active)
			begin(show, 0.0);
		else if (Queue.size() < Banner::MaxQueue)
			Queue.push_back(show);
		// else dropped
	}

	void raised(const CSpireRaisedMsg &msg)
	{
		// not fully in the game (loading, teleporting, not entered yet): dropped, the line in the Universe chat tells it anyway
		if (!inGame())
			return;
		SShow show;
		show.Spire = msg.Spire;
		show.Side = msg.Side;
		show.Percent = msg.Percent;
		enqueue(show);
	}

	void play(uint spire, uint side)
	{
		if (spire >= NbSpireDefs || (side != SpireSideKami && side != SpireSideKaravan))
			return;
		SShow show;
		show.Spire = spire;
		show.Side = side;
		const CSpireListMsg *list = CSpires::get();
		show.Percent = list != NULL ? list->BonusPercent : 2;
		enqueue(show);
	}

	void clear()
	{
		stopSounds();
		Queue.clear();
		const bool was = Active;
		Active = false;
		Clock = 0.0;
		if (was)
		{
			CInterfaceGroup *win = window();
			if (win != NULL)
				win->setActive(false);
		}
	}

	bool active()
	{
		return Active;
	}

	const SShow &show()
	{
		return Current;
	}

	double time()
	{
		return Clock;
	}

	uint serial()
	{
		return Serial;
	}

	void tick()
	{
		if (!Active)
			return;
		// leaving the game or a teleport that removed the entity: everything stops
		if (!inGame())
		{
			clear();
			return;
		}
		const TTime now = CTime::getLocalTime();
		const double dt = std::max(0.0, (double)(now - LastTick) * 0.001);
		LastTick = now;
		Clock += std::min(dt, Banner::MaxStep);

		// the sounds: in a fight all come earlier by the difference of the Hits
		const double shift = Current.Fight ? Banner::Hit - Banner::FightHit : 0.0;
		const Banner::SSound *sounds = soundsOf(Current);
		for (uint i = 0; i < Banner::MaxSounds; ++i)
			if (sounds[i].Sheet != NULL && !Fired[i] && Clock >= std::max(0.0, sounds[i].Time - shift))
			{
				Fired[i] = true;
				playSheet(sounds[i]);
			}

		if (Clock >= Banner::End)
			finish();
	}

	std::string line(uint index)
	{
		const SShow &s = Current;
		const bool kami = s.Side == SpireSideKami;
		switch (index)
		{
		case 0:
			return CI18N::get(kami ? "uiSpireRaisedKami" : "uiSpireRaisedKaravan");
		case 1:
			return CSpires::title(s.Spire);
		case 2:
		{
			if (s.Spire >= NbSpireDefs)
				return std::string();
			// "+2% Harvest quantity for the Kami": the names of the bonuses are those of the Spires window
			std::string text = CI18N::get(kami ? "uiSpireRaisedBonusKami" : "uiSpireRaisedBonusKaravan");
			strFindReplace(text, "%1", toString("%u", s.Percent));
			strFindReplace(text, "%2", CI18N::get(std::string("uiSpiresBonus_") + spireDefs()[s.Spire].Bonus));
			return text;
		}
		}
		return std::string();
	}
}
