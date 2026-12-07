// Classic+: persistent registry of the cult and Kami/Karavan fame of every character.
// See cult_registry.h.

#include "stdpch.h"

#include "nel/misc/path.h"
#include "nel/misc/time_nl.h"
#include "nel/misc/eid_translator.h"
#include "game_share/pvp_clan.h"
#include "server_share/r2_variables.h"

#include "egs_variables.h"
#include "player_manager/character.h"
#include "guild_manager/fame_manager.h"
#include "cult_registry.h"

using namespace std;
using namespace NLMISC;

static const TTime WriteIntervalMs = 30000;

//-----------------------------------------------------------------------------
CCultRegistry &CCultRegistry::getInstance()
{
	static CCultRegistry instance;
	return instance;
}

//-----------------------------------------------------------------------------
bool CCultRegistry::enabled() const
{
	return !CultRegistryFile.get().empty() && !IsRingShard;
}

//-----------------------------------------------------------------------------
// JSON helpers
//-----------------------------------------------------------------------------
static void appendJsonString(string &out, const string &s)
{
	out += '"';
	for (string::size_type i = 0; i < s.size(); ++i)
	{
		unsigned char ch = (unsigned char)s[i];
		switch (ch)
		{
		case '"':	out += "\\\""; break;
		case '\\':	out += "\\\\"; break;
		case '\n':	out += "\\n"; break;
		case '\r':	out += "\\r"; break;
		case '\t':	out += "\\t"; break;
		default:
			if (ch < 0x20)
				out += toString("\\u%04x", (unsigned int)ch);
			else
				out += (char)ch; // UTF-8 bytes are passed through
		}
	}
	out += '"';
}

// Reads a JSON string whose opening quote is at s[pos]. On success pos is after the closing quote.
static bool parseJsonString(const string &s, string::size_type &pos, string &out)
{
	out.clear();
	if (pos >= s.size() || s[pos] != '"')
		return false;
	++pos;
	while (pos < s.size())
	{
		char ch = s[pos++];
		if (ch == '"')
			return true;
		if (ch != '\\')
		{
			out += ch;
			continue;
		}
		if (pos >= s.size())
			return false;
		char e = s[pos++];
		switch (e)
		{
		case 'n': out += '\n'; break;
		case 'r': out += '\r'; break;
		case 't': out += '\t'; break;
		case 'b': out += '\b'; break;
		case 'f': out += '\f'; break;
		case 'u':
			{
				if (pos + 4 > s.size())
					return false;
				unsigned int code = 0;
				for (int i = 0; i < 4; ++i)
				{
					char h = s[pos++];
					code <<= 4;
					if (h >= '0' && h <= '9') code |= (h - '0');
					else if (h >= 'a' && h <= 'f') code |= (h - 'a' + 10);
					else if (h >= 'A' && h <= 'F') code |= (h - 'A' + 10);
					else return false;
				}
				// we only write \u00xx for control chars, but accept any BMP code point
				if (code < 0x80)
					out += (char)code;
				else if (code < 0x800)
				{
					out += (char)(0xC0 | (code >> 6));
					out += (char)(0x80 | (code & 0x3F));
				}
				else
				{
					out += (char)(0xE0 | (code >> 12));
					out += (char)(0x80 | ((code >> 6) & 0x3F));
					out += (char)(0x80 | (code & 0x3F));
				}
			}
			break;
		default: out += e; break; // \" \\ \/
		}
	}
	return false;
}

// Finds key (e.g. "\"cult\":") at or after pos and returns the position just after it, or npos.
static string::size_type findKey(const string &s, const char *key, string::size_type from, string::size_type to)
{
	string::size_type p = s.find(key, from);
	if (p == string::npos || p >= to)
		return string::npos;
	return p + strlen(key);
}

static bool readNumberAfter(const string &s, const char *key, string::size_type from, string::size_type to, sint64 &value)
{
	string::size_type p = findKey(s, key, from, to);
	if (p == string::npos)
		return false;
	value = (sint64)strtoll(s.c_str() + p, NULL, 10);
	return true;
}

//-----------------------------------------------------------------------------
void CCultRegistry::load(const string &file)
{
	_Records.clear();
	if (!CFile::fileExists(file))
		return;

	string s;
	{
		FILE *f = nlfopen(file, "rb");
		if (!f)
		{
			nlwarning("CultRegistry: cannot open '%s' for reading", file.c_str());
			return;
		}
		char buf[8192];
		size_t n;
		while ((n = fread(buf, 1, sizeof(buf), f)) > 0)
			s.append(buf, n);
		fclose(f);
	}

	if (s.find("\"characters\"") == string::npos)
	{
		nlwarning("CultRegistry: '%s' is malformed (no characters list), starting empty", file.c_str());
		return;
	}

	// one record starts at each {"eid":
	static const char *startKey = "{\"eid\":";
	string::size_type p = s.find(startKey);
	bool bad = false;
	while (p != string::npos)
	{
		string::size_type next = s.find(startKey, p + 1);
		string::size_type end = (next == string::npos) ? s.size() : next;

		CRecord r;
		string::size_type pos = p + strlen(startKey);
		bool ok = parseJsonString(s, pos, r.Eid);
		string::size_type k;
		if (ok && (k = findKey(s, "\"name\":", pos, end)) != string::npos)
		{
			pos = k;
			ok = parseJsonString(s, pos, r.Name);
		}
		else
			ok = false;
		if (ok && (k = findKey(s, "\"civ\":", pos, end)) != string::npos)
		{
			pos = k;
			ok = parseJsonString(s, pos, r.Civ);
		}
		else
			ok = false;
		if (ok && (k = findKey(s, "\"cult\":", pos, end)) != string::npos)
		{
			pos = k;
			ok = parseJsonString(s, pos, r.Cult);
		}
		else
			ok = false;

		sint64 v;
		if (ok && (k = findKey(s, "\"fame\":{", pos, end)) != string::npos)
		{
			if (readNumberAfter(s, "\"kami\":", k, end, v)) r.Fame[0] = (sint32)v;
			if (readNumberAfter(s, "\"karavan\":", k, end, v)) r.Fame[1] = (sint32)v;
			pos = k;
		}
		if (ok && (k = findKey(s, "\"max\":{", pos, end)) != string::npos)
		{
			if (readNumberAfter(s, "\"kami\":", k, end, v)) r.Max[0] = (sint32)v;
			if (readNumberAfter(s, "\"karavan\":", k, end, v)) r.Max[1] = (sint32)v;
			pos = k;
		}
		if (ok && readNumberAfter(s, "\"declared_at\":", pos, end, v))
			r.DeclaredAt = (uint32)v;
		if (ok && (k = findKey(s, "\"max_at\":{", pos, end)) != string::npos)
		{
			if (readNumberAfter(s, "\"kami\":", k, end, v)) r.MaxAt[0] = (uint32)v;
			if (readNumberAfter(s, "\"karavan\":", k, end, v)) r.MaxAt[1] = (uint32)v;
		}

		if (ok)
		{
			CEntityId id;
			id.fromString(r.Eid.c_str());
			if (id != CEntityId::Unknown)
				_Records[id.getShortId()] = r;
			else
				bad = true;
		}
		else
			bad = true;

		p = next;
	}

	if (bad)
		nlwarning("CultRegistry: some records of '%s' could not be read and were dropped", file.c_str());
	nlinfo("CultRegistry: loaded %u characters from '%s'", (uint)_Records.size(), file.c_str());
}

//-----------------------------------------------------------------------------
void CCultRegistry::ensureLoaded()
{
	if (_Loaded)
		return;
	_Loaded = true;
	load(CultRegistryFile.get());
	_LastWrite = CTime::getLocalTime();
}

//-----------------------------------------------------------------------------
void CCultRegistry::update(CCharacter *c, bool cultDeclaredNow)
{
	if (!c || !enabled())
		return;
	ensureLoaded();

	// Classic+: the hall of fame is for the players: staff characters (any account privilege) are left out,
	// and removed if they were recorded before
	if (c->haveAnyPrivilege())
	{
		remove(c->getId());
		return;
	}

	const uint32 now = CTime::getSecondsSince1970();
	const CEntityId &id = c->getId();
	CRecord &r = _Records[id.getShortId()];
	const bool isNew = r.Eid.empty();

	r.Eid = id.toString();

	ucstring name = c->getName();
	CEntityIdTranslator::removeShardFromName(name);
	r.Name = name.toUtf8();

	// civ: declared civ if set, else the race
	string civ;
	switch (c->getAllegiance().second)
	{
	case PVP_CLAN::Fyros: civ = "fyros"; break;
	case PVP_CLAN::Matis: civ = "matis"; break;
	case PVP_CLAN::Tryker: civ = "tryker"; break;
	case PVP_CLAN::Zorai: civ = "zorai"; break;
	default:
		switch (c->getRace())
		{
		case EGSPD::CPeople::Fyros: civ = "fyros"; break;
		case EGSPD::CPeople::Matis: civ = "matis"; break;
		case EGSPD::CPeople::Tryker: civ = "tryker"; break;
		case EGSPD::CPeople::Zorai: civ = "zorai"; break;
		default: break;
		}
		break;
	}
	r.Civ = civ;

	// cult
	string cult = "neutral";
	if (c->getAllegiance().first == PVP_CLAN::Kami)
		cult = "kami";
	else if (c->getAllegiance().first == PVP_CLAN::Karavan)
		cult = "karavan";
	if (isNew || cult != r.Cult || cultDeclaredNow)
	{
		if (cult == "neutral")
			r.DeclaredAt = 0;
		else if (cultDeclaredNow)
			r.DeclaredAt = now;
		else
			r.DeclaredAt = 0; // unknown
	}
	r.Cult = cult;

	// fame and caps
	const uint32 factionIndex[2] = { PVP_CLAN::getFactionIndex(PVP_CLAN::Kami), PVP_CLAN::getFactionIndex(PVP_CLAN::Karavan) };
	for (uint i = 0; i < 2; ++i)
	{
		sint32 fame = CFameInterface::getInstance().getFameIndexed(id, factionIndex[i]);
		sint32 maxFame = CFameManager::getInstance().getMaxFameByFactionIndex(c->getAllegiance(), factionIndex[i]);
		r.Fame[i] = fame / kFameMultipler;
		r.Max[i] = maxFame / kFameMultipler;
		if (r.MaxAt[i] == 0 && maxFame > 0 && fame >= maxFame)
			r.MaxAt[i] = now;
	}

	_Dirty = true;
}

//-----------------------------------------------------------------------------
void CCultRegistry::remove(const CEntityId &id)
{
	if (!enabled())
		return;
	ensureLoaded();
	if (_Records.erase(id.getShortId()) > 0)
		_Dirty = true;
}

//-----------------------------------------------------------------------------
bool CCultRegistry::write()
{
	const string file = CultRegistryFile.get();

	string out;
	out.reserve(256 + _Records.size() * 220);
	out += toString("{\"updated\":%u,\"characters\":[", (uint)CTime::getSecondsSince1970());
	bool first = true;
	for (TRecords::const_iterator it = _Records.begin(); it != _Records.end(); ++it)
	{
		const CRecord &r = it->second;
		if (!first)
			out += ',';
		first = false;
		out += "{\"eid\":";
		appendJsonString(out, r.Eid);
		out += ",\"name\":";
		appendJsonString(out, r.Name);
		out += ",\"civ\":";
		appendJsonString(out, r.Civ);
		out += ",\"cult\":";
		appendJsonString(out, r.Cult);
		out += toString(",\"fame\":{\"kami\":%d,\"karavan\":%d}", (int)r.Fame[0], (int)r.Fame[1]);
		out += toString(",\"max\":{\"kami\":%d,\"karavan\":%d}", (int)r.Max[0], (int)r.Max[1]);
		out += toString(",\"declared_at\":%u", (uint)r.DeclaredAt);
		out += toString(",\"max_at\":{\"kami\":%u,\"karavan\":%u}}", (uint)r.MaxAt[0], (uint)r.MaxAt[1]);
	}
	out += "]}\n";

	string dir = CFile::getPath(file);
	if (!dir.empty() && !CFile::isDirectory(dir))
		CFile::createDirectoryTree(dir);

	const string tmp = file + ".tmp";
	FILE *f = nlfopen(tmp, "wb");
	if (!f)
	{
		nlwarning("CultRegistry: cannot open '%s' for writing", tmp.c_str());
		return false;
	}
	bool ok = fwrite(out.data(), 1, out.size(), f) == out.size();
	ok = (fclose(f) == 0) && ok;
	if (!ok)
	{
		nlwarning("CultRegistry: error writing '%s'", tmp.c_str());
		CFile::deleteFile(tmp);
		return false;
	}
	if (!CFile::replaceFile(file, tmp))
	{
		nlwarning("CultRegistry: cannot rename '%s' to '%s'", tmp.c_str(), file.c_str());
		CFile::deleteFile(tmp);
		return false;
	}
	return true;
}

//-----------------------------------------------------------------------------
void CCultRegistry::tickUpdate()
{
	if (!enabled())
		return;
	ensureLoaded();
	if (!_Dirty)
		return;
	TTime now = CTime::getLocalTime();
	if (now - _LastWrite < WriteIntervalMs)
		return;
	_LastWrite = now;
	if (write())
		_Dirty = false;
}

//-----------------------------------------------------------------------------
void CCultRegistry::flush()
{
	if (!enabled() || !_Loaded || !_Dirty)
		return;
	if (write())
		_Dirty = false;
}
