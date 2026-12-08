#ifndef SHATTER_EMPIRES_MAPPER_H
#define SHATTER_EMPIRES_MAPPER_H
#include "Parser.h"
#include <filesystem>
#include <set>

// configurables/shatter_empires.txt: shatter_empires = { h_china e_mongolia ... }. Which empires (or hegemonies) break up when the configuration says
// "Custom".
namespace mappers
{
class ShatterEmpiresMapper: commonItems::parser
{
  public:
	ShatterEmpiresMapper() = default;
	void loadMappingRules(const std::filesystem::path& filePath);
	void loadMappingRules(std::istream& theStream);

	[[nodiscard]] bool isEmpireShatterable(const std::string& empire) const { return empires.contains(empire); }
	[[nodiscard]] const auto& getEmpires() const { return empires; }

  private:
	void registerKeys();

	std::set<std::string> empires;
};
} // namespace mappers

#endif // SHATTER_EMPIRES_MAPPER_H
