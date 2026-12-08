#ifndef SHATTER_EMPIRES_MAPPER_H
#define SHATTER_EMPIRES_MAPPER_H
#include "Parser.h"
#include <filesystem>
#include <set>

// configurables/shatter_empires.txt: shatter_empires = { h_china e_mongolia ... }. Which empires (or hegemonies) break up when the configuration says
// "Custom". And keep_emperors = { e_byzantium ... }: empires that, shattered, keep their title and rank for the emperor's own land.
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
	[[nodiscard]] bool keepsEmperor(const std::string& empire) const { return keptEmpires.contains(empire); }

  private:
	void registerKeys();

	std::set<std::string> empires;
	std::set<std::string> keptEmpires;
};
} // namespace mappers

#endif // SHATTER_EMPIRES_MAPPER_H
