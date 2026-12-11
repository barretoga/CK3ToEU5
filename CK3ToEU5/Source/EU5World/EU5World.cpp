#include "EU5World.h"
#include "Log.h"
#include <algorithm>
#include <ranges>

EU5::World::World(const Configuration& configuration, const CK3::World& sourceWorld)
{
	Log(LogLevel::Info) << "*** Hello EU5, let's get painting. ***";
	Log(LogLevel::Progress) << "45 %";

	loadEU5Installation(configuration);
	loadMappers(sourceWorld, configuration.configBlock.cultures);
	setStartDate(configuration, sourceWorld);
	Log(LogLevel::Progress) << "55 %";

	// Here CK3's realms become countries, its baronies locations. What they take, vanilla loses.
	convertCK3World(sourceWorld, configuration.configBlock);
	const auto& convertedLocations = locationManager.getLocationNames();
	const auto& reservedTags = countryManager.getTags();
	Log(LogLevel::Progress) << "70 %";

	inheritVanillaRemnants(reservedTags); // Before discovery: an heir knows what it inherits.
	assignDiscovery(convertedLocations, configuration.configBlock.discoveredBy);
	importVanillaWorld(convertedLocations, reservedTags);
	currentAge = ageLoader.getAgeForDate(startDate);
	Log(LogLevel::Info) << "<> The world starts on " << startDate << ", in " << currentAge << ".";
	Log(LogLevel::Progress) << "75 %";

	Log(LogLevel::Info) << "*** Goodbye, EU5, and enjoy the ages to come. ***";
	Log(LogLevel::Progress) << "76 %";
}

void EU5::World::loadEU5Installation(const Configuration& configuration)
{
	Log(LogLevel::Info) << "-> Loading EU5 installation.";
	eu5FS = commonItems::ModFilesystem(configuration.getEU5Path(), {});

	regionManager.loadRegions(eu5FS);
	defaultMapParser.loadDefaultMap(eu5FS);
	namedColorLoader.loadNamedColors(eu5FS);
	cultureLoader.loadCultures(eu5FS, namedColorLoader.getColorFactory());
	cultureLoader.loadNativeCultures(eu5FS);
	religionLoader.loadReligions(eu5FS, namedColorLoader.getColorFactory());
	countrySetupLoader.loadCountrySetups(eu5FS, namedColorLoader.getColorFactory());
	localizationLoader.loadLocalizations(eu5FS);
	ageLoader.loadAges(eu5FS);
	buildingTypeLoader.loadBuildingTypes(eu5FS);
	locationTemplateLoader.loadLocationTemplates(eu5FS);
	setupTemplateLoader.loadSetupTemplates(eu5FS);
	heirSelectionLoader.loadHeirSelections(eu5FS);
	vanillaSetup.loadVanillaSetup(eu5FS);
	developmentManager.loadVanillaFormula(vanillaSetup.getDevelopment());
	discoveryManager.loadVanillaDiscovery(vanillaSetup.getCountries()); // before CK3 cuts into them
}

void EU5::World::importVanillaWorld(const std::set<std::string>& convertedLocations, const std::set<std::string>& reservedTags)
{
	// Whatever CK3 didn't reach stays as Paradox made it.
	const auto& keptTags = vanillaSetup.filterSetup(convertedLocations, reservedTags);
	for (const auto& [tag, vanillaCountry]: vanillaSetup.getCountries())
	{
		if (!keptTags.contains(tag) || countries.contains(tag))
			continue;
		const auto country = std::make_shared<Country>(tag);
		country->setVanillaCountry(vanillaCountry);
		country->setLocations(vanillaCountry.getLocations());
		countries.emplace(tag, country);
	}
	Log(LogLevel::Info) << "<> " << keptTags.size() << " vanilla countries stand outside CK3's map.";
}

void EU5::World::inheritVanillaRemnants(const std::set<std::string>& reservedTags)
{
	Log(LogLevel::Info) << "-> Handing out what vanilla's countries held beyond CK3's map.";
	std::map<std::string, std::string> convertedOwners; // location -> tag
	for (const auto& [tag, country]: countries)
		for (const auto& location: country->getLocations())
			convertedOwners.emplace(location, tag);
	for (const auto& [heir, locations]: vanillaSetup.inheritRemnants(convertedOwners, reservedTags))
		if (const auto& countryItr = countries.find(heir); countryItr != countries.end())
			for (const auto& location: locations)
				countryItr->second->addLocation(location);
}

void EU5::World::assignDiscovery(const std::set<std::string>& convertedLocations, const Configuration::DISCOVEREDBY discoveredBy)
{
	Log(LogLevel::Info) << "-> Sharing out what the world knew.";
	discoveryManager.loadCK3Map(convertedLocations, regionManager);
	for (const auto& country: countries | std::views::values)
	{
		if (country->isVanilla())
			continue; // They know what they always knew.
		country->getDetails().discovery = discoveryManager.getDiscovery(country->getLocations(), country->getDetails().capital, discoveredBy);
	}
	Log(LogLevel::Info) << "<> CK3's map spans " << discoveryManager.getCK3Regions().size() << " EU5 regions.";
}

void EU5::World::loadMappers(const CK3::World& sourceWorld, const Configuration::CULTURES cultures)
{
	Log(LogLevel::Info) << "-> Loading the mappings.";
	provinceMapper.loadProvinceMappings(mappers::ProvinceMapper::getMappingsFileForMods("configurables", sourceWorld.getMods()));
	titleTagMapper.loadMappingRules("configurables/tag_mappings.txt");
	countryRankMapper.loadMappingRules("configurables/country_rank_map.txt");
	governmentMapper.loadMappingRules("configurables/government_map.txt");
	successionMapper.loadMappingRules("configurables/succession_map.txt");
	mappers::CultureMapper cultureMapper;
	// Vanilla cultures still need a map for the rulers and their courts; they are CK3 people.
	cultureMapper.loadMappingRules(cultures == Configuration::CULTURES::Regional ? "configurables/culture_map_regional.txt" : "configurables/culture_map.txt");
	mappers::ReligionMapper religionMapper;
	religionMapper.loadMappingRules("configurables/religion_map.txt");
	mappers::LanguageMapper languageMapper;
	languageMapper.loadMappingRules("configurables/language_map.txt");
	mappers::HeritageMapper heritageMapper;
	heritageMapper.loadMappingRules("configurables/cultureGroups_map.txt");
	cultureManager.loadMappers(cultureMapper, religionMapper, languageMapper, heritageMapper);
	cultureManager.loadEU5Cultures(cultureLoader);
	mappers::ReligionGroupMapper religionGroupMapper;
	religionGroupMapper.loadMappingRules("configurables/religion_group_map.txt");
	cultureManager.loadEU5Religions(religionLoader, religionGroupMapper);
	cultureManager.loadNameLists(sourceWorld.getNameListLoader());
	locationRankMapper.loadMappingRules("configurables/location_rank_map.txt");
	buildingMapper.loadMappingRules("configurables/building_map.txt");
	devWeightsMapper.loadMappingRules("configurables/dev_weights.txt");
	traitMapper.loadMappingRules("configurables/trait_map.txt");

	// New tags must not be anything EU5 already knows.
	const auto& eu5Tags = countrySetupLoader.getCountrySetups() | std::views::keys;
	titleTagMapper.registerReservedTags({eu5Tags.begin(), eu5Tags.end()});
	// And a realm called what an EU5 country is called becomes that country.
	std::map<std::string, std::string> tagsByName;
	for (const auto& tag: eu5Tags)
		if (const auto& name = localizationLoader.getTextForKey(tag, "english"); name && !name->empty() && name->find_first_of("$[") == std::string::npos)
			tagsByName.emplace(*name, tag);
	titleTagMapper.registerTagNames(tagsByName);
}

void EU5::World::setStartDate(const Configuration& configuration, const CK3::World& sourceWorld)
{
	switch (configuration.configBlock.startDate)
	{
		case Configuration::STARTDATE::EU:
			startDate = mappers::StartDateMapper::EU5_START_DATE;
			break;
		case Configuration::STARTDATE::CK:
			startDate = sourceWorld.getConversionDate();
			if (startDate < mappers::StartDateMapper::EU5_START_DATE || startDate > mappers::StartDateMapper::EU5_END_DATE)
			{
				Log(LogLevel::Warning) << "The save's date, " << startDate << ", is outside EU5's ages. Starting on " << mappers::StartDateMapper::EU5_START_DATE
											  << " instead.";
				startDate = mappers::StartDateMapper::EU5_START_DATE;
			}
			break;
		case Configuration::STARTDATE::Manual: {
			mappers::StartDateMapper startDateMapper;
			startDateMapper.loadMappingRules("configurables/start_date.txt");
			startDate = startDateMapper.getStartDate();
			break;
		}
	}
}

void EU5::World::convertCK3World(const CK3::World& sourceWorld, const Configuration::ConfigBlock& config)
{
	{
		// Tags first, but knowing who will hold land and where: a dry run of the location vote.
		const auto surveyLand = [this](const std::map<std::string, std::shared_ptr<Country>>& provisionalCountries) {
			Log(LogLevel::Info) << "-> Surveying who will hold land, before tags go out.";
			LocationManager survey;
			survey.assignLocations(provisionalCountries, provinceMapper, regionManager, defaultMapParser);
		};
		std::vector<VanillaHeirCandidate> vanillaCountries;
		for (const auto& [tag, vanillaCountry]: vanillaSetup.getCountries())
			vanillaCountries.emplace_back(CountryManager::describeVanillaCountry(tag, vanillaCountry));
		const auto governmentOf = [this](const CK3::Title& title) {
			return governmentMapper.getEU5GovernmentType(title.getHolderGovernment(), title.getName()).value_or("");
		};
		countryManager.importCK3Realms(sourceWorld.getIndependentTitles(), titleTagMapper, provinceMapper, surveyLand, vanillaCountries, governmentOf);
	}
	locationManager.assignLocations(countryManager.getCountries(), provinceMapper, regionManager, defaultMapParser);
	countryManager.dropLandless();
	locationManager.importPops(vanillaSetup.getPops(), cultureManager, regionManager, config.cultures == Configuration::CULTURES::Vanilla);
	countryManager.convertCountries(locationManager, countryRankMapper, governmentMapper, successionMapper, cultureManager, regionManager);
	{
		mappers::CountryTemplateMapper templateMapper;
		templateMapper.loadMappingRules("configurables/country_template_map.txt");
		std::map<std::string, std::string> religionGroups;
		for (const auto& [name, religion]: religionLoader.getAllReligions())
			religionGroups.emplace(name, religion.group);
		for (const auto& religion: cultureManager.getNewReligions())
			religionGroups.emplace(religion.key, religion.group);
		countryManager.applyTemplates(templateMapper, religionGroups, regionManager, defaultMapParser);
		countryManager.applyLaws(setupTemplateLoader, heirSelectionLoader, religionGroups);
	}
	{
		std::map<std::string, std::string> vanillaReligions;
		for (const auto& [tag, definition]: countrySetupLoader.getCountrySetups())
			if (!definition.getReligion().empty())
				vanillaReligions.emplace(tag, definition.getReligion());
		countryManager.assignReligiousSchools(vanillaSetup.getCountries(), vanillaReligions);
	}
	if (config.dejure == Configuration::DEJURE::Enabled)
		locationManager.assignDeJureCores(countryManager.getCountries());
	else
		Log(LogLevel::Info) << "<> No cores on de jure land, per configuration.";
	if (config.dynasticNames == Configuration::DYNASTICNAMES::Enabled)
		countryManager.applyDynasticNames(sourceWorld.getDynastyManager().getHouses());
	locationManager.importTowns(vanillaSetup.getLocationSetups(), locationRankMapper, countryManager.getCapitals());
	locationManager.importBuildings(buildingMapper, buildingTypeLoader, locationTemplateLoader, defaultMapParser);
	locationManager.fillEmptyTowns(vanillaSetup.getLocationSetups(), regionManager, defaultMapParser);
	if (config.development == Configuration::DEVELOPMENT::Import)
		locationManager.importDevelopment(devWeightsMapper, developmentManager, regionManager);
	else
		Log(LogLevel::Info) << "<> Development stays as EU5 has it, per configuration.";
	characterManager
		 .importRulers(countryManager.getCountries(), cultureManager, traitMapper, regionManager, localizationLoader, sourceWorld.getConversionDate(), startDate);
	characterManager.importFamilies(countryManager.getCountries(),
		 sourceWorld.getCharacterManager(),
		 cultureManager,
		 traitMapper,
		 regionManager,
		 localizationLoader,
		 sourceWorld.getConversionDate(),
		 startDate);

	coatOfArmsManager.importCoats(countryManager.getCountries(), sourceWorld.getModFS(), eu5FS);
	religionIcons = cultureManager.getReligionIcons(sourceWorld.getModFS(), eu5FS);
	Log(LogLevel::Info) << "<> " << cultureManager.getNewReligions().size() << " CK3 faiths became EU5 religions of their own.";

	countries = countryManager.getCountries();
	locations = locationManager.getLocations();
	for (const auto& [key, texts]: countryManager.getLocalizations())
		localizations[key] = texts;
	for (const auto& [key, texts]: characterManager.getLocalizations())
		localizations[key] = texts;
	for (const auto& [key, texts]: cultureManager.getLocalizations())
		localizations[key] = texts;
	{
		mappers::ArtMapper artMapper;
		artMapper.loadMappingRules("configurables/art_map.txt");
		ArtManager artManager;
		artManager.importArtifacts(countryManager.getCountries(), sourceWorld.getArtifactManager(), artMapper, sourceWorld.getConversionDate(), startDate);
		worksOfArt = artManager.getWorksOfArt();
		for (const auto& [key, texts]: artManager.getLocalizations())
			localizations[key] = texts;
	}
	diplomacyManager.importSubjects(countryManager.getCountries(), startDate, [this](const Country& overlord) {
		// Indian cultures get the samanta advance, and EU5 lets no country with it hold vassals: theirs are samantas.
		const auto& culture = overlord.getDetails().culture;
		if (culture.empty())
			return false;
		if (const auto& groups = cultureLoader.getCultureGroups(culture); groups)
			return std::ranges::find(*groups, "indian_group") != groups->end();
		for (const auto& newCulture: cultureManager.getNewCultures())
			if (newCulture.key == culture)
				return std::ranges::find(newCulture.cultureGroups, "indian_group") != newCulture.cultureGroups.end();
		return false;
	});
	diplomacyManager.importHRE(sourceWorld.getHRETitle(), countryManager.getCountries());
	diplomacyManager.importCatholicChurch(countryManager.getCountries());
	diplomacyManager.importGuelphsAndGhibellines(countryManager.getCountries(), [this](const Country& country) {
		// guelphs_io and ghibellines_io's can_join_trigger: capital in Italy, a Christian religion.
		const auto& details = country.getDetails();
		if (details.capital.empty() || !regionManager.locationIsInRegion(details.capital, "italy_region"))
			return false;
		if (const auto& religion = religionLoader.getAllReligions().find(details.religion); religion != religionLoader.getAllReligions().end())
			return religion->second.group == "christian";
		return std::ranges::any_of(cultureManager.getNewReligions(), [&details](const NewReligion& religion) {
			return religion.key == details.religion && religion.group == "christian";
		});
	});
	switch (config.celestial)
	{
		case Configuration::CELESTIAL::Beijing:
			diplomacyManager.importMiddleKingdom(sourceWorld.getCelestialTitle(), countryManager.getCountries(), "dadu");
			break;
		case Configuration::CELESTIAL::Nanjing:
			diplomacyManager.importMiddleKingdom(sourceWorld.getCelestialTitle(), countryManager.getCountries(), "shangyuan");
			break;
		case Configuration::CELESTIAL::Canton:
			diplomacyManager.importMiddleKingdom(sourceWorld.getCelestialTitle(), countryManager.getCountries(), "guangzhou");
			break;
		case Configuration::CELESTIAL::Destroy: // As the option asks: without a CK3 emperor, nobody.
			diplomacyManager.importMiddleKingdom(sourceWorld.getCelestialTitle(), countryManager.getCountries());
			break;
	}
	if (config.tribalConfederations == Configuration::TRIBALCONFEDERATIONS::Keep)
		diplomacyManager.importTribalConfederations(sourceWorld.getConfederationManager(), countryManager.getCountries(), startDate);
	diplomacyManager.importWars(countryManager.getCountries(),
		 sourceWorld.getMilitaryManager(),
		 locationManager.getSourceCounties(),
		 sourceWorld.getConversionDate(),
		 startDate);
	diplomacyManager.importAlliances(countryManager.getCountries(), sourceWorld.getMilitaryManager());
	diplomacyManager.importTruces(countryManager.getCountries(), sourceWorld.getMilitaryManager(), sourceWorld.getConversionDate(), startDate);
	agreements = diplomacyManager.getAgreements();
	internationalOrganizations = diplomacyManager.getInternationalOrganizations();
	wars = diplomacyManager.getWars();
	{
		mappers::RelationMapper relationMapper;
		relationMapper.loadMappingRules("configurables/relation_map.txt");
		diplomacyManager.importRelations(countryManager.getCountries(), sourceWorld.getMilitaryManager(), relationMapper);
	}
	truces = diplomacyManager.getTruces();
	opinions = diplomacyManager.getOpinions();
	rivalries = diplomacyManager.getRivalries();
	armyManager.importArmies(countryManager.getCountries(), sourceWorld.getMilitaryManager());
	characters = characterManager.getCharacters();
	dynasties = characterManager.getDynasties();

	if (const auto& playerTitle = sourceWorld.getPlayerTitle())
		if (const auto& tag = titleTagMapper.getRegisteredTitleTags().find(*playerTitle);
			 tag != titleTagMapper.getRegisteredTitleTags().end() && countries.contains(tag->second))
		{
			playerTag = tag->second;
			Log(LogLevel::Info) << "<> The player's " << *playerTitle << " is " << playerTag << ".";
		}
}
