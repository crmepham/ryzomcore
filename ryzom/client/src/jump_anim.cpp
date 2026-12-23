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

#include "stdpch.h"

#include "jump_anim.h"

#include "nel/misc/path.h"
#include "nel/misc/quat.h"
#include "nel/3d/u_animation.h"
#include "nel/3d/u_animation_set.h"
#include "nel/3d/u_play_list.h"
#include "nel/3d/u_track.h"

#include "entity_animation_manager.h"

using namespace NLMISC;
using namespace NL3D;

extern CEntityAnimationManager *EAM;

//-----------------------------------------------
CJumpAnimations &CJumpAnimations::getInstance()
{
	static CJumpAnimations instance;
	return instance;
}

//-----------------------------------------------
CJumpAnimations::CJumpAnimations()
    : _MaskBody(UPlayList::empty)
    , _MaskNoArms(UPlayList::empty)
{
	for (uint r = 0; r < RaceCount; ++r)
		for (uint g = 0; g < GenderCount; ++g)
			for (uint k = 0; k < KindCount; ++k)
				_Anims[r][g][k] = UPlayList::empty;
}

//-----------------------------------------------
sint CJumpAnimations::raceIndex(EGSPD::CPeople::TPeople people)
{
	switch (people)
	{
	case EGSPD::CPeople::Fyros: return 0;
	case EGSPD::CPeople::Matis: return 1;
	case EGSPD::CPeople::Tryker: return 2;
	case EGSPD::CPeople::Zorai: return 3;
	default: return -1;
	}
}

//-----------------------------------------------
static uint32 addSkeletonWeight(UAnimationSet *animSet, const char *name)
{
	const std::string fileName = std::string(name) + ".swt";
	if (!CPath::exists(fileName))
	{
		nlwarning("JUMP: '%s' not found", fileName.c_str());
		return UPlayList::empty;
	}
	const uint id = animSet->addSkeletonWeight(fileName.c_str(), name);
	return id == UAnimationSet::NotFound ? (uint32)UPlayList::empty : id;
}

//-----------------------------------------------
void CJumpAnimations::load(UAnimationSet *animSet)
{
	static const char *const races[RaceCount] = { "fy", "ma", "tr", "zo" };
	static const char *const genders[GenderCount] = { "hom", "hof" };
	static const char *const kinds[KindCount] = { "stand", "walk_l", "walk_r", "run_l", "run_r" };

	if (animSet == nullptr)
		return;
	_MaskBody = addSkeletonWeight(animSet, "jump_body");
	_MaskNoArms = addSkeletonWeight(animSet, "jump_body_noarms");
	for (uint r = 0; r < RaceCount; ++r)
	{
		for (uint g = 0; g < GenderCount; ++g)
		{
			for (uint k = 0; k < KindCount; ++k)
			{
				const std::string name = toString("%s_%s_jump_%s.anim", races[r], genders[g], kinds[k]);
				uint id = UAnimationSet::NotFound;
				// without the skeleton weights the jump would move the fingers and the hair too: no jump then
				if (_MaskBody != UPlayList::empty && _MaskNoArms != UPlayList::empty)
					id = animSet->addAnimation(name.c_str(), name.c_str());
				_Anims[r][g][k] = id == UAnimationSet::NotFound ? (uint32)UPlayList::empty : id;
			}
		}
	}
}

//-----------------------------------------------
uint32 CJumpAnimations::getAnim(EGSPD::CPeople::TPeople people, GSGENDER::EGender gender, TKind kind) const
{
	const sint race = raceIndex(people);
	if (race < 0 || (uint)kind >= KindCount)
		return UPlayList::empty;
	if (gender != GSGENDER::male && gender != GSGENDER::female)
		return UPlayList::empty;
	return _Anims[race][gender == GSGENDER::female ? 1 : 0][kind];
}

//-----------------------------------------------
float CJumpAnimations::getTakeOff(TKind kind)
{
	switch (kind)
	{
	case Stand: return 0.235f;
	case WalkL:
	case WalkR: return 0.165f;
	default: return 0.120f;
	}
}

//-----------------------------------------------
float CJumpAnimations::getTouchDown(EGSPD::CPeople::TPeople people, TKind kind)
{
	// the light races jump a little higher than the heavy ones, and the fall is the same for all
	static const float byRace[RaceCount] = { 0.f, 0.008f, 0.016f, -0.008f };
	const sint race = raceIndex(people);
	const float extra = race < 0 ? 0.f : byRace[race];
	switch (kind)
	{
	case Stand: return 0.860f + extra;
	case WalkL:
	case WalkR: return 0.729f + extra;
	default: return 0.685f + extra;
	}
}

//-----------------------------------------------
float CJumpAnimations::getLegDistance(uint32 animA, double timeA, uint32 animB, double timeB)
{
	static const char *const bones[] = {
		"Bip01 L Thigh.rotquat", "Bip01 L Calf.rotquat", "Bip01 R Thigh.rotquat", "Bip01 R Calf.rotquat"
	};
	UAnimationSet *animSet = EAM ? EAM->getAnimationSet() : nullptr;
	if (animSet == nullptr || animA >= animSet->getNumAnimation() || animB >= animSet->getNumAnimation())
		return 0.f;
	UAnimation *a = animSet->getAnimation(animA);
	UAnimation *b = animSet->getAnimation(animB);
	if (a == nullptr || b == nullptr)
		return 0.f;
	float sum = 0.f;
	for (uint i = 0; i < sizeof(bones) / sizeof(bones[0]); ++i)
	{
		UTrack *trackA = a->getTrackByName(bones[i]);
		UTrack *trackB = b->getTrackByName(bones[i]);
		CQuat quatA, quatB;
		if (trackA && trackB && trackA->interpolate((TAnimationTime)timeA, quatA) && trackB->interpolate((TAnimationTime)timeB, quatB))
		{
			const float dot = fabsf(quatA.x * quatB.x + quatA.y * quatB.y + quatA.z * quatB.z + quatA.w * quatB.w);
			sum += 2.f * acosf(std::min(dot, 1.f));
		}
	}
	return sum;
}
