// Ryzom - MMORPG Framework <http://dev.ryzom.com/projects/ryzom/>
// Copyright (C) 2026  Winch Gate Property Limited
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU Affero General Public License as
// published by the Free Software Foundation, either version 3 of the
// License, or (at your option) any later version.
//
// This program is distributed in the hope that it will be useful, but
// WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU Affero General Public License for more details.
//
// You should have received a copy of the GNU Affero General Public License
// along with this program.  If not, see <http://www.gnu.org/licenses/>.


#ifndef RY_CHAT_TRANSLATION_HOLD_H
#define RY_CHAT_TRANSLATION_HOLD_H

#include "nel/misc/types_nl.h"
#include "nel/misc/entity_id.h"
#include "nel/misc/ucstring.h"

#include "game_share/base_types.h"

#include "chat_translator.h"

#include <map>
#include <string>
#include <vector>

/// Hold-and-deliver-once: a reader who is going to get a translation does not get the original
/// line; the line is kept here until the translation (or, on any failure, the original) is sent
/// to him ONCE. No state besides the table, no network, no mirror: the chat manager does the
/// sending, this file decides who waits and who gets what.

/// One possible reader of a line, as the chat manager sees him at the hook.
struct CHoldCandidate
{
	TDataSetRow Row;
	bool Enabled; // translation switched on in his settings
	std::string Target; // his target language
	std::vector<std::string> OptOut; // source languages he does not want translated

	CHoldCandidate()
	    : Enabled(false)
	{
	}
};

/// Local analysis of a line, done once per line: false when there is nothing to translate (a
/// common chat token, a keep-list word, markup only), so nobody waits. detected is the language
/// the line is written in, "" when not certain.
bool analyseChatLineForHold(const std::string &utf8, const std::string &senderLanguage, std::string &detected);

/// True when this reader waits for a translation: enabled, supported target, and the line is not
/// known to be in his target language or one he opted out. An unknown source holds.
bool chatTranslationHoldsReader(const std::string &detected, const CHoldCandidate &reader);

/// The readers of candidates who are held for this line (empty: send the original to all now).
std::vector<TDataSetRow> chooseHeldReaders(const std::string &utf8, const std::string &senderLanguage, const std::vector<CHoldCandidate> &candidates, std::string &detected);

/// What to send to some receivers when a held line is released.
struct CHeldSend
{
	std::vector<TDataSetRow> Receivers;
	ucstring Content; // the translation with its "[XX] " prefix, or the original
	bool Translated;
	std::string SourceLang; // upper case in the prefix; lower case here
	std::string TargetLang;
	std::string TranslatedUtf8; // without prefix, for the chat log

	CHeldSend()
	    : Translated(false)
	{
	}
};

/// A held line, released: who gets what. Every held receiver is in exactly one CHeldSend.
struct CHeldRelease
{
	TDataSetRow Sender;
	uint8 Mode;
	NLMISC::CEntityId DynChatChanID;
	std::string SenderName;
	ucstring Original; // the line as written, for a receiver who can no longer take the translation
	std::vector<CHeldSend> Sends;

	CHeldRelease()
	    : Mode(0)
	    , DynChatChanID(NLMISC::CEntityId::Unknown)
	{
	}
};

/// The held lines, keyed by job id. Main thread only.
class CChatHoldTable
{
public:
	/// Registers a held line; the job id comes back (never 0). targets hold only the held receivers.
	uint64 add(const TDataSetRow &sender, uint8 mode, const NLMISC::CEntityId &dynChatChanID, const std::string &senderName, const ucstring &original, const std::vector<CTranslationTarget> &targets, uint64 nowMs);

	/// The line was not queued after all (the translator refused it): forget it. Nobody was waiting yet.
	void discard(uint64 jobId) { _Lines.erase(jobId); }

	/// A result arrived: the line leaves the table and is released. false when the job is not
	/// held (never was, already released, or expired: a late result is ignored).
	bool resolve(uint64 jobId, const CTranslationResult &result, CHeldRelease &release);

	/// A held line the answer never came for, over maxAgeMs old: released with the original
	/// and dropped. Fills one release per expired line.
	void expire(uint64 nowMs, uint64 maxAgeMs, std::vector<CHeldRelease> &releases);

	uint32 size() const { return (uint32)_Lines.size(); }

private:
	struct CLine
	{
		TDataSetRow Sender;
		uint8 Mode;
		NLMISC::CEntityId DynChatChanID;
		std::string SenderName;
		ucstring Original;
		std::vector<CTranslationTarget> Targets;
		uint64 EnqueueMs;

		CLine()
		    : Mode(0)
		    , DynChatChanID(NLMISC::CEntityId::Unknown)
		    , EnqueueMs(0)
		{
		}
	};

	static void release(const CLine &line, const CTranslationResult *result, CHeldRelease &out);

	std::map<uint64, CLine> _Lines;
	uint64 _NextId = 1;
};

#endif // RY_CHAT_TRANSLATION_HOLD_H

/* End of chat_translation_hold.h */
