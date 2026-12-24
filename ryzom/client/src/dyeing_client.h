// Classic+ armour dyeing (client side): the last DYEING:STATE of the server and the recipes of its DYEING:PIGMENT_RECIPES,
// the requests of the Dye Master window (dyeing.xml / dyeing.lua) and the Lua functions it uses (game.dye...). The rules
// (palette, mixing, fees, sheet names) are in game_share/dyeing.h; the server is authoritative. Messages: DYEING:* of
// msg.xml.

#ifndef CL_DYEING_CLIENT_H
#define CL_DYEING_CLIENT_H

#include "nel/misc/types_nl.h"
#include "nel/misc/rgba.h"
#include <string>

namespace NLGUI { class CLuaState; }
namespace NLMISC { class CBitMemStream; }

namespace CDyeingClient
{
	/// creates the database nodes of the window (it declares them too)
	void initDb();
	/// registers the game.dye* functions in the Lua state
	void registerLua(NLGUI::CLuaState &ls);
	/// DYEING:STATE
	void impulseState(NLMISC::CBitMemStream &impulse);
	/// DYEING:PIGMENT_RECIPES
	void impulsePigmentRecipes(NLMISC::CBitMemStream &impulse);
	/// DYEING:RESULT
	void impulseResult(NLMISC::CBitMemStream &impulse);
	/// opens the window and starts the bot chat with the targeted Dye Master
	void open();
	/// forget everything (leaving the game)
	void clear();
	/// once a frame, outside Lua
	void update();

	/// true when at least one bag item is in the dye vat
	bool hasVat();
	/** The vat of a bag slot.
	 *  \param colour the colour the item will take
	 *  \param secondsLeft what is left, on this client's clock
	 *  \return false when the item of this slot is not in the vat */
	bool getVat(uint bagSlot, uint8 &colour, uint32 &secondsLeft);

	/// true when items of the bag were put in the window of the Dye Master
	bool hasUse();
	/** What the window of the Dye Master takes of a bag slot.
	 *  \param quantity the units taken
	 *  \return false when nothing is taken of this slot */
	bool getUse(uint bagSlot, uint32 &quantity);

	/// the name of a dye colour (uiDyeColor<n>)
	const std::string &colourName(uint8 colour);
	/// "Requires 1 hour in the vat" for a dye that is not a basic colour, else empty
	std::string vatRequirement(const NLMISC::CSheetId &sheet);
	/// "42 min", "1 hour", "1 h 05 min", "12 s"
	std::string durationText(uint32 seconds);
}

#endif
