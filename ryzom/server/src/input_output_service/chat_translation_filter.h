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

#ifndef RY_CHAT_TRANSLATION_FILTER_H
#define RY_CHAT_TRANSLATION_FILTER_H

#include "nel/misc/types_nl.h"

#include <string>
#include <vector>

/// Pure functions that spare a translation request: lines that need none, and a local guess of the
/// language a line is written in. No state, no threads, no network.

/// True when the line has nothing to translate: it only consists of common chat tokens (gg, lol, ty,
/// o7, :), <3 ...), words of extraWords (the keep list, lower case), `__TAG_n__` placeholders (item
/// links, URLs) and tokens without any letter (digits, punctuation, emoji). An empty line is trivial.
/// Matching is case-insensitive and ignores punctuation around a word ("GG!" is gg).
bool isTrivialChatLine(const std::string &utf8, const std::vector<std::string> &extraWords);

/// The built-in common chat tokens (lower case), the one place to extend the default list.
const std::vector<std::string> &builtInTrivialChatTokens();

/// The language a line is written in: "ru", "ja", "en", "fr", "de" or "es", or "" when not certain.
/// Cyrillic or kana/CJK letters decide by script; Latin text is scored with short common-word lists
/// and diacritics and answered only with at least 2 points and a clear lead over the runner-up
/// (or a lead of 1 that agrees with senderHint, the sender's client language, which is only ever a
/// tie-breaker). `__TAG_n__` placeholders are ignored.
std::string detectChatLanguage(const std::string &utf8, const std::string &senderHint);

#endif // RY_CHAT_TRANSLATION_FILTER_H

/* End of chat_translation_filter.h */
