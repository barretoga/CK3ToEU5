#include "TitleTagMapper.h"
#include "CommonRegexes.h"
#include "Log.h"
#include "ParserHelpers.h"

void mappers::TitleTagMapper::loadMappingRules(const std::filesystem::path& filePath)
{
	Log(LogLevel::Info) << "-> Parsing title tag mapping rules.";
	registerKeys();
	parseFile(filePath);
	clearRegisteredKeywords();
	Log(LogLevel::Info) << "<> " << mappings.size() << " rules loaded.";
}

void mappers::TitleTagMapper::loadMappingRules(std::istream& theStream)
{
	registerKeys();
	parseStream(theStream);
	clearRegisteredKeywords();
}

void mappers::TitleTagMapper::registerKeys()
{
	registerKeyword("link", [this](std::istream& theStream) {
		const TitleTagMapping theMapping(theStream);
		if (theMapping.getEU5Tag().empty())
		{
			Log(LogLevel::Warning) << "Title-tag mapping for " << theMapping.getCK3Title() << " has no EU5 tag. Skipping.";
			return;
		}
		mappings.emplace_back(theMapping);
	});
	registerRegex(commonItems::catchallRegex, commonItems::ignoreItem);
}

void mappers::TitleTagMapper::registerTitle(const std::string& ck3Title, const std::string& eu5Tag)
{
	registeredTitleTags.emplace(ck3Title, eu5Tag);
	usedTags.insert(eu5Tag);
	tagOwners.emplace(eu5Tag, ck3Title);
}

bool mappers::TitleTagMapper::takeIfFree(const std::string& ck3Title, const std::string& eu5Tag, const std::string& why)
{
	if (const auto& ownerItr = tagOwners.find(eu5Tag); ownerItr != tagOwners.end())
	{
		// Worth a line: a realm that loses its tag loses the tag's events, decisions and advances with it.
		Log(LogLevel::Debug) << ck3Title << " would be " << eu5Tag << " by " << why << ", but " << ownerItr->second << " has it.";
		return false;
	}
	if (usedTags.contains(eu5Tag))
		return false;
	registerTitle(ck3Title, eu5Tag);
	return true;
}

std::optional<std::string> mappers::TitleTagMapper::getMappedTag(const std::string& ck3Title, const std::string& eu5Capital, const std::string& name)
{
	if (ck3Title.empty())
		return std::nullopt;

	// look up register
	if (const auto& registerItr = registeredTitleTags.find(ck3Title); registerItr != registeredTitleTags.end())
		return registerItr->second;

	// Attempt a capital match.
	if (!eu5Capital.empty())
		for (const auto& mapping: mappings)
			if (const auto& match = mapping.capitalMatch(eu5Capital); match && takeIfFree(ck3Title, *match, "its capital " + eu5Capital))
				return *match;

	// Attempt a title match.
	for (const auto& mapping: mappings)
		if (const auto& match = mapping.titleMatch(ck3Title); match && takeIfFree(ck3Title, *match, "title"))
			return *match;

	// Attempt a name match.
	if (const auto& nameItr = tagNames.find(name); !name.empty() && nameItr != tagNames.end() && takeIfFree(ck3Title, nameItr->second, "name"))
		return nameItr->second;

	return std::nullopt;
}

bool mappers::TitleTagMapper::claimTag(const std::string& ck3Title, const std::string& eu5Tag)
{
	if (ck3Title.empty() || eu5Tag.empty() || registeredTitleTags.contains(ck3Title) || usedTags.contains(eu5Tag))
		return false;
	registerTitle(ck3Title, eu5Tag);
	return true;
}

std::string mappers::TitleTagMapper::generateTagFor(const std::string& ck3Title)
{
	if (const auto& registerItr = registeredTitleTags.find(ck3Title); registerItr != registeredTitleTags.end())
		return registerItr->second;
	const auto generatedTag = generateNewTag();
	registerTitle(ck3Title, generatedTag);
	return generatedTag;
}

std::optional<std::string> mappers::TitleTagMapper::getTagForTitle(const std::string& ck3Title, const std::string& eu5Capital, const std::string& name)
{
	if (ck3Title.empty())
		return std::nullopt;
	if (const auto& match = getMappedTag(ck3Title, eu5Capital, name))
		return match;
	return generateTagFor(ck3Title);
}

std::string mappers::TitleTagMapper::generateNewTag()
{
	// Z00 to Z0Z, then Z10 ... Z9Z, then Y00 and so on down the alphabet. That's 360 tags per letter, and EU5 has no tags with
	// digits in them today, but a mod might, so we check everything we hand out against the reserved list.
	while (true)
	{
		const std::string tag{generatedTagPrefix, generatedTagMidfix, generatedTagSuffix};

		++generatedTagSuffix;
		if (generatedTagSuffix == ':') // :, 1 past 9
			generatedTagSuffix = 'A';	 // jump to A, go on to Z.
		if (generatedTagSuffix == '[') // [, 1 past Z
		{
			generatedTagSuffix = '0';
			++generatedTagMidfix;
			if (generatedTagMidfix == (generatedTagMidfixStart == '0' ? ':' : '['))
			{
				generatedTagMidfix = generatedTagMidfixStart;
				--generatedTagPrefix;
				if (generatedTagPrefix < 'A')
				{
					// Every count a country can take more than 9000 tags. Once the digits are spent, go round again with a letter in the
					// middle: ZA0 to ZZZ, then YA0 and down. EU5's own tags are all letters, and the reserved list keeps us off them.
					if (generatedTagMidfixStart != '0')
						throw std::runtime_error("TitleTagMapper ran out of generated tags. That's 33000+ countries, what did you do?");
					generatedTagMidfixStart = 'A';
					generatedTagMidfix = 'A';
					generatedTagPrefix = 'Z';
				}
			}
		}

		if (!reservedTags.contains(tag) && !usedTags.contains(tag))
			return tag;
	}
}
