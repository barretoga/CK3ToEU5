#include "TitleTagMapper/TitleTagMapper.h"
#include "gtest/gtest.h"

TEST(Mappers_TitleTagMapperTests, EmptyTitleGivesNothing)
{
	mappers::TitleTagMapper mapper;

	EXPECT_FALSE(mapper.getTagForTitle(""));
}

TEST(Mappers_TitleTagMapperTests, TitleCanBeMatched)
{
	std::stringstream input;
	input << "link = { ck3 = k_sweden eu5 = SWE }";
	mappers::TitleTagMapper mapper;
	mapper.loadMappingRules(input);

	EXPECT_EQ("SWE", mapper.getTagForTitle("k_sweden"));
}

TEST(Mappers_TitleTagMapperTests, CapitalMatchGoesBeforeTitleMatch)
{
	std::stringstream input;
	input << "link = { ck3 = k_rus eu5 = RUS }\n";
	input << "link = { capitals = { moscow kolomna } eu5 = MOS }";
	mappers::TitleTagMapper mapper;
	mapper.loadMappingRules(input);

	EXPECT_EQ("MOS", mapper.getTagForTitle("k_rus", "kolomna"));
}

TEST(Mappers_TitleTagMapperTests, CapitalMismatchFallsThroughToTitle)
{
	std::stringstream input;
	input << "link = { capitals = { moscow } eu5 = MOS }\n";
	input << "link = { ck3 = k_rus eu5 = RUS }";
	mappers::TitleTagMapper mapper;
	mapper.loadMappingRules(input);

	EXPECT_EQ("RUS", mapper.getTagForTitle("k_rus", "novgorod"));
}

TEST(Mappers_TitleTagMapperTests, TitleKeepsItsTag)
{
	std::stringstream input;
	input << "link = { ck3 = k_sweden eu5 = SWE }";
	mappers::TitleTagMapper mapper;
	mapper.loadMappingRules(input);

	EXPECT_EQ("SWE", mapper.getTagForTitle("k_sweden"));
	EXPECT_EQ("SWE", mapper.getTagForTitle("k_sweden", "moscow"));
	EXPECT_EQ(1, mapper.getRegisteredTitleTags().size());
}

TEST(Mappers_TitleTagMapperTests, TakenTagMovesOnToTheNextLink)
{
	std::stringstream input;
	input << "link = { ck3 = c_boulogne eu5 = BOU }\n";
	input << "link = { ck3 = d_boulogne eu5 = BOU }\n";
	input << "link = { ck3 = d_boulogne eu5 = BLG }";
	mappers::TitleTagMapper mapper;
	mapper.loadMappingRules(input);

	EXPECT_EQ("BOU", mapper.getTagForTitle("c_boulogne"));
	EXPECT_EQ("BLG", mapper.getTagForTitle("d_boulogne"));
}

TEST(Mappers_TitleTagMapperTests, TakenCapitalTagFallsThroughToTitle)
{
	std::stringstream input;
	input << "link = { capitals = { moscow } eu5 = MOS }\n";
	input << "link = { ck3 = k_rus eu5 = RUS }";
	mappers::TitleTagMapper mapper;
	mapper.loadMappingRules(input);

	EXPECT_EQ("MOS", mapper.getTagForTitle("d_moskva", "moscow"));
	EXPECT_EQ("RUS", mapper.getTagForTitle("k_rus", "moscow"));
}

TEST(Mappers_TitleTagMapperTests, UnmappedTitlesGetGeneratedTags)
{
	mappers::TitleTagMapper mapper;

	EXPECT_EQ("Z00", mapper.getTagForTitle("d_one"));
	EXPECT_EQ("Z01", mapper.getTagForTitle("d_two"));
	EXPECT_EQ("Z00", mapper.getTagForTitle("d_one"));
}

TEST(Mappers_TitleTagMapperTests, TakenMappedTagGetsAGeneratedOne)
{
	std::stringstream input;
	input << "link = { ck3 = c_boulogne eu5 = BOU }\n";
	input << "link = { ck3 = d_boulogne eu5 = BOU }";
	mappers::TitleTagMapper mapper;
	mapper.loadMappingRules(input);

	EXPECT_EQ("BOU", mapper.getTagForTitle("c_boulogne"));
	EXPECT_EQ("Z00", mapper.getTagForTitle("d_boulogne"));
}

TEST(Mappers_TitleTagMapperTests, GeneratedTagsSkipReservedAndRegisteredTags)
{
	mappers::TitleTagMapper mapper;
	mapper.registerReservedTags({"Z00", "Z02"});
	mapper.registerTitle("k_manual", "Z03");

	EXPECT_EQ("Z01", mapper.getTagForTitle("d_one"));
	EXPECT_EQ("Z04", mapper.getTagForTitle("d_two"));
	EXPECT_EQ("Z03", mapper.getTagForTitle("k_manual"));
}

TEST(Mappers_TitleTagMapperTests, GeneratedTagsRollOverDigitsLettersAndPrefix)
{
	mappers::TitleTagMapper mapper;
	std::set<std::string> reserved;
	for (const auto midfix: std::string("0123456789"))
		for (const auto suffix: std::string("0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ"))
			reserved.insert(std::string{'Z', midfix, suffix});
	reserved.erase("Z0A");
	reserved.erase("Z10");
	mapper.registerReservedTags(reserved);

	EXPECT_EQ("Z0A", mapper.getTagForTitle("d_one"));
	EXPECT_EQ("Z10", mapper.getTagForTitle("d_two"));
	EXPECT_EQ("Y00", mapper.getTagForTitle("d_three"));
}

TEST(Mappers_TitleTagMapperTests, GeneratedTagsGoRoundAgainWithLettersOnceTheDigitsAreSpent)
{
	// Every vassal a country can take more than the 9360 digit tags. Then ZA0 and on.
	mappers::TitleTagMapper mapper;
	std::set<std::string> reserved;
	for (char prefix = 'A'; prefix <= 'Z'; ++prefix)
		for (const auto midfix: std::string("0123456789"))
			for (const auto suffix: std::string("0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ"))
				reserved.insert(std::string{prefix, midfix, suffix});
	reserved.insert("ZA0");
	mapper.registerReservedTags(reserved);

	EXPECT_EQ("ZA1", mapper.getTagForTitle("c_one"));
	EXPECT_EQ("ZA2", mapper.getTagForTitle("c_two"));
}

TEST(Mappers_TitleTagMapperTests, LinksWithoutTagAreSkipped)
{
	std::stringstream input;
	input << "link = { ck3 = k_sweden }\n";
	input << "link = { ck3 = k_sweden eu5 = SWE }";
	mappers::TitleTagMapper mapper;
	mapper.loadMappingRules(input);

	EXPECT_EQ(1, mapper.getMappings().size());
	EXPECT_EQ("SWE", mapper.getTagForTitle("k_sweden"));
}

TEST(Mappers_TitleTagMapperTests, AnUnmappedTitleTakesTheTagOfItsNamesake)
{
	// EU5 has a Tyrol of its own; a CK3 Tyrol becomes it, once. The second one, and one with no namesake, get new tags.
	std::stringstream input;
	input << "link = { ck3 = k_sweden eu5 = SWE }";
	mappers::TitleTagMapper mapper;
	mapper.loadMappingRules(input);
	mapper.registerTagNames({{"Tyrol", "TIR"}, {"Sweden", "SWE"}});

	EXPECT_EQ("SWE", mapper.getTagForTitle("k_sweden", "", "Sweden"));
	EXPECT_EQ("TIR", mapper.getTagForTitle("d_tyrol", "", "Tyrol"));
	EXPECT_EQ("Z00", mapper.getTagForTitle("c_tyrol", "", "Tyrol"));
	EXPECT_EQ("Z01", mapper.getTagForTitle("d_nowhere", "", "Nowhere"));
	EXPECT_EQ("Z02", mapper.getTagForTitle("d_svealand", "", "Sweden")); // SWE is taken
}

TEST(Mappers_TitleTagMapperTests, MappedTagNeverGenerates)
{
	std::stringstream input("link = { ck3 = k_sweden eu5 = SWE }");
	mappers::TitleTagMapper mapper;
	mapper.loadMappingRules(input);

	EXPECT_FALSE(mapper.getMappedTag("k_norway"));
	EXPECT_EQ("SWE", mapper.getMappedTag("k_sweden"));
	EXPECT_FALSE(mapper.getMappedTag("d_uppland", "", "Sweden")); // SWE is taken.
	EXPECT_EQ("Z00", mapper.generateTagFor("k_norway"));
	EXPECT_EQ("Z00", mapper.getMappedTag("k_norway")); // Registered now.
}

TEST(Mappers_TitleTagMapperTests, ATagCanBeClaimedOnceOnly)
{
	mappers::TitleTagMapper mapper;

	EXPECT_TRUE(mapper.claimTag("c_moskva", "MOS"));
	EXPECT_TRUE(mapper.isTagUsed("MOS"));
	EXPECT_FALSE(mapper.claimTag("d_moskva", "MOS"));
	EXPECT_FALSE(mapper.claimTag("c_moskva", "VLA")); // c_moskva has its tag already.
	EXPECT_EQ("MOS", mapper.getTagForTitle("c_moskva"));
}
