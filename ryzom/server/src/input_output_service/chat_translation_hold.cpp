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


#include "chat_translation_hold.h"

#include "chat_translation_filter.h"

#include "game_share/chat_translation.h"
#include "server_share/chat_translation_provider.h"

#include <algorithm>
#include <set>

bool analyseChatLineForHold(const std::string &utf8, const std::string &senderLanguage, std::string &detected)
{
	detected.clear();
	std::string masked;
	std::vector<std::string> tags;
	if (!maskTranslationTags(utf8, masked, tags))
		return false;
	if (isTrivialChatLine(masked, TRANSLATION::currentKeepWords()))
		return false;
	detected = detectChatLanguage(masked, senderLanguage);
	return true;
}

bool chatTranslationHoldsReader(const std::string &detected, const CHoldCandidate &reader)
{
	if (!reader.Enabled || !TRANSLATION::isSupportedLanguageCode(reader.Target))
		return false;
	if (!detected.empty() && chatTranslationSkipsSource(detected, reader.Target, reader.OptOut))
		return false;
	return true;
}

std::vector<TDataSetRow> chooseHeldReaders(const std::string &utf8, const std::string &senderLanguage, const std::vector<CHoldCandidate> &candidates, std::string &detected)
{
	std::vector<TDataSetRow> held;
	if (!analyseChatLineForHold(utf8, senderLanguage, detected))
		return held;
	for (std::vector<CHoldCandidate>::const_iterator it = candidates.begin(); it != candidates.end(); ++it)
	{
		if (chatTranslationHoldsReader(detected, *it))
			held.push_back(it->Row);
	}
	return held;
}

uint64 CChatHoldTable::add(const TDataSetRow &sender, uint8 mode, const NLMISC::CEntityId &dynChatChanID, const std::string &senderName, const ucstring &original, const std::vector<CTranslationTarget> &targets, uint64 nowMs)
{
	CLine line;
	line.Sender = sender;
	line.Mode = mode;
	line.DynChatChanID = dynChatChanID;
	line.SenderName = senderName;
	line.Original = original;
	line.Targets = targets;
	line.EnqueueMs = nowMs;
	const uint64 id = _NextId++;
	_Lines[id] = line;
	return id;
}

void CChatHoldTable::release(const CLine &line, const CTranslationResult *result, CHeldRelease &out)
{
	out.Sender = line.Sender;
	out.Mode = line.Mode;
	out.DynChatChanID = line.DynChatChanID;
	out.SenderName = line.SenderName;
	out.Original = line.Original;
	out.Sends.clear();

	// a receiver appears in exactly one send, even when a list names him twice
	std::set<TDataSetRow> placed;
	CHeldSend original;
	original.Content = line.Original;

	for (std::vector<CTranslationTarget>::const_iterator tit = line.Targets.begin(); tit != line.Targets.end(); ++tit)
	{
		const CTranslationDelivery *delivery = 0;
		if (result && result->Status == CTranslationResult::Ok)
		{
			for (std::vector<CTranslationDelivery>::const_iterator dit = result->Deliveries.begin(); dit != result->Deliveries.end(); ++dit)
			{
				if (dit->TargetLang == tit->Lang && !dit->Text.empty())
				{
					delivery = &*dit;
					break;
				}
			}
		}

		CHeldSend translated;
		if (delivery)
		{
			translated.Translated = true;
			translated.SourceLang = result->SourceLanguage;
			translated.TargetLang = tit->Lang;
			translated.TranslatedUtf8 = delivery->Text;
			std::string prefix;
			if (!result->SourceLanguage.empty())
			{
				std::string code = result->SourceLanguage;
				std::transform(code.begin(), code.end(), code.begin(), [](unsigned char c) { return (char)((c >= 'a' && c <= 'z') ? c - 'a' + 'A' : c); });
				prefix = "[" + code + "] ";
			}
			translated.Content.fromUtf8(prefix + delivery->Text);
		}

		for (std::vector<TDataSetRow>::const_iterator rit = tit->Receivers.begin(); rit != tit->Receivers.end(); ++rit)
		{
			if (!placed.insert(*rit).second)
				continue;
			if (delivery)
				translated.Receivers.push_back(*rit);
			else
				original.Receivers.push_back(*rit);
		}
		if (!translated.Receivers.empty())
			out.Sends.push_back(translated);
	}
	if (!original.Receivers.empty())
		out.Sends.push_back(original);
}

bool CChatHoldTable::resolve(uint64 jobId, const CTranslationResult &result, CHeldRelease &out)
{
	std::map<uint64, CLine>::iterator it = _Lines.find(jobId);
	if (it == _Lines.end())
		return false;
	release(it->second, &result, out);
	_Lines.erase(it);
	return true;
}

void CChatHoldTable::expire(uint64 nowMs, uint64 maxAgeMs, std::vector<CHeldRelease> &releases)
{
	for (std::map<uint64, CLine>::iterator it = _Lines.begin(); it != _Lines.end();)
	{
		if (nowMs >= it->second.EnqueueMs && nowMs - it->second.EnqueueMs >= maxAgeMs)
		{
			releases.push_back(CHeldRelease());
			release(it->second, 0, releases.back());
			it = _Lines.erase(it);
		}
		else
			++it;
	}
}

/* End of chat_translation_hold.cpp */
