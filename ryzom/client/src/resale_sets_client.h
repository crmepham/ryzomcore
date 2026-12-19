// Classic+ resale sets (client side): the pages the server sends, the UI:TEMP:RESALE_SETS database nodes and the
// Lua functions of the merchant window (game.requestResaleSets, game.getResaleSetsInfo, game.getResaleSet,
// game.buyResaleSet, game.sellResaleSet, game.openResaleSetPiece). Messages: BOTCHAT:RESALE_* of msg.xml.

#ifndef CL_RESALE_SETS_CLIENT_H
#define CL_RESALE_SETS_CLIENT_H

#include "nel/misc/types_nl.h"
#include <string>

namespace NLGUI { class CLuaState; }
namespace NLMISC { class CBitMemStream; }

namespace CResaleSetsClient
{
	/// creates the database nodes (the window declares them too)
	void initDb();
	/// registers the game.* functions in the Lua state
	void registerLua(NLGUI::CLuaState &ls);
	/// BOTCHAT:RESALE_SETS
	void impulseResaleSets(NLMISC::CBitMemStream &impulse);
	/// BOTCHAT:RESALE_SET_TYPES (the merchant just targeted)
	void impulseResaleSetTypes(NLMISC::CBitMemStream &impulse);
	/// forget the page (leaving the game)
	void clear();
	/// once a frame, outside Lua: opens the item window of a clicked piece
	void update();
	/// the trading slot of the item info of a piece, when the database branch is one of the piece controls (else -1)
	sint pieceInfoSlot(const std::string &dbBranch);
}

#endif
