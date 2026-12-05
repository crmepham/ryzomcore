// Ryzom - MMORPG Framework <http://dev.ryzom.com/projects/ryzom/>
// Copyright (C) 2010  Winch Gate Property Limited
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

#ifndef CL_BOT_CHAT_PAGE_TELEPORTER_H
#define CL_BOT_CHAT_PAGE_TELEPORTER_H

#include "bot_chat_page.h"

/** Bot chat page of a teleporter altar: the teleport map with the destinations the player acquired.
  * The server opens it with TELEPORTER:LIST, closing the bot chat closes it.
  */
class CBotChatPageTeleporter : public CBotChatPage
{
public:
	virtual void begin() NL_OVERRIDE;
	virtual void end() NL_OVERRIDE;
};


#endif
