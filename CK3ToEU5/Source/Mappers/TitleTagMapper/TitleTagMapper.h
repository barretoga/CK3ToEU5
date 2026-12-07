#ifndef TITLE_TAG_MAPPER_H
#define TITLE_TAG_MAPPER_H
#include "Parser.h"
#include "TitleTagMapping.h"
#include <filesystem>
#include <map>
#include <set>

/* TitleTagMapper hands out an EU5 tag for every CK3 title that becomes a country. In order: a title we've already seen keeps its
 * tag; a capital match (tag_mappings.txt capitals = { ... }); a title match; an EU5 tag of the same name as the title (EU5 won't
 * have two countries called Tyrol); and failing all that a generated tag.
 * Every tag is handed out once - when the mapped tag is taken, the next matching link is tried, then generation.
 *
 * Generated tags look like Z00, Z01 ... Z0Z, Z10 ... and never collide with a tag EU5 already knows: the caller registers
 * every EU5 tag (setup countries, formables, whatever else it loaded) through registerReservedTags() before asking.
 */

namespace mappers
{
class TitleTagMapper: commonItems::parser
{
  public:
	TitleTagMapper() = default;
	void loadMappingRules(const std::filesystem::path& filePath);
	void loadMappingRules(std::istream& theStream);

	void registerReservedTags(const std::set<std::string>& eu5Tags) { reservedTags.insert(eu5Tags.begin(), eu5Tags.end()); }
	void registerTitle(const std::string& ck3Title, const std::string& eu5Tag);
	// EU5's tags by their English names. Of two tags with one name, the first registered keeps it.
	void registerTagNames(const std::map<std::string, std::string>& tagsByName) { tagNames.insert(tagsByName.begin(), tagsByName.end()); }

	// Only fails on an empty title. Failure is not an option otherwise!
	[[nodiscard]] std::optional<std::string> getTagForTitle(const std::string& ck3Title, const std::string& eu5Capital = {}, const std::string& name = {});

	[[nodiscard]] const auto& getRegisteredTitleTags() const { return registeredTitleTags; }
	[[nodiscard]] const auto& getMappings() const { return mappings; }

  private:
	void registerKeys();
	[[nodiscard]] std::string generateNewTag();

	std::vector<TitleTagMapping> mappings;
	std::map<std::string, std::string> registeredTitleTags; // We store already mapped countries here.
	std::set<std::string> usedTags;								  // Tags we handed out.
	std::map<std::string, std::string> tagNames;				  // English name -> EU5 tag
	std::set<std::string> reservedTags;							  // Tags EU5 already has. Generated tags stay away from these.

	char generatedTagPrefix = 'Z';
	char generatedTagMidfix = '0';
	char generatedTagMidfixStart = '0'; // '0' for the digit pass, 'A' for the letter pass after it.
	char generatedTagSuffix = '0';
};
} // namespace mappers

#endif // TITLE_TAG_MAPPER_H
