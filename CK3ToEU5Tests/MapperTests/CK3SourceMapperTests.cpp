#include "IAmHreMapper/IAmHreMapper.h"
#include "ShatterEmpiresMapper/ShatterEmpiresMapper.h"
#include "VassalSplitoffMapper/VassalSplitoffMapper.h"
#include "gtest/gtest.h"
#include <gmock/gmock-matchers.h>

TEST(Mappers_IAmHreMapperTests, hreDefaultsToHolyRomanEmpire)
{
	const mappers::IAmHreMapper mapper;
	EXPECT_EQ("e_hre", mapper.getHRE());
}

TEST(Mappers_IAmHreMapperTests, hreCanBeChosen)
{
	std::stringstream input;
	input << "# A comment\n";
	input << "hre_mechanics = e_byzantium\n";
	mappers::IAmHreMapper mapper;
	mapper.loadMappingRules(input);

	EXPECT_EQ("e_byzantium", mapper.getHRE());
}

TEST(Mappers_ShatterEmpiresMapperTests, empiresCanBeListed)
{
	std::stringstream input;
	input << "shatter_empires = { e_japan e_spain }\n";
	mappers::ShatterEmpiresMapper mapper;
	mapper.loadMappingRules(input);

	EXPECT_THAT(mapper.getEmpires(), testing::UnorderedElementsAre("e_japan", "e_spain"));
	EXPECT_TRUE(mapper.isEmpireShatterable("e_japan"));
	EXPECT_FALSE(mapper.isEmpireShatterable("e_hre"));
}

TEST(Mappers_ShatterEmpiresMapperTests, keptEmperorsCanBeListed)
{
	std::stringstream input;
	input << "shatter_empires = { e_japan }\n";
	input << "keep_emperors = { e_byzantium h_china }\n";
	mappers::ShatterEmpiresMapper mapper;
	mapper.loadMappingRules(input);

	EXPECT_TRUE(mapper.keepsEmperor("e_byzantium"));
	EXPECT_TRUE(mapper.keepsEmperor("h_china"));
	EXPECT_FALSE(mapper.keepsEmperor("e_japan"));
	EXPECT_FALSE(mapper.isEmpireShatterable("e_byzantium")); // keeping is not shattering.
}

TEST(Mappers_ShatterEmpiresMapperTests, nothingListedShattersNothing)
{
	const mappers::ShatterEmpiresMapper mapper;
	EXPECT_FALSE(mapper.isEmpireShatterable("e_japan"));
}

TEST(Mappers_VassalSplitoffMapperTests, sensitivityTurnsIntoFactor)
{
	const mappers::VassalSplitoffMapper defaultMapper;
	EXPECT_DOUBLE_EQ(1.0, defaultMapper.getFactor());

	std::stringstream input;
	input << "sensitivity = 200\n";
	mappers::VassalSplitoffMapper mapper;
	mapper.loadMappingRules(input);
	EXPECT_DOUBLE_EQ(0.5, mapper.getFactor());

	std::stringstream input2;
	input2 << "sensitivity = 50\n";
	mappers::VassalSplitoffMapper mapper2;
	mapper2.loadMappingRules(input2);
	EXPECT_DOUBLE_EQ(2.0, mapper2.getFactor());
}

TEST(Mappers_VassalSplitoffMapperTests, sillySensitivityIsIgnored)
{
	std::stringstream input;
	input << "sensitivity = 5000\n";
	mappers::VassalSplitoffMapper mapper;
	mapper.loadMappingRules(input);
	EXPECT_DOUBLE_EQ(1.0, mapper.getFactor());

	std::stringstream input2;
	input2 << "sensitivity = 0\n";
	mappers::VassalSplitoffMapper mapper2;
	mapper2.loadMappingRules(input2);
	EXPECT_DOUBLE_EQ(1.0, mapper2.getFactor());
}
