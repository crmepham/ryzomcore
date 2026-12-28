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


#ifndef CL_SPIRE_BANNER_H
#define CL_SPIRE_BANNER_H

#include "nel/misc/types_nl.h"
#include "nel/misc/rgba.h"

#include <string>

class CSpireRaisedMsg;

/**
 * Classic+: the banner "a spire was raised" (spires_window.cpp, the group type "spire_banner_fx" in group_spire_map.cpp, the window
 * "ui:interface:spire_banner" in spires.xml). The server sends SPIRES:RAISED to everybody in the game (CSpireRaisedMsg); for about 10
 * seconds, in the upper middle of the screen, a plinth appears, lights stream to it, the spire of the side grows on it, a flash, a beam
 * and a ring mark the end of the growing, and the texts fade in under it. In a fight (the user entity is in combat) there is no spire:
 * only the texts, higher up, and a weaker flash.
 *
 * It takes no click and no key (use_cursor="false"), is not saved and costs nothing when idle: the window is inactive and nothing runs
 * for it. One clock (CSpireBanner::time(), seconds, real time) drives everything; the group "spire_banner_fx" advances it once a frame
 * (tick()), places the elements of the window and draws the lights; no per-frame lua.
 *
 * Two raised at about the same time: the second waits for the first (at most MaxQueue wait, the others are dropped). A message that comes while
 * the user is not fully in the game (loading, teleporting, entity not there) is dropped. The clock does not run over a frame longer than
 * MaxStep, so a loading screen in the middle of a banner holds it. Leaving the game clears it (clear()).
 *
 * ALL the numbers of the look are in the namespace Banner below, to tune them in one place.
 */
namespace CSpireBanner
{
	/// what is shown
	struct SShow
	{
		uint		Spire;		///< index in spireDefs()
		uint		Side;		///< 1 Kami, 2 Karavan
		uint		Percent;	///< the bonus of the spire
		bool		Fight;		///< no spire, texts higher, weaker flash
		SShow() : Spire(0), Side(1), Percent(0), Fight(false) {}
	};

	/// SPIRES:RAISED
	void raised(const CSpireRaisedMsg &msg);
	/// Shows a banner (Lua game:spireBanner(index, side), index 1-based as game:spiresShow): for tests, without the server.
	/// The percent is the one of the list when the client holds it, else 2.
	void play(uint spire, uint side);
	/// Stops everything now: the queue, the banner, the sounds (leaving the game)
	void clear();

	/// a banner is shown
	bool active();
	/// what is shown now
	const SShow &show();
	/// seconds since the banner started (stops while the frames are too long); negative in the pause before a queued banner
	double time();
	/// changes whenever a banner starts (the elements are set up again)
	uint serial();
	/// advances the clock, plays the sounds, ends the banner or starts the next one. Called by the group once a frame while the window is active.
	void tick();
	/// the texts, in the order of the lines (a: who, b: the region, c: the bonus)
	std::string line(uint index);

	// ---------------------------------------------------------------------------------------------------------------
	// THE LOOK. Times are seconds of the clock; fractions are of the screen height (H) or of the width (W, at least MinWidth).
	// ---------------------------------------------------------------------------------------------------------------
	namespace Banner
	{
		// timeline
		static const double ShadeIn			= 0.8;		///< the dark shade behind the spire fades in over 0 .. this
		static const double PlinthIn0		= 0.1;		///< the empty plinth appears from here ...
		static const double PlinthIn1		= 0.9;		///< ... to here
		static const double FlowStart		= 0.2;		///< lights stream in to the plinth from here (they stop before the flash)
		static const double FlowFadeIn		= 0.6;		///< they fade in over this long
		static const double GrowStart		= 0.7;		///< the spire grows from the bottom up, from here ...
		static const double Hit				= 3.3;		///< ... to here: the flash, the beam, the ring, the embers; the texts follow
		static const double FightHit		= 0.4;		///< the flash and the text of the version for a fight
		static const double TextDelay[3]	= { 0.05, 0.35, 1.2 };	///< the lines fade in this long after the Hit
		static const double TextFade		= 0.7;		///< each line takes this long to fade in
		static const double FadeOutStart	= 9.0;		///< everything fades out from here ...
		static const double End				= 10.5;		///< ... to here, where the banner ends
		static const double Vanish			= 9.6;		///< the plinth and the spire are gone from here, behind a light ...
		static const double VanishIn		= 0.6;		///< ... that swells for this long
		static const double MaxStep			= 0.25;		///< the clock does not advance by more than this in a frame
		static const double SpinPerSecond	= 24.0;		///< degrees a second the spire turns
		static const uint	MaxQueue		= 3;		///< banners that can wait; more are dropped
		static const double GapBetween		= 0.4;		///< a pause after a banner before the next starts

		// layout (fractions of the screen)
		static const float	SpireHeight		= 0.29f;	///< the spire with its plinth
		static const float	SpireTop		= 0.08f;	///< its top
		static const float	TextTop			= 0.39f;	///< the text block starts here
		static const float	FightTextTop	= 0.17f;	///< ... and here in a fight
		static const float	MinWidth		= 1500.f;	///< the sizes that follow the width use at least this width
		static const float	FontA			= 0.0122f;	///< sizes of the fonts, of the width
		static const float	FontB			= 0.030f;
		static const float	FontC			= 0.0102f;
		static const sint	FontMinA		= 10;		///< and at least (interface units)
		static const sint	FontMinB		= 16;
		static const sint	FontMinC		= 10;
		static const float	GapAB			= 0.0215f;	///< distance between the middles of the lines, of the width
		static const float	GapBC			= 0.0242f;

		// the 3D frame of the spire (the camera of the Spires window): the frame has the aspect of that window's scene and the model fills
		// FrameFill of its height; the spire sits on the plinth from RevealFrom (fraction of the frame height) and is shown up to the top
		static const float	FrameAspect		= 278.f / 144.f;
		static const float	FrameFill		= 0.95f;
		static const float	RevealFrom		= 0.20f;
		static const float	PlinthShow		= 0.45f;	///< the part of the frame that holds the whole plinth

		// the shade behind the spire: an ellipse of this size (of W and H) centred at this height (of H), at most this dark
		static const float	ShadeRadiusX	= 0.32f;
		static const float	ShadeRadiusY	= 0.44f;
		static const float	ShadeCentreY	= 0.27f;
		static const float	ShadeStrength	= 0.93f;
		static const float	ShadeTopStrength = 0.35f;	///< and a band from the top of the screen down to this fraction of the height
		static const float	ShadeTopEnd		= 0.55f;

		// the lights
		static const float	FlashStrength	= 0.85f;	///< the flash of the Hit, 0.4 of it in a fight
		static const float	FightFlash		= 0.4f;
		static const float	FlashDecay		= 2.6f;		///< per second
		static const float	GlowDecay		= 2.2f;
		static const float	BeamLength		= 4.8f;		///< seconds the beam lasts
		static const float	RingLength		= 2.0f;		///< seconds the ring grows
		static const float	RingRadius		= 0.20f;	///< how far it goes, of the width
		static const float	RingStrength	= 0.55f;
		static const uint	Motes			= 46;		///< lights streaming to the plinth
		static const uint	Embers			= 36;		///< drifting after the Hit

		// colours of the sides: the light (Kami gold with a little green, Karavan turquoise) and the colour of the region name
		static const NLMISC::CRGBA KamiLight(255, 196, 40), KamiGreen(130, 235, 70), KamiText(0xFF, 0xD4, 0x6A);
		static const NLMISC::CRGBA KaravanLight(40, 225, 235), KaravanText(0x8A, 0xF0, 0xFA);
		// the light on the 3D models: while it is built, and once it stands (as in the Spires window)
		static const NLMISC::CRGBA BuildLight(105, 100, 95), KamiStands(255, 225, 160), KaravanStands(175, 235, 240);
		static const NLMISC::CRGBA TextWhite(255, 255, 255);

		// the sounds: sheets of the game (_ps.sample_bank, the names are the sheets "___<sample>"), played at the listener without distance
		// or direction. Seconds of the banner (all minus Hit - FightHit in a fight, not less than 0), gain (replaces the sheet's own gain: it
		// is the mix that was heard on the raw samples), pitch (1.0: as recorded)
		struct SSound
		{
			const char	*Sheet;
			double		Time;
			float		Gain;
			float		Pitch;
		};
		static const uint	MaxSounds = 4;
		/// Kami: "Choir and chimes"
		static const SSound KamiSounds[MaxSounds] =
		{
			{ "___choirps3", 3.3, 0.73f, 1.0f },
			{ "___eeriepschimes", 3.5, 1.0f, 1.0f },
			{ "___bigboum", 3.3, 0.44f, 1.0f },
			{ NULL, 0.0, 0.f, 1.f },
		};
		/// Karavan: "Deep pulse"
		static const SSound KaravanSounds[MaxSounds] =
		{
			{ "___init", 2.5, 0.73f, 1.0f },
			{ "___bigboum", 3.3, 0.98f, 1.0f },
			{ "___pad", 3.3, 0.64f, 1.0f },
			{ "___lowguit2", 3.5, 1.0f, 1.0f },
		};
		static const char *SampleBank = "_ps";	///< loaded when a banner starts
	}
}

#endif // CL_SPIRE_BANNER_H
