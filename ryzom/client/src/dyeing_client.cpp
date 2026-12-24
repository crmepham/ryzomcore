// Classic+ armour dyeing (client side), see dyeing_client.h

#include "stdpch.h"
#include "dyeing_client.h"

#include "game_share/dyeing.h"
#include "game_share/generic_xml_msg_mngr.h"
#include "game_share/inventories.h"
#include "game_share/item_infos.h"
#include "game_share/item_type.h"
#include "game_share/item_family.h"
#include "game_share/rm_family.h"
#include "game_share/character_summary.h"
#include "game_share/client_action_type.h"
#include "game_share/player_visual_properties.h"
#include "interface_v3/interface_manager.h"
#include "interface_v3/inventory_manager.h"
#include "nel/gui/ctrl_button.h"
#include "interface_v3/action_handler_help.h"
#include "interface_v3/character_3d.h"
#include "client_sheets/item_sheet.h"
#include "sheet_manager.h"
#include "net_manager.h"
#include "string_manager_client.h"
#include "user_entity.h"
#include "game_share/visual_slot_manager.h"

#include "nel/misc/i18n.h"
#include "nel/gui/lua_ihm.h"
#include "nel/gui/lua_manager.h"
#include "nel/gui/lua_helper.h"
#include "nel/gui/lua_object.h"
#include "nel/gui/db_manager.h"
#include "nel/gui/widget_manager.h"
#include "nel/gui/interface_group.h"

using namespace std;
using namespace NLMISC;
using namespace NLGUI;

namespace CDyeingClient
{
	/// a row of the window that has no piece, a slot of a message that is not used
	static const uint16 NoSlot = 65535;
	/// the window closes when the player walks this far (metres) from where it was opened
	static const float LeaveDistance = 6.f;
	static const char *WindowId = "ui:interface:dye_master";

	/// pieces of a set, in the order of the rows of the window
	enum TPart { PartHelmet = 0, PartVest, PartSleeves, PartGloves, PartTrousers, PartBoots, NbParts };

	struct SVat
	{
		uint16	Slot;
		uint8	Colour;
		TTime	End;		// local time (ms)
	};

	static uint8		Recipes[DYEING::RecipeSetBytes] = { 0 };	// the ones the character has made, a bit per index
	static uint32		VatSeconds = DYEING::DefaultVatSeconds;
	static uint32		DippingSeconds = DYEING::DefaultDippingSeconds;
	static vector<SVat>	Vat;
	static set<vector<uint32> >	PigmentRecipes;	// the sheets of the raw materials of each, as sent
	static map<uint, uint32>	Use;	// bag slot -> what the open window takes of it
	static uint32		StateStamp = 0;		// changes with each STATE received
	static uint32		InfoStamp = 0;		// changes with each item info received
	static uint32		ShownMinutes = 0;	// sum of the minutes left of the vat, to refresh the item windows
	static bool			OpenPosSet = false;
	static CVectorD		OpenPos;

	static CCDBNodeLeaf *dbLeaf(const string &path, bool create = false)
	{
		return NLGUI::CDBManager::getInstance()->getDbProp(path, create);
	}

	static sint32 dbValue(const string &path)
	{
		CCDBNodeLeaf *l = dbLeaf(path);
		return l ? l->getValue32() : 0;
	}

	static void setLeaf(const string &path, sint32 value)
	{
		CCDBNodeLeaf *l = dbLeaf(path, true);
		if (l)
			l->setValue32(value);
	}

	static string bagPath(uint slot, const char *leaf)
	{
		return "SERVER:INVENTORY:BAG:" + toString(slot) + ":" + leaf;
	}

	static const CItemSheet *bagItem(sint32 slot, uint32 *sheetId = NULL)
	{
		if (slot < 0 || slot >= (sint32)MAX_BAGINV_ENTRIES)
			return NULL;
		const uint32 sheet = (uint32)dbValue(bagPath(slot, "SHEET"));
		if (sheetId)
			*sheetId = sheet;
		if (sheet == 0)
			return NULL;
		return dynamic_cast<const CItemSheet *>(SheetMngr.get(CSheetId(sheet)));
	}

	/// the row of an armour piece that can be dyed (its sheet takes the colour of the item), else -1
	static sint dyeablePart(const CItemSheet *item)
	{
		if (!item || item->Family != ITEMFAMILY::ARMOR || item->Color != -1)
			return -1;
		switch (item->ItemType)
		{
		case ITEM_TYPE::HEAVY_HELMET:
			return PartHelmet;
		case ITEM_TYPE::LIGHT_VEST: case ITEM_TYPE::MEDIUM_VEST: case ITEM_TYPE::HEAVY_VEST:
			return PartVest;
		case ITEM_TYPE::LIGHT_SLEEVES: case ITEM_TYPE::MEDIUM_SLEEVES: case ITEM_TYPE::HEAVY_SLEEVES:
			return PartSleeves;
		case ITEM_TYPE::LIGHT_GLOVES: case ITEM_TYPE::MEDIUM_GLOVES: case ITEM_TYPE::HEAVY_GLOVES:
			return PartGloves;
		case ITEM_TYPE::LIGHT_PANTS: case ITEM_TYPE::MEDIUM_PANTS: case ITEM_TYPE::HEAVY_PANTS:
			return PartTrousers;
		case ITEM_TYPE::LIGHT_BOOTS: case ITEM_TYPE::MEDIUM_BOOTS: case ITEM_TYPE::HEAVY_BOOTS:
			return PartBoots;
		default:
			return -1;
		}
	}

	bool hasVat()
	{
		return !Vat.empty();
	}

	bool getVat(uint bagSlot, uint8 &colour, uint32 &secondsLeft)
	{
		for (uint i = 0; i < Vat.size(); ++i)
		{
			if (Vat[i].Slot == bagSlot)
			{
				const TTime now = CTime::getLocalTime();
				colour = Vat[i].Colour;
				secondsLeft = Vat[i].End > now ? (uint32)((Vat[i].End - now + 999) / 1000) : 0;
				return true;
			}
		}
		return false;
	}

	bool hasUse()
	{
		return !Use.empty();
	}

	bool getUse(uint bagSlot, uint32 &quantity)
	{
		const map<uint, uint32>::const_iterator it = Use.find(bagSlot);
		if (it == Use.end())
			return false;
		quantity = it->second;
		return true;
	}

	const string &colourName(uint8 colour)
	{
		return CI18N::get("uiDyeColor" + toString((uint)colour));
	}

	string vatRequirement(const CSheetId &sheet)
	{
		DYEING::CSheetInfo info;
		if (!DYEING::getSheetInfo(sheet, info) || info.Kind != DYEING::SheetDye || DYEING::isBasicColor(info.Color))
			return string();
		string text = CI18N::get("uiDyeNeedsVat");
		strFindReplace(text, "%time", durationText(DYEING::batchSeconds(VatSeconds, 1)));
		return text;
	}

	string durationText(uint32 seconds)
	{
		string text;
		if (seconds >= 3600)
		{
			const uint32 minutes = (seconds + 59) / 60;
			text = CI18N::get(minutes == 60 ? "uiDyeOneHour" : minutes % 60 ? "uiDyeHoursMinutes" : "uiDyeHours");
			strFindReplace(text, "%h", toString(minutes / 60));
			strFindReplace(text, "%m", toString(minutes % 60));
		}
		else if (seconds >= 60)
		{
			text = CI18N::get("uiDyeMinutes");
			strFindReplace(text, "%m", toString((seconds + 59) / 60));
		}
		else
		{
			text = CI18N::get("uiDyeSeconds");
			strFindReplace(text, "%s", toString(seconds));
		}
		return text;
	}

	static void callLua(const string &call)
	{
		CLuaManager::getInstance().executeLuaScript("if DyeMaster ~= nil then DyeMaster:" + call + " end", false);
	}

	void initDb()
	{
		setLeaf("UI:TEMP:DYE_EMPTY:SHEET", 0);
	}

	void clear()
	{
		fill(Recipes, Recipes + DYEING::RecipeSetBytes, (uint8)0);
		VatSeconds = DYEING::DefaultVatSeconds;
		DippingSeconds = DYEING::DefaultDippingSeconds;
		Vat.clear();
		PigmentRecipes.clear();
		Use.clear();
		OpenPosSet = false;
		++StateStamp;
	}

	// ***** messages

	static bool startMessage(const char *name, CBitMemStream &out)
	{
		if (!GenericMsgHeaderMngr.pushNameToStream(name, out))
		{
			nlwarning("%s: unknown message name", name);
			return false;
		}
		return true;
	}

	static void sendEmpty(const char *name)
	{
		CBitMemStream out;
		if (startMessage(name, out))
			NetMngr.push(out);
	}

	/// the fixed formats of msg.xml: count values, the ones not given are the unused marker
	static void sendValues(const char *name, const vector<uint16> &values, uint count)
	{
		CBitMemStream out;
		if (!startMessage(name, out))
			return;
		for (uint i = 0; i < count; ++i)
		{
			uint16 v = i < values.size() ? values[i] : NoSlot;
			out.serial(v);
		}
		NetMngr.push(out);
	}

	void impulseState(CBitMemStream &impulse)
	{
		uint8 n = 0;
		for (uint i = 0; i < DYEING::RecipeSetBytes; ++i)
			impulse.serial(Recipes[i]);
		impulse.serial(VatSeconds);
		impulse.serial(DippingSeconds);
		impulse.serial(n);
		const TTime now = CTime::getLocalTime();
		Vat.clear();
		for (uint i = 0; i < n; ++i)
		{
			SVat v;
			uint32 left = 0;
			impulse.serial(v.Slot);
			impulse.serial(v.Colour);
			impulse.serial(left);
			v.End = now + (TTime)left * 1000;
			Vat.push_back(v);
		}
		++StateStamp;
		CInterfaceHelp::refreshItemWindows(0);
		callLua("onState()");
	}

	void impulsePigmentRecipes(CBitMemStream &impulse)
	{
		uint8 flags = 0;
		uint16 count = 0;
		impulse.serial(flags);
		impulse.serial(count);
		vector<vector<uint32> > recipes;
		for (uint i = 0; i < count; ++i)
		{
			uint8 size = 0;
			impulse.serial(size);
			// a grinding has no more stacks than this
			if (size == 0 || size > DYEING::MaxGrindStacks)
			{
				nlwarning("DYEING:PIGMENT_RECIPES: a recipe of %u materials", (uint)size);
				return;
			}
			vector<uint32> sheets(size);
			for (uint j = 0; j < size; ++j)
				impulse.serial(sheets[j]);
			recipes.push_back(sheets);
		}
		if (flags & DYEING::RecipesReplace)
			PigmentRecipes.clear();
		PigmentRecipes.insert(recipes.begin(), recipes.end());
		++StateStamp;
		callLua("onState()");
	}

	void impulseResult(CBitMemStream &impulse)
	{
		uint8 action = 0, ok = 0, colour = 0, firstDiscovery = 0;
		uint16 quantity = 0;
		impulse.serial(action);
		impulse.serial(ok);
		impulse.serial(colour);
		impulse.serial(firstDiscovery);
		impulse.serial(quantity);
		callLua(toString("onResult(%u, %s, %u, %s, %u)", (uint)action, ok ? "true" : "false", (uint)colour, firstDiscovery ? "true" : "false", (uint)quantity));
	}

	void open()
	{
		// OPEN stops a dipping in progress: the window is only shown again then
		if (!(dbValue("SERVER:USER:ACT_TYPE") == CLIENT_ACTION_TYPE::Dye && dbValue("SERVER:USER:ACT_TEND") != 0))
			sendEmpty("DYEING:OPEN");
		OpenPosSet = UserEntity != NULL;
		if (OpenPosSet)
			OpenPos = UserEntity->pos();
		callLua("open()");
	}

	void update()
	{
		// the window belongs to the Dye Master: it closes when the player walks away
		if (OpenPosSet && UserEntity != NULL)
		{
			CInterfaceGroup *window = dynamic_cast<CInterfaceGroup *>(CWidgetManager::getInstance()->getElementFromId(WindowId));
			if (!window || !window->getActive())
				OpenPosSet = false;
			else if ((UserEntity->pos() - OpenPos).norm() > LeaveDistance)
			{
				OpenPosSet = false;
				window->setActive(false);
			}
		}

		// the open item windows follow the countdown
		if (Vat.empty())
			return;
		uint32 minutes = 0;
		uint8 colour;
		uint32 left;
		for (uint i = 0; i < Vat.size(); ++i)
		{
			if (getVat(Vat[i].Slot, colour, left))
				minutes += (left + 59) / 60;
		}
		if (minutes != ShownMinutes)
		{
			ShownMinutes = minutes;
			CInterfaceHelp::refreshItemWindows(0);
		}
	}

	// ***** Lua

	static void pushField(CLuaObject &table, uint index, CLuaObject &value, CLuaState &ls)
	{
		table.push();
		ls.push((double)index);
		value.push();
		ls.setTable(-3);
		ls.pop(1);
	}

	static double argNumber(CLuaState &ls, const char *fn, sint arg)
	{
		CLuaIHM::checkArgType(ls, fn, arg, LUA_TNUMBER);
		return ls.toNumber(arg);
	}

	/// the array of numbers at the top of the stack (popped), at most max values
	static vector<sint32> popNumbers(CLuaState &ls, uint max)
	{
		CLuaObject table;
		table.pop(ls);
		vector<sint32> values;
		for (uint i = 1; i <= max; ++i)
		{
			CLuaObject v = table[(double)i];
			if (!v.isNumber())
				break;
			values.push_back((sint32)v.toNumber());
		}
		return values;
	}

	// game.dyeState() -> { stamp, recipes, vatSeconds, dippingSeconds, vat = { { slot, colour, left } } }
	// recipes: the ones the character has made, [sum of 2 ^ colour of the pigments] = true
	static int luaState(CLuaState &ls)
	{
		ls.newTable();
		CLuaObject t(ls);
		t.setValue("stamp", (double)(StateStamp + InfoStamp));
		ls.newTable();
		CLuaObject recipes(ls);
		for (uint32 r = 0; r < DYEING::NbRecipes; ++r)
		{
			if ((Recipes[r / 8] & (1 << (r % 8))) == 0)
				continue;
			recipes.push();
			ls.push((double)DYEING::recipeKey(DYEING::recipe(r)));
			ls.push(true);
			ls.setTable(-3);
			ls.pop(1);
		}
		t.setValue("recipes", recipes);
		t.setValue("vatSeconds", (double)VatSeconds);
		t.setValue("dippingSeconds", (double)DippingSeconds);
		ls.newTable();
		CLuaObject vat(ls);
		uint n = 0;
		for (uint i = 0; i < Vat.size(); ++i)
		{
			uint8 colour;
			uint32 left;
			if (!getVat(Vat[i].Slot, colour, left))
				continue;
			ls.newTable();
			CLuaObject v(ls);
			v.setValue("slot", (double)Vat[i].Slot);
			v.setValue("colour", (double)colour);
			v.setValue("left", (double)left);
			v.setValue("text", durationText(left));
			pushField(vat, ++n, v, ls);
		}
		t.setValue("vat", vat);
		t.push();
		return 1;
	}

	// game.dyeColour(i) -> { name, rgb = "r g b 255", tier (0 basic, 1 mixed, 2 rare), recipe = { basic colours },
	// sheet (of the dye item, 0 when the sheet is missing) }
	static int luaColour(CLuaState &ls)
	{
		const sint32 c = (sint32)argNumber(ls, "dyeColour", 1);
		if (c < 0 || c >= (sint32)DYEING::NbColors)
			return 0;
		const DYEING::CColorInfo &info = DYEING::colorInfo((uint8)c);
		ls.newTable();
		CLuaObject t(ls);
		t.setValue("name", colourName((uint8)c));
		t.setValue("rgb", toString("%u %u %u 255", (uint)info.R, (uint)info.G, (uint)info.B));
		t.setValue("tier", (double)info.Tier);
		CSheetId dyeSheet;
		t.setValue("sheet", (double)(dyeSheet.buildSheetId(DYEING::dyeSheetName((uint8)c)) && SheetMngr.get(dyeSheet) ? dyeSheet.asInt() : 0));
		ls.newTable();
		CLuaObject recipe(ls);
		for (uint i = 0; i < info.RecipeSize; ++i)
		{
			recipe.push();
			ls.push((double)(i + 1));
			ls.push((double)info.Recipe[i]);
			ls.setTable(-3);
			ls.pop(1);
		}
		t.setValue("recipe", recipe);
		// all its recipes, that one first
		ls.newTable();
		CLuaObject recipes(ls);
		uint nbRecipes = 0;
		for (uint32 r = 0; r < DYEING::NbRecipes; ++r)
		{
			if (DYEING::recipe(r).Color != c)
				continue;
			recipes.push();
			ls.push((double)++nbRecipes);
			ls.newTable();
			for (uint i = 0; i < DYEING::recipe(r).Size; ++i)
			{
				ls.push((double)(i + 1));
				ls.push((double)DYEING::recipe(r).Pigments[i]);
				ls.setTable(-3);
			}
			ls.setTable(-3);
			ls.pop(1);
		}
		t.setValue("recipes", recipes);
		// the sheets of the pigments of a basic colour, by grade + 1
		ls.newTable();
		CLuaObject pigments(ls);
		for (uint g = 0; DYEING::isBasicColor((uint8)c) && g < DYEING::NbGrades; ++g)
		{
			CSheetId pigment;
			const bool found = pigment.buildSheetId(DYEING::pigmentSheetName((uint8)c, (DYEING::TGrade)g)) && SheetMngr.get(pigment);
			pigments.push();
			ls.push((double)(g + 1));
			ls.push((double)(found ? pigment.asInt() : 0));
			ls.setTable(-3);
			ls.pop(1);
		}
		t.setValue("pigments", pigments);
		t.push();
		return 1;
	}

	// game.dyeGradeName(grade) -> the name of a pigment grade
	static int luaGradeName(CLuaState &ls)
	{
		const sint32 grade = (sint32)argNumber(ls, "dyeGradeName", 1);
		// the words of the item names ("Choice Red Pigment"), which the class names of the materials do not match in all languages
		ls.push(CI18N::get("uiDyeGrade" + toString((uint)clamp(grade, 0, (sint32)DYEING::NbGrades - 1))));
		return 1;
	}

	/// true for a raw material of a colour that dyeing knows
	static bool isColouredMaterial(const CItemSheet *item)
	{
		return item && item->Family == ITEMFAMILY::RAW_MATERIAL && RM_COLOR::validColor(item->Mp.MpColor);
	}

	/// the colour and grade fields of a material
	static void setupMaterialEntry(CLuaObject &e, const CItemSheet *item)
	{
		e.setValue("colour", (double)item->Mp.MpColor);
		e.setValue("grade", (double)RM_CLASS_TYPE::getItemClass(item->Mp.StatEnergy));
	}

	static void setupBagEntry(CLuaObject &e, uint slot, uint32 sheet, const CItemSheet *item)
	{
		e.setValue("slot", (double)slot);
		e.setValue("sheet", (double)sheet);
		e.setValue("quantity", (double)dbValue(bagPath(slot, "QUANTITY")));
		e.setValue("quality", (double)dbValue(bagPath(slot, "QUALITY")));
		const char *name = STRING_MANAGER::CStringManagerClient::getItemLocalizedName(item->Id);
		e.setValue("name", string(name ? name : ""));
	}

	// game.dyeItemName(sheet) -> the full name of an item, "" when it has none
	static int luaItemName(CLuaState &ls)
	{
		const char *name = STRING_MANAGER::CStringManagerClient::getItemLocalizedName(CSheetId((uint32)argNumber(ls, "dyeItemName", 1)));
		ls.push(string(name ? name : ""));
		return 1;
	}

	// game.dyeBag() -> { armour = {}, dyes = {}, pigments = {}, materials = {} }, each an array of entries
	// { slot, sheet, quantity, quality, name } with: armour part, colour, worn, locked - dyes colour -
	// pigments colour, grade - materials colour, grade, worn, locked
	static int luaBag(CLuaState &ls)
	{
		ls.newTable();
		CLuaObject t(ls);
		static const char *kinds[4] = { "armour", "dyes", "pigments", "materials" };
		vector<CLuaObject> lists;
		lists.reserve(4);
		uint counts[4] = { 0, 0, 0, 0 };
		for (uint k = 0; k < 4; ++k)
		{
			ls.newTable();
			lists.push_back(CLuaObject(ls));
			t.setValue(kinds[k], lists[k]);
		}

		CInventoryManager *inventory = CInventoryManager::getInstance();
		for (uint slot = 0; slot < MAX_BAGINV_ENTRIES; ++slot)
		{
			uint32 sheet = 0;
			const CItemSheet *item = bagItem(slot, &sheet);
			if (!item)
				continue;
			const bool locked = dbValue(bagPath(slot, "LOCKED")) != 0;
			const bool worn = inventory->isBagItemWeared(slot);

			DYEING::CSheetInfo dyeInfo;
			sint kind = -1;
			sint part = -1;
			if (DYEING::getSheetInfo(CSheetId(sheet), dyeInfo))
				kind = dyeInfo.Kind == DYEING::SheetDye ? 1 : 2;
			else if ((part = dyeablePart(item)) >= 0)
				kind = 0;
			else if (isColouredMaterial(item))
				kind = 3;
			if (kind < 0)
				continue;

			ls.newTable();
			CLuaObject e(ls);
			setupBagEntry(e, slot, sheet, item);
			e.setValue("worn", worn);
			e.setValue("locked", locked);
			if (kind == 0)
			{
				e.setValue("part", (double)part);
				e.setValue("colour", (double)dbValue(bagPath(slot, "USER_COLOR")));
			}
			else if (kind == 3)
			{
				setupMaterialEntry(e, item);
			}
			else
			{
				e.setValue("colour", (double)dyeInfo.Color);
				e.setValue("grade", (double)dyeInfo.Grade);
			}
			pushField(lists[kind], ++counts[kind], e, ls);
		}
		t.push();
		return 1;
	}

	// game.dyePigmentRecipes() -> { { colour, grade (the worst), materials = { { sheet, grade }, ... } }, ... } : the recipes
	// the character has ground pigments with. One with an unknown material, or not of one basic colour, is left out
	static int luaPigmentRecipes(CLuaState &ls)
	{
		ls.newTable();
		CLuaObject t(ls);
		uint n = 0;
		for (set<vector<uint32> >::const_iterator it = PigmentRecipes.begin(); it != PigmentRecipes.end(); ++it)
		{
			vector<const CItemSheet *> items;
			uint colour = DYEING::NbBasicColors;
			uint grade = DYEING::GradeSupreme;
			for (uint i = 0; i < it->size(); ++i)
			{
				const CItemSheet *item = dynamic_cast<const CItemSheet *>(SheetMngr.get(CSheetId((*it)[i])));
				if (!isColouredMaterial(item) || (uint)item->Mp.MpColor >= DYEING::NbBasicColors || (i != 0 && (uint)item->Mp.MpColor != colour))
					break;
				colour = (uint)item->Mp.MpColor;
				grade = std::min(grade, (uint)RM_CLASS_TYPE::getItemClass(item->Mp.StatEnergy));
				items.push_back(item);
			}
			if (items.size() != it->size())
				continue;

			ls.newTable();
			CLuaObject recipe(ls);
			recipe.setValue("colour", (double)colour);
			recipe.setValue("grade", (double)grade);
			ls.newTable();
			CLuaObject materials(ls);
			for (uint i = 0; i < items.size(); ++i)
			{
				ls.newTable();
				CLuaObject material(ls);
				material.setValue("sheet", (double)(*it)[i]);
				material.setValue("grade", (double)RM_CLASS_TYPE::getItemClass(items[i]->Mp.StatEnergy));
				pushField(materials, i + 1, material, ls);
			}
			recipe.setValue("materials", materials);
			pushField(t, ++n, recipe, ls);
		}
		t.push();
		return 1;
	}

	// game.dyeMix({ { colour, grade }, ... }) -> result (0 ok, 1 not a mix, 2 grade too low), colour
	static int luaMix(CLuaState &ls)
	{
		CLuaIHM::checkArgCount(ls, "dyeMix", 1);
		CLuaIHM::checkArgType(ls, "dyeMix", 1, LUA_TTABLE);
		CLuaObject table;
		table.pop(ls);
		vector<DYEING::CPigment> pigments;
		for (uint i = 1; i <= DYEING::MaxPigments; ++i)
		{
			CLuaObject v = table[(double)i];
			if (!v.isTable())
				break;
			CLuaObject colour = v["colour"], grade = v["grade"];
			if (!colour.isNumber() || !grade.isNumber())
				break;
			pigments.push_back(DYEING::CPigment((uint8)colour.toNumber(), (DYEING::TGrade)(sint)grade.toNumber()));
		}
		uint8 colour = DYEING::NoColor;
		const DYEING::TMixResult result = DYEING::mix(pigments, colour);
		ls.push((double)result);
		ls.push((double)colour);
		return 2;
	}

	// game.dyeTime(kind, pieces) -> seconds: "dip", or "vat" (pieces with those already in it)
	static int luaTime(CLuaState &ls)
	{
		CLuaIHM::checkArgType(ls, "dyeTime", 1, LUA_TSTRING);
		const string kind = ls.toString(1);
		const uint32 pieces = (uint32)std::max(0.0, argNumber(ls, "dyeTime", 2));
		const uint32 seconds = DYEING::batchSeconds(kind == "vat" ? VatSeconds : DippingSeconds, pieces);
		ls.push((double)seconds);
		return 1;
	}

	// game.dyeFee(kind, a, b): "dye" (colour, quality), "grind" (pigments), "mix" (dyes)
	static int luaFee(CLuaState &ls)
	{
		CLuaIHM::checkArgType(ls, "dyeFee", 1, LUA_TSTRING);
		const string kind = ls.toString(1);
		const uint32 a = (uint32)argNumber(ls, "dyeFee", 2);
		uint32 fee = 0;
		if (kind == "dye")
			fee = DYEING::dyeFee((uint8)a, (uint32)argNumber(ls, "dyeFee", 3));
		else if (kind == "grind")
			fee = DYEING::grindFee(a);
		else if (kind == "mix")
			fee = DYEING::mixFee(a);
		ls.push((double)fee);
		return 1;
	}

	// game.dyeDuration(seconds) -> "10 s", "42 min", "1 h"
	static int luaDuration(CLuaState &ls)
	{
		ls.push(durationText((uint32)argNumber(ls, "dyeDuration", 1)));
		return 1;
	}

	// game.dyePreview({ { slot, colour }, ... 6 rows }) : UI:TEMP:DYE_PREVIEW = the look of the player, wearing for each row
	// the piece of the bag slot (-1: keep the worn look) in the colour (-1: its own)
	static int luaPreview(CLuaState &ls)
	{
		CLuaIHM::checkArgCount(ls, "dyePreview", 1);
		CLuaIHM::checkArgType(ls, "dyePreview", 1, LUA_TTABLE);
		CLuaObject rows;
		rows.pop(ls);
		if (!UserEntity)
			return 0;

		CCharacterSummary cs;
		SCharacter3DSetup::setupCharacterSummaryFromSERVERDB(cs);
		for (uint part = 0; part < NbParts; ++part)
		{
			CLuaObject row = rows[(double)(part + 1)];
			if (!row.isTable() || !row["slot"].isNumber() || !row["colour"].isNumber())
				continue;
			const sint32 slot = (sint32)row["slot"].toNumber();
			uint32 sheet = 0;
			const CItemSheet *item = bagItem(slot, &sheet);
			if (!item || dyeablePart(item) != (sint)part)
				continue;
			sint32 colour = (sint32)row["colour"].toNumber();
			if (colour < 0 || colour >= (sint32)DYEING::NbColors)
				colour = dbValue(bagPath(slot, "USER_COLOR")) & (DYEING::NbColors - 1);

			static const SLOTTYPE::EVisualSlot visualSlots[NbParts] =
				{ SLOTTYPE::HEAD_SLOT, SLOTTYPE::CHEST_SLOT, SLOTTYPE::ARMS_SLOT, SLOTTYPE::HANDS_SLOT, SLOTTYPE::LEGS_SLOT, SLOTTYPE::FEET_SLOT };
			const sint model = CVisualSlotManager::getInstance()->sheet2Index(CSheetId(sheet), visualSlots[part]);
			if (model <= 0)
				continue;
			const uint low = armourColorLow(colour), high = armourColorHigh(colour);
			SPropVisualA::SPropSubData &a = cs.VisualPropA.PropertySubData;
			SPropVisualB::SPropSubData &b = cs.VisualPropB.PropertySubData;
			switch (part)
			{
			case PartHelmet:	a.HatModel = model; a.HatColor = low; b.HatColorHi = high; break;
			case PartVest:		a.JacketModel = model; a.JacketColor = low; b.JacketColorHi = high; break;
			case PartSleeves:	a.ArmModel = model; a.ArmColor = low; b.ArmColorHi = high; break;
			case PartGloves:	b.HandsModel = model; b.HandsColor = low; b.HandsColorHi = high; break;
			case PartTrousers:	a.TrouserModel = model; a.TrouserColor = low; b.TrouserColorHi = high; break;
			case PartBoots:		b.FeetModel = model; b.FeetColor = low; b.FeetColorHi = high; break;
			default: break;
			}
		}
		SCharacter3DSetup::setupDBFromCharacterSummary("UI:TEMP:DYE_PREVIEW", cs);
		return 0;
	}

	// game.dyeSendGrind({ slot, quantity, slot, quantity, ... })
	static int luaSendGrind(CLuaState &ls)
	{
		CLuaIHM::checkArgType(ls, "dyeSendGrind", 1, LUA_TTABLE);
		const vector<sint32> values = popNumbers(ls, 2 * DYEING::MaxGrindStacks);
		vector<uint16> out;
		for (uint i = 0; i + 1 < values.size(); i += 2)
		{
			out.push_back((uint16)values[i]);
			out.push_back((uint16)values[i + 1]);
		}
		if (!out.empty())
			sendValues("DYEING:GRIND", out, 2 * DYEING::MaxGrindStacks);
		return 0;
	}

	// game.dyeSendMix({ pigment slots }, number of dyes)
	static int luaSendMix(CLuaState &ls)
	{
		CLuaIHM::checkArgCount(ls, "dyeSendMix", 2);
		const uint32 quantity = (uint32)argNumber(ls, "dyeSendMix", 2);
		ls.pop(1);
		CLuaIHM::checkArgType(ls, "dyeSendMix", 1, LUA_TTABLE);
		const vector<sint32> slots = popNumbers(ls, DYEING::MaxPigments);
		if (slots.empty() || quantity == 0)
			return 0;
		vector<uint16> out(DYEING::MaxPigments, NoSlot);
		for (uint i = 0; i < slots.size(); ++i)
			out[i] = (uint16)slots[i];
		out.push_back((uint16)std::min(quantity, (uint32)999));
		sendValues("DYEING:MIX", out, DYEING::MaxPigments + 1);
		return 0;
	}

	// game.dyeSendDye({ armour slot, dye slot, ... })
	static int luaSendDye(CLuaState &ls)
	{
		CLuaIHM::checkArgType(ls, "dyeSendDye", 1, LUA_TTABLE);
		const vector<sint32> values = popNumbers(ls, 2 * DYEING::MaxPieces);
		vector<uint16> out;
		for (uint i = 0; i + 1 < values.size(); i += 2)
		{
			out.push_back((uint16)values[i]);
			out.push_back((uint16)values[i + 1]);
		}
		if (!out.empty())
			sendValues("DYEING:DYE", out, 2 * DYEING::MaxPieces);
		return 0;
	}

	// game.dyeUse({ bag slot, units, ... }): what the window takes of the bag, shown on the items there
	static int luaUse(CLuaState &ls)
	{
		CLuaIHM::checkArgType(ls, "dyeUse", 1, LUA_TTABLE);
		const vector<sint32> values = popNumbers(ls, 2 * MAX_BAGINV_ENTRIES);
		Use.clear();
		for (uint i = 0; i + 1 < values.size(); i += 2)
		{
			if (values[i] >= 0 && values[i + 1] > 0)
				Use[(uint)values[i]] = (uint32)values[i + 1];
		}
		return 0;
	}

	static int luaSendCancel(CLuaState &/* ls */)
	{
		sendEmpty("DYEING:CANCEL");
		return 0;
	}

	void registerLua(CLuaState &ls)
	{
		static const struct { const char *Name; int (*Function)(CLuaState &); } functions[] =
		{
			{ "dyeState", luaState },
			{ "dyeColour", luaColour },
			{ "dyeGradeName", luaGradeName },
			{ "dyeItemName", luaItemName },
			{ "dyeBag", luaBag },
			{ "dyePigmentRecipes", luaPigmentRecipes },
			{ "dyeMix", luaMix },
			{ "dyeFee", luaFee },
			{ "dyeTime", luaTime },
			{ "dyeDuration", luaDuration },
			{ "dyePreview", luaPreview },
			{ "dyeUse", luaUse },
			{ "dyeSendGrind", luaSendGrind },
			{ "dyeSendMix", luaSendMix },
			{ "dyeSendDye", luaSendDye },
			{ "dyeSendCancel", luaSendCancel },
		};
		ls.executeScript("if game == nil then game = {} end\n");
		for (uint i = 0; i < sizeofarray(functions); ++i)
		{
			const string name = functions[i].Name;
			ls.registerFunc(("__" + name).c_str(), functions[i].Function);
			ls.executeScript("game." + name + " = __" + name + "; __" + name + " = nil\n");
		}
	}
}
