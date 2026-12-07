#ifndef CONFIGURATION_H
#define CONFIGURATION_H
#include "ConverterVersion.h"
#include "Parser.h"

class Configuration: commonItems::parser
{
  public:
	Configuration() = default;
	explicit Configuration(const commonItems::ConverterVersion& converterVersion);
	explicit Configuration(std::istream& theStream, const commonItems::ConverterVersion& converterVersion);

	enum class STARTDATE
	{
		EU = 1,	  // EU5's own start, 1337.4.1.
		CK = 2,	  // The date the CK3 save was made.
		Manual = 3 // Whatever start_date.txt says.
	};

	enum class DEJURE
	{
		Enabled = 1, // Countries claim their de jure land.
		Disabled = 2
	};

	enum class I_AM_HRE
	{
		HRE = 1,
		Byzantium = 2,
		Rome = 3,
		Custom = 4, // As i_am_hre.txt says.
		None = 5
	};

	enum class SHATTER_HRE_LEVEL
	{
		Duchy = 1,
		Kingdom = 2
	};

	enum class SHATTER_EMPIRES
	{
		None = 1,
		All = 2,
		Custom = 3 // As shatter_empires.txt says.
	};

	enum class SHATTER_LEVEL
	{
		Duchy = 1,
		Kingdom = 2
	};

	enum class CELESTIAL
	{
		Beijing = 1, // Without h_china, the Middle Kingdom goes to whoever holds Beijing,
		Nanjing = 2, // or Nanjing,
		Canton = 3,	 // or Canton,
		Destroy = 4	 // or nobody at all.
	};

	enum class SPLITVASSALS
	{
		Mapper = 1,		// The big ones, by vassal_splitoff.txt.
		No = 2,			// None; every realm is one country.
		DukesAndUp = 3, // Every duke and above directly under an independent ruler.
		EveryVassal = 4 // Every landed vassal down to the counts, each a subject of its own direct liege.
	};

	enum class DEVELOPMENT
	{
		Import = 1, // CK3 holdings, buildings and county size say how developed a place is.
		Vanilla = 2 // EU5 says it.
	};

	enum class DYNASTICNAMES
	{
		Enabled = 1,
		Disabled = 2
	};

	enum class DISCOVEREDBY
	{
		Vanilla = 1, // What vanilla knew, inherited by whoever took the capital.
		Dynamic = 2	 // Everyone in CK3's scope knows all of it.
	};

	enum class TRIBALCONFEDERATIONS
	{
		Keep = 1, // Their tribes form an EU5 tribal confederation.
		Leave = 2 // Their members go their own ways.
	};

	enum class CULTURES
	{
		OneToOne = 1, // culture_map.txt: a CK3 culture is the same EU5 culture everywhere.
		Regional = 2, // culture_map_regional.txt: split by area as EU5's 1337 setup has it.
		Vanilla = 3	  // Pops keep vanilla's cultures and religions.
	};

	struct ConfigBlock
	{
		STARTDATE startDate = STARTDATE::EU;
		DEJURE dejure = DEJURE::Enabled;
		I_AM_HRE iAmHRE = I_AM_HRE::HRE;
		SHATTER_HRE_LEVEL shatterHRELevel = SHATTER_HRE_LEVEL::Duchy;
		SHATTER_EMPIRES shatterEmpires = SHATTER_EMPIRES::None;
		SHATTER_LEVEL shatterLevel = SHATTER_LEVEL::Duchy;
		CELESTIAL celestial = CELESTIAL::Beijing;
		SPLITVASSALS splitVassals = SPLITVASSALS::Mapper;
		DEVELOPMENT development = DEVELOPMENT::Import;
		DYNASTICNAMES dynasticNames = DYNASTICNAMES::Enabled;
		DISCOVEREDBY discoveredBy = DISCOVEREDBY::Vanilla;
		TRIBALCONFEDERATIONS tribalConfederations = TRIBALCONFEDERATIONS::Keep;
		CULTURES cultures = CULTURES::OneToOne;
	} configBlock;

	void setOutputName(const std::filesystem::path& name) { outputName = name; }

	[[nodiscard]] const auto& getSaveGamePath() const { return SaveGamePath; }
	[[nodiscard]] const auto& getCK3Path() const { return CK3Path; }
	[[nodiscard]] const auto& getCK3DocPath() const { return CK3DocPath; }
	[[nodiscard]] const auto& getEU5Path() const { return EU5Path; }
	[[nodiscard]] const auto& getEU5DocPath() const { return EU5DocPath; }
	[[nodiscard]] const auto& getOutputName() const { return outputName; }
	[[nodiscard]] const auto& getCK3Version() const { return CK3Version; }
	[[nodiscard]] const auto& getEU5Version() const { return EU5Version; }

  private:
	void registerKeys();
	void verifyCK3Path();
	void verifyEU5Path();
	void setOutputName();
	void verifyCK3Version(const commonItems::ConverterVersion& converterVersion);
	void verifyEU5Version(const commonItems::ConverterVersion& converterVersion);

	// options from configuration.txt
	std::filesystem::path SaveGamePath;
	std::filesystem::path CK3Path;
	std::filesystem::path CK3DocPath;
	std::filesystem::path EU5Path;
	std::filesystem::path EU5DocPath;
	std::filesystem::path outputName;
	std::optional<GameVersion> CK3Version;
	std::optional<GameVersion> EU5Version;
};

#endif // CONFIGURATION_H
