#include "CharacterManager/CK3Character.h"
#include "Color.h"
#include "CountryManager/CountryManager.h"
#include "DynastyManager/CK3Dynasty.h"
#include "DynastyManager/CK3House.h"
#include "LandedTitlesLoader/LandedTitle.h"
#include "TitleManager/Title.h"
#include "gtest/gtest.h"
#include <gmock/gmock-matchers.h>

TEST(EU5World_CountryManagerTests, capitalStaysWhereTheRealmWantedIt)
{
	EXPECT_EQ("paris", EU5::CountryManager::pickCapital("paris", {"orleans", "paris"}));
}

TEST(EU5World_CountryManagerTests, aLostCapitalMovesToWhatTheRealmOwns)
{
	EXPECT_EQ("orleans", EU5::CountryManager::pickCapital("paris", {"orleans", "tours"}));
	EXPECT_EQ("orleans", EU5::CountryManager::pickCapital("", {"orleans", "tours"}));
}

TEST(EU5World_CountryManagerTests, noLandNoCapital)
{
	EXPECT_TRUE(EU5::CountryManager::pickCapital("paris", {}).empty());
}

TEST(EU5World_CountryManagerTests, genderLawDecidesTheHeirSelection)
{
	std::stringstream input;
	input << "link = { eu5 = salic_law ck3 = single_heir_succession_law gender = male_only_law }\n";
	input << "link = { eu5 = cognatic_primogeniture ck3 = single_heir_succession_law }\n";
	input << "link = { eu5 = partition_inheritance ck3 = partition_succession_law }\n";
	mappers::SuccessionMapper mapper;
	mapper.loadMappingRules(input);

	EXPECT_EQ("salic_law", EU5::CountryManager::pickHeirSelection({"male_only_law", "single_heir_succession_law", "crown_authority_2"}, mapper));
	EXPECT_EQ("cognatic_primogeniture", EU5::CountryManager::pickHeirSelection({"equal_law", "single_heir_succession_law"}, mapper));
	EXPECT_EQ("partition_inheritance", EU5::CountryManager::pickHeirSelection({"male_preference_law", "partition_succession_law"}, mapper));
	EXPECT_FALSE(EU5::CountryManager::pickHeirSelection({"crown_authority_2"}, mapper));
}

namespace
{
std::shared_ptr<CK3::Title> makeDynasticTitle(const std::string& name, const bool goodForRealmName, const bool titleAllows = true)
{
	std::stringstream dynastyInput(goodForRealmName ? "good_for_realm_name=yes" : "");
	auto house = std::make_shared<CK3::House>();
	house->setDynasty(std::make_shared<CK3::Dynasty>(dynastyInput, 1));
	house->setLocalizedNames({{"english", "Ottoman"}, {"german", "Osmanen"}});
	std::stringstream characterInput;
	auto holder = std::make_shared<CK3::Character>(characterInput, 1);
	holder->setHouse(house);

	std::stringstream titleInput("key=" + name);
	auto title = std::make_shared<CK3::Title>(titleInput, 1, commonItems::Color::Factory());
	std::stringstream landedInput(titleAllows ? "" : "can_be_named_after_dynasty=no");
	title->setLandedTitle(std::make_shared<CK3::LandedTitle>(landedInput, name, commonItems::Color::Factory()));
	title->setHolder(holder);
	return title;
}
} // namespace

TEST(EU5World_CountryManagerTests, monarchiesOfRealmNamingDynastiesGoByTheirDynasty)
{
	const auto& names = EU5::CountryManager::getDynasticNames(*makeDynasticTitle("e_anatolia", true), "monarchy", {});

	ASSERT_TRUE(names);
	EXPECT_THAT(names->first, testing::UnorderedElementsAre(testing::Pair("english", "Ottomans"), testing::Pair("german", "Osmanen")));
	EXPECT_THAT(names->second, testing::UnorderedElementsAre(testing::Pair("english", "Ottoman"), testing::Pair("german", "Osmanen")));
}

TEST(EU5World_CountryManagerTests, dynasticNamesNeedAMonarchyAKingdomAWillingTitleAndAWillingDynasty)
{
	EXPECT_FALSE(EU5::CountryManager::getDynasticNames(*makeDynasticTitle("e_anatolia", true), "republic", {}));
	EXPECT_FALSE(EU5::CountryManager::getDynasticNames(*makeDynasticTitle("d_sogut", true), "monarchy", {}));
	EXPECT_FALSE(EU5::CountryManager::getDynasticNames(*makeDynasticTitle("e_anatolia", false), "monarchy", {}));
	EXPECT_FALSE(EU5::CountryManager::getDynasticNames(*makeDynasticTitle("e_anatolia", true, false), "monarchy", {}));
	EXPECT_FALSE(EU5::CountryManager::getDynasticNames(*makeDynasticTitle("e_byzantium", true), "monarchy", {}));
}

TEST(EU5World_CountryManagerTests, aCadetBranchRulesUnderItsDynastysFirstName)
{
	const auto& title = makeDynasticTitle("k_ghazna", true);
	auto founders = std::make_shared<CK3::House>();
	founders->setDynasty(title->getHolder()->getHouse()->getDynasty());
	founders->setLocalizedNames({{"english", "Ghaznavid"}});
	title->getHolder()->getHouse()->setLocalizedNames({{"english", "Vemulavada Ghaznavid"}});
	const std::map<long long, std::shared_ptr<CK3::House>> houses{{5, founders}, {9, title->getHolder()->getHouse()}};

	const auto& names = EU5::CountryManager::getDynasticNames(*title, "monarchy", houses);

	ASSERT_TRUE(names);
	EXPECT_EQ("Ghaznavids", names->first.at("english"));
	EXPECT_EQ("Ghaznavid", names->second.at("english"));
}

TEST(EU5World_CountryManagerTests, hegemoniesAndMarkupNamesKeepTheTitlesName)
{
	EXPECT_FALSE(EU5::CountryManager::getDynasticNames(*makeDynasticTitle("h_china", true), "monarchy", {}));

	const auto& title = makeDynasticTitle("e_japan", true);
	title->getHolder()->getHouse()->setLocalizedNames({{"english", "ONCLICK:DYNASTY_HOUSE,25556 L; Ononomiya-ryu!!!"}});
	EXPECT_FALSE(EU5::CountryManager::getDynasticNames(*title, "monarchy", {}));
}

namespace
{
EU5::RegionManager prepareIberia()
{
	EU5::RegionManager regionManager;
	std::stringstream input;
	input << "europe = { western_europe = { iberia_region = { castille_area = { toledo_province = { toledo madrid } } ";
	input << "portugal_area = { lisboa_province = { lisboa } } } } }\n";
	regionManager.loadRegions(input);
	return regionManager;
}

EU5::DefaultMapParser preparePorts()
{
	EU5::DefaultMapParser parser;
	std::stringstream input;
	input << "LandProvince;SeaZone;x;y;\n";
	input << "lisboa;tagus_estuary;1;2;x\n";
	parser.loadPorts(input);
	return parser;
}

EU5::Country prepareKingdom(const std::set<std::string>& locations, const std::string& capital, const std::string& religion)
{
	EU5::Country country("CAS");
	country.setLocations(locations);
	country.getDetails().governmentType = "monarchy";
	country.getDetails().capital = capital;
	country.getDetails().religion = religion;
	return country;
}
} // namespace

TEST(EU5World_CountryManagerTests, theTemplateProfileTellsGovernmentReligionWhereaboutsAndCoast)
{
	const auto country = prepareKingdom({"toledo", "lisboa"}, "toledo", "catholic");

	const auto& profile = EU5::CountryManager::getTemplateProfile(country, {{"catholic", "christian"}}, prepareIberia(), preparePorts());

	EXPECT_EQ("monarchy", profile.government);
	EXPECT_EQ("catholic", profile.religion);
	EXPECT_EQ("christian", profile.religionGroup);
	EXPECT_THAT(profile.geography, testing::UnorderedElementsAre("toledo", "toledo_province", "castille_area", "iberia_region", "western_europe", "europe"));
	EXPECT_TRUE(profile.coastal); // Lisboa has a port, though the capital doesn't.
}

TEST(EU5World_CountryManagerTests, aRealmWithoutPortsIsLandlockedAndAnUnknownReligionHasNoGroup)
{
	const auto country = prepareKingdom({"toledo", "madrid"}, "toledo", "ck3_mystery_faith");

	const auto& profile = EU5::CountryManager::getTemplateProfile(country, {{"catholic", "christian"}}, prepareIberia(), preparePorts());

	EXPECT_FALSE(profile.coastal);
	EXPECT_TRUE(profile.religionGroup.empty());
}

TEST(EU5World_CountryManagerTests, aCatholicKingdomInIberiaTakesTheIberianTemplateForItsCoast)
{
	std::stringstream rules;
	rules << "link = { template = iberian_monarchy religion = catholic geography = iberia_region coastal = yes }\n";
	rules << "link = { template = iberian_monarchy_no_coast religion = catholic geography = iberia_region }\n";
	mappers::CountryTemplateMapper templateMapper;
	templateMapper.loadMappingRules(rules);
	const std::map<std::string, std::string> religionGroups{{"catholic", "christian"}};
	const auto regions = prepareIberia();
	const auto ports = preparePorts();

	const auto portugal = prepareKingdom({"lisboa"}, "lisboa", "catholic");
	const auto castile = prepareKingdom({"toledo", "madrid"}, "toledo", "catholic");

	EXPECT_EQ("iberian_monarchy", templateMapper.getTemplate(EU5::CountryManager::getTemplateProfile(portugal, religionGroups, regions, ports)));
	EXPECT_EQ("iberian_monarchy_no_coast", templateMapper.getTemplate(EU5::CountryManager::getTemplateProfile(castile, religionGroups, regions, ports)));
}

TEST(EU5World_CountryManagerTests, aCountryFollowsTheSchoolOfItsCapitalOrOfMostOfItsFaith)
{
	// Vanilla's Granada is Maliki in Granada; Ottoman land is Hanafi, more of it than Granada's; Delhi is Hindu.
	const std::map<std::string, std::pair<std::string, std::string>> vanillaSchools{{"granada", {"sunni", "maliki_school"}},
		 {"bursa", {"sunni", "hanafi_school"}},
		 {"iznik", {"sunni", "hanafi_school"}},
		 {"delhi", {"hindu", "yoga_school"}}};

	EXPECT_EQ("maliki_school", EU5::CountryManager::pickReligiousSchool("sunni", "granada", vanillaSchools));
	EXPECT_EQ("hanafi_school", EU5::CountryManager::pickReligiousSchool("sunni", "toledo", vanillaSchools)); // nobody's there
	EXPECT_EQ("hanafi_school", EU5::CountryManager::pickReligiousSchool("sunni", "delhi", vanillaSchools));	// not a Sunni there
	EXPECT_FALSE(EU5::CountryManager::pickReligiousSchool("catholic", "granada", vanillaSchools));
}

TEST(EU5World_CountryManagerTests, onlyANotableTreasuryIsKeptScaledToVanillas)
{
	EXPECT_FALSE(EU5::CountryManager::pickStartingGold(0.0));
	EXPECT_FALSE(EU5::CountryManager::pickStartingGold(300.0));	 // 60: EU5's default is as good
	EXPECT_FALSE(EU5::CountryManager::pickStartingGold(-300.0)); // and so for small debts
	EXPECT_EQ(100, EU5::CountryManager::pickStartingGold(500.0));
	EXPECT_EQ(500, EU5::CountryManager::pickStartingGold(2512.0));	  // Venice
	EXPECT_EQ(-300, EU5::CountryManager::pickStartingGold(-1500.0)); // Byzantium
}

TEST(EU5World_CountryManagerTests, aTreasuryStaysWithinVanillasRange)
{
	EXPECT_EQ(2500, EU5::CountryManager::pickStartingGold(100000.0)); // Mansa Musa is the richest EU5 knows.
	EXPECT_EQ(-500, EU5::CountryManager::pickStartingGold(-20000.0)); // Denmark the poorest.
}

TEST(EU5World_CountryManagerTests, crownAuthorityMovesTheTemplatesCentralization)
{
	EXPECT_EQ(60, EU5::CountryManager::pickCentralization({"crown_authority_0"}, 40)); // vassals do as they please
	EXPECT_EQ(40, EU5::CountryManager::pickCentralization({"crown_authority_1"}, 40)); // what the template describes
	EXPECT_EQ(20, EU5::CountryManager::pickCentralization({"crown_authority_2"}, 40));
	EXPECT_EQ(0, EU5::CountryManager::pickCentralization({"crown_authority_3", "male_only_law"}, 40));
	EXPECT_EQ(60, EU5::CountryManager::pickCentralization({"tribal_authority_1"}, 60));
	EXPECT_EQ(20, EU5::CountryManager::pickCentralization({"tribal_authority_3"}, 60));
}

TEST(EU5World_CountryManagerTests, centralizationStaysWithinBoundsAndNeedsAnAuthorityLaw)
{
	EXPECT_EQ(-100, EU5::CountryManager::pickCentralization({"crown_authority_3"}, -75));
	EXPECT_EQ(100, EU5::CountryManager::pickCentralization({"tribal_authority_0"}, 100));
	EXPECT_EQ(-20, EU5::CountryManager::pickCentralization({"crown_authority_2"}, std::nullopt)); // around EU5's own 0
	EXPECT_FALSE(EU5::CountryManager::pickCentralization({"male_only_law"}, 40));
}

TEST(EU5World_CountryManagerTests, monogamousFaithsMarryOneWife)
{
	EXPECT_EQ("monogamous_marriage",
		 EU5::CountryManager::pickMarriageLaw({"tenet_esotericism", "doctrine_monogamy"}, "monarchy", "norse_pagan_religion", "folk_european_group", "polygyny"));
	EXPECT_EQ("monogamous_marriage", EU5::CountryManager::pickMarriageLaw({"doctrine_monogamy"}, "monarchy", "sunni", "muslim", "muslim_marriage"));
	EXPECT_FALSE(EU5::CountryManager::pickMarriageLaw({"doctrine_monogamy"}, "monarchy", "catholic", "christian", "monogamous_marriage"));
}

TEST(EU5World_CountryManagerTests, polygamousFaithsMarryMoreWhereEU5LetsThem)
{
	EXPECT_EQ("muslim_marriage", EU5::CountryManager::pickMarriageLaw({"doctrine_polygamy"}, "monarchy", "sunni", "muslim", "monogamous_marriage"));
	EXPECT_EQ("polygyny",
		 EU5::CountryManager::pickMarriageLaw({"doctrine_concubines"}, "tribe", "slavic_religion", "folk_european_group", "monogamous_marriage"));
	EXPECT_EQ("polygyny", EU5::CountryManager::pickMarriageLaw({"doctrine_polygamy"}, "monarchy", "hindu", "dharmic", std::nullopt));
	// A Christian with concubines gets nothing EU5 doesn't have.
	EXPECT_FALSE(EU5::CountryManager::pickMarriageLaw({"doctrine_concubines"}, "monarchy", "catholic", "christian", "monogamous_marriage"));
	// A template that already allows more wives knows the local flavor.
	EXPECT_FALSE(EU5::CountryManager::pickMarriageLaw({"doctrine_concubines"}, "monarchy", "mahayana", "buddhist", "dishu_system"));
}

TEST(EU5World_CountryManagerTests, theocraciesAndFaithsWithoutAMarriageDoctrineKeepTheTemplatesLaw)
{
	EXPECT_FALSE(EU5::CountryManager::pickMarriageLaw({"doctrine_polygamy"}, "theocracy", "sunni", "muslim", "celibacy"));
	EXPECT_FALSE(EU5::CountryManager::pickMarriageLaw({"tenet_esotericism"}, "monarchy", "sunni", "muslim", "monogamous_marriage"));
	EXPECT_FALSE(EU5::CountryManager::pickMarriageLaw({}, "monarchy", "", "", std::nullopt));
}

TEST(EU5World_CountryManagerTests, theHeirReligionLawFitsTheHeirSelection)
{
	std::stringstream input;
	input << "theocratic_elective = { custom_tags = { empty_heir_religion_law } }\n";
	input << "salic_law = { }\n";
	EU5::HeirSelectionLoader heirSelectionLoader;
	heirSelectionLoader.loadHeirSelections(input);

	// A Hindu theocracy on a monarchy's template elects from the clergy.
	EXPECT_EQ("heir_special_succession", EU5::CountryManager::pickHeirReligionLaw("theocratic_elective", heirSelectionLoader, "heir_same_religion"));
	EXPECT_FALSE(EU5::CountryManager::pickHeirReligionLaw("theocratic_elective", heirSelectionLoader, "heir_special_succession"));
	// A bishopric's template on a hereditary monarchy has an heir after all.
	EXPECT_EQ("heir_same_religion", EU5::CountryManager::pickHeirReligionLaw("salic_law", heirSelectionLoader, "heir_special_succession"));
	EXPECT_FALSE(EU5::CountryManager::pickHeirReligionLaw("salic_law", heirSelectionLoader, "heir_any_religion"));
	// No heir selection of ours, the template's own goes with its own law.
	EXPECT_FALSE(EU5::CountryManager::pickHeirReligionLaw("", heirSelectionLoader, "heir_special_succession"));
}

namespace
{
std::shared_ptr<CK3::Title> makeRealm(const std::string& name, const std::string& englishName = {})
{
	std::stringstream titleInput("key=" + name);
	auto title = std::make_shared<CK3::Title>(titleInput, 1, commonItems::Color::Factory());
	auto county = title;
	if (!name.starts_with("c_"))
	{
		std::stringstream countyInput("key=c_of_" + name);
		county = std::make_shared<CK3::Title>(countyInput, 2, commonItems::Color::Factory());
	}
	title->setOwnedDFCounties({{county->getName(), county}});
	if (!englishName.empty())
		title->setLocalizedNames({{"english", englishName}});
	return title;
}

// Stands in for the location vote: each realm gets what the test says it will.
EU5::LandSurvey surveyGiving(const std::map<std::string, std::set<std::string>>& land)
{
	return [land](const std::map<std::string, std::shared_ptr<EU5::Country>>& provisionalCountries) {
		for (const auto& [name, country]: provisionalCountries)
			if (const auto& landItr = land.find(name); landItr != land.end())
				country->setLocations(landItr->second);
	};
}
} // namespace

TEST(EU5World_CountryManagerTests, aRealmThatWillGetNoLandTakesNoTag)
{
	// d_moskva's land all goes to someone else in the vote. It must not keep MOS from the count who does hold Moscow.
	std::stringstream rules;
	rules << "link = { ck3 = d_moskva eu5 = MOS }\n";
	rules << "link = { ck3 = c_moskva eu5 = MOS }\n";
	mappers::TitleTagMapper tagMapper;
	tagMapper.loadMappingRules(rules);
	EU5::CountryManager countryManager;

	countryManager.importCK3Realms({{"d_moskva", makeRealm("d_moskva")}, {"c_moskva", makeRealm("c_moskva")}},
		 tagMapper,
		 mappers::ProvinceMapper(),
		 surveyGiving({{"c_moskva", {"moscow"}}}));

	ASSERT_TRUE(countryManager.getCountries().contains("MOS"));
	EXPECT_EQ("c_moskva", countryManager.getCountries().at("MOS")->getSourceTitle()->getName());
	EXPECT_EQ(1, countryManager.getCountries().size());
}

TEST(EU5World_CountryManagerTests, biggerRealmsTakeTheirTagsFirst)
{
	// Alphabetically the count of Vienna comes first. The Austrian king, whose realm he's in, gets HAB all the same.
	std::stringstream rules;
	rules << "link = { ck3 = c_wien eu5 = HAB }\n";
	rules << "link = { ck3 = k_austria eu5 = HAB }\n";
	mappers::TitleTagMapper tagMapper;
	tagMapper.loadMappingRules(rules);
	EU5::CountryManager countryManager;

	countryManager.importCK3Realms({{"c_wien", makeRealm("c_wien")}, {"k_austria", makeRealm("k_austria")}},
		 tagMapper,
		 mappers::ProvinceMapper(),
		 surveyGiving({{"c_wien", {"vienna"}}, {"k_austria", {"graz", "linz", "krems"}}}));

	ASSERT_TRUE(countryManager.getCountries().contains("HAB"));
	EXPECT_EQ("k_austria", countryManager.getCountries().at("HAB")->getSourceTitle()->getName());
	EXPECT_EQ(2, countryManager.getCountries().size()); // c_wien gets a generated tag.
}

TEST(EU5World_CountryManagerTests, aRealmWithNoMappedTagIsHeirToTheVanillaCountryWhoseCapitalItHolds)
{
	mappers::TitleTagMapper tagMapper;
	EU5::CountryManager countryManager;
	const std::vector<EU5::VanillaHeirCandidate> vanillaCountries{{"MOS", "moscow", {"moscow", "kolomna"}, 3, "monarchy"},
		 {"NOV", "novgorod", {"novgorod"}, 3, "republic"}};

	countryManager.importCK3Realms({{"c_kolomna", makeRealm("c_kolomna")}, {"d_novgorod", makeRealm("d_novgorod")}},
		 tagMapper,
		 mappers::ProvinceMapper(),
		 surveyGiving({{"c_kolomna", {"kolomna", "moscow"}}, {"d_novgorod", {"novgorod"}}}),
		 vanillaCountries,
		 [](const CK3::Title&) {
			 return std::string("monarchy");
		 });

	ASSERT_TRUE(countryManager.getCountries().contains("MOS"));
	EXPECT_EQ("c_kolomna", countryManager.getCountries().at("MOS")->getSourceTitle()->getName());
	EXPECT_FALSE(countryManager.getCountries().contains("NOV")); // A prince in Novgorod's seat is no merchant republic.
	EXPECT_EQ(2, countryManager.getCountries().size());
}

TEST(EU5World_CountryManagerTests, mappedTagsGoBeforeVanillaHeirs)
{
	// k_ruthenia holds Moscow, but the mappings give MOS to the count of Moskva, and the mappings come first.
	std::stringstream rules("link = { ck3 = c_moskva eu5 = MOS }");
	mappers::TitleTagMapper tagMapper;
	tagMapper.loadMappingRules(rules);
	EU5::CountryManager countryManager;

	countryManager.importCK3Realms({{"k_ruthenia", makeRealm("k_ruthenia")}, {"c_moskva", makeRealm("c_moskva")}},
		 tagMapper,
		 mappers::ProvinceMapper(),
		 surveyGiving({{"k_ruthenia", {"moscow", "kiev"}}, {"c_moskva", {"kolomna"}}}),
		 {{"MOS", "moscow", {"moscow"}, 3, "monarchy"}});

	EXPECT_EQ("c_moskva", countryManager.getCountries().at("MOS")->getSourceTitle()->getName());
}

TEST(EU5World_CountryManagerTests, theBiggestVanillaCountryWhoseCapitalWeHoldIsTheOneWeInherit)
{
	const std::vector<EU5::VanillaHeirCandidate> vanillaCountries{{"CSI", "jingzhao", {"jingzhao"}, 2, "monarchy"},
		 {"CHI", "dadu", {"dadu", "kaifeng"}, 4, "monarchy"},
		 {"KOR", "kaesong", {"kaesong"}, 3, "monarchy"}};

	// Xi'an is our capital, but holding the Yuan's Dadu makes us China.
	EXPECT_EQ("CHI", EU5::CountryManager::pickVanillaHeir({"jingzhao", "dadu"}, "jingzhao", "monarchy", vanillaCountries, {}));
	// Unless China is taken.
	EXPECT_EQ("CSI",
		 EU5::CountryManager::pickVanillaHeir({"jingzhao", "dadu"}, "jingzhao", "monarchy", vanillaCountries, [](const std::string& tag) {
			 return tag != "CHI";
		 }));
	// Nobody's capital, nobody's heir.
	EXPECT_FALSE(EU5::CountryManager::pickVanillaHeir({"kaifeng"}, "kaifeng", "monarchy", vanillaCountries, {}));
}

TEST(EU5World_CountryManagerTests, aVanillaCountryOnlyPassesOnToItsOwnKindOfState)
{
	const std::vector<EU5::VanillaHeirCandidate> vanillaCountries{{"KOL", "cologne", {"cologne"}, 2, "theocracy"}};

	EXPECT_FALSE(EU5::CountryManager::pickVanillaHeir({"cologne"}, "cologne", "monarchy", vanillaCountries, {}));
	EXPECT_EQ("KOL", EU5::CountryManager::pickVanillaHeir({"cologne"}, "cologne", "theocracy", vanillaCountries, {}));
	EXPECT_EQ("KOL", EU5::CountryManager::pickVanillaHeir({"cologne"}, "cologne", "", vanillaCountries, {})); // We don't know: no objection.
}

TEST(EU5World_CountryManagerTests, aCountryNotOnTheMapAtTheStartIsFormedNotInherited)
{
	const std::vector<EU5::VanillaHeirCandidate> vanillaCountries{{"CRI", "tana", {}, 3, "steppe_horde"}};

	EXPECT_FALSE(EU5::CountryManager::pickVanillaHeir({"tana"}, "tana", "steppe_horde", vanillaCountries, {}));
}

TEST(EU5World_CountryManagerTests, aVanillaCountryIsDescribedByItsSetup)
{
	std::stringstream input;
	input << "own_control_core = { moscow kolomna } control = { tver } capital = moscow country_rank = rank_kingdom\n";
	input << "government = { type = monarchy heir_selection = cognatic_primogeniture parliament = { parliament_type = estate_parliament } }";
	const EU5::VanillaCountry vanillaCountry(input);

	const auto& candidate = EU5::CountryManager::describeVanillaCountry("MOS", vanillaCountry);

	EXPECT_EQ("MOS", candidate.tag);
	EXPECT_EQ("moscow", candidate.capital);
	EXPECT_THAT(candidate.locations, testing::UnorderedElementsAre("moscow", "kolomna")); // Only what it owns.
	EXPECT_EQ(3, candidate.rank);
	EXPECT_EQ("monarchy", candidate.governmentType);
}
