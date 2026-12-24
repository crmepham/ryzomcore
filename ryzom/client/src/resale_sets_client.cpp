// Classic+ resale sets (client side), see resale_sets_client.h

#include "stdpch.h"
#include "resale_sets_client.h"

#include "game_share/generic_xml_msg_mngr.h"
#include "game_share/resale_set_rules.h"
#include "game_share/inventories.h"
#include "game_share/item_infos.h"
#include "game_share/item_infos.h"
#include "interface_v3/interface_manager.h"
#include "interface_v3/inventory_manager.h"
#include "interface_v3/dbctrl_sheet.h"
#include "nel/gui/lua_ihm.h"
#include "client_sheets/item_sheet.h"
#include "sheet_manager.h"
#include "net_manager.h"
#include "string_manager_client.h"

#include "nel/gui/lua_manager.h"
#include "nel/gui/lua_helper.h"
#include "nel/gui/lua_object.h"
#include "nel/gui/action_handler.h"
#include "nel/gui/db_manager.h"

using namespace std;
using namespace NLMISC;
using namespace NLGUI;

namespace CResaleSetsClient
{
	struct SPiece
	{
		uint32	Sheet;
		uint32	Quality;
		uint32	Weight;		// database scale (DB_WEIGHT_SCALE per kg)
		uint8	Buffs;		// CHARAC_BUFFS: the HP/Sap/Stamina/Focus bonus icons
		string	Name;
	};
	struct SSet
	{
		uint32	Id;
		string	Name;
		uint32	Price;
		string	Seller;
		uint32	Type;
		bool	Mine;
		uint32	Image;
		uint32	ExpiresIn;
		vector<SPiece>	Pieces;
	};

	static vector<SSet>	Page;
	static uint32		Total = 0;
	static uint32		PageIndex = 0;
	static uint32		RequestedPage = 0;
	static uint8		SetTypes = 0;	// the set types the merchant trades (bit 1 << type)

	// the controls that open the item window of a piece: the window keeps the control it was opened with, so each piece
	// gets one of a ring, its own database node
	static const uint RingSize = 8;
	static CDBCtrlSheet	*Ring[RingSize] = { NULL };
	static uint			RingNext = 0;

	static const char *RingBranch = "UI:TEMP:RESALE_SET_PIECE";

	static CCDBNodeLeaf *leaf(const string &path)
	{
		return NLGUI::CDBManager::getInstance()->getDbProp(path, true);
	}

	static void setLeaf(const string &path, sint32 value)
	{
		CCDBNodeLeaf *l = leaf(path);
		if (l)
			l->setValue32(value);
	}

	void initDb()
	{
		setLeaf("UI:TEMP:RESALE_SETS:COUNT", 0);
		for (uint i = 0; i < RESALE_SET::MaxListed; ++i)
		{
			const string base = "UI:TEMP:RESALE_SETS:" + toString(i);
			setLeaf(base + ":IMAGE:SHEET", 0);
			setLeaf(base + ":IMAGE:QUALITY", 0);
			for (uint k = 0; k < RESALE_SET::MaxPieces; ++k)
			{
				setLeaf(base + ":PIECE:" + toString(k) + ":SHEET", 0);
				setLeaf(base + ":PIECE:" + toString(k) + ":QUALITY", 0);
				setLeaf(base + ":PIECE:" + toString(k) + ":CHARAC_BUFFS", 0);
			}
		}
		for (uint n = 0; n < RingSize; ++n)
		{
			setLeaf(string(RingBranch) + ":" + toString(n) + ":SHEET", 0);
			setLeaf(string(RingBranch) + ":" + toString(n) + ":QUALITY", 0);
			setLeaf(string(RingBranch) + ":" + toString(n) + ":CHARAC_BUFFS", 0);
		}
	}

	void clear()
	{
		Page.clear();
		Total = 0;
		SetTypes = 0;
		PageIndex = 0;
	}

	sint pieceInfoSlot(const string &dbBranch)
	{
		const string key = string(RingBranch) + ":";
		string::size_type p = dbBranch.find(key);
		if (p == string::npos)
			return -1;
		uint n = 0;
		fromString(dbBranch.substr(p + key.size()), n);
		return RESALE_SET::PieceInfoSlotBase + (n % RingSize);
	}

	static void writeDb()
	{
		setLeaf("UI:TEMP:RESALE_SETS:COUNT", (sint32)Page.size());
		for (uint i = 0; i < RESALE_SET::MaxListed; ++i)
		{
			const string base = "UI:TEMP:RESALE_SETS:" + toString(i);
			const SSet *set = i < Page.size() ? &Page[i] : NULL;
			const SPiece *image = (set && set->Image < set->Pieces.size()) ? &set->Pieces[set->Image] : NULL;
			setLeaf(base + ":IMAGE:SHEET", image ? (sint32)image->Sheet : 0);
			setLeaf(base + ":IMAGE:QUALITY", image ? (sint32)image->Quality : 0);
			for (uint k = 0; k < RESALE_SET::MaxPieces; ++k)
			{
				const SPiece *p = (set && k < set->Pieces.size()) ? &set->Pieces[k] : NULL;
				setLeaf(base + ":PIECE:" + toString(k) + ":SHEET", p ? (sint32)p->Sheet : 0);
				setLeaf(base + ":PIECE:" + toString(k) + ":QUALITY", p ? (sint32)p->Quality : 0);
				setLeaf(base + ":PIECE:" + toString(k) + ":CHARAC_BUFFS", p ? (sint32)p->Buffs : 0);
			}
		}
	}

	static void callLua(const char *method)
	{
		string script = string("if ResaleSets ~= nil and ResaleSets.") + method + " ~= nil then ResaleSets:" + method + "() end";
		CLuaManager::getInstance().executeLuaScript(script, false);
	}

	void impulseResaleSetTypes(CBitMemStream &impulse)
	{
		impulse.serial(SetTypes);
	}

	void impulseResaleSets(CBitMemStream &impulse)
	{
		uint8 event = 0, count = 0;
		uint16 page = 0;
		uint32 total = 0;
		impulse.serial(event);
		impulse.serial(SetTypes);
		impulse.serial(total);
		impulse.serial(page);
		impulse.serial(count);

		vector<SSet> sets;
		for (uint i = 0; i < count; ++i)
		{
			SSet s;
			uint8 type, mine, image, nbPieces;
			impulse.serial(s.Id);
			impulse.serial(s.Name);
			impulse.serial(s.Price);
			impulse.serial(s.Seller);
			impulse.serial(type);
			impulse.serial(mine);
			impulse.serial(image);
			impulse.serial(s.ExpiresIn);
			impulse.serial(nbPieces);
			s.Type = type;
			s.Mine = mine != 0;
			s.Image = image;
			for (uint k = 0; k < nbPieces; ++k)
			{
				SPiece p;
				uint16 quality;
				impulse.serial(p.Sheet);
				impulse.serial(quality);
				impulse.serial(p.Weight);
				impulse.serial(p.Buffs);
				p.Quality = quality;
				const char *name = STRING_MANAGER::CStringManagerClient::getItemLocalizedName(CSheetId(p.Sheet));
				p.Name = name ? name : "";
				if (k < RESALE_SET::MaxPieces)
					s.Pieces.push_back(p);
			}
			sets.push_back(s);
		}

		Page.swap(sets);
		Total = total;
		PageIndex = page;
		writeDb();

		callLua("onList");
		if (event == 1)
			callLua("onSold");
	}

	static void requestPage(uint32 page)
	{
		CBitMemStream out;
		if (!GenericMsgHeaderMngr.pushNameToStream("BOTCHAT:RESALE_SETS_LIST", out))
		{
			nlwarning("BOTCHAT:RESALE_SETS_LIST: unknown message name");
			return;
		}
		uint16 p = (uint16)page;
		out.serial(p);
		NetMngr.push(out);
	}

	// ***** Lua

	static int luaRequest(CLuaState &ls)
	{
		// no paging: the optional argument is ignored, the server sends all the sets
		if (ls.getTop() > 1)
			CLuaIHM::checkArgCount(ls, "requestResaleSets", 1);
		RequestedPage = 0;
		requestPage(0);
		return 0;
	}

	static int luaInfo(CLuaState &ls)
	{
		CLuaIHM::checkArgCount(ls, "getResaleSetsInfo", 0);
		ls.newTable();
		CLuaObject t(ls);
		t.setValue("total", (double)Total);
		t.setValue("page", (double)PageIndex);
		t.setValue("count", (double)Page.size());
		t.setValue("hasNext", (bool)(Total > Page.size()));
		// the set types this merchant trades, in order (0 jewel, 1 light, 2 medium, 3 heavy)
		ls.newTable();
		CLuaObject types(ls);
		uint n = 0;
		for (uint k = 0; k < RESALE_SET::NbTypes; ++k)
		{
			if ((SetTypes & (1 << k)) == 0)
				continue;
			types.push();
			ls.push((double)++n);
			ls.push((double)k);
			ls.setTable(-3);
			ls.pop(1);
		}
		t.setValue("types", types);
		t.push();
		return 1;
	}

	static int luaGetSet(CLuaState &ls)
	{
		CLuaIHM::checkArgCount(ls, "getResaleSet", 1);
		CLuaIHM::checkArgType(ls, "getResaleSet", 1, LUA_TNUMBER);
		const sint32 i = (sint32)ls.toNumber(1);
		if (i < 0 || i >= (sint32)Page.size())
			return 0;
		const SSet &s = Page[i];

		ls.newTable();
		CLuaObject t(ls);
		t.setValue("id", (double)s.Id);
		t.setValue("name", s.Name);
		t.setValue("price", (double)s.Price);
		t.setValue("seller", s.Seller);
		t.setValue("type", (double)s.Type);
		t.setValue("mine", s.Mine);
		t.setValue("image", (double)s.Image);
		t.setValue("expiresIn", (double)s.ExpiresIn);

		// the slot of each piece in the equipment layout (-1 when the sheet is unknown or does not fit)
		vector<ITEM_TYPE::TItemType> pieceTypes;
		for (uint k = 0; k < s.Pieces.size(); ++k)
		{
			const CItemSheet *item = dynamic_cast<const CItemSheet *>(SheetMngr.get(CSheetId(s.Pieces[k].Sheet)));
			pieceTypes.push_back(item ? item->ItemType : ITEM_TYPE::UNDEFINED);
		}
		vector<sint> slots;
		if (RESALE_SET::assignSlots((sint)s.Type, pieceTypes, slots) != RESALE_SET::Ok)
			slots.clear();

		ls.newTable();
		CLuaObject pieces(ls);
		for (uint k = 0; k < s.Pieces.size(); ++k)
		{
			ls.newTable();
			CLuaObject p(ls);
			p.setValue("sheet", (double)s.Pieces[k].Sheet);
			p.setValue("quality", (double)s.Pieces[k].Quality);
			p.setValue("name", s.Pieces[k].Name);
			p.setValue("slot", (double)(k < slots.size() ? slots[k] : -1));
			pieces.push();
			ls.push((double)(k + 1));
			p.push();
			ls.setTable(-3);
			ls.pop(1);
		}
		t.setValue("pieces", pieces);
		t.push();
		return 1;
	}

	static int luaBuy(CLuaState &ls)
	{
		CLuaIHM::checkArgCount(ls, "buyResaleSet", 1);
		CLuaIHM::checkArgType(ls, "buyResaleSet", 1, LUA_TNUMBER);
		uint32 id = (uint32)ls.toNumber(1);
		CBitMemStream out;
		if (!GenericMsgHeaderMngr.pushNameToStream("BOTCHAT:RESALE_SET_BUY", out))
		{
			nlwarning("BOTCHAT:RESALE_SET_BUY: unknown message name");
			return 0;
		}
		out.serial(id);
		NetMngr.push(out);
		// the list refreshes itself: the server handles the two messages in order
		requestPage(RequestedPage);
		return 0;
	}

	static const char *reasonOf(RESALE_SET::TCheck c)
	{
		switch (c)
		{
		case RESALE_SET::BadType:		return "uiResaleSetErrType";
		case RESALE_SET::TooFewPieces:	return "uiResaleSetErrTooFew";
		case RESALE_SET::TooManyPieces:	return "uiResaleSetErrTooMany";
		case RESALE_SET::ForeignPiece:	return "uiResaleSetErrForeign";
		case RESALE_SET::DuplicatePiece:return "uiResaleSetErrDuplicate";
		case RESALE_SET::BadImage:		return "uiResaleSetErrImage";
		case RESALE_SET::BadName:		return "uiResaleSetErrName";
		case RESALE_SET::BadPrice:		return "uiResaleSetErrPrice";
		default:						return "uiResaleSetErrSlot";
		}
	}

	static int refuse(CLuaState &ls, const char *reason)
	{
		ls.push(false);
		ls.push(reason);
		return 2;
	}

	// the item sheet of a bag slot when the item can be put in a set (unlocked, not equipped, sellable by players), else NULL
	static const CItemSheet *usableBagItem(sint32 slot)
	{
		if (slot < 0)
			return NULL;
		CCDBNodeLeaf *sheetLeaf = NLGUI::CDBManager::getInstance()->getDbProp("SERVER:INVENTORY:BAG:" + toString(slot) + ":SHEET", false);
		if (!sheetLeaf || sheetLeaf->getValue32() == 0)
			return NULL;
		const CItemSheet *item = dynamic_cast<const CItemSheet *>(SheetMngr.get(CSheetId((uint32)sheetLeaf->getValue32())));
		if (!item)
			return NULL;
		CCDBNodeLeaf *locked = NLGUI::CDBManager::getInstance()->getDbProp("SERVER:INVENTORY:BAG:" + toString(slot) + ":LOCKED", false);
		if (locked && locked->getValue32() != 0)
			return NULL;
		if (CInventoryManager::getInstance()->isBagItemWeared(slot))
			return NULL;
		if (item->Family == ITEMFAMILY::TELEPORT || item->ItemType == ITEM_TYPE::COMPANION_TICKET || !item->DropOrSell || !ITEMFAMILY::isSellableByPlayer(item->Family))
			return NULL;
		return item;
	}

	// game.getResaleSetSlotItems(type, slot): the bag slots (1-based Lua array) of the items that fit a slot of a set
	static int luaSlotItems(CLuaState &ls)
	{
		CLuaIHM::checkArgCount(ls, "getResaleSetSlotItems", 2);
		CLuaIHM::checkArgType(ls, "getResaleSetSlotItems", 1, LUA_TNUMBER);
		CLuaIHM::checkArgType(ls, "getResaleSetSlotItems", 2, LUA_TNUMBER);
		const ITEM_TYPE::TItemType wanted = RESALE_SET::slotItemType((sint32)ls.toNumber(1), (sint32)ls.toNumber(2));

		ls.newTable();
		CLuaObject t(ls);
		if (wanted != ITEM_TYPE::UNDEFINED)
		{
			uint n = 0;
			for (uint slot = 0; slot < MAX_BAGINV_ENTRIES; ++slot)
			{
				const CItemSheet *item = usableBagItem(slot);
				if (!item || item->ItemType != wanted)
					continue;
				t.push();
				ls.push((double)++n);
				ls.push((double)slot);
				ls.setTable(-3);
				ls.pop(1);
			}
		}
		t.push();
		return 1;
	}

	static int luaSell(CLuaState &ls)
	{
		const char *fn = "sellResaleSet";
		CLuaIHM::checkArgCount(ls, fn, 5);
		CLuaIHM::checkArgType(ls, fn, 1, LUA_TNUMBER);
		CLuaIHM::checkArgType(ls, fn, 2, LUA_TSTRING);
		CLuaIHM::checkArgType(ls, fn, 3, LUA_TNUMBER);
		CLuaIHM::checkArgType(ls, fn, 4, LUA_TNUMBER);
		CLuaIHM::checkArgType(ls, fn, 5, LUA_TTABLE);
		const sint32 type = (sint32)ls.toNumber(1);
		const string name = RESALE_SET::cleanName(ls.toString(2));
		const sint32 image = (sint32)ls.toNumber(3);
		const double price = ls.toNumber(4);
		CLuaObject slots;
		slots.pop(ls);

		vector<uint16> bagSlots;
		vector<ITEM_TYPE::TItemType> types;
		for (uint i = 1; i <= 64; ++i)
		{
			CLuaObject v = slots[(double)i];
			if (!v.isNumber())
				break;
			const sint32 slot = (sint32)v.toNumber();
			const CItemSheet *item = usableBagItem(slot);
			if (!item)
				return refuse(ls, "uiResaleSetErrSlot");
			for (uint j = 0; j < bagSlots.size(); ++j)
				if (bagSlots[j] == slot)
					return refuse(ls, "uiResaleSetErrSlot");
			bagSlots.push_back((uint16)slot);
			types.push_back(item->ItemType);
		}
		if (bagSlots.size() > RESALE_SET::MaxPieces)
			return refuse(ls, "uiResaleSetErrTooMany");
		// this merchant does not trade that kind of set
		if (type < 0 || type >= RESALE_SET::NbTypes || (SetTypes & (1 << type)) == 0)
			return refuse(ls, "uiResaleSetErrType");

		const RESALE_SET::TCheck c = RESALE_SET::check(type, types, image, name, price >= 0 && price < 4294967296.0 ? (uint64)price : 0);
		if (c != RESALE_SET::Ok)
			return refuse(ls, reasonOf(c));

		CBitMemStream out;
		if (!GenericMsgHeaderMngr.pushNameToStream("BOTCHAT:RESALE_SET_SELL", out))
		{
			nlwarning("BOTCHAT:RESALE_SET_SELL: unknown message name");
			return refuse(ls, "uiResaleSetErrSlot");
		}
		uint8 t = (uint8)type, im = (uint8)image;
		ucstring uname = ucstring::makeFromUtf8(name);
		uint32 p = (uint32)price;
		out.serial(t);
		out.serial(uname);
		out.serial(im);
		out.serial(p);
		for (uint i = 0; i < RESALE_SET::MaxPieces; ++i)
		{
			uint16 s = i < bagSlots.size() ? bagSlots[i] : (uint16)RESALE_SET::NoSlot;
			out.serial(s);
		}
		NetMngr.push(out);
		// onSold() is called when the server confirms (the page it sends back)
		ls.push(true);
		return 1;
	}

	// a piece click waiting for the next frame: the item window must not open from inside a Lua call
	// (it broke the Lua stack and asserted), so update() opens it from the main loop
	static sint32 PendingSet = -1;
	static sint32 PendingPiece = -1;

	static int luaOpenPiece(CLuaState &ls)
	{
		CLuaIHM::checkArgCount(ls, "openResaleSetPiece", 2);
		CLuaIHM::checkArgType(ls, "openResaleSetPiece", 1, LUA_TNUMBER);
		CLuaIHM::checkArgType(ls, "openResaleSetPiece", 2, LUA_TNUMBER);
		PendingSet = (sint32)ls.toNumber(1);
		PendingPiece = (sint32)ls.toNumber(2);
		return 0;
	}

	static void openPiece(sint32 i, sint32 k)
	{
		if (i < 0 || i >= (sint32)Page.size() || k < 0 || k >= (sint32)Page[i].Pieces.size())
			return;
		const SSet &set = Page[i];
		const SPiece &piece = set.Pieces[k];

		// the next control of the ring, bound to its own copy of the piece
		const uint n = RingNext++ % RingSize;
		const string branch = string(RingBranch) + ":" + toString(n);
		setLeaf(branch + ":SHEET", (sint32)piece.Sheet);
		setLeaf(branch + ":QUALITY", (sint32)piece.Quality);
		setLeaf(branch + ":CHARAC_BUFFS", (sint32)piece.Buffs);
		// the armour preview of the item window reads this leaf without checking it exists
		setLeaf(branch + ":USER_COLOR", 1);
		setLeaf(branch + ":WEIGHT", (sint32)piece.Weight);
		if (!Ring[n])
		{
			CDBCtrlSheet *ctrl = new CDBCtrlSheet(CViewBase::TCtorParam());
			ctrl->setId(string("ui:interface:resale_set_piece_") + toString(n));
			CCtrlSheetInfo info;
			ctrl->initSheetFast(string(RingBranch), n, 0, info);
			Ring[n] = ctrl;
		}

		// no item info yet: the window shows what it has until the server answers (its slot is the up to date one)
		const uint slot = (INVENTORIES::trading << CItemInfos::SlotIdIndexBitSize) + RESALE_SET::PieceInfoSlotBase + n;
		CInventoryManager::getInstance()->forgetItemInfo(slot);

		CBitMemStream out;
		if (GenericMsgHeaderMngr.pushNameToStream("BOTCHAT:RESALE_SET_PIECE_INFO", out))
		{
			uint32 id = set.Id;
			uint8 pi = (uint8)k;
			uint16 s = (uint16)slot;
			out.serial(id);
			out.serial(pi);
			out.serial(s);
			NetMngr.push(out);
		}

		CAHManager::getInstance()->runActionHandler("open_item_help", Ring[n], "");
	}

	void update()
	{
		if (PendingSet < 0)
			return;
		const sint32 i = PendingSet, k = PendingPiece;
		PendingSet = PendingPiece = -1;
		openPiece(i, k);
	}

	void registerLua(CLuaState &ls)
	{
		ls.registerFunc("__resaleSetsRequest", luaRequest);
		ls.registerFunc("__resaleSetsInfo", luaInfo);
		ls.registerFunc("__resaleSetsGet", luaGetSet);
		ls.registerFunc("__resaleSetsBuy", luaBuy);
		ls.registerFunc("__resaleSetsSell", luaSell);
		ls.registerFunc("__resaleSetsOpenPiece", luaOpenPiece);
		ls.registerFunc("__resaleSetsSlotItems", luaSlotItems);
		ls.executeScript(
			"if game == nil then game = {} end\n"
			"game.requestResaleSets = __resaleSetsRequest; __resaleSetsRequest = nil\n"
			"game.getResaleSetsInfo = __resaleSetsInfo; __resaleSetsInfo = nil\n"
			"game.getResaleSet = __resaleSetsGet; __resaleSetsGet = nil\n"
			"game.buyResaleSet = __resaleSetsBuy; __resaleSetsBuy = nil\n"
			"game.sellResaleSet = __resaleSetsSell; __resaleSetsSell = nil\n"
			"game.openResaleSetPiece = __resaleSetsOpenPiece; __resaleSetsOpenPiece = nil\n"
			"game.getResaleSetSlotItems = __resaleSetsSlotItems; __resaleSetsSlotItems = nil\n");
	}
}
