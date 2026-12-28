// Ryzom - MMORPG Framework <http://dev.ryzom.com/projects/ryzom/>
// Copyright (C) 2010  Winch Gate Property Limited
//
// This source file has been modified by the following contributors:
// Copyright (C) 2020-2021  Jan BOON (Kaetemi) <jan.boon@kaetemi.be>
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



#ifndef RY_MSG_CLIENT_SERVER_H
#define RY_MSG_CLIENT_SERVER_H


/////////////
// INCLUDE //
/////////////
#include "nel/misc/types_nl.h"
#include "nel/misc/bit_mem_stream.h"
#include "nel/misc/sheet_id.h"
#include "nel/misc/ucstring.h"

#include "game_share/characteristics.h"
#include "game_share/character_summary.h"
#include "game_share/starting_point.h"
#include "game_share/base_types.h"
#include "game_share/chat_group.h"
#include "game_share/pvp_clan.h"
#include "game_share/far_position.h"
#include "game_share/spire_defs.h"

///////////
// CLASS //
///////////
/**
 * Message for the Target from a slot.
 * \author PUZIN Guillaume (GUIGUI)
 * \author Nevrax France
 * \date 2002
 */
class CTargetSlotMsg
{
public:
	uint32 Slot;

	void serial(NLMISC::CBitMemStream &f)
	{
		// Serialize 8bits.
		f.serial(Slot, 8);
	}
};

/**
 * Message for the Target from a slot.
 * \author PUZIN Guillaume (GUIGUI)
 * \author Nevrax France
 * \date 2002
 */
class CTargetPosMsg
{
public:
	sint32 X;
	sint32 Y;
	sint32 Z;

	void serial(NLMISC::CBitMemStream &f)
	{
		// Serialize the position.
		f.serial(X);
		f.serial(Y);
		f.serial(Z);
	}
};

/**
 * Message to ask server for a name
 * \author Matthieu 'TRAP' Besson
 * \author Nevrax France
 * \date 2003
 */
class CCheckNameMsg
{
public:
	ucstring	Name; // TODO: UTF-8 (serial)
	TSessionId	HomeSessionId;

	void serialBitMemStream(NLMISC::CBitMemStream &f)
	{
		f.serial( Name );
		f.serial( HomeSessionId );
	}

	void serial(NLMISC::CMemStream &f)
	{
		f.serial( Name );
		f.serial( HomeSessionId );
	}
};


/**
 * Message to create a character.
 * \author PUZIN Guillaume (GUIGUI)
 * \author Nevrax France
 * \date 2002
 */
class CCreateCharMsg
{
public:
	uint8		Slot;

	NLMISC::CSheetId SheetId;

	TSessionId	Mainland; //mainland where char is
	ucstring	Name;	//character name choose by player
	uint8		People; //use people.h enum
	uint8		Sex;	//use gender.h enum

	//nb points allocated to role (0 not get, else between 1 to 3)
	uint8		NbPointFighter;
	uint8		NbPointCaster;
	uint8		NbPointCrafter;
	uint8		NbPointHarvester;

	RYZOM_STARTING_POINT::TStartPoint StartPoint; //enum of starting point choosing by player

	sint8		GabaritHeight;
	sint8		GabaritTorsoWidth ;
	sint8		GabaritArmsWidth;
	sint8		GabaritLegsWidth;
	sint8		GabaritBreastSize;

	sint8		MorphTarget1; // 0 - 7
	sint8		MorphTarget2;
	sint8		MorphTarget3;
	sint8		MorphTarget4;
	sint8		MorphTarget5;
	sint8		MorphTarget6;
	sint8		MorphTarget7;
	sint8		MorphTarget8;
	sint8		EyesColor;	  // 0 - 7
	sint8		Tattoo;		  // 0 = neutral, 1 - 15 Tattoo

	// hair
	sint8		HairType;	  // 0 - 3
	sint8		HairColor;	  // 0 - 5

	// color for equipement slots (Only for pre-equipped perso created with sheet)
	sint8		JacketColor;
	sint8		TrousersColor;
	sint8		HatColor;
	sint8		ArmsColor;
	sint8		HandsColor;
	sint8		FeetColor;

	// -----------------------------------------------------------------------------------------------------------
	// get reference to morph taget 0-7
	sint8	   &getMorphTarget(uint index)
	{
		switch(index)
		{
			case 0: return MorphTarget1;
			case 1: return MorphTarget2;
			case 2: return MorphTarget3;
			case 3: return MorphTarget4;
			case 4: return MorphTarget5;
			case 5: return MorphTarget6;
			case 6: return MorphTarget7;
			case 7: return MorphTarget8;
			default: nlassert(0); break;
		}
		return MorphTarget1;
	}

	void setupFromCharacterSummary (const CCharacterSummary &cs)
	{
		Slot = 0;
		SheetId = NLMISC::CSheetId::Unknown;
		Mainland= cs.Mainland;
		Name	= cs.Name;
		People	= cs.People;
		Sex		= cs.VisualPropA.PropertySubData.Sex;

		HairType	= cs.VisualPropA.PropertySubData.HatModel;
		HairColor	= cs.VisualPropA.PropertySubData.HatColor;

		GabaritHeight		= cs.VisualPropC.PropertySubData.CharacterHeight;
		GabaritTorsoWidth	= cs.VisualPropC.PropertySubData.TorsoWidth;
		GabaritArmsWidth	= cs.VisualPropC.PropertySubData.ArmsWidth;
		GabaritLegsWidth	= cs.VisualPropC.PropertySubData.LegsWidth;
		GabaritBreastSize	= cs.VisualPropC.PropertySubData.BreastSize;
		// color for equipement slots
		JacketColor		= cs.VisualPropA.PropertySubData.JacketColor;
		TrousersColor	= cs.VisualPropA.PropertySubData.TrouserColor;
		HatColor		= cs.VisualPropA.PropertySubData.HatColor;
		ArmsColor		= cs.VisualPropA.PropertySubData.ArmColor;
		HandsColor		= cs.VisualPropB.PropertySubData.HandsColor;
		FeetColor		= cs.VisualPropB.PropertySubData.FeetColor;
		// blend shapes
		MorphTarget1 = cs.VisualPropC.PropertySubData.MorphTarget1;
		MorphTarget2 = cs.VisualPropC.PropertySubData.MorphTarget2;
		MorphTarget3 = cs.VisualPropC.PropertySubData.MorphTarget3;
		MorphTarget4 = cs.VisualPropC.PropertySubData.MorphTarget4;
		MorphTarget5 = cs.VisualPropC.PropertySubData.MorphTarget5;
		MorphTarget6 = cs.VisualPropC.PropertySubData.MorphTarget6;
		MorphTarget7 = cs.VisualPropC.PropertySubData.MorphTarget7;
		MorphTarget8 = cs.VisualPropC.PropertySubData.MorphTarget8;
		// eyes color
		EyesColor = cs.VisualPropC.PropertySubData.EyesColor;
		// tattoo number
		Tattoo = cs.VisualPropC.PropertySubData.Tattoo;
	}

	void serialBitMemStream(NLMISC::CBitMemStream &f)
	{
		f.serial(Slot);

		// Serialise SheetId, used for create character with sheet for tests
		f.serial( SheetId );

		// Serialize the user character.
		f.serial( Mainland );
		f.serial( Name );
		f.serial( People );
		f.serial( Sex );

		f.serial( NbPointFighter );
		f.serial( NbPointCaster );
		f.serial( NbPointCrafter );
		f.serial( NbPointHarvester );

		f.serialEnum( StartPoint );

		f.serial( HairType );
		f.serial( HairColor );

		f.serial( GabaritHeight		);	// 0 - 15
		f.serial( GabaritTorsoWidth );
		f.serial( GabaritArmsWidth	);
		f.serial( GabaritLegsWidth	);
		f.serial( GabaritBreastSize );

		f.serial( MorphTarget1 ); // 0 - 7
		f.serial( MorphTarget2 );
		f.serial( MorphTarget3 );
		f.serial( MorphTarget4 );
		f.serial( MorphTarget5 );
		f.serial( MorphTarget6 );
		f.serial( MorphTarget7 );
		f.serial( MorphTarget8 );
		f.serial( EyesColor );	  // 0 - 7
		f.serial( Tattoo );		  // 0 = neutral, 1 - 64 Tattoo

		// color for equipement slots (Only for pre-equipped perso created with sheet)
		f.serial( JacketColor );
		f.serial( TrousersColor );
		f.serial( HatColor );
		f.serial( ArmsColor );
		f.serial( HandsColor );
		f.serial( FeetColor );
	}

	void serial(NLMISC::CMemStream &f)
	{
		f.serial(Slot);

		// Serialise SheetId, used for create character with sheet for tests
		f.serial( SheetId );

		// Serialize the user character.
		f.serial( Mainland );
		f.serial( Name );
		f.serial( People );
		f.serial( Sex );

		f.serial( NbPointFighter );
		f.serial( NbPointCaster );
		f.serial( NbPointCrafter );
		f.serial( NbPointHarvester );

		f.serialEnum( StartPoint );

		f.serial( HairType );
		f.serial( HairColor );

		f.serial( GabaritHeight		);	// 0 - 14
		f.serial( GabaritTorsoWidth );
		f.serial( GabaritArmsWidth	);
		f.serial( GabaritLegsWidth	);
		f.serial( GabaritBreastSize );

		f.serial( MorphTarget1 ); // 0 - 7
		f.serial( MorphTarget2 );
		f.serial( MorphTarget3 );
		f.serial( MorphTarget4 );
		f.serial( MorphTarget5 );
		f.serial( MorphTarget6 );
		f.serial( MorphTarget7 );
		f.serial( MorphTarget8 );
		f.serial( EyesColor );	  // 0 - 7
		f.serial( Tattoo );		  // 0 = neutral, 1 - 15 Tattoo

		// color for equipement slots (Only for pre-equipped perso created with sheet)
		f.serial( JacketColor );
		f.serial( TrousersColor );
		f.serial( HatColor );
		f.serial( ArmsColor );
		f.serial( HandsColor );
		f.serial( FeetColor );
	}

	void dump()
	{
		nlinfo("Slot    = %d", Slot);
		nlinfo("SheetId = %d", SheetId.asInt());
		nlinfo("Mainland= %d", Mainland.asInt());
		nlinfo("Name    = %s", Name.toString().c_str());
		nlinfo("People  = %d", People);
		nlinfo("Sex     = %d", Sex);
		nlinfo("StartPoint = %d", StartPoint);

		nlinfo("Nb Point allocated to Fighter Role: %d", NbPointFighter );
		nlinfo("Nb Point allocated to Caster Role: %d", NbPointCaster );
		nlinfo("Nb Point allocated to Crafter Role: %d", NbPointCrafter );
		nlinfo("Nb Point allocated to Harvester Role: %d", NbPointHarvester );

		nlinfo("GabaritHeight     = %d", GabaritHeight);
		nlinfo("GabaritTorsoWidth = %d", GabaritTorsoWidth);
		nlinfo("GabaritArmsWidth  = %d", GabaritArmsWidth);
		nlinfo("GabaritLegsWidth  = %d", GabaritLegsWidth);
		nlinfo("GabaritBreastSize = %d", GabaritBreastSize);

		nlinfo("MorphTarget1 = %d", MorphTarget1);
		nlinfo("MorphTarget2 = %d", MorphTarget2);
		nlinfo("MorphTarget3 = %d", MorphTarget3);
		nlinfo("MorphTarget4 = %d", MorphTarget4);
		nlinfo("MorphTarget5 = %d", MorphTarget5);
		nlinfo("MorphTarget6 = %d", MorphTarget6);
		nlinfo("MorphTarget7 = %d", MorphTarget7);
		nlinfo("MorphTarget8 = %d", MorphTarget8);

		nlinfo("EyesColor = %d", EyesColor);
		nlinfo("Tattoo = %d", Tattoo);

		nlinfo("HairType = %d", HairType);
		nlinfo("HairColor     = %d", HairColor);

		nlinfo("JacketColor   = %d", JacketColor);
		nlinfo("TrousersColor = %d", TrousersColor);
		nlinfo("HatColor      = %d", HatColor);
		nlinfo("ArmsColor     = %d", ArmsColor);
		nlinfo("HandsColor    = %d", HandsColor);
		nlinfo("FeetColor     = %d", FeetColor);
	}
};

/**
 * Error Message to create a character.
 * All field not true is an error
 * \author Alain Saffray
 * \author Nevrax France
 * \date 2002
 */
class CCreateCharErrorMsg
{
public:
	bool		Slot;
	bool		Mainland;
	bool		Name;
	bool		People;
	bool		Role;
	bool		Sex;
	bool		StartPoint;

	bool		Characteristics[ CHARACTERISTICS::NUM_CHARACTERISTICS ];

	bool		GabaritHeight;
	bool		GabaritTorsoWidth ;
	bool		GabaritLegsWidth;
	bool		GabaritArmsWidth;

	// color for equipement slots
	bool		JacketColor;
	bool		TrousersColor;
	bool		HatColor;
	bool		ArmsColor;
	bool		HandsColor;
	bool		FeetColor;

	// hair
	bool		HairType;
	bool		HairColor;

	// Facial detail
	bool		FacialMorphDetail;	// 24 lower bits is used

	void serialBitMemStream(NLMISC::CBitMemStream &f)
	{
		// Serialize the user character.
		f.serial( Slot );
		f.serial( Mainland );
		f.serial( Name );
		f.serial( People );
		f.serial( Role );
		f.serial( Sex );
		f.serial( StartPoint );

		for( int i = 0; i < CHARACTERISTICS::NUM_CHARACTERISTICS; ++i )
		{
			f.serial( Characteristics[ i ] );
		}

		f.serial( HairType );
		f.serial( HairColor );
		f.serial( GabaritHeight );
		f.serial( GabaritTorsoWidth );
		f.serial( GabaritLegsWidth );
		f.serial( GabaritArmsWidth );
		f.serial( JacketColor );
		f.serial( TrousersColor );
		f.serial( HatColor );
		f.serial( ArmsColor );
		f.serial( HandsColor );
		f.serial( FeetColor );
		f.serial( FacialMorphDetail );
	}

	void serial(NLMISC::CMemStream &f)
	{
		// Serialize the user character.
		f.serial( Slot );
		f.serial( Mainland );
		f.serial( Name );
		f.serial( People );
		f.serial( Role );
		f.serial( Sex );
		f.serial( StartPoint );

		for( int i = 0; i < CHARACTERISTICS::NUM_CHARACTERISTICS; ++i )
		{
			f.serial( Characteristics[ i ] );
		}

		f.serial( HairType );
		f.serial( HairColor );
		f.serial( GabaritHeight );
		f.serial( GabaritTorsoWidth );
		f.serial( GabaritLegsWidth );
		f.serial( GabaritArmsWidth );
		f.serial( JacketColor );
		f.serial( TrousersColor );
		f.serial( HatColor );
		f.serial( ArmsColor );
		f.serial( HandsColor );
		f.serial( FeetColor );
		f.serial( FacialMorphDetail );
	}

	CCreateCharErrorMsg()
	{
		Slot = true;
		Mainland = true;
		Name = true;
		People = true;
		Role = true;
		Sex = true;
		StartPoint = true;

		for( int i = 0; i < CHARACTERISTICS::NUM_CHARACTERISTICS; ++i )
		{
			Characteristics[ i ] = true;
		}

		HairType = true;
		HairColor = true;
		GabaritHeight = true;
		GabaritTorsoWidth = true;
		GabaritLegsWidth = true;
		GabaritArmsWidth = true;
		JacketColor = true;
		TrousersColor = true;
		HatColor = true;
		ArmsColor = true;
		HandsColor = true;
		FeetColor = true;
		FacialMorphDetail = true;
	}
};

/**
 * Message for select a existing character.
 * \author Alain Saffray
 * \author Nevrax France
 * \date 2002
 */
class CSelectCharMsg
{
public:
	uint8	c;

	void serial(NLMISC::CBitMemStream &f)
	{
		// Serialize the selected character.
		f.serial(c);
	}
};

/**
 * Message for the character information at the beginning.
 * \author PUZIN Guillaume (GUIGUI)
 * \author Nevrax France
 * \date 2002
 */
class CUserCharMsg
{
public:

	static void write(NLMISC::CBitMemStream &s, const COfflineEntityState& state, uint8 season, uint32 userRole, bool isInRingSession, TSessionId highestMainlandSessionId, uint32 firstConnectedTime, uint32 playedTime)
	{
		nlWrite( s, serial, state );
		uint32 v = (uint32)season; // can be 0 for "auto"
		s.serial( v, 3 );
		v = (uint32)userRole & 0x3; // bits 0-1
		v |= (((uint32)isInRingSession) << 2); // bit 2
		s.serial( v, 3 );
		s.serial( highestMainlandSessionId );
		s.serial( firstConnectedTime );
		s.serial( playedTime );
	}

	static void read(NLMISC::CBitMemStream &s, COfflineEntityState& state, uint8& season, uint32& userRole, bool& isInRingSession, TSessionId& highestMainlandSessionId, uint32& firstConnectedTime, uint32& playedTime)
	{
		nlRead( s, serial, state );
		uint32 v = 0;
		s.serial( v, 3 );
		season = (uint8)v;
		v = 0;
		s.serial( v, 3 );
		userRole = (v & 0x3); // bits 0-1
		isInRingSession = ((v & 0x4) != 0); // bit 2
		s.serial( highestMainlandSessionId );
		s.serial( firstConnectedTime );
		s.serial( playedTime );
	}
};

/**
 * Message for the position.
 * \author PUZIN Guillaume (GUIGUI)
 * \author Nevrax France
 * \date 2002
 */
class CPositionMsg
{
public:
	NLMISC::TGameCycle Tick;
	sint32	X;
	sint32	Y;
	sint32	Z;
	float	Heading;

	void serial(NLMISC::CBitMemStream &f)
	{
		// Serialize the user character.
		f.serial(Tick);
		f.serial(X);
		f.serial(Y);
		f.serial(Z);
		f.serial(Heading);
	}
};

/**
 * Message to select a memorised phrase.
 * \author PUZIN Guillaume (GUIGUI)
 * \author Nevrax France
 * \date 2002
 */
class CMemPhraseMsg
{
public:
	uint8 NumPhrase;

	void serial(NLMISC::CBitMemStream &f)
	{
		// Serialize the number of the phrase to select.
		f.serial(NumPhrase);
	}
};


/**
 * CNewDynamicStringMsg
 * Message to add a dynamic string in string database
 *
 * \author Stephane Coutelas
 * \author Nevrax France
 * \date 2002
 */
class CNewDynamicStringMsg
{
public:
	uint32 DynamicStringIndex;
	std::string DynamicString;

	void serial(NLMISC::CBitMemStream &f)
	{
		f.serial( DynamicStringIndex );
		f.serial( DynamicString );
	}
};



/**
 * CChatMsg
 * Message to chat
 *
 * \author Stephane Coutelas
 * \author Nevrax France
 * \date 2002
 */
class CChatMsg
{
public:
	TDataSetIndex	CompressedIndex;
	uint32			SenderNameId;
	uint8			ChatMode;
//	uint32			DynChatChanID;
	NLMISC::CEntityId	DynChatChanID;
	ucstring		Content; // FIXME: UTF-8 (serial)

	CChatMsg()
	{
		CompressedIndex = INVALID_DATASET_INDEX;
		SenderNameId = 0;
		ChatMode = 0;
		DynChatChanID = NLMISC::CEntityId::Unknown;
	}

	void serial(NLMISC::CBitMemStream &f)
	{
		f.serial( CompressedIndex );
		f.serial( SenderNameId );
		f.serial( ChatMode );
		if(ChatMode==CChatGroup::dyn_chat)
			f.serial(DynChatChanID);
		f.serial( Content ); // FIXME: UTF-8 (serial)
	}
};

/**
 * CChatMsg2
 * Message to chat
 *
 * \author Boris Boucher
 * \author Nevrax France
 * \date 2002
 */
class CChatMsg2
{
public:
	TDataSetIndex	CompressedIndex;
	uint32			SenderNameId;
	uint8			ChatMode;
	uint32			PhraseId;
	ucstring		CustomTxt; // FIXME: UTF-8 (serial)

	CChatMsg2()
	{
		CompressedIndex = INVALID_DATASET_INDEX;
		SenderNameId = 0;
		ChatMode = 0;
		PhraseId = 0;
	}

	void serial(NLMISC::CBitMemStream &f)
	{
		f.serial( CompressedIndex );
		f.serial( SenderNameId );
		f.serial( ChatMode );
		f.serial( PhraseId );
		f.serial( CustomTxt ); // FIXME: UTF-8 (serial)
	}
};

/**
 * CFarTell
 * Message for far tell
 *
 * \author Boris Boucher
 * \author Nevrax France
 * \date 2006
 */
class CFarTellMsg
{
public:
	ucstring		SenderName; // FIXME: UTF-8 (serial)
	ucstring		Text; // FIXME: UTF-8 (serial)

	void serial(NLMISC::CBitMemStream &f)
	{
		f.serial( SenderName);
		f.serial( Text );
	}
};


/**
 * CRespawnPointsMsg
 * Message from server to client indicating all valid respawn points.
 * The local vector of points is reseted if the flag need reset is set.
 * The respawn points are added to the local vector of points.
 *
 * \author Matthieu 'Trap' Besson
 * \author Nevrax France
 * \date December 2003
 */
class CRespawnPointsMsg
{
public:
	struct SRespawnPoint
	{
		sint32 x, y;

		SRespawnPoint() { x = y = 0; }
		SRespawnPoint(sint32 nX, sint32 nY) { x = nX; y = nY;}

		void serial(NLMISC::IStream &f)
		{
			f.serial(x);
			f.serial(y);
		}
	};

	bool						NeedToReset;
	std::vector<SRespawnPoint>	RespawnPoints;

	// ----------------------------------------

	CRespawnPointsMsg()
	{
		NeedToReset = false;
	}

	void serial(NLMISC::CBitMemStream &f)
	{
		f.serial(NeedToReset);
		f.serialCont(RespawnPoints);
	}
};



/**
 * CTeleporterListMsg
 * Message from server to client (TELEPORTER:LIST): the teleporter destinations the character has acquired,
 * sent when it uses a teleporter altar. The client shows them on the teleport map; the one chosen goes back
 * in TELEPORTER:GO as its Ticket.
 */
class CTeleporterListMsg
{
public:
	struct SDestination
	{
		/// sheet id of the destination's teleport ticket (its landing point, name and price)
		uint32 Ticket;
		/// position of the destination's altar, in millimetres like the respawn points, for its icon on the map
		sint32 X, Y;
		/// dappers the teleport costs
		uint32 Price;

		SDestination() : Ticket(0), X(0), Y(0), Price(0) {}

		void serial(NLMISC::IStream &f)
		{
			f.serial(Ticket);
			f.serial(X);
			f.serial(Y);
			f.serial(Price);
		}
	};

	/// the destination of the altar the character talks to, which the map shows as the current place
	uint32 CurrentTicket;
	std::vector<SDestination> Destinations;

	CTeleporterListMsg() : CurrentTicket(0) {}

	void serial(NLMISC::CBitMemStream &f)
	{
		f.serial(CurrentTicket);
		f.serialCont(Destinations);
	}
};


/**
 * Classic+ achievements (ACHIEVEMENTS:LIST and ACHIEVEMENTS:UPDATE).
 * The server owns the definitions (data_shard/egs/achievements.txt) and the progress (character save); the
 * client only draws them. Names and descriptions are client texts found by id: uiAchCat_<category>,
 * uiAch_<id> and uiAchDesc_<id>.
 */
class CAchievementMsg
{
public:
	/// One achievement's progress: what UPDATE carries, and the part of an entry that changes.
	struct SProgress
	{
		std::string Id;
		/// how far the character is, 0..Target (Target means done)
		uint32 Progress;
		/// when it was completed, in seconds since 1970 (UTC); 0 while not done
		uint32 DoneDate;
		/// name (utf8) of the character of the account that completed it; empty while not done (or unknown)
		std::string DoneByName;
		/// share of the players (accounts) that completed it, in tenths of a percent (0..1000); NoShare if the server has no figure yet
		uint16 Permille;

		static const uint16 NoShare = 0xffff;

		SProgress() : Progress(0), DoneDate(0), Permille(NoShare) {}

		void serial(NLMISC::IStream &f)
		{
			f.serial(Id);
			f.serial(Progress);
			f.serial(DoneDate);
			f.serial(DoneByName);
			f.serial(Permille);
		}
	};

	/// One achievement, as the window lists it.
	struct SEntry
	{
		SProgress State;
		/// id of its category (SCategory::Id)
		std::string Category;
		/// texture of its icon
		std::string Icon;
		/// progress at which it is done (1 for a yes/no achievement)
		uint32 Target;
		/// title it unlocks (CHARACTER_TITLE::ECharacterTitle), or CHARACTER_TITLE::NB_CHARACTER_TITLE for none
		uint16 Title;
		/// achievement points it gives when done (0 for none)
		uint16 Points;

		SEntry() : Target(1), Title(0), Points(0) {}

		void serial(NLMISC::IStream &f)
		{
			f.serial(State);
			f.serial(Category);
			f.serial(Icon);
			f.serial(Target);
			f.serial(Title);
			f.serial(Points);
		}
	};

	/// A category, in the order the window lists them.
	struct SCategory
	{
		std::string Id;
		std::string Icon;

		void serial(NLMISC::IStream &f)
		{
			f.serial(Id);
			f.serial(Icon);
		}
	};
};

/// ACHIEVEMENTS:LIST: every category and achievement with the character's progress (at login and when asked).
class CAchievementListMsg
{
public:
	std::vector<CAchievementMsg::SCategory> Categories;
	std::vector<CAchievementMsg::SEntry> Entries;

	void serial(NLMISC::CBitMemStream &f)
	{
		f.serialCont(Categories);
		f.serialCont(Entries);
	}
};

/// ACHIEVEMENTS:UPDATE: achievements whose progress changed since the last message. Announce is true when the
/// ones completed in it happened just now (the client tells the player), false for a quiet catch-up.
class CAchievementUpdateMsg
{
public:
	bool Announce;
	std::vector<CAchievementMsg::SProgress> Changed;

	CAchievementUpdateMsg() : Announce(true) {}

	void serial(NLMISC::CBitMemStream &f)
	{
		f.serial(Announce);
		f.serialCont(Changed);
	}
};


/**
 * Classic+ faction spires. The Spires window asks with SPIRES:REQUEST (the version of the list it holds, 0 for none) when it opens and
 * every 30 seconds while it is open, and says SPIRES:CLOSE when it closes. The server answers with the whole list (SPIRES:LIST, this
 * class) only when the version is not the current one; later it sends SPIRES:UPDATE (CSpireUpdateMsg, only the spires that changed,
 * the same message to everybody) and, when only something personal changed, SPIRES:SELF (CSpireSelfMsg). Nothing is sent to a client
 * that does not watch. The table of the spires is in spire_defs.h; everything a spire shows that is not in it is here.
 * Everything read from the stream is checked: a message that does not fit raises an EStream.
 */
class CSpireListMsg
{
public:
	enum { NbLands = 5 };

	/// The state of a spire. Serialized in a compact form: a byte with the stage, the owner and what follows, then the totals only when
	/// they are not 0, the takeover and the calm only when they run.
	struct SSpire
	{
		uint8 Stage;	// TSpireStage
		uint8 Owner;	// TSpireSide
		uint32 Kami;	// batches
		uint32 Karavan;
		uint32 TakeoverLeft;	// seconds until the other side takes it, 0 when no takeover is running
		uint32 CalmLeft;		// seconds in which no takeover can start, 0 when one can

		SSpire() : Stage(0), Owner(0), Kami(0), Karavan(0), TakeoverLeft(0), CalmLeft(0) {}

		void serial(NLMISC::IStream &f)
		{
			// bits 0-1 stage, 2-3 owner (3 is not valid), 4 totals follow, 5 takeover follows, 6 calm follows, 7 must be 0
			uint8 flags = 0;
			if (!f.isReading())
				flags = (uint8)((Stage & 3) | ((Owner & 3) << 2) | ((Kami != 0 || Karavan != 0) ? 16 : 0) | (TakeoverLeft != 0 ? 32 : 0) | (CalmLeft != 0 ? 64 : 0));
			f.serial(flags);
			if (f.isReading())
			{
				if ((flags & 0x80) != 0 || ((flags >> 2) & 3) > 2)
					throw NLMISC::EInvalidDataStream(f);
				Stage = (uint8)(flags & 3);
				Owner = (uint8)((flags >> 2) & 3);
				Kami = Karavan = TakeoverLeft = CalmLeft = 0;
			}
			if (flags & 16)
			{
				f.serial(Kami);
				f.serial(Karavan);
			}
			if (flags & 32)
				f.serial(TakeoverLeft);
			if (flags & 64)
				f.serial(CalmLeft);
		}

		bool operator==(const SSpire &o) const
		{
			return Stage == o.Stage && Owner == o.Owner && Kami == o.Kami && Karavan == o.Karavan && TakeoverLeft == o.TakeoverLeft && CalmLeft == o.CalmLeft;
		}
	};

	/// of the spires and the settings that are in the message: a client that holds the current one needs nothing
	uint32 Version;
	/// false while the spires are switched off on the server: nothing can be handed in
	bool Active;
	/// batches of both sides that a spire needs
	uint16 GoalCapital;
	uint16 GoalLinked;
	uint8 BonusPercent;
	/// the batches that the other side must be ahead to start a takeover
	uint16 TakeoverLead;
	/// a running takeover stops when that lead is less than this
	uint16 TakeoverStop;
	/// at a spire that stands, a batch counts LinkPercent more for each linked spire that the side holds, LinkMaxPercent at most
	uint8 LinkPercent;
	uint8 LinkMaxPercent;
	uint16 BatchSize;
	uint16 MinQuality;
	/// TSpireSide of the player (its cult), 0 for a neutral one
	uint8 Side;
	/// the batches the player can still hand in today
	uint16 BatchesLeft;
	/// until the materials change, in seconds
	uint32 SecondsLeft;
	/// the tick of the server when it was sent: the message can wait behind others (half a minute after a login), and its countdowns run on
	uint32 SentTick;
	/// components asked for today and on the next day (RM_FABER_TYPE + 1, 0 none), by land: fyros, matis, tryker, zorai, roots
	uint8 Components[NbLands];
	uint8 NextComponents[NbLands];
	/// in the order of spireDefs(), NbSpireDefs of them
	std::vector<SSpire> Spires;

	CSpireListMsg() : Version(0), Active(false), GoalCapital(0), GoalLinked(0), BonusPercent(0), TakeoverLead(0), TakeoverStop(0), LinkPercent(0), LinkMaxPercent(0), BatchSize(0), MinQuality(0), Side(0), BatchesLeft(0), SecondsLeft(0), SentTick(0)
	{
		for (uint i = 0; i < NbLands; ++i)
			Components[i] = NextComponents[i] = 0;
	}

	void serial(NLMISC::CBitMemStream &f)
	{
		f.serial(Version);
		f.serial(Active);
		f.serial(GoalCapital);
		f.serial(GoalLinked);
		f.serial(BonusPercent);
		f.serial(TakeoverLead);
		f.serial(TakeoverStop);
		f.serial(LinkPercent);
		f.serial(LinkMaxPercent);
		f.serial(BatchSize);
		f.serial(MinQuality);
		f.serial(Side);
		f.serial(BatchesLeft);
		f.serial(SecondsLeft);
		f.serial(SentTick);
		for (uint i = 0; i < NbLands; ++i)
			f.serial(Components[i]);
		for (uint i = 0; i < NbLands; ++i)
			f.serial(NextComponents[i]);
		uint8 count = (uint8)Spires.size();
		f.serial(count);
		if (f.isReading())
		{
			if (count != NbSpireDefs || Side > SpireSideKaravan)
				throw NLMISC::EInvalidDataStream(f);
			Spires.assign(count, SSpire());
		}
		for (uint i = 0; i < count; ++i)
			Spires[i].serial(f);
	}
};

/// SPIRES:UPDATE: the spires that changed between two versions. A client that holds the version From moves to To; any other asks for the list.
class CSpireUpdateMsg
{
public:
	struct SChange
	{
		uint8 Index;	// in the order of spireDefs()
		CSpireListMsg::SSpire State;

		SChange() : Index(0) {}
		SChange(uint8 index, const CSpireListMsg::SSpire &state) : Index(index), State(state) {}

		void serial(NLMISC::IStream &f)
		{
			f.serial(Index);
			if (f.isReading() && Index >= NbSpireDefs)
				throw NLMISC::EInvalidDataStream(f);
			State.serial(f);
		}
	};

	uint32 From;
	uint32 To;
	uint32 SentTick;	// see CSpireListMsg
	std::vector<SChange> Changes;

	CSpireUpdateMsg() : From(0), To(0), SentTick(0) {}

	void serial(NLMISC::CBitMemStream &f)
	{
		f.serial(From);
		f.serial(To);
		f.serial(SentTick);
		uint8 count = (uint8)Changes.size();
		f.serial(count);
		if (f.isReading())
		{
			if (count > NbSpireDefs)
				throw NLMISC::EInvalidDataStream(f);
			Changes.assign(count, SChange());
		}
		for (uint i = 0; i < count; ++i)
			Changes[i].serial(f);
	}
};

/// SPIRES:SELF: what is personal in the list, sent when it changed (a hand-in, a change of side)
class CSpireSelfMsg
{
public:
	uint8 Side;
	uint16 BatchesLeft;

	CSpireSelfMsg() : Side(0), BatchesLeft(0) {}

	void serial(NLMISC::CBitMemStream &f)
	{
		f.serial(Side);
		f.serial(BatchesLeft);
		if (f.isReading() && Side > SpireSideKaravan)
			throw NLMISC::EInvalidDataStream(f);
	}
};

/// SPIRES:WORLD: what stands in the world at each spire (TSpireWorld, 3 bits each), sent when a character enters the game and to
/// everybody when it changes. The client shows the models (spires_world.cpp).
class CSpireWorldMsg
{
public:
	uint8 What[NbSpireDefs];

	CSpireWorldMsg() { for (uint i = 0; i < NbSpireDefs; ++i) What[i] = SpireWorldNothing; }

	bool operator==(const CSpireWorldMsg &o) const
	{
		for (uint i = 0; i < NbSpireDefs; ++i)
			if (What[i] != o.What[i])
				return false;
		return true;
	}

	void serial(NLMISC::CBitMemStream &f)
	{
		for (uint i = 0; i < NbSpireDefs; ++i)
		{
			uint32 v = What[i];
			f.serial(v, 3);
			What[i] = v <= SpireWorldClosed ? (uint8)v : (uint8)SpireWorldNothing;
		}
	}
};

/// SPIRES:RAISED: a spire was raised; every character in the game gets it once, for the banner on the screen (spire_banner.h). The
/// client cannot know the size of the bonus without the list (it holds one only after the Spires window was open), so it is here.
class CSpireRaisedMsg
{
public:
	uint8 Spire;	///< index in spireDefs()
	uint8 Side;		///< TSpireSide that raised it (1 Kami, 2 Karavan)
	uint8 Percent;	///< the bonus of the spire, in percent

	CSpireRaisedMsg() : Spire(0), Side(0), Percent(0) {}

	void serial(NLMISC::CBitMemStream &f)
	{
		f.serial(Spire);
		f.serial(Side);
		f.serial(Percent);
		if (f.isReading() && (Spire >= NbSpireDefs || Side < SpireSideKami || Side > SpireSideKaravan))
			throw NLMISC::EInvalidDataStream(f);
	}
};

/**
 * Classic+ Hall of Fame (HALL_OF_FAME:REQUEST and HALL_OF_FAME:LIST).
 * The window asks for a list with HALL_OF_FAME:REQUEST (skill name, race, cult, level, kind: the fields of the message
 * itself, see msg.xml) and the server answers with this list. The records (a character whose skill reached 100, 150,
 * 200 or 250) are kept by the EGS (hall_of_fame.cpp). Race: 0 any, 1 Fyros, 2 Matis, 3 Tryker, 4 Zorai.
 * Cult: 0 any, 1 Kami, 2 Karavan, 3 Neutral. Kind: 0 the first to reach (by date), 1 the fastest (by played time).
 */
class CHallOfFameListMsg
{
public:
	/// One row of the list; its rank is its place in Rows
	struct SRow
	{
		std::string Name;
		uint8 Race;
		uint8 Cult;
		/// name of the skill (SKILLS enum name)
		std::string Skill;
		/// when the skill reached the level, in seconds since 1970 (UTC)
		uint32 Date;
		/// played time of the character at that moment, in seconds
		uint32 Played;

		SRow() : Race(0), Cult(0), Date(0), Played(0) {}

		void serial(NLMISC::IStream &f)
		{
			f.serial(Name);
			f.serial(Race);
			f.serial(Cult);
			f.serial(Skill);
			f.serial(Date);
			f.serial(Played);
		}
	};

	/// what the list answers (the same as the request)
	uint8 Level;
	uint8 Kind;
	std::string Skill;
	uint8 Race;
	uint8 Cult;
	/// at most 25 rows, the best first
	std::vector<SRow> Rows;
	/// the skills that have any record (SKILLS enum names), whatever the filters
	std::vector<std::string> Skills;

	CHallOfFameListMsg() : Level(250), Kind(0), Race(0), Cult(0) {}

	void serial(NLMISC::CBitMemStream &f)
	{
		f.serial(Level);
		f.serial(Kind);
		f.serial(Skill);
		f.serial(Race);
		f.serial(Cult);
		f.serialCont(Rows);
		f.serialCont(Skills);
	}
};

/**
 * Classic+ Hall of Fame, achievement points (HALL_OF_FAME:REQUEST_POINTS: race, cult, kind, level; answered by HALL_OF_FAME:POINTS_LIST).
 * Kind 0: the ranking by points (Level is 0), 1: the first to reach Level points (500, 1000, 2000, 3000), 2: the fastest to reach it
 * (by played time). Race and cult as in CHallOfFameListMsg. Rows are at most 25, the best first.
 */
class CHallOfFamePointsListMsg
{
public:
	struct SRow
	{
		std::string Name;
		uint8 Race;
		uint8 Cult;
		/// the points of the character now (the ranking only)
		uint32 Points;
		/// when it reached the level, in seconds since 1970 (UTC); the first and fastest lists only
		uint32 Date;
		/// played time of the character at that moment, in seconds; the first and fastest lists only
		uint32 Played;

		SRow() : Race(0), Cult(0), Points(0), Date(0), Played(0) {}

		void serial(NLMISC::IStream &f)
		{
			f.serial(Name);
			f.serial(Race);
			f.serial(Cult);
			f.serial(Points);
			f.serial(Date);
			f.serial(Played);
		}
	};

	/// what the list answers (the same as the request)
	uint8 Kind;
	uint16 Level;
	uint8 Race;
	uint8 Cult;
	std::vector<SRow> Rows;
	/// the ranking: the rank of the player in this list (0 when it is not in it, no points or another race or cult than the filters) and its points
	uint32 OwnRank;
	uint32 OwnPoints;

	CHallOfFamePointsListMsg() : Kind(0), Level(0), Race(0), Cult(0), OwnRank(0), OwnPoints(0) {}

	void serial(NLMISC::CBitMemStream &f)
	{
		f.serial(Kind);
		f.serial(Level);
		f.serial(Race);
		f.serial(Cult);
		f.serialCont(Rows);
		f.serial(OwnRank);
		f.serial(OwnPoints);
	}
};

/**
 * Classic+ Hall of Fame, monthly totals (HALL_OF_FAME:REQUEST_MONTHLY: race, cult, list; answered by HALL_OF_FAME:MONTHLY_LIST).
 * List: 0 skill levels gained, 1 achievement points, 2 missions, 3 Kami fame, 4 Karavan fame, 5 all fame (Value in raw fame, 6000 per displayed point). Rows are this month's best (at most 25).
 * Champions are the top 3 of the same list in the last month that ended (ChampionMonth, yyyymm; 0 when no month ended yet).
 */
class CHallOfFameMonthlyListMsg
{
public:
	struct SRow
	{
		std::string Name;
		uint8 Race;
		uint8 Cult;
		uint32 Value;

		SRow() : Race(0), Cult(0), Value(0) {}

		void serial(NLMISC::IStream &f)
		{
			f.serial(Name);
			f.serial(Race);
			f.serial(Cult);
			f.serial(Value);
		}
	};

	/// what the list answers (the same as the request)
	uint8 List;
	uint8 Race;
	uint8 Cult;
	/// the month of the totals (yyyymm, UTC)
	uint32 Month;
	std::vector<SRow> Rows;
	/// the rank of the player in this list (0 when it is not in it: no total this month, or another race or cult than the filters) and its total
	uint32 OwnRank;
	uint32 OwnValue;
	uint32 ChampionMonth;
	std::vector<SRow> Champions;

	CHallOfFameMonthlyListMsg() : List(0), Race(0), Cult(0), Month(0), OwnRank(0), OwnValue(0), ChampionMonth(0) {}

	void serial(NLMISC::CBitMemStream &f)
	{
		f.serial(List);
		f.serial(Race);
		f.serial(Cult);
		f.serial(Month);
		f.serialCont(Rows);
		f.serial(OwnRank);
		f.serial(OwnValue);
		f.serial(ChampionMonth);
		f.serialCont(Champions);
	}
};

/**
 * HALL_OF_FAME:SPIRE_LIST (Classic+): the answer to HALL_OF_FAME:REQUEST_SPIRES, the Spires tab of the Hall of Fame.
 * List: 0 contributors (real batches handed in at the spires) of all time, 1 contributors this month, 2 faction points ever earned,
 * 3 history of the spires. Side (0 any, 1 Kami, 2 Karavan) and Spire (0 any, else the index in the table of spires + 1) echo the request.
 * Rows are the best 25 of lists 0 to 2 (Value: batches or points), OwnRank (0: not in the list) and OwnValue are the player's.
 * Events (list 3), newest first, at most 50: What 1 came online, 2 changed owner, 3 takeover started, 4 takeover stopped; Side is the new owner
 * (1, 2), the attacker (3) or the owner that keeps it (4); Date in seconds since 1970.
 */
class CHallOfFameSpireListMsg
{
public:
	struct SRow
	{
		std::string Name;
		uint8 Race;
		uint8 Cult;
		uint32 Value;

		SRow() : Race(0), Cult(0), Value(0) {}

		void serial(NLMISC::IStream &f)
		{
			f.serial(Name);
			f.serial(Race);
			f.serial(Cult);
			f.serial(Value);
		}
	};

	struct SEvent
	{
		uint8 Spire;	// index in the table of spires + 1
		uint8 What;
		uint8 Side;
		uint32 Date;

		SEvent() : Spire(0), What(0), Side(0), Date(0) {}

		void serial(NLMISC::IStream &f)
		{
			f.serial(Spire);
			f.serial(What);
			f.serial(Side);
			f.serial(Date);
		}
	};

	uint8 List;
	uint8 Side;
	uint8 Spire;
	/// the month of the totals of list 1 (yyyymm, UTC)
	uint32 Month;
	std::vector<SRow> Rows;
	uint32 OwnRank;
	uint32 OwnValue;
	std::vector<SEvent> Events;

	CHallOfFameSpireListMsg() : List(0), Side(0), Spire(0), Month(0), OwnRank(0), OwnValue(0) {}

	void serial(NLMISC::CBitMemStream &f)
	{
		f.serial(List);
		f.serial(Side);
		f.serial(Spire);
		f.serial(Month);
		f.serialCont(Rows);
		f.serial(OwnRank);
		f.serial(OwnValue);
		f.serialCont(Events);
	}
};


/**
 * Classic+ decorations (DECOR:LIST, DECOR:SET and DECOR:REMOVE): static item models placed in the world with the dev Builder
 * (EGS builder_decor.cpp), shown by every client. Positions are in meters, angles in degrees, Color is the item colour index
 * (0..7) or -1 for the default one of the shape.
 * A light (Kind 1, no Sheet) is a point light that lights the ground, buildings and characters: R G B colour, Radius in meters,
 * Intensity (1 = the colour as it is), Flicker 0 none 1 candle 2 fire, NightOnly: shines only at night.
 */
class CDecorMsg
{
public:
	struct SDecor
	{
		uint32 Id;
		std::string Sheet; // item sheet name with its extension (icfsl.sitem)
		float X, Y, Z;
		float Yaw, Pitch, Roll;
		float Scale;
		sint8 Color;
		uint8 Kind; // 0 item model, 1 point light
		uint8 R, G, B;
		float Radius, Intensity;
		uint8 Flicker;
		bool NightOnly;

		SDecor()
			: Id(0), X(0.f), Y(0.f), Z(0.f), Yaw(0.f), Pitch(0.f), Roll(0.f), Scale(1.f), Color(-1), Kind(0), R(255), G(200), B(140),
			  Radius(8.f), Intensity(1.f), Flicker(0), NightOnly(true)
		{
		}

		void serial(NLMISC::IStream &f)
		{
			f.serial(Id);
			f.serial(Sheet);
			f.serial(X);
			f.serial(Y);
			f.serial(Z);
			f.serial(Yaw);
			f.serial(Pitch);
			f.serial(Roll);
			f.serial(Scale);
			f.serial(Color);
			f.serial(Kind);
			f.serial(R);
			f.serial(G);
			f.serial(B);
			f.serial(Radius);
			f.serial(Intensity);
			f.serial(Flicker);
			f.serial(NightOnly);
		}
	};
};

/// DECOR:LIST: the decorations of the region of the player (a few messages when there are many). Replace is true for the
/// first one: the client forgets what it had (the previous region) before adding these.
class CDecorListMsg
{
public:
	bool Replace;
	std::vector<CDecorMsg::SDecor> Decors;

	CDecorListMsg() : Replace(true) {}

	void serial(NLMISC::CBitMemStream &f)
	{
		f.serial(Replace);
		f.serialCont(Decors);
	}
};

/// DECOR:SET: one decoration added or changed
class CDecorSetMsg
{
public:
	CDecorMsg::SDecor Decor;

	void serial(NLMISC::CBitMemStream &f)
	{
		f.serial(Decor);
	}
};

/// DECOR:REMOVE: one decoration deleted
class CDecorRemoveMsg
{
public:
	uint32 Id;

	CDecorRemoveMsg() : Id(0) {}

	void serial(NLMISC::CBitMemStream &f)
	{
		f.serial(Id);
	}
};


/**
 * CFactionWarsMsg
 * Message from server to client indicating all faction wars.
 *
 * \author Stephane Coutelas
 * \author Nevrax France
 * \date December 2005
 */
class CFactionWarsMsg
{
public:

	/// faction wars
	std::vector<PVP_CLAN::CFactionWar>	FactionWarOccurs;

	void serial(NLMISC::CBitMemStream &f)
	{
		f.serialCont(FactionWarOccurs);
	}
};


namespace NPC_ICON
{
	/**
	 * State of a NPC Mission Giver regarding icons
	 */
	enum TNPCMissionGiverState
	{
		AwaitingFirstData,
		NotAMissionGiver,
		ListHasOutOfReachMissions,
		ListHasAlreadyTakenMissions,
		ListHasAvailableMission,
		AutoHasUnavailableMissions,
		AutoHasAvailableMission,

		NbMissionGiverStates
	};

	const NLMISC::TGameCycle DefaultClientNPCIconRefreshTimerDelayGC = 60*10; // 1 min
}


#endif // RY_MSG_CLIENT_SERVER_H

/* End of msg_client_server.h */


