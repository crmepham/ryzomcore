// Classic+: persistent registry of the cult and Kami/Karavan fame of every character, written as one JSON
// file (CultRegistryFile) that the web pages read, also for characters that are offline.

#ifndef RY_CULT_REGISTRY_H
#define RY_CULT_REGISTRY_H

#include "nel/misc/types_nl.h"
#include "nel/misc/entity_id.h"
#include <map>
#include <string>

class CCharacter;

class CCultRegistry
{
public:
	static CCultRegistry &getInstance();

	/// Refreshes the record of a character from its current state and marks the registry dirty.
	/// cultDeclaredNow: the declared cult was just changed (stamps declared_at).
	void update(CCharacter *c, bool cultDeclaredNow = false);

	/// Removes the record of a deleted character.
	void remove(const NLMISC::CEntityId &id);

	/// Called every update: writes the file when dirty, at most every 30 seconds.
	void tickUpdate();

	/// Writes the file now if dirty (service shutdown).
	void flush();

private:
	struct CRecord
	{
		CRecord() : DeclaredAt(0) { for (int i = 0; i < 2; ++i) { Fame[i] = 0; Max[i] = 0; MaxAt[i] = 0; } }
		std::string	Eid;
		std::string	Name;
		std::string	Civ;
		std::string	Cult;
		sint32		Fame[2]; // kami, karavan
		sint32		Max[2];
		uint32		DeclaredAt;
		uint32		MaxAt[2];
	};

	CCultRegistry() : _Loaded(false), _Dirty(false), _LastWrite(0) {}

	bool enabled() const;
	void ensureLoaded();
	void load(const std::string &file);
	bool write();

	typedef std::map<uint64, CRecord> TRecords;
	TRecords	_Records;
	bool		_Loaded;
	bool		_Dirty;
	NLMISC::TTime _LastWrite;
};

#endif // RY_CULT_REGISTRY_H
