// Classic+ resale sets: the rules shared by the client (local checks) and the EGS (the real checks)

#ifndef RY_RESALE_SET_RULES_H
#define RY_RESALE_SET_RULES_H

#include "nel/misc/types_nl.h"
#include "item_type.h"

#include <string>
#include <vector>

namespace RESALE_SET
{
	/// Type of a set
	enum TType
	{
		Jewel = 0,
		Light,
		Medium,
		Heavy,
		NbTypes
	};

	enum
	{
		/// Most pieces of a set (the jewel set: one diadem, one pendant and two of each other jewel)
		MaxPieces = 10,
		/// Longest name, in characters
		MaxNameLength = 60,
		/// Sets sent in one page (the first page of the old paged list; the list is now sent whole)
		PageSize = 20,
		/// Most sets the server sends in a list (MaxResaleSetsListed caps it lower or equal)
		MaxListed = 100,
		/// Value of an empty bag slot field in BOTCHAT:RESALE_SET_SELL
		NoSlot = 0xFFFF,
		/// Slot of the item info of the pieces (inventory trading, the slots after the trade list ones, one per page set and piece)
		PieceInfoSlotBase = 1100,
		PieceInfoSlotCount = PageSize * MaxPieces,
	};

	/// Why a set is refused
	enum TCheck
	{
		Ok = 0,
		BadType,
		TooFewPieces,
		TooManyPieces,
		ForeignPiece,
		DuplicatePiece,
		BadImage,
		BadName,
		BadPrice,
		NbChecks
	};

	/// Item type that goes in a slot (0-based) of a set type, UNDEFINED for a slot or a type that does not exist.
	/// The jewel set has the first earring, bracelet, ring and anklet in slots 0-5 and the second ones in slots 6-9.
	inline ITEM_TYPE::TItemType slotItemType(sint setType, sint slot)
	{
		static const ITEM_TYPE::TItemType U = ITEM_TYPE::UNDEFINED;
		static const ITEM_TYPE::TItemType types[NbTypes][MaxPieces] =
		{
			{ ITEM_TYPE::ANKLET, ITEM_TYPE::BRACELET, ITEM_TYPE::DIADEM, ITEM_TYPE::EARING, ITEM_TYPE::PENDANT, ITEM_TYPE::RING,
			  ITEM_TYPE::ANKLET, ITEM_TYPE::BRACELET, ITEM_TYPE::EARING, ITEM_TYPE::RING },
			{ ITEM_TYPE::LIGHT_BOOTS, ITEM_TYPE::LIGHT_GLOVES, ITEM_TYPE::LIGHT_PANTS, ITEM_TYPE::LIGHT_SLEEVES, ITEM_TYPE::LIGHT_VEST, U, U, U, U, U },
			{ ITEM_TYPE::MEDIUM_BOOTS, ITEM_TYPE::MEDIUM_GLOVES, ITEM_TYPE::MEDIUM_PANTS, ITEM_TYPE::MEDIUM_SLEEVES, ITEM_TYPE::MEDIUM_VEST, U, U, U, U, U },
			{ ITEM_TYPE::HEAVY_BOOTS, ITEM_TYPE::HEAVY_GLOVES, ITEM_TYPE::HEAVY_PANTS, ITEM_TYPE::HEAVY_SLEEVES, ITEM_TYPE::HEAVY_VEST, ITEM_TYPE::HEAVY_HELMET, U, U, U, U },
		};
		if (setType < 0 || setType >= NbTypes || slot < 0 || slot >= MaxPieces)
			return ITEM_TYPE::UNDEFINED;
		return types[setType][slot];
	}

	/// Number of pieces of a full set of that type (only full sets are sold), 0 for an unknown type
	inline uint slotCount(sint setType)
	{
		uint n = 0;
		for (sint slot = 0; slot < MaxPieces; ++slot)
			if (slotItemType(setType, slot) != ITEM_TYPE::UNDEFINED)
				++n;
		return n;
	}

	/// The set type an item type belongs to (Jewel, Light, Medium or Heavy), -1 when it is in no set
	inline sint setTypeOf(ITEM_TYPE::TItemType itemType)
	{
		for (sint t = 0; t < NbTypes; ++t)
			for (sint slot = 0; slot < MaxPieces; ++slot)
				if (slotItemType(t, slot) == itemType && itemType != ITEM_TYPE::UNDEFINED)
					return t;
		return -1;
	}

	/// Gives each piece (its item type, in the order of the pieces) its slot: the first free slot of its item type.
	/// Returns Ok, ForeignPiece (a type that is not in the set) or DuplicatePiece (more of a type than the set has slots for).
	inline TCheck assignSlots(sint setType, const std::vector<ITEM_TYPE::TItemType> &pieceTypes, std::vector<sint> &slots)
	{
		slots.clear();
		bool used[MaxPieces];
		for (uint i = 0; i < MaxPieces; ++i)
			used[i] = false;
		for (size_t i = 0; i < pieceTypes.size(); ++i)
		{
			sint found = -1;
			bool known = false;
			for (sint slot = 0; slot < MaxPieces; ++slot)
			{
				if (slotItemType(setType, slot) != pieceTypes[i] || pieceTypes[i] == ITEM_TYPE::UNDEFINED)
					continue;
				known = true;
				if (!used[slot])
				{
					found = slot;
					break;
				}
			}
			if (found < 0)
				return known ? DuplicatePiece : ForeignPiece;
			used[found] = true;
			slots.push_back(found);
		}
		return Ok;
	}

	/// Number of characters of an UTF-8 string
	inline uint utf8Length(const std::string &s)
	{
		uint n = 0;
		for (size_t i = 0; i < s.size(); ++i)
			if ((((uint8)s[i]) & 0xC0) != 0x80)
				++n;
		return n;
	}

	/// The name as it is kept: control characters (and so new lines) removed, white space at both ends removed
	inline std::string cleanName(const std::string &name)
	{
		std::string out;
		for (size_t i = 0; i < name.size(); ++i)
			if ((uint8)name[i] >= 0x20 && (uint8)name[i] != 0x7F)
				out += name[i];
		size_t b = out.find_first_not_of(' ');
		if (b == std::string::npos)
			return std::string();
		out = out.substr(b);
		// a longer name is cut at MaxNameLength characters (never inside an UTF-8 character)
		uint chars = 0;
		for (size_t i = 0; i < out.size(); ++i)
		{
			if ((((uint8)out[i]) & 0xC0) != 0x80 && ++chars > MaxNameLength)
			{
				out.resize(i);
				break;
			}
		}
		size_t e = out.find_last_not_of(' ');
		return out.substr(0, e + 1);
	}

	/// Checks a set: its type, the item types of its pieces (in the order of the pieces), the index of the image piece, the cleaned name and the price
	inline TCheck check(sint setType, const std::vector<ITEM_TYPE::TItemType> &pieceTypes, sint image, const std::string &cleanedName, uint64 price)
	{
		if (setType < 0 || setType >= NbTypes)
			return BadType;
		// only a full set: one piece in each slot
		const uint full = slotCount(setType);
		if (pieceTypes.size() < full)
			return TooFewPieces;
		if (pieceTypes.size() > full)
			return TooManyPieces;
		std::vector<sint> slots;
		TCheck slotCheck = assignSlots(setType, pieceTypes, slots);
		if (slotCheck != Ok)
			return slotCheck;
		if (image < 0 || image >= (sint)pieceTypes.size())
			return BadImage;
		uint len = utf8Length(cleanedName);
		if (len < 1 || len > MaxNameLength)
			return BadName;
		if (price == 0 || price > 0x7FFFFFFFu)
			return BadPrice;
		return Ok;
	}
}

#endif // RY_RESALE_SET_RULES_H
