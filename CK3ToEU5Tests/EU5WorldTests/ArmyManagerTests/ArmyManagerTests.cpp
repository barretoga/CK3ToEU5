#include "ArmyManager/ArmyManager.h"
#include "CharacterManager/CK3Character.h"
#include "CountryManager/EU5Country.h"
#include "MilitaryManager/MilitaryManager.h"
#include "TitleManager/Title.h"
#include "gtest/gtest.h"
#include <gmock/gmock-matchers.h>

namespace
{
std::shared_ptr<EU5::Country> makeCountry(const std::string& tag,
	 const long long holderID,
	 const std::string& capital,
	 const std::string& government = "monarchy")
{
	std::stringstream characterInput;
	const auto holder = std::make_shared<CK3::Character>(characterInput, holderID);
	auto title = std::make_shared<CK3::Title>();
	title->setHolder(holder);
	auto country = std::make_shared<EU5::Country>(tag);
	country->setSourceTitle(title);
	country->getDetails().capital = capital;
	country->getDetails().governmentType = government;
	return country;
}
} // namespace

TEST(EU5World_ArmyManagerTests, aThousandMenMakeASubunit)
{
	EXPECT_EQ(0, EU5::ArmyManager::menToSubunits(0));
	EXPECT_EQ(1, EU5::ArmyManager::menToSubunits(120)); // a war band is still an army.
	EXPECT_EQ(2, EU5::ArmyManager::menToSubunits(2400));
	EXPECT_EQ(3, EU5::ArmyManager::menToSubunits(2500));
	EXPECT_EQ(EU5::ArmyManager::maxSubunits, EU5::ArmyManager::menToSubunits(250000));
}

TEST(EU5World_ArmyManagerTests, hordesRideInsteadOfMarching)
{
	EXPECT_EQ("a_footmen", EU5::ArmyManager::pickUnitType("monarchy"));
	EXPECT_EQ("a_horsemen", EU5::ArmyManager::pickUnitType("steppe_horde"));
}

TEST(EU5World_ArmyManagerTests, onlyThoseAtWarWithMenInTheFieldGetArmies)
{
	CK3::MilitaryManager military;
	std::stringstream units("1={ owner=1 } 2={ owner=2 } 3={ owner=4 }");
	std::stringstream armies(
		 "army_regiments={ 1={ cached={ current=3000 } army=1 } 2={ cached={ current=5000 } army=2 } 3={ cached={ current=800 } army=3 } }"
		 "armies={ 1={ unit=1 } 2={ unit=2 } 3={ unit=3 } }");
	std::stringstream wars("active_wars={ 1={ attacker={ participants={ { character=1 } } } defender={ participants={ { character=3 } { character=4 } } } } }");
	military.loadUnits(units);
	military.loadArmies(armies);
	military.loadWars(wars);

	const std::map<std::string, std::shared_ptr<EU5::Country>> countries{
		 {"FRA", makeCountry("FRA", 1, "paris")},						 // at war, 3000 men.
		 {"ENG", makeCountry("ENG", 2, "london")},					 // 5000 men, but at peace.
		 {"SCO", makeCountry("SCO", 3, "edinburgh")},				 // at war, nobody raised.
		 {"GOL", makeCountry("GOL", 4, "sarai", "steppe_horde")}, // at war, a horde.
		 {"NAV", makeCountry("NAV", 1, "")},							 // no capital to muster in.
	};
	EU5::ArmyManager armyManager;
	armyManager.importArmies(countries, military);

	ASSERT_EQ(2, armyManager.getArmies().size());
	const auto& gol = armyManager.getArmies()[1];
	EXPECT_EQ("GOL", gol.tag);
	EXPECT_EQ("sarai", gol.location);
	EXPECT_EQ("a_horsemen", gol.unitType);
	EXPECT_EQ(1, gol.subunits);
	const auto& fra = armyManager.getArmies()[0];
	EXPECT_EQ("FRA", fra.tag);
	EXPECT_EQ("paris", fra.location);
	EXPECT_EQ("a_footmen", fra.unitType);
	EXPECT_EQ(3, fra.subunits);
}

TEST(EU5World_ArmyManagerTests, hordesAlwaysHaveTheirHost)
{
	// An army-based country lives in its army: a horde at peace still gets one, and one at war at least as big.
	CK3::MilitaryManager military;
	std::stringstream units("1={ owner=2 }");
	std::stringstream armies("army_regiments={ 1={ cached={ current=3000 } army=1 } } armies={ 1={ unit=1 } }");
	std::stringstream wars("active_wars={ 1={ attacker={ participants={ { character=2 } } } defender={ participants={ { character=3 } } } } }");
	military.loadUnits(units);
	military.loadArmies(armies);
	military.loadWars(wars);

	const std::map<std::string, std::shared_ptr<EU5::Country>> countries{{"GLH", makeCountry("GLH", 1, "sarai", "steppe_horde")},
		 {"CHG", makeCountry("CHG", 2, "almaliq", "steppe_horde")},
		 {"KAZ", makeCountry("KAZ", 4, "kazan")}};
	countries.at("GLH")->getDetails().countryType = "army";
	countries.at("CHG")->getDetails().countryType = "army";

	EU5::ArmyManager armyManager;
	armyManager.importArmies(countries, military);

	ASSERT_EQ(2, armyManager.getArmies().size()); // KAZ is at peace and no horde.
	const auto& chg = armyManager.getArmies()[0];	 // at war with 3000 men, but a horde's host is bigger.
	EXPECT_EQ("CHG", chg.tag);
	EXPECT_EQ("a_horsemen", chg.unitType);
	EXPECT_EQ(EU5::ArmyManager::hordeSubunits, chg.subunits);
	const auto& glh = armyManager.getArmies()[1]; // at peace.
	EXPECT_EQ("GLH", glh.tag);
	EXPECT_EQ("sarai", glh.location);
	EXPECT_EQ(EU5::ArmyManager::hordeSubunits, glh.subunits);
}

