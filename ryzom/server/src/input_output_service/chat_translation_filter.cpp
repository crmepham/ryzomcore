// Ryzom - MMORPG Framework <http://dev.ryzom.com/projects/ryzom/>
// Copyright (C) 2026  Winch Gate Property Limited
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU Affero General Public License as
// published by the Free Software Foundation, either version 3 of the
// License, or (at your option) any later version.
//
// You should have received a copy of the GNU Affero General Public License
// along with this program.  If not, see <http://www.gnu.org/licenses/>.

// pch
#include "stdpch.h"

#include "chat_translation_filter.h"

#include <algorithm>
#include <cstring>
#include <map>
#include <set>

namespace /* anonymous */ {

typedef std::vector<uint32> TCodepoints;

// Tolerant UTF-8 decoder: a broken byte becomes U+FFFD, never an exception.
TCodepoints decodeUtf8(const std::string &text)
{
	TCodepoints out;
	out.reserve(text.size());
	for (std::string::size_type i = 0; i < text.size();)
	{
		const unsigned char c = (unsigned char)text[i];
		uint32 cp = 0xFFFD;
		std::string::size_type len = 1;
		if (c < 0x80)
			cp = c;
		else if (c >= 0xC2 && c < 0xE0 && i + 1 < text.size() && ((unsigned char)text[i + 1] & 0xC0) == 0x80)
		{
			cp = ((c & 0x1Fu) << 6) | ((unsigned char)text[i + 1] & 0x3Fu);
			len = 2;
		}
		else if (c >= 0xE0 && c < 0xF0 && i + 2 < text.size() && ((unsigned char)text[i + 1] & 0xC0) == 0x80 && ((unsigned char)text[i + 2] & 0xC0) == 0x80)
		{
			cp = ((c & 0x0Fu) << 12) | (((unsigned char)text[i + 1] & 0x3Fu) << 6) | ((unsigned char)text[i + 2] & 0x3Fu);
			len = 3;
		}
		else if (c >= 0xF0 && c < 0xF5 && i + 3 < text.size() && ((unsigned char)text[i + 1] & 0xC0) == 0x80 && ((unsigned char)text[i + 2] & 0xC0) == 0x80 && ((unsigned char)text[i + 3] & 0xC0) == 0x80)
		{
			cp = ((c & 0x07u) << 18) | (((unsigned char)text[i + 1] & 0x3Fu) << 12) | (((unsigned char)text[i + 2] & 0x3Fu) << 6) | ((unsigned char)text[i + 3] & 0x3Fu);
			len = 4;
		}
		out.push_back(cp);
		i += len;
	}
	return out;
}

void appendUtf8(std::string &out, uint32 cp)
{
	if (cp < 0x80)
		out += (char)cp;
	else if (cp < 0x800)
	{
		out += (char)(0xC0 | (cp >> 6));
		out += (char)(0x80 | (cp & 0x3F));
	}
	else if (cp < 0x10000)
	{
		out += (char)(0xE0 | (cp >> 12));
		out += (char)(0x80 | ((cp >> 6) & 0x3F));
		out += (char)(0x80 | (cp & 0x3F));
	}
	else
	{
		out += (char)(0xF0 | (cp >> 18));
		out += (char)(0x80 | ((cp >> 12) & 0x3F));
		out += (char)(0x80 | ((cp >> 6) & 0x3F));
		out += (char)(0x80 | (cp & 0x3F));
	}
}

bool isCyrillic(uint32 cp) { return cp >= 0x400 && cp <= 0x52F; }
bool isKana(uint32 cp) { return (cp >= 0x3041 && cp <= 0x3096) || (cp >= 0x30A1 && cp <= 0x30FA) || (cp >= 0x30FD && cp <= 0x30FF) || (cp >= 0xFF66 && cp <= 0xFF9D); }
bool isCjk(uint32 cp) { return (cp >= 0x3400 && cp <= 0x4DBF) || (cp >= 0x4E00 && cp <= 0x9FFF); }
bool isLatin(uint32 cp)
{
	return (cp >= 'a' && cp <= 'z') || (cp >= 'A' && cp <= 'Z') || cp == 0xAA || cp == 0xBA || (cp >= 0xC0 && cp <= 0x24F && cp != 0xD7 && cp != 0xF7);
}
bool isLetter(uint32 cp)
{
	return isLatin(cp) || isCyrillic(cp) || isKana(cp) || isCjk(cp) || (cp >= 0x370 && cp <= 0x3FF) || (cp >= 0xAC00 && cp <= 0xD7AF);
}

uint32 lowerCp(uint32 cp)
{
	if (cp >= 'A' && cp <= 'Z')
		return cp + 32;
	if (cp >= 0xC0 && cp <= 0xDE && cp != 0xD7)
		return cp + 32;
	return cp;
}

std::string lowerAscii(const std::string &text)
{
	std::string out = text;
	for (std::string::iterator it = out.begin(); it != out.end(); ++it)
	{
		if (*it >= 'A' && *it <= 'Z')
			*it = (char)(*it + 32);
	}
	return out;
}

bool isSpaceByte(char c)
{
	return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

bool isAsciiPunct(char c)
{
	return (c >= 33 && c <= 47) || (c >= 58 && c <= 64) || (c >= 91 && c <= 96) || (c >= 123 && c <= 126);
}

// removes every `__tag_<digits>__` (any case) from a lower-case token
std::string withoutPlaceholders(const std::string &lower)
{
	std::string out;
	std::string::size_type pos = 0;
	while (pos < lower.size())
	{
		if (lower.compare(pos, 6, "__tag_") == 0)
		{
			std::string::size_type i = pos + 6;
			while (i < lower.size() && lower[i] >= '0' && lower[i] <= '9')
				++i;
			if (i > pos + 6 && lower.compare(i, 2, "__") == 0)
			{
				pos = i + 2;
				continue;
			}
		}
		out += lower[pos++];
	}
	return out;
}

bool hasLetterCp(const std::string &token)
{
	const TCodepoints cps = decodeUtf8(token);
	for (TCodepoints::const_iterator it = cps.begin(); it != cps.end(); ++it)
	{
		if (isLetter(*it))
			return true;
	}
	return false;
}

//-----------------------------------------------
//	Stopword lists. Words that two of the four languages share (la, que, en, es, un, de, no, si, y, on, me...)
//	are left out on purpose: a hit must point at one language.
//-----------------------------------------------

const char *const s_EnglishWords[] = { "the", "and", "you", "is", "are", "to", "of", "it", "that", "this", "for", "with", "have", "not", "what", "can", "my", "your",
	"who", "where", "how", "do", "does", "want", "anyone", "need", "looking", "any", "just", "please", "thanks", "hello", "there", "here", "who", "was", "were", "will",
	"would", "got", "get", "has", "from", "but", "they", "we", "i", "don" };
const char *const s_FrenchWords[] = { "le", "les", "des", "une", "est", "et", "je", "vous", "nous", "pas", "qui", "pour", "avec", "dans", "sur", "mais", "où",
	"cette", "mon", "au", "aux", "suis", "bonjour", "salut", "merci", "oui", "il", "elle", "ils", "ne", "ai", "ça", "cherche", "vend", "quelqu", "bonsoir",
	"très", "sont", "avez", "avoir", "être", "ou", "ce", "ton", "ta", "sa", "ses", "notre", "votre", "leur", "toi", "moi", "peut", "fait", "tout", "tous", "ici" };
const char *const s_GermanWords[] = { "der", "die", "das", "und", "ist", "nicht", "ich", "ein", "eine", "einen", "mit", "für", "von", "auf", "wer", "wie", "was", "wo",
	"bitte", "danke", "hallo", "ja", "nein", "kann", "habe", "hab", "suche", "verkaufe", "kaufe", "dir", "mir", "mich", "sind", "bin", "wir", "ihr", "auch", "noch", "oder",
	"aber", "dass", "wenn", "nur", "gibt", "heute", "jemand", "mein", "meine", "dein", "deine", "zum", "zur", "dem", "den", "des", "im", "am", "bei", "nach", "sehr", "gut", "hier" };
const char *const s_SpanishWords[] = { "el", "los", "las", "una", "por", "para", "con", "como", "pero", "muy", "esta", "este", "esto", "soy", "eres", "estoy", "estás",
	"hola", "gracias", "buenas", "tengo", "quiero", "busco", "vendo", "alguien", "donde", "dónde", "cuando", "qué", "quién", "sí", "mi", "yo", "nosotros", "tiene", "hay",
	"más", "también", "ya", "aquí", "bien", "vamos", "del", "al", "su", "sus", "mis", "tus", "ese", "esa", "uno", "puedo", "puede", "necesito", "alguna", "todo", "todos", "buenos" };

struct CLangWords
{
	std::set<std::string> En, Fr, De, Es;
	CLangWords()
	{
		for (size_t i = 0; i < sizeof(s_EnglishWords) / sizeof(*s_EnglishWords); ++i) En.insert(s_EnglishWords[i]);
		for (size_t i = 0; i < sizeof(s_FrenchWords) / sizeof(*s_FrenchWords); ++i) Fr.insert(s_FrenchWords[i]);
		for (size_t i = 0; i < sizeof(s_GermanWords) / sizeof(*s_GermanWords); ++i) De.insert(s_GermanWords[i]);
		for (size_t i = 0; i < sizeof(s_SpanishWords) / sizeof(*s_SpanishWords); ++i) Es.insert(s_SpanishWords[i]);
		// a word in two lists would score for both: keep only the one-language words
		removeShared();
	}
	void removeShared()
	{
		std::set<std::string> *lists[4] = { &En, &Fr, &De, &Es };
		std::set<std::string> shared;
		for (int a = 0; a < 4; ++a)
			for (int b = a + 1; b < 4; ++b)
				for (std::set<std::string>::const_iterator it = lists[a]->begin(); it != lists[a]->end(); ++it)
					if (lists[b]->count(*it))
						shared.insert(*it);
		for (int a = 0; a < 4; ++a)
			for (std::set<std::string>::const_iterator it = shared.begin(); it != shared.end(); ++it)
				lists[a]->erase(*it);
	}
};

const CLangWords &langWords()
{
	static const CLangWords words;
	return words;
}

} // anonymous namespace

const std::vector<std::string> &builtInTrivialChatTokens()
{
	static std::vector<std::string> tokens;
	if (tokens.empty())
	{
		static const char *const list[] = {
			"gg", "lol", "lmao", "rofl", "ty", "thx", "tyvm", "thanks", "np", "ok", "okay", "k", "kk", "brb", "afk", "gn", "gl", "hf", "glhf", "wp", "gj", "omg", "rip",
			"o/", "\\o", "o7", "^^", "xd", ":)", ":(", ":d", ":p", ";)", ":o", "<3",
			"hi", "hey", "yo"
		};
		for (size_t i = 0; i < sizeof(list) / sizeof(*list); ++i)
			tokens.push_back(list[i]);
	}
	return tokens;
}

bool isTrivialChatLine(const std::string &utf8, const std::vector<std::string> &extraWords)
{
	static const std::set<std::string> builtIn(builtInTrivialChatTokens().begin(), builtInTrivialChatTokens().end());
	const std::set<std::string> extra(extraWords.begin(), extraWords.end());
	const std::string text = utf8;

	std::string::size_type pos = 0;
	while (pos < text.size())
	{
		while (pos < text.size() && isSpaceByte(text[pos]))
			++pos;
		std::string::size_type end = pos;
		while (end < text.size() && !isSpaceByte(text[end]))
			++end;
		if (end == pos)
			break;
		std::string token = lowerAscii(text.substr(pos, end - pos));
		pos = end;

		token = withoutPlaceholders(token);
		if (token.empty())
			continue; // item link / URL placeholders
		if (builtIn.count(token) || extra.count(token))
			continue;
		// "GG!" and "(lol)": the word without the punctuation around it
		std::string::size_type b = 0, e = token.size();
		while (b < e && isAsciiPunct(token[b]))
			++b;
		while (e > b && isAsciiPunct(token[e - 1]))
			--e;
		const std::string core = token.substr(b, e - b);
		if (core.empty())
			continue;
		if (builtIn.count(core) || extra.count(core))
			continue;
		if (!hasLetterCp(core))
			continue; // digits, punctuation, emoji
		return false;
	}
	return true;
}

std::string detectChatLanguage(const std::string &utf8, const std::string &senderHint)
{
	const std::string clean = withoutPlaceholders(lowerAscii(utf8));
	const TCodepoints cps = decodeUtf8(clean);

	uint32 letters = 0, cyrillic = 0, kana = 0, cjk = 0, latin = 0;
	for (TCodepoints::const_iterator it = cps.begin(); it != cps.end(); ++it)
	{
		if (!isLetter(*it))
			continue;
		++letters;
		if (isCyrillic(*it)) ++cyrillic;
		else if (isKana(*it)) ++kana;
		else if (isCjk(*it)) ++cjk;
		else if (isLatin(*it)) ++latin;
	}
	if (letters == 0)
		return std::string();
	if ((kana + cjk) * 2 >= letters)
		return "ja";
	if (cyrillic * 5 >= letters * 3)
		return "ru";
	if (latin * 5 < letters * 3)
		return std::string(); // mixed or other scripts: no guess

	// score the Latin text: whole-word hits and diacritic hints
	std::map<std::string, uint32> score;
	score["en"] = score["fr"] = score["de"] = score["es"] = 0;
	const CLangWords &words = langWords();
	uint32 decisive = 0; // a decisive diacritic alone may carry the answer
	std::string decisiveLang;

	std::string token;
	for (size_t i = 0; i <= cps.size(); ++i)
	{
		const uint32 cp = i < cps.size() ? cps[i] : 0;
		if (i < cps.size() && isLatin(cp))
		{
			appendUtf8(token, lowerCp(cp));
			// diacritic hints (the text is lower-cased)
			switch (lowerCp(cp))
			{
			case 0xDF: case 0xE4: case 0xF6: case 0xFC: // ss ae oe ue
				score["de"] += 2;
				if (lowerCp(cp) == 0xDF) { ++decisive; decisiveLang = "de"; }
				break;
			case 0xF1: // n tilde
				score["es"] += 2;
				++decisive;
				decisiveLang = "es";
				break;
			case 0xE1: case 0xED: case 0xF3: case 0xFA: // a i o u acute
				score["es"] += 1;
				break;
			case 0xE9: case 0xE8: case 0xEA: case 0xE7: case 0xE0: case 0xE2: case 0xF4: case 0xEE: case 0xF9: case 0xFB: case 0x153:
				score["fr"] += 1;
				break;
			default:
				break;
			}
		}
		else
		{
			if (!token.empty())
			{
				if (words.En.count(token)) ++score["en"];
				else if (words.Fr.count(token)) ++score["fr"];
				else if (words.De.count(token)) ++score["de"];
				else if (words.Es.count(token)) ++score["es"];
				token.clear();
			}
			// the Spanish inverted marks decide on their own
			if (i < cps.size() && (cp == 0xBF || cp == 0xA1))
			{
				score["es"] += 2;
				++decisive;
				decisiveLang = "es";
			}
		}
	}

	const std::string hint = lowerAscii(senderHint);
	std::vector<std::pair<uint32, std::string> > ranked;
	for (std::map<std::string, uint32>::const_iterator it = score.begin(); it != score.end(); ++it)
		ranked.push_back(std::make_pair(it->second, it->first));
	// highest score first; on equal scores the sender's language goes first (tie-breaker only)
	std::sort(ranked.begin(), ranked.end(), [&hint](const std::pair<uint32, std::string> &a, const std::pair<uint32, std::string> &b) {
		if (a.first != b.first)
			return a.first > b.first;
		return (a.second == hint) > (b.second == hint);
	});
	const std::string best = ranked[0].second;
	const uint32 bestScore = ranked[0].first;
	const uint32 secondScore = ranked[1].first;
	if (bestScore == 0)
		return std::string();

	const uint32 lead = bestScore - secondScore;
	if (bestScore >= 2 && (lead >= 2 || (lead >= 1 && hint == best)))
		return best;
	// a decisive character (sharp s, n tilde, inverted marks) alone, as long as nothing else scores as high
	if (decisive > 0 && decisiveLang == best && lead >= 1)
		return best;
	return std::string();
}

/* End of chat_translation_filter.cpp */
