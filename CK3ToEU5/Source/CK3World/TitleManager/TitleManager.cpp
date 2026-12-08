#include "TitleManager.h"
#include "CK3LocalizationLoader/CK3LocalizationLoader.h"
#include "CharacterManager/CK3CharacterManager.h"
#include "CoatOfArmsManager/CK3CoatOfArmsManager.h"
#include "CommonRegexes.h"
#include "CountyManager/CountyManager.h"
#include "LandedTitlesLoader/LandedTitlesLoader.h"
#include "Log.h"
#include "ParserHelpers.h"
#include "ProvinceManager/CK3ProvinceManager.h"
#include "ShatterEmpiresMapper/ShatterEmpiresMapper.h"
#include <algorithm>
#include <ranges>

void CK3::TitleManager::loadTitles(std::istream& theStream, const commonItems::Color::Factory& colorFactory)
{
	registerKeys(colorFactory);
	parseStream(theStream);
	clearRegisteredKeywords();
	titlesParser.clearRegisteredKeywords();

	std::map<LEVEL, int> levelCounter;
	auto dynamicCounter = 0;
	for (const auto& [titleName, title]: titles)
	{
		if (titleName.starts_with("b_") || titleName.starts_with("c_") || titleName.starts_with("d_") || titleName.starts_with("k_") ||
			 titleName.starts_with("e_") || titleName.starts_with("h_"))
			++levelCounter[title->getLevel()];
		else
			++dynamicCounter;
	}
	Log(LogLevel::Info) << "<> Loaded " << titles.size() << " titles: " << levelCounter[LEVEL::BARONY] << "b " << levelCounter[LEVEL::COUNTY] << "c "
							  << levelCounter[LEVEL::DUCHY] << "d " << levelCounter[LEVEL::KINGDOM] << "k " << levelCounter[LEVEL::EMPIRE] << "e "
							  << levelCounter[LEVEL::HEGEMONY] << "h " << dynamicCounter << " dynamics.";

	if (!dynamicRanks.empty())
		transcribeDynamicRanks();
}

void CK3::TitleManager::registerKeys(const commonItems::Color::Factory& colorFactory)
{
	registerKeyword("dynamic_templates", [this](std::istream& theStream) {
		// dynamic_templates={ { key="x_d_mc_0" tier=duchy dyn=yes } { ... } }
		for (const auto& blob: commonItems::blobList(theStream).getBlobs())
		{
			std::stringstream blobStream(blob);
			std::string key;
			std::string tier;
			parser templateParser;
			templateParser.registerKeyword("key", [&key](std::istream& templateStream) {
				key = commonItems::getString(templateStream);
			});
			templateParser.registerKeyword("tier", [&tier](std::istream& templateStream) {
				tier = commonItems::getString(templateStream);
			});
			templateParser.registerRegex(commonItems::catchallRegex, commonItems::ignoreItem);
			templateParser.parseStream(blobStream);
			if (!key.empty() && !tier.empty())
				dynamicRanks[key] = tier;
		}
	});
	registerKeyword("landed_titles", [this](std::istream& theStream) {
		titlesParser.parseStream(theStream);
	});
	registerRegex(commonItems::catchallRegex, commonItems::ignoreItem);

	titlesParser.registerRegex(commonItems::integerRegex, [this, &colorFactory](const std::string& titleID, std::istream& theStream) {
		const auto newTitle = std::make_shared<Title>(theStream, std::stoll(titleID), colorFactory);
		if (newTitle->foundScalar() || newTitle->getName().empty())
			return; // 1234=none, a title that was and is no more.
		addTitle(newTitle);
	});
	titlesParser.registerRegex(commonItems::catchallRegex, commonItems::ignoreItem);
}

void CK3::TitleManager::addTitle(const std::shared_ptr<Title>& theTitle)
{
	titles[theTitle->getName()] = theTitle;
	titlesByID[theTitle->getID()] = theTitle;
}

void CK3::TitleManager::transcribeDynamicRanks() const
{
	Log(LogLevel::Info) << "-> Transcribing dynamic ranks.";
	auto counter = 0;
	for (const auto& [key, rank]: dynamicRanks)
	{
		const auto& title = getTitle(key);
		if (!title)
			continue;
		if (rank == "barony")
			title->setDynamicLevel(LEVEL::BARONY);
		else if (rank == "county")
			title->setDynamicLevel(LEVEL::COUNTY);
		else if (rank == "duchy")
			title->setDynamicLevel(LEVEL::DUCHY);
		else if (rank == "kingdom")
			title->setDynamicLevel(LEVEL::KINGDOM);
		else if (rank == "empire")
			title->setDynamicLevel(LEVEL::EMPIRE);
		else if (rank == "hegemony")
			title->setDynamicLevel(LEVEL::HEGEMONY);
		else
		{
			Log(LogLevel::Warning) << "Dynamic title " << key << " has an unknown tier: " << rank;
			continue;
		}
		// Kingdoms and up made through decisions are custom titles.
		if (rank == "kingdom" || rank == "empire" || rank == "hegemony")
			title->setCustomTitle();
		++counter;
	}
	Log(LogLevel::Info) << "<> Transcribed " << counter << " dynamics.";
}

std::shared_ptr<CK3::Title> CK3::TitleManager::getTitle(const std::string& titleName) const
{
	if (const auto& titleItr = titles.find(titleName); titleItr != titles.end())
		return titleItr->second;
	return nullptr;
}

std::shared_ptr<CK3::Title> CK3::TitleManager::getTitleByID(const long long theID) const
{
	if (const auto& titleItr = titlesByID.find(theID); titleItr != titlesByID.end())
		return titleItr->second;
	return nullptr;
}

void CK3::TitleManager::linkTitles()
{
	auto dfLiegeCounter = 0;
	auto djLiegeCounter = 0;
	auto dfVassalCounter = 0;
	auto djVassalCounter = 0;

	for (const auto& [titleName, title]: titles)
	{
		// Every county owns itself, de facto and de jure. Gathering counties up the chain starts here.
		if (title->getLevel() == LEVEL::COUNTY && titleName.starts_with("c_") && !isVirtualCounty(titleName))
		{
			title->setOwnedDFCounties({{titleName, title}});
			title->setOwnedDJCounties({{titleName, title}});
		}

		// De facto liege. The save happily points at lieges that no longer have a holder; those don't count.
		if (title->getDFLiegeID())
		{
			const auto dfLiegeID = *title->getDFLiegeID();
			if (const auto& liege = getTitleByID(dfLiegeID); !liege)
			{
				Log(LogLevel::Warning) << "Title " << titleName << " has de facto liege " << dfLiegeID << " which has no definition!";
				title->resetDFLiege();
			}
			else if (!liege->getHolderID())
			{
				Log(LogLevel::Warning) << "Title " << titleName << " has de facto liege " << liege->getName() << " which has no holder. Fixing.";
				title->resetDFLiege();
			}
			else
			{
				title->setDFLiege(liege);
				liege->addDFVassal(title);
				++dfLiegeCounter;
				++dfVassalCounter;
			}
		}

		// De jure liege. Yes, these can be missing too.
		if (title->getDJLiegeID())
		{
			const auto djLiegeID = *title->getDJLiegeID();
			if (const auto& liege = getTitleByID(djLiegeID); liege)
			{
				title->setDJLiege(liege);
				++djLiegeCounter;
			}
			else if (title->getDFLiege())
			{
				// Reroute under whoever holds us de facto. Baronies may end up de jure under empires, but it beats the void.
				Log(LogLevel::Warning) << "Title " << titleName << " has de jure liege " << djLiegeID << " which has no definition! Rerouting to "
											  << title->getDFLiege()->getName() << ".";
				title->setDJLiege(title->getDFLiege());
			}
			else
			{
				Log(LogLevel::Warning) << "Title " << titleName << " has de jure liege " << djLiegeID << " which has no definition! Dropping it.";
				title->resetDJLiege();
			}
		}

		// De jure vassals.
		std::map<long long, std::shared_ptr<Title>> djVassals;
		for (const auto vassalID: title->getDJVassalIDs())
		{
			if (const auto& vassal = getTitleByID(vassalID); vassal)
			{
				djVassals.emplace(vassalID, vassal);
				++djVassalCounter;
			}
			else
				Log(LogLevel::Warning) << "Title " << titleName << " has de jure vassal " << vassalID << " which has no definition!";
		}
		title->setDJVassals(djVassals);
	}
	Log(LogLevel::Info) << "<> " << dfLiegeCounter << " de facto lieges, " << djLiegeCounter << " de jure lieges, " << dfVassalCounter << " de facto vassals, "
							  << djVassalCounter << " de jure vassals linked.";
}

void CK3::TitleManager::relinkDeFactoVassals() const
{
	for (const auto& title: titles | std::views::values)
		title->relinkDeFactoVassals();
}

void CK3::TitleManager::linkCapitals() const
{
	auto counter = 0;
	for (const auto& title: titles | std::views::values)
	{
		if (!title->getCapitalID())
			continue;
		if (const auto& capital = getTitleByID(*title->getCapitalID()); capital)
		{
			title->setCapital(capital);
			++counter;
		}
		else
		{
			Log(LogLevel::Warning) << "Title " << title->getName() << " has capital " << *title->getCapitalID() << " which has no definition!";
			title->resetCapital();
		}
	}
	Log(LogLevel::Info) << "<> " << counter << " capitals linked.";
}

void CK3::TitleManager::linkCharacters(const CharacterManager& characterManager) const
{
	auto holderCounter = 0;
	auto heirCounter = 0;
	auto claimantCounter = 0;
	auto electorCounter = 0;
	for (const auto& [titleName, title]: titles)
	{
		if (title->getHolderID())
		{
			if (const auto& holder = characterManager.getCharacter(*title->getHolderID()); holder)
			{
				title->setHolder(holder);
				++holderCounter;
			}
			else
			{
				Log(LogLevel::Warning) << "Title " << titleName << " has holder " << *title->getHolderID() << " who is dead or has no definition!";
				// Titles aren't linked to each other yet, so we look up the de facto liege by ID and borrow its holder.
				std::shared_ptr<Character> replacement;
				if (title->getDFLiegeID())
					if (const auto& liege = getTitleByID(*title->getDFLiegeID()); liege && liege->getHolderID())
						replacement = characterManager.getCharacter(*liege->getHolderID());
				if (replacement)
				{
					title->setHolder(replacement);
					Log(LogLevel::Warning) << "Title " << titleName << " goes to its liege's holder " << replacement->getID() << ".";
					++holderCounter;
				}
				else
				{
					title->brickTitle();
					Log(LogLevel::Warning) << "Title " << titleName << " could not be saved and is bricked.";
				}
			}
		}

		std::vector<std::shared_ptr<Character>> heirs;
		for (const auto heirID: title->getHeirIDs())
			if (const auto& heir = characterManager.getCharacter(heirID); heir)
				heirs.emplace_back(heir);
		heirCounter += static_cast<int>(heirs.size());
		title->setHeirs(heirs);

		std::map<long long, std::shared_ptr<Character>> claimants;
		for (const auto claimantID: title->getClaimantIDs())
			if (const auto& claimant = characterManager.getCharacter(claimantID); claimant)
				claimants.emplace(claimantID, claimant);
		claimantCounter += static_cast<int>(claimants.size());
		title->setClaimants(claimants);

		std::map<long long, std::shared_ptr<Character>> electors;
		for (const auto electorID: title->getElectorIDs())
			if (const auto& elector = characterManager.getCharacter(electorID); elector)
				electors.emplace(electorID, elector);
		electorCounter += static_cast<int>(electors.size());
		title->setElectors(electors);
	}
	Log(LogLevel::Info) << "<> " << holderCounter << " holders, " << heirCounter << " heirs, " << claimantCounter << " claimants, " << electorCounter
							  << " electors linked.";
}

void CK3::TitleManager::linkCoats(const CoatOfArmsManager& coatManager) const
{
	auto counter = 0;
	for (const auto& [titleName, title]: titles)
	{
		if (!title->getCoatID())
			continue;
		if (const auto& coat = coatManager.getCoat(*title->getCoatID()); coat)
		{
			title->setCoat(coat);
			++counter;
		}
		else
			Log(LogLevel::Warning) << "Title " << titleName << " has coat of arms " << *title->getCoatID() << " which has no definition!";
	}
	Log(LogLevel::Info) << "<> " << counter << " title coats linked.";
}

void CK3::TitleManager::linkLandedTitles(const LandedTitlesLoader& landedTitlesLoader) const
{
	auto counter = 0;
	auto missingFamilyTitles = 0;
	for (const auto& [titleName, clay]: landedTitlesLoader.getLandedTitles())
	{
		if (const auto& title = getTitle(titleName); title)
		{
			title->setLandedTitle(clay);
			++counter;
		}
		else if (isVirtualCounty(titleName))
			++missingFamilyTitles; // Patches add family titles; saves from before them don't have them. They're never countries anyway.
		else if (titleName.starts_with("b_") || titleName.starts_with("c_"))
			Log(LogLevel::Warning) << "Clay for " << titleName << " has no title in the save! Are you converting an old save against a new CK3 version?";
	}
	if (missingFamilyTitles > 0)
		Log(LogLevel::Info) << "<> " << missingFamilyTitles << " family titles from CK3 files aren't in the save, skipping them.";
	Log(LogLevel::Info) << "<> " << counter << " titles got their clay.";
}

void CK3::TitleManager::linkProvinces(const ProvinceManager& provinceManager) const
{
	auto counter = 0;
	for (const auto& [titleName, title]: titles)
	{
		if (title->getLevel() != LEVEL::BARONY || !title->getLandedTitle() || !title->getLandedTitle()->getProvinceID())
			continue;
		const auto provinceID = *title->getLandedTitle()->getProvinceID();
		if (const auto& province = provinceManager.getProvince(provinceID); province)
		{
			title->setProvince(province);
			++counter;
		}
		else // CK3ToEU4 threw later on when it ran into these.
			Log(LogLevel::Warning) << "Barony " << titleName << " has province " << provinceID << " which is not in the save!";
	}
	Log(LogLevel::Info) << "<> " << counter << " baronies got their provinces.";
}

void CK3::TitleManager::linkCountyDetails(const CountyManager& countyManager) const
{
	auto counter = 0;
	for (const auto& [titleName, title]: titles)
	{
		if (title->getLevel() != LEVEL::COUNTY || !titleName.starts_with("c_") || isVirtualCounty(titleName))
			continue;
		if (const auto& county = countyManager.getCounty(titleName); county)
		{
			title->setCountyDetail(county);
			++counter;
		}
	}
	Log(LogLevel::Info) << "<> " << counter << " counties got their details.";
}

void CK3::TitleManager::localizeTitles(const LocalizationLoader& localizationLoader) const
{
	// The name to look up is the newest one from title history if the title was renamed (that may be a key too), the title key otherwise.
	// If localization doesn't know it, it's something someone typed, and the save's own title_name_data has it.
	auto counter = 0;
	for (const auto& [titleName, title]: titles)
	{
		// A clan's realm goes by clan and people, Iljigin-Perm Mongols. Its history name is just mongol_collective_noun, and twenty
		// realms called "Mongols" are no use to anyone.
		if (const auto& altered = title->getAlteredName(); altered && altered->ends_with("_collective_noun") && !title->getSpecificName().empty())
		{
			auto specificName = title->getSpecificName();
			if (specificName.starts_with("the "))
				specificName = specificName.substr(4); // "the Pechenegs": the article is EU5's business.
			title->setLocalizedNames({{"english", specificName}});
			if (!title->getAdjective().empty())
				title->setLocalizedAdjectives({{"english", title->getAdjective()}});
			++counter;
			continue;
		}
		const auto nameKey = title->getAlteredName().value_or(titleName);
		if (const auto& names = localizationLoader.getLocalizedNames(nameKey); names)
		{
			title->setLocalizedNames(*names);
			auto adjectives = localizationLoader.getLocalizedNames(nameKey + "_adj").value_or(std::map<std::string, std::string>{});
			if (adjectives.empty() && !title->getAdjective().empty())
				adjectives.emplace("english", title->getAdjective());
			// CK3 calls a title with no adjective in some language by its name there. Russian alone has e_kambuja_adj, and a
			// Cyrillic "Kambujask Empire" is no English.
			for (const auto& [language, name]: *names)
				adjectives.emplace(language, name);
			title->setLocalizedAdjectives(adjectives);
			++counter;
			continue;
		}
		if (title->getAlteredName())
			title->setLocalizedNames({{"english", *title->getAlteredName()}});
		else if (!title->getDisplayName().empty())
			title->setLocalizedNames({{"english", title->getDisplayName()}});
		else if (const auto& names = localizationLoader.getLocalizedNames(titleName); names)
			title->setLocalizedNames(*names);
		else
			continue;
		auto adjectives = localizationLoader.getLocalizedNames(titleName + "_adj").value_or(std::map<std::string, std::string>{});
		if (!title->getAdjective().empty())
			adjectives = {{"english", title->getAdjective()}};
		for (const auto& [language, name]: title->getLocalizedNames())
			adjectives.emplace(language, name);
		title->setLocalizedAdjectives(adjectives);
		++counter;
	}
	Log(LogLevel::Info) << "<> " << counter << " titles localized.";
}

void CK3::TitleManager::flagHREProvinces(const std::optional<std::string>& hreTitleName)
{
	if (!hreTitleName)
	{
		Log(LogLevel::Info) << ">< HRE provinces not available due to configuration disabling HRE mechanics.";
		return;
	}
	const auto& theHRE = getTitle(*hreTitleName);
	if (!theHRE)
	{
		Log(LogLevel::Info) << ">< HRE provinces not available, " << *hreTitleName << " not found!";
		return;
	}
	if (theHRE->getDFVassals().empty())
	{
		Log(LogLevel::Info) << ">< HRE provinces not available, " << *hreTitleName << " has no vassals!";
		return;
	}
	if (!theHRE->getHolder())
	{
		Log(LogLevel::Info) << ">< HRE provinces not available, " << *hreTitleName << " has no holder!";
		return;
	}
	hreTitle = theHRE;
	const auto counter = theHRE->flagDeJureHREProvinces();
	Log(LogLevel::Info) << "<> " << counter << " HRE counties flagged.";
}

void CK3::TitleManager::restoreDeJureTies(const std::map<long long, std::shared_ptr<Character>>& afflictedPeople)
{
	// Shattering frees everything, including the emperor's own duchy that his own county sat under. If someone still holds both a title
	// and its de jure liege, we put the title back under that liege.
	for (const auto& person: afflictedPeople | std::views::values)
	{
		if (!person || !person->getDomain() || person->getDomain()->getDomain().empty())
			continue;
		const auto domain = person->getDomain()->getDomain();
		for (const auto& title: domain)
		{
			if (!title || title->getDFLiege() || !title->getDJLiege())
				continue;
			const auto& djLiege = title->getDJLiege();
			if (!djLiege->getHolder() || djLiege->getHolder()->getID() != person->getID())
				continue;
			djLiege->addDFVassal(title);
			title->setDFLiege(djLiege);
		}
	}
}

void CK3::TitleManager::shatterHRE(const bool shatterKingdoms) const
{
	if (!hreTitle)
		return;
	const auto hreHolder = hreTitle->getHolder();
	Log(LogLevel::Info) << "HRE holder: " << hreHolder->getID() << " (" << hreHolder->getName() << ")";

	// Members are duchies and counties directly under the HRE. Kingdoms get bricked and their vassals join instead,
	// unless we're keeping kingdoms, or it's the Pope's or Orthodox kingdom which we never break.
	std::map<long long, std::shared_ptr<Character>> brickedPeople;
	std::map<long long, std::shared_ptr<Title>> hreMembers;
	std::map<long long, std::shared_ptr<Title>> brickList;
	for (const auto& [vassalID, vassal]: hreTitle->getDFVassals())
	{
		if (!vassal)
			continue;
		const auto level = vassal->getLevel();
		if (level == LEVEL::DUCHY || level == LEVEL::COUNTY)
			hreMembers.emplace(vassalID, vassal);
		else if (level == LEVEL::KINGDOM)
		{
			if (vassal->getName() == "k_papal_state" || vassal->getName() == "k_orthodox" || !shatterKingdoms)
				hreMembers.emplace(vassalID, vassal);
			else
			{
				for (const auto& [vassalVassalID, vassalVassal]: vassal->getDFVassals())
					if (vassalVassal)
						hreMembers.emplace(vassalVassalID, vassalVassal);
				if (vassal->getHolder())
					brickedPeople.emplace(vassal->getHolder()->getID(), vassal->getHolder());
				brickList.emplace(vassalID, vassal);
			}
		}
		else if (level != LEVEL::BARONY)
			Log(LogLevel::Warning) << "Unrecognized HRE vassal: " << vassal->getName();
	}
	for (const auto& brick: brickList | std::views::values)
		brick->brickTitle();

	// The emperor title is the first landed non-barony title of the emperor that survives the shattering.
	auto emperorSet = false;
	if (!hreHolder->getDomain())
		Log(LogLevel::Warning) << "HRE holder " << hreHolder->getID() << " has no domain!";
	else
		for (const auto& holderTitle: hreHolder->getDomain()->getDomain())
		{
			if (!holderTitle || holderTitle->getID() == hreTitle->getID())
				continue;
			if (holderTitle->getLevel() == LEVEL::BARONY)
				continue;
			if (holderTitle->getLevel() == LEVEL::KINGDOM && shatterKingdoms)
				continue; // bricked.
			if (holderTitle->getLandedTitle() && !holderTitle->isLandless())
			{
				holderTitle->setHREEmperor();
				Log(LogLevel::Info) << "Flagging " << holderTitle->getName() << " as His HREship.";
				emperorSet = true;
				break;
			}
		}
	if (!emperorSet)
		Log(LogLevel::Warning) << "Couldn't flag His HREship as the emperor does not own any viable titles!";

	for (const auto& member: hreMembers | std::views::values)
	{
		member->setInHRE();
		member->grantIndependence();
	}
	brickedPeople.emplace(hreHolder->getID(), hreHolder);
	hreTitle->brickTitle();
	restoreDeJureTies(brickedPeople);
	Log(LogLevel::Info) << "<> " << hreMembers.size() << " HRE members released.";
}

void CK3::TitleManager::shatterEmpires(const bool onlyListedEmpires,
	 const bool shatterKingdoms,
	 const mappers::ShatterEmpiresMapper& shatterEmpiresMapper,
	 const std::function<bool(const Title& empire)>& keepsEmperor) const
{
	// Hegemonies first, as they hold empires, then empires. With a custom list, whatever is listed, regardless of level.
	for (const auto targetLevel: {LEVEL::HEGEMONY, LEVEL::EMPIRE})
	{
		for (const auto& [titleName, title]: titles)
		{
			if (hreTitle && title->getID() == hreTitle->getID())
				continue; // HRE has its own rules.
			if (onlyListedEmpires && !shatterEmpiresMapper.isEmpireShatterable(titleName))
				continue;
			if (!onlyListedEmpires && title->getLevel() != targetLevel)
				continue;
			if (onlyListedEmpires && targetLevel == LEVEL::HEGEMONY && title->getLevel() != LEVEL::HEGEMONY)
				continue; // listed non-hegemonies go in the second pass.
			if (title->getDFVassals().empty() || !title->getHolder())
				continue;
			const auto releasedCount = shatterEmpire(title, shatterKingdoms, keepsEmperor);
			Log(LogLevel::Info) << "<> " << titleName << " shattered, " << releasedCount << " members released"
									  << (title->getHolder() ? ", the emperor keeping the empire." : ".");
		}
	}
}

int CK3::TitleManager::shatterEmpire(const std::shared_ptr<Title>& empire,
	 const bool shatterKingdoms,
	 const std::function<bool(const Title& empire)>& keepsEmperor) const
{
	std::map<long long, std::shared_ptr<Character>> brickedPeople;
	std::map<long long, std::shared_ptr<Title>> members;
	std::map<long long, std::shared_ptr<Title>> brickList;
	auto releasedCount = 0;

	// An emperor who keeps his empire keeps what he holds himself under it; only his vassals go. A kingdom of his own loses its
	// vassals too when we shatter down to duchies, but stays his and the empire's.
	const auto keepEmperor = empire->getHolder() && keepsEmperor && keepsEmperor(*empire);
	const auto emperorID = empire->getHolder() ? empire->getHolder()->getID() : 0;
	const auto isEmperors = [keepEmperor, emperorID](const std::shared_ptr<Title>& title) {
		return keepEmperor && title->getHolder() && title->getHolder()->getID() == emperorID;
	};

	for (const auto& [vassalID, vassal]: empire->getDFVassals())
	{
		if (!vassal)
		{
			Log(LogLevel::Warning) << "Shattering vassal " << vassalID << " that isn't linked! Skipping!";
			continue;
		}
		const auto level = vassal->getLevel();
		if (isEmperors(vassal))
		{
			// An empire of his own under a hegemony gets its turn with the empires.
			if (level == LEVEL::KINGDOM && shatterKingdoms)
				for (const auto& [vassalVassalID, vassalVassal]: vassal->getDFVassals())
					if (vassalVassal && !isEmperors(vassalVassal))
						members.emplace(vassalVassalID, vassalVassal);
			continue;
		}
		if (level == LEVEL::DUCHY || level == LEVEL::COUNTY)
			members.emplace(vassalID, vassal);
		else if (level == LEVEL::EMPIRE)
		{
			// We're shattering a hegemony; its empires go down with it.
			releasedCount += shatterEmpire(vassal, shatterKingdoms, keepsEmperor);
			Log(LogLevel::Info) << "<> " << vassal->getName() << " shattered along with " << empire->getName() << ".";
		}
		else if (level == LEVEL::KINGDOM)
		{
			if (shatterKingdoms && vassal->getName() != "k_papal_state" && vassal->getName() != "k_orthodox")
			{
				for (const auto& [vassalVassalID, vassalVassal]: vassal->getDFVassals())
					if (vassalVassal)
						members.emplace(vassalVassalID, vassalVassal);
				if (vassal->getHolder())
					brickedPeople.emplace(vassal->getHolder()->getID(), vassal->getHolder());
				else
					Log(LogLevel::Warning) << "Vassal " << vassal->getName() << " has no holder linked!";
				brickList.emplace(vassalID, vassal);
			}
			else
				members.emplace(vassalID, vassal);
		}
		else if (level != LEVEL::BARONY)
			Log(LogLevel::Warning) << "Unrecognized vassal level: " << vassal->getName();
	}
	for (const auto& brick: brickList | std::views::values)
		brick->brickTitle();
	for (const auto& member: members | std::views::values)
		member->grantIndependence();

	if (!keepEmperor)
	{
		if (empire->getHolder())
			brickedPeople.emplace(empire->getHolder()->getID(), empire->getHolder());
		empire->brickTitle();
	}
	restoreDeJureTies(brickedPeople);
	return releasedCount + static_cast<int>(members.size());
}

void CK3::TitleManager::flagCelestialEmpire()
{
	// Without a held h_china there is no celestial empire, and the EU5 side picks a warlord as the configuration says.
	const auto& china = getTitle("h_china");
	if (!china)
	{
		Log(LogLevel::Warning) << "There is no china in china. This is inconceivable.";
		return;
	}
	if (!china->getHolder())
	{
		Log(LogLevel::Info) << ">< Hegemony of China title does not exist. It's warlord time.";
		return;
	}
	celestialTitle = china;
	Log(LogLevel::Info) << "<> Proper China exists: " << china->getLocalizedName("english") << ". All is well in the Middle Kingdom.";
}

void CK3::TitleManager::filterIndependentTitles()
{
	std::map<std::string, std::shared_ptr<Title>> potentialIndeps;
	for (const auto& [titleName, title]: titles)
	{
		if (!title->getHolder())
			continue;
		if (isVirtualCounty(titleName) || isCardinalTitle(titleName))
			continue; // Family and cardinal titles are never countries.
		if (!title->getDFLiege())
			potentialIndeps.emplace(titleName, title);
		else if (!title->getDFLiege()->getHolder())
		{
			// A liege that's been destroyed. Not much of a liege.
			potentialIndeps.emplace(titleName, title);
			title->grantIndependence();
		}
		else if (isCardinalTitle(title->getDFLiege()->getName()))
		{
			// Cardinal titles aren't countries, so their vassals (prince-provosts and such) stand on their own.
			potentialIndeps.emplace(titleName, title);
			title->grantIndependence();
		}
	}

	// Only those whose holders hold an actual county are real. This drops landless mercenaries, adventurers, the landless Pope...
	std::set<long long> countyHolders;
	std::map<long long, std::set<std::string>> holderTitles;
	for (const auto& [titleName, title]: titles)
	{
		if (!title->getHolder())
			continue;
		if (title->getLevel() == LEVEL::COUNTY && titleName.starts_with("c_") && !isVirtualCounty(titleName))
			countyHolders.insert(title->getHolder()->getID());
		holderTitles[title->getHolder()->getID()].insert(titleName);
	}

	for (const auto& [titleName, title]: potentialIndeps)
	{
		const auto holderID = title->getHolder()->getID();
		if (!countyHolders.contains(holderID))
			continue;
		independentTitles.emplace(titleName, title);
		if (titleName == "k_papal_state")
		{
			title->setThePope();
			Log(LogLevel::Info) << "---> " << titleName << " is the Pope.";
		}
		else if (holderTitles[holderID].contains("k_papal_state"))
		{
			title->setThePope();
			Log(LogLevel::Info) << "---> " << titleName << " belongs to the Pope.";
		}
	}
	Log(LogLevel::Info) << "<> " << independentTitles.size() << " independent titles recognized.";
}

void CK3::TitleManager::splitVassals(const double splitoffFactor)
{
	// Big vassals one tier below their liege go their own way: kingdoms under empires, duchies under kingdoms.
	// A vassal goes if it holds more than 1/(relevant vassals) + 10% of its liege's counties, times the configured factor.
	std::map<std::string, std::shared_ptr<Title>> newIndeps;
	for (const auto& title: independentTitles | std::views::values)
	{
		if (title->isThePope())
			continue;
		if (!title->getHolder() || title->getHolderGovernment() == "tribal_government")
			continue; // Not splitting tribals.

		LEVEL relevantVassalLevel;
		if (title->getLevel() == LEVEL::EMPIRE)
			relevantVassalLevel = LEVEL::KINGDOM;
		else if (title->getLevel() == LEVEL::KINGDOM)
			relevantVassalLevel = LEVEL::DUCHY;
		else
			continue;

		auto relevantVassals = 0;
		for (const auto& vassal: title->getDFVassals() | std::views::values)
			if (vassal && vassal->getLevel() == relevantVassalLevel && !vassal->coalesceDFCounties().empty())
				++relevantVassals;
		if (!relevantVassals)
			continue;

		const auto countiesClaimed = static_cast<double>(title->coalesceDFCounties().size());
		const auto threshold = (countiesClaimed / relevantVassals + 0.1 * countiesClaimed) * splitoffFactor;
		for (const auto& vassal: title->getDFVassals() | std::views::values)
		{
			if (!vassal || vassal->getLevel() != relevantVassalLevel || !vassal->getHolder())
				continue;
			if (vassal->getHolder()->getID() == title->getHolder()->getID())
				continue; // Not splitting off our own land.
			if (static_cast<double>(vassal->coalesceDFCounties().size()) > threshold)
				newIndeps.emplace(vassal->getName(), vassal);
		}
	}

	liberateVassals(newIndeps);
}

void CK3::TitleManager::splitDukesAndUp()
{
	// Every duke, king or emperor directly under an independent ruler becomes a subject of his own. Their own vassals stay
	// with them, so a duke under a king under an emperor ends up in the king's country, which is the emperor's subject.
	std::map<std::string, std::shared_ptr<Title>> newIndeps;
	for (const auto& title: independentTitles | std::views::values)
	{
		if (title->isThePope())
			continue;
		if (!title->getHolder() || title->getHolderGovernment() == "tribal_government")
			continue; // Not splitting tribals.
		for (const auto& vassal: title->getDFVassals() | std::views::values)
		{
			if (!vassal || !vassal->getHolder() || vassal->getLevel() < LEVEL::DUCHY || vassal->getLevel() >= title->getLevel())
				continue;
			if (vassal->getHolder()->getID() == title->getHolder()->getID())
				continue; // Not splitting off our own land.
			if (vassal->coalesceDFCounties().empty())
				continue; // Nothing to rule.
			newIndeps.emplace(vassal->getName(), vassal);
		}
	}
	liberateVassals(newIndeps);
}

void CK3::TitleManager::splitEveryVassal()
{
	// As flookieMookie's fork does it: every landed vassal down to the counts becomes a country, the subject of its direct liege.
	// A count under a duke under a king is the duke's subject, and the duke the king's. Each liege's land is walked down to the
	// first titles someone else holds; those are its vassals, and their land is theirs. A vassal ruler holding several titles under
	// the same liege (two duchies, a duchy and a stray county) rules them as one country, under his primary title. Baronies stay
	// with their county. Released vassals join the worklist, so their own vassals are released in turn.
	std::vector<std::shared_ptr<Title>> worklist;
	for (const auto& title: independentTitles | std::views::values)
		worklist.emplace_back(title);

	auto released = 0;
	auto merged = 0;
	for (std::size_t index = 0; index < worklist.size(); ++index)
	{
		const auto liege = worklist[index]; // a copy: the worklist grows below.
		if (!liege->getHolder())
			continue;
		const auto liegeHolderID = liege->getHolder()->getID();

		std::map<long long, std::vector<std::shared_ptr<Title>>> vassalTitles; // vassal holder -> his topmost titles under this liege
		std::vector<std::shared_ptr<Title>> toVisit;
		std::set<long long> seen;
		for (const auto& vassal: liege->getDFVassals() | std::views::values)
			if (vassal)
				toVisit.emplace_back(vassal);
		while (!toVisit.empty())
		{
			const auto title = toVisit.back();
			toVisit.pop_back();
			if (!seen.emplace(title->getID()).second)
				continue;
			const auto& holder = title->getHolder();
			if (holder && holder->getID() != liegeHolderID && title->getLevel() >= LEVEL::COUNTY && !isVirtualCounty(title->getName()) &&
				 !isCardinalTitle(title->getName()))
			{
				vassalTitles[holder->getID()].emplace_back(title);
				continue; // what's under it is the vassal's.
			}
			for (const auto& vassal: title->getDFVassals() | std::views::values)
				if (vassal)
					toVisit.emplace_back(vassal);
		}

		for (const auto& held: vassalTitles | std::views::values)
		{
			if (std::ranges::all_of(held, [](const std::shared_ptr<Title>& title) {
					 return title->coalesceDFCounties().empty();
				 }))
				continue; // Nothing to rule.

			auto primary = held.front()->getHolder()->getPrimaryTitle();
			if (!primary || std::ranges::none_of(held, [&primary](const std::shared_ptr<Title>& title) {
					 return title->getID() == primary->getID();
				 }))
				primary = *std::ranges::max_element(held, {}, [](const std::shared_ptr<Title>& title) {
					return title->getLevel();
				});

			for (const auto& title: held)
			{
				if (title->getID() == primary->getID())
					continue;
				title->grantIndependence();
				title->setDFLiege(primary);
				primary->addDFVassal(title);
				++merged;
			}

			primary->grantIndependence();
			liege->addGeneratedVassal(primary);
			primary->setGeneratedLiege(liege);
			if (liege->isInHRE() || liege->isHREEmperor())
				primary->setInHRE(); // The land of an Empire member's vassals is the Empire's too.
			independentTitles.emplace(primary->getName(), primary);
			worklist.emplace_back(primary);
			++released;
		}
	}
	Log(LogLevel::Info) << "<> " << released << " vassals, counts and up, became subjects of their lieges (" << merged
							  << " secondary titles ruled from their holder's primary).";
}

namespace
{
bool isDeJureUnder(const std::shared_ptr<CK3::Title>& title, const std::shared_ptr<CK3::Title>& liege)
{
	std::set<long long> seen;
	for (auto current = title->getDJLiege(); current && seen.emplace(current->getID()).second; current = current->getDJLiege())
		if (current->getID() == liege->getID())
			return true;
	return false;
}
} // namespace

void CK3::TitleManager::formPersonalUnions(const std::function<bool(const Title& realm)>& allowsUnions)
{
	// The save gives every title of a ruler that has no liege of its own - Castile and Leon, or seven duchies of Dali - and we'd
	// make each a country with the same ruler. A ruler has one realm: his primary title's. Only a foreign crown, a kingdom or more
	// that isn't de jure part of the realm nor the realm of it, stays a country of its own, in personal union, if the realm's
	// government knows unions.
	std::map<long long, std::vector<std::shared_ptr<Title>>> holderRealms;
	for (const auto& title: independentTitles | std::views::values)
		if (title->getHolder())
			holderRealms[title->getHolder()->getID()].emplace_back(title);

	const auto mergeInto = [this](const std::shared_ptr<Title>& title, const std::shared_ptr<Title>& realm) {
		title->setDFLiege(realm);
		realm->addDFVassal(title);
		independentTitles.erase(title->getName());
	};
	auto unions = 0;
	auto merged = 0;
	for (const auto& realms: holderRealms | std::views::values)
	{
		if (realms.size() < 2)
			continue;
		auto realm = realms.front()->getHolder()->getPrimaryTitle();
		if (!realm || !independentTitles.contains(realm->getName()))
			realm = *std::ranges::max_element(realms, {}, [](const std::shared_ptr<Title>& title) {
				return title->getLevel();
			});

		for (const auto& crown: realms)
		{
			if (crown->getID() == realm->getID())
				continue;
			const auto foreignCrown = crown->getLevel() >= LEVEL::KINGDOM && !isDeJureUnder(crown, realm) && !isDeJureUnder(realm, crown) &&
											  !(realm->getCapital() && isDeJureUnder(realm->getCapital(), crown));
			if (!foreignCrown || !allowsUnions(*realm))
			{
				mergeInto(crown, realm);
				++merged;
				continue;
			}

			// The realm's vassals whose land is mostly the crown's de jure land go to the crown. The capital stays.
			std::vector<std::shared_ptr<Title>> moving;
			for (const auto& vassal: realm->getDFVassals() | std::views::values)
			{
				if (!vassal)
					continue;
				const auto& counties = vassal->coalesceDFCounties();
				if (counties.empty() || (realm->getCapital() && counties.contains(realm->getCapital()->getName())))
					continue;
				const auto crownCounties = std::ranges::count_if(counties | std::views::values, [&crown](const std::shared_ptr<Title>& county) {
					return isDeJureUnder(county, crown);
				});
				if (crownCounties * 2 > static_cast<long long>(counties.size()))
					moving.emplace_back(vassal);
			}
			for (const auto& vassal: moving)
			{
				realm->dropTitleFromDFVassals(vassal->getID());
				vassal->setDFLiege(crown);
				crown->addDFVassal(vassal);
			}
			if (crown->coalesceDFCounties().empty())
			{
				mergeInto(crown, realm); // A crown with no land is just a title.
				++merged;
				continue;
			}
			++unions;
			Log(LogLevel::Debug) << realm->getName() << " and " << crown->getName() << " share a ruler: a personal union.";
		}
	}
	Log(LogLevel::Info) << "<> " << merged << " secondary titles merged into their ruler's realm, " << unions << " crowns held in personal union.";
}

void CK3::TitleManager::liberateVassals(const std::map<std::string, std::shared_ptr<Title>>& newIndeps)
{
	for (const auto& [vassalName, vassal]: newIndeps)
	{
		const auto liege = vassal->getDFLiege();
		liege->addGeneratedVassal(vassal);
		vassal->setGeneratedLiege(liege);
		if (liege->isInHRE() || liege->isHREEmperor())
			vassal->setInHRE(); // The land of an Empire member's vassals is the Empire's too.
		vassal->grantIndependence();
		independentTitles.emplace(vassalName, vassal);
	}
	Log(LogLevel::Info) << "<> " << newIndeps.size() << " vassals liberated from immediate integration.";
}

void CK3::TitleManager::gatherCourtierNames(const CharacterManager& characterManager) const
{
	// Courtiers give us names for future rulers, councilors give us advisors. Being employed doesn't make you a councilor,
	// and landed councilors have no employer; they work for their liege.
	auto counter = 0;
	auto counterAdvisors = 0;
	std::map<long long, std::map<std::string, bool>> holderCourtiers;								// holder -> name, is male
	std::map<long long, std::map<long long, std::shared_ptr<Character>>> holderCouncilors; // holder -> councilors

	for (const auto& character: characterManager.getCharacters() | std::views::values)
	{
		if (character->isDead())
			continue;
		if (!character->isCouncilor() && !character->getEmployer())
			continue;
		if (character->isCouncilor())
		{
			if (character->getEmployer())
			{
				const auto employerID = character->getEmployer()->getID();
				holderCourtiers[employerID].emplace(character->getName(), !character->isFemale());
				holderCouncilors[employerID].emplace(character->getID(), character);
			}
			else if (const auto& primaryTitle = character->getPrimaryTitle(); primaryTitle)
			{
				// Landed councilor working for his liege.
				const auto& liegeTitle = primaryTitle->getDFLiege();
				if (!liegeTitle || !liegeTitle->getHolder())
					continue;
				const auto liegeID = liegeTitle->getHolder()->getID();
				holderCourtiers[liegeID].emplace(character->getName(), !character->isFemale());
				holderCouncilors[liegeID].emplace(character->getID(), character);
			}
		}
		else // Knights, physicians and the like.
			holderCourtiers[character->getEmployer()->getID()].emplace(character->getName(), !character->isFemale());
	}

	for (const auto& title: independentTitles | std::views::values)
	{
		const auto& holder = title->getHolder();
		if (!holder)
			continue;
		if (const auto& courtierItr = holderCourtiers.find(holder->getID()); courtierItr != holderCourtiers.end())
		{
			holder->setCourtierNames(courtierItr->second);
			counter += static_cast<int>(courtierItr->second.size());
		}
		if (const auto& councilorItr = holderCouncilors.find(holder->getID()); councilorItr != holderCouncilors.end())
		{
			holder->setCouncilors(councilorItr->second);
			counterAdvisors += static_cast<int>(councilorItr->second.size());
		}
	}
	Log(LogLevel::Info) << "<> " << counter << " people gathered for interrogation. " << counterAdvisors << " were detained.";
}

void CK3::TitleManager::congregateDFCounties() const
{
	// Everything an independent holds de facto, all the way down, becomes its land.
	auto counter = 0;
	for (const auto& title: independentTitles | std::views::values)
	{
		title->congregateDFCounties();
		for (const auto& county: title->getOwnedDFCounties() | std::views::values)
			county->setHoldingTitle(title);
		counter += static_cast<int>(title->getOwnedDFCounties().size());
	}
	Log(LogLevel::Info) << "<> " << counter << " counties held by independents.";
}

void CK3::TitleManager::congregateDJCounties() const
{
	// De jure land becomes claims, unless owned already.
	auto counter = 0;
	for (const auto& title: independentTitles | std::views::values)
	{
		title->congregateDJCounties();
		counter += static_cast<int>(title->getOwnedDJCounties().size());
	}
	Log(LogLevel::Info) << "<> " << counter << " de jure counties claimed by independents.";
}

void CK3::TitleManager::filterLandlessTitles()
{
	const auto before = independentTitles.size();
	std::erase_if(independentTitles, [](const auto& entry) {
		return entry.second->getOwnedDFCounties().empty();
	});
	Log(LogLevel::Info) << "<> " << before - independentTitles.size() << " empty titles dropped, " << independentTitles.size() << " remain.";
}

void CK3::TitleManager::setElectors() const
{
	// CK3 stores electors as people, not titles. We flag each elector's primary independent landed title, up to seven of them,
	// skipping the emperor himself if there are more than seven slots.
	if (!hreTitle)
	{
		Log(LogLevel::Info) << ">< HRE does not exist.";
		return;
	}
	const auto& electors = hreTitle->getElectors();
	if (electors.empty())
	{
		Log(LogLevel::Info) << ">< HRE does not have electors.";
		return;
	}

	std::map<long long, std::map<std::string, std::shared_ptr<Title>>> holderTitles;
	std::optional<long long> emperorID;
	for (const auto& [titleName, title]: independentTitles)
	{
		if (!title->getHolder())
			continue;
		holderTitles[title->getHolder()->getID()].emplace(titleName, title);
		if (title->isHREEmperor())
			emperorID = title->getHolder()->getID();
	}
	if (!emperorID)
	{
		Log(LogLevel::Info) << ">< HRE does not have an emperor.";
		return;
	}

	auto counter = 0;
	// Electors in the order the save lists them, not by ID.
	for (const auto electorID: hreTitle->getElectorIDs())
	{
		if (counter >= 7)
			break;
		const auto& electorItr = electors.find(electorID);
		if (electorItr == electors.end())
			continue;
		const auto& elector = electorItr->second;
		if (electors.size() > 7 && electorID == *emperorID)
			continue;
		const auto& regItr = holderTitles.find(electorID);
		if (regItr == holderTitles.end())
			continue; // Cheated out of independence.

		if (elector->getDomain() && !elector->getDomain()->getDomain().empty())
		{
			for (const auto& electorTitle: elector->getDomain()->getDomain())
			{
				if (electorTitle && regItr->second.contains(electorTitle->getName()) && !electorTitle->getOwnedDFCounties().empty())
				{
					electorTitle->setElectorate();
					Log(LogLevel::Info) << "Setting electorate: " << electorTitle->getName();
					++counter;
					break;
				}
			}
		}
		else
		{
			for (const auto& [titleName, title]: regItr->second)
			{
				if (!title->getOwnedDFCounties().empty())
				{
					title->setElectorate();
					Log(LogLevel::Info) << "Setting electorate: " << titleName;
					++counter;
					break;
				}
			}
		}
	}
	Log(LogLevel::Info) << "<> " << counter << " electorates linked.";
}

std::optional<std::string> CK3::TitleManager::locatePlayerTitle(const long long playerID) const
{
	for (const auto& [titleName, title]: independentTitles)
		if (title->getHolder() && title->getHolder()->getID() == playerID)
		{
			Log(LogLevel::Info) << "<> Player title: " << titleName;
			return titleName;
		}
	return std::nullopt;
}
