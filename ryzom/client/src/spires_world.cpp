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
#include "spires_world.h"

#include "game_share/msg_client_server.h"
#include "game_share/spire_defs.h"
#include "global.h"
#include "entities.h"
#include "pacs_client.h"
#include "user_entity.h"

#include "nel/3d/u_camera.h"
#include "nel/3d/u_driver.h"
#include "nel/3d/u_instance.h"
#include "nel/3d/u_scene.h"
#include "nel/gui/lua_manager.h"
#include "nel/pacs/u_move_container.h"
#include "nel/pacs/u_move_primitive.h"

using namespace NLMISC;

namespace CSpiresWorld
{
	namespace
	{
		const float ShowDistance = 300.f;
		const float HideDistance = 340.f;
		/// the height is looked at again when the player is this near
		const float SnapDistance = 80.f;
		/// milliseconds between two looks at the ground, which is loaded little by little (it is known at about 200 m)
		const TTime GroundMs = 500;
		const float PickDistance = 100.f;
		/// how near the player walks when the spire is used
		const double UseDistance = 5.0;
		/// of the plinth, and the room a player must have before it becomes solid (it can appear on somebody)
		const float Radius = 3.2f;
		const float FreeDistance = Radius + 1.5f;
		const float Height = 12.f;
		/// what the mouse can point at: the plinth alone, the plinth with its swirl, a standing spire
		const float PickRadius = 3.4f, PickClosed = 5.5f, PickReady = 11.f, PickStanding = 17.f;

		struct SSpire
		{
			uint8 What = SpireWorldNothing;
			NL3D::UInstance Plinth; // a standing spire has none: its effect holds the plinth and the spire
			NL3D::UInstance Effect;
			bool Failed = false;    // a file is missing: not tried again until something changes
			CVector Pos;            // where it is shown
			TTime NextGround = 0;   // when the ground is looked at again
			NLPACS::UMovePrimitive *Primitive = nullptr;
			NLPACS::UMoveContainer *Container = nullptr;
		};

		/// The Spire Noticeboards of the capitals (Pyr, Yrkanis, Fairhaven, Zora; primitives/classicplus/spire_collectors_*.primitive):
		/// a small white swirl turns above each, so that they are seen from afar
		const float BoardPlaces[][2] = { { 18797.77f, -24410.45f }, { 4703.31f, -3288.69f }, { 17292.58f, -32928.54f }, { 8640.62f, -2879.77f } };
		const float BoardRadius = 3.f;    // the board is searched this near its place: other places use the same sheet
		const float MiniBase = 1.2f;      // where the swirl starts in spire_fx_ready_mini.ps (made for a plinth, outposts_v2/fx/swirl.cpp)
		const TTime BoardMs = 500;
		NL3D::UInstance MiniEffect; // the player sees one board at most
		TTime NextBoard = 0;

		SSpire Spires[NbSpireDefs];
		NL3D::UScene *InstanceScene = nullptr; // the scene the instances belong to

		/// The number of the effect of a bonus: spire_fx_ka_NN.ps for the Kami, spire_fx_ca_NN.ps for the Karavan (the same as in spires.lua)
		int effectOf(const char *bonus)
		{
			static const struct { const char *Bonus; int Effect; } table[] =
			{
				{ "TotemStatsHP", 1 }, { "TotemStatsSap", 2 }, { "TotemStatsSta", 3 }, { "TotemStatsFoc", 4 }, { "TotemRegenHP", 5 },
				{ "TotemRegenSap", 6 }, { "TotemRegenSta", 7 }, { "TotemRegenFoc", 8 }, { "TotemHarvestAgg", 9 }, { "TotemHarvestQty", 10 },
				{ "TotemHarvestZRs", 11 }, { "TotemCraftSuc", 12 }, { "TotemMiscMov", 13 }, { "TotemCombatRes", 14 }, { "TotemCombatPar", 15 },
				{ "TotemCombatCri", 16 }, { "TotemCombatMagOff", 17 }, { "TotemCombatMagDef", 18 }, { "TotemCombatMROff", 19 },
				{ "TotemCombatMRSpd", 20 }, { "TotemCombatDS", 21 }, { "TotemCombatPoZ", 21 }, { "TotemCombatArm", 22 }
			};
			for (size_t i = 0; i < sizeof(table) / sizeof(table[0]); ++i)
				if (strcmp(table[i].Bonus, bonus) == 0)
					return table[i].Effect;
			return 1;
		}

		void deleteInstance(NL3D::UInstance &instance)
		{
			if (!instance.empty() && Scene && Scene == InstanceScene)
				Scene->deleteInstance(instance);
			instance = nullptr;
		}

		void removePrimitive(SSpire &s)
		{
			// the container takes its primitives with it when it goes
			if (s.Primitive && s.Container == PACS && PACS)
				PACS->removePrimitive(s.Primitive);
			s.Primitive = nullptr;
			s.Container = nullptr;
		}

		void hide(SSpire &s)
		{
			deleteInstance(s.Plinth);
			deleteInstance(s.Effect);
			removePrimitive(s);
			s.Failed = false;
			s.NextGround = 0;
		}

		/// The ground under a spire, false when it is not loaded yet
		bool groundOf(const SSpireDef &def, CVector &pos)
		{
			pos.set((float)def.X, (float)def.Y, UserEntity->pos().z);
			return UserEntity->getCollisionEntity() && UserEntity->getCollisionEntity()->snapToGround(pos);
		}

		void place(SSpire &s, const CVector &pos)
		{
			s.Pos = pos;
			if (!s.Plinth.empty())
				s.Plinth.setPos(pos);
			if (!s.Effect.empty())
				s.Effect.setPos(pos);
		}

		void show(SSpire &s, const SSpireDef &def, const CVector &pos)
		{
			const bool plinth = s.What == SpireWorldReady || s.What == SpireWorldClosed;
			std::string effect = s.What == SpireWorldReady ? "spire_fx_ready.ps" : "";
			if (plinth)
				s.Plinth = Scene->createInstance("ge_pvp_spire_socle.shape");
			else
				effect = toString("spire_fx_%s_%02d.ps", s.What == SpireWorldKami ? "ka" : "ca", effectOf(def.Bonus));
			if (!effect.empty())
				s.Effect = Scene->createInstance(effect);
			if ((!effect.empty() && s.Effect.empty()) || (plinth && s.Plinth.empty()))
			{
				nlwarning("Spires: a model of '%s' is missing (%s)", def.Name, effect.c_str());
				s.Failed = true;
			}
			if (!s.Plinth.empty())
				s.Plinth.setTransformMode(NL3D::UTransformable::RotEuler);
			if (!s.Effect.empty())
				s.Effect.setTransformMode(NL3D::UTransformable::RotEuler);
			place(s, pos);
		}

		void hideMini()
		{
			deleteInstance(MiniEffect);
			NextBoard = 0;
		}

		/// The noticeboard near the player, null if none
		CEntityCL *findBoard()
		{
			static const CSheetId sheet("object_info_stele.creature");
			for (uint i = 0; i < EntitiesMngr.nbEntitiesAllocated(); ++i)
			{
				CEntityCL *entity = EntitiesMngr.entity(i);
				if (!entity || entity->sheetId() != sheet)
					continue;
				for (size_t k = 0; k < sizeof(BoardPlaces) / sizeof(BoardPlaces[0]); ++k)
				{
					const double dx = entity->pos().x - BoardPlaces[k][0], dy = entity->pos().y - BoardPlaces[k][1];
					if (dx * dx + dy * dy < BoardRadius * BoardRadius)
						return entity;
				}
			}
			return nullptr;
		}

		/// Shown while the spires are active (then the server names at least one place)
		void updateMini(TTime now)
		{
			if (now < NextBoard)
				return;
			bool active = false;
			for (uint i = 0; i < NbSpireDefs && !active; ++i)
				active = Spires[i].What != SpireWorldNothing;
			CEntityCL *board = active ? findBoard() : nullptr;
			if (!board)
			{
				hideMini();
				NextBoard = now + BoardMs;
				return;
			}
			NextBoard = now + BoardMs;
			if (MiniEffect.empty())
			{
				MiniEffect = Scene->createInstance("spire_fx_ready_mini.ps");
				if (!MiniEffect.empty())
					MiniEffect.setTransformMode(NL3D::UTransformable::RotEuler);
			}
			const CAABBox &box = board->selectBox();
			if (!MiniEffect.empty())
				MiniEffect.setPos(CVector(box.getCenter().x, box.getCenter().y, box.getMax().z - MiniBase));
		}

		void makeSolid(SSpire &s)
		{
			s.Primitive = PACS->addCollisionablePrimitive(dynamicWI, 1);
			if (!s.Primitive)
				return;
			s.Container = PACS;
			s.Primitive->setReactionType(NLPACS::UMovePrimitive::DoNothing);
			s.Primitive->setTriggerType(NLPACS::UMovePrimitive::NotATrigger);
			s.Primitive->setAbsorbtion(0);
			s.Primitive->setPrimitiveType(NLPACS::UMovePrimitive::_2DOrientedCylinder);
			s.Primitive->setRadius(Radius);
			s.Primitive->setHeight(Height);
			s.Primitive->setCollisionMask(MaskColNone);
			s.Primitive->setOcclusionMask(MaskColNpc);
			s.Primitive->setObstacle(true);
			s.Primitive->setGlobalPosition(s.Pos, dynamicWI);
			s.Primitive->insertInWorldImage(dynamicWI);
		}
	}

	void set(const CSpireWorldMsg &msg)
	{
		for (uint i = 0; i < NbSpireDefs; ++i)
		{
			if (Spires[i].What == msg.What[i])
				continue;
			hide(Spires[i]);
			Spires[i].What = msg.What[i];
		}
	}

	uint8 what(uint index)
	{
		return index < NbSpireDefs ? Spires[index].What : (uint8)SpireWorldNothing;
	}

	void update()
	{
		if (!Scene || !UserEntity)
			return;
		if (InstanceScene != Scene)
		{
			// the instances went with their scene
			for (uint i = 0; i < NbSpireDefs; ++i)
			{
				Spires[i].Plinth = nullptr;
				Spires[i].Effect = nullptr;
				removePrimitive(Spires[i]);
			}
			MiniEffect = nullptr;
			InstanceScene = Scene;
		}
		const CVector player = UserEntity->pos().asVector();
		const TTime now = CTime::getLocalTime();
		updateMini(now);
		for (uint i = 0; i < NbSpireDefs; ++i)
		{
			SSpire &s = Spires[i];
			if (s.What == SpireWorldNothing)
				continue;
			const SSpireDef &def = spireDefs()[i];
			const float dx = (float)def.X - player.x, dy = (float)def.Y - player.y;
			const float dist = sqrtf(dx * dx + dy * dy);
			const bool shown = !s.Plinth.empty() || !s.Effect.empty();
			if (dist > HideDistance)
			{
				if (shown || s.Primitive)
					hide(s);
				continue;
			}
			if (!shown)
			{
				CVector pos;
				if (dist > ShowDistance || s.Failed || now < s.NextGround)
					continue;
				s.NextGround = now + GroundMs;
				if (!groundOf(def, pos))
					continue;
				show(s, def, pos);
			}
			else if (dist <= SnapDistance && now >= s.NextGround)
			{
				CVector pos;
				s.NextGround = now + GroundMs;
				if (groundOf(def, pos) && fabsf(pos.z - s.Pos.z) > 0.05f)
				{
					place(s, pos);
					removePrimitive(s);
				}
			}
			if (s.Primitive && s.Container != PACS)
				removePrimitive(s);
			if (!s.Primitive && PACS && dist <= SnapDistance && dist >= FreeDistance)
				makeSolid(s);
		}
	}

	int underPos(float x, float y)
	{
		if (!Scene || Scene != InstanceScene || !Driver)
			return -1;
		int best = -1;
		float bestDist = PickDistance;
		CVector start, dir;
		bool ray = false;
		for (uint i = 0; i < NbSpireDefs; ++i)
		{
			const SSpire &s = Spires[i];
			if (s.Plinth.empty() && s.Effect.empty())
				continue;
			const float dist = (s.Pos - MainCam.getMatrix().getPos()).norm();
			if (dist > bestDist)
				continue;
			if (!ray)
			{
				ray = true;
				Driver->getViewport().getRayWithPoint(x, y, start, dir, MainCam.getMatrix(), MainCam.getFrustum());
				dir.normalize();
			}
			const float height = s.What == SpireWorldClosed ? PickClosed : s.What == SpireWorldReady ? PickReady : PickStanding;
			CAABBox box;
			box.setMinMax(s.Pos - CVector(PickRadius, PickRadius, 0.f), s.Pos + CVector(PickRadius, PickRadius, height));
			if (!box.intersect(start, start + dir * (PickDistance + 20.f)))
				continue;
			best = (int)i;
			bestDist = dist;
		}
		return best;
	}

	void walkTo(int index)
	{
		if (index >= 0 && index < (int)NbSpireDefs && UserEntity)
			UserEntity->moveToSpire((uint)index, CVectorD(spireDefs()[index].X, spireDefs()[index].Y, 0.0), UseDistance);
	}

	void open(int index)
	{
		CLuaManager::getInstance().executeLuaScript(toString("game:spiresShow(%d)", index + 1), true);
	}

	void removeInstances()
	{
		for (uint i = 0; i < NbSpireDefs; ++i)
			hide(Spires[i]);
		hideMini();
	}

	void clear()
	{
		removeInstances();
		for (uint i = 0; i < NbSpireDefs; ++i)
			Spires[i].What = SpireWorldNothing;
	}
}
