#ifndef EU5_COUNTRY_H
#define EU5_COUNTRY_H
#include "Color.h"
#include "Date.h"
#include "DiscoveryManager/Discovery.h"
#include "VanillaSetupLoader/VanillaCountry.h"
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

/* An EU5 country, as we will write it into the setup. Either it comes from a CK3 title (then sourceTitle says which), or it's a
 * vanilla country outside CK3's map that we keep as Paradox made it (then vanillaCountry has it, minus what CK3 took).
 */

namespace CK3
{
class Title;
}

namespace EU5
{
struct CountryDetails
{
	std::optional<commonItems::Color> color;
	std::optional<commonItems::Color> secondaryColor;
	std::string culture;
	std::string religion;
	std::string capital;
	std::string rank; // rank_county, rank_duchy, rank_kingdom
	std::string governmentType;
	std::string countryType; // army for hordes, as in EU5's own setup; empty for the settled (location) default.
	std::string heirSelection;
	std::set<std::string> reforms;
	std::map<std::string, std::string> laws; // law -> policy, over what the template says
	std::optional<int> centralization;		  // centralization_vs_decentralization, over what the template says
	std::optional<int> gold;					  // currency_data, the treasury. Most of vanilla's countries say nothing and start with EU5's own.
	std::vector<std::string> includes;		  // setup/templates, e.g. catholic_monarchy. Exploration templates live in discovery.
	std::string ruler;							  // character keys from our 05_characters
	std::optional<date> reignStart;			  // when the ruler took the throne: ruler_term
	std::string heir;
	std::string consort;
	std::set<std::string> acceptedCultures;
	std::set<std::string> toleratedCultures;
	std::string courtLanguage;
	std::string religiousSchool; // maliki_school, yoga_school... for faiths that have schools
	std::string liturgicalLanguage;
	int startingTechnologyLevel = 3;
	Discovery discovery;

	std::map<std::string, std::string> names;		  // language -> name
	std::map<std::string, std::string> adjectives; // language -> adjective
	std::optional<std::string> coatOfArms;			  // a whole EU5 coat_of_arms body, "pattern = ... colored_emblem = { ... }"
	bool isNewTag = false;								  // Not in vanilla in_game/setup/countries, so we must define it.
};

class Country
{
  public:
	Country() = default;
	explicit Country(std::string theTag): tag(std::move(theTag)) {}

	[[nodiscard]] const auto& getTag() const { return tag; }
	[[nodiscard]] const auto& getDetails() const { return details; }
	[[nodiscard]] auto& getDetails() { return details; }
	[[nodiscard]] const auto& getSourceTitle() const { return sourceTitle; }
	[[nodiscard]] const auto& getVanillaCountry() const { return vanillaCountry; }
	[[nodiscard]] const auto& getLocations() const { return locations; }
	[[nodiscard]] const auto& getDeJureCores() const { return deJureCores; }
	[[nodiscard]] bool isVanilla() const { return vanillaCountry.has_value(); }

	void setSourceTitle(const std::shared_ptr<CK3::Title>& theTitle) { sourceTitle = theTitle; }
	void setVanillaCountry(const VanillaCountry& theCountry) { vanillaCountry = theCountry; }
	void addLocation(const std::string& location) { locations.emplace(location); }
	void setLocations(const std::set<std::string>& theLocations) { locations = theLocations; }
	void setDeJureCores(const std::set<std::string>& theCores) { deJureCores = theCores; }

  private:
	std::string tag;
	CountryDetails details;
	std::shared_ptr<CK3::Title> sourceTitle;
	std::optional<VanillaCountry> vanillaCountry;
	std::set<std::string> locations;	  // Converted countries own_control_core these. Vanilla ones carry their own lists.
	std::set<std::string> deJureCores; // Its de jure land others hold, our_cores_conquered_by_others.
};
} // namespace EU5

#endif // EU5_COUNTRY_H
