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
#include "nel/3d/u_particle_system_instance.h"
#include "nel/3d/u_point_light.h"
#include "nel/3d/u_scene.h"
#include "nel/misc/aabbox.h"
#include "nel/misc/command.h"
#include "nel/misc/file.h"
#include "nel/misc/matrix.h"
#include "nel/misc/path.h"
#include "nel/misc/sheet_id.h"

#include "client_sheets/item_sheet.h"
#include "sheet_manager.h"
#include "string_manager_client.h"
#include "user_entity.h"
#include "character_cl.h"
#include "client_cfg.h"
#include "global.h"
#include "weather.h"
#include "light_cycle_manager.h"

#include <algorithm>
#include <map>
#include <vector>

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
		/// the lights: at most this many have a dynamic light at once (the nearest to the camera), within this distance (meters)
		const uint MaxActiveLights = 8;
		const float LightDistance = 90.f;
		/// the markers of the lights (Builder window open): at most this many, within this distance
		const uint MaxMarkers = 24;
		const float MarkerDistance = 60.f;
		/// the radius of the pick sphere of a light in the Builder (meters)
		const float LightPickRadius = 0.5f;

		/// the lights that belong to a model are lit within this distance of the camera (meters)
		const float LampDistance = 45.f;

		/// an effect (a particle system) or a light that belongs to the model of a sheet, in the space of the model: it moves with it
		struct SAttached
		{
			bool Light = false;
			std::string Shape; // of an effect
			NLMISC::CVector Pos;
			float Scale = 1.f; // of an effect
			CDecorMsg::SDecor LightData; // colour, radius, intensity, flicker and night flag of a light
		};

		struct SItem
		{
			CDecorMsg::SDecor Data;
			const std::vector<SAttached> *Attached = nullptr; // what belongs to the model, set with the instance
			std::vector<NL3D::UInstance> Effects;             // one for each of Attached, empty for a light
			std::vector<NL3D::UPointLight> Lamps;             // one for each of Attached, empty for an effect or when far
			NL3D::UInstance Instance;
			bool NoShape = false; // the sheet has no shape that loads: nothing to show
			NL3D::UPointLight Light;              // a light (Data.Kind 1): its dynamic light, empty when it is not one of the nearest
			NL3D::UParticleSystemInstance Marker; // a light: its marker in the Builder
		};

		std::map<uint32, SItem> Items;
		bool BuilderMarkers = false;
		NL3D::UScene *InstanceScene = nullptr; // the scene the instances belong to

		/**
		 * decor_effects.txt: the effects and lights of the models, read once. One per line, # starts a comment, positions in the
		 * space of the model:
		 *   <sheet> fx <shape.ps> <x> <y> <z> <scale>
		 *   <sheet> light <x> <y> <z> <r> <g> <b> <radius> <intensity> <flicker 0 none 1 candle 2 fire> <night only 0|1>
		 */
		const std::vector<SAttached> *attachedOf(const std::string &sheetName)
		{
			static std::map<std::string, std::vector<SAttached> > all;
			static bool loaded = false;
			if (!loaded)
			{
				loaded = true;
				const std::string path = CPath::lookup("decor_effects.txt", false, false, false);
				CIFile file;
				if (!path.empty() && file.open(path, true))
				{
					while (!file.eof())
					{
						char line[512];
						file.getline(line, sizeof(line));
						if (char *comment = strchr(line, '#'))
							*comment = 0;
						char name[128], kind[16], shape[128];
						int used = 0;
						if (sscanf(line, "%127s %15s%n", name, kind, &used) != 2)
							continue;
						SAttached a;
						bool ok = false;
						if (strcmp(kind, "fx") == 0)
						{
							ok = sscanf(line + used, "%127s %f %f %f %f", shape, &a.Pos.x, &a.Pos.y, &a.Pos.z, &a.Scale) == 5;
							a.Shape = ok ? shape : "";
						}
						else if (strcmp(kind, "light") == 0)
						{
							int cr, cg, cb, flicker, night;
							a.Light = true;
							ok = sscanf(line + used, "%f %f %f %d %d %d %f %f %d %d", &a.Pos.x, &a.Pos.y, &a.Pos.z, &cr, &cg, &cb,
								&a.LightData.Radius, &a.LightData.Intensity, &flicker, &night) == 10;
							if (ok)
							{
								a.LightData.R = (uint8)std::min(255, std::max(0, cr));
								a.LightData.G = (uint8)std::min(255, std::max(0, cg));
								a.LightData.B = (uint8)std::min(255, std::max(0, cb));
								a.LightData.Flicker = (uint8)flicker;
								a.LightData.NightOnly = night != 0;
							}
						}
						if (ok)
							all[NLMISC::toLowerAscii(std::string(name))].push_back(a);
						else
							nlwarning("Decor: bad line in decor_effects.txt: %s", line);
					}
				}
			}
			const std::map<std::string, std::vector<SAttached> >::const_iterator it = all.find(NLMISC::toLowerAscii(sheetName));
			return it == all.end() ? nullptr : &it->second;
		}

		/// the instances are gone with their scene (relog): forget the handles
		void checkScene()
		{
			if (InstanceScene != Scene)
			{
				for (std::map<uint32, SItem>::iterator it = Items.begin(); it != Items.end(); ++it)
				{
					it->second.Instance = nullptr;
					it->second.Light = nullptr;
					it->second.Marker = nullptr;
					it->second.Effects.clear();
					it->second.Lamps.clear();
				}
				InstanceScene = Scene;
			}
		}

		void deleteLamp(NL3D::UPointLight &lamp)
		{
			if (!lamp.empty() && Scene && Scene == InstanceScene)
				Scene->deletePointLight(lamp);
			lamp = nullptr;
		}

		void deleteInstance(SItem &item)
		{
			for (size_t i = 0; i < item.Effects.size(); ++i)
				if (!item.Effects[i].empty() && Scene && Scene == InstanceScene)
					Scene->deleteInstance(item.Effects[i]);
			item.Effects.clear();
			for (size_t i = 0; i < item.Lamps.size(); ++i)
				deleteLamp(item.Lamps[i]);
			item.Lamps.clear();
			if (!item.Instance.empty())
			{
				if (Scene && Scene == InstanceScene)
					Scene->deleteInstance(item.Instance);
				item.Instance = nullptr;
			}
		}

		void deleteLight(SItem &item)
		{
			const bool sceneOk = Scene && Scene == InstanceScene;
			if (!item.Light.empty())
			{
				if (sceneOk)
					Scene->deletePointLight(item.Light);
				item.Light = nullptr;
			}
			if (!item.Marker.empty())
			{
				if (sceneOk)
					Scene->deleteInstance(item.Marker);
				item.Marker = nullptr;
			}
		}

		bool isLight(const SItem &item)
		{
			return item.Data.Kind == 1;
		}

		/// a smooth pseudo random value in -1..1 that changes about freq times per second
		float flickerNoise(double seconds, float freq, float phase)
		{
			const double t = seconds * freq + phase;
			return 0.5f * sinf((float)(t * 6.2832)) + 0.3f * sinf((float)(t * 6.2832 * 2.3 + 1.7)) + 0.2f * sinf((float)(t * 6.2832 * 4.1 + 0.4));
		}

		/// the brightness (0..1) of a light now: its flicker, and the night level of the light cycle when it is for the night only
		float lightFactor(const CDecorMsg::SDecor &d, double seconds)
		{
			float f = 1.f;
			const float phase = (float)(d.Id % 97) * 0.37f;
			if (d.Flicker == 1) // candle: slow, shallow
				f = 1.f - 0.25f * (0.5f - 0.5f * flickerNoise(seconds, 1.3f, phase));
			else if (d.Flicker == 2) // fire: faster, deeper
				f = 1.f - 0.45f * (0.5f - 0.5f * flickerNoise(seconds, 2.6f, phase));
			if (d.NightOnly)
				f *= LightCycleManager.getLightLevel(); // 0 day, 1 night
			return f;
		}

		void setupLight(NL3D::UPointLight &light, const CDecorMsg::SDecor &d, double seconds)
		{
			const float f = lightFactor(d, seconds) * d.Intensity;
			NLMISC::CRGBA color;
			color.R = (uint8)std::min(255.f, d.R * f);
			color.G = (uint8)std::min(255.f, d.G * f);
			color.B = (uint8)std::min(255.f, d.B * f);
			color.A = 255;
			if (color.R == 0 && color.G == 0 && color.B == 0)
			{
				// a light that gives nothing costs nothing (a hidden light is not in the lists of the engine)
				if (!light.empty())
					light.hide();
				return;
			}
			if (light.empty())
			{
				light = Scene->createPointLight();
				if (light.empty())
					return;
				light.setInfluenceLightMap(false);
			}
			light.show();
			light.setPos(NLMISC::CVector(d.X, d.Y, d.Z));
			light.setColor(color);
			light.setupAttenuation(d.Radius * 0.35f, d.Radius);
		}

		void setupMarker(SItem &item)
		{
			if (item.Marker.empty())
			{
				NL3D::UInstance instance = Scene->createInstance(ClientCfg.SelectionFX);
				if (instance.empty())
					return;
				item.Marker.cast(instance);
				if (item.Marker.empty())
				{
					Scene->deleteInstance(instance);
					return;
				}
			}
			NLMISC::CMatrix m;
			m.identity();
			m.setPos(NLMISC::CVector(item.Data.X, item.Data.Y, item.Data.Z));
			m.setScale(LightPickRadius * 2.f);
			item.Marker.setTransformMode(NL3D::UTransformable::DirectMatrix);
			item.Marker.setMatrix(m);
			// a colour of the gradient of the FX that the targets and the selection of the Builder do not use
			item.Marker.setUserParam(0, 0.62f);
		}

		void updateLights()
		{
			// the nearest ones to the camera get a dynamic light and a marker
			const NLMISC::CVector cam = MainCam.getMatrix().getPos();
			std::vector<std::pair<float, SItem *> > closest;
			for (std::map<uint32, SItem>::iterator it = Items.begin(); it != Items.end(); ++it)
			{
				SItem &item = it->second;
				if (!isLight(item))
					continue;
				const float dist = (NLMISC::CVector(item.Data.X, item.Data.Y, item.Data.Z) - cam).norm();
				if (dist <= LightDistance + item.Data.Radius)
					closest.push_back(std::make_pair(dist, &item));
				else
					deleteLight(item);
			}
			std::sort(closest.begin(), closest.end());
			const double seconds = (double)NLMISC::CTime::getLocalTime() * 0.001;
			for (size_t i = 0; i < closest.size(); ++i)
			{
				SItem &item = *closest[i].second;
				if (i < MaxActiveLights)
				{
					setupLight(item.Light, item.Data, seconds);
				}
				else if (!item.Light.empty())
				{
					Scene->deletePointLight(item.Light);
					item.Light = nullptr;
				}
				if (BuilderMarkers && i < MaxMarkers && closest[i].first <= MarkerDistance)
				{
					setupMarker(item);
				}
				else if (!item.Marker.empty())
				{
					Scene->deleteInstance(item.Marker);
					item.Marker = nullptr;
				}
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
			const NLMISC::CMatrix pose = poseMatrix(item.Data);
			item.Instance.setMatrix(pose);
			for (size_t i = 0; i < item.Effects.size(); ++i)
			{
				if (item.Effects[i].empty())
					continue;
				NLMISC::CMatrix m = pose;
				m.setPos(pose * (*item.Attached)[i].Pos);
				m.scale((*item.Attached)[i].Scale);
				item.Effects[i].setTransformMode(NL3D::UTransformable::DirectMatrix);
				item.Effects[i].setMatrix(m);
			}
		}

		/// the lights that belong to the models near the camera, where the models are now
		void updateLamps()
		{
			const NLMISC::CVector cam = MainCam.getMatrix().getPos();
			const double seconds = (double)NLMISC::CTime::getLocalTime() * 0.001;
			uint lit = 0;
			for (std::map<uint32, SItem>::iterator it = Items.begin(); it != Items.end(); ++it)
			{
				SItem &item = it->second;
				if (item.Lamps.empty())
					continue;
				const NLMISC::CMatrix pose = poseMatrix(item.Data);
				for (size_t i = 0; i < item.Lamps.size(); ++i)
				{
					const SAttached &a = (*item.Attached)[i];
					if (!a.Light)
						continue;
					const NLMISC::CVector pos = pose * a.Pos;
					if (lit >= MaxActiveLights || (pos - cam).norm() > LampDistance)
					{
						deleteLamp(item.Lamps[i]);
						continue;
					}
					++lit;
					CDecorMsg::SDecor d = a.LightData;
					d.Id = item.Data.Id + (uint32)i * 31; // each has its own flicker
					d.X = pos.x;
					d.Y = pos.y;
					d.Z = pos.z;
					d.Radius *= item.Data.Scale;
					setupLight(item.Lamps[i], d, seconds);
				}
			}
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
			item.Attached = attachedOf(item.Data.Sheet);
			if (item.Attached)
			{
				item.Effects.resize(item.Attached->size());
				item.Lamps.resize(item.Attached->size());
				for (size_t i = 0; i < item.Attached->size(); ++i)
					if (!(*item.Attached)[i].Light)
						item.Effects[i] = Scene->createInstance((*item.Attached)[i].Shape);
			}
			applyPose(item);
			return true;
		}

		void setItem(const CDecorMsg::SDecor &d)
		{
			SItem &item = Items[d.Id];
			const bool sheetChanged = item.Data.Sheet != d.Sheet || item.Data.Kind != d.Kind;
			if (item.Data.Kind != d.Kind)
				deleteLight(item);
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
		deleteLight(it->second);
		Items.erase(it);
	}

	void clear()
	{
		checkScene();
		for (std::map<uint32, SItem>::iterator it = Items.begin(); it != Items.end(); ++it)
		{
			deleteInstance(it->second);
			deleteLight(it->second);
		}
		Items.clear();
	}

	void update()
	{
		checkScene();
		if (Items.empty() || !Scene || !UserEntity)
			return;
		updateLights();
		updateLamps();
		const NLMISC::CVector player = UserEntity->pos().asVector();
		uint created = 0;
		for (std::map<uint32, SItem>::iterator it = Items.begin(); it != Items.end(); ++it)
		{
			SItem &item = it->second;
			if (isLight(item))
				continue;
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

	/// the distance along the ray at which it enters the sphere, < 0 if it misses
	static float raySphere(const NLMISC::CVector &center, float radius, const NLMISC::CVector &start, const NLMISC::CVector &dir)
	{
		const NLMISC::CVector oc = start - center;
		const float b = oc * dir;
		const float c = oc * oc - radius * radius;
		const float disc = b * b - c;
		if (disc < 0.f)
			return -1.f;
		const float t = -b - sqrtf(disc);
		return t >= 0.f ? t : (c <= 0.f ? 0.f : -1.f);
	}

	uint32 pick(const NLMISC::CVector &start, const NLMISC::CVector &dir, float maxDist)
	{
		uint32 best = 0;
		float bestT = maxDist;
		for (std::map<uint32, SItem>::const_iterator it = Items.begin(); it != Items.end(); ++it)
		{
			if (isLight(it->second))
			{
				// the lights are invisible: only the ones with a marker (Builder window open) can be picked
				if (!BuilderMarkers || it->second.Marker.empty())
					continue;
				const float t = raySphere(NLMISC::CVector(it->second.Data.X, it->second.Data.Y, it->second.Data.Z), LightPickRadius, start, dir);
				if (t >= 0.f && t <= bestT)
				{
					bestT = t;
					best = it->first;
				}
				continue;
			}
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

	void pickAll(const NLMISC::CVector &start, const NLMISC::CVector &dir, float maxDist, std::vector<uint32> &ids)
	{
		ids.clear();
		for (std::map<uint32, SItem>::const_iterator it = Items.begin(); it != Items.end(); ++it)
		{
			float t;
			if (isLight(it->second))
			{
				if (!BuilderMarkers || it->second.Marker.empty())
					continue;
				t = raySphere(NLMISC::CVector(it->second.Data.X, it->second.Data.Y, it->second.Data.Z), LightPickRadius, start, dir);
			}
			else
			{
				NLMISC::CAABBox box;
				if (!localBox(it->second, box))
					continue;
				t = rayBox(it->second, box, start, dir);
			}
			if (t >= 0.f && t <= maxDist)
				ids.push_back(it->first);
		}
	}

	bool bounds(uint32 id, NLMISC::CVector &center, NLMISC::CVector &halfSize)
	{
		std::map<uint32, SItem>::const_iterator it = Items.find(id);
		if (it == Items.end())
			return false;
		if (isLight(it->second))
		{
			center = NLMISC::CVector(it->second.Data.X, it->second.Data.Y, it->second.Data.Z);
			halfSize = NLMISC::CVector(LightPickRadius, LightPickRadius, LightPickRadius);
			return true;
		}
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

	void setBuilderMarkers(bool on)
	{
		if (BuilderMarkers == on)
			return;
		BuilderMarkers = on;
		if (!on)
		{
			checkScene();
			for (std::map<uint32, SItem>::iterator it = Items.begin(); it != Items.end(); ++it)
			{
				if (!it->second.Marker.empty() && Scene && Scene == InstanceScene)
					Scene->deleteInstance(it->second.Marker);
				it->second.Marker = nullptr;
			}
		}
	}

	void lightCounts(size_t &known, size_t &active)
	{
		known = 0;
		active = 0;
		for (std::map<uint32, SItem>::const_iterator it = Items.begin(); it != Items.end(); ++it)
		{
			if (!isLight(it->second))
				continue;
			++known;
			if (!it->second.Light.empty())
				++active;
		}
	}
}

NLMISC_COMMAND(decorInfo, "Classic+ decorations: how many the client knows and shows", "")
{
	size_t known = 0, shown = 0;
	CDecorClient::counts(known, shown);
	size_t lights = 0, activeLights = 0;
	CDecorClient::lightCounts(lights, activeLights);
	log.displayNL("%u decorations known, %u with an instance; %u lights, %u with a dynamic light", (uint)known, (uint)shown, (uint)lights, (uint)activeLights);
	return true;
}
