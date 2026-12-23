// Ryzom - MMORPG Framework <http://dev.ryzom.com/projects/ryzom/>
// Copyright (C) 2026  Classic+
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

#ifndef CL_JUMP_ANIM_H
#define CL_JUMP_ANIM_H

#include "nel/misc/types_nl.h"
#include "game_share/people.h"
#include "game_share/gender.h"

namespace NL3D { class UAnimationSet; }

/** Classic+: the jump of the players. It is only an animation: it plays in its own slot of the playlist, over the walk,
  * the run or the idle that goes on below it, and nothing of the position of the character changes.
  *
  * The files are data/gamedev/anim_jump/<race>_<sex>_jump_<kind>.anim, and two skeleton weights that say which bones
  * the jump takes. They are found by name, no sheet names them.
  */
class CJumpAnimations
{
public:
	/// L and R: the leg that leads and lands first, the other one pushes off
	enum TKind { Stand = 0, WalkL, WalkR, RunL, RunR, KindCount };

	/// The playlist slot of the jump, after the ones of TAnimationType
	static const uint8 PlayListSlot = 3;

	static CJumpAnimations &getInstance();

	/// Add the files to the animation set, before it is built
	void load(NL3D::UAnimationSet *animSet);

	/// Id of the animation, UPlayList::empty if the race has none
	uint32 getAnim(EGSPD::CPeople::TPeople people, GSGENDER::EGender gender, TKind kind) const;

	/// Id of the skeleton weight; without the arms when the hands hold a two-handed weapon, a shield or a tool
	uint32 getMask(bool withArms) const { return withArms ? _MaskBody : _MaskNoArms; }

	/// When the feet leave the ground and touch it again, in the time of the animation
	static float getTakeOff(TKind kind);
	static float getTouchDown(EGSPD::CPeople::TPeople people, TKind kind);

	/** How far the legs of two animations are from each other (sum of angles, in radians).
	  * The jump whose legs are nearest to the ones of the walk or of the run is the one to start.
	  */
	static float getLegDistance(uint32 animA, double timeA, uint32 animB, double timeB);

private:
	CJumpAnimations();

	enum { RaceCount = 4, GenderCount = 2 };
	static sint raceIndex(EGSPD::CPeople::TPeople people);

	uint32 _Anims[RaceCount][GenderCount][KindCount];
	uint32 _MaskBody;
	uint32 _MaskNoArms;
};

#endif // CL_JUMP_ANIM_H
