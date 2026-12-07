#include "Configuration.h"
#include "ConverterVersion.h"
#include "gtest/gtest.h"
#include <gmock/gmock-matchers.h>
#include <sstream>
#include <stdexcept>

TEST(ConfigurationTests, BrokenCK3PathThrowsException)
{
	std::stringstream configurationInput;
	configurationInput << "CK3directory = \"TestFiles/ck3installationBROKE\"\n";
	configurationInput << "EU5directory = \"TestFiles/eu5installation\"\n";
	const commonItems::ConverterVersion converterVersion;

	EXPECT_THROW(const auto configuration = Configuration(configurationInput, converterVersion), std::runtime_error);
}

TEST(ConfigurationTests, BrokenEU5PathThrowsException)
{
	std::stringstream configurationInput;
	configurationInput << "CK3directory = \"TestFiles/ck3installation\"\n";
	configurationInput << "EU5directory = \"TestFiles/eu5installationBROKE\"\n";
	const commonItems::ConverterVersion converterVersion;

	EXPECT_THROW(const auto configuration = Configuration(configurationInput, converterVersion), std::runtime_error);
}

TEST(ConfigurationTests, InstallationPathsCanBeUpdatedRetrieved)
{
	std::stringstream configurationInput;
	configurationInput << "CK3directory = \"TestFiles/ck3installation\"\n"; // updated with "/game/"
	configurationInput << "EU5directory = \"TestFiles/eu5installation\"\n";
	const commonItems::ConverterVersion converterVersion;
	const auto configuration = Configuration(configurationInput, converterVersion);

	EXPECT_EQ("TestFiles/ck3installation/game", configuration.getCK3Path());
	EXPECT_EQ("TestFiles/eu5installation/game", configuration.getEU5Path());
}

TEST(ConfigurationTests, SaveAndDocumentsPathsCanBeRetrieved)
{
	std::stringstream configurationInput;
	configurationInput << "CK3directory = \"TestFiles/ck3installation\"\n";
	configurationInput << "EU5directory = \"TestFiles/eu5installation\"\n";
	configurationInput << "CK3DocDirectory = \"TestFiles/ck3documents\"\n";
	configurationInput << "EU5DocDirectory = \"TestFiles/eu5documents\"\n";
	configurationInput << "SaveGame = \"C:\\autosave.ck3\"\n";
	const commonItems::ConverterVersion converterVersion;
	const auto configuration = Configuration(configurationInput, converterVersion);

	EXPECT_EQ("TestFiles/ck3documents", configuration.getCK3DocPath());
	EXPECT_EQ("TestFiles/eu5documents", configuration.getEU5DocPath());
	EXPECT_EQ("C:\\autosave.ck3", configuration.getSaveGamePath());
}

TEST(ConfigurationTests, SaveGamePathWithCyrillicIsReadAsUTF8)
{
	std::stringstream configurationInput;
	configurationInput << "CK3directory = \"TestFiles/ck3installation\"\n";
	configurationInput << "EU5directory = \"TestFiles/eu5installation\"\n";
	configurationInput << "SaveGame = \"C:\\Users\\\xD0\xA4\xD1\x91\xD0\xB4\xD0\xBE\xD1\x80\\autosave.ck3\"\n"; // Фёдор
	const commonItems::ConverterVersion converterVersion;
	const auto configuration = Configuration(configurationInput, converterVersion);

	EXPECT_EQ(std::filesystem::path(u8"C:\\Users\\\u0424\u0451\u0434\u043E\u0440\\autosave.ck3"), configuration.getSaveGamePath());
}

TEST(ConfigurationTests, OutputNameNormalizesSetsFromSavegameName)
{
	std::stringstream configurationInput;
	configurationInput << "CK3directory = \"TestFiles/ck3installation\"\n";
	configurationInput << "EU5directory = \"TestFiles/eu5installation\"\n";
	configurationInput << "SaveGame = \"C:\\autosave.ck3\"\n";
	const commonItems::ConverterVersion converterVersion;
	const auto configuration = Configuration(configurationInput, converterVersion);

#ifdef _MSC_BUILD
	EXPECT_EQ("autosave", configuration.getOutputName());
#else
	EXPECT_EQ("C__autosave", configuration.getOutputName());
#endif
}

TEST(ConfigurationTests, OutputNameNormalizesItselfFromSavegameName)
{
	std::stringstream configurationInput;
	configurationInput << "CK3directory = \"TestFiles/ck3installation\"\n";
	configurationInput << "EU5directory = \"TestFiles/eu5installation\"\n";
	configurationInput << "SaveGame = \"C:\\autosave - something.ck3\"\n";
	const commonItems::ConverterVersion converterVersion;
	const auto configuration = Configuration(configurationInput, converterVersion);

#ifdef _MSC_BUILD
	EXPECT_EQ("autosave___something", configuration.getOutputName());
#else
	EXPECT_EQ("C__autosave___something", configuration.getOutputName());
#endif
}

TEST(ConfigurationTests, OutputNameCanBeOverridden)
{
	std::stringstream configurationInput;
	configurationInput << "CK3directory = \"TestFiles/ck3installation\"\n";
	configurationInput << "EU5directory = \"TestFiles/eu5installation\"\n";
	configurationInput << "SaveGame = \"C:\\autosave.ck3\"\n";
	configurationInput << "output_name = \"override\"\n";
	const commonItems::ConverterVersion converterVersion;
	const auto configuration = Configuration(configurationInput, converterVersion);

	EXPECT_EQ("override", configuration.getOutputName());
}

TEST(ConfigurationTests, OutputNameCannotEscapeOutputFolder)
{
	std::stringstream configurationInput;
	configurationInput << "CK3directory = \"TestFiles/ck3installation\"\n";
	configurationInput << "EU5directory = \"TestFiles/eu5installation\"\n";
	configurationInput << "output_name = \"..\"\n"; // We'd be deleting output/.. before writing into it.
	const commonItems::ConverterVersion converterVersion;
	const auto configuration = Configuration(configurationInput, converterVersion);

	EXPECT_EQ("converted", configuration.getOutputName());
}

TEST(ConfigurationTests, OptionsDefaultToFronterDefaults)
{
	std::stringstream configurationInput;
	configurationInput << "CK3directory = \"TestFiles/ck3installation\"\n";
	configurationInput << "EU5directory = \"TestFiles/eu5installation\"\n";
	const commonItems::ConverterVersion converterVersion;
	const auto configuration = Configuration(configurationInput, converterVersion);

	EXPECT_EQ(Configuration::STARTDATE::EU, configuration.configBlock.startDate);
	EXPECT_EQ(Configuration::DEJURE::Enabled, configuration.configBlock.dejure);
	EXPECT_EQ(Configuration::I_AM_HRE::HRE, configuration.configBlock.iAmHRE);
	EXPECT_EQ(Configuration::SHATTER_HRE_LEVEL::Duchy, configuration.configBlock.shatterHRELevel);
	EXPECT_EQ(Configuration::SHATTER_EMPIRES::None, configuration.configBlock.shatterEmpires);
	EXPECT_EQ(Configuration::SHATTER_LEVEL::Duchy, configuration.configBlock.shatterLevel);
	EXPECT_EQ(Configuration::CELESTIAL::Beijing, configuration.configBlock.celestial);
	EXPECT_EQ(Configuration::SPLITVASSALS::Mapper, configuration.configBlock.splitVassals);
	EXPECT_EQ(Configuration::DEVELOPMENT::Import, configuration.configBlock.development);
	EXPECT_EQ(Configuration::DYNASTICNAMES::Enabled, configuration.configBlock.dynasticNames);
	EXPECT_EQ(Configuration::DISCOVEREDBY::Vanilla, configuration.configBlock.discoveredBy);
	EXPECT_EQ(Configuration::TRIBALCONFEDERATIONS::Keep, configuration.configBlock.tribalConfederations);
	EXPECT_EQ(Configuration::CULTURES::OneToOne, configuration.configBlock.cultures);
}

TEST(ConfigurationTests, OptionsCanBeSet)
{
	std::stringstream configurationInput;
	configurationInput << "CK3directory = \"TestFiles/ck3installation\"\n";
	configurationInput << "EU5directory = \"TestFiles/eu5installation\"\n";
	configurationInput << "start_date = \"2\"\n";
	configurationInput << "dejure = \"2\"\n";
	configurationInput << "i_am_hre = \"4\"\n";
	configurationInput << "shatter_hre_level = \"2\"\n";
	configurationInput << "shatter_empires = \"3\"\n";
	configurationInput << "shatter_level = \"2\"\n";
	configurationInput << "celestial_emperor = \"4\"\n";
	configurationInput << "split_vassals = \"2\"\n";
	configurationInput << "development = \"2\"\n";
	configurationInput << "dynasticNames = \"2\"\n";
	configurationInput << "discoveredBy = \"2\"\n";
	configurationInput << "tribalConfederations = \"2\"\n";
	configurationInput << "cultures = \"3\"\n";
	const commonItems::ConverterVersion converterVersion;
	const auto configuration = Configuration(configurationInput, converterVersion);

	EXPECT_EQ(Configuration::STARTDATE::CK, configuration.configBlock.startDate);
	EXPECT_EQ(Configuration::DEJURE::Disabled, configuration.configBlock.dejure);
	EXPECT_EQ(Configuration::I_AM_HRE::Custom, configuration.configBlock.iAmHRE);
	EXPECT_EQ(Configuration::SHATTER_HRE_LEVEL::Kingdom, configuration.configBlock.shatterHRELevel);
	EXPECT_EQ(Configuration::SHATTER_EMPIRES::Custom, configuration.configBlock.shatterEmpires);
	EXPECT_EQ(Configuration::SHATTER_LEVEL::Kingdom, configuration.configBlock.shatterLevel);
	EXPECT_EQ(Configuration::CELESTIAL::Destroy, configuration.configBlock.celestial);
	EXPECT_EQ(Configuration::SPLITVASSALS::No, configuration.configBlock.splitVassals);
	EXPECT_EQ(Configuration::DEVELOPMENT::Vanilla, configuration.configBlock.development);
	EXPECT_EQ(Configuration::DYNASTICNAMES::Disabled, configuration.configBlock.dynasticNames);
	EXPECT_EQ(Configuration::DISCOVEREDBY::Dynamic, configuration.configBlock.discoveredBy);
	EXPECT_EQ(Configuration::TRIBALCONFEDERATIONS::Leave, configuration.configBlock.tribalConfederations);
	EXPECT_EQ(Configuration::CULTURES::Vanilla, configuration.configBlock.cultures);
}

TEST(ConfigurationTests, BrokenOptionsWarnAndKeepDefaults)
{
	std::stringstream configurationInput;
	configurationInput << "CK3directory = \"TestFiles/ck3installation\"\n";
	configurationInput << "EU5directory = \"TestFiles/eu5installation\"\n";
	configurationInput << "start_date = \"7\"\n";		// out of range
	configurationInput << "i_am_hre = \"rome\"\n";		// not a number
	configurationInput << "shatter_empires = \"0\"\n"; // out of range
	const commonItems::ConverterVersion converterVersion;

	std::stringstream log;
	auto* const stdOutBuf = std::cout.rdbuf();
	std::cout.rdbuf(log.rdbuf());
	const auto configuration = Configuration(configurationInput, converterVersion);
	std::cout.rdbuf(stdOutBuf);

	EXPECT_EQ(Configuration::STARTDATE::EU, configuration.configBlock.startDate);
	EXPECT_EQ(Configuration::I_AM_HRE::HRE, configuration.configBlock.iAmHRE);
	EXPECT_EQ(Configuration::SHATTER_EMPIRES::None, configuration.configBlock.shatterEmpires);
	EXPECT_THAT(log.str(), testing::HasSubstr(R"([WARNING] Start date option 7 is unknown, defaulting to EU5 start date.)"));
	EXPECT_THAT(log.str(), testing::HasSubstr(R"([WARNING] HRE option rome is garbage, defaulting to e_hre.)"));
	EXPECT_THAT(log.str(), testing::HasSubstr(R"([WARNING] Shatter empires option 0 is unknown, defaulting to none.)"));
}

TEST(ConfigurationTests, VassalsCanBeSplitDukesAndUpAndUnknownSplitsFallBackToTheMapper)
{
	const commonItems::ConverterVersion converterVersion;
	std::stringstream dukesInput;
	dukesInput << "CK3directory = \"TestFiles/ck3installation\"\n";
	dukesInput << "EU5directory = \"TestFiles/eu5installation\"\n";
	dukesInput << "split_vassals = \"3\"\n";
	const auto dukes = Configuration(dukesInput, converterVersion);
	EXPECT_EQ(Configuration::SPLITVASSALS::DukesAndUp, dukes.configBlock.splitVassals);

	std::stringstream unknownInput;
	unknownInput << "CK3directory = \"TestFiles/ck3installation\"\n";
	unknownInput << "EU5directory = \"TestFiles/eu5installation\"\n";
	unknownInput << "split_vassals = \"5\"\n";
	const auto unknown = Configuration(unknownInput, converterVersion);
	EXPECT_EQ(Configuration::SPLITVASSALS::Mapper, unknown.configBlock.splitVassals);
}

TEST(ConfigurationTests, EveryVassalCanBeSplit)
{
	const commonItems::ConverterVersion converterVersion;
	std::stringstream input;
	input << "CK3directory = \"TestFiles/ck3installation\"\n";
	input << "EU5directory = \"TestFiles/eu5installation\"\n";
	input << "split_vassals = \"4\"\n";
	const auto configuration = Configuration(input, converterVersion);
	EXPECT_EQ(Configuration::SPLITVASSALS::EveryVassal, configuration.configBlock.splitVassals);
}
