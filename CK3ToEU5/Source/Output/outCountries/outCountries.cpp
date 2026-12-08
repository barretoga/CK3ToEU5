#include "outCountries.h"
#include "CommonFunctions.h"
#include "outFile.h"
#include "outSetup/outSetup.h"
#include <ranges>

namespace
{
void outList(std::ostream& output, const std::string& key, const auto& items, const std::string& indent)
{
	if (items.empty())
		return;
	output << indent << key << " = {";
	for (const auto& item: items)
		output << " " << item;
	output << " }\n";
}

void outVanillaCountry(std::ostream& output, const EU5::Country& country)
{
	// As Paradox made it, minus what CK3 took. The capital we may have moved, so that one is ours.
	const auto& vanillaCountry = *country.getVanillaCountry();
	for (const auto& [key, locations]: vanillaCountry.getLocationLists())
		outList(output, key, locations, "\t\t\t");
	for (const auto& [key, raw]: vanillaCountry.getItems())
	{
		if (key == "capital")
			continue;
		output << "\t\t\t" << key << " " << raw << "\n";
	}
	if (!vanillaCountry.getCapital().empty())
		output << "\t\t\tcapital = " << vanillaCountry.getCapital() << "\n";
}

void outConvertedCountry(std::ostream& output, const EU5::Country& country)
{
	const auto& details = country.getDetails();
	if (!details.countryType.empty())
		output << "\t\t\ttype = " << details.countryType << "\n";
	outList(output, "own_control_core", country.getLocations(), "\t\t\t");
	outList(output, "our_cores_conquered_by_others", country.getDeJureCores(), "\t\t\t");
	if (!details.capital.empty())
		output << "\t\t\tcapital = " << details.capital << "\n";
	if (!details.rank.empty())
		output << "\t\t\tcountry_rank = " << details.rank << "\n";
	// Templates first, so that whatever we know better below overrides them.
	for (const auto& include: details.includes)
		output << "\t\t\tinclude = \"" << include << "\"\n";
	for (const auto& exploration: details.discovery.templates)
		output << "\t\t\tinclude = \"" << exploration << "\"\n";
	for (const auto& [key, names]: details.discovery.lists)
		outList(output, key, names, "\t\t\t");
	output << "\t\t\tstarting_technology_level = " << details.startingTechnologyLevel << "\n"; // Templates set one too.

	output << "\t\t\tgovernment = {\n";
	if (!details.governmentType.empty())
		output << "\t\t\t\ttype = " << details.governmentType << "\n";
	if (!details.heirSelection.empty())
		output << "\t\t\t\their_selection = " << details.heirSelection << "\n";
	if (!details.ruler.empty())
		output << "\t\t\t\truler = " << details.ruler << "\n";
	if (!details.ruler.empty() && details.reignStart)
		output << "\t\t\t\truler_term = { character = " << details.ruler << " start_date = " << *details.reignStart << " }\n";
	if (!details.heir.empty())
		output << "\t\t\t\their = " << details.heir << "\n";
	if (!details.consort.empty())
		output << "\t\t\t\tconsort = " << details.consort << "\n";
	if (!details.reforms.empty())
	{
		output << "\t\t\t\treforms = {\n";
		for (const auto& reform: details.reforms)
			output << "\t\t\t\t\t" << reform << "\n";
		output << "\t\t\t\t}\n";
	}
	if (details.centralization)
		output << "\t\t\t\tcentralization_vs_decentralization = " << *details.centralization << "\n";
	if (!details.laws.empty())
	{
		output << "\t\t\t\tlaws = {\n";
		for (const auto& [law, policy]: details.laws)
			output << "\t\t\t\t\t" << law << " = " << policy << "\n";
		output << "\t\t\t\t}\n";
	}
	output << "\t\t\t}\n";

	outList(output, "accepted_cultures", details.acceptedCultures, "\t\t\t");
	outList(output, "tolerated_cultures", details.toleratedCultures, "\t\t\t");
	if (!details.courtLanguage.empty())
		output << "\t\t\tcourt_language = " << details.courtLanguage << "\n";
	if (!details.religiousSchool.empty())
		output << "\t\t\treligious_school = " << details.religiousSchool << "\n";
	if (!details.liturgicalLanguage.empty())
		output << "\t\t\tliturgical_language = " << details.liturgicalLanguage << "\n";
	if (details.gold)
		output << "\t\t\tcurrency_data = { gold = " << *details.gold << " }\n";
}
} // namespace

void OUT::outCountrySetup(std::ostream& output, const EU5::Country& country)
{
	output << "\t\t" << country.getTag() << " = {\n";
	if (country.isVanilla())
		outVanillaCountry(output, country);
	else
		outConvertedCountry(output, country);
	output << "\t\t}\n";
}

void OUT::outCountriesSetup(std::ostream& output,
	 const std::map<std::string, std::shared_ptr<EU5::Country>>& countries,
	 const std::string& currentAge,
	 const std::map<std::string, EU5::VanillaCountry>& absentCountries)
{
	output << "current_age = " << currentAge << "\n\n";
	output << "countries = {\n";
	output << "\tcountries = {\n";
	for (const auto& country: countries | std::views::values)
		if (country->isVanilla() || !country->getLocations().empty()) // The landless have no business being on the map.
			outCountrySetup(output, *country);
	for (const auto& [tag, absent]: absentCountries)
	{
		if (countries.contains(tag))
			continue;
		output << "\t\t" << tag << " = {\n";
		for (const auto& [key, raw]: absent.getItems())
			output << "\t\t\t" << key << " " << raw << "\n";
		output << "\t\t}\n";
	}
	output << "\t}\n";
	output << "}\n";
}

void OUT::outCountryDefinition(std::ostream& output, const EU5::Country& country)
{
	// REPLACE_OR_CREATE: our France may well be Norse and Tengri, vanilla's definition has no say in that.
	const auto& details = country.getDetails();
	output << "REPLACE_OR_CREATE:" << country.getTag() << " = {\n";
	if (details.color)
		output << "\tcolor " << details.color->outputRgb() << "\n";
	if (details.secondaryColor)
		output << "\tcolor2 " << details.secondaryColor->outputRgb() << "\n";
	if (!details.culture.empty())
		output << "\tculture_definition = " << details.culture << "\n";
	if (!details.religion.empty())
		output << "\treligion_definition = " << details.religion << "\n";
	output << "}\n";
}

void OUT::outHistoricDefinition(std::ostream& output, const std::string& tag, const EU5::CountrySetup& definition)
{
	output << "REPLACE_OR_CREATE:" << tag << " = {\n";
	if (definition.getColor())
		output << "\tcolor " << definition.getColor()->outputRgb() << "\n";
	if (definition.getSecondaryColor())
		output << "\tcolor2 " << definition.getSecondaryColor()->outputRgb() << "\n";
	if (!definition.getCulture().empty())
		output << "\tculture_definition = " << definition.getCulture() << "\n";
	if (!definition.getReligion().empty())
		output << "\treligion_definition = " << definition.getReligion() << "\n";
	output << "\tis_historic = yes\n";
	output << "}\n";
}

void OUT::exportCountries(const std::filesystem::path& outputName,
	 const std::map<std::string, std::shared_ptr<EU5::Country>>& countries,
	 const std::string& currentAge,
	 const std::map<std::string, EU5::VanillaCountry>& absentCountries,
	 const std::map<std::string, EU5::CountrySetup>& countryDefinitions)
{
	auto setup = openOutputFile(outputName, std::filesystem::path("main_menu/setup") / setupFolderName / "10_countries.txt");
	outCountriesSetup(setup, countries, currentAge, absentCountries);
	setup.close();

	auto definitions = openOutputFile(outputName, "in_game/setup/countries/zz_ck3toeu5_countries.txt");
	definitions << commonItems::utf8BOM;
	for (const auto& country: countries | std::views::values)
		if (!country->isVanilla())
			outCountryDefinition(definitions, *country);
	for (const auto& tag: absentCountries | std::views::keys)
		if (const auto& definitionItr = countryDefinitions.find(tag); definitionItr != countryDefinitions.end() && !countries.contains(tag))
			outHistoricDefinition(definitions, tag, definitionItr->second);
	definitions.close();
}
