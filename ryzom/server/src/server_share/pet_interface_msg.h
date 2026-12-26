// Ryzom - MMORPG Framework <http://dev.ryzom.com/projects/ryzom/>
// Copyright (C) 2010  Winch Gate Property Limited
//
// This source file has been modified by the following contributors:
// Copyright (C) 2019  Jan BOON (Kaetemi) <jan.boon@kaetemi.be>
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



#ifndef RY_PET_INTERFACE_MESSAGES_H
#define RY_PET_INTERFACE_MESSAGES_H

#include "nel/misc/types_nl.h"
#include "nel/misc/sheet_id.h"

#include "game_share/synchronised_message.h"
#include "game_share/mirror.h"

#include <limits>

// Pet interface message class for AIS / EGS communication

//----------------------------------------------------------------
// pet spawn
//----------------------------------------------------------------
class CPetSpawnMsg : public CMirrorTransportClass
{
public:
	enum TSpawnMode { NEAR_PLAYER = 0, NEAR_POINT };
	uint32				AIInstanceId;
	uint16				SpawnMode;
	TDataSetRow			CharacterMirrorRow;
	NLMISC::CSheetId	PetSheetId;
	uint16				PetIdx;	// must be returned to EGS with CPetSpawnConfirmationMsg class
	sint32				Coordinate_X, Coordinate_Y, Coordinate_H; //For NEAR_POINT mode
	float				Heading; //For NEAR_POINT mode
	// Classic+: NEAR_POINT mode, when not 0 the pet is spawned this many meters from the point, in a random direction, on ground
	// that leads to the point (the point itself when there is none). The mount a teleporter altar sends comes walking from there
	uint16				SpawnDistance;
#ifdef RYZOM_FORGE_PET_NAME
	ucstring			CustomName;
#endif

	CPetSpawnMsg() : SpawnDistance(0) {}

	virtual void description () NL_OVERRIDE
	{
		className ("CPetSpawnMsg");
		property ("AIInstanceId", PropUInt32, std::numeric_limits<uint32>::max(), AIInstanceId);
		property ("SpawnMode", PropUInt16, (uint16)NEAR_PLAYER, SpawnMode);
		property ("CharacterMirrorRow",	PropDataSetRow,	TDataSetRow(), CharacterMirrorRow);
		property ("PetSheetId", PropSheetId, NLMISC::CSheetId::Unknown, PetSheetId);
		property ("PetIndex", PropUInt16, (uint16)0, PetIdx);
		property ("Coordinate_X", PropSInt32, (sint32)0, Coordinate_X);
		property ("Coordinate_Y", PropSInt32, (sint32)0, Coordinate_Y);
		property ("Coordinate_H", PropSInt32, (sint32)0, Coordinate_H);
		property ("Heading", PropFloat, 0.0f, Heading);
		property ("SpawnDistance", PropUInt16, (uint16)0, SpawnDistance);
#ifdef RYZOM_FORGE_PET_NAME
		property ("CustomName", PropUCString, ucstring(""), CustomName);
#endif
	}

	virtual void callback (const std::string &/* name */, NLNET::TServiceId /* id */) NL_OVERRIDE {}
};

		
//----------------------------------------------------------------
// spawn confirmation
//----------------------------------------------------------------
class CPetSpawnConfirmationMsg : public CMirrorTransportClass
{
public:
	enum TSpawnError 
	{ 
		NO_ERROR_SPAWN = 0,
		CHARATER_UNKNOWN, 
		PET_SHEETID_UNKNOWN, 
		CHARACTER_LAND_MAP_UNKNOWN, 
		COORDINATE_NOT_IN_WORLD, 
		NOT_IMPLEMENTED, 
		INTERNAL_ERROR, 
		PET_ALREADY_SPAWNED 
	};
	uint16 SpawnError;
	TDataSetRow	CharacterMirrorRow;
	TDataSetRow	PetMirrorRow; //If spawned
	uint16 PetIdx;

	virtual void description () NL_OVERRIDE
	{		
		className ("CPetSpawnConfirmationMsg");
		property ("SpawnError", PropUInt16, (uint16)NO_ERROR_SPAWN, SpawnError);
		property ("CharacterMirrorRow", PropDataSetRow,	TDataSetRow(), CharacterMirrorRow);
		property ("PetMirrorRow",		PropDataSetRow,	TDataSetRow(), PetMirrorRow);
		property ("PetIndex", PropUInt16, (uint16)0, PetIdx);
	}
	virtual void callback (const std::string &/* name */, NLNET::TServiceId /* id */) NL_OVERRIDE {}
};


//----------------------------------------------------------------
// pet command
//----------------------------------------------------------------
class CPetCommandMsg : public CMirrorTransportClass
{
public:
	enum TCommand { STAND = 0, FOLLOW, GOTO_POINT, GOTO_POINT_DESPAWN, LIBERATE, DESPAWN };
	enum TCommandError { COLLISION_NOT_VALIDNO_ERROR_SPAWN = 0, CHARATER_UNKNOWN, PET_SHEETID_UNKNOWN, CHARACTER_LAND_MAP_UNKNOWN, COORDINATE_NOT_IN_WORLD, NOT_IMPLEMENTED, INTERNAL_ERROR };
	uint16 Command;
	TDataSetRow	CharacterMirrorRow;
	TDataSetRow PetMirrorRow;
	sint32	Coordinate_X, Coordinate_Y, Coordinate_H; //For GOTO_POINT, GOTO_POINT_DESPAWN and SPAWN_POINT commands
	float Heading; // For GOTO_POINT_DESPAWN commands (via stable)
	
	virtual void description () NL_OVERRIDE
	{
		className ("CPetCommandMsg");
		property ("Command", PropUInt16, (uint16)STAND, Command);
		property ("CharacterMirrorRow", PropDataSetRow,	TDataSetRow(), CharacterMirrorRow);
		property ("PetMirrorRow", PropDataSetRow, TDataSetRow(), PetMirrorRow);
		property ("Coordinate_X", PropSInt32, (sint32)0, Coordinate_X);
		property ("Coordinate_Y", PropSInt32, (sint32)0, Coordinate_Y);
		property ("Coordinate_H", PropSInt32, (sint32)0, Coordinate_H);
		property ("Heading", PropFloat, 0.0f, Heading);
	}

	virtual void callback (const std::string &/* name */, NLNET::TServiceId /* id */) NL_OVERRIDE {}
};

//----------------------------------------------------------------
// command confirmation
//----------------------------------------------------------------
class CPetCommandConfirmationMsg : public CMirrorTransportClass
{
public:
	enum TCommandError { NO_ERROR_COMMAND = 0, POSITION_COLLISION_NOT_VALID };
	uint16 CommandError;
	TDataSetRow	CharacterMirrorRow;
	TDataSetRow PetMirrorRow;

	CPetCommandConfirmationMsg()
	{}

	CPetCommandConfirmationMsg(uint16 commandError,	const	CPetCommandMsg	&msg)
	:CommandError(commandError)
	,CharacterMirrorRow(msg.CharacterMirrorRow)
	,PetMirrorRow(msg.PetMirrorRow)
	{}

	virtual void description () NL_OVERRIDE
	{		
		className ("CPetCommandConfirmationMsg");
		property ("CommandError", PropUInt16, (uint16)NO_ERROR_COMMAND, CommandError);
	}
	virtual void callback (const std::string &/* name */, NLNET::TServiceId /* id */) NL_OVERRIDE {}
};

//----------------------------------------------------------------
// Classic+ Predators: the Guard companion of a player fights a creature that hurt its owner (Stop: it stops and follows its owner
// again). The pet goes to the target and attacks it with its creature melee (the EGS resolves the damage); the AIS ends the fight
// by itself when the target dies, is farther than MaxChaseMeters from the owner, or the owner is gone.
// Scuffle: the target is the companion of another player (a scuffle between two predator companions, see CCharacter::updateCompanionScuffle):
// the only case where a pet may be the target of a pet
//----------------------------------------------------------------
class CPetGuardMsg : public CMirrorTransportClass
{
public:
	TDataSetRow	CharacterMirrorRow;
	TDataSetRow PetMirrorRow;
	TDataSetRow TargetMirrorRow;
	bool		Stop = false;
	float		MaxChaseMeters = 30.f;
	bool		Scuffle = false;
	// Classic+ Prime Roots: a scared companion bolts (with Stop and Scuffle): it runs off away from the target (any entity) even
	// when it fights nothing, like the break-away at the end of a scuffle
	bool		Flee = false;
	// Classic+ Predators: Sentry (an option of the Command Companion action next to Guard): the companion holds a post, the spot (PostX,
	// PostY, in meters) where its owner stood when it gave the command. Without a target (and not Stop) it runs to the post and stays;
	// with a target it fights it, MaxChaseMeters then being the distance from the post, not from the owner, and goes back to the post
	// when the fight is over. Stop ends the sentry: it follows its owner again
	bool		Sentry = false;
	float		PostX = 0.f;
	float		PostY = 0.f;

	virtual void description () NL_OVERRIDE
	{
		className ("CPetGuardMsg");
		property ("CharacterMirrorRow", PropDataSetRow, TDataSetRow(), CharacterMirrorRow);
		property ("PetMirrorRow", PropDataSetRow, TDataSetRow(), PetMirrorRow);
		property ("TargetMirrorRow", PropDataSetRow, TDataSetRow(), TargetMirrorRow);
		property ("Stop", PropBool, false, Stop);
		property ("MaxChaseMeters", PropFloat, 30.f, MaxChaseMeters);
		property ("Scuffle", PropBool, false, Scuffle);
		property ("Flee", PropBool, false, Flee);
		property ("Sentry", PropBool, false, Sentry);
		property ("PostX", PropFloat, 0.f, PostX);
		property ("PostY", PropFloat, 0.f, PostY);
	}

	virtual void callback (const std::string &/* name */, NLNET::TServiceId /* id */) NL_OVERRIDE {}
};

//----------------------------------------------------------------
// Classic+ companions: the companion has no energy left (Resting) and lies down where it is, or has its breath back (not Resting)
// and gets up. Sent again every few seconds while it rests (a companion respawned meanwhile, or sent elsewhere, rests again)
//----------------------------------------------------------------
class CPetRestMsg : public CMirrorTransportClass
{
public:
	TDataSetRow	CharacterMirrorRow;
	TDataSetRow PetMirrorRow;
	bool		Resting = false;
	/// Classic+ Predators: it rests on the order of its owner (Rest of the Command action), not for lack of energy: it lies where it is
	/// whatever the distance of its owner (the EGS ends the rest) instead of getting up to follow
	bool		Command = false;

	virtual void description () NL_OVERRIDE
	{
		className ("CPetRestMsg");
		property ("CharacterMirrorRow", PropDataSetRow, TDataSetRow(), CharacterMirrorRow);
		property ("PetMirrorRow", PropDataSetRow, TDataSetRow(), PetMirrorRow);
		property ("Resting", PropBool, false, Resting);
		property ("Command", PropBool, false, Command);
	}

	virtual void callback (const std::string &/* name */, NLNET::TServiceId /* id */) NL_OVERRIDE {}
};

//----------------------------------------------------------------
// pet owner
//----------------------------------------------------------------
class CPetSetOwner : public CMirrorTransportClass
{
public:

	TDataSetRow	OwnerMirrorRow;
	TDataSetRow PetMirrorRow;

	virtual void description () NL_OVERRIDE
	{
		className ("CPetSetOwner");
		property ("OwnerMirrorRow", PropDataSetRow, TDataSetRow(), OwnerMirrorRow);
		property ("PetMirrorRow", PropDataSetRow, TDataSetRow(), PetMirrorRow);
	}
	
	virtual void callback (const std::string &/* name */, NLNET::TServiceId /* id */) NL_OVERRIDE {}
};

#endif //RY_PET_INTERFACE_MESSAGES_H
