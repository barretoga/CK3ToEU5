#include "ArmyManager.h"
#include "CharacterManager/CK3Character.h"
#include "CountryManager/EU5Country.h"
#include "Log.h"
#include "MilitaryManager/MilitaryManager.h"
#include "TitleManager/Title.h"
#include <algorithm>

int EU5::ArmyManager::menToSubunits(const int men)
{
	if (men <= 0)
		return 0;
	return std::clamp((men + menPerSubunit / 2) / menPerSubunit, 1, maxSubunits);
}

std::string EU5::ArmyManager::pickUnitType(const std::string& governmentType)
{
	// Footmen are everyone's default infantry, except hordes', who can't have them.
	if (governmentType == "steppe_horde")
		return "a_horsemen";
	return "a_footmen";
}

void EU5::ArmyManager::importArmies(const std::map<std::string, std::shared_ptr<Country>>& countries, const CK3::MilitaryManager& militaryManager)
{
	Log(LogLevel::Info) << "-> Marching out the armies of those at war, and the hordes.";
	auto subunits = 0;
	for (const auto& [tag, country]: countries)
	{
		const auto& title = country->getSourceTitle();
		if (!title || !title->getHolder())
			continue;
		const auto holderID = title->getHolder()->getID();
		const auto& details = country->getDetails();
		// A horde is an army-based country: it lives in its army, so it always has one, at war or not.
		const auto isHorde = details.countryType == "army";
		const auto atWar = militaryManager.isAtWar(holderID);
		if (!atWar && !isHorde)
			continue;
		if (details.capital.empty())
		{
			Log(LogLevel::Warning) << tag << " has an army to muster but no capital to muster it in.";
			continue;
		}
		auto count = atWar ? menToSubunits(militaryManager.getRaisedMen(holderID)) : 0;
		if (isHorde)
			count = std::max(count, hordeSubunits);
		if (!count)
			continue; // At war, but nobody in the field.
		armies.emplace_back(Army{tag, details.capital, pickUnitType(details.governmentType), count});
		subunits += count;
	}
	Log(LogLevel::Info) << "<> " << armies.size() << " armies with " << subunits << " subunits in the field.";
}
