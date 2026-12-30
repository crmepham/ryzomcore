// Classic+: the key under which the files of the Hall of Fame keep a character, without any link to the game so that it can be tested alone.
// The text of an entity id is "(id:type:creator:dynamic)", and the dynamic part is the front end that the character logged in through:
// it changes from one login to the next. The key has 00 there, so that a character has one entry whatever its front end.

#ifndef RY_CHARACTER_KEY_H
#define RY_CHARACTER_KEY_H

#include <algorithm>
#include <string>

/// The key of the text of an entity id. Any other text (an account, a test name) is returned as it is.
inline std::string characterKey(const std::string &eid)
{
	if (eid.size() < 2 || eid[0] != '(' || eid[eid.size() - 1] != ')' || std::count(eid.begin(), eid.end(), ':') != 3)
		return eid;
	return eid.substr(0, eid.rfind(':')) + ":00)";
}

#endif // RY_CHARACTER_KEY_H
