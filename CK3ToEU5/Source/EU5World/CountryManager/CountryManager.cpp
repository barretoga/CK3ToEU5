#include "CountryManager.h"
#include "CharacterManager/CK3Character.h"
#include "CharacterManager/CharacterDomain.h"
#include "CultureManager/CK3Culture.h"
#include "DynastyManager/CK3Dynasty.h"
#include "DynastyManager/CK3House.h"
#include "LandedTitlesLoader/LandedTitle.h"
#include "Log.h"
#include "ProvinceManager/CK3Province.h"
#include "ReligionManager/CK3Faith.h"
#include "ReligionManager/CK3Rite.h"
#include "TitleManager/Title.h"
#include <algorithm>
#include <cmath>
#include <ranges>
#include <sstream>
#include <tuple>

namespace
{
const std::set<std::string> genderLaws{"male_only_law", "male_preference_law", "equal_law", "female_preference_law", "female_only_law"};

bool isPagan(const std::string& religionGroup)
{
	// EU5's folk religions and the tonal (Mesoamerican) faiths are what its is_country_religion_pagan means.
	return religionGroup.starts_with("folk_") || religionGroup == "tonal_group";
}
} // namespace

void EU5::CountryManager::importCK3Realms(const std::map<std::string, std::shared_ptr<CK3::Title>>& independentTitles,
	 mappers::TitleTagMapper& titleTagMapper,
	 const mappers::ProvinceMapper& provinceMapper,
	 const LandSurvey& surveyLand,
	 const std::vector<VanillaHeirCandidate>& vanillaCountries,
	 const GovernmentOf& governmentOf)
{
	Log(LogLevel::Info) << "-> Making countries of CK3's realms.";

	struct Realm
	{
		std::string name;
		std::shared_ptr<CK3::Title> title;
		std::optional<std::string> capital;
		std::string englishName;
		std::set<std::string> land; // what the survey gives it; empty without a survey.
		std::optional<std::string> tag;
	};
	std::vector<Realm> realms;
	for (const auto& [name, title]: independentTitles)
	{
		if (!title || title->getOwnedDFCounties().empty())
			continue; // Titular, or a landless adventurer. Neither has a place on EU5's map.
		Realm realm{name, title, getCapitalLocation(*title, provinceMapper)};
		if (const auto& nameItr = title->getLocalizedNames().find("english"); nameItr != title->getLocalizedNames().end())
			realm.englishName = nameItr->second;
		realms.emplace_back(std::move(realm));
	}

	if (surveyLand)
	{
		// A dry run of the location vote. A realm that gets nothing there gets nothing for real, and must not sit on a tag meanwhile:
		// the realm that does hold the land would lose it, and the events and advances that come with it.
		std::map<std::string, std::shared_ptr<Country>> provisional;
		for (const auto& realm: realms)
		{
			const auto country = std::make_shared<Country>(realm.name);
			country->setSourceTitle(realm.title);
			provisional.emplace(realm.name, country);
		}
		surveyLand(provisional);
		for (auto& realm: realms)
			realm.land = provisional.at(realm.name)->getLocations();
		const auto landless = std::erase_if(realms, [](const Realm& realm) {
			if (!realm.land.empty())
				return false;
			Log(LogLevel::Debug) << realm.name << " will get no location, so no tag either.";
			return true;
		});
		Log(LogLevel::Info) << "<> " << landless << " realms would get no location; they take no tag.";
	}

	// Biggest first: tier, then land (or counties, without a survey), then the name, to be stable.
	std::ranges::sort(realms, [](const Realm& a, const Realm& b) {
		if (a.title->getLevel() != b.title->getLevel())
			return a.title->getLevel() > b.title->getLevel();
		const auto aSize = a.land.empty() ? a.title->getOwnedDFCounties().size() : a.land.size();
		const auto bSize = b.land.empty() ? b.title->getOwnedDFCounties().size() : b.land.size();
		if (aSize != bSize)
			return aSize > bSize;
		return a.name < b.name;
	});

	// What the mappings say, for everyone, before anyone looks further.
	for (auto& realm: realms)
		realm.tag = titleTagMapper.getMappedTag(realm.name, realm.capital.value_or(""), realm.englishName);

	// Then vanilla's heirs: holding a vanilla country's capital, being its kind of state, and nobody else having its tag.
	auto heirs = 0;
	for (auto& realm: realms)
	{
		if (realm.tag || realm.land.empty() || vanillaCountries.empty())
			continue;
		const auto& governmentType = governmentOf ? governmentOf(*realm.title) : std::string{};
		const auto& heir = pickVanillaHeir(realm.land, realm.capital.value_or(""), governmentType, vanillaCountries, [&titleTagMapper](const std::string& tag) {
			return !titleTagMapper.isTagUsed(tag);
		});
		if (heir && titleTagMapper.claimTag(realm.name, *heir))
		{
			realm.tag = heir;
			++heirs;
			Log(LogLevel::Debug) << realm.name << " holds " << *heir << "'s capital and becomes " << *heir << ".";
		}
	}
	if (heirs > 0)
		Log(LogLevel::Info) << "<> " << heirs << " realms with no mapped tag are heirs to the vanilla country whose capital they hold.";

	for (auto& realm: realms)
	{
		if (!realm.tag)
			realm.tag = titleTagMapper.generateTagFor(realm.name);
		const auto& tag = *realm.tag;
		if (countries.contains(tag))
		{
			Log(LogLevel::Warning) << realm.name << " got " << tag << ", which " << countries.at(tag)->getSourceTitle()->getName() << " already has. Skipping it.";
			continue;
		}
		const auto country = std::make_shared<Country>(tag);
		country->setSourceTitle(realm.title);
		countries.emplace(tag, country);
		if (realm.capital)
			wantedCapitals.emplace(tag, *realm.capital);
	}
	Log(LogLevel::Info) << "<> " << countries.size() << " realms made countries.";
}

std::optional<std::string> EU5::CountryManager::pickVanillaHeir(const std::set<std::string>& land,
	 const std::string& capital,
	 const std::string& governmentType,
	 const std::vector<VanillaHeirCandidate>& vanillaCountries,
	 const std::function<bool(const std::string& tag)>& isTagFree)
{
	const VanillaHeirCandidate* best = nullptr;
	auto bestKey = std::tuple{0, false, std::size_t{0}};
	for (const auto& candidate: vanillaCountries)
	{
		if (candidate.capital.empty() || !land.contains(candidate.capital))
			continue;
		if (candidate.locations.empty())
			continue; // Not on vanilla's map at the start (the Crimean Khanate in 1337): something to form, not to inherit.
		if (!governmentType.empty() && !candidate.governmentType.empty() && governmentType != candidate.governmentType)
			continue; // A duke in an archbishop's see is no archbishop.
		if (isTagFree && !isTagFree(candidate.tag))
			continue;
		const auto overlap = static_cast<std::size_t>(std::ranges::count_if(candidate.locations, [&land](const std::string& location) {
			return land.contains(location);
		}));
		const auto key = std::tuple{candidate.rank, candidate.capital == capital, overlap};
		if (!best || key > bestKey)
		{
			best = &candidate;
			bestKey = key;
		}
	}
	if (!best)
		return std::nullopt;
	return best->tag;
}

EU5::VanillaHeirCandidate EU5::CountryManager::describeVanillaCountry(const std::string& tag, const VanillaCountry& vanillaCountry)
{
	static const std::map<std::string, int> ranks{{"rank_county", 1}, {"rank_duchy", 2}, {"rank_kingdom", 3}, {"rank_empire", 4}};
	VanillaHeirCandidate candidate{tag, vanillaCountry.getCapital(), vanillaCountry.getOwnedLocations()};
	for (const auto& [key, value]: vanillaCountry.getItems())
	{
		if (key == "country_rank")
		{
			std::stringstream stream(value);
			std::string equals, rank;
			stream >> equals >> rank;
			if (const auto& rankItr = ranks.find(rank); rankItr != ranks.end())
				candidate.rank = rankItr->second;
		}
		else if (key == "government")
		{
			std::stringstream stream(value);
			for (std::string token; stream >> token;)
				if (token == "type")
				{
					std::string equals;
					stream >> equals >> candidate.governmentType;
					break;
				}
		}
	}
	return candidate;
}

std::optional<std::string> EU5::CountryManager::getCapitalLocation(const CK3::Title& title, const mappers::ProvinceMapper& provinceMapper)
{
	// The capital county's capital barony, or any barony of it that lands somewhere.
	const auto& county = title.getCapital();
	if (!county)
		return std::nullopt;
	std::optional<std::string> fallback;
	for (const auto& barony: county->getDJVassals() | std::views::values)
	{
		if (!barony || !barony->getProvince())
			continue;
		const auto& locations = provinceMapper.getEU5Locations(barony->getProvince()->getID());
		if (locations.empty())
			continue;
		if (barony->isCountyCapitalBarony())
			return locations.front();
		if (!fallback)
			fallback = locations.front();
	}
	return fallback;
}

void EU5::CountryManager::dropLandless()
{
	// A count whose county went to someone else's location, or onto wasteland. Expected, and nothing anyone can act on.
	const auto dropped = std::erase_if(countries, [](const auto& country) {
		if (!country.second->getLocations().empty())
			return false;
		Log(LogLevel::Debug) << country.first << " (" << country.second->getSourceTitle()->getName() << ") got no location in the end.";
		return true;
	});
	if (dropped > 0)
		Log(LogLevel::Info) << "<> " << dropped << " realms got no location in the end and will not be countries.";
}

std::set<std::string> EU5::CountryManager::getTags() const
{
	const auto& tags = countries | std::views::keys;
	return {tags.begin(), tags.end()};
}

std::set<std::string> EU5::CountryManager::getCapitals() const
{
	std::set<std::string> capitals;
	for (const auto& country: countries | std::views::values)
		if (!country->getDetails().capital.empty())
			capitals.emplace(country->getDetails().capital);
	return capitals;
}

std::string EU5::CountryManager::pickCapital(const std::string& wantedCapital, const std::set<std::string>& ownedLocations)
{
	if (ownedLocations.contains(wantedCapital))
		return wantedCapital;
	if (ownedLocations.empty())
		return {};
	return *ownedLocations.begin();
}

std::optional<std::string> EU5::CountryManager::pickHeirSelection(const std::set<std::string>& laws, const mappers::SuccessionMapper& successionMapper)
{
	std::string genderLaw;
	for (const auto& law: laws)
		if (genderLaws.contains(law))
			genderLaw = law;
	for (const auto& law: laws)
		if (!genderLaws.contains(law))
			if (const auto& match = successionMapper.getHeirSelection(law, genderLaw))
				return match;
	return std::nullopt;
}

std::string EU5::CountryManager::getTier(const CK3::Title& title)
{
	switch (title.getLevel())
	{
		case CK3::LEVEL::BARONY:
			return "barony";
		case CK3::LEVEL::COUNTY:
			return "county";
		case CK3::LEVEL::DUCHY:
			return "duchy";
		case CK3::LEVEL::KINGDOM:
			return "kingdom";
		case CK3::LEVEL::EMPIRE:
			return "empire";
		case CK3::LEVEL::HEGEMONY:
			return "hegemony";
	}
	return "county";
}

void EU5::CountryManager::convertCountries(const LocationManager& locationManager,
	 const mappers::CountryRankMapper& countryRankMapper,
	 const mappers::GovernmentMapper& governmentMapper,
	 const mappers::SuccessionMapper& successionMapper,
	 CultureManager& cultureManager,
	 const RegionManager& regionManager)
{
	Log(LogLevel::Info) << "-> Dressing up the countries.";
	for (const auto& [tag, country]: countries)
	{
		const auto& title = country->getSourceTitle();
		auto& details = country->getDetails();
		details.capital = pickCapital(wantedCapitals.contains(tag) ? wantedCapitals.at(tag) : std::string(), country->getLocations());
		details.rank = countryRankMapper.getEU5CountryRank(getTier(*title)).value_or("rank_county");
		details.color = title->getColor();

		const auto& government = governmentMapper.matchGovernment(title->getHolderGovernment(), title->getName());
		if (government)
		{
			details.governmentType = government->getEU5GovernmentType();
			// EU5's own 1337 hordes are all army-based countries; the horde mechanics expect it.
			if (details.governmentType == "steppe_horde")
				details.countryType = "army";
			details.reforms.insert(government->getReforms().begin(), government->getReforms().end());
			details.heirSelection = government->getHeirSelection().value_or("");
		}
		else
			Log(LogLevel::Warning) << tag << ": no government for " << title->getName() << "'s " << title->getHolderGovernment() << ". EU5 will pick one.";
		// The title's own succession law knows better than a default, unless the title's own government link says otherwise.
		if (!government || !government->getCK3Title())
			if (const auto& heirSelection = pickHeirSelection(title->getLaws(), successionMapper))
				details.heirSelection = *heirSelection;

		// The ruler's faith and culture are the country's. Failing that, its people's.
		if (const auto& holder = title->getHolder())
		{
			details.gold = pickStartingGold(holder->getGold());
			if (const auto& rite = holder->getRite(); rite && rite->getFaith())
				details.religion = cultureManager.matchReligion(*rite->getFaith()).value_or("");
			if (const auto& culture = holder->getCulture(); culture && !details.capital.empty())
				details.culture =
					 cultureManager.matchCulture(*culture, details.religion, LocationManager::getGeography(details.capital, regionManager), tag).value_or("");
		}
		if ((details.culture.empty() || details.religion.empty()) && locationManager.getLocations().contains(details.capital))
		{
			const auto& pops = locationManager.getLocations().at(details.capital)->getPops();
			const auto& biggest = std::ranges::max_element(pops, {}, &Pop::size);
			if (biggest != pops.end())
			{
				if (details.culture.empty())
					details.culture = biggest->culture;
				if (details.religion.empty())
					details.religion = biggest->religion;
			}
		}
		if (details.culture.empty() || details.religion.empty())
			Log(LogLevel::Warning) << tag << " (" << title->getName() << ") has no culture or no religion. EU5 will be upset.";
		// Said outright: a template may bring a court language of its own (lithuanian_monarchy speaks Belarusian).
		if (const auto& language = cultureManager.getCultureLanguage(details.culture))
			details.courtLanguage = *language;

		for (const auto& [language, name]: title->getLocalizedNames())
			details.names.emplace(language, name);
		for (const auto& [language, adjective]: title->getLocalizedAdjectives())
			details.adjectives.emplace(language, adjective);
	}
	Log(LogLevel::Info) << "<> " << countries.size() << " countries dressed.";
}

void EU5::CountryManager::assignReligiousSchools(const std::map<std::string, VanillaCountry>& vanillaCountries,
	 const std::map<std::string, std::string>& religions)
{
	std::map<std::string, std::pair<std::string, std::string>> vanillaSchools;
	for (const auto& [tag, vanillaCountry]: vanillaCountries)
	{
		const auto& religionItr = religions.find(tag);
		if (religionItr == religions.end())
			continue;
		for (const auto& [key, raw]: vanillaCountry.getItems())
		{
			if (key != "religious_school" || !raw.starts_with("= "))
				continue;
			for (const auto& location: vanillaCountry.getLocations())
				vanillaSchools.emplace(location, std::pair{religionItr->second, raw.substr(2)});
		}
	}

	auto count = 0;
	for (const auto& country: countries | std::views::values)
	{
		auto& details = country->getDetails();
		if (country->isVanilla() || details.religion.empty())
			continue;
		if (const auto& school = pickReligiousSchool(details.religion, details.capital, vanillaSchools))
		{
			details.religiousSchool = *school;
			++count;
		}
	}
	Log(LogLevel::Info) << "<> " << count << " countries follow a religious school.";
}

std::optional<std::string> EU5::CountryManager::pickReligiousSchool(const std::string& religion,
	 const std::string& capital,
	 const std::map<std::string, std::pair<std::string, std::string>>& vanillaSchools)
{
	if (const auto& capitalItr = vanillaSchools.find(capital); capitalItr != vanillaSchools.end() && capitalItr->second.first == religion)
		return capitalItr->second.second;

	std::map<std::string, int> followers;
	for (const auto& [faith, school]: vanillaSchools | std::views::values)
		if (faith == religion)
			++followers[school];
	if (followers.empty())
		return std::nullopt;
	return std::ranges::max_element(followers, {}, [](const auto& entry) {
		return entry.second;
	})->first;
}

EU5::Localizations EU5::CountryManager::getLocalizations() const
{
	Localizations localizations;
	for (const auto& [tag, country]: countries)
	{
		if (!country->getDetails().names.empty())
			localizations.emplace(tag, country->getDetails().names);
		if (!country->getDetails().adjectives.empty())
			localizations.emplace(tag + "_ADJ", country->getDetails().adjectives);
	}
	return localizations;
}

std::optional<std::pair<std::map<std::string, std::string>, std::map<std::string, std::string>>> EU5::CountryManager::getDynasticNames(const CK3::Title& title,
	 const std::string& governmentType,
	 const std::map<long long, std::shared_ptr<CK3::House>>& houses)
{
	// Titles whose own name outshines any dynasty's, as CK3ToEU4 has them.
	static const std::set<std::string> exclusions =
		 {"k_rum", "k_israel", "e_india", "e_ilkhanate", "e_persia", "e_mali", "k_mali", "k_ghana", "k_songhay", "e_hre", "e_roman_empire", "e_byzantium"};
	if (governmentType != "monarchy" || exclusions.contains(title.getName()))
		return std::nullopt;
	// Kingdoms and empires; a hegemony (China, Rome) is bigger than any family.
	if (title.getLevel() != CK3::LEVEL::KINGDOM && title.getLevel() != CK3::LEVEL::EMPIRE)
		return std::nullopt;
	if (!title.getLandedTitle() || !title.getLandedTitle()->canBeNamedAfterDynasty())
		return std::nullopt;
	const auto& holder = title.getHolder();
	if (!holder || !holder->getHouse() || !holder->getHouse()->getDynasty() || !holder->getHouse()->getDynasty()->isGoodForRealmName())
		return std::nullopt;

	// The realm takes the dynasty's name, which is its first house's: the Ghaznavids, not the Vemulavada Ghaznavids.
	auto house = holder->getHouse();
	const auto dynastyID = house->getDynasty()->getID();
	for (const auto& candidate: houses | std::views::values)
		if (candidate && candidate->getDynasty() && candidate->getDynasty()->getID() == dynastyID)
		{
			house = candidate;
			break;
		}
	const auto& houseNames = house->getLocalizedNames();
	if (houseNames.empty())
		return std::nullopt;
	// A typed name full of CK3's link markup is no name for a realm.
	for (const auto& name: houseNames | std::views::values)
		if (name.empty() || name.find_first_of(":$[]!") != std::string::npos)
			return std::nullopt;

	// The Ottomans of the Ottoman realm: English names the realm in the plural; other languages keep the house's name.
	auto names = houseNames;
	if (const auto& englishItr = names.find("english"); englishItr != names.end() && !englishItr->second.ends_with('s'))
		englishItr->second += "s";
	return std::make_pair(names, houseNames);
}

void EU5::CountryManager::applyTemplates(const mappers::CountryTemplateMapper& templateMapper,
	 const std::map<std::string, std::string>& religionGroups,
	 const RegionManager& regionManager,
	 const DefaultMapParser& defaultMapParser)
{
	auto templated = 0;
	std::vector<std::string> untemplated;
	for (const auto& [tag, country]: countries)
	{
		if (country->isVanilla() || country->getLocations().empty()) // Vanilla's keep their own; the landless aren't set up.
			continue;
		auto& details = country->getDetails();
		const auto& profile = getTemplateProfile(*country, religionGroups, regionManager, defaultMapParser);
		if (const auto& countryTemplate = templateMapper.getTemplate(profile))
		{
			details.includes = {*countryTemplate};
			++templated;
			continue;
		}
		untemplated.emplace_back(tag);
		Log(LogLevel::Debug) << tag << " (" << profile.government << ", " << profile.religion << ", " << details.capital << ") fits no country template.";
	}
	Log(LogLevel::Info) << "<> " << templated << " countries take a vanilla setup template.";
	if (!untemplated.empty())
		Log(LogLevel::Warning)
			 << untemplated.size()
			 << " countries fit no link of country_template_map.txt and go without laws, parliament and societal values. The debug log names them.";
}

mappers::CountryProfile EU5::CountryManager::getTemplateProfile(const Country& country,
	 const std::map<std::string, std::string>& religionGroups,
	 const RegionManager& regionManager,
	 const DefaultMapParser& defaultMapParser)
{
	const auto& details = country.getDetails();
	mappers::CountryProfile profile;
	profile.government = details.governmentType;
	profile.religion = details.religion;
	if (const auto& groupItr = religionGroups.find(details.religion); groupItr != religionGroups.end())
		profile.religionGroup = groupItr->second;
	if (!details.capital.empty())
		profile.geography = LocationManager::getGeography(details.capital, regionManager);
	profile.coastal = std::ranges::any_of(country.getLocations(), [&defaultMapParser](const std::string& location) {
		return defaultMapParser.isCoastal(location);
	});
	return profile;
}

void EU5::CountryManager::applyDynasticNames(const std::map<long long, std::shared_ptr<CK3::House>>& houses)
{
	auto renamed = 0;
	for (const auto& [tag, country]: countries)
	{
		const auto& title = country->getSourceTitle();
		if (!title)
			continue;
		const auto& dynasticNames = getDynasticNames(*title, country->getDetails().governmentType, houses);
		if (!dynasticNames)
			continue;
		Log(LogLevel::Debug) << tag << " (" << title->getName() << ") goes by its dynasty: " << dynasticNames->first.begin()->second;
		country->getDetails().names = dynasticNames->first;
		country->getDetails().adjectives = dynasticNames->second;
		++renamed;
	}
	Log(LogLevel::Info) << "<> " << renamed << " realms go by their dynasty's name.";
}

std::optional<int> EU5::CountryManager::pickStartingGold(const double ck3Gold)
{
	// A CK3 king sits on hundreds to thousands of gold, an emperor on tens of thousands; EU5's rich start with hundreds.
	// A fifth of it, to the nearest ten, within vanilla's own range. Below a hundred either way, EU5's default is as good.
	constexpr double scale = 0.2;
	constexpr int lowest = -500;
	constexpr int highest = 2500;
	constexpr int notable = 100;
	const auto gold = std::clamp(static_cast<int>(std::lround(ck3Gold * scale / 10.0)) * 10, lowest, highest);
	if (std::abs(gold) < notable)
		return std::nullopt;
	return gold;
}

std::optional<int> EU5::CountryManager::pickCentralization(const std::set<std::string>& ck3Laws, const std::optional<int>& templateCentralization)
{
	std::optional<int> authority;
	for (auto level = 0; level <= 3; ++level)
		if (ck3Laws.contains("crown_authority_" + std::to_string(level)) || ck3Laws.contains("tribal_authority_" + std::to_string(level)))
			authority = level;
	if (!authority)
		return std::nullopt;
	constexpr int step = 20;
	return std::clamp(templateCentralization.value_or(0) + (1 - *authority) * step, -100, 100);
}

std::optional<std::string> EU5::CountryManager::pickMarriageLaw(const std::vector<std::string>& ck3Doctrines,
	 const std::string& governmentType,
	 const std::string& religion,
	 const std::string& religionGroup,
	 const std::optional<std::string>& templateLaw)
{
	if (governmentType == "theocracy") // Celibacy, or whatever the template's monarchy says. Not the faith's to decide.
		return std::nullopt;
	if (std::ranges::find(ck3Doctrines, "doctrine_monogamy") != ck3Doctrines.end())
	{
		if (templateLaw && *templateLaw == "monogamous_marriage")
			return std::nullopt;
		return "monogamous_marriage";
	}
	const auto manyWives = std::ranges::any_of(ck3Doctrines, [](const std::string& doctrine) {
		return doctrine == "doctrine_polygamy" || doctrine == "doctrine_concubines";
	});
	// A template that already allows more than one wife (muslim_marriage, polygyny, the dishu system) knows the local flavor.
	if (!manyWives || (templateLaw && *templateLaw != "monogamous_marriage"))
		return std::nullopt;
	if (religionGroup == "muslim")
		return "muslim_marriage";
	if (isPagan(religionGroup) || religion == "hindu")
		return "polygyny";
	return std::nullopt; // EU5 has nothing for a polygamous Christian. Monogamy it is.
}

std::optional<std::string> EU5::CountryManager::pickHeirReligionLaw(const std::string& heirSelection,
	 const HeirSelectionLoader& heirSelectionLoader,
	 const std::optional<std::string>& templateLaw)
{
	if (heirSelection.empty()) // The template's own heir selection, and its own law to go with it.
		return std::nullopt;
	if (heirSelectionLoader.hasSpecialSuccession(heirSelection))
	{
		if (templateLaw && *templateLaw == "heir_special_succession")
			return std::nullopt;
		return "heir_special_succession";
	}
	if (templateLaw && *templateLaw == "heir_special_succession")
		return "heir_same_religion";
	return std::nullopt;
}

void EU5::CountryManager::applyLaws(const SetupTemplateLoader& setupTemplateLoader,
	 const HeirSelectionLoader& heirSelectionLoader,
	 const std::map<std::string, std::string>& religionGroups)
{
	auto centralized = 0;
	auto married = 0;
	auto inherited = 0;
	for (const auto& country: countries | std::views::values)
	{
		const auto& title = country->getSourceTitle();
		if (country->isVanilla() || !title)
			continue;
		auto& details = country->getDetails();
		std::optional<SetupTemplate> setupTemplate;
		if (!details.includes.empty())
			setupTemplate = setupTemplateLoader.getSetupTemplate(details.includes.front());
		const auto templateLaw = [&setupTemplate](const std::string& law) -> std::optional<std::string> {
			if (!setupTemplate)
				return std::nullopt;
			if (const auto& lawItr = setupTemplate->laws.find(law); lawItr != setupTemplate->laws.end())
				return lawItr->second;
			return std::nullopt;
		};

		// Crown and tribal authority are the ruler's realm laws, kept in their landed_data, not on the title.
		auto realmLaws = title->getLaws();
		if (const auto& holder = title->getHolder(); holder && holder->getDomain())
			realmLaws.insert(holder->getDomain()->getLaws().begin(), holder->getDomain()->getLaws().end());
		details.centralization = pickCentralization(realmLaws, setupTemplate ? setupTemplate->centralization : std::nullopt);
		if (details.centralization)
			++centralized;

		std::vector<std::string> doctrines;
		if (const auto& holder = title->getHolder(); holder && holder->getRite() && holder->getRite()->getFaith())
			doctrines = holder->getRite()->getFaith()->getDoctrines();
		std::string religionGroup;
		if (const auto& groupItr = religionGroups.find(details.religion); groupItr != religionGroups.end())
			religionGroup = groupItr->second;
		if (const auto& marriageLaw = pickMarriageLaw(doctrines, details.governmentType, details.religion, religionGroup, templateLaw("marriage_law")))
		{
			details.laws["marriage_law"] = *marriageLaw;
			++married;
		}

		if (const auto& heirReligionLaw = pickHeirReligionLaw(details.heirSelection, heirSelectionLoader, templateLaw("heir_religion_law")))
		{
			details.laws["heir_religion_law"] = *heirReligionLaw;
			++inherited;
		}
	}
	Log(LogLevel::Info) << "<> " << centralized << " countries centralized per CK3, " << married << " marry as their faith does, " << inherited
							  << " had their heir religion law fit to their heir selection.";
}
