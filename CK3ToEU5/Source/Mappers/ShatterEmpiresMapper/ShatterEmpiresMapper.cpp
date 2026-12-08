#include "ShatterEmpiresMapper.h"
#include "CommonRegexes.h"
#include "Log.h"
#include "ParserHelpers.h"

void mappers::ShatterEmpiresMapper::loadMappingRules(const std::filesystem::path& filePath)
{
	Log(LogLevel::Info) << "-> Parsing shatterable empires.";
	registerKeys();
	parseFile(filePath);
	clearRegisteredKeywords();
	Log(LogLevel::Info) << "<> " << empires.size() << " empires may shatter.";
}

void mappers::ShatterEmpiresMapper::loadMappingRules(std::istream& theStream)
{
	registerKeys();
	parseStream(theStream);
	clearRegisteredKeywords();
}

void mappers::ShatterEmpiresMapper::registerKeys()
{
	registerKeyword("shatter_empires", [this](std::istream& theStream) {
		for (const auto& empire: commonItems::getStrings(theStream))
			empires.insert(empire);
	});
	registerKeyword("keep_emperors", [this](std::istream& theStream) {
		for (const auto& empire: commonItems::getStrings(theStream))
			keptEmpires.insert(empire);
	});
	registerRegex(commonItems::catchallRegex, commonItems::ignoreItem);
}
