#ifndef EU5_ARMY_MANAGER_H
#define EU5_ARMY_MANAGER_H
#include <map>
#include <memory>
#include <string>
#include <vector>

/* Armies at the start, as vanilla has them: only for those at war. A realm whose ruler fights an active CK3 war gets one army in
 * its capital, a subunit per thousand men CK3 had raised under his banners. Realms at peace start without one, as vanilla's do,
 * and raise their own once the game runs.
 */

namespace CK3
{
class MilitaryManager;
}

namespace EU5
{
class Country;

struct Army
{
	std::string tag;
	std::string location;
	std::string unitType;
	int subunits = 0;
};

class ArmyManager
{
  public:
	static constexpr int menPerSubunit = 1000;
	static constexpr int maxSubunits = 40; // CK3 doomstacks don't fit EU5 at its start.
	static constexpr int hordeSubunits = 10; // A horde at peace still rides: the host it lives in.

	void importArmies(const std::map<std::string, std::shared_ptr<Country>>& countries, const CK3::MilitaryManager& militaryManager);

	[[nodiscard]] const auto& getArmies() const { return armies; }

	[[nodiscard]] static int menToSubunits(int men);
	[[nodiscard]] static std::string pickUnitType(const std::string& governmentType);

  private:
	std::vector<Army> armies;
};
} // namespace EU5

#endif // EU5_ARMY_MANAGER_H
