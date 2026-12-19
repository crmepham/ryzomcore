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

#ifndef RY_BUILDER_DECOR_FILE_H
#define RY_BUILDER_DECOR_FILE_H

/*
 * The text of a decoration file (leveldesign/primitives/classicplus/decor_<region>.txt), read and written with the standard
 * library only (so that it can be tested alone). One decoration per line:
 *
 *   <id> <sheet> <x> <y> <z> <yaw> <pitch> <roll> <scale> <color>
 *
 * id: unique number (unique in the whole shard), sheet: item sheet with its extension (icfsl.sitem), x y z in meters, angles
 * in degrees, scale 1 = the size of the shape, color the item colour index 0..7 or -1 for the default. Empty lines and lines
 * that start with # are comments; text after a # at the end of a decoration line is a comment too. Lines that are neither
 * (a typo) are kept as they are and reported by parse(), never lost by a write.
 * A light (a point light, invisible, that lights the ground, buildings and characters) has a line of its own kind:
 *
 *   light <id> <x> <y> <z> <r> <g> <b> <radius> <intensity> <flicker> [<night>]
 *
 * r g b the colour 0..255, radius in meters (1..30), intensity 0..4 (1 = the colour as it is), flicker none, candle or fire,
 * night 1 (default when missing) when the light only shines at night, 0 when it shines all day. Ids are shared with the items.
 * An untouched decoration keeps its line exactly as it was; a changed one is rewritten in place; a new one goes at the end.
 */

#include <string>
#include <vector>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace BuilderDecorFile
{

struct SEntry
{
	SEntry()
		: Id(0), X(0.f), Y(0.f), Z(0.f), Yaw(0.f), Pitch(0.f), Roll(0.f), Scale(1.f), Color(-1), IsLight(false), R(255), G(200), B(140),
		  Radius(8.f), Intensity(1.f), Flicker(2), NightOnly(true)
	{
	}

	uint32_t Id;
	std::string Sheet;
	float X, Y, Z;
	float Yaw, Pitch, Roll;
	float Scale;
	int Color;
	// a light (IsLight, Sheet is empty): colour 0..255, radius in meters, intensity, flicker 0 none 1 candle 2 fire, only at night
	bool IsLight;
	int R, G, B;
	float Radius, Intensity;
	int Flicker;
	bool NightOnly;

	bool operator==(const SEntry &o) const
	{
		return Id == o.Id && Sheet == o.Sheet && X == o.X && Y == o.Y && Z == o.Z && Yaw == o.Yaw && Pitch == o.Pitch && Roll == o.Roll
			&& Scale == o.Scale && Color == o.Color
			&& IsLight == o.IsLight && R == o.R && G == o.G && B == o.B && Radius == o.Radius && Intensity == o.Intensity && Flicker == o.Flicker
			&& NightOnly == o.NightOnly;
	}
};

inline const char *flickerName(int flicker)
{
	return flicker == 1 ? "candle" : (flicker == 2 ? "fire" : "none");
}

/// 0 none, 1 candle, 2 fire, -1 if the text is none of them
inline int flickerFromName(const std::string &name)
{
	if (name == "none")
		return 0;
	if (name == "candle")
		return 1;
	if (name == "fire")
		return 2;
	return -1;
}

/// A light line: fields f[0] is "light"
inline bool parseLightFields(const std::vector<std::string> &f, SEntry &entry, std::string &error)
{
	if (f.size() != 11 && f.size() != 12)
	{
		error = "expected 10 or 11 fields (light id x y z r g b radius intensity flicker [night])";
		return false;
	}
	char *end = NULL;
	const unsigned long id = strtoul(f[1].c_str(), &end, 10);
	if (f[1].empty() || *end != 0 || id == 0 || id > 0xffffffffUL)
	{
		error = "bad id '" + f[1] + "'";
		return false;
	}
	float v[8]; // x y z r g b radius intensity
	for (int i = 0; i < 8; ++i)
	{
		const std::string &t = f[2 + i];
		v[i] = (float)strtod(t.c_str(), &end);
		if (t.empty() || *end != 0 || v[i] != v[i] || v[i] > 1e8f || v[i] < -1e8f)
		{
			error = "bad number '" + t + "'";
			return false;
		}
	}
	if (v[3] < 0.f || v[3] > 255.f || v[4] < 0.f || v[4] > 255.f || v[5] < 0.f || v[5] > 255.f)
	{
		error = "bad colour (0..255)";
		return false;
	}
	if (v[6] < 1.f || v[6] > 30.f)
	{
		error = "bad radius (1..30 meters)";
		return false;
	}
	if (v[7] < 0.f || v[7] > 4.f)
	{
		error = "bad intensity (0..4)";
		return false;
	}
	const int flicker = flickerFromName(f[10]);
	if (flicker < 0)
	{
		error = "bad flicker '" + f[10] + "' (none, candle or fire)";
		return false;
	}
	bool night = true;
	if (f.size() == 12)
	{
		if (f[11] != "0" && f[11] != "1")
		{
			error = "bad night flag '" + f[11] + "' (0 or 1)";
			return false;
		}
		night = f[11] == "1";
	}
	entry = SEntry();
	entry.Id = (uint32_t)id;
	entry.IsLight = true;
	entry.X = v[0];
	entry.Y = v[1];
	entry.Z = v[2];
	entry.R = (int)(v[3] + 0.5f);
	entry.G = (int)(v[4] + 0.5f);
	entry.B = (int)(v[5] + 0.5f);
	entry.Radius = v[6];
	entry.Intensity = v[7];
	entry.Flicker = flicker;
	entry.NightOnly = night;
	return true;
}

/// The decoration of a line without comment, false if the line is not one (the reason in error)
inline bool parseLine(const std::string &line, SEntry &entry, std::string &error)
{
	std::string text = line;
	const size_t hash = text.find('#');
	if (hash != std::string::npos)
		text.resize(hash);
	// the fields
	std::vector<std::string> f;
	size_t pos = 0;
	while (pos < text.size())
	{
		while (pos < text.size() && (text[pos] == ' ' || text[pos] == '\t' || text[pos] == '\r'))
			++pos;
		const size_t start = pos;
		while (pos < text.size() && text[pos] != ' ' && text[pos] != '\t' && text[pos] != '\r')
			++pos;
		if (pos > start)
			f.push_back(text.substr(start, pos - start));
	}
	if (!f.empty() && f[0] == "light")
		return parseLightFields(f, entry, error);
	if (f.size() != 10)
	{
		error = "expected 10 fields (id sheet x y z yaw pitch roll scale color)";
		return false;
	}
	char *end = NULL;
	const unsigned long id = strtoul(f[0].c_str(), &end, 10);
	if (f[0].empty() || *end != 0 || id == 0 || id > 0xffffffffUL)
	{
		error = "bad id '" + f[0] + "'";
		return false;
	}
	float v[7];
	for (int i = 0; i < 7; ++i)
	{
		const std::string &t = f[2 + i];
		v[i] = (float)strtod(t.c_str(), &end);
		if (t.empty() || *end != 0 || v[i] != v[i] || v[i] > 1e8f || v[i] < -1e8f)
		{
			error = "bad number '" + t + "'";
			return false;
		}
	}
	const long color = strtol(f[9].c_str(), &end, 10);
	if (*end != 0 || color < -1 || color > 7)
	{
		error = "bad color '" + f[9] + "' (-1 or 0..7)";
		return false;
	}
	entry = SEntry();
	entry.Id = (uint32_t)id;
	entry.Sheet = f[1];
	entry.X = v[0];
	entry.Y = v[1];
	entry.Z = v[2];
	entry.Yaw = v[3];
	entry.Pitch = v[4];
	entry.Roll = v[5];
	entry.Scale = v[6];
	entry.Color = (int)color;
	return true;
}

inline std::string formatLine(const SEntry &e)
{
	char buffer[512];
	if (e.IsLight)
	{
		snprintf(buffer, sizeof(buffer), "light %u %.3f %.3f %.3f %d %d %d %.2f %.3f %s %d", (unsigned)e.Id, e.X, e.Y, e.Z, e.R, e.G, e.B, e.Radius,
			e.Intensity, flickerName(e.Flicker), e.NightOnly ? 1 : 0);
		return buffer;
	}
	snprintf(buffer, sizeof(buffer), "%u %s %.3f %.3f %.3f %.2f %.2f %.2f %.3f %d", (unsigned)e.Id, e.Sheet.c_str(), e.X, e.Y, e.Z, e.Yaw,
		e.Pitch, e.Roll, e.Scale, e.Color);
	return buffer;
}

class CDecorFile
{
public:
	/// Read the text of a file (replaces what the object had). Returns the lines that could not be read in errors ("line N: reason").
	void parse(const std::string &text, std::vector<std::string> *errors = NULL)
	{
		_Lines.clear();
		size_t pos = 0;
		unsigned number = 0;
		while (pos < text.size())
		{
			size_t eol = text.find('\n', pos);
			const bool last = eol == std::string::npos;
			if (last)
				eol = text.size();
			std::string raw = text.substr(pos, eol - pos);
			if (!raw.empty() && raw[raw.size() - 1] == '\r')
				raw.resize(raw.size() - 1);
			pos = eol + 1;
			++number;

			SLine line;
			line.Raw = raw;
			line.IsEntry = false;
			const size_t first = raw.find_first_not_of(" \t");
			if (first != std::string::npos && raw[first] != '#')
			{
				std::string error;
				if (parseLine(raw, line.Entry, error))
					line.IsEntry = true;
				else if (errors)
				{
					char n[32];
					snprintf(n, sizeof(n), "line %u: ", number);
					errors->push_back(std::string(n) + error);
				}
			}
			_Lines.push_back(line);
		}
	}

	/// The text of the file: the untouched lines as they were
	std::string write() const
	{
		std::string out;
		for (size_t i = 0; i < _Lines.size(); ++i)
		{
			out += _Lines[i].Raw;
			out += "\n";
		}
		return out;
	}

	/// A header comment for a file that does not exist yet
	void startNew()
	{
		_Lines.clear();
		SLine line;
		line.IsEntry = false;
		line.Raw = "# Classic+ decorations (item models placed with the Builder). One per line:";
		_Lines.push_back(line);
		line.Raw = "# id sheet x y z yaw pitch roll scale color   (meters, degrees, color -1 or 0..7)";
		_Lines.push_back(line);
		line.Raw = "# light id x y z r g b radius intensity flicker night   (point light: colour 0..255, radius 1..30 m, flicker none|candle|fire, night 1|0)";
		_Lines.push_back(line);
	}

	size_t numEntries() const
	{
		size_t n = 0;
		for (size_t i = 0; i < _Lines.size(); ++i)
			n += _Lines[i].IsEntry ? 1 : 0;
		return n;
	}

	std::vector<SEntry> entries() const
	{
		std::vector<SEntry> r;
		for (size_t i = 0; i < _Lines.size(); ++i)
			if (_Lines[i].IsEntry)
				r.push_back(_Lines[i].Entry);
		return r;
	}

	const SEntry *find(uint32_t id) const
	{
		for (size_t i = 0; i < _Lines.size(); ++i)
			if (_Lines[i].IsEntry && _Lines[i].Entry.Id == id)
				return &_Lines[i].Entry;
		return NULL;
	}

	/// false if the id exists already
	bool add(const SEntry &e)
	{
		if (find(e.Id))
			return false;
		SLine line;
		line.IsEntry = true;
		line.Entry = e;
		line.Raw = formatLine(e);
		_Lines.push_back(line);
		return true;
	}

	/// Replace the decoration of that id; false if there is none. A line that does not change keeps its text.
	bool update(const SEntry &e)
	{
		for (size_t i = 0; i < _Lines.size(); ++i)
		{
			if (_Lines[i].IsEntry && _Lines[i].Entry.Id == e.Id)
			{
				if (!(_Lines[i].Entry == e))
				{
					_Lines[i].Entry = e;
					_Lines[i].Raw = formatLine(e);
				}
				return true;
			}
		}
		return false;
	}

	bool remove(uint32_t id)
	{
		for (size_t i = 0; i < _Lines.size(); ++i)
		{
			if (_Lines[i].IsEntry && _Lines[i].Entry.Id == id)
			{
				_Lines.erase(_Lines.begin() + i);
				return true;
			}
		}
		return false;
	}

private:
	struct SLine
	{
		std::string Raw;
		bool IsEntry;
		SEntry Entry;
	};
	std::vector<SLine> _Lines;
};

} // namespace BuilderDecorFile

#endif // RY_BUILDER_DECOR_FILE_H
