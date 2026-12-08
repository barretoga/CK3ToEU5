#ifndef EU5_DIPLOMACY_MANAGER_H
#define EU5_DIPLOMACY_MANAGER_H
#include "Date.h"
#include "EU5Agreement.h"
#include "RelationMapper/RelationMapper.h"
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

/* Who answers to whom. A vassal CK3 split off its liege's realm stays that liege's vassal in EU5; a CK3 tributary pays tribute
 * in EU5 too. A realm answers to one overlord at most, and never to its own subject.
 * The Holy Roman Empire, the Catholic Church and the Middle Kingdom are organizations in EU5; we build them from
 * whoever holds them in CK3. Vanilla's own versions went with the vanilla countries CK3's lands replaced.
 * CK3's wars, alliances and truces are between characters; they carry over between the realms those characters rule. A war
 * inside one realm (a vassal against its liege) is that realm's business and doesn't carry over. So do their rulers' rivalries,
 * friendships and grudges, as relation_map.txt has them.
 */

namespace CK3
{
class Title;
class ConfederationManager;
class MilitaryManager;
struct War;
} // namespace CK3

namespace EU5
{
class Country;

class DiplomacyManager
{
  public:
	// takesSamantas: an overlord EU5 forbids vassals (Indian cultures get the samanta advance; subject_types/vassal.txt) holds its
	// CK3 vassals as samantas instead.
	void importSubjects(const std::map<std::string, std::shared_ptr<Country>>& countries,
		 const date& startDate,
		 const std::function<bool(const Country& overlord)>& takesSamantas = {});
	void importHRE(const std::shared_ptr<CK3::Title>& hreTitle, const std::map<std::string, std::shared_ptr<Country>>& countries);
	void importCatholicChurch(const std::map<std::string, std::shared_ptr<Country>>& countries);
	// The Guelphs and the Ghibellines, which EU5's situation of that name needs from the start and which can't be founded in play.
	// Who may join is EU5's own can_join_trigger, which the caller answers (capital in Italy, Christian); the Emperor never does.
	// Those in the Empire are the Emperor's Ghibellines, the rest, the Pope first, his Guelphs. The biggest of each leads it.
	void importGuelphsAndGhibellines(const std::map<std::string, std::shared_ptr<Country>>& countries,
		 const std::function<bool(const Country& country)>& mayJoin);
	// Without a Celestial Emperor in CK3, whoever holds fallbackLocation gets the Mandate; with no fallbackLocation, nobody does.
	void importMiddleKingdom(const std::shared_ptr<CK3::Title>& celestialTitle,
		 const std::map<std::string, std::shared_ptr<Country>>& countries,
		 const std::string& fallbackLocation = "");
	// CK3's nomadic confederations, as far as their members are tribes in EU5 (herders are; hordes can't join one). Leagues and
	// house blocs are something else.
	void importTribalConfederations(const CK3::ConfederationManager& confederationManager,
		 const std::map<std::string, std::shared_ptr<Country>>& countries,
		 const date& startDate);
	// After importSubjects: subjects answer their overlord's call.
	void importWars(const std::map<std::string, std::shared_ptr<Country>>& countries,
		 const CK3::MilitaryManager& militaryManager,
		 const std::map<std::string, std::shared_ptr<CK3::Title>>& sourceCounties,
		 const date& conversionDate,
		 const date& startDate);
	void importAlliances(const std::map<std::string, std::shared_ptr<Country>>& countries, const CK3::MilitaryManager& militaryManager);
	// After importWars: those still fighting have no truce.
	void importTruces(const std::map<std::string, std::shared_ptr<Country>>& countries,
		 const CK3::MilitaryManager& militaryManager,
		 const date& conversionDate,
		 const date& startDate);

	// After importSubjects: subjects leave their rivalries to the overlord, as they do their alliances. Opinions they keep.
	void importRelations(const std::map<std::string, std::shared_ptr<Country>>& countries,
		 const CK3::MilitaryManager& militaryManager,
		 const mappers::RelationMapper& relationMapper);

	[[nodiscard]] const auto& getAgreements() const { return agreements; }
	[[nodiscard]] const auto& getOpinions() const { return opinions; }
	[[nodiscard]] const auto& getRivalries() const { return rivalries; }
	[[nodiscard]] const auto& getInternationalOrganizations() const { return internationalOrganizations; }
	[[nodiscard]] const auto& getWars() const { return wars; }
	[[nodiscard]] const auto& getTruces() const { return truces; }

	// Title name -> tag, for the realms that made it to EU5.
	[[nodiscard]] static std::map<std::string, std::string> getTitleTags(const std::map<std::string, std::shared_ptr<Country>>& countries);
	// Not its own overlord, not anyone's subject yet, and not the overlord of its overlord, however far up.
	[[nodiscard]] static bool canBecomeSubject(const std::string& subject, const std::string& overlord, const std::map<std::string, std::string>& overlords);
	// Ruler -> tag. A ruler of several realms speaks for the one of their primary title, or else the first.
	[[nodiscard]] static std::map<long long, std::string> getCharacterTags(const std::map<std::string, std::shared_ptr<Country>>& countries);
	// The sides as EU5 sees them, without the target. Nothing if a side has nobody left or the war is a realm's own.
	[[nodiscard]] static std::optional<War> buildWar(const CK3::War& sourceWar,
		 const std::map<long long, std::string>& characterTags,
		 const std::map<std::string, std::string>& overlords);
	// Whole months left from now until the end, at least one if it ends later at all.
	[[nodiscard]] static int monthsLeft(const date& now, const date& end);

  private:
	std::vector<Agreement> agreements;
	std::vector<InternationalOrganization> internationalOrganizations;
	std::vector<War> wars;
	std::vector<Truce> truces;
	std::vector<Opinion> opinions;
	std::vector<Rivalry> rivalries;
	std::map<std::string, std::string> overlords; // subject -> overlord
};
} // namespace EU5

#endif // EU5_DIPLOMACY_MANAGER_H
