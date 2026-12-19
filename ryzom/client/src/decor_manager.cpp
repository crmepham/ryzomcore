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
#include "decor_manager.h"

#include "nel/3d/u_instance.h"
#include "nel/3d/u_scene.h"
#include "nel/misc/aabbox.h"
#include "nel/misc/command.h"
#include "nel/misc/matrix.h"
#include "nel/misc/sheet_id.h"

#include "client_sheets/item_sheet.h"
#include "sheet_manager.h"
#include "string_manager_client.h"
#include "user_entity.h"
#include "character_cl.h"

#include <map>

using namespace NLMISC;

namespace CDecorClient
{
	namespace
	{
		/// the instances exist within this distance (meters, 2D) of the player, and go beyond the second one
		const float ShowDistance = 140.f;
		const float HideDistance = 180.f;
		/// at most this many instances are made in one frame (the shape files are read when they are made)
		const uint MaxCreatePerFrame = 4;
		/// the smallest half size of a pick box: tiny items can still be clicked
		const float MinPickHalf = 0.15f;

		struct SItem
		{
			CDecorMsg::SDecor Data;
			NL3D::UInstance Instance;
			bool NoShape = false; // the sheet has no shape that loads: nothing to show
		};

		std::map<uint32, SItem> Items;
		NL3D::UScene *InstanceScene = nullptr; // the scene the instances belong to

		/// the instances are gone with their scene (relog): forget the handles
		void checkScene()
		{
			if (InstanceScene != Scene)
			{
				for (std::map<uint32, SItem>::iterator it = Items.begin(); it != Items.end(); ++it)
					it->second.Instance = nullptr;
				InstanceScene = Scene;
			}
		}

		void deleteInstance(SItem &item)
		{
			if (!item.Instance.empty())
			{
				if (Scene && Scene == InstanceScene)
					Scene->deleteInstance(item.Instance);
				item.Instance = nullptr;
			}
		}

		NLMISC::CMatrix poseMatrix(const CDecorMsg::SDecor &d)
		{
			// translation, then yaw around Z, pitch around X (the right of the item), roll around Y (its front), then the scale
			NLMISC::CMatrix m;
			m.identity();
			m.setPos(NLMISC::CVector(d.X, d.Y, d.Z));
			m.rotateZ(d.Yaw * (float)(NLMISC::Pi / 180.0));
			m.rotateX(d.Pitch * (float)(NLMISC::Pi / 180.0));
			m.rotateY(d.Roll * (float)(NLMISC::Pi / 180.0));
			m.scale(d.Scale);
			return m;
		}

		void applyPose(SItem &item)
		{
			if (item.Instance.empty())
				return;
			item.Instance.setTransformMode(NL3D::UTransformable::DirectMatrix);
			item.Instance.setMatrix(poseMatrix(item.Data));
		}

		bool createInstance(SItem &item)
		{
			if (!Scene || item.NoShape)
				return false;
			const CSheetId id(item.Data.Sheet);
			const CItemSheet *sheet = id == CSheetId::Unknown ? nullptr : dynamic_cast<const CItemSheet *>(SheetMngr.get(id));
			const std::string shape = sheet ? sheet->getShape() : std::string();
			if (shape.empty())
			{
				item.NoShape = true;
				return false;
			}
			item.Instance = Scene->createInstance(shape);
			if (item.Instance.empty())
			{
				item.NoShape = true;
				nlwarning("Decor: cannot load the shape '%s' of %s", shape.c_str(), item.Data.Sheet.c_str());
				return false;
			}
			if (item.Data.Color >= 0)
				item.Instance.selectTextureSet((uint)item.Data.Color);
			applyPose(item);
			return true;
		}

		void setItem(const CDecorMsg::SDecor &d)
		{
			SItem &item = Items[d.Id];
			const bool sheetChanged = item.Data.Sheet != d.Sheet;
			const bool colorChanged = item.Data.Color != d.Color;
			item.Data = d;
			if (sheetChanged)
			{
				deleteInstance(item);
				item.NoShape = false;
			}
			else if (colorChanged && !item.Instance.empty())
			{
				deleteInstance(item); // remade with the new colour
			}
			applyPose(item);
		}
	}

	void list(const CDecorMsg::SDecor *first, size_t count, bool replace)
	{
		checkScene();
		if (replace)
			clear();
		checkScene();
		for (size_t i = 0; i < count; ++i)
			setItem(first[i]);
	}

	void set(const CDecorMsg::SDecor &decor)
	{
		checkScene();
		setItem(decor);
	}

	void remove(uint32 id)
	{
		checkScene();
		std::map<uint32, SItem>::iterator it = Items.find(id);
		if (it == Items.end())
			return;
		deleteInstance(it->second);
		Items.erase(it);
	}

	void clear()
	{
		checkScene();
		for (std::map<uint32, SItem>::iterator it = Items.begin(); it != Items.end(); ++it)
			deleteInstance(it->second);
		Items.clear();
	}

	void update()
	{
		checkScene();
		if (Items.empty() || !Scene || !UserEntity)
			return;
		const NLMISC::CVector player = UserEntity->pos().asVector();
		uint created = 0;
		for (std::map<uint32, SItem>::iterator it = Items.begin(); it != Items.end(); ++it)
		{
			SItem &item = it->second;
			const float dx = item.Data.X - player.x;
			const float dy = item.Data.Y - player.y;
			const float dist2 = dx * dx + dy * dy;
			if (item.Instance.empty())
			{
				if (dist2 <= ShowDistance * ShowDistance && created < MaxCreatePerFrame && !item.NoShape)
				{
					if (createInstance(item))
						++created;
					else if (item.NoShape)
						++created; // a failed load costs time too
				}
			}
			else if (dist2 > HideDistance * HideDistance)
			{
				deleteInstance(item);
			}
		}
	}

	bool get(uint32 id, CDecorMsg::SDecor &decor)
	{
		std::map<uint32, SItem>::const_iterator it = Items.find(id);
		if (it == Items.end())
			return false;
		decor = it->second.Data;
		return true;
	}

	void preview(const CDecorMsg::SDecor &decor)
	{
		std::map<uint32, SItem>::iterator it = Items.find(decor.Id);
		if (it == Items.end())
			return;
		it->second.Data = decor;
		applyPose(it->second);
	}

	/// the box of an instance in its own space, with the minimum size
	static bool localBox(const SItem &item, NLMISC::CAABBox &box)
	{
		if (item.Instance.empty())
			return false;
		item.Instance.getShapeAABBox(box);
		NLMISC::CVector half = box.getHalfSize();
		if (half.x <= 0.f && half.y <= 0.f && half.z <= 0.f)
			half = NLMISC::CVector(MinPickHalf, MinPickHalf, MinPickHalf);
		// the pick box is never thinner than MinPickHalf (world meters, whatever the scale)
		const float s = item.Data.Scale > 0.01f ? item.Data.Scale : 0.01f;
		const float minLocal = MinPickHalf / s;
		half.x = std::max(half.x, minLocal);
		half.y = std::max(half.y, minLocal);
		half.z = std::max(half.z, minLocal);
		box.setCenter(box.getCenter());
		box.setHalfSize(half);
		return true;
	}

	/// the distance along the ray at which it enters the box (slab test in the space of the item), < 0 if it misses
	static float rayBox(const SItem &item, const NLMISC::CAABBox &box, const NLMISC::CVector &start, const NLMISC::CVector &dir)
	{
		NLMISC::CMatrix inv = poseMatrix(item.Data);
		inv.invert();
		const NLMISC::CVector s = inv * start;
		const NLMISC::CVector d = inv.mulVector(dir);
		const NLMISC::CVector c = box.getCenter();
		const NLMISC::CVector h = box.getHalfSize();
		float tmin = 0.f, tmax = 1e9f;
		const float so[3] = { s.x - c.x, s.y - c.y, s.z - c.z };
		const float dd[3] = { d.x, d.y, d.z };
		const float hh[3] = { h.x, h.y, h.z };
		for (int a = 0; a < 3; ++a)
		{
			if (fabsf(dd[a]) < 1e-9f)
			{
				if (fabsf(so[a]) > hh[a])
					return -1.f;
				continue;
			}
			float t1 = (-hh[a] - so[a]) / dd[a];
			float t2 = (hh[a] - so[a]) / dd[a];
			if (t1 > t2)
				std::swap(t1, t2);
			tmin = std::max(tmin, t1);
			tmax = std::min(tmax, t2);
			if (tmin > tmax)
				return -1.f;
		}
		return tmin;
	}

	uint32 pick(const NLMISC::CVector &start, const NLMISC::CVector &dir, float maxDist)
	{
		uint32 best = 0;
		float bestT = maxDist;
		for (std::map<uint32, SItem>::const_iterator it = Items.begin(); it != Items.end(); ++it)
		{
			NLMISC::CAABBox box;
			if (!localBox(it->second, box))
				continue;
			const float t = rayBox(it->second, box, start, dir);
			if (t >= 0.f && t <= bestT)
			{
				bestT = t;
				best = it->first;
			}
		}
		return best;
	}

	bool bounds(uint32 id, NLMISC::CVector &center, NLMISC::CVector &halfSize)
	{
		std::map<uint32, SItem>::const_iterator it = Items.find(id);
		if (it == Items.end())
			return false;
		NLMISC::CAABBox box;
		if (!localBox(it->second, box))
			return false;
		// the world box of the 8 corners
		const NLMISC::CMatrix m = poseMatrix(it->second.Data);
		const NLMISC::CVector c = box.getCenter(), h = box.getHalfSize();
		NLMISC::CVector lo(1e9f, 1e9f, 1e9f), hi(-1e9f, -1e9f, -1e9f);
		for (int i = 0; i < 8; ++i)
		{
			const NLMISC::CVector p = m * NLMISC::CVector(c.x + ((i & 1) ? h.x : -h.x), c.y + ((i & 2) ? h.y : -h.y), c.z + ((i & 4) ? h.z : -h.z));
			lo.x = std::min(lo.x, p.x); lo.y = std::min(lo.y, p.y); lo.z = std::min(lo.z, p.z);
			hi.x = std::max(hi.x, p.x); hi.y = std::max(hi.y, p.y); hi.z = std::max(hi.z, p.z);
		}
		center = (lo + hi) * 0.5f;
		halfSize = (hi - lo) * 0.5f;
		return true;
	}

	std::string itemName(const std::string &sheet)
	{
		const CSheetId id(sheet);
		if (id == CSheetId::Unknown)
			return std::string();
		const char *n = STRING_MANAGER::CStringManagerClient::getItemLocalizedName(id);
		return n != nullptr ? n : "";
	}

	void counts(size_t &known, size_t &shown)
	{
		known = Items.size();
		shown = 0;
		for (std::map<uint32, SItem>::const_iterator it = Items.begin(); it != Items.end(); ++it)
			if (!it->second.Instance.empty())
				++shown;
	}
}

NLMISC_COMMAND(decorInfo, "Classic+ decorations: how many the client knows and shows", "")
{
	size_t known = 0, shown = 0;
	CDecorClient::counts(known, shown);
	log.displayNL("%u decorations known, %u with an instance", (uint)known, (uint)shown);
	return true;
}
