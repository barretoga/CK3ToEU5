#include "CharacterManager/CK3Character.h"
#include "Color.h"
#include "ConfederationManager/ConfederationManager.h"
#include "CountryManager/EU5Country.h"
#include "DiplomacyManager/DiplomacyManager.h"
#include "MilitaryManager/MilitaryManager.h"
#include "TitleManager/Title.h"
#include "gtest/gtest.h"
#include <gmock/gmock-matchers.h>

TEST(EU5World_DiplomacyManagerTests, aFreeRealmCanBecomeASubject)
{
	EXPECT_TRUE(EU5::DiplomacyManager::canBecomeSubject("BUR", "FRA", {}));
}

TEST(EU5World_DiplomacyManagerTests, nobodyIsTheirOwnOverlord)
{
	EXPECT_FALSE(EU5::DiplomacyManager::canBecomeSubject("FRA", "FRA", {}));
	EXPECT_FALSE(EU5::DiplomacyManager::canBecomeSubject("FRA", "", {}));
}

TEST(EU5World_DiplomacyManagerTests, oneOverlordIsEnough)
{
	EXPECT_FALSE(EU5::DiplomacyManager::canBecomeSubject("BUR", "ENG", {{"BUR", "FRA"}}));
}

TEST(EU5World_DiplomacyManagerTests, noOverlordAnswersToItsOwnSubject)
{
	// FRA over BUR over NEV: NEV can't make FRA its tributary.
	EXPECT_FALSE(EU5::DiplomacyManager::canBecomeSubject("FRA", "NEV", {{"BUR", "FRA"}, {"NEV", "BUR"}}));
	EXPECT_TRUE(EU5::DiplomacyManager::canBecomeSubject("ENG", "NEV", {{"BUR", "FRA"}, {"NEV", "BUR"}}));
}

namespace
{
std::shared_ptr<EU5::Country> makeRealm(const std::string& tag,
	 const long long rulerID,
	 const std::set<std::string>& locations,
	 const std::string& capital = "")
{
	std::stringstream characterInput;
	std::stringstream titleInput("key=k_" + tag);
	auto title = std::make_shared<CK3::Title>(titleInput, rulerID, commonItems::Color::Factory());
	title->setHolder(std::make_shared<CK3::Character>(characterInput, rulerID));
	auto country = std::make_shared<EU5::Country>(tag);
	country->setSourceTitle(title);
	country->setLocations(locations);
	country->getDetails().capital = capital;
	return country;
}

std::shared_ptr<CK3::Title> makeTitle(const long long ID, const std::shared_ptr<CK3::Title>& djLiege = nullptr)
{
	std::stringstream input;
	auto title = std::make_shared<CK3::Title>(input, ID, commonItems::Color::Factory());
	if (djLiege)
		title->setDJLiege(djLiege);
	return title;
}
} // namespace

TEST(EU5World_DiplomacyManagerTests, warSidesAreLeaderThenSubjectsAndAllies)
{
	CK3::War sourceWar;
	sourceWar.attacker = 7;
	sourceWar.defender = 9;
	sourceWar.attackers = {8, 7, 11};
	sourceWar.defenders = {12, 9, 13}; // 13 rules nothing that made it.
	const std::map<long long, std::string> characterTags{{7, "CAS"}, {8, "LEO"}, {9, "ARA"}, {11, "NAV"}, {12, "VAL"}};
	const std::map<std::string, std::string> overlords{{"LEO", "CAS"}, {"VAL", "ARA"}};

	const auto& war = EU5::DiplomacyManager::buildWar(sourceWar, characterTags, overlords);

	ASSERT_TRUE(war);
	EXPECT_THAT(war->attackers,
		 testing::ElementsAre(EU5::WarParticipant{"CAS", "Instigator", "", ""},
			  EU5::WarParticipant{"LEO", "Subject", "CAS", ""},
			  EU5::WarParticipant{"NAV", "Scripted", "CAS", "alliance"}));
	EXPECT_THAT(war->defenders, testing::ElementsAre(EU5::WarParticipant{"ARA", "Target", "", ""}, EU5::WarParticipant{"VAL", "Subject", "ARA", ""}));
}

TEST(EU5World_DiplomacyManagerTests, aRealmsOwnWarsStayInCK3)
{
	CK3::War rebellion;
	rebellion.attacker = 8;
	rebellion.defender = 7;
	rebellion.attackers = {8};
	rebellion.defenders = {7};
	EXPECT_FALSE(EU5::DiplomacyManager::buildWar(rebellion, {{7, "CAS"}, {8, "LEO"}}, {{"LEO", "CAS"}}));

	// Two rulers of one realm, one on each side: that realm fights neither, and here nobody is left to attack.
	CK3::War split;
	split.attacker = 7;
	split.defender = 9;
	split.attackers = {7};
	split.defenders = {9, 17};
	EXPECT_FALSE(EU5::DiplomacyManager::buildWar(split, {{7, "CAS"}, {9, "ARA"}, {17, "CAS"}}, {}));

	// Nobody of the attackers is a country.
	CK3::War landless;
	landless.attacker = 5;
	landless.defender = 9;
	landless.attackers = {5};
	landless.defenders = {9};
	EXPECT_FALSE(EU5::DiplomacyManager::buildWar(landless, {{9, "ARA"}}, {}));
}

TEST(EU5World_DiplomacyManagerTests, truceMonthsAreWholeMonthsLeft)
{
	EXPECT_EQ(0, EU5::DiplomacyManager::monthsLeft(date("1326.1.12"), date("1326.1.12")));
	EXPECT_EQ(0, EU5::DiplomacyManager::monthsLeft(date("1326.1.12"), date("1320.1.1")));
	EXPECT_EQ(1, EU5::DiplomacyManager::monthsLeft(date("1326.1.12"), date("1326.1.20")));
	EXPECT_EQ(26, EU5::DiplomacyManager::monthsLeft(date("1326.1.12"), date("1328.3.12")));
	EXPECT_EQ(25, EU5::DiplomacyManager::monthsLeft(date("1326.1.12"), date("1328.3.11")));
}

TEST(EU5World_DiplomacyManagerTests, warsTrucesAndAlliancesCarryOverBetweenRealms)
{
	// Castile wants the duchy of 200, which Aragon holds a county of; Navarre is Castile's ally. Portugal and Aragon have a truce,
	// Castile and Aragon one too, but they are at war now. Leon is Castile's vassal and allied to Portugal: it can't be.
	const auto duchy = makeTitle(200);
	const auto otherDuchy = makeTitle(300);
	const std::map<std::string, std::shared_ptr<CK3::Title>> sourceCounties{{"zaragoza", makeTitle(201, otherDuchy)},
		 {"valencia", makeTitle(202, duchy)},
		 {"lisboa", makeTitle(301, otherDuchy)}};
	const std::map<std::string, std::shared_ptr<EU5::Country>> countries{{"CAS", makeRealm("CAS", 7, {"toledo"}, "toledo")},
		 {"ARA", makeRealm("ARA", 9, {"valencia", "zaragoza"}, "zaragoza")},
		 {"NAV", makeRealm("NAV", 11, {"pamplona"})},
		 {"POR", makeRealm("POR", 12, {"lisboa"}, "lisboa")},
		 {"LEO", makeRealm("LEO", 8, {"leon"})}};
	countries.at("LEO")->getSourceTitle()->setGeneratedLiege(countries.at("CAS")->getSourceTitle());

	CK3::MilitaryManager military;
	std::stringstream wars(
		 "active_wars={ 1={ attacker={ participants={ { character=7 } { character=11 } } } defender={ participants={ { character=9 } } } "
		 "start_date=1320.6.1 casus_belli={ targeted_titles={ 200 } attacker=7 defender=9 } } "
		 "2={ attacker={ participants={ { character=12 } } } defender={ participants={ { character=7 } } } start_date=1326.6.1 "
		 "casus_belli={ targeted_titles={ 999 } attacker=12 defender=7 } } }");
	std::stringstream relations(
		 "active_relations={ { first=7 second=11 alliances={ { allied_through_0=7 } } } { first=8 second=12 alliances={ { allied_through_0=8 } } } "
		 "{ first=12 second=9 truce_0={ date=1328.3.12 } } { first=7 second=9 truce_1={ date=1330.1.1 } } }");
	military.loadWars(wars);
	military.loadRelations(relations);

	EU5::DiplomacyManager diplomacy;
	diplomacy.importSubjects(countries, date("1337.4.1"));
	diplomacy.importWars(countries, military, sourceCounties, date("1326.1.12"), date("1337.4.1"));
	diplomacy.importAlliances(countries, military);
	diplomacy.importTruces(countries, military, date("1326.1.12"), date("1337.4.1"));

	ASSERT_EQ(2, diplomacy.getWars().size());
	const auto& conquest = diplomacy.getWars()[0];
	EXPECT_EQ("valencia", conquest.targetLocation);
	EXPECT_EQ(date("1331.6.1"), conquest.startDate); // eleven years on, like the start.
	EXPECT_EQ(date("1337.3.1"), conquest.actionDate);
	EXPECT_EQ(2, conquest.attackers.size());
	const auto& lateWar = diplomacy.getWars()[1];
	EXPECT_EQ("toledo", lateWar.targetLocation);		// nothing of 999 is Castile's, so its capital.
	EXPECT_EQ(date("1337.3.1"), lateWar.startDate); // it would start after the action; it can't.

	EXPECT_THAT(diplomacy.getAgreements(), testing::Contains(EU5::Agreement{"scripted_mutual", "CAS", "NAV", "", std::nullopt, "alliance"}));
	EXPECT_EQ(2, diplomacy.getAgreements().size()); // Leon's vassalage, Castile and Navarre.

	EXPECT_THAT(diplomacy.getTruces(), testing::ElementsAre(EU5::Truce{"ARA", "POR", date("1337.3.1"), 27}));
}

TEST(EU5World_DiplomacyManagerTests, withoutACelestialEmperorTheFallbackCityDecides)
{
	const std::map<std::string, std::shared_ptr<EU5::Country>> countries{{"YUA", makeRealm("YUA", 1, {"dadu"})}, {"SNG", makeRealm("SNG", 2, {"shangyuan"})}};

	EU5::DiplomacyManager beijing;
	beijing.importMiddleKingdom(nullptr, countries, "dadu");
	ASSERT_EQ(1, beijing.getInternationalOrganizations().size());
	EXPECT_EQ("YUA", beijing.getInternationalOrganizations()[0].leader);

	EU5::DiplomacyManager nanjing;
	nanjing.importMiddleKingdom(nullptr, countries, "shangyuan");
	ASSERT_EQ(1, nanjing.getInternationalOrganizations().size());
	EXPECT_EQ("SNG", nanjing.getInternationalOrganizations()[0].leader);

	EU5::DiplomacyManager nobody;
	nobody.importMiddleKingdom(nullptr, countries);
	EXPECT_TRUE(nobody.getInternationalOrganizations().empty());
}

TEST(EU5World_DiplomacyManagerTests, tribalConfederationsKeepTheirTribes)
{
	// Confederation 1 has three tribes and a feudal member; confederation 2 would have only one tribe left; the league isn't one.
	std::map<std::string, std::shared_ptr<EU5::Country>> countries{{"KIP", makeRealm("KIP", 1, {"a"})},
		 {"CUM", makeRealm("CUM", 2, {"b"})},
		 {"PEC", makeRealm("PEC", 3, {"c"})},
		 {"HUN", makeRealm("HUN", 4, {"d"})},
		 {"BUL", makeRealm("BUL", 5, {"e"})},
		 {"VEN", makeRealm("VEN", 6, {"f"})},
		 {"GEN", makeRealm("GEN", 7, {"g"})}};
	for (const auto& tag: {"KIP", "CUM", "PEC", "BUL", "VEN", "GEN"})
		countries.at(tag)->getDetails().governmentType = "tribe";
	countries.at("HUN")->getDetails().governmentType = "monarchy";

	std::stringstream input(
		 "database={ 1={ type=nomadic_confederation name=\"Cuman Confederation\" members={ 1 2 4 3 } } 2={ type=nomadic_confederation members={ 5 4 } } "
		 "3={ type=trade_league members={ 6 7 } } }");
	CK3::ConfederationManager confederationManager;
	confederationManager.loadConfederations(input, commonItems::Color::Factory());

	EU5::DiplomacyManager diplomacy;
	diplomacy.importTribalConfederations(confederationManager, countries, date("1337.4.1"));

	ASSERT_EQ(1, diplomacy.getInternationalOrganizations().size());
	const auto& confederation = diplomacy.getInternationalOrganizations()[0];
	EXPECT_EQ("tribal_confederation", confederation.type);
	EXPECT_THAT(confederation.members, testing::ElementsAre("KIP", "CUM", "PEC"));
	EXPECT_EQ(date("1337.4.1"), confederation.creationDate);
}

TEST(EU5World_DiplomacyManagerTests, rulersRivalriesFriendshipsAndGrudgesCarryOverBetweenTheirRealms)
{
	// Castile's king rivals Aragon's and befriends Navarre's; Portugal's king holds a grudge against Castile's. Leon is Castile's vassal
	// and its lord rivals Portugal's: a subject leaves rivalries to its overlord. Castile's king and his own steward (no realm) are
	// rivals too, which is nobody else's business.
	const std::map<std::string, std::shared_ptr<EU5::Country>> countries{{"CAS", makeRealm("CAS", 7, {"toledo"})},
		 {"ARA", makeRealm("ARA", 9, {"zaragoza"})},
		 {"NAV", makeRealm("NAV", 11, {"pamplona"})},
		 {"POR", makeRealm("POR", 12, {"lisboa"})},
		 {"LEO", makeRealm("LEO", 8, {"leon"})}};
	countries.at("LEO")->getSourceTitle()->setGeneratedLiege(countries.at("CAS")->getSourceTitle());

	CK3::MilitaryManager military;
	std::stringstream opinions(
		 "active_opinions={ { owner=7 target=9 scripted_relations={ rival={ flags=\"AA==\" } } } "
		 "{ owner=11 target=7 scripted_relations={ best_friend={ } } } { owner=12 target=7 scripted_relations={ grudge={ } } } "
		 "{ owner=8 target=12 scripted_relations={ rival={ } } } { owner=7 target=99 scripted_relations={ rival={ } } } }");
	military.loadOpinions(opinions);
	std::stringstream rules(
		 "link = { eu5 = rival ck3 = rival ck3 = nemesis }\n"
		 "link = { eu5 = opinion_good_relations ck3 = friend ck3 = best_friend }\n"
		 "link = { eu5 = opinion_angry ck3 = grudge one_way = yes }\n");
	mappers::RelationMapper relationMapper;
	relationMapper.loadMappingRules(rules);

	EU5::DiplomacyManager diplomacy;
	diplomacy.importSubjects(countries, date("1337.4.1"));
	diplomacy.importRelations(countries, military, relationMapper);

	EXPECT_THAT(diplomacy.getRivalries(), testing::UnorderedElementsAre(EU5::Rivalry{"CAS", "ARA"}, EU5::Rivalry{"ARA", "CAS"}));
	EXPECT_THAT(diplomacy.getOpinions(),
		 testing::UnorderedElementsAre(EU5::Opinion{"NAV", "CAS", "opinion_good_relations"},
			  EU5::Opinion{"CAS", "NAV", "opinion_good_relations"},
			  EU5::Opinion{"POR", "CAS", "opinion_angry"}));
}

TEST(EU5World_DiplomacyManagerTests, overlordsThatMayNotHoldVassalsHoldSamantas)
{
	// EU5 lets no country with the samanta advance (Indian cultures) hold vassals: theirs are samantas. Nested subjects keep
	// their own overlord's kind.
	const std::map<std::string, std::shared_ptr<EU5::Country>> countries{{"DEL", makeRealm("DEL", 1, {"delhi"})},
		 {"MEW", makeRealm("MEW", 2, {"chittor"})},
		 {"ROM", makeRealm("ROM", 3, {"roma"})},
		 {"TUS", makeRealm("TUS", 4, {"firenze"})},
		 {"PIS", makeRealm("PIS", 5, {"pisa"})}};
	countries.at("DEL")->getDetails().culture = "hindustani";
	countries.at("ROM")->getDetails().culture = "roman";
	countries.at("MEW")->getSourceTitle()->setGeneratedLiege(countries.at("DEL")->getSourceTitle());
	countries.at("TUS")->getSourceTitle()->setGeneratedLiege(countries.at("ROM")->getSourceTitle());
	countries.at("PIS")->getSourceTitle()->setGeneratedLiege(countries.at("TUS")->getSourceTitle());

	EU5::DiplomacyManager diplomacy;
	diplomacy.importSubjects(countries, date("1337.4.1"), [](const EU5::Country& overlord) {
		return overlord.getDetails().culture == "hindustani";
	});

	EXPECT_THAT(diplomacy.getAgreements(),
		 testing::UnorderedElementsAre(EU5::Agreement{"dependency", "DEL", "MEW", "samanta", date("1337.4.1")},
			  EU5::Agreement{"dependency", "ROM", "TUS", "vassal", date("1337.4.1")},
			  EU5::Agreement{"dependency", "TUS", "PIS", "vassal", date("1337.4.1")}));
}

TEST(EU5World_DiplomacyManagerTests, tributariesAreTributariesSettledOrNot)
{
	// A CK3 tributary is an EU5 tributary whatever the governments, as in EU5's own 1337 setup, and an Indian overlord's too.
	const std::map<std::string, std::shared_ptr<EU5::Country>> countries{{"BYZ", makeRealm("BYZ", 1, {"constantinople"})},
		 {"ALN", makeRealm("ALN", 2, {"alania"})},
		 {"SER", makeRealm("SER", 3, {"beograd"})},
		 {"GOL", makeRealm("GOL", 4, {"sarai"})},
		 {"RYA", makeRealm("RYA", 5, {"ryazan"})},
		 {"DEL", makeRealm("DEL", 6, {"delhi"})},
		 {"MEW", makeRealm("MEW", 7, {"chittor"})}};
	countries.at("BYZ")->getDetails().governmentType = "monarchy";
	countries.at("ALN")->getDetails().governmentType = "tribe";
	countries.at("SER")->getDetails().governmentType = "monarchy";
	countries.at("GOL")->getDetails().governmentType = "steppe_horde";
	countries.at("RYA")->getDetails().governmentType = "monarchy";
	countries.at("DEL")->getDetails().governmentType = "monarchy";
	countries.at("DEL")->getDetails().culture = "hindustani";
	countries.at("MEW")->getDetails().governmentType = "monarchy";

	const auto suzerainOf = [&countries](const std::string& tag) {
		std::stringstream input("landed_data={ domain={ 1 } }");
		auto suzerain = std::make_shared<CK3::Character>(input, 100);
		suzerain->getDomain()->setDomain({countries.at(tag)->getSourceTitle()});
		return suzerain;
	};
	for (const auto& [tributary, overlord]: std::map<std::string, std::string>{{"ALN", "BYZ"}, {"SER", "BYZ"}, {"RYA", "GOL"}, {"MEW", "DEL"}})
		countries.at(tributary)->getSourceTitle()->getHolder()->setSuzerain(suzerainOf(overlord));

	EU5::DiplomacyManager diplomacy;
	diplomacy.importSubjects(countries, date("1337.4.1"), [](const EU5::Country& overlord) {
		return overlord.getDetails().culture == "hindustani";
	});

	EXPECT_THAT(diplomacy.getAgreements(),
		 testing::UnorderedElementsAre(EU5::Agreement{"dependency", "BYZ", "ALN", "tributary", date("1337.4.1")},
			  EU5::Agreement{"dependency", "BYZ", "SER", "tributary", date("1337.4.1")},
			  EU5::Agreement{"dependency", "GOL", "RYA", "tributary", date("1337.4.1")},
			  EU5::Agreement{"dependency", "DEL", "MEW", "tributary", date("1337.4.1")}));
}

TEST(EU5World_DiplomacyManagerTests, aSuzerainWhosePrimaryTitleIsNoCountryStillGetsHisTributaries)
{
	// Moscow's prince has no domain the converter knows as a country, but he rules MOS: his tributaries are MOS's.
	const std::map<std::string, std::shared_ptr<EU5::Country>> countries{{"MOS", makeRealm("MOS", 1, {"moscow"})},
		 {"RYA", makeRealm("RYA", 2, {"ryazan"})}};
	countries.at("RYA")->getSourceTitle()->getHolder()->setSuzerain(countries.at("MOS")->getSourceTitle()->getHolder());

	EU5::DiplomacyManager diplomacy;
	diplomacy.importSubjects(countries, date("1337.4.1"));

	EXPECT_THAT(diplomacy.getAgreements(), testing::ElementsAre(EU5::Agreement{"dependency", "MOS", "RYA", "tributary", date("1337.4.1")}));
}

TEST(EU5World_DiplomacyManagerTests, italiansSideWithThePopeOrTheEmperor)
{
	// Who may join: Italians. Imperial Italians are Ghibellines, the rest and the Pope Guelphs; the Emperor joins neither; the
	// biggest leads.
	const std::map<std::string, std::shared_ptr<EU5::Country>> countries{{"PAP", makeRealm("PAP", 1, {"roma", "viterbo"})},
		 {"NAP", makeRealm("NAP", 2, {"napoli", "salerno", "bari"})},
		 {"MLO", makeRealm("MLO", 3, {"milano", "pavia"})},
		 {"PIS", makeRealm("PIS", 4, {"pisa"})},
		 {"HAB", makeRealm("HAB", 5, {"verona"})},
		 {"FRA", makeRealm("FRA", 6, {"paris"})}};
	countries.at("PAP")->getSourceTitle()->setThePope();
	countries.at("MLO")->getSourceTitle()->setInHRE();
	countries.at("PIS")->getSourceTitle()->setInHRE();
	countries.at("HAB")->getSourceTitle()->setHREEmperor();
	const std::set<std::string> italians{"PAP", "NAP", "MLO", "PIS", "HAB"};

	EU5::DiplomacyManager diplomacy;
	diplomacy.importGuelphsAndGhibellines(countries, [&italians](const EU5::Country& country) {
		return italians.contains(country.getTag());
	});

	ASSERT_EQ(2, diplomacy.getInternationalOrganizations().size());
	const auto& guelphs = diplomacy.getInternationalOrganizations()[0];
	EXPECT_EQ("guelphs_io", guelphs.type);
	EXPECT_THAT(guelphs.members, testing::UnorderedElementsAre("PAP", "NAP"));
	EXPECT_EQ("NAP", guelphs.leader);
	const auto& ghibellines = diplomacy.getInternationalOrganizations()[1];
	EXPECT_EQ("ghibellines_io", ghibellines.type);
	EXPECT_THAT(ghibellines.members, testing::UnorderedElementsAre("MLO", "PIS"));
	EXPECT_EQ("MLO", ghibellines.leader);
}

TEST(EU5World_DiplomacyManagerTests, noItaliansNoFactions)
{
	const std::map<std::string, std::shared_ptr<EU5::Country>> countries{{"FRA", makeRealm("FRA", 6, {"paris"})}};
	EU5::DiplomacyManager diplomacy;
	diplomacy.importGuelphsAndGhibellines(countries, [](const EU5::Country&) {
		return false;
	});
	EXPECT_TRUE(diplomacy.getInternationalOrganizations().empty());
}

