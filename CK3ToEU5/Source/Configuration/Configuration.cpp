#include "Configuration.h"
#include "CommonFunctions.h"
#include "CommonRegexes.h"
#include "ConverterVersion.h"
#include "GameVersion.h"
#include "Log.h"
#include "OSCompatibilityLayer.h"
#include "ParserHelpers.h"
#include <istream>
#include <stdexcept>
#include <string>

Configuration::Configuration(const commonItems::ConverterVersion& converterVersion)
{
	Log(LogLevel::Info) << "Reading configuration file";
	registerKeys();
	parseFile("configuration.txt");
	clearRegisteredKeywords();
	setOutputName();
	verifyCK3Path();
	verifyCK3Version(converterVersion);
	verifyEU5Path();
	verifyEU5Version(converterVersion);
	Log(LogLevel::Progress) << "3 %";
}

Configuration::Configuration(std::istream& theStream, const commonItems::ConverterVersion& converterVersion)
{
	registerKeys();
	parseStream(theStream);
	clearRegisteredKeywords();
	setOutputName();
	verifyCK3Path();
	verifyCK3Version(converterVersion);
	verifyEU5Path();
	verifyEU5Version(converterVersion);
}

void Configuration::registerKeys()
{
	// ------ config stuff

	registerKeyword("SaveGame", [this](std::istream& theStream) {
		const auto path = commonItems::getString(theStream);
		SaveGamePath = std::filesystem::u8path(path);
		Log(LogLevel::Info) << "CK3 savegame path: " << path;
	});
	registerKeyword("CK3directory", [this](std::istream& theStream) {
		const auto path = commonItems::getString(theStream);
		CK3Path = std::filesystem::u8path(path);
		Log(LogLevel::Info) << "CK3 path: " << path;
	});
	registerKeyword("CK3DocDirectory", [this](std::istream& theStream) {
		const auto path = commonItems::getString(theStream);
		CK3DocPath = std::filesystem::u8path(path);
		Log(LogLevel::Info) << "CK3 documents path: " << path;
	});
	registerKeyword("EU5directory", [this](std::istream& theStream) {
		const auto path = commonItems::getString(theStream);
		EU5Path = std::filesystem::u8path(path);
		Log(LogLevel::Info) << "EU5 path: " << path;
	});
	registerKeyword("EU5DocDirectory", [this](std::istream& theStream) {
		const auto path = commonItems::getString(theStream);
		EU5DocPath = std::filesystem::u8path(path);
		Log(LogLevel::Info) << "EU5 documents path: " << path;
	});

	// ------- options

	registerKeyword("start_date", [this](std::istream& theStream) {
		const auto startDateString = commonItems::getString(theStream);
		try
		{
			const auto startDate = std::stoi(startDateString);
			if (startDate >= static_cast<int>(STARTDATE::EU) && startDate <= static_cast<int>(STARTDATE::Manual))
				configBlock.startDate = static_cast<STARTDATE>(startDate);
			else
				Log(LogLevel::Warning) << "Start date option " << startDateString << " is unknown, defaulting to EU5 start date.";
		}
		catch (const std::exception&)
		{
			Log(LogLevel::Warning) << "Start date option " << startDateString << " is garbage, defaulting to EU5 start date.";
		}
		Log(LogLevel::Info) << "Start date: " << static_cast<int>(configBlock.startDate);
	});
	registerKeyword("dejure", [this](std::istream& theStream) {
		const auto dejureString = commonItems::getString(theStream);
		try
		{
			const auto dejure = std::stoi(dejureString);
			if (dejure >= static_cast<int>(DEJURE::Enabled) && dejure <= static_cast<int>(DEJURE::Disabled))
				configBlock.dejure = static_cast<DEJURE>(dejure);
			else
				Log(LogLevel::Warning) << "De jure claims option " << dejureString << " is unknown, defaulting to claims.";
		}
		catch (const std::exception&)
		{
			Log(LogLevel::Warning) << "De jure claims option " << dejureString << " is garbage, defaulting to claims.";
		}
		Log(LogLevel::Info) << "De jure claims: " << static_cast<int>(configBlock.dejure);
	});
	registerKeyword("i_am_hre", [this](std::istream& theStream) {
		const auto iAmHREString = commonItems::getString(theStream);
		try
		{
			const auto iAmHRE = std::stoi(iAmHREString);
			if (iAmHRE >= static_cast<int>(I_AM_HRE::HRE) && iAmHRE <= static_cast<int>(I_AM_HRE::None))
				configBlock.iAmHRE = static_cast<I_AM_HRE>(iAmHRE);
			else
				Log(LogLevel::Warning) << "HRE option " << iAmHREString << " is unknown, defaulting to e_hre.";
		}
		catch (const std::exception&)
		{
			Log(LogLevel::Warning) << "HRE option " << iAmHREString << " is garbage, defaulting to e_hre.";
		}
		Log(LogLevel::Info) << "HRE: " << static_cast<int>(configBlock.iAmHRE);
	});
	registerKeyword("shatter_hre_level", [this](std::istream& theStream) {
		const auto shatterHRELevelString = commonItems::getString(theStream);
		try
		{
			const auto shatterHRELevel = std::stoi(shatterHRELevelString);
			if (shatterHRELevel >= static_cast<int>(SHATTER_HRE_LEVEL::Duchy) && shatterHRELevel <= static_cast<int>(SHATTER_HRE_LEVEL::Kingdom))
				configBlock.shatterHRELevel = static_cast<SHATTER_HRE_LEVEL>(shatterHRELevel);
			else
				Log(LogLevel::Warning) << "Shatter HRE level option " << shatterHRELevelString << " is unknown, defaulting to duchies.";
		}
		catch (const std::exception&)
		{
			Log(LogLevel::Warning) << "Shatter HRE level option " << shatterHRELevelString << " is garbage, defaulting to duchies.";
		}
		Log(LogLevel::Info) << "Shatter HRE level: " << static_cast<int>(configBlock.shatterHRELevel);
	});
	registerKeyword("shatter_empires", [this](std::istream& theStream) {
		const auto shatterEmpiresString = commonItems::getString(theStream);
		try
		{
			const auto shatterEmpires = std::stoi(shatterEmpiresString);
			if (shatterEmpires >= static_cast<int>(SHATTER_EMPIRES::None) && shatterEmpires <= static_cast<int>(SHATTER_EMPIRES::Custom))
				configBlock.shatterEmpires = static_cast<SHATTER_EMPIRES>(shatterEmpires);
			else
				Log(LogLevel::Warning) << "Shatter empires option " << shatterEmpiresString << " is unknown, defaulting to none.";
		}
		catch (const std::exception&)
		{
			Log(LogLevel::Warning) << "Shatter empires option " << shatterEmpiresString << " is garbage, defaulting to none.";
		}
		Log(LogLevel::Info) << "Shatter empires: " << static_cast<int>(configBlock.shatterEmpires);
	});
	registerKeyword("shatter_level", [this](std::istream& theStream) {
		const auto shatterLevelString = commonItems::getString(theStream);
		try
		{
			const auto shatterLevel = std::stoi(shatterLevelString);
			if (shatterLevel >= static_cast<int>(SHATTER_LEVEL::Duchy) && shatterLevel <= static_cast<int>(SHATTER_LEVEL::Kingdom))
				configBlock.shatterLevel = static_cast<SHATTER_LEVEL>(shatterLevel);
			else
				Log(LogLevel::Warning) << "Shatter level option " << shatterLevelString << " is unknown, defaulting to duchies.";
		}
		catch (const std::exception&)
		{
			Log(LogLevel::Warning) << "Shatter level option " << shatterLevelString << " is garbage, defaulting to duchies.";
		}
		Log(LogLevel::Info) << "Shatter level: " << static_cast<int>(configBlock.shatterLevel);
	});
	registerKeyword("celestial_emperor", [this](std::istream& theStream) {
		const auto celestialString = commonItems::getString(theStream);
		try
		{
			const auto celestial = std::stoi(celestialString);
			if (celestial >= static_cast<int>(CELESTIAL::Beijing) && celestial <= static_cast<int>(CELESTIAL::Destroy))
				configBlock.celestial = static_cast<CELESTIAL>(celestial);
			else
				Log(LogLevel::Warning) << "Celestial emperor option " << celestialString << " is unknown, defaulting to Beijing.";
		}
		catch (const std::exception&)
		{
			Log(LogLevel::Warning) << "Celestial emperor option " << celestialString << " is garbage, defaulting to Beijing.";
		}
		Log(LogLevel::Info) << "Celestial emperor: " << static_cast<int>(configBlock.celestial);
	});
	registerKeyword("split_vassals", [this](std::istream& theStream) {
		const auto splitVassalsString = commonItems::getString(theStream);
		try
		{
			const auto splitVassals = std::stoi(splitVassalsString);
			if (splitVassals >= static_cast<int>(SPLITVASSALS::Mapper) && splitVassals <= static_cast<int>(SPLITVASSALS::EveryVassal))
				configBlock.splitVassals = static_cast<SPLITVASSALS>(splitVassals);
			else
				Log(LogLevel::Warning) << "Split vassals option " << splitVassalsString << " is unknown, defaulting to splitting.";
		}
		catch (const std::exception&)
		{
			Log(LogLevel::Warning) << "Split vassals option " << splitVassalsString << " is garbage, defaulting to splitting.";
		}
		Log(LogLevel::Info) << "Split vassals: " << static_cast<int>(configBlock.splitVassals);
	});
	registerKeyword("development", [this](std::istream& theStream) {
		const auto developmentString = commonItems::getString(theStream);
		try
		{
			const auto development = std::stoi(developmentString);
			if (development >= static_cast<int>(DEVELOPMENT::Import) && development <= static_cast<int>(DEVELOPMENT::Vanilla))
				configBlock.development = static_cast<DEVELOPMENT>(development);
			else
				Log(LogLevel::Warning) << "Development option " << developmentString << " is unknown, defaulting to import.";
		}
		catch (const std::exception&)
		{
			Log(LogLevel::Warning) << "Development option " << developmentString << " is garbage, defaulting to import.";
		}
		Log(LogLevel::Info) << "Development: " << static_cast<int>(configBlock.development);
	});
	registerKeyword("dynasticNames", [this](std::istream& theStream) {
		const auto dynasticNamesString = commonItems::getString(theStream);
		try
		{
			const auto dynasticNames = std::stoi(dynasticNamesString);
			if (dynasticNames >= static_cast<int>(DYNASTICNAMES::Enabled) && dynasticNames <= static_cast<int>(DYNASTICNAMES::Disabled))
				configBlock.dynasticNames = static_cast<DYNASTICNAMES>(dynasticNames);
			else
				Log(LogLevel::Warning) << "Dynastic names option " << dynasticNamesString << " is unknown, defaulting to enabled.";
		}
		catch (const std::exception&)
		{
			Log(LogLevel::Warning) << "Dynastic names option " << dynasticNamesString << " is garbage, defaulting to enabled.";
		}
		Log(LogLevel::Info) << "Dynastic names: " << static_cast<int>(configBlock.dynasticNames);
	});
	registerKeyword("discoveredBy", [this](std::istream& theStream) {
		const auto discoveredByString = commonItems::getString(theStream);
		try
		{
			const auto discoveredBy = std::stoi(discoveredByString);
			if (discoveredBy >= static_cast<int>(DISCOVEREDBY::Vanilla) && discoveredBy <= static_cast<int>(DISCOVEREDBY::Dynamic))
				configBlock.discoveredBy = static_cast<DISCOVEREDBY>(discoveredBy);
			else
				Log(LogLevel::Warning) << "Discovered by option " << discoveredByString << " is unknown, defaulting to vanilla.";
		}
		catch (const std::exception&)
		{
			Log(LogLevel::Warning) << "Discovered by option " << discoveredByString << " is garbage, defaulting to vanilla.";
		}
		Log(LogLevel::Info) << "Discovered by: " << static_cast<int>(configBlock.discoveredBy);
	});
	registerKeyword("tribalConfederations", [this](std::istream& theStream) {
		const auto tribalConfederationsString = commonItems::getString(theStream);
		try
		{
			const auto tribalConfederations = std::stoi(tribalConfederationsString);
			if (tribalConfederations >= static_cast<int>(TRIBALCONFEDERATIONS::Keep) && tribalConfederations <= static_cast<int>(TRIBALCONFEDERATIONS::Leave))
				configBlock.tribalConfederations = static_cast<TRIBALCONFEDERATIONS>(tribalConfederations);
			else
				Log(LogLevel::Warning) << "Tribal confederations option " << tribalConfederationsString << " is unknown, defaulting to merging.";
		}
		catch (const std::exception&)
		{
			Log(LogLevel::Warning) << "Tribal confederations option " << tribalConfederationsString << " is garbage, defaulting to merging.";
		}
		Log(LogLevel::Info) << "Tribal confederations: " << static_cast<int>(configBlock.tribalConfederations);
	});
	registerKeyword("cultures", [this](std::istream& theStream) {
		const auto culturesString = commonItems::getString(theStream);
		try
		{
			const auto cultures = std::stoi(culturesString);
			if (cultures >= static_cast<int>(CULTURES::OneToOne) && cultures <= static_cast<int>(CULTURES::Vanilla))
				configBlock.cultures = static_cast<CULTURES>(cultures);
			else
				Log(LogLevel::Warning) << "Cultures option " << culturesString << " is unknown, defaulting to one to one.";
		}
		catch (const std::exception&)
		{
			Log(LogLevel::Warning) << "Cultures option " << culturesString << " is garbage, defaulting to one to one.";
		}
		Log(LogLevel::Info) << "Cultures: " << static_cast<int>(configBlock.cultures);
	});
	registerKeyword("output_name", [this](std::istream& theStream) {
		const auto nameString = commonItems::getString(theStream);
		outputName = std::filesystem::u8path(nameString);
		Log(LogLevel::Info) << "Output Name: " << nameString;
	});
	registerRegex(commonItems::catchallRegex, commonItems::ignoreItem);
}

void Configuration::verifyCK3Path()
{
	if (!commonItems::DoesFolderExist(CK3Path))
		throw std::runtime_error("CK3 path " + CK3Path.string() + " does not exist!");
	if (!commonItems::DoesFileExist(CK3Path / "binaries/ck3.exe") && !commonItems::DoesFileExist(CK3Path / "CK3game") &&
		 !commonItems::DoesFileExist(CK3Path / "binaries/ck3"))
		throw std::runtime_error(CK3Path.string() + " does not contain Crusader Kings 3!");
	if (!commonItems::DoesFileExist(CK3Path / "game/map_data/positions.txt"))
		throw std::runtime_error(CK3Path.string() + " does not appear to be a valid CK3 install!");
	Log(LogLevel::Info) << "\tCK3 install path is " << CK3Path.string();
	CK3Path = CK3Path / "game"; // We're adding "/game/" since all we ever need from now on is in that subdirectory. Mods mirror it.
}

void Configuration::verifyEU5Path()
{
	if (!commonItems::DoesFolderExist(EU5Path))
		throw std::runtime_error("EU5 path " + EU5Path.string() + " does not exist!");
	if (!commonItems::DoesFileExist(EU5Path / "binaries/eu5.exe") && !commonItems::DoesFileExist(EU5Path / "binaries/eu5"))
		throw std::runtime_error(EU5Path.string() + " does not contain Europa Universalis 5!");
	if (!commonItems::DoesFileExist(EU5Path / "game/in_game/map_data/definitions.txt"))
		throw std::runtime_error(EU5Path.string() + " does not appear to be a valid EU5 install!");
	Log(LogLevel::Info) << "\tEU5 install path is " << EU5Path.string();
	EU5Path = EU5Path / "game"; // Same as above, all we need is in the game subdirectory.
}

void Configuration::setOutputName()
{
	if (outputName.empty())
	{
		outputName = SaveGamePath.stem();
	}

	outputName = outputName.filename();
	const auto& u8Name = outputName.u8string();
	auto outputNameString = std::string(u8Name.begin(), u8Name.end());
	outputNameString = replaceCharacter(outputNameString, '-');
	outputNameString = replaceCharacter(outputNameString, ' ');
	outputName = commonItems::normalizeUTF8Path(outputNameString);

	// The output name ends up a folder we delete before writing into. It had better not be a way out of output/.
	if (outputName.empty() || outputName == "." || outputName == "..")
		outputName = "converted";

	Log(LogLevel::Info) << "Using output name " << outputName.string();
}

void Configuration::verifyCK3Version(const commonItems::ConverterVersion& converterVersion)
{
	CK3Version = GameVersion::extractVersionFromLauncher(CK3Path / "../launcher/launcher-settings.json");
	if (!CK3Version)
	{
		Log(LogLevel::Error) << "CK3 version could not be determined, proceeding blind!";
		return;
	}

	Log(LogLevel::Info) << "CK3 version: " << CK3Version->toShortString();

	if (converterVersion.getMinSource() > *CK3Version)
	{
		Log(LogLevel::Error) << "CK3 version is v" << CK3Version->toShortString() << ", converter requires minimum v"
									<< converterVersion.getMinSource().toShortString() << "!";
		throw std::runtime_error("Converter vs CK3 installation mismatch!");
	}
	if (!converterVersion.getMaxSource().isLargerishThan(*CK3Version))
	{
		Log(LogLevel::Error) << "CK3 version is v" << CK3Version->toShortString() << ", converter requires maximum v"
									<< converterVersion.getMaxSource().toShortString() << "!";
		throw std::runtime_error("Converter vs CK3 installation mismatch!");
	}
}

void Configuration::verifyEU5Version(const commonItems::ConverterVersion& converterVersion)
{
	// EU5 installations don't say which version they are. The game does note its version down in the documents folder, in
	// continue_game.json, every time it saves. If the player never saved an EU5 game, we're proceeding blind.
	if (const auto continueGame = EU5DocPath / "continue_game.json"; commonItems::DoesFileExist(continueGame))
		EU5Version = GameVersion::extractVersionByStringFromLauncher("rawGameVersion", continueGame);
	if (!EU5Version)
	{
		Log(LogLevel::Warning) << "EU5 installation doesn't tell its version, proceeding blind!";
		return;
	}

	Log(LogLevel::Info) << "EU5 version: " << EU5Version->toShortString();

	if (converterVersion.getMinTarget() > *EU5Version)
	{
		Log(LogLevel::Error) << "EU5 version is v" << EU5Version->toShortString() << ", converter requires minimum v"
									<< converterVersion.getMinTarget().toShortString() << "!";
		throw std::runtime_error("Converter vs EU5 installation mismatch!");
	}
	if (!converterVersion.getMaxTarget().isLargerishThan(*EU5Version))
	{
		Log(LogLevel::Error) << "EU5 version is v" << EU5Version->toShortString() << ", converter requires maximum v"
									<< converterVersion.getMaxTarget().toShortString() << "!";
		throw std::runtime_error("Converter vs EU5 installation mismatch!");
	}
}
