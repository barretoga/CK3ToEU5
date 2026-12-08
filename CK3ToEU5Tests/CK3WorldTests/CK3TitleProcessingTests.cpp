#include "CharacterManager/CK3CharacterManager.h"
#include "CountyManager/CountyManager.h"
#include "LandedTitlesLoader/LandedTitlesLoader.h"
#include "ShatterEmpiresMapper/ShatterEmpiresMapper.h"
#include "TitleManager/TitleManager.h"
#include "gtest/gtest.h"
#include <gmock/gmock-matchers.h>
#include <ranges>

// The processing steps after linking, on small hand-built realms, in the order World runs them.

namespace
{
// An HRE with the emperor's own duchy (and a county the save misfiled directly under the empire), a duke, and a king whose
// kingdom gets shattered. Off to the side: France, a mercenary band, a noble family, and a Pope.
const std::string hreCharacters =
	 "1={ first_name=\"Emperor\" landed_data={ domain={ 1 2 3 5 } government=feudal_government } }"
	 "2={ first_name=\"King\" landed_data={ domain={ 10 11 } government=feudal_government } }"
	 "3={ first_name=\"Duke\" landed_data={ domain={ 20 21 } government=feudal_government } }"
	 "4={ first_name=\"Count\" landed_data={ domain={ 4 } } }"
	 "5={ first_name=\"Margrave\" landed_data={ domain={ 13 14 } } }"
	 "6={ first_name=\"Louis\" landed_data={ domain={ 30 31 50 } government=feudal_government } }"
	 "7={ first_name=\"Merc\" landed_data={ domain={ 40 } } }"
	 "8={ first_name=\"Pope\" landed_data={ domain={ 60 61 62 } government=theocracy_government } }"
	 "9={ first_name=\"Courtier\" court_data={ employer=6 } }"
	 "10={ first_name=\"Chancellor\" female=yes court_data={ employer=6 council_task=1 } }"
	 "11={ first_name=\"Dead\" court_data={ employer=6 } dead_data={ date=1100.1.1 } }";

const std::string hreTitles =
	 "1={ key=e_hre holder=1 succession_election={ electors={ 3 2 1 } } }"
	 "2={ key=d_austria holder=1 de_facto_liege=1 de_jure_liege=1 }"
	 "3={ key=c_wien holder=1 de_facto_liege=2 de_jure_liege=2 }"
	 "4={ key=c_linz holder=4 de_facto_liege=2 de_jure_liege=2 }"
	 "5={ key=c_graz holder=1 de_facto_liege=1 de_jure_liege=2 }"
	 "10={ key=k_bohemia holder=2 de_facto_liege=1 }"
	 "11={ key=c_praha holder=2 de_facto_liege=10 de_jure_liege=10 }"
	 "13={ key=d_moravia holder=5 de_facto_liege=10 de_jure_liege=10 de_jure_vassals={ 14 } }"
	 "14={ key=c_brno holder=5 de_facto_liege=13 de_jure_liege=13 }"
	 "20={ key=d_bavaria holder=3 de_facto_liege=1 de_jure_liege=1 }"
	 "21={ key=c_munchen holder=3 de_facto_liege=20 de_jure_liege=20 }"
	 "30={ key=k_france holder=6 }"
	 "31={ key=c_paris holder=6 de_facto_liege=30 de_jure_liege=30 }"
	 "40={ key=x_d_mc_0 holder=7 }"
	 "50={ key=c_nf_capet holder=6 }"
	 "60={ key=k_papal_state holder=8 }"
	 "61={ key=c_roma holder=8 de_facto_liege=60 de_jure_liege=60 }"
	 "62={ key=d_cd_cardinal holder=8 }";

const std::string hreClay =
	 "e_hre = { d_austria = { c_wien = { } c_graz = { } c_linz = { } } d_bavaria = { c_munchen = { } } }"
	 "k_bohemia = { c_praha = { } d_moravia = { c_brno = { } } }"
	 "k_france = { c_paris = { } }"
	 "k_papal_state = { c_roma = { } }";

const std::string hreCounties = "counties={ c_wien={ } c_graz={ } c_linz={ } c_munchen={ } c_praha={ } c_brno={ } c_paris={ } c_roma={ } }";

struct ProcessedWorld
{
	CK3::CharacterManager characters;
	CK3::TitleManager titles;
	CK3::LandedTitlesLoader clay;
	CK3::CountyManager counties;

	ProcessedWorld(const std::string& characterData, const std::string& titleData, const std::string& clayData, const std::string& countyData)
	{
		std::stringstream characterInput(characterData);
		characters.loadCharacters(characterInput);
		std::stringstream titleInput("landed_titles={ " + titleData + " }");
		titles.loadTitles(titleInput, commonItems::Color::Factory());
		std::stringstream clayInput(clayData);
		clay.loadLandedTitles(clayInput, commonItems::Color::Factory());
		std::stringstream countyInput(countyData);
		counties.loadCounties(countyInput);

		titles.linkLandedTitles(clay);
		titles.linkCountyDetails(counties);
		titles.linkCharacters(characters);
		characters.linkTitles(titles);
		titles.linkTitles();
		titles.relinkDeFactoVassals();
		characters.linkCharacters();
	}

	[[nodiscard]] std::shared_ptr<CK3::Title> title(const std::string& name) const { return titles.getTitle(name); }
	[[nodiscard]] std::set<std::string> independentNames() const
	{
		std::set<std::string> names;
		for (const auto& name: titles.getIndependentTitles() | std::views::keys)
			names.insert(name);
		return names;
	}
};
} // namespace

TEST(CK3World_TitleProcessingTests, hreProvincesAreFlaggedDeJureAndDeFacto)
{
	ProcessedWorld world(hreCharacters, hreTitles, hreClay, hreCounties);
	world.titles.flagHREProvinces("e_hre");

	ASSERT_TRUE(world.titles.getHRETitle());
	EXPECT_EQ("e_hre", world.titles.getHRETitle()->getName());
	for (const auto& county: {"c_wien", "c_graz", "c_linz", "c_munchen", "c_praha", "c_brno"})
		EXPECT_TRUE(world.counties.getCounty(county)->isDeJureHRE()) << county;
	EXPECT_FALSE(world.counties.getCounty("c_paris")->isDeJureHRE());
}

TEST(CK3World_TitleProcessingTests, noHreMeansNoFlagging)
{
	ProcessedWorld world(hreCharacters, hreTitles, hreClay, hreCounties);
	world.titles.flagHREProvinces(std::nullopt);
	EXPECT_FALSE(world.titles.getHRETitle());

	world.titles.flagHREProvinces("e_byzantium"); // not in this save.
	EXPECT_FALSE(world.titles.getHRETitle());
	world.titles.shatterHRE(true);									  // and nothing happens.
	EXPECT_EQ(3, world.title("e_hre")->getDFVassals().size()); // d_austria, k_bohemia, d_bavaria.
}

TEST(CK3World_TitleProcessingTests, shatteringHreFreesDuchiesAndBricksKingdoms)
{
	ProcessedWorld world(hreCharacters, hreTitles, hreClay, hreCounties);
	world.titles.flagHREProvinces("e_hre");
	world.titles.shatterHRE(true);

	// The empire and the kingdom are gone.
	EXPECT_FALSE(world.title("e_hre")->getHolder());
	EXPECT_TRUE(world.title("e_hre")->getDFVassals().empty());
	EXPECT_FALSE(world.title("k_bohemia")->getHolder());
	// Members are free and in the HRE.
	for (const auto& member: {"d_austria", "d_bavaria", "d_moravia", "c_praha"})
	{
		EXPECT_FALSE(world.title(member)->getDFLiege()) << member;
		EXPECT_TRUE(world.title(member)->isInHRE()) << member;
	}
	// The emperor's first proper title carries the crown; his misfiled county went back under his duchy.
	EXPECT_TRUE(world.title("d_austria")->isHREEmperor());
	EXPECT_EQ("d_austria", world.title("c_graz")->getDFLiege()->getName());
	EXPECT_EQ("d_austria", world.title("c_linz")->getDFLiege()->getName());
	// Holders lost their bricked titles.
	EXPECT_THAT(world.characters.getCharacter(2)->getDomain()->getDomainIDs(), testing::ElementsAre(11));
}

TEST(CK3World_TitleProcessingTests, shatteringHreCanKeepKingdoms)
{
	ProcessedWorld world(hreCharacters, hreTitles, hreClay, hreCounties);
	world.titles.flagHREProvinces("e_hre");
	world.titles.shatterHRE(false);

	EXPECT_TRUE(world.title("k_bohemia")->getHolder());
	EXPECT_TRUE(world.title("k_bohemia")->isInHRE());
	EXPECT_FALSE(world.title("k_bohemia")->getDFLiege());
	EXPECT_EQ("k_bohemia", world.title("d_moravia")->getDFLiege()->getName());
}

TEST(CK3World_TitleProcessingTests, independentsAreHoldersOfRealLand)
{
	ProcessedWorld world(hreCharacters, hreTitles, hreClay, hreCounties);
	world.titles.filterIndependentTitles();

	// Mercenaries hold no county, the noble family and the cardinal title are never countries.
	EXPECT_THAT(world.independentNames(), testing::UnorderedElementsAre("e_hre", "k_france", "k_papal_state"));
	EXPECT_TRUE(world.title("k_papal_state")->isThePope());
	EXPECT_FALSE(world.title("k_france")->isThePope());
}

TEST(CK3World_TitleProcessingTests, thePopesOtherTitlesBelongToThePope)
{
	ProcessedWorld world("1={ landed_data={ domain={ 1 2 3 } } }",
		 "1={ key=d_rome holder=1 } 2={ key=c_rome holder=1 de_facto_liege=1 } 3={ key=k_papal_state holder=1 }",
		 "",
		 "");
	world.titles.filterIndependentTitles();

	EXPECT_TRUE(world.title("d_rome")->isThePope());
	EXPECT_TRUE(world.title("k_papal_state")->isThePope());
}

TEST(CK3World_TitleProcessingTests, vassalsOfDestroyedLiegesAndCardinalsGoFree)
{
	ProcessedWorld world("1={ } 2={ }",
		 "1={ key=d_cd_cardinal holder=1 }"
		 "2={ key=c_provost holder=2 de_facto_liege=1 }"
		 "3={ key=c_county holder=1 }",
		 "",
		 "");
	world.titles.filterIndependentTitles();

	EXPECT_THAT(world.independentNames(), testing::UnorderedElementsAre("c_provost", "c_county"));
	EXPECT_FALSE(world.title("c_provost")->getDFLiege());
}

TEST(CK3World_TitleProcessingTests, wholeHreRunEndsWithLandAndElectors)
{
	ProcessedWorld world(hreCharacters, hreTitles, hreClay, hreCounties);
	world.titles.flagHREProvinces("e_hre");
	world.titles.shatterHRE(true);
	world.titles.flagCelestialEmpire();
	world.titles.filterIndependentTitles();
	world.titles.splitVassals(1.0);
	world.titles.gatherCourtierNames(world.characters);
	world.titles.congregateDFCounties();
	world.titles.congregateDJCounties();
	world.titles.filterLandlessTitles();
	world.titles.setElectors();

	EXPECT_THAT(world.independentNames(), testing::UnorderedElementsAre("d_austria", "d_bavaria", "d_moravia", "c_praha", "k_france", "k_papal_state"));
	EXPECT_FALSE(world.titles.getCelestialTitle());

	const auto& austria = world.title("d_austria");
	EXPECT_THAT(austria->getOwnedDFCounties(), testing::UnorderedElementsAre(testing::Key("c_wien"), testing::Key("c_graz"), testing::Key("c_linz")));
	EXPECT_EQ(austria, world.title("c_linz")->getHoldingTitle());
	EXPECT_THAT(world.title("k_france")->getOwnedDFCounties(), testing::UnorderedElementsAre(testing::Key("c_paris")));
	EXPECT_THAT(world.title("d_moravia")->getOwnedDJCounties(), testing::UnorderedElementsAre(testing::Key("c_brno")));

	// Three electors, the emperor among them as there are no more than seven.
	EXPECT_TRUE(austria->isElectorate());
	EXPECT_TRUE(world.title("d_bavaria")->isElectorate());
	EXPECT_TRUE(world.title("c_praha")->isElectorate());
	EXPECT_FALSE(world.title("d_moravia")->isElectorate());

	// Louis' court: a courtier and a councilor, but not the dead man.
	const auto& louis = world.characters.getCharacter(6);
	EXPECT_THAT(louis->getCourtierNames(), testing::UnorderedElementsAre(testing::Pair("Courtier", true), testing::Pair("Chancellor", false)));
	EXPECT_THAT(louis->getCouncilors(), testing::ElementsAre(testing::Key(10)));

	EXPECT_EQ("k_france", world.titles.locatePlayerTitle(6));
	EXPECT_FALSE(world.titles.locatePlayerTitle(7));
}

TEST(CK3World_TitleProcessingTests, landedCouncilorsWorkForTheirLiege)
{
	ProcessedWorld world("1={ landed_data={ domain={ 1 } } } 2={ first_name=\"Vassal\" court_data={ council_task=5 } landed_data={ domain={ 2 } } }",
		 "1={ key=c_liege holder=1 } 2={ key=c_vassal holder=2 de_facto_liege=1 }",
		 "",
		 "");
	world.titles.filterIndependentTitles();
	world.titles.gatherCourtierNames(world.characters);

	EXPECT_THAT(world.characters.getCharacter(1)->getCouncilors(), testing::ElementsAre(testing::Key(2)));
	EXPECT_THAT(world.characters.getCharacter(1)->getCourtierNames(), testing::ElementsAre(testing::Pair("Vassal", true)));
}

TEST(CK3World_TitleProcessingTests, empiresCanBeShattered)
{
	ProcessedWorld world("1={ landed_data={ domain={ 1 3 } } } 2={ landed_data={ domain={ 2 4 } } } 5={ landed_data={ domain={ 5 6 } } }",
		 "1={ key=e_big holder=1 }"
		 "2={ key=k_part holder=2 de_facto_liege=1 }"
		 "3={ key=d_own holder=1 de_facto_liege=1 de_jure_liege=2 }"
		 "4={ key=d_kings holder=2 de_facto_liege=2 de_jure_liege=2 }"
		 "5={ key=e_small holder=5 }"
		 "6={ key=d_small holder=5 de_facto_liege=5 }",
		 "",
		 "");
	mappers::ShatterEmpiresMapper mapper;
	std::stringstream mapperInput("shatter_empires = { e_big }");
	mapper.loadMappingRules(mapperInput);
	world.titles.shatterEmpires(true, true, mapper);

	EXPECT_TRUE(world.title("e_big")->getHolder());	 // the emperor keeps his empire,
	EXPECT_FALSE(world.title("k_part")->getHolder()); // a vassal kingdom shatters too,
	EXPECT_FALSE(world.title("d_kings")->getDFLiege()); // and its duchy goes free.
	EXPECT_EQ("e_big", world.title("d_own")->getDFLiege()->getName()); // The emperor's own duchy stays his empire's.
	EXPECT_EQ("e_small", world.title("d_small")->getDFLiege()->getName()); // not listed.

	world.titles.shatterEmpires(false, false, mapper); // all empires, kingdoms kept.
	EXPECT_TRUE(world.title("e_small")->getHolder());
	EXPECT_EQ("e_small", world.title("d_small")->getDFLiege()->getName()); // nothing but his own.
}

TEST(CK3World_TitleProcessingTests, shatteredEmperorsLoseTheirVassalsButNotTheirEmpire)
{
	// Byzantium (1) holds Greece, with a duke (3) under it, and Thrace; Bulgaria's king (2) is his vassal. A hegemon (9) has a vassal
	// emperor (8), who has a vassal king (7).
	const std::string characters = "1={ landed_data={ domain={ 1 2 3 5 } } } 2={ landed_data={ domain={ 10 11 } } } 3={ landed_data={ domain={ 4 } } }"
											 " 7={ landed_data={ domain={ 32 } } } 8={ landed_data={ domain={ 31 33 } } } 9={ landed_data={ domain={ 30 34 } } }";
	const std::string titles =
		 "1={ key=e_byzantium holder=1 } 2={ key=k_greece holder=1 de_facto_liege=1 } 3={ key=d_thrace holder=1 de_facto_liege=1 }"
		 "4={ key=d_morea holder=3 de_facto_liege=2 } 5={ key=c_byzantion holder=1 de_facto_liege=3 }"
		 "10={ key=k_bulgaria holder=2 de_facto_liege=1 } 11={ key=d_bulgaria holder=2 de_facto_liege=10 }"
		 "30={ key=h_china holder=9 } 31={ key=e_sub holder=8 de_facto_liege=30 } 32={ key=k_under_sub holder=7 de_facto_liege=31 }"
		 "33={ key=c_sub holder=8 de_facto_liege=31 } 34={ key=c_china holder=9 de_facto_liege=30 }";

	ProcessedWorld kingdoms(characters, titles, "", "");
	kingdoms.titles.shatterEmpires(false, false, mappers::ShatterEmpiresMapper()); // all, keeping kingdoms.
	EXPECT_TRUE(kingdoms.title("e_byzantium")->getHolder());
	EXPECT_FALSE(kingdoms.title("k_bulgaria")->getDFLiege());								 // his vassal goes,
	EXPECT_EQ("e_byzantium", kingdoms.title("k_greece")->getDFLiege()->getName()); // his own land stays,
	EXPECT_EQ("e_byzantium", kingdoms.title("d_thrace")->getDFLiege()->getName());
	EXPECT_EQ("k_greece", kingdoms.title("d_morea")->getDFLiege()->getName()); // and a kept kingdom keeps its vassals.
	EXPECT_TRUE(kingdoms.title("h_china")->getHolder());								// The hegemon keeps his hegemony,
	EXPECT_TRUE(kingdoms.title("e_sub")->getHolder());									// his vassal emperor his empire,
	EXPECT_FALSE(kingdoms.title("e_sub")->getDFLiege());								// free now,
	EXPECT_FALSE(kingdoms.title("k_under_sub")->getDFLiege());						// and that emperor's king goes free too.
	EXPECT_EQ("e_sub", kingdoms.title("c_sub")->getDFLiege()->getName());
	kingdoms.titles.filterIndependentTitles();
	EXPECT_THAT(kingdoms.independentNames(), testing::IsSupersetOf({"e_byzantium", "h_china", "e_sub"}));

	ProcessedWorld duchies(characters, titles, "", "");
	duchies.titles.shatterEmpires(false, true, mappers::ShatterEmpiresMapper()); // all, down to duchies.
	EXPECT_TRUE(duchies.title("e_byzantium")->getHolder());
	EXPECT_FALSE(duchies.title("k_bulgaria")->getHolder()); // a vassal kingdom breaks up,
	EXPECT_FALSE(duchies.title("d_bulgaria")->getDFLiege());
	EXPECT_EQ("e_byzantium", duchies.title("k_greece")->getDFLiege()->getName()); // the emperor's own stays his,
	EXPECT_FALSE(duchies.title("d_morea")->getDFLiege());									 // without its vassals.
	EXPECT_EQ("e_byzantium", duchies.title("d_thrace")->getDFLiege()->getName());
}

TEST(CK3World_TitleProcessingTests, papalAndOrthodoxKingdomsSurviveShattering)
{
	ProcessedWorld world("1={ landed_data={ domain={ 1 } } } 2={ landed_data={ domain={ 2 3 } } }",
		 "1={ key=e_big holder=1 } 2={ key=k_papal_state holder=2 de_facto_liege=1 } 3={ key=d_papal holder=2 de_facto_liege=2 }",
		 "",
		 "");
	world.titles.shatterEmpires(false, true, mappers::ShatterEmpiresMapper());

	EXPECT_TRUE(world.title("k_papal_state")->getHolder());
	EXPECT_FALSE(world.title("k_papal_state")->getDFLiege());
	EXPECT_EQ("k_papal_state", world.title("d_papal")->getDFLiege()->getName());
}

TEST(CK3World_TitleProcessingTests, bigVassalsAreSplitOff)
{
	// A king with a county and three duke vassals. One duke holds 4 of the 7 counties: over 7/3 + 10% of 7, he goes.
	ProcessedWorld world("1={ landed_data={ domain={ 1 } government=feudal_government } } 2={ } 3={ } 4={ }",
		 "1={ key=k_realm holder=1 }"
		 "2={ key=d_big holder=2 de_facto_liege=1 } 3={ key=d_small holder=3 de_facto_liege=1 } 4={ key=d_tiny holder=4 de_facto_liege=1 }"
		 "11={ key=c_1 holder=2 de_facto_liege=2 } 12={ key=c_2 holder=2 de_facto_liege=2 } 13={ key=c_3 holder=2 de_facto_liege=2 }"
		 "14={ key=c_4 holder=2 de_facto_liege=2 } 15={ key=c_5 holder=3 de_facto_liege=3 } 16={ key=c_6 holder=4 de_facto_liege=4 }"
		 "17={ key=c_7 holder=1 de_facto_liege=1 }",
		 "",
		 "");
	world.titles.filterIndependentTitles();
	world.titles.splitVassals(1.0);

	EXPECT_THAT(world.independentNames(), testing::UnorderedElementsAre("k_realm", "d_big"));
	EXPECT_FALSE(world.title("d_big")->getDFLiege());
	EXPECT_EQ("k_realm", world.title("d_big")->getGeneratedLiege()->getName());
	EXPECT_THAT(world.title("k_realm")->getGeneratedVassals(), testing::ElementsAre(testing::Key("d_big")));
}

TEST(CK3World_TitleProcessingTests, lowSensitivityKeepsVassalsAndTribalsAreNeverSplit)
{
	const std::string titles =
		 "1={ key=k_realm holder=1 }"
		 "2={ key=d_big holder=2 de_facto_liege=1 } 3={ key=d_small holder=3 de_facto_liege=1 }"
		 "11={ key=c_1 holder=2 de_facto_liege=2 } 12={ key=c_2 holder=2 de_facto_liege=2 } 13={ key=c_3 holder=2 de_facto_liege=2 }"
		 "14={ key=c_4 holder=2 de_facto_liege=2 } 15={ key=c_5 holder=3 de_facto_liege=3 } 16={ key=c_k holder=1 de_facto_liege=1 }";
	// 6 counties, 2 relevant vassals: d_big with 4 goes at sensitivity 100 (over 3.6), stays at 50 (under 7.2).
	ProcessedWorld lazy("1={ landed_data={ domain={ 1 } government=feudal_government } } 2={ } 3={ }", titles, "", "");
	lazy.titles.filterIndependentTitles();
	lazy.titles.splitVassals(2.0); // sensitivity 50.
	EXPECT_THAT(lazy.independentNames(), testing::UnorderedElementsAre("k_realm"));

	ProcessedWorld tribal("1={ landed_data={ domain={ 1 } government=tribal_government } } 2={ } 3={ }", titles, "", "");
	tribal.titles.filterIndependentTitles();
	tribal.titles.splitVassals(0.1);
	EXPECT_THAT(tribal.independentNames(), testing::UnorderedElementsAre("k_realm"));
}

TEST(CK3World_TitleProcessingTests, dukesAndUpAreAllSplitOffButNotTheirOwnVassals)
{
	// An emperor with a king, a duke, his own duchy, an empty duchy and a count directly under him; a duke under the king.
	ProcessedWorld world("1={ landed_data={ domain={ 1 } government=feudal_government } } 2={ } 3={ } 4={ } 5={ } 6={ }",
		 "1={ key=e_big holder=1 }"
		 "2={ key=k_vassal holder=2 de_facto_liege=1 } 3={ key=d_direct holder=3 de_facto_liege=1 } 4={ key=d_under_k holder=4 de_facto_liege=2 }"
		 "5={ key=d_own holder=1 de_facto_liege=1 } 6={ key=d_empty holder=6 de_facto_liege=1 }"
		 "11={ key=c_1 holder=2 de_facto_liege=2 } 12={ key=c_2 holder=4 de_facto_liege=4 } 13={ key=c_3 holder=3 de_facto_liege=3 }"
		 "14={ key=c_4 holder=1 de_facto_liege=5 } 15={ key=c_5 holder=5 de_facto_liege=1 }",
		 "",
		 "");
	world.titles.filterIndependentTitles();
	world.titles.splitDukesAndUp();

	EXPECT_THAT(world.independentNames(), testing::UnorderedElementsAre("e_big", "k_vassal", "d_direct"));
	EXPECT_EQ("e_big", world.title("k_vassal")->getGeneratedLiege()->getName());
	EXPECT_EQ("e_big", world.title("d_direct")->getGeneratedLiege()->getName());
	EXPECT_EQ("k_vassal", world.title("d_under_k")->getDFLiege()->getName());
	EXPECT_THAT(world.title("e_big")->getGeneratedVassals(), testing::UnorderedElementsAre(testing::Key("k_vassal"), testing::Key("d_direct")));

	ProcessedWorld tribal("1={ landed_data={ domain={ 1 } government=tribal_government } } 2={ } 3={ } 4={ } 5={ } 6={ }",
		 "1={ key=e_big holder=1 } 3={ key=d_direct holder=3 de_facto_liege=1 }"
		 "13={ key=c_3 holder=3 de_facto_liege=3 } 14={ key=c_4 holder=1 de_facto_liege=1 }",
		 "",
		 "");
	tribal.titles.filterIndependentTitles();
	tribal.titles.splitDukesAndUp();
	EXPECT_THAT(tribal.independentNames(), testing::UnorderedElementsAre("e_big"));
}

TEST(CK3World_TitleProcessingTests, everyVassalDownToCountsBecomesASubjectOfItsDirectLiege)
{
	// A king with his own county and duchy; a duke (2) with his own county and a count (3) under him; a count (4) directly under
	// the king, with a barony someone else (5) holds; a second duke (6) holding two duchies and a stray county under the king;
	// a noble family and a duchy with no land (7).
	ProcessedWorld world(
		 "1={ landed_data={ domain={ 1 } government=feudal_government } } 2={ } 3={ } 4={ } 5={ } 6={ landed_data={ domain={ 31 30 32 } } } 7={ }",
		 "1={ key=k_realm holder=1 }"
		 "2={ key=c_king holder=1 de_facto_liege=1 } 3={ key=d_royal holder=1 de_facto_liege=1 } 4={ key=c_royal holder=1 de_facto_liege=3 }"
		 "10={ key=d_duke holder=2 de_facto_liege=1 } 11={ key=c_duke holder=2 de_facto_liege=10 } 12={ key=c_subcount holder=3 de_facto_liege=10 }"
		 "20={ key=c_count holder=4 de_facto_liege=1 } 21={ key=b_baron holder=5 de_facto_liege=20 }"
		 "30={ key=d_first holder=6 de_facto_liege=1 } 31={ key=d_second holder=6 de_facto_liege=1 } 32={ key=c_stray holder=6 de_facto_liege=1 }"
		 "33={ key=c_first holder=6 de_facto_liege=30 } 34={ key=c_second holder=6 de_facto_liege=31 }"
		 "40={ key=c_nf_family holder=7 de_facto_liege=1 } 41={ key=d_empty holder=7 de_facto_liege=1 }",
		 "",
		 "");
	world.titles.filterIndependentTitles();
	world.titles.splitEveryVassal();

	// Duke 6's primary title is d_second, the first in his domain, so d_first and c_stray are ruled from it.
	EXPECT_THAT(world.independentNames(), testing::UnorderedElementsAre("k_realm", "d_duke", "c_subcount", "c_count", "d_second"));
	EXPECT_EQ("k_realm", world.title("d_duke")->getGeneratedLiege()->getName());
	EXPECT_EQ("d_duke", world.title("c_subcount")->getGeneratedLiege()->getName()); // nested, as in CK3.
	EXPECT_EQ("k_realm", world.title("c_count")->getGeneratedLiege()->getName());
	EXPECT_EQ("k_realm", world.title("d_second")->getGeneratedLiege()->getName());
	EXPECT_THAT(world.title("k_realm")->getGeneratedVassals(),
		 testing::UnorderedElementsAre(testing::Key("d_duke"), testing::Key("c_count"), testing::Key("d_second")));
	EXPECT_THAT(world.title("d_duke")->getGeneratedVassals(), testing::ElementsAre(testing::Key("c_subcount")));

	// What stays: the king's own land, the duke's own county, the baron's barony, the second duke's other titles.
	EXPECT_EQ("d_royal", world.title("c_royal")->getDFLiege()->getName());
	EXPECT_EQ("d_duke", world.title("c_duke")->getDFLiege()->getName());
	EXPECT_EQ("c_count", world.title("b_baron")->getDFLiege()->getName());
	EXPECT_EQ("d_second", world.title("d_first")->getDFLiege()->getName());
	EXPECT_EQ("d_second", world.title("c_stray")->getDFLiege()->getName());
	EXPECT_FALSE(world.title("c_subcount")->getDFLiege());
	EXPECT_FALSE(world.title("d_duke")->getDFLiege());

	world.titles.congregateDFCounties();
	EXPECT_THAT(world.title("d_second")->getOwnedDFCounties(),
		 testing::UnorderedElementsAre(testing::Key("c_first"), testing::Key("c_second"), testing::Key("c_stray")));
	EXPECT_THAT(world.title("d_duke")->getOwnedDFCounties(), testing::UnorderedElementsAre(testing::Key("c_duke")));
	EXPECT_THAT(world.title("k_realm")->getOwnedDFCounties(), testing::UnorderedElementsAre(testing::Key("c_king"), testing::Key("c_royal")));
}

TEST(CK3World_TitleProcessingTests, vassalsReleasedInsideTheEmpireStayInTheEmpire)
{
	// Kingdoms kept whole: Bohemia is a member, and so is its Margrave of Moravia once released. The Emperor's own count in Linz
	// too. France is no part of it.
	ProcessedWorld every(hreCharacters, hreTitles, hreClay, hreCounties);
	every.titles.flagHREProvinces("e_hre");
	every.titles.shatterHRE(false);
	every.titles.filterIndependentTitles();
	every.titles.splitEveryVassal();

	EXPECT_EQ("k_bohemia", every.title("d_moravia")->getGeneratedLiege()->getName());
	EXPECT_TRUE(every.title("d_moravia")->isInHRE());
	EXPECT_EQ("d_austria", every.title("c_linz")->getGeneratedLiege()->getName());
	EXPECT_TRUE(every.title("c_linz")->isInHRE());
	EXPECT_FALSE(every.title("k_france")->isInHRE());

	// Alfonso's own split does the same.
	ProcessedWorld dukes(hreCharacters, hreTitles, hreClay, hreCounties);
	dukes.titles.flagHREProvinces("e_hre");
	dukes.titles.shatterHRE(false);
	dukes.titles.filterIndependentTitles();
	dukes.titles.splitDukesAndUp();

	EXPECT_EQ("k_bohemia", dukes.title("d_moravia")->getGeneratedLiege()->getName());
	EXPECT_TRUE(dukes.title("d_moravia")->isInHRE());
}

TEST(CK3World_TitleProcessingTests, celestialEmpireIsHeldChina)
{
	ProcessedWorld held("1={ }", "1={ key=h_china holder=1 }", "", "");
	held.titles.flagCelestialEmpire();
	ASSERT_TRUE(held.titles.getCelestialTitle());
	EXPECT_EQ("h_china", held.titles.getCelestialTitle()->getName());

	ProcessedWorld unheld("1={ }", "1={ key=h_china }", "", "");
	unheld.titles.flagCelestialEmpire();
	EXPECT_FALSE(unheld.titles.getCelestialTitle());
}

TEST(CK3World_TitleProcessingTests, landlessIndependentsAreDropped)
{
	ProcessedWorld world("1={ landed_data={ domain={ 1 2 3 } } }", "1={ key=k_empty holder=1 } 2={ key=c_land holder=1 } 3={ key=d_land holder=1 }", "", "");
	world.titles.filterIndependentTitles();
	world.titles.congregateDFCounties();
	world.titles.filterLandlessTitles();

	EXPECT_THAT(world.independentNames(), testing::UnorderedElementsAre("c_land"));
}

TEST(CK3World_TitleProcessingTests, aForeignCrownOfTheRulerBecomesAPersonalUnionWithItsLand)
{
	// The king of Castile is king of Sicily and of Aragon too; the save gives none of the crowns a liege. Palermo's duke and
	// Messina's count are his vassals under Castile, on Sicilian de jure land; Toledo, Castilian, is his own. Aragon has no land
	// of his: no union there, just a title of the king of Castile.
	const std::string titles =
		 "1={ key=k_castile holder=1 } 2={ key=k_sicily holder=1 } 3={ key=k_aragon holder=1 }"
		 "10={ key=d_toledo holder=1 de_facto_liege=1 de_jure_liege=1 } 11={ key=c_toledo holder=1 de_facto_liege=10 de_jure_liege=10 }"
		 "20={ key=d_palermo holder=5 de_facto_liege=1 de_jure_liege=2 } 21={ key=c_palermo holder=5 de_facto_liege=20 de_jure_liege=20 }"
		 "22={ key=d_messina de_jure_liege=2 } 23={ key=c_messina holder=6 de_facto_liege=1 de_jure_liege=22 }";
	ProcessedWorld world(
		 "1={ landed_data={ domain={ 1 2 3 10 11 } government=feudal_government } } 5={ landed_data={ domain={ 20 21 } } } "
		 "6={ landed_data={ domain={ 23 } } }",
		 titles,
		 "",
		 "");
	world.titles.filterIndependentTitles();
	world.titles.formPersonalUnions([](const CK3::Title&) {
		return true;
	});
	world.titles.congregateDFCounties();
	world.titles.filterLandlessTitles();

	EXPECT_THAT(world.independentNames(), testing::UnorderedElementsAre("k_castile", "k_sicily"));
	EXPECT_EQ("k_sicily", world.title("d_palermo")->getDFLiege()->getName());
	EXPECT_EQ("k_sicily", world.title("c_messina")->getDFLiege()->getName());
	EXPECT_EQ("k_castile", world.title("k_aragon")->getDFLiege()->getName());
	EXPECT_THAT(world.title("k_sicily")->getOwnedDFCounties(), testing::UnorderedElementsAre(testing::Key("c_palermo"), testing::Key("c_messina")));
	EXPECT_THAT(world.title("k_castile")->getOwnedDFCounties(), testing::ElementsAre(testing::Key("c_toledo")));
}

TEST(CK3World_TitleProcessingTests, aRulersOtherTitlesJoinHisRealm)
{
	// The emperor of Spain is king of Castile, de jure part of his empire. The tribal king of Castile and Sicily isn't one for
	// unions. The duke of Dali holds Huichuan too. None of the secondary titles has a liege in the save, all end up in the realm.
	const std::string empireTitles =
		 "1={ key=e_spain holder=1 } 2={ key=k_castile holder=1 de_jure_liege=1 }"
		 "10={ key=d_toledo holder=5 de_facto_liege=2 de_jure_liege=2 } 11={ key=c_toledo holder=5 de_facto_liege=10 de_jure_liege=10 }"
		 "12={ key=c_madrid holder=1 de_facto_liege=1 de_jure_liege=1 }";
	ProcessedWorld empire("1={ landed_data={ domain={ 1 2 12 } government=feudal_government } } 5={ landed_data={ domain={ 10 11 } } }", empireTitles, "", "");
	empire.titles.filterIndependentTitles();
	empire.titles.formPersonalUnions([](const CK3::Title&) {
		return true;
	});
	EXPECT_THAT(empire.independentNames(), testing::ElementsAre("e_spain"));
	EXPECT_EQ("e_spain", empire.title("k_castile")->getDFLiege()->getName());

	const std::string tribalTitles =
		 "1={ key=k_castile holder=1 } 2={ key=k_sicily holder=1 }"
		 "20={ key=d_palermo holder=5 de_facto_liege=2 de_jure_liege=2 } 21={ key=c_palermo holder=5 de_facto_liege=20 de_jure_liege=20 }"
		 "12={ key=c_madrid holder=1 de_facto_liege=1 de_jure_liege=1 }";
	ProcessedWorld tribal("1={ landed_data={ domain={ 1 2 12 } government=tribal_government } } 5={ landed_data={ domain={ 20 21 } } }", tribalTitles, "", "");
	tribal.titles.filterIndependentTitles();
	tribal.titles.formPersonalUnions([](const CK3::Title& realm) {
		return realm.getHolderGovernment() != "tribal_government";
	});
	EXPECT_THAT(tribal.independentNames(), testing::ElementsAre("k_castile"));
	EXPECT_EQ("k_castile", tribal.title("k_sicily")->getDFLiege()->getName());

	const std::string daliTitles =
		 "1={ key=d_dali holder=1 } 2={ key=d_huichuan holder=1 }"
		 "11={ key=c_dali holder=1 de_facto_liege=1 de_jure_liege=1 } 21={ key=c_huichuan holder=1 de_facto_liege=2 de_jure_liege=2 }";
	ProcessedWorld dali("1={ landed_data={ domain={ 1 2 11 21 } government=feudal_government } }", daliTitles, "", "");
	dali.titles.filterIndependentTitles();
	dali.titles.formPersonalUnions([](const CK3::Title&) {
		return true;
	});
	dali.titles.congregateDFCounties();
	EXPECT_THAT(dali.independentNames(), testing::ElementsAre("d_dali"));
	EXPECT_THAT(dali.title("d_dali")->getOwnedDFCounties(), testing::UnorderedElementsAre(testing::Key("c_dali"), testing::Key("c_huichuan")));
}
