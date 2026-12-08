#include "DiplomacyManager.h"
#include "CharacterManager/CK3Character.h"
#include "CharacterManager/CharacterManager.h"
#include "ConfederationManager/ConfederationManager.h"
#include "CountryManager/EU5Country.h"
#include "Log.h"
#include "MilitaryManager/MilitaryManager.h"
#include "TitleManager/Title.h"
#include <algorithm>
#include <ranges>

namespace
{
// The overlord at the top of the chain, or the realm itself if it answers to nobody.
std::string topOverlord(const std::string& tag, const std::map<std::string, std::string>& overlords)
{
	auto top = tag;
	std::set<std::string> seen{tag};
	while (overlords.contains(top) && seen.emplace(overlords.at(top)).second)
		top = overlords.at(top);
	return top;
}

// A defender location in what the casus belli is after, else the defending leader's capital, else any of its locations.
std::string findTarget(const std::vector<std::string>& defenderTags,
	 const std::vector<long long>& targetedTitles,
	 const std::map<std::string, std::shared_ptr<EU5::Country>>& countries,
	 const std::map<std::string, std::shared_ptr<CK3::Title>>& sourceCounties)
{
	const std::set<long long> targeted(targetedTitles.begin(), targetedTitles.end());
	for (const auto& tag: defenderTags)
	{
		const auto& countryItr = countries.find(tag);
		if (countryItr == countries.end())
			continue;
		for (const auto& location: countryItr->second->getLocations())
		{
			const auto& countyItr = sourceCounties.find(location);
			if (countyItr == sourceCounties.end())
				continue;
			auto depth = 0;
			for (auto title = countyItr->second; title && depth < 10; title = title->getDJLiege(), ++depth)
				if (targeted.contains(title->getID()))
					return location;
		}
	}
	if (defenderTags.empty() || !countries.contains(defenderTags.front()))
		return {};
	const auto& leader = countries.at(defenderTags.front());
	if (!leader->getDetails().capital.empty())
		return leader->getDetails().capital;
	if (!leader->getLocations().empty())
		return *leader->getLocations().begin();
	return {};
}
} // namespace

std::map<std::string, std::string> EU5::DiplomacyManager::getTitleTags(const std::map<std::string, std::shared_ptr<Country>>& countries)
{
	std::map<std::string, std::string> titleTags;
	for (const auto& [tag, country]: countries)
		if (country->getSourceTitle())
			titleTags.emplace(country->getSourceTitle()->getName(), tag);
	return titleTags;
}

bool EU5::DiplomacyManager::canBecomeSubject(const std::string& subject, const std::string& overlord, const std::map<std::string, std::string>& overlords)
{
	if (subject.empty() || overlord.empty() || subject == overlord || overlords.contains(subject))
		return false;
	std::set<std::string> seen;
	for (auto above = overlord; overlords.contains(above) && !seen.contains(above); above = overlords.at(above))
	{
		seen.emplace(above);
		if (overlords.at(above) == subject)
			return false;
	}
	return true;
}

void EU5::DiplomacyManager::importSubjects(const std::map<std::string, std::shared_ptr<Country>>& countries,
	 const date& startDate,
	 const std::function<bool(const Country& overlord)>& takesSamantas)
{
	Log(LogLevel::Info) << "-> Sorting out who answers to whom.";
	const auto& titleTags = getTitleTags(countries);
	const auto findTag = [&titleTags](const std::shared_ptr<CK3::Title>& title) -> std::string {
		if (!title)
			return {};
		const auto& tagItr = titleTags.find(title->getName());
		return tagItr == titleTags.end() ? std::string() : tagItr->second;
	};

	auto vassals = 0;
	auto samantas = 0;
	for (const auto& [tag, country]: countries)
	{
		const auto& title = country->getSourceTitle();
		if (!title || !title->getGeneratedLiege())
			continue;
		const auto& overlord = findTag(title->getGeneratedLiege());
		if (!canBecomeSubject(tag, overlord, overlords))
			continue;
		const auto samanta = takesSamantas && countries.contains(overlord) && takesSamantas(*countries.at(overlord));
		agreements.emplace_back(Agreement{"dependency", overlord, tag, samanta ? "samanta" : "vassal", startDate});
		overlords.emplace(tag, overlord);
		++vassals;
		if (samanta)
			++samantas;
	}

	// A suzerain's country is his primary title's, or, should that title have gone into another, the highest country he rules.
	std::map<long long, std::string> rulerTags;
	std::map<long long, CK3::LEVEL> rulerLevels;
	for (const auto& [tag, country]: countries)
		if (const auto& title = country->getSourceTitle(); title && title->getHolder())
		{
			const auto rulerID = title->getHolder()->getID();
			if (!rulerTags.contains(rulerID) || title->getLevel() > rulerLevels.at(rulerID))
			{
				rulerTags[rulerID] = tag;
				rulerLevels[rulerID] = title->getLevel();
			}
		}

	auto tributaries = 0;
	for (const auto& [tag, country]: countries)
	{
		const auto& title = country->getSourceTitle();
		if (!title || !title->getHolder() || !title->getHolder()->getSuzerain())
			continue;
		const auto& suzerain = title->getHolder()->getSuzerain();
		auto overlord = findTag(suzerain->getPrimaryTitle());
		if (overlord.empty())
			if (const auto& rulerItr = rulerTags.find(suzerain->getID()); rulerItr != rulerTags.end())
				overlord = rulerItr->second;
		if (!canBecomeSubject(tag, overlord, overlords))
			continue;
		// A CK3 tributary is an EU5 tributary, settled or not. subject_types/tributary.txt only limits making new ones in play (to
		// hordes, tribes, mandala and Malian overlords and the Middle Kingdom); EU5's own 1337 setup has settled tributaries of
		// settled realms, Kilwa's Mombasa and Malindi among them.
		agreements.emplace_back(Agreement{"dependency", overlord, tag, "tributary", startDate});
		overlords.emplace(tag, overlord);
		++tributaries;
	}
	Log(LogLevel::Info) << "<> " << vassals << " vassals (" << samantas << " of them samantas) and " << tributaries << " tributaries.";
}

void EU5::DiplomacyManager::importHRE(const std::shared_ptr<CK3::Title>& hreTitle, const std::map<std::string, std::shared_ptr<Country>>& countries)
{
	if (!hreTitle)
		return;
	Log(LogLevel::Info) << "-> Crowning the Emperor.";

	InternationalOrganization hre;
	hre.type = "hre";
	hre.creationDate = date("962.2.2");
	std::vector<std::string> electors;
	for (const auto& [tag, country]: countries)
	{
		const auto& title = country->getSourceTitle();
		if (!title || (!title->isInHRE() && !title->isHREEmperor()))
			continue;
		hre.members.emplace_back(tag);
		hre.locations.insert(hre.locations.end(), country->getLocations().begin(), country->getLocations().end());
		if (title->isHREEmperor())
			hre.leader = tag;
		if (title->isElectorate())
			electors.emplace_back(tag);
	}
	if (hre.members.empty())
	{
		Log(LogLevel::Info) << "<> " << hreTitle->getName() << " has no members left in EU5. No Empire.";
		return;
	}
	if (hre.leader.empty())
		Log(LogLevel::Warning) << "The Empire has members but no emperor. EU5 will elect one.";
	else
		hre.roles.emplace_back("emperor", std::vector{hre.leader});
	if (!electors.empty())
		hre.roles.emplace_back("elector", electors);
	internationalOrganizations.emplace_back(hre);
	Log(LogLevel::Info) << "<> " << hreTitle->getName() << " is the Empire: " << hre.members.size() << " members, " << electors.size() << " electors, "
							  << (hre.leader.empty() ? std::string("no emperor") : hre.leader + " the emperor") << ".";
}

void EU5::DiplomacyManager::importGuelphsAndGhibellines(const std::map<std::string, std::shared_ptr<Country>>& countries,
	 const std::function<bool(const Country& country)>& mayJoin)
{
	InternationalOrganization guelphs{"guelphs_io"};
	InternationalOrganization ghibellines{"ghibellines_io"};
	std::map<std::string, size_t> sizes;
	for (const auto& [tag, country]: countries)
	{
		const auto& title = country->getSourceTitle();
		if (!title || title->isHREEmperor() || country->getLocations().empty() || !mayJoin(*country))
			continue;
		(title->isInHRE() && !title->isThePope() ? ghibellines : guelphs).members.emplace_back(tag);
		sizes.emplace(tag, country->getLocations().size());
	}
	for (auto* faction: {&guelphs, &ghibellines})
	{
		if (faction->members.empty())
			continue;
		faction->creationDate = date("1125.5.23");
		faction->leader = *std::ranges::max_element(faction->members, {}, [&sizes](const std::string& tag) {
			return sizes.at(tag);
		});
		internationalOrganizations.emplace_back(*faction);
	}
	Log(LogLevel::Info) << "<> " << guelphs.members.size() << " Guelphs" << (guelphs.leader.empty() ? "" : " led by " + guelphs.leader) << ", "
							  << ghibellines.members.size() << " Ghibellines" << (ghibellines.leader.empty() ? "" : " led by " + ghibellines.leader) << ".";
}

void EU5::DiplomacyManager::importCatholicChurch(const std::map<std::string, std::shared_ptr<Country>>& countries)
{
	for (const auto& [tag, country]: countries)
	{
		const auto& title = country->getSourceTitle();
		if (!title || !title->isThePope())
			continue;
		if (country->getDetails().religion != "catholic")
		{
			Log(LogLevel::Info) << "<> The pope's " << tag << " is not catholic in EU5. No Church.";
			return;
		}
		InternationalOrganization church;
		church.type = "catholic_church";
		church.creationDate = date("33.1.1");
		church.members = {tag};
		church.leader = tag;
		internationalOrganizations.emplace_back(church);
		Log(LogLevel::Info) << "<> " << tag << " leads the Catholic Church.";
		return;
	}
	Log(LogLevel::Info) << "<> No pope sits in CK3's lands. No Church.";
}

void EU5::DiplomacyManager::importMiddleKingdom(const std::shared_ptr<CK3::Title>& celestialTitle,
	 const std::map<std::string, std::shared_ptr<Country>>& countries,
	 const std::string& fallbackLocation)
{
	std::string emperor;
	if (celestialTitle)
		for (const auto& [tag, country]: countries)
			if (country->getSourceTitle() && country->getSourceTitle()->getName() == celestialTitle->getName())
				emperor = tag;
	if (emperor.empty() && celestialTitle && celestialTitle->getHolder())
		if (const auto& primary = celestialTitle->getHolder()->getPrimaryTitle())
		{
			const auto& titleTags = getTitleTags(countries);
			if (const auto& tagItr = titleTags.find(primary->getName()); tagItr != titleTags.end())
				emperor = tagItr->second;
		}
	if (emperor.empty() && !fallbackLocation.empty())
	{
		for (const auto& [tag, country]: countries)
			if (country->getLocations().contains(fallbackLocation))
				emperor = tag;
		if (!emperor.empty())
			Log(LogLevel::Info) << "<> Nobody holds the Mandate of Heaven in CK3; " << emperor << " holds " << fallbackLocation << " and takes it.";
	}
	if (emperor.empty())
	{
		Log(LogLevel::Info) << "<> Nobody to hold the Mandate of Heaven. No Middle Kingdom.";
		return;
	}

	InternationalOrganization middleKingdom;
	middleKingdom.type = "middle_kingdom";
	middleKingdom.members = {emperor};
	for (const auto& [subject, overlord]: overlords)
		if (overlord == emperor)
			middleKingdom.members.emplace_back(subject);
	middleKingdom.leader = emperor;
	middleKingdom.regions = {"north_china_region", "south_china_region", "west_china_region"};
	internationalOrganizations.emplace_back(middleKingdom);
	Log(LogLevel::Info) << "<> " << emperor << " holds the Mandate of Heaven, with " << middleKingdom.members.size() - 1 << " subjects in the Middle Kingdom.";
}

std::map<long long, std::string> EU5::DiplomacyManager::getCharacterTags(const std::map<std::string, std::shared_ptr<Country>>& countries)
{
	std::map<long long, std::string> characterTags;
	for (const auto& [tag, country]: countries)
	{
		const auto& title = country->getSourceTitle();
		if (!title || !title->getHolder() || country->getLocations().empty()) // The landless won't be countries.
			continue;
		const auto& holder = title->getHolder();
		if (const auto& primary = holder->getPrimaryTitle(); primary && primary->getName() == title->getName())
			characterTags[holder->getID()] = tag;
		else
			characterTags.emplace(holder->getID(), tag);
	}
	return characterTags;
}

std::optional<EU5::War> EU5::DiplomacyManager::buildWar(const CK3::War& sourceWar,
	 const std::map<long long, std::string>& characterTags,
	 const std::map<std::string, std::string>& overlords)
{
	const auto tagsOf = [&characterTags](const long long leader, const std::vector<long long>& characters) {
		std::vector<std::string> tags;
		for (const auto character: characters)
			if (const auto& tagItr = characterTags.find(character); tagItr != characterTags.end() && std::ranges::find(tags, tagItr->second) == tags.end())
				tags.emplace_back(tagItr->second);
		// The leader goes first, if they made it at all.
		if (const auto& leaderItr = characterTags.find(leader); leaderItr != characterTags.end())
			if (const auto& position = std::ranges::find(tags, leaderItr->second); position != tags.end())
				std::rotate(tags.begin(), position, position + 1);
		return tags;
	};
	auto attackerTags = tagsOf(sourceWar.attacker, sourceWar.attackers);
	auto defenderTags = tagsOf(sourceWar.defender, sourceWar.defenders);

	// A realm on both sides (two rulers of it, one on each) fights neither.
	const std::set<std::string> attackerSet(attackerTags.begin(), attackerTags.end());
	const std::set<std::string> defenderSet(defenderTags.begin(), defenderTags.end());
	std::erase_if(attackerTags, [&defenderSet](const std::string& tag) {
		return defenderSet.contains(tag);
	});
	std::erase_if(defenderTags, [&attackerSet](const std::string& tag) {
		return attackerSet.contains(tag);
	});
	if (attackerTags.empty() || defenderTags.empty())
		return std::nullopt;

	// A vassal against its liege is a realm's own business, and so is anyone of that realm joining in against it.
	const auto attackerTop = topOverlord(attackerTags.front(), overlords);
	const auto defenderTop = topOverlord(defenderTags.front(), overlords);
	if (attackerTop == defenderTop)
		return std::nullopt;

	const auto makeSide = [&overlords](const std::vector<std::string>& tags, const std::string& leaderReason, const std::string& enemyTop) {
		std::vector<WarParticipant> side{WarParticipant{tags.front(), leaderReason, "", ""}};
		for (const auto& tag: tags | std::views::drop(1))
		{
			if (topOverlord(tag, overlords) == enemyTop)
				continue;
			const auto& overlordItr = overlords.find(tag);
			if (overlordItr == overlords.end())
				side.emplace_back(WarParticipant{tag, "Scripted", tags.front(), "alliance"});
			else if (std::ranges::find(tags, overlordItr->second) != tags.end())
				side.emplace_back(WarParticipant{tag, "Subject", overlordItr->second, ""});
			// A subject whose overlord sits this one out has no one to answer the call for.
		}
		return side;
	};
	War war;
	war.attackers = makeSide(attackerTags, "Instigator", defenderTop);
	war.defenders = makeSide(defenderTags, "Target", attackerTop);
	return war;
}

int EU5::DiplomacyManager::monthsLeft(const date& now, const date& end)
{
	if (end <= now)
		return 0;
	auto months = (end.getYear() - now.getYear()) * 12 + end.getMonth() - now.getMonth();
	if (end.getDay() < now.getDay())
		--months;
	return std::max(1, months);
}

void EU5::DiplomacyManager::importWars(const std::map<std::string, std::shared_ptr<Country>>& countries,
	 const CK3::MilitaryManager& militaryManager,
	 const std::map<std::string, std::shared_ptr<CK3::Title>>& sourceCounties,
	 const date& conversionDate,
	 const date& startDate)
{
	Log(LogLevel::Info) << "-> Carrying CK3's wars over.";
	const auto& characterTags = getCharacterTags(countries);
	// Like vanilla's, our wars came to where they are a month before the start, and began as long before it as they did in CK3.
	auto actionDate = startDate;
	actionDate.ChangeByMonths(-1);
	const auto yearShift = CharacterManager::yearShift(conversionDate, startDate);

	auto internal = 0;
	for (const auto& sourceWar: militaryManager.getWars())
	{
		auto war = buildWar(sourceWar, characterTags, overlords);
		if (!war)
		{
			++internal;
			continue;
		}
		std::vector<std::string> defenderTags;
		for (const auto& defender: war->defenders)
			defenderTags.emplace_back(defender.tag);
		war->targetLocation = findTarget(defenderTags, sourceWar.targetedTitles, countries, sourceCounties);
		if (war->targetLocation.empty())
		{
			Log(LogLevel::Warning) << "The war on " << war->defenders.front().tag << " has nothing to fight over: its defenders hold no location. Dropping it.";
			continue;
		}
		war->actionDate = actionDate;
		war->startDate = actionDate;
		if (sourceWar.startDate)
		{
			auto start = *sourceWar.startDate;
			start.ChangeByYears(yearShift);
			war->startDate = std::min(start, actionDate);
		}
		wars.emplace_back(*war);
	}
	Log(LogLevel::Info) << "<> " << wars.size() << " wars carried over, " << internal
							  << " stayed in CK3 (fought inside one realm, or by those who aren't countries in EU5).";
}

void EU5::DiplomacyManager::importAlliances(const std::map<std::string, std::shared_ptr<Country>>& countries, const CK3::MilitaryManager& militaryManager)
{
	const auto& characterTags = getCharacterTags(countries);
	std::set<std::pair<std::string, std::string>> alliances;
	for (const auto& [first, second]: militaryManager.getAlliances())
	{
		const auto& firstItr = characterTags.find(first);
		const auto& secondItr = characterTags.find(second);
		if (firstItr == characterTags.end() || secondItr == characterTags.end() || firstItr->second == secondItr->second)
			continue;
		// Subjects leave their foreign policy to the overlord.
		if (overlords.contains(firstItr->second) || overlords.contains(secondItr->second))
			continue;
		alliances.emplace(std::minmax(firstItr->second, secondItr->second));
	}
	for (const auto& [first, second]: alliances)
		agreements.emplace_back(Agreement{"scripted_mutual", first, second, "", std::nullopt, "alliance"});
	Log(LogLevel::Info) << "<> " << alliances.size() << " alliances.";
}

void EU5::DiplomacyManager::importRelations(const std::map<std::string, std::shared_ptr<Country>>& countries,
	 const CK3::MilitaryManager& militaryManager,
	 const mappers::RelationMapper& relationMapper)
{
	const auto& characterTags = getCharacterTags(countries);
	std::set<Opinion> feelings;
	std::set<Rivalry> rivals;
	const auto feel = [&](const std::string& first, const std::string& second, const std::string& relation) {
		if (relation != "rival")
			feelings.emplace(Opinion{first, second, relation});
		else if (!overlords.contains(first) && !overlords.contains(second))
			rivals.emplace(Rivalry{first, second});
	};
	for (const auto& [characters, ck3Relations]: militaryManager.getScriptedRelations())
	{
		const auto& ownerItr = characterTags.find(characters.first);
		const auto& targetItr = characterTags.find(characters.second);
		if (ownerItr == characterTags.end() || targetItr == characterTags.end() || ownerItr->second == targetItr->second)
			continue; // Not between two rulers, or a realm's own business.
		for (const auto& ck3Relation: ck3Relations)
		{
			const auto& relation = relationMapper.getEU5Relation(ck3Relation);
			if (!relation)
				continue;
			feel(ownerItr->second, targetItr->second, relation->relation);
			if (!relation->oneWay)
				feel(targetItr->second, ownerItr->second, relation->relation);
		}
	}
	opinions.assign(feelings.begin(), feelings.end());
	rivalries.assign(rivals.begin(), rivals.end());
	Log(LogLevel::Info) << "<> " << rivalries.size() << " rivalries and " << opinions.size() << " opinions between realms.";
}

void EU5::DiplomacyManager::importTruces(const std::map<std::string, std::shared_ptr<Country>>& countries,
	 const CK3::MilitaryManager& militaryManager,
	 const date& conversionDate,
	 const date& startDate)
{
	const auto& characterTags = getCharacterTags(countries);
	auto actionDate = startDate;
	actionDate.ChangeByMonths(-1);

	std::set<std::pair<std::string, std::string>> fighting;
	for (const auto& war: wars)
		for (const auto& attacker: war.attackers)
			for (const auto& defender: war.defenders)
				fighting.emplace(std::minmax(attacker.tag, defender.tag));

	std::map<std::pair<std::string, std::string>, int> monthsByPair;
	for (const auto& [characters, end]: militaryManager.getTruces())
	{
		const auto& firstItr = characterTags.find(characters.first);
		const auto& secondItr = characterTags.find(characters.second);
		if (firstItr == characterTags.end() || secondItr == characterTags.end() || firstItr->second == secondItr->second)
			continue;
		if (topOverlord(firstItr->second, overlords) == topOverlord(secondItr->second, overlords))
			continue;
		const auto pair = std::minmax(firstItr->second, secondItr->second);
		const auto months = monthsLeft(conversionDate, end);
		if (months == 0 || fighting.contains(pair))
			continue;
		monthsByPair[pair] = std::max(monthsByPair[pair], months);
	}
	// It starts a month before the start, so a month more leaves it as long at the start as it had left in CK3.
	for (const auto& [pair, months]: monthsByPair)
		truces.emplace_back(Truce{pair.first, pair.second, actionDate, months + 1});
	Log(LogLevel::Info) << "<> " << truces.size() << " truces.";
}

void EU5::DiplomacyManager::importTribalConfederations(const CK3::ConfederationManager& confederationManager,
	 const std::map<std::string, std::shared_ptr<Country>>& countries,
	 const date& startDate)
{
	const auto& characterTags = getCharacterTags(countries);
	std::set<std::string> taken; // A tribe sits in one confederation at most.
	auto formed = 0;
	for (const auto& confederation: confederationManager.getConfederations() | std::views::values)
	{
		if (!confederation || confederation->getType() != "nomadic_confederation")
			continue;
		InternationalOrganization tribalConfederation;
		tribalConfederation.type = "tribal_confederation";
		tribalConfederation.creationDate = startDate;
		for (const auto memberID: confederation->getMemberIDs())
		{
			const auto& tagItr = characterTags.find(memberID);
			if (tagItr == characterTags.end() || taken.contains(tagItr->second) || overlords.contains(tagItr->second))
				continue;
			// EU5 throws out whoever isn't a tribe, and so do we.
			if (countries.at(tagItr->second)->getDetails().governmentType != "tribe")
				continue;
			if (std::ranges::find(tribalConfederation.members, tagItr->second) == tribalConfederation.members.end())
				tribalConfederation.members.emplace_back(tagItr->second);
		}
		if (tribalConfederation.members.size() < 2) // EU5 disbands it below two.
		{
			Log(LogLevel::Debug) << "Confederation " << confederation->getName() << " has fewer than two tribes in EU5; it won't be one.";
			continue;
		}
		taken.insert(tribalConfederation.members.begin(), tribalConfederation.members.end());
		internationalOrganizations.emplace_back(tribalConfederation);
		++formed;
	}
	Log(LogLevel::Info) << "<> " << formed << " tribal confederations.";
}
