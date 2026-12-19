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
		/// Most pieces of a set (the heavy armour has a helmet, the jewel has six slots)
		MaxPieces = 6,
		/// A set needs at least that many pieces
		MinPieces = 2,
		/// Longest name, in characters
		MaxNameLength = 30,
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

	/// Position of an item type among the pieces of a set type (0..MaxPieces-1), -1 when the type is not part of that set
	inline sint pieceSlot(sint setType, ITEM_TYPE::TItemType itemType)
	{
		switch (setType)
		{
		case Jewel:
			switch (itemType)
			{
			case ITEM_TYPE::ANKLET:		return 0;
			case ITEM_TYPE::BRACELET:	return 1;
			case ITEM_TYPE::DIADEM:		return 2;
			case ITEM_TYPE::EARING:		return 3;
			case ITEM_TYPE::PENDANT:	return 4;
			case ITEM_TYPE::RING:		return 5;
			default: return -1;
			}
		case Light:
			switch (itemType)
			{
			case ITEM_TYPE::LIGHT_BOOTS:	return 0;
			case ITEM_TYPE::LIGHT_GLOVES:	return 1;
			case ITEM_TYPE::LIGHT_PANTS:	return 2;
			case ITEM_TYPE::LIGHT_SLEEVES:	return 3;
			case ITEM_TYPE::LIGHT_VEST:		return 4;
			default: return -1;
			}
		case Medium:
			switch (itemType)
			{
			case ITEM_TYPE::MEDIUM_BOOTS:	return 0;
			case ITEM_TYPE::MEDIUM_GLOVES:	return 1;
			case ITEM_TYPE::MEDIUM_PANTS:	return 2;
			case ITEM_TYPE::MEDIUM_SLEEVES:	return 3;
			case ITEM_TYPE::MEDIUM_VEST:	return 4;
			default: return -1;
			}
		case Heavy:
			switch (itemType)
			{
			case ITEM_TYPE::HEAVY_BOOTS:	return 0;
			case ITEM_TYPE::HEAVY_GLOVES:	return 1;
			case ITEM_TYPE::HEAVY_PANTS:	return 2;
			case ITEM_TYPE::HEAVY_SLEEVES:	return 3;
			case ITEM_TYPE::HEAVY_VEST:		return 4;
			case ITEM_TYPE::HEAVY_HELMET:	return 5;
			default: return -1;
			}
		default:
			return -1;
		}
	}

	/// Item type that goes in a slot (0-based) of a set type: the inverse of pieceSlot(), UNDEFINED for a slot or a type that does not exist
	inline ITEM_TYPE::TItemType slotItemType(sint setType, sint slot)
	{
		static const ITEM_TYPE::TItemType types[NbTypes][MaxPieces] =
		{
			{ ITEM_TYPE::ANKLET, ITEM_TYPE::BRACELET, ITEM_TYPE::DIADEM, ITEM_TYPE::EARING, ITEM_TYPE::PENDANT, ITEM_TYPE::RING },
			{ ITEM_TYPE::LIGHT_BOOTS, ITEM_TYPE::LIGHT_GLOVES, ITEM_TYPE::LIGHT_PANTS, ITEM_TYPE::LIGHT_SLEEVES, ITEM_TYPE::LIGHT_VEST, ITEM_TYPE::UNDEFINED },
			{ ITEM_TYPE::MEDIUM_BOOTS, ITEM_TYPE::MEDIUM_GLOVES, ITEM_TYPE::MEDIUM_PANTS, ITEM_TYPE::MEDIUM_SLEEVES, ITEM_TYPE::MEDIUM_VEST, ITEM_TYPE::UNDEFINED },
			{ ITEM_TYPE::HEAVY_BOOTS, ITEM_TYPE::HEAVY_GLOVES, ITEM_TYPE::HEAVY_PANTS, ITEM_TYPE::HEAVY_SLEEVES, ITEM_TYPE::HEAVY_VEST, ITEM_TYPE::HEAVY_HELMET },
		};
		if (setType < 0 || setType >= NbTypes || slot < 0 || slot >= MaxPieces)
			return ITEM_TYPE::UNDEFINED;
		return types[setType][slot];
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
		size_t e = out.find_last_not_of(' ');
		return out.substr(b, e - b + 1);
	}

	/// Checks a set: its type, the item types of its pieces (in the order of the pieces), the index of the image piece, the cleaned name and the price
	inline TCheck check(sint setType, const std::vector<ITEM_TYPE::TItemType> &pieceTypes, sint image, const std::string &cleanedName, uint64 price)
	{
		if (setType < 0 || setType >= NbTypes)
			return BadType;
		if (pieceTypes.size() < MinPieces)
			return TooFewPieces;
		if (pieceTypes.size() > MaxPieces)
			return TooManyPieces;
		bool used[MaxPieces] = { false, false, false, false, false, false };
		for (size_t i = 0; i < pieceTypes.size(); ++i)
		{
			sint slot = pieceSlot(setType, pieceTypes[i]);
			if (slot < 0)
				return ForeignPiece;
			if (used[slot])
				return DuplicatePiece;
			used[slot] = true;
		}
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
