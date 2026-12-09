// Classic+ achievements: the definitions file (data_shard/egs/achievements.txt), parsed and validated.
// Kept free of any character code so that the parser can be checked on its own.

#ifndef RY_ACHIEVEMENT_DEFS_H
#define RY_ACHIEVEMENT_DEFS_H

#include "nel/misc/types_nl.h"
#include <map>
#include <string>
#include <vector>

namespace NLMISC { class CLog; }

/// What an achievement measures (see the table in the Classic+ achievements spec)
enum TAchievementKind
{
	AchSkill,			///< best skill level among the skills whose code starts with a prefix (gauge)
	AchSkillMax,		///< final skills (no child) of a tree (or ALL the trees) at their max value; the target is their number (gauge)
	AchFame,			///< fame with a faction, display units (gauge)
	AchMoney,			///< money held (gauge)
	AchPlayedHours,		///< hours played (gauge)
	AchGuild,			///< member of a guild (gauge)
	AchApartments,		///< apartments owned (gauge)
	AchRegion,			///< entered a region (event)
	AchCounter,			///< a counter of the character reached a target (event)
	AchHarvestExcellent,///< harvested an excellent material (event)
	AchCraftQuality,	///< crafted an item of at least a quality (event)
	AchMeta,			///< a number of other achievements are done (derived)
	AchManual			///< granted by staff only
};

/// the counters of the character that the hooks keep, besides the kills_family_<family> ones
extern const char *AchCounterKills;
extern const char *AchCounterKillsBoss;
/// prefix of the counters of one named creature or boss, by its sheet: kill_<sheet> (set to 1 by a kill)
extern const char *AchCounterKillPrefix;
extern const char *AchCounterDigs;
extern const char *AchCounterCrafts;
/// supreme_<type>: 1 once a supreme node of that type (sap, amber...) was harvested
extern const char *AchCounterSupremePrefix;
extern const char *AchCounterMissions;
/// internal counters of the two yes/no event kinds (1 once harvested, best quality crafted)
extern const char *AchCounterExcellentHarvest;
extern const char *AchCounterBestCraftQuality;

/// the families of kills_family_<family>, in the order of the spec
const std::vector<std::string> &getAchievementFamilies();

struct CAchievementCategoryDef
{
	std::string Id;
	std::string Icon;
};

struct CAchievementDef
{
	std::string	Id;
	uint32		Category;	///< index in CAchievementDefs::Categories
	std::string	Icon;
	TAchievementKind Kind;
	uint32		Target;		///< progress at which it is done
	std::string	Arg;		///< skill prefix, region place name or counter name
	sint32		FameFaction;///< faction index of a fame achievement
	uint16		Title;		///< CHARACTER_TITLE::ECharacterTitle, NB_CHARACTER_TITLE for none
	std::vector<uint32> Members;	///< meta: indexes in CAchievementDefs::Achievements of the ones it counts
	bool		Hidden;		///< tracked and saved, but not sent to the client: a step of a meta (a region of a continent)

	CAchievementDef();
};

class CAchievementDefs
{
public:
	/// resolves a fame faction name to an index, or returns false (the EGS gives the static fames; a check gives its own)
	typedef bool (*TFameResolver)(const std::string &faction, sint32 &index);

	std::vector<CAchievementCategoryDef>	Categories;
	std::vector<CAchievementDef>			Achievements;
	std::map<std::string, uint32>			IndexById;

	/// parse the text of a definitions file; a bad line is reported with nlwarning and skipped.
	/// Returns the number of lines skipped.
	uint parse(const std::string &text, TFameResolver fameResolver);

	/// print what was parsed (for achievementDefs and the self-check)
	void dump(NLMISC::CLog &log) const;

	void clear();
};

#endif // RY_ACHIEVEMENT_DEFS_H
