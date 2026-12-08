#include "World.h"
#include "CommonRegexes.h"
#include "GovernmentMapper/GovernmentMapper.h"
#include "IAmHreMapper/IAmHreMapper.h"
#include "Log.h"
#include "ParserHelpers.h"
#include "ShatterEmpiresMapper/ShatterEmpiresMapper.h"
#include "VassalSplitoffMapper/VassalSplitoffMapper.h"
#include "rakaly.h"
#include <fstream>
#include <ranges>

CK3::World::World(const std::shared_ptr<Configuration>& theConfiguration, const commonItems::ConverterVersion& converterVersion)
{
	Log(LogLevel::Info) << "*** Hello CK3, Deus Vult! ***";
	Log(LogLevel::Progress) << "5 %";

	Log(LogLevel::Info) << "-> Verifying CK3 save.";
	verifySave(theConfiguration->getSaveGamePath());
	processSave(theConfiguration->getSaveGamePath());
	Log(LogLevel::Progress) << "7 %";

	// The meta tells us the version and the mods, and we need the mods before we can read CK3's own files.
	registerMetaKeys(theConfiguration, converterVersion);
	auto metaData = std::istringstream(saveGame.metadata);
	metaPreParser.parseStream(metaData);
	Log(LogLevel::Progress) << "10 %";

	Log(LogLevel::Info) << "* Priming Converter Components *";
	loadCK3Files(*theConfiguration);
	Log(LogLevel::Progress) << "15 %";

	Log(LogLevel::Info) << "* Parsing Gamestate *";
	registerKeys();
	auto gameState = std::istringstream(saveGame.gamestate);
	parseStream(gameState);
	clearRegisteredKeywords();
	saveGame.gamestate.clear();
	saveGame.gamestate.shrink_to_fit();
	Log(LogLevel::Progress) << "20 %";

	Log(LogLevel::Info) << "* Gamestate Parsing Complete, Weaving Internals *";
	crosslinkDatabases();
	Log(LogLevel::Progress) << "30 %";

	Log(LogLevel::Info) << "-- Checking For Religions";
	checkForIslam();
	Log(LogLevel::Info) << "-- Flagging HRE Provinces";
	titleManager.flagHREProvinces(getHRETitleName(*theConfiguration));
	Log(LogLevel::Info) << "-- Shattering HRE";
	titleManager.shatterHRE(theConfiguration->configBlock.shatterHRELevel == Configuration::SHATTER_HRE_LEVEL::Duchy);
	Log(LogLevel::Info) << "-- Shattering Empires";
	if (theConfiguration->configBlock.shatterEmpires == Configuration::SHATTER_EMPIRES::None)
		Log(LogLevel::Info) << ">< Empire shattering disabled by configuration.";
	else
	{
		// The file's shatter_empires list counts only for "Custom"; its keep_emperors list always does.
		mappers::ShatterEmpiresMapper shatterEmpiresMapper;
		const auto onlyListed = theConfiguration->configBlock.shatterEmpires == Configuration::SHATTER_EMPIRES::Custom;
		shatterEmpiresMapper.loadMappingRules("configurables/shatter_empires.txt");
		mappers::GovernmentMapper governmentMapper;
		governmentMapper.loadMappingRules("configurables/government_map.txt");
		titleManager.shatterEmpires(onlyListed,
			 theConfiguration->configBlock.shatterLevel == Configuration::SHATTER_LEVEL::Duchy,
			 shatterEmpiresMapper,
			 [&shatterEmpiresMapper, &governmentMapper](const Title& empire) {
				 // Byzantium and China as listed, and every steppe horde: EU5 gives them mechanics of their own, which want an empire.
				 return shatterEmpiresMapper.keepsEmperor(empire.getName()) ||
						  governmentMapper.getEU5GovernmentType(empire.getHolderGovernment(), empire.getName()) == "steppe_horde";
			 });
	}
	Log(LogLevel::Info) << "-- Kowtow to Celestial Empire";
	titleManager.flagCelestialEmpire();
	Log(LogLevel::Info) << "-- Filtering Independent Titles";
	titleManager.filterIndependentTitles();
	Log(LogLevel::Info) << "-- One Realm per Ruler, Personal Unions";
	{
		mappers::GovernmentMapper governmentMapper;
		governmentMapper.loadMappingRules("configurables/government_map.txt");
		titleManager.formPersonalUnions([&governmentMapper](const Title& realm) {
			return governmentMapper.getEU5GovernmentType(realm.getHolderGovernment(), realm.getName()) == "monarchy"; // EU5's unions are between monarchies.
		});
	}
	Log(LogLevel::Info) << "-- Splitting Off Vassals";
	if (theConfiguration->configBlock.splitVassals == Configuration::SPLITVASSALS::No)
		Log(LogLevel::Info) << ">< Splitting vassals disabled by configuration.";
	else if (theConfiguration->configBlock.splitVassals == Configuration::SPLITVASSALS::DukesAndUp)
		titleManager.splitDukesAndUp();
	else if (theConfiguration->configBlock.splitVassals == Configuration::SPLITVASSALS::EveryVassal)
		titleManager.splitEveryVassal();
	else
	{
		mappers::VassalSplitoffMapper vassalSplitoffMapper;
		vassalSplitoffMapper.loadMappingRules("configurables/vassal_splitoff.txt");
		titleManager.splitVassals(vassalSplitoffMapper.getFactor());
	}
	Log(LogLevel::Info) << "-- Rounding Up Some People";
	titleManager.gatherCourtierNames(characterManager);
	Log(LogLevel::Info) << "-- Congregating DeFacto Counties for Independent Titles";
	titleManager.congregateDFCounties();
	Log(LogLevel::Info) << "-- Congregating DeJure Counties for Independent Titles";
	titleManager.congregateDJCounties();
	Log(LogLevel::Info) << "-- Filtering Landless Titles";
	titleManager.filterLandlessTitles();
	Log(LogLevel::Info) << "-- Distributing Electorates";
	titleManager.setElectors();
	if (playerID)
	{
		Log(LogLevel::Info) << "-- Locating Player Title";
		playerTitle = titleManager.locatePlayerTitle(*playerID);
	}

	Log(LogLevel::Info) << "*** Good-bye CK3, rest in peace. ***";
	Log(LogLevel::Progress) << "40 %";
}

void CK3::World::verifySave(const std::filesystem::path& saveGamePath)
{
	std::ifstream saveFile(saveGamePath, std::ios::binary);
	if (!saveFile.is_open())
		throw std::runtime_error("Could not open save! Exiting!");
	char buffer[4] = {};
	saveFile.read(buffer, 3);
	if (buffer[0] != 'S' || buffer[1] != 'A' || buffer[2] != 'V')
		throw std::runtime_error("Savefile of unknown type.");
}

void CK3::World::processSave(const std::filesystem::path& saveGamePath)
{
	std::ifstream saveFile(saveGamePath, std::ios::binary);
	std::stringstream inStream;
	inStream << saveFile.rdbuf();
	saveGame.gamestate = inStream.str();

	const auto save = rakaly::parseCk3(saveGame.gamestate);
	if (const auto& melt = save.meltMeta(); melt)
	{
		Log(LogLevel::Info) << "Meta extracted successfully.";
		melt->writeData(saveGame.metadata);
	}
	else if (save.is_binary())
		Log(LogLevel::Error) << "Binary Save and NO META!";

	if (save.is_binary())
	{
		Log(LogLevel::Info) << "Gamestate is binary, melting.";
		const auto& melt = save.melt();
		if (melt.has_unknown_tokens())
			Log(LogLevel::Error) << "Rakaly reports errors while melting ironman save!";
		melt.writeData(saveGame.gamestate);
	}
	else
	{
		Log(LogLevel::Info) << "Gamestate is textual.";
		const auto& melt = save.melt();
		melt.writeData(saveGame.gamestate);
	}

	// Always dump to disk for easier debug.
	std::ofstream metaDump("metaDump.txt");
	metaDump << saveGame.metadata;
	metaDump.close();
	std::ofstream saveDump("saveDump.txt");
	saveDump << saveGame.gamestate;
	saveDump.close();
}

void CK3::World::registerMetaKeys(const std::shared_ptr<Configuration>& theConfiguration, const commonItems::ConverterVersion& converterVersion)
{
	metaPreParser.registerRegex("SAV.*", [](const std::string& unused, std::istream& theStream) {
	});
	metaPreParser.registerKeyword("meta_data", [this](std::istream& theStream) {
		metaParser.parseStream(theStream);
		saveGame.parsedMeta = true;
	});
	metaPreParser.registerRegex(commonItems::catchallRegex, commonItems::ignoreItem);

	metaParser.registerKeyword("version", [this, converterVersion](std::istream& theStream) {
		const auto versionString = commonItems::getString(theStream);
		CK3Version = GameVersion(versionString);
		Log(LogLevel::Info) << "<> Savegame version: " << versionString;
		if (converterVersion.getMinSource() > *CK3Version)
		{
			Log(LogLevel::Error) << "Converter requires a minimum save from v" << converterVersion.getMinSource().toShortString();
			throw std::runtime_error("Savegame vs converter version mismatch!");
		}
		if (!converterVersion.getMaxSource().isLargerishThan(*CK3Version))
		{
			Log(LogLevel::Error) << "Converter requires a maximum save from v" << converterVersion.getMaxSource().toShortString();
			throw std::runtime_error("Savegame vs converter version mismatch!");
		}
	});
	metaParser.registerKeyword("mods", [this, theConfiguration](std::istream& theStream) {
		Log(LogLevel::Info) << "-> Detecting used mods.";
		Mods incomingMods;
		std::set<std::string> seenMods;
		for (const auto& path: commonItems::getStrings(theStream))
		{
			if (seenMods.contains(path))
				continue;
			incomingMods.emplace_back(Mod("", std::filesystem::u8path(path)));
			seenMods.emplace(path);
		}
		Log(LogLevel::Info) << "<> Savegame claims " << incomingMods.size() << " mods used.";
		commonItems::ModLoader modLoader;
		modLoader.loadMods(theConfiguration->getCK3DocPath(), incomingMods);
		mods = modLoader.getMods();
		Log(LogLevel::Info) << "<> Using " << mods.size() << " of " << incomingMods.size() << " mods:";
		for (const auto& mod: mods)
			Log(LogLevel::Info) << "---> " << mod.name << " at " << mod.path.string();
	});
	metaParser.registerRegex(commonItems::catchallRegex, commonItems::ignoreItem);
}

void CK3::World::loadCK3Files(const Configuration& theConfiguration)
{
	// Mods may replace whole folders (ImperatorToCK3's Rome replaces common/landed_titles); ModFilesystem honors that.
	modFS = commonItems::ModFilesystem(theConfiguration.getCK3Path(), mods);

	Log(LogLevel::Info) << "-> Loading named colors.";
	namedColorLoader.loadNamedColors(modFS);
	Log(LogLevel::Info) << "-> Loading landed titles.";
	landedTitlesLoader.loadLandedTitles(modFS, namedColorLoader.getColorFactory());
	Log(LogLevel::Info) << "-> Loading traits.";
	traitLoader.loadTraits(modFS);
	Log(LogLevel::Info) << "-> Loading house names.";
	houseNameLoader.loadHouseNames(modFS);
	Log(LogLevel::Info) << "-> Loading name lists.";
	nameListLoader.loadNameLists(modFS);
	Log(LogLevel::Info) << "-> Reading Words.";
	localizationLoader.loadLocalizations(modFS);
}

void CK3::World::registerKeys()
{
	const auto& colorFactory = namedColorLoader.getColorFactory();

	registerRegex("SAV.*", [](const std::string& unused, std::istream& theStream) {
	});
	registerKeyword("meta_data", [this](std::istream& theStream) {
		if (saveGame.parsedMeta)
			commonItems::ignoreItem("unused", theStream);
		else
		{
			metaParser.parseStream(theStream);
			saveGame.parsedMeta = true;
		}
	});
	registerKeyword("date", [this](std::istream& theStream) {
		conversionDate = date(commonItems::getString(theStream));
		Log(LogLevel::Info) << "<> Save date: " << conversionDate;
	});
	registerKeyword("bookmark_date", [this](std::istream& theStream) {
		bookmarkDate = date(commonItems::getString(theStream));
	});
	registerKeyword("currently_played_characters", [this](std::istream& theStream) {
		if (const auto& players = commonItems::getLlongs(theStream); !players.empty())
			playerID = players.front();
	});
	registerKeyword("traits_lookup", [this](std::istream& theStream) {
		traitsLookup = commonItems::getStrings(theStream);
	});
	registerKeyword("variables", [this](std::istream& theStream) {
		Log(LogLevel::Info) << "-> Loading variables.";
		variableManager.loadVariables(theStream);
		Log(LogLevel::Info) << "<> Loaded " << variableManager.getVariables().size() << " variables.";
	});
	registerKeyword("landed_titles", [this, &colorFactory](std::istream& theStream) {
		Log(LogLevel::Info) << "-> Loading titles.";
		titleManager.loadTitles(theStream, colorFactory);
	});
	registerKeyword("provinces", [this](std::istream& theStream) {
		Log(LogLevel::Info) << "-> Loading provinces.";
		provinceManager.loadProvinces(theStream);
		Log(LogLevel::Info) << "<> Loaded " << provinceManager.getProvinces().size() << " provinces.";
	});
	registerKeyword("districts", [this](std::istream& theStream) {
		Log(LogLevel::Info) << "-> Loading districts.";
		provinceManager.loadDistricts(theStream);
		Log(LogLevel::Info) << "<> Loaded " << provinceManager.getDistrictCount() << " districts.";
	});
	registerKeyword("buildings", [this](std::istream& theStream) {
		Log(LogLevel::Info) << "-> Loading buildings.";
		provinceManager.loadBuildings(theStream);
		Log(LogLevel::Info) << "<> Loaded " << provinceManager.getBuildingCount() << " buildings.";
	});
	registerKeyword("living", [this](std::istream& theStream) {
		Log(LogLevel::Info) << "-> Loading potentially alive human beings.";
		characterManager.loadCharacters(theStream);
		Log(LogLevel::Info) << "<> Loaded " << characterManager.getCharacters().size() << " human entities.";
	});
	registerKeyword("dead_unprunable", [this](std::istream& theStream) {
		Log(LogLevel::Info) << "-> Loading dead people.";
		characterManager.loadCharacters(theStream);
		Log(LogLevel::Info) << "<> Loaded " << characterManager.getCharacters().size() << " human remains.";
	});
	registerKeyword("dynasties", [this](std::istream& theStream) {
		Log(LogLevel::Info) << "-> Loading dynasties.";
		dynastyManager.loadDynasties(theStream);
		Log(LogLevel::Info) << "<> Loaded " << dynastyManager.getDynasties().size() << " dynasties and " << dynastyManager.getHouses().size() << " houses.";
	});
	registerKeyword("religion", [this](std::istream& theStream) {
		Log(LogLevel::Info) << "-> Loading religions.";
		religionManager.loadReligions(theStream);
		Log(LogLevel::Info) << "<> Loaded " << religionManager.getReligions().size() << " religions.";
	});
	registerKeyword("faiths", [this, &colorFactory](std::istream& theStream) {
		Log(LogLevel::Info) << "-> Loading faiths.";
		religionManager.loadFaiths(theStream, colorFactory);
		Log(LogLevel::Info) << "<> Loaded " << religionManager.getFaiths().size() << " faiths.";
	});
	registerKeyword("rites", [this, &colorFactory](std::istream& theStream) {
		Log(LogLevel::Info) << "-> Loading rites.";
		religionManager.loadRites(theStream, colorFactory);
		Log(LogLevel::Info) << "<> Loaded " << religionManager.getRites().size() << " rites.";
	});
	registerKeyword("coat_of_arms", [this, &colorFactory](std::istream& theStream) {
		Log(LogLevel::Info) << "-> Loading garments of limbs.";
		coatOfArmsManager.loadCoats(theStream, colorFactory);
		Log(LogLevel::Info) << "<> Loaded " << coatOfArmsManager.getCoats().size() << " wearables.";
	});
	registerKeyword("county_manager", [this](std::istream& theStream) {
		Log(LogLevel::Info) << "-> Loading county details.";
		countyManager.loadCounties(theStream);
		Log(LogLevel::Info) << "<> Loaded " << countyManager.getCounties().size() << " county details.";
	});
	registerKeyword("culture_manager", [this, &colorFactory](std::istream& theStream) {
		Log(LogLevel::Info) << "-> Loading cultures.";
		cultureManager.loadCultures(theStream, colorFactory);
		Log(LogLevel::Info) << "<> Loaded " << cultureManager.getCultures().size() << " cultures.";
	});
	registerKeyword("confederation_manager", [this, &colorFactory](std::istream& theStream) {
		Log(LogLevel::Info) << "-> Loading confederations.";
		confederationManager.loadConfederations(theStream, colorFactory);
		Log(LogLevel::Info) << "<> Loaded " << confederationManager.getConfederations().size() << " confederations.";
	});
	registerKeyword("units", [this](std::istream& theStream) {
		Log(LogLevel::Info) << "-> Loading units.";
		militaryManager.loadUnits(theStream);
	});
	registerKeyword("armies", [this](std::istream& theStream) {
		Log(LogLevel::Info) << "-> Loading armies.";
		militaryManager.loadArmies(theStream);
	});
	registerKeyword("wars", [this](std::istream& theStream) {
		Log(LogLevel::Info) << "-> Loading wars.";
		militaryManager.loadWars(theStream);
	});
	registerKeyword("relations", [this](std::istream& theStream) {
		Log(LogLevel::Info) << "-> Loading alliances and truces.";
		militaryManager.loadRelations(theStream);
	});
	registerKeyword("artifacts", [this](std::istream& theStream) {
		Log(LogLevel::Info) << "-> Loading artifacts.";
		artifactManager.loadArtifacts(theStream);
	});
	registerKeyword("opinions", [this](std::istream& theStream) {
		Log(LogLevel::Info) << "-> Loading rivalries and friendships.";
		militaryManager.loadOpinions(theStream);
	});
	registerRegex(commonItems::catchallRegex, commonItems::ignoreItem);
}

void CK3::World::crosslinkDatabases()
{
	Log(LogLevel::Info) << "-> Localizing Cultures.";
	cultureManager.localizeCultures(localizationLoader);
	Log(LogLevel::Info) << "-> Loading Cultures into Cultures.";
	cultureManager.linkParents();
	Log(LogLevel::Info) << "-> Loading Cultures into Counties.";
	countyManager.linkCultures(cultureManager);
	Log(LogLevel::Info) << "-> Loading Cultures into Characters.";
	characterManager.linkCultures(cultureManager);
	Log(LogLevel::Info) << "-> Loading Faiths into Religions.";
	religionManager.linkFaithsIntoReligions();
	Log(LogLevel::Info) << "-> Loading Religions into Faiths.";
	religionManager.linkReligionsIntoFaiths();
	Log(LogLevel::Info) << "-> Loading Faiths into Rites.";
	religionManager.linkFaithsIntoRites();
	Log(LogLevel::Info) << "-> Loading Rites into Faiths.";
	religionManager.linkRitesIntoFaiths();
	Log(LogLevel::Info) << "-> Loading Rites into Counties.";
	countyManager.linkRites(religionManager);
	Log(LogLevel::Info) << "-> Loading Rites into Characters.";
	characterManager.linkRites(religionManager);
	Log(LogLevel::Info) << "-> Loading Titles into Faiths.";
	religionManager.linkReligiousHeads(titleManager);
	Log(LogLevel::Info) << "-> Loading Titles into Coats.";
	coatOfArmsManager.linkParents(titleManager);
	Log(LogLevel::Info) << "-> Loading Coats into Dynasties.";
	dynastyManager.linkCoats(coatOfArmsManager);
	Log(LogLevel::Info) << "-> Loading Coats into Titles.";
	titleManager.linkCoats(coatOfArmsManager);
	Log(LogLevel::Info) << "-> Loading Buildings into Provinces.";
	provinceManager.linkBuildings();
	Log(LogLevel::Info) << "-> Loading Clay into Titles.";
	titleManager.linkLandedTitles(landedTitlesLoader);
	Log(LogLevel::Info) << "-> Loading Provinces into Baronies.";
	titleManager.linkProvinces(provinceManager);
	Log(LogLevel::Info) << "-> Loading County Details into Counties.";
	titleManager.linkCountyDetails(countyManager);
	Log(LogLevel::Info) << "-> Loading Dynasties into Houses.";
	dynastyManager.linkDynasties();
	Log(LogLevel::Info) << "-> Loading Characters into Houses.";
	dynastyManager.linkHeads(characterManager);
	Log(LogLevel::Info) << "-> Localizing Houses.";
	dynastyManager.localizeHouses(localizationLoader, houseNameLoader);
	nameListLoader.localizeNames(localizationLoader);
	Log(LogLevel::Info) << "-> Loading Houses into Characters.";
	characterManager.linkHouses(dynastyManager);
	Log(LogLevel::Info) << "-> Loading Characters into Titles.";
	titleManager.linkCharacters(characterManager);
	Log(LogLevel::Info) << "-> Loading Titles into Characters.";
	characterManager.linkTitles(titleManager);
	Log(LogLevel::Info) << "-> Loading Titles into Titles.";
	titleManager.linkTitles();
	titleManager.linkCapitals();
	Log(LogLevel::Info) << "-> Fixing Titles Pointing To Wrong Places.";
	titleManager.relinkDeFactoVassals();
	Log(LogLevel::Info) << "-> Localizing Titles.";
	titleManager.localizeTitles(localizationLoader);
	Log(LogLevel::Info) << "-> Loading Characters into Characters.";
	characterManager.linkCharacters();
	Log(LogLevel::Info) << "-> Loading Traits into Characters.";
	characterManager.linkTraits(traitsLookup, traitLoader);
	Log(LogLevel::Info) << "-> Localizing Characters.";
	characterManager.localizeNames(localizationLoader);
	Log(LogLevel::Info) << "-> Loading Characters into Confederations.";
	confederationManager.linkCharacters(characterManager);
	Log(LogLevel::Info) << "-> Loading Houses into Confederations.";
	confederationManager.linkHouses(dynastyManager);
	Log(LogLevel::Info) << "-> Loading Coats into Confederations.";
	confederationManager.linkCoats(coatOfArmsManager);
}

void CK3::World::checkForIslam()
{
	// Whether Islam is around at all matters to the EU5 side; we look at what counties actually believe.
	for (const auto& county: countyManager.getCounties() | std::views::values)
	{
		if (!county->getRite())
			continue;
		if (const auto& religion = county->getRite()->getReligion(); religion && religion->getName() == "islam_religion")
		{
			islamExists = true;
			Log(LogLevel::Info) << "<> Islam exists.";
			return;
		}
	}
	Log(LogLevel::Info) << ">< Islam does not exist.";
}

std::optional<std::string> CK3::World::getHRETitleName(const Configuration& theConfiguration) const
{
	switch (theConfiguration.configBlock.iAmHRE)
	{
		case Configuration::I_AM_HRE::HRE:
			return "e_hre";
		case Configuration::I_AM_HRE::Byzantium:
			return "e_byzantium";
		case Configuration::I_AM_HRE::Rome:
			// CK3 1.21 has h_roman_empire. Older or modded setups may still have e_roman_empire.
			if (!titleManager.getTitle("h_roman_empire") && titleManager.getTitle("e_roman_empire"))
				return "e_roman_empire";
			return "h_roman_empire";
		case Configuration::I_AM_HRE::Custom: {
			mappers::IAmHreMapper iAmHreMapper;
			iAmHreMapper.loadMappingRules("configurables/i_am_hre.txt");
			return iAmHreMapper.getHRE();
		}
		case Configuration::I_AM_HRE::None:
			return std::nullopt;
	}
	return std::nullopt;
}
