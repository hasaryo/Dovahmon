// Dovahmon: capture, store and summon rideable dragons.
// A hotkey opens a native MessageBox. Everything that touches the vanilla Bend Will quest
// (DLC2TameDragon) lives in DovahmonUtil.pex, which this plugin calls through the Papyrus VM.
// Settings come from Dovahmon.ini; SKSE Menu Framework, when installed, adds an in-game editor.

#pragma warning(push, 0)  // third-party header
#include "SKSEMenuFramework.h"  // header-only: resolves SMF at runtime, no link dependency
#pragma warning(pop)

namespace
{
	// --- tuning ---------------------------------------------------------------

	constexpr std::size_t kMaxSlots = 10;  // collection size; keeps the MessageBox lists readable

	// Landing spot for a summoned dragon. It spawns standing on the ground: NPCs take fall damage
	// from 450 units (fJumpFallHeightMinNPC), so the worst drop here (roughness + clearance) stays below that.
	constexpr float kSpawnClearance = 64.0f;  // above the highest ground sample
	constexpr RE::FormID kHoldingCell = 0x1037E7;  // Skyrim.esm WIDeadBodyCleanupCell
	constexpr float kFootprint = 350.0f;      // radius sampled around the spot
	constexpr float kMaxRoughness = 250.0f;   // max ground height difference inside the footprint
	constexpr float kMaxRise = 1500.0f;       // skip spots far above or below the player (cliffs)
	constexpr float kFloorSearch = 500.0f;    // same, in a worldspace without terrain (Apocrypha)

	constexpr auto          kHelperScript = "DovahmonUtil"sv;
	constexpr auto          kIniPath = "Data/SKSE/Plugins/Dovahmon.ini";
	constexpr std::uint32_t kCosaveID = 'DVHM';
	constexpr std::uint32_t kCollectionRecord = 'COLL';
	constexpr std::uint32_t kActiveRecord = 'ACTV';
	constexpr std::uint32_t kCollectionVersion = 2;  // v2 added each slot's cooldown end; v1 still loads
	constexpr std::uint32_t kActiveVersion = 1;

	// Worldspaces from these files only allow summoning when listed below.
	constexpr std::array kBaseGameFiles{ "Skyrim.esm"sv, "Update.esm"sv, "Dawnguard.esm"sv, "HearthFires.esm"sv, "Dragonborn.esm"sv };

	struct FormKey
	{
		RE::FormID       id;  // without the load-order index
		std::string_view file;
	};

	// The base-game worldspaces open to summoning. A list, because worldspace flags can't separate them
	// from walled cities, scripted places (Skuldafn, Sovngarde) and caves (Eldergleam, Shadowgreen): with
	// USSEP, Windhelm and Markarth even carry the same flags as the Forgotten Vale.
	constexpr std::array<FormKey, 7> kSummonWorlds{ {
		{ 0x00003C, "Skyrim.esm"sv },      // Skyrim
		{ 0x01EE62, "Skyrim.esm"sv },      // Blackreach
		{ 0x000BB5, "Dawnguard.esm"sv },   // Forgotten Vale
		{ 0x001408, "Dawnguard.esm"sv },   // Soul Cairn
		{ 0x00528D, "Dawnguard.esm"sv },   // Soul Cairn, the Boneyard
		{ 0x000800, "Dragonborn.esm"sv },  // Solstheim
		{ 0x01C0B2, "Dragonborn.esm"sv },  // Apocrypha
	} };

	// Story dragons of the base game. More than half carry no Unique or Essential flag (Mirmulnir,
	// Sahloknir, Krosulhah, Voslaarum...), so flags alone would let them through.
	constexpr std::array<FormKey, 33> kStoryDragons{ {
		{ 0x03C57C, "Skyrim.esm"sv },      // Paarthurnax
		{ 0x045920, "Skyrim.esm"sv },      // Odahviing
		{ 0x0F6850, "Skyrim.esm"sv },      // Odahviing (MQ303, the flight to Skuldafn)
		{ 0x08E4F1, "Skyrim.esm"sv },      // Alduin
		{ 0x032B94, "Skyrim.esm"sv },      // Alduin (MQ101, Helgen)
		{ 0x032D9D, "Skyrim.esm"sv },      // Alduin (MQ106, Kynesgrove)
		{ 0x04377F, "Skyrim.esm"sv },      // Alduin (MQ206, the Time-Wound vision)
		{ 0x04424A, "Skyrim.esm"sv },      // Alduin (MQ206, Alduin's Bane)
		{ 0x04E9BC, "Skyrim.esm"sv },      // Alduin (MQ304, Sovngarde)
		{ 0x01CA05, "Skyrim.esm"sv },      // Mirmulnir (MQ104)
		{ 0x032D9B, "Skyrim.esm"sv },      // Sahloknir (MQ106)
		{ 0x0FE430, "Skyrim.esm"sv },      // Vuljotnaak
		{ 0x0FE431, "Skyrim.esm"sv },      // Nahagliiv
		{ 0x0FE432, "Skyrim.esm"sv },      // Viinturuth
		{ 0x07EAC7, "Skyrim.esm"sv },      // Vulthuryol (Blackreach)
		{ 0x09192C, "Skyrim.esm"sv },      // Skeletal Dragon (Labyrinthian)
		{ 0x044245, "Skyrim.esm"sv },      // MQ206, the Time-Wound vision
		{ 0x101E6C, "Skyrim.esm"sv },      // MQ206, the Time-Wound vision
		{ 0x101E6D, "Skyrim.esm"sv },      // MQ206, the Time-Wound vision
		{ 0x101E6E, "Skyrim.esm"sv },      // MQ206, the Time-Wound vision
		{ 0x096E4D, "Skyrim.esm"sv },      // Skuldafn, watching the portal
		{ 0x10FEEC, "Skyrim.esm"sv },      // Skuldafn, watching the portal
		{ 0x09E07A, "Skyrim.esm"sv },      // MQ306, the gathering at the Throat of the World
		{ 0x09E07B, "Skyrim.esm"sv },      // MQ306, the gathering at the Throat of the World
		{ 0x09E07C, "Skyrim.esm"sv },      // MQ306, the gathering at the Throat of the World
		{ 0x0030D8, "Dawnguard.esm"sv },   // Durnehviir
		{ 0x010E99, "Dawnguard.esm"sv },   // Voslaarum
		{ 0x010E9C, "Dawnguard.esm"sv },   // Naaslaarum
		{ 0x017F87, "Dragonborn.esm"sv },  // Krosulhah
		{ 0x023F7B, "Dragonborn.esm"sv },  // Sahrotaar
		{ 0x031CA5, "Dragonborn.esm"sv },  // Sahrotaar (DLC2MQ02)
		{ 0x039B6B, "Dragonborn.esm"sv },  // Sahrotaar (DLC2MQ06)
		{ 0x03D5B5, "Dragonborn.esm"sv },  // Miraak's two other dragons (DLC2MQ06)
	} };

	// --- state ----------------------------------------------------------------

	struct Record
	{
		std::string plugin;     // file that defines the dragon's TESNPC
		RE::FormID  localID{};  // its FormID without the load-order index
		std::string name;       // e.g. "Blood Dragon"
		float       cooldownEnd{};  // game hours (Calendar::GetHoursPassed) until it can be summoned again
	};

	struct ActiveDragon
	{
		RE::FormID   ref{};       // the one summoned dragon (a 0xFF reference), 0 when none
		RE::FormID   base{};      // the TESNPC it was spawned from, to recognise it later
		std::int32_t slot{ -1 };  // the collection slot it came from
	};

	struct Settings
	{
		std::uint32_t menuKey{ 37 };  // DirectX scan code, 37 = K
		float         captureRange{ 6000.0f };
		bool          allowUnique{ false };  // let unique and quest dragons be captured, at the player's risk
		bool          permadeath{ true };
		float         defeatCooldown{ 120.0f };  // real-time seconds, faint mode only
	};

	bool                g_ready = false;  // vanilla forms found, sinks registered
	Settings            g_settings;
	std::vector<Record> g_collection;
	ActiveDragon        g_active;

	RE::BGSKeyword*    g_dragonKeyword{};     // ActorTypeDragon
	RE::BGSListForm*   g_tameWorlds{};        // DLC2TameDragonAllowedWorldspaces
	RE::TESQuest*      g_tameQuest{};         // DLC2TameDragon, the quest behind Bend Will
	RE::TESQuest*      g_mq06{};              // DLC2MQ06, the last fight with Miraak
	RE::TESWorldSpace* g_apocrypha{};         // DLC2ApocryphaWorld
	RE::TESNPC*        g_durnehviirSummon{};  // DLC1DurnehviirSummon, what the Summon Durnehviir shout conjures

	std::unordered_set<RE::FormID> g_summonWorlds;  // kSummonWorlds in this load order
	std::unordered_set<RE::FormID> g_storyDragons;  // kStoryDragons in this load order

	// --- helpers --------------------------------------------------------------

	void Notify(const std::string& a_message)
	{
		RE::SendHUDMessage::ShowHUDMessage(a_message.c_str());
	}

	std::string Trim(std::string_view a_text)
	{
		const auto first = a_text.find_first_not_of(" \t\r\n");
		if (first == std::string_view::npos) {
			return {};
		}
		const auto last = a_text.find_last_not_of(" \t\r\n");
		return std::string(a_text.substr(first, last - first + 1));
	}

	bool EqualsNoCase(std::string_view a_lhs, std::string_view a_rhs)
	{
		return std::ranges::equal(a_lhs, a_rhs, [](char a, char b) { return std::tolower(static_cast<unsigned char>(a)) == std::tolower(static_cast<unsigned char>(b)); });
	}

	// --- translation ----------------------------------------------------------
	// English is built in. A separate translation mod may ship Dovahmon_Translation.ini (UTF-8,
	// "key = value"); any key it lacks falls back to English. Values may use {name}-style
	// placeholders and \n for a line break.

	constexpr auto kTranslationPath = "Data/SKSE/Plugins/Dovahmon_Translation.ini";

	std::unordered_map<std::string, std::string> g_text;  // overrides by lower-case key, read-only after load

	std::string Lower(std::string_view a_text)
	{
		std::string result(a_text);
		std::ranges::transform(result, result.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
		return result;
	}

	void LoadTranslation()
	{
		std::ifstream file(kTranslationPath, std::ios::binary);
		if (!file) {
			return;  // none installed: English
		}
		std::string line;
		for (bool first = true; std::getline(file, line); first = false) {
			if (first && line.starts_with("\xEF\xBB\xBF")) {
				line.erase(0, 3);  // UTF-8 BOM
			}
			const auto entry = Trim(line);
			const auto equals = entry.find('=');
			if (entry.empty() || entry[0] == ';' || entry[0] == '#' || entry[0] == '[' || equals == std::string::npos) {
				continue;
			}
			auto value = Trim(std::string_view(entry).substr(equals + 1));
			for (auto pos = value.find("\\n"); pos != std::string::npos; pos = value.find("\\n", pos + 1)) {
				value.replace(pos, 2, "\n");
			}
			g_text[Lower(Trim(std::string_view(entry).substr(0, equals)))] = std::move(value);
		}
		logs::info("Loaded {} translated string(s) from {}", g_text.size(), kTranslationPath);
	}

	using TrArgs = std::initializer_list<std::pair<std::string_view, std::string>>;

	// The text for a_key: the translation if there is one, else a_english. {placeholders} filled from a_args.
	std::string Tr(std::string_view a_key, std::string_view a_english, TrArgs a_args = {})
	{
		const auto  found = g_text.find(Lower(a_key));
		std::string text(found != g_text.end() ? std::string_view(found->second) : a_english);
		for (const auto& [name, value] : a_args) {
			const auto token = std::format("{{{}}}", name);
			for (auto pos = text.find(token); pos != std::string::npos; pos = text.find(token, pos + value.size())) {
				text.replace(pos, token.size(), value);
			}
		}
		return text;
	}

	// ImGui slider format "%.0f <unit>", with any % in the translated unit escaped.
	std::string SliderFormat(std::string_view a_key, std::string_view a_english)
	{
		std::string format = "%.0f ";
		for (const char c : Tr(a_key, a_english)) {
			format += c == '%' ? "%%" : std::string(1, c);
		}
		return format;
	}

	void LoadSettings()
	{
		std::ifstream file(kIniPath);
		std::string   line;
		while (std::getline(file, line)) {
			line = line.substr(0, line.find_first_of(";#"));
			const auto equals = line.find('=');
			if (equals == std::string::npos) {
				continue;
			}
			const auto key = Trim(std::string_view(line).substr(0, equals));
			const auto value = Trim(std::string_view(line).substr(equals + 1));
			try {
				if (EqualsNoCase(key, "iMenuKey")) {
					g_settings.menuKey = static_cast<std::uint32_t>(std::stoul(value, nullptr, 0));
				} else if (EqualsNoCase(key, "fCaptureRange")) {
					g_settings.captureRange = std::stof(value);
				} else if (EqualsNoCase(key, "bAllowUniqueCapture")) {
					g_settings.allowUnique = EqualsNoCase(value, "true") || value == "1";  // anything unclear stays off
				} else if (EqualsNoCase(key, "bPermadeath")) {
					g_settings.permadeath = !EqualsNoCase(value, "false") && value != "0";
				} else if (EqualsNoCase(key, "fDefeatCooldownSeconds")) {
					g_settings.defeatCooldown = (std::max)(std::stof(value), 0.0f);
				}
			} catch (const std::exception&) {
				logs::warn("Ignoring bad INI value: {} = {}", key, value);
			}
		}
		logs::info("Settings: menu key {}, capture range {}, unique capture {}, permadeath {}, defeat cooldown {}s", g_settings.menuKey, g_settings.captureRange, g_settings.allowUnique, g_settings.permadeath, g_settings.defeatCooldown);
	}

	// Writes the settings back into Dovahmon.ini, changing only the values: comments, order and
	// spacing stay as they are. Keys missing from the file are appended.
	void SaveSettings()
	{
		const std::array<std::pair<std::string_view, std::string>, 5> values{ {
			{ "iMenuKey", std::to_string(g_settings.menuKey) },
			{ "fCaptureRange", std::format("{}", g_settings.captureRange) },
			{ "bAllowUniqueCapture", g_settings.allowUnique ? "true" : "false" },
			{ "bPermadeath", g_settings.permadeath ? "true" : "false" },
			{ "fDefeatCooldownSeconds", std::format("{}", g_settings.defeatCooldown) },
		} };
		std::array<bool, values.size()> written{};

		std::vector<std::string> lines;
		{
			std::ifstream in(kIniPath);
			for (std::string line; std::getline(in, line);) {
				lines.push_back(line);
			}
		}
		for (auto& line : lines) {
			const auto comment = line.find_first_of(";#");
			const auto equals = line.substr(0, comment).find('=');
			if (equals == std::string::npos) {
				continue;
			}
			const auto key = Trim(std::string_view(line).substr(0, equals));
			for (std::size_t i = 0; i < values.size(); ++i) {
				if (EqualsNoCase(key, values[i].first)) {
					const auto trailing = comment == std::string::npos ? std::string() : " " + line.substr(comment);
					line = line.substr(0, equals + 1) + " " + values[i].second + trailing;
					written[i] = true;
				}
			}
		}
		if (lines.empty()) {
			lines.emplace_back("[General]");
		}
		for (std::size_t i = 0; i < values.size(); ++i) {
			if (!written[i]) {
				lines.push_back(std::format("{} = {}", values[i].first, values[i].second));
			}
		}

		std::ofstream out(kIniPath, std::ios::trunc);
		for (const auto& line : lines) {
			out << line << '\n';
		}
		if (!out) {
			logs::error("Could not write {}", kIniPath);
		}
	}

	std::unordered_set<RE::FormID> Resolve(std::span<const FormKey> a_keys)
	{
		std::unordered_set<RE::FormID> ids;
		for (const auto& [id, file] : a_keys) {
			if (const auto* form = RE::TESDataHandler::GetSingleton()->LookupForm(id, file)) {
				ids.insert(form->GetFormID());
			} else {
				logs::warn("{:06X} not found in {}", id, file);
			}
		}
		return ids;
	}

	bool LoadForms()
	{
		auto* data = RE::TESDataHandler::GetSingleton();
		g_dragonKeyword = data->LookupForm<RE::BGSKeyword>(0x035D59, "Skyrim.esm");
		g_tameWorlds = data->LookupForm<RE::BGSListForm>(0x0200E8, "Dragonborn.esm");
		g_tameQuest = data->LookupForm<RE::TESQuest>(0x0179E2, "Dragonborn.esm");
		g_mq06 = data->LookupForm<RE::TESQuest>(0x0179D7, "Dragonborn.esm");
		g_apocrypha = data->LookupForm<RE::TESWorldSpace>(0x01C0B2, "Dragonborn.esm");
		g_durnehviirSummon = data->LookupForm<RE::TESNPC>(0x00C71A, "Dawnguard.esm");
		if (!g_dragonKeyword || !g_tameWorlds || !g_mq06) {
			logs::critical("Vanilla forms missing (Skyrim.esm / Dragonborn.esm); Dovahmon is disabled");
			return false;
		}
		g_storyDragons = Resolve(kStoryDragons);
		g_summonWorlds = Resolve(kSummonWorlds);
		logs::info("Found {}/{} story dragons and {}/{} summoning worldspaces", g_storyDragons.size(), kStoryDragons.size(), g_summonWorlds.size(), kSummonWorlds.size());
		return true;
	}

	bool IsDragon(RE::Actor* a_actor)
	{
		if (!a_actor) {
			return false;
		}
		const auto* race = a_actor->GetRace();
		return a_actor->HasKeyword(g_dragonKeyword) || (race && race->HasKeyword(g_dragonKeyword));
	}

	std::string NameOf(RE::Actor* a_actor)
	{
		const char* name = a_actor ? a_actor->GetDisplayFullName() : nullptr;
		return name && *name ? name : Tr("name.dragon", "Dragon");
	}

	bool PlayerIsRiding(RE::Actor* a_dragon)
	{
		if (!a_dragon) {
			return false;
		}
		RE::NiPointer<RE::Actor> mount;
		auto*                    player = RE::PlayerCharacter::GetSingleton();
		return a_dragon->IsBeingRidden() || (player->GetMount(mount) && mount.get() == a_dragon);
	}

	bool IsBaseGameFile(const RE::TESFile* a_file)
	{
		return std::ranges::any_of(kBaseGameFiles, [&](std::string_view a_name) { return EqualsNoCase(a_file->GetFilename(), a_name); });
	}

	bool IsStorable(const RE::TESForm* a_form)
	{
		return a_form && !a_form->IsDynamicForm() && a_form->GetFile(0);
	}

	// Every record a dragon is made from. A leveled one runs on a temporary 0xFF base, so this adds
	// the record its leveled list picked and, last, the record that was placed in the world.
	std::vector<RE::TESNPC*> BasesOf(RE::Actor* a_actor)
	{
		std::vector<RE::TESNPC*> bases{ a_actor->GetActorBase() };
		if (const auto* leveled = a_actor->extraList.GetByType<RE::ExtraLeveledCreature>()) {
			for (auto* form : { leveled->templateBase, leveled->originalBase }) {
				bases.push_back(form ? form->As<RE::TESNPC>() : nullptr);
			}
		}
		std::erase(bases, nullptr);
		return bases;
	}

	// The plugin record to store a dragon as: its leveled pick, not the temporary base (keeps modded
	// variants intact).
	RE::TESNPC* StorableBase(RE::Actor* a_actor)
	{
		const auto bases = BasesOf(a_actor);
		const auto found = std::ranges::find_if(bases, IsStorable);
		return found != bases.end() ? *found : nullptr;
	}

	bool SpawnedFrom(RE::Actor* a_actor, const RE::TESNPC* a_base)
	{
		const auto bases = BasesOf(a_actor);
		return std::ranges::find(bases, a_base) != bases.end();
	}

	// --- capture guard --------------------------------------------------------
	// Read-only: a refused dragon is left exactly as it was, so switching the setting on works at once.

	struct Protection
	{
		enum class Kind
		{
			kNone,
			kConjured,
			kUnique
		};

		Kind        kind{ Kind::kNone };
		std::string reason;  // for the log

		// Conjured dragons are always refused; unique and quest ones unless the player opted in.
		bool Refuses() const { return kind == Kind::kConjured || (kind == Kind::kUnique && !g_settings.allowUnique); }
	};

	// Why a quest needs this very dragon, or an empty string. Being in a quest alias is no reason by
	// itself: Bend Will and hidden quests (world encounters, overhauls) borrow ordinary wild dragons.
	std::string QuestClaim(RE::Actor* a_dragon, const std::vector<RE::TESNPC*>& a_bases)
	{
		if (a_bases.empty()) {
			return {};
		}
		const auto describe = [](const RE::TESQuest* a_quest, const RE::BGSBaseAlias* a_alias) {
			return std::format("quest {} ({:08X}), alias {}", a_quest->GetFormEditorID(), a_quest->GetFormID(), a_alias->aliasName.c_str());
		};
		// Shown in the journal and not over yet.
		const auto isOpen = [](const RE::TESQuest* a_quest) {
			return a_quest->GetType() != RE::QUEST_DATA::Type::kNone && !a_quest->objectives.empty() &&
			       a_quest->data.flags.none(RE::QuestFlag::kCompleted, RE::QuestFlag::kFailed);
		};
		// The alias names this very reference or NPC. Radiant ones search for a dragon or create one.
		const auto handle = a_dragon->GetHandle().native_handle();
		const auto singlesOut = [&](const RE::BGSBaseAlias* a_alias) {
			if (a_alias->GetVMTypeID() != RE::BGSRefAlias::VMTYPEID) {
				return false;
			}
			const auto& fill = static_cast<const RE::BGSRefAlias*>(a_alias)->fillData;
			return (a_alias->fillType == RE::BGSBaseAlias::FILL_TYPE::kForced && fill.forced.forcedRef.native_handle() == handle) ||
			       (a_alias->fillType == RE::BGSBaseAlias::FILL_TYPE::kUniqueActor && std::ranges::find(a_bases, fill.uniqueActor.uniqueActor) != a_bases.end());
		};

		// Held right now: by an alias its author marked as essential or as a quest object, or by an open quest.
		// That covers bounties and the Companions' and Blades' dragon hunts: they wait for this dragon to die, so
		// a capture would leave them unfinished for good. Bend Will's own quest is never a reason, not even when
		// a riding mod makes a tamed dragon essential through it.
		bool tamedEssential = false;
		if (const auto* held = a_dragon->extraList.GetByType<RE::ExtraAliasInstanceArray>()) {
			const RE::BSReadLockGuard lock(held->lock);
			for (const auto* instance : held->aliases) {
				const auto* quest = instance ? instance->quest : nullptr;
				const auto* alias = instance ? instance->alias : nullptr;
				if (!quest || !alias) {
					continue;
				}
				if (quest == g_tameQuest) {
					tamedEssential |= alias->IsEssential();
				} else if (alias->IsEssential() || alias->IsQuestObject() || isOpen(quest)) {
					return "held by " + describe(quest, alias);
				}
			}
		}
		if (a_dragon->IsEssential() && !tamedEssential) {
			return "essential right now";
		}

		// Singled out by an open quest that hasn't started yet. Only for a dragon with a name of its own: lair
		// dragons take theirs from a template and stay capturable until then.
		if (a_bases.back()->actorData.templateUseFlags.none(RE::ACTOR_BASE_DATA::TEMPLATE_USE_FLAG::kBaseData)) {
			for (const auto* quest : RE::TESDataHandler::GetSingleton()->GetFormArray<RE::TESQuest>()) {
				if (!quest || !isOpen(quest)) {
					continue;
				}
				for (const auto* alias : quest->aliases) {
					if (alias && singlesOut(alias)) {
						return "needed by " + describe(quest, alias);
					}
				}
			}
		}
		return {};
	}

	// The Protected flag never counts: dragon overhauls put it on wild dragons.
	Protection ProtectionOf(RE::Actor* a_dragon)
	{
		using Kind = Protection::Kind;
		const auto bases = BasesOf(a_dragon);

		// Summoned or raised by a spell. A tamed or ridden dragon is neither: Bend Will's dragon effect is
		// a plain script, not a commanding effect.
		if (a_dragon->IsSummoned() || a_dragon->IsCommandedActor()) {
			return { Kind::kConjured, a_dragon->IsSummoned() ? "summoned by magic" : "commanded by magic" };
		}
		if (std::ranges::find(bases, g_durnehviirSummon) != bases.end()) {
			return { Kind::kConjured, "the Summon Durnehviir record" };
		}
		for (const auto* base : bases) {
			if (g_storyDragons.contains(base->GetFormID())) {
				return { Kind::kUnique, std::format("record {:08X} is a known story dragon", base->GetFormID()) };
			}
			if (base->IsUnique() || base->IsEssential()) {
				return { Kind::kUnique, std::format("record {:08X} is flagged {}", base->GetFormID(), base->IsUnique() ? "unique" : "essential") };
			}
		}
		if (auto claim = QuestClaim(a_dragon, bases); !claim.empty()) {
			return { Kind::kUnique, std::move(claim) };
		}
		return {};
	}

	void ClearActive()
	{
		g_active = {};
	}

	void OnActiveDied(RE::Actor* a_dragon);

	// Faint mode: make only this summoned instance essential through its own actor flag. The shared
	// TESNPC is never touched, so wild dragons of the same kind stay mortal. Re-applied at summon,
	// load, menu and combat start, in case the engine recomputes the flag when Bend Will's aliases change.
	void KeepFaintable(RE::Actor* a_dragon)
	{
		if (!g_settings.permadeath && a_dragon && !a_dragon->IsDead()) {
			a_dragon->GetActorRuntimeData().boolFlags.set(RE::Actor::BOOL_FLAGS::kEssential);
		}
	}

	// The summoned dragon, or nullptr. Clears the record when the engine no longer has that
	// reference (deleted, reset, or its 0xFF id now belongs to something else).
	RE::Actor* GetActiveDragon(bool a_notifyIfLost)
	{
		if (!g_active.ref) {
			return nullptr;
		}
		auto*       actor = RE::TESForm::LookupByID<RE::Actor>(g_active.ref);
		const auto* base = RE::TESForm::LookupByID<RE::TESNPC>(g_active.base);
		if (actor && base && !actor->IsDeleted() && IsDragon(actor) && SpawnedFrom(actor, base)) {
			if (actor->IsDead()) {  // fallback in case the death event was missed
				OnActiveDied(actor);
				return nullptr;
			}
			KeepFaintable(actor);
			return actor;
		}
		logs::info("Summoned dragon {:08X} no longer exists; clearing it", g_active.ref);
		ClearActive();
		if (a_notifyIfLost) {
			Notify(Tr("notify.dragonGone", "Your summoned dragon is gone. It is still in your collection."));
		}
		return nullptr;
	}

	std::string ActiveName(RE::Actor* a_active)
	{
		const auto slot = static_cast<std::size_t>(g_active.slot);
		return g_active.slot >= 0 && slot < g_collection.size() ? g_collection[slot].name : NameOf(a_active);
	}

	// --- defeat cooldown ------------------------------------------------------
	// Kept like a shout cooldown: an end time in game hours. It runs down in real seconds while
	// playing, Wait/Sleep skips it, and it is saved with the game.

	float Timescale()
	{
		const auto* calendar = RE::Calendar::GetSingleton();
		return calendar ? calendar->GetTimescale() : 20.0f;
	}

	float HoursPassed()
	{
		const auto* calendar = RE::Calendar::GetSingleton();
		return calendar ? calendar->GetHoursPassed() : 0.0f;
	}

	std::uint32_t RecoverySeconds(const Record& a_record)
	{
		const float timescale = Timescale();
		const float left = timescale > 0.0f ? (a_record.cooldownEnd - HoursPassed()) * 3600.0f / timescale : 0.0f;
		return left > 0.0f ? static_cast<std::uint32_t>(std::ceil(left)) : 0;
	}

	void StartCooldown(std::int32_t a_slot)
	{
		if (a_slot >= 0 && static_cast<std::size_t>(a_slot) < g_collection.size()) {
			g_collection[static_cast<std::size_t>(a_slot)].cooldownEnd = HoursPassed() + g_settings.defeatCooldown * Timescale() / 3600.0f;
		}
	}

	// --- Papyrus bridge -------------------------------------------------------

	bool EnsureHelperLoaded()
	{
		static bool loaded = false;
		if (!loaded) {
			auto*                                             vm = RE::BSScript::Internal::VirtualMachine::GetSingleton();
			RE::BSTSmartPointer<RE::BSScript::ObjectTypeInfo> type;
			loaded = vm && vm->GetScriptObjectType1(RE::BSFixedString(kHelperScript), type) && type;
			if (!loaded) {
				logs::error("{}.pex could not be loaded", kHelperScript);
				Notify(Tr("notify.helperMissing", "Dovahmon: Scripts/DovahmonUtil.pex is missing."));
			}
		}
		return loaded;
	}

	// Runs a_then on the main thread once a helper call has returned.
	class ThenTask final : public RE::BSScript::IStackCallbackFunctor
	{
	public:
		explicit ThenTask(std::function<void()> a_then) :
			_then(std::move(a_then))
		{}

		void operator()(RE::BSScript::Variable) override { SKSE::GetTaskInterface()->AddTask(_then); }
		void SetObject(const RE::BSTSmartPointer<RE::BSScript::Object>&) override {}

	private:
		std::function<void()> _then;
	};

	template <class... Args>
	void CallHelperThen(std::function<void()> a_then, std::string_view a_function, Args... a_args)
	{
		if (!EnsureHelperLoaded()) {
			return;
		}
		auto*                                                  vm = RE::BSScript::Internal::VirtualMachine::GetSingleton();
		RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor> callback;
		if (a_then) {
			callback = RE::make_smart<ThenTask>(std::move(a_then));
		}
		auto* args = RE::MakeFunctionArguments(std::move(a_args)...);
		if (!vm->DispatchStaticCall(RE::BSFixedString(kHelperScript), RE::BSFixedString(a_function), args, callback)) {
			logs::error("Papyrus call {}.{} failed", kHelperScript, a_function);
		}
	}

	template <class... Args>
	void CallHelper(std::string_view a_function, Args... a_args)
	{
		CallHelperThen(nullptr, a_function, std::move(a_args)...);
	}

	// --- defeat ---------------------------------------------------------------

	// The summoned dragon died: from the death event, or found dead later.
	void OnActiveDied(RE::Actor* a_dragon)
	{
		const auto name = ActiveName(a_dragon);
		const auto slot = g_active.slot;
		const bool riding = PlayerIsRiding(a_dragon);
		ClearActive();
		if (g_settings.permadeath) {
			logs::info("{} ({:08X}) died; removed from the collection", name, a_dragon->GetFormID());
			if (slot >= 0 && static_cast<std::size_t>(slot) < g_collection.size()) {
				g_collection.erase(g_collection.begin() + static_cast<std::ptrdiff_t>(slot));
			}
			Notify(Tr("notify.fallen", "{name} has fallen and was lost.", { { "name", name } }));
			// Summon force-persisted it so Recall works from anywhere. The corpse doesn't need that:
			// it stays to be looted and absorbed, then a normal cell reset can clean the skeleton up.
			if (a_dragon->inGameFormFlags.all(RE::TESForm::InGameFormFlag::kForcedPersistent)) {
				a_dragon->inGameFormFlags.reset(RE::TESForm::InGameFormFlag::kForcedPersistent);
				a_dragon->formFlags &= ~RE::TESObjectREFR::RecordFlags::kPersistent;
				a_dragon->AddChange(RE::TESForm::ChangeFlags::kFlags);
			}
			CallHelper("Fallen", a_dragon);  // kept while you're near (soul, loot), deleted once its cell unloads
		} else {
			// Faint mode, yet it died anyway (something bypassed the kill hook): the corpse goes, so it can't be farmed.
			logs::info("{} ({:08X}) died in faint mode; corpse removed, cooldown started", name, a_dragon->GetFormID());
			StartCooldown(slot);
			Notify(Tr("notify.defeated", "{name} was defeated and recalled!", { { "name", name } }));
			CallHelper("Defeat", a_dragon, riding, true);
		}
	}

	// Faint mode: dragons that fainted and are being sent away. Kills stay blocked for them until
	// the helper has removed them, so a hit during the unsummon effect can't kill them either.
	// Kills can run on AI worker threads, hence the lock.
	std::mutex              g_faintLock;
	std::vector<RE::FormID> g_fainting;

	// Dragons that must never be captured: every one Summon spawned (active, recalling or fainting),
	// and every one a Capture has started on, while its vanish effect still plays. Memory only:
	// cleared on load/revert, then the summoned dragon of the loaded save is added back.
	std::unordered_set<RE::FormID> g_noCapture;  // guarded by g_faintLock

	void BlockCapture(RE::FormID a_id)
	{
		std::scoped_lock lock(g_faintLock);
		g_noCapture.insert(a_id);
	}

	bool IsCaptureBlocked(RE::FormID a_id)
	{
		std::scoped_lock lock(g_faintLock);
		return a_id == g_active.ref || g_noCapture.contains(a_id) || std::ranges::find(g_fainting, a_id) != g_fainting.end();
	}

	void ResetCaptureBlocks()
	{
		std::scoped_lock lock(g_faintLock);
		g_noCapture.clear();
		g_fainting.clear();
		if (g_active.ref) {
			g_noCapture.insert(g_active.ref);
		}
	}

	// Main thread, from QueueDefeat: the summoned dragon bled out, or the kill hook below stopped its death.
	void OnActiveDefeated(RE::Actor* a_dragon)
	{
		const auto id = a_dragon->GetFormID();
		const auto name = ActiveName(a_dragon);
		const bool riding = PlayerIsRiding(a_dragon);
		logs::info("{} ({:08X}) was defeated; recalled, cooldown started", name, id);
		StartCooldown(g_active.slot);
		ClearActive();
		Notify(Tr("notify.defeated", "{name} was defeated and recalled!", { { "name", name } }));
		CallHelperThen([id] {
			std::scoped_lock lock(g_faintLock);
			std::erase(g_fainting, id);
		},
			"Defeat", a_dragon, riding, false);
	}

	// Any thread. Queues the defeat on the main thread, once per dragon; kills are blocked from here on.
	void QueueDefeat(RE::FormID a_id)
	{
		std::scoped_lock lock(g_faintLock);
		if (std::ranges::find(g_fainting, a_id) != g_fainting.end()) {
			return;
		}
		g_fainting.push_back(a_id);
		SKSE::GetTaskInterface()->AddTask([a_id] {
			if (auto* dragon = RE::TESForm::LookupByID<RE::Actor>(a_id); dragon && g_active.ref == a_id) {
				OnActiveDefeated(dragon);
			} else {
				std::scoped_lock lock(g_faintLock);
				std::erase(g_fainting, a_id);
			}
		});
	}

	// Any thread. True when this kill must not happen: the active dragon in faint mode, or one already fainting.
	bool BlockKill(RE::FormID a_id)
	{
		{
			std::scoped_lock lock(g_faintLock);
			if (std::ranges::find(g_fainting, a_id) != g_fainting.end()) {
				return true;
			}
		}
		if (g_settings.permadeath || !g_active.ref || a_id != g_active.ref) {
			return false;
		}
		QueueDefeat(a_id);
		return true;
	}

	// Why the essential flag wasn't enough: it only steers the health-damage path into bleedout.
	// Console `kill` and Papyrus Kill() call Actor::KillImpl directly and kill essential actors too.
	// Every death goes through KillImpl, so faint mode stops it there, before the death event and
	// the dragon's own OnDeath script (soul absorption) can run. Dragons are Character actors.
	struct KillHook
	{
		static void Thunk(RE::Actor* a_this, RE::Actor* a_attacker, float a_damage, bool a_sendEvent, bool a_ragdollInstant)
		{
			if (a_this && BlockKill(a_this->GetFormID())) {
				return;
			}
			original(a_this, a_attacker, a_damage, a_sendEvent, a_ragdollInstant);
		}

		static void Install()
		{
			REL::Relocation<std::uintptr_t> vtable{ RE::VTABLE_Character[0] };
			original = vtable.write_vfunc(REL::Module::IsVR() ? 0x110 : 0x10E, Thunk);  // Actor::KillImpl
			logs::info("Kill hook installed");
		}

		static inline REL::Relocation<decltype(&Thunk)> original;
	};

	// --- native MessageBox ----------------------------------------------------

	class MenuCallback : public RE::IMessageBoxCallback
	{
	public:
		explicit MenuCallback(std::function<void(std::size_t)> a_onPick) :
			_onPick(std::move(a_onPick))
		{}

		void operator()(std::uint8_t a_button) override
		{
			// Leave the menu callback before touching the game.
			SKSE::GetTaskInterface()->AddTask([onPick = _onPick, a_button] { onPick(a_button); });
		}

	private:
		std::function<void(std::size_t)> _onPick;
	};

	// The last button must be Cancel/Back: Esc maps to it.
	void ShowMenu(const std::string& a_body, const std::vector<std::string>& a_buttons, std::function<void(std::size_t)> a_onPick)
	{
		auto* factory = RE::MessageDataFactoryManager::GetSingleton();
		auto* strings = RE::InterfaceStrings::GetSingleton();
		auto* creator = factory && strings ? factory->GetCreator<RE::MessageBoxData>(strings->messageBoxData) : nullptr;
		auto* data = creator ? creator->Create() : nullptr;
		if (!data) {
			logs::error("Could not create a MessageBox");
			return;
		}
		data->bodyText = a_body.c_str();
		for (const auto& button : a_buttons) {
			data->buttonText.push_back(RE::BSString(button.c_str()));
		}
		data->buttonPressOffset = 0;
		data->cancelButtonIndex = static_cast<std::int32_t>(a_buttons.size()) - 1;
		data->isCancellable = true;
		data->callback = RE::make_smart<MenuCallback>(std::move(a_onPick));
		RE::MessageBoxMenu::QueueMessage(data);
	}

	// --- landing spot ---------------------------------------------------------

	struct LandingSpot
	{
		RE::NiPoint3 position;
		float        headingDegrees;
	};

	// Height of the first solid surface (terrain, rocks, buildings, trees) hit by a vertical ray.
	std::optional<float> SurfaceHeight(RE::TES* a_tes, float a_x, float a_y, float a_top, float a_bottom)
	{
		RE::bhkPickData pick;
		const float     scale = RE::bhkWorld::GetWorldScale();
		pick.rayInput.from = RE::hkVector4(RE::NiPoint3(a_x, a_y, a_top) * scale);
		pick.rayInput.to = RE::hkVector4(RE::NiPoint3(a_x, a_y, a_bottom) * scale);
		pick.rayInput.filterInfo.SetCollisionLayer(RE::COL_LAYER::kLOS);
		a_tes->Pick(pick);
		if (!pick.rayOutput.HasHit()) {
			return std::nullopt;
		}
		return a_top + (a_bottom - a_top) * pick.rayOutput.hitFraction;
	}

	// A flat, dry, unobstructed patch of ground ~1000 units from the player, preferring the
	// direction they face. The dragon spawns standing on it, so it never starts mid-air.
	std::optional<LandingSpot> FindLandingSpot(RE::PlayerCharacter* a_player)
	{
		auto* tes = RE::TES::GetSingleton();
		if (!tes) {
			return std::nullopt;
		}
		constexpr float pi = std::numbers::pi_v<float>;
		constexpr float distances[]{ 1000.0f, 1200.0f, 800.0f };
		constexpr float turns[]{ 0.0f, 0.5f, -0.5f, 1.0f, -1.0f, 1.6f, -1.6f, 2.4f, -2.4f, pi };
		constexpr std::size_t                     sampleCount = 5;  // center + 4 points on the footprint edge
		const std::array<RE::NiPoint3, sampleCount> samples{ RE::NiPoint3(0.0f, 0.0f, 0.0f), RE::NiPoint3(kFootprint, 0.0f, 0.0f), RE::NiPoint3(-kFootprint, 0.0f, 0.0f), RE::NiPoint3(0.0f, kFootprint, 0.0f), RE::NiPoint3(0.0f, -kFootprint, 0.0f) };

		const auto  origin = a_player->GetPosition();
		const float facing = a_player->GetAngleZ();  // radians, 0 = north (+Y), clockwise

		// Apocrypha has no usable terrain, its floors are plain statics: find those with a ray instead.
		const auto* world = a_player->GetWorldspace();
		const bool  hasTerrain = !world || world->flags.none(RE::TESWorldSpace::Flag::kNoLandscape);
		const auto  groundAt = [&](const RE::NiPoint3& a_point, float& a_height) {
			if (hasTerrain) {
				return tes->GetLandHeight(a_point, a_height);
			}
			const auto surface = SurfaceHeight(tes, a_point.x, a_point.y, origin.z + kFloorSearch, origin.z - kFloorSearch);
			a_height = surface.value_or(0.0f);
			return surface.has_value();
		};

		for (const float distance : distances) {
			for (const float turn : turns) {
				const float        angle = facing + turn;
				const RE::NiPoint3 center(origin.x + distance * std::sin(angle), origin.y + distance * std::cos(angle), origin.z);

				// The ground must be loaded, flat enough and not far above/below the player.
				std::array<float, sampleCount> ground{};
				bool                           valid = true;
				for (std::size_t i = 0; valid && i < sampleCount; ++i) {
					valid = groundAt(center + samples[i], ground[i]);
				}
				if (!valid) {
					continue;
				}
				const auto [low, high] = std::ranges::minmax(ground);
				if (high - low > kMaxRoughness || std::abs(high - origin.z) > kMaxRise) {
					continue;
				}

				// No landing in water.
				if (auto* cell = tes->GetCell(center)) {
					const float water = tes->GetWaterHeight(center, cell);
					if (std::isfinite(water) && water < 1.0e7f && water > low) {
						continue;
					}
				}

				// Nothing standing on or over the patch: from above, each ray must first hit the ground.
				bool clear = true;
				for (std::size_t i = 0; clear && i < sampleCount; ++i) {
					const auto point = center + samples[i];
					const auto surface = SurfaceHeight(tes, point.x, point.y, high + 2000.0f, ground[i] - 200.0f);
					clear = !surface || *surface <= ground[i] + 48.0f;
				}
				if (!clear) {
					continue;
				}

				const float heading = std::fmod((angle + pi) * 180.0f / pi + 720.0f, 360.0f);  // face the player
				return LandingSpot{ RE::NiPoint3(center.x, center.y, high + kSpawnClearance), heading };
			}
		}
		return std::nullopt;
	}

	// Base-game worldspaces must be listed in kSummonWorlds. A modded one must be a real exterior, judged by
	// its flags: small worlds and caves (fixed dimensions) are out, and so is a walled part of its parent,
	// which borrows the parent's terrain or sky cell. Just having a parent is fine: the Forgotten Vale and
	// the Soul Cairn do too, for the world map. One that is not on the vanilla tame list sets a_needsAllow:
	// the helper adds it at runtime so Bend Will works there.
	bool CanSummonIn(RE::TESWorldSpace* a_world, bool& a_needsAllow)
	{
		a_needsAllow = false;
		const auto* file = a_world ? a_world->GetFile(0) : nullptr;
		if (!file) {
			return false;
		}
		if (IsBaseGameFile(file)) {
			// During Miraak's last quest vanilla counts every dragon that dies in Apocrypha as one of his
			// three, and he can only be beaten while that count is exactly three. Stay out until it's done.
			const bool miraakAlive = !g_mq06->IsStopped() && !g_mq06->IsCompleted();
			return g_summonWorlds.contains(a_world->GetFormID()) && !(a_world == g_apocrypha && miraakAlive);
		}
		using Flag = RE::TESWorldSpace::Flag;
		using ParentUse = RE::TESWorldSpace::ParentUseFlag;
		if (a_world->flags.any(Flag::kSmallWorld, Flag::kFixedDimensions) ||
			(a_world->parentWorld && a_world->parentUseFlags.any(ParentUse::kUseLandData, ParentUse::kUseSkyCell))) {
			return false;
		}
		a_needsAllow = !g_tameWorlds->HasForm(a_world);
		return true;
	}

	// --- actions --------------------------------------------------------------

	bool IsCaptureCandidate(RE::Actor* a_actor, RE::Actor* a_player, RE::Actor* a_active)
	{
		return a_actor && a_actor != a_player && a_actor != a_active && !IsCaptureBlocked(a_actor->GetFormID()) &&
		       !a_actor->IsDead() && !a_actor->IsDisabled() && IsDragon(a_actor) &&
		       (a_actor->IsPlayerTeammate() || !a_actor->IsHostileToActor(a_player));
	}

	// The friendly dragon under the crosshair, else the nearest one in range. One the guard refuses is
	// only picked when no other is in range: choosing it then tells the player why.
	RE::Actor* FindCaptureTarget(RE::Actor* a_active)
	{
		auto* player = RE::PlayerCharacter::GetSingleton();
		if (const auto* crosshair = RE::CrosshairPickData::GetSingleton()) {
			const auto target = crosshair->GetActiveTarget();  // const on purpose, see below
			if (const auto ref = target.get()) {
				if (auto* actor = ref->As<RE::Actor>(); IsCaptureCandidate(actor, player, a_active)) {
					return actor;
				}
			}
		}
		RE::Actor* best = nullptr;
		std::pair  bestRank{ true, g_settings.captureRange };  // refused, distance
		// Not ForEachHighActor: it reads each handle as non-const, and that lookup (ID 12785) is missing from
		// the VR Address Library, which ends the game. The const one is there on every version.
		for (const auto& handle : RE::ProcessLists::GetSingleton()->highActorHandles) {
			const auto actor = handle.get();
			if (IsCaptureCandidate(actor.get(), player, a_active)) {
				const float distance = actor->GetPosition().GetDistance(player->GetPosition());
				if (distance <= g_settings.captureRange) {
					if (const std::pair rank{ ProtectionOf(actor.get()).Refuses(), distance }; rank <= bestRank) {
						bestRank = rank;
						best = actor.get();
					}
				}
			}
		}
		return best;
	}

	// Once the capture vanish has run. A placed dragon is kept (disabled) for good, so it also goes
	// to a vanilla holding cell: if anything re-enables it (its old enable parent after a reload,
	// another mod), it can't reappear in the world. Never killed: that would hand out its soul.
	void AfterCaptureVanish(RE::FormID a_id, bool a_deleted)
	{
		auto* dragon = RE::TESForm::LookupByID<RE::Actor>(a_id);
		if (!dragon || dragon->IsDeleted()) {
			return;
		}
		const bool disabled = dragon->IsDisabled();
		if (disabled && a_deleted) {
			return;
		}
		if (!disabled) {
			logs::warn("Captured dragon {:08X} is still enabled after its vanish; moving it out of the world", a_id);
		}
		auto* cell = RE::TESDataHandler::GetSingleton()->LookupForm<RE::TESObjectCELL>(kHoldingCell, "Skyrim.esm");
		if (!cell) {
			logs::error("Holding cell {:06X} not found; captured dragon {:08X} left where it is", kHoldingCell, a_id);
			return;
		}
		dragon->StopCombat();
		// TESObjectREFR::MoveTo_Impl (private in CommonLib): what Papyrus MoveTo runs, here to a cell.
		using MoveTo_t = void(RE::TESObjectREFR*, const RE::ObjectRefHandle&, RE::TESObjectCELL*, RE::TESWorldSpace*, const RE::NiPoint3&, const RE::NiPoint3&);
		static REL::Relocation<MoveTo_t> moveTo{ RELOCATION_ID(56227, 56626) };
		moveTo(dragon, RE::ObjectRefHandle(), cell, nullptr, RE::NiPoint3(), RE::NiPoint3());
		if (!dragon->IsDisabled()) {
			dragon->Disable();
		}
		logs::info("Captured dragon {:08X} parked in WIDeadBodyCleanupCell (disabled: {})", a_id, dragon->IsDisabled());
	}

	void Capture(RE::Actor* a_dragon)
	{
		// Re-checked here: the target was picked when the menu opened.
		if (!a_dragon || a_dragon->IsDead() || a_dragon->IsDisabled() || !IsDragon(a_dragon) || IsCaptureBlocked(a_dragon->GetFormID())) {
			Notify(Tr("notify.noDragonToCapture", "There is no dragon to capture."));
			return;
		}
		const auto name = NameOf(a_dragon);
		const auto protection = ProtectionOf(a_dragon);
		if (protection.Refuses()) {
			logs::info("Refused to capture {} ({:08X}): {}", name, a_dragon->GetFormID(), protection.reason);
			if (protection.kind == Protection::Kind::kConjured) {
				Notify(Tr("notify.refusedConjured", "{name} is a conjured dragon and can't be captured.", { { "name", name } }));
			} else {
				Notify(Tr("notify.refusedUnique", "{name} is a unique or quest dragon and can't be captured.", { { "name", name } }));
			}
			return;
		}
		if (g_collection.size() >= kMaxSlots) {
			Notify(Tr("notify.collectionFull", "Your collection is full ({count}/{max}). Release a dragon first.", { { "count", std::to_string(g_collection.size()) }, { "max", std::to_string(kMaxSlots) } }));
			return;
		}
		if (PlayerIsRiding(a_dragon)) {
			Notify(Tr("notify.dismountToCapture", "Dismount before capturing this dragon."));
			return;
		}
		auto*       npc = StorableBase(a_dragon);
		const auto* file = npc ? npc->GetFile(0) : nullptr;
		if (!file) {
			Notify(Tr("notify.cannotCapture", "This dragon cannot be captured."));
			return;
		}

		if (protection.kind != Protection::Kind::kNone) {
			logs::info("{} ({:08X}) is a unique or quest dragon ({}); allowed by bAllowUniqueCapture", name, a_dragon->GetFormID(), protection.reason);
		}
		Record record{ std::string(file->GetFilename()), npc->GetLocalFormID(), name };
		logs::info("Captured {} ({:06X} in {}) from reference {:08X}", record.name, record.localID, record.plugin, a_dragon->GetFormID());
		Notify(Tr("notify.captured", "Captured {name}!", { { "name", record.name } }));
		g_collection.push_back(std::move(record));

		// Placed lair/quest dragons are often tied to an enable parent (e.g. a marker enabled by the
		// main quest). Papyrus Disable() refuses such a reference, so it would stay in the world.
		if (a_dragon->extraList.HasType(RE::ExtraDataType::kEnableStateParent)) {
			logs::info("Removing the enable parent of {:08X} so it can be disabled", a_dragon->GetFormID());
			a_dragon->extraList.RemoveByType(RE::ExtraDataType::kEnableStateParent);
		}

		// Only dynamic (0xFF) references are deleted. Dragons placed by a plugin are just disabled,
		// so mod scripts and triggers that point at them keep working.
		const auto id = a_dragon->GetFormID();
		const bool dynamic = a_dragon->IsDynamicForm();
		BlockCapture(id);  // no second capture while it vanishes
		CallHelperThen([id, dynamic] { AfterCaptureVanish(id, dynamic); }, "Capture", a_dragon, dynamic);
	}

	void Recall()
	{
		auto* active = GetActiveDragon(true);
		if (!active) {
			return;
		}
		if (PlayerIsRiding(active)) {
			Notify(Tr("notify.dismountToRecall", "Dismount before recalling your dragon."));
			return;
		}
		Notify(Tr("notify.recalled", "{name} returns to your collection.", { { "name", ActiveName(active) } }));
		ClearActive();
		CallHelper("Recall", active);
	}

	void Summon(std::size_t a_slot)
	{
		auto*        player = RE::PlayerCharacter::GetSingleton();
		const Record record = g_collection[a_slot];  // a copy: GetActiveDragon below may change the collection

		// The place comes first: nothing is spawned or changed until it is known to be fine. Some caves
		// (Eldergleam, Shadowgreen...) are small worldspaces rather than interior cells; unlike cities,
		// those have fixed dimensions.
		const auto* cell = player->GetParentCell();
		auto*       world = player->GetWorldspace();
		bool        allowWorld = false;
		if (!cell || cell->IsInteriorCell() || !CanSummonIn(world, allowWorld)) {
			const bool indoors = !cell || cell->IsInteriorCell() || (world && world->flags.any(RE::TESWorldSpace::Flag::kFixedDimensions));
			logs::info("Refused to summon: {} ({:08X})", indoors ? "indoors" : "worldspace not allowed", world ? world->GetFormID() : cell ? cell->GetFormID() : 0);
			Notify(indoors ? Tr("notify.mustBeOutdoors", "You must be outdoors to summon a dragon.") : Tr("notify.cannotSummonHere", "Dragons can't be summoned here."));
			return;
		}
		if (const auto seconds = RecoverySeconds(record); seconds > 0) {
			Notify(Tr("notify.recovering", "{name} is still recovering ({seconds}s).", { { "name", record.name }, { "seconds", std::to_string(seconds) } }));
			return;
		}
		auto* npc = RE::TESDataHandler::GetSingleton()->LookupForm<RE::TESNPC>(record.localID, record.plugin);
		if (!npc) {
			Notify(Tr("notify.pluginMissing", "{name} can't be summoned: {plugin} is not loaded.", { { "name", record.name }, { "plugin", record.plugin } }));
			return;
		}
		auto* previous = GetActiveDragon(false);
		if (previous && PlayerIsRiding(previous)) {
			Notify(Tr("notify.dismountToRecall", "Dismount before recalling your dragon."));
			return;
		}
		const auto spot = FindLandingSpot(player);
		if (!spot) {
			Notify(Tr("notify.noRoom", "There is no room for a dragon to land here."));
			return;
		}

		// Persistent, so it never despawns and Recall works from anywhere.
		const auto ref = player->PlaceObjectAtMe(npc, true);
		auto*      dragon = ref ? ref->As<RE::Actor>() : nullptr;
		if (!dragon) {
			Notify(Tr("notify.noAnswer", "{name} did not answer.", { { "name", record.name } }));
			return;
		}
		dragon->Disable();  // hidden until the helper has made it an ally and moved it into place
		BlockCapture(dragon->GetFormID());  // already owned: never capturable
		KeepFaintable(dragon);

		// Vanilla leaves Blackreach, the Forgotten Vale and the Soul Cairn off its tame list, so the dragon is
		// only an ally there. Adding them would let the player tame the story dragons that live in them.
		const bool rideable = allowWorld || g_tameWorlds->HasForm(world);

		g_active = { dragon->GetFormID(), npc->GetFormID(), static_cast<std::int32_t>(a_slot) };
		logs::info("Summoned {} as {:08X} in worldspace {:08X} ({})", record.name, dragon->GetFormID(), world->GetFormID(), allowWorld ? "added to the vanilla tame list" : rideable ? "on the vanilla tame list" : "not on the vanilla tame list, ally only");
		Notify(Tr("notify.summoned", "{name} answers your call!", { { "name", record.name } }));
		if (!rideable) {
			Notify(Tr("notify.cannotRideHere", "Bend Will doesn't work here: {name} will fight for you but can't be ridden.", { { "name", record.name } }));
		}

		// Faint mode also strips its inventory. Once Bend Will has taken it into its alias, the
		// callback re-applies the essential flag.
		const auto offset = spot->position - player->GetPosition();
		const auto summoned = dragon->GetFormID();
		CallHelperThen([summoned] {
			if (g_active.ref == summoned) {
				KeepFaintable(GetActiveDragon(false));
			}
		},
			"Summon", dragon, previous, offset.x, offset.y, offset.z, spot->headingDegrees, allowWorld ? world : nullptr, rideable, !g_settings.permadeath,
			Tr("notify.bendWillBusy", "Another dragon is bound by Bend Will. Yours can't be ridden until it is gone."));
	}

	void Release(std::size_t a_slot)
	{
		const auto slot = static_cast<std::int32_t>(a_slot);
		if (slot == g_active.slot) {
			if (auto* active = GetActiveDragon(false)) {
				if (PlayerIsRiding(active)) {
					Notify(Tr("notify.dismountToRelease", "Dismount before releasing this dragon."));
					return;
				}
				ClearActive();
				CallHelper("Recall", active);
			}
		}
		Notify(Tr("notify.released", "Released {name}.", { { "name", g_collection[a_slot].name } }));
		g_collection.erase(g_collection.begin() + static_cast<std::ptrdiff_t>(a_slot));
		if (g_active.slot > slot) {
			--g_active.slot;
		} else if (g_active.slot == slot) {
			g_active.slot = -1;
		}
	}

	// --- menus ----------------------------------------------------------------

	void ConfirmRelease(std::size_t a_slot)
	{
		const auto name = g_collection[a_slot].name;
		ShowMenu(Tr("menu.releaseConfirm", "Release {name}? It will leave your collection for good.", { { "name", name } }), { Tr("menu.releaseButton", "Release"), Tr("menu.cancel", "Cancel") }, [a_slot, name](std::size_t a_pick) {
			GetActiveDragon(false);  // as in OpenSlotMenu
			if (a_pick == 0 && a_slot < g_collection.size() && g_collection[a_slot].name == name) {
				Release(a_slot);
			}
		});
	}

	void OpenSlotMenu(const std::string& a_title, void (*a_onPick)(std::size_t))
	{
		std::vector<std::string> names;
		std::vector<std::string> buttons;
		for (std::size_t i = 0; i < g_collection.size(); ++i) {
			names.push_back(g_collection[i].name);
			auto label = g_collection[i].name;
			if (g_active.ref && static_cast<std::int32_t>(i) == g_active.slot) {
				label += " " + Tr("menu.tagOut", "(out)");
			} else if (const auto seconds = RecoverySeconds(g_collection[i]); seconds > 0) {
				label += " " + Tr("menu.tagRecovering", "(recovering: {seconds}s)", { { "seconds", std::to_string(seconds) } });
			}
			buttons.push_back(std::move(label));
		}
		buttons.push_back(Tr("menu.cancel", "Cancel"));
		// Ignore the pick if the collection changed while the box was open (a capture, a death...).
		ShowMenu(a_title, buttons, [a_onPick, names](std::size_t a_pick) {
			GetActiveDragon(false);  // settles a death first: it removes a slot
			if (a_pick < names.size() && std::ranges::equal(names, g_collection, {}, {}, &Record::name)) {
				a_onPick(a_pick);
			}
		});
	}

	enum class Action
	{
		kCapture,
		kSummon,
		kRecall,
		kRelease
	};

	void OpenMainMenu()
	{
		if (!EnsureHelperLoaded()) {
			return;  // a capture or summon would stop halfway
		}
		auto* active = GetActiveDragon(true);
		auto* target = FindCaptureTarget(active);

		std::vector<std::string> buttons;
		std::vector<Action>      actions;
		if (target) {
			buttons.push_back(Tr("menu.capture", "Capture {name}", { { "name", NameOf(target) } }));
			actions.push_back(Action::kCapture);
		}
		if (!g_collection.empty()) {
			buttons.push_back(Tr("menu.summon", "Summon Dragon"));
			actions.push_back(Action::kSummon);
		}
		if (active) {
			buttons.push_back(Tr("menu.recall", "Recall {name}", { { "name", ActiveName(active) } }));
			actions.push_back(Action::kRecall);
		}
		if (!g_collection.empty()) {
			buttons.push_back(Tr("menu.release", "Release Dragon"));
			actions.push_back(Action::kRelease);
		}
		if (actions.empty()) {
			Notify(Tr("notify.nothingToDo", "No friendly dragon nearby to capture."));
			return;
		}
		buttons.push_back(Tr("menu.cancel", "Cancel"));

		const auto targetHandle = target ? target->GetHandle() : RE::ActorHandle{};
		const auto title = Tr("menu.title", "Dovahmon: {count}/{max} dragons stored", { { "count", std::to_string(g_collection.size()) }, { "max", std::to_string(kMaxSlots) } });
		ShowMenu(title, buttons, [actions, targetHandle](std::size_t a_pick) {
			if (a_pick >= actions.size()) {
				return;  // Cancel
			}
			switch (actions[a_pick]) {
			case Action::kCapture:
				{
					const auto dragon = targetHandle.get();
					Capture(dragon.get());
				}
				break;
			case Action::kSummon:
				OpenSlotMenu(Tr("menu.summonWhich", "Summon which dragon?"), Summon);
				break;
			case Action::kRecall:
				Recall();
				break;
			case Action::kRelease:
				OpenSlotMenu(Tr("menu.releaseWhich", "Release which dragon? It leaves your collection for good."), ConfirmRelease);
				break;
			}
		});
	}

	bool CanOpenMenu()
	{
		auto*       ui = RE::UI::GetSingleton();
		auto*       player = RE::PlayerCharacter::GetSingleton();
		const auto* controls = RE::ControlMap::GetSingleton();
		if (!ui || !player || !controls || !player->Is3DLoaded() || ui->GameIsPaused()) {
			return false;
		}
		// Not every menu pauses the game: never open while the player types (naming an enchanted item...).
		return controls->GetRuntimeData().textEntryCount <= 0 && !SKSEMenuFramework::IsAnyBlockingWindowOpened() &&
		       !ui->IsMenuOpen(RE::Console::MENU_NAME) && !ui->IsMenuOpen(RE::DialogueMenu::MENU_NAME) &&
		       !ui->IsMenuOpen(RE::CraftingMenu::MENU_NAME) && !ui->IsMenuOpen(RE::MessageBoxMenu::MENU_NAME);
	}

	class InputSink final : public RE::BSTEventSink<RE::InputEvent*>
	{
	public:
		static InputSink* GetSingleton()
		{
			static InputSink singleton;
			return &singleton;
		}

		RE::BSEventNotifyControl ProcessEvent(RE::InputEvent* const* a_events, RE::BSTEventSource<RE::InputEvent*>*) override
		{
			for (auto* event = a_events ? *a_events : nullptr; event; event = event->next) {
				const auto* button = event->AsButtonEvent();
				if (button && button->IsDown() && button->GetDevice() == RE::INPUT_DEVICE::kKeyboard &&
					button->GetIDCode() == g_settings.menuKey && CanOpenMenu()) {
					SKSE::GetTaskInterface()->AddTask(OpenMainMenu);
					break;
				}
			}
			return RE::BSEventNotifyControl::kContinue;
		}
	};

	// --- game events ----------------------------------------------------------

	RE::Actor* AsActiveDragon(RE::TESObjectREFR* a_ref)
	{
		return a_ref && g_active.ref && a_ref->GetFormID() == g_active.ref ? a_ref->As<RE::Actor>() : nullptr;
	}

	// Events can come from a worker thread, but the collection and the game may only be touched on the main one.
	// Runs a_then there, if this is still the summoned dragon by then.
	void OnMainThread(RE::TESObjectREFR* a_ref, void (*a_then)(RE::Actor*))
	{
		if (AsActiveDragon(a_ref)) {
			SKSE::GetTaskInterface()->AddTask([id = a_ref->GetFormID(), a_then] {
				if (auto* dragon = AsActiveDragon(RE::TESForm::LookupByID<RE::Actor>(id))) {
					a_then(dragon);
				}
			});
		}
	}

	class EventSink final :
		public RE::BSTEventSink<RE::TESDeathEvent>,
		public RE::BSTEventSink<RE::TESEnterBleedoutEvent>,
		public RE::BSTEventSink<RE::TESCombatEvent>
	{
	public:
		static EventSink* GetSingleton()
		{
			static EventSink singleton;
			return &singleton;
		}

		// Sent when it starts dying and again once dead; the first one clears the active dragon.
		RE::BSEventNotifyControl ProcessEvent(const RE::TESDeathEvent* a_event, RE::BSTEventSource<RE::TESDeathEvent>*) override
		{
			OnMainThread(a_event ? a_event->actorDying.get() : nullptr, OnActiveDied);
			return RE::BSEventNotifyControl::kContinue;
		}

		// Only an essential dragon bleeds out: any in faint mode, and in permadeath mode a captured story
		// dragon whose own record is essential (bAllowUniqueCapture). It can't die, so it faints too.
		RE::BSEventNotifyControl ProcessEvent(const RE::TESEnterBleedoutEvent* a_event, RE::BSTEventSource<RE::TESEnterBleedoutEvent>*) override
		{
			if (const auto* dragon = a_event ? AsActiveDragon(a_event->actor.get()) : nullptr) {
				QueueDefeat(dragon->GetFormID());
			}
			return RE::BSEventNotifyControl::kContinue;
		}

		// A fight is starting: make sure faint mode still holds.
		RE::BSEventNotifyControl ProcessEvent(const RE::TESCombatEvent* a_event, RE::BSTEventSource<RE::TESCombatEvent>*) override
		{
			OnMainThread(a_event ? a_event->actor.get() : nullptr, KeepFaintable);
			return RE::BSEventNotifyControl::kContinue;
		}
	};

	// --- in-game settings (SKSE Menu Framework, optional) ---------------------

	// Main thread: bPermadeath changed, so update the summoned dragon's own essential flag.
	void ApplyDeathModeToActive()
	{
		auto* dragon = GetActiveDragon(false);  // already makes it essential in faint mode
		if (dragon && g_settings.permadeath && !dragon->IsDead()) {
			if (const auto* base = dragon->GetActorBase(); !base || !base->IsEssential()) {
				dragon->GetActorRuntimeData().boolFlags.reset(RE::Actor::BOOL_FLAGS::kEssential);
			}
		}
	}

	namespace Menu
	{
		bool g_capturingKey = false;
		bool g_captureFresh = false;

		// "K", "F5", "Right Ctrl"... for a DirectInput scan code.
		std::string KeyName(std::uint32_t a_dik)
		{
			const auto lParam = static_cast<LONG>(((a_dik & 0x7F) << 16) | ((a_dik & 0x80) ? (1u << 24) : 0u));
			wchar_t    wide[64]{};
			char       utf8[128]{};
			if (GetKeyNameTextW(lParam, wide, 64) > 0 && WideCharToMultiByte(CP_UTF8, 0, wide, -1, utf8, sizeof(utf8), nullptr, nullptr) > 0) {
				return utf8;
			}
			return std::format("Key {}", a_dik);
		}

		// The keyboard key pressed since the last call, as a DirectInput scan code (0 if none).
		// a_reset only records what is already held, e.g. the key that pressed the button.
		std::uint32_t PollPressedKey(bool a_reset)
		{
			static std::array<bool, 256> wasDown{};
			std::uint32_t                 pressed = 0;
			for (int vk = 0x08; vk < 0xFF; ++vk) {  // below 0x08 are mouse buttons
				if (vk == VK_SHIFT || vk == VK_CONTROL || vk == VK_MENU) {
					continue;  // polled through their left/right variants
				}
				const bool down = (GetAsyncKeyState(vk) & 0x8000) != 0;
				if (down && !wasDown[vk] && !a_reset && !pressed) {
					const UINT scan = MapVirtualKeyW(static_cast<UINT>(vk), MAPVK_VK_TO_VSC_EX);
					pressed = (scan & 0xFF) | ((scan & 0xFF00) == 0xE000 ? 0x80 : 0);  // extended keys sit at +0x80
				}
				wasDown[vk] = down;
			}
			return pressed;
		}

		void Tooltip(const char* a_text)
		{
			if (ImGuiMCP::IsItemHovered()) {
				ImGuiMCP::SetTooltip("%s", a_text);
			}
		}

		// Runs on SMF's render thread. Values apply at once; game objects are touched via a main-thread task.
		void __stdcall Render()
		{
			bool save = false;

			ImGuiMCP::SeparatorText(Tr("smf.headerDefeat", "When a summoned dragon falls").c_str());
			bool permadeath = g_settings.permadeath;
			if (ImGuiMCP::Checkbox(Tr("smf.permadeath", "Permadeath").c_str(), &permadeath)) {
				g_settings.permadeath = permadeath;
				SKSE::GetTaskInterface()->AddTask(ApplyDeathModeToActive);
				save = true;
			}
			Tooltip(Tr("smf.permadeathTip",
				"On: a summoned dragon that dies is lost for good. Its corpse keeps its soul and loot.\n"
				"Off (Faint + Cooldown): it can't die and carries no items. When beaten it faints,\n"
				"is recalled, and must rest before it can be summoned again.")
						.c_str());

			ImGuiMCP::BeginDisabled(g_settings.permadeath);
			float cooldown = g_settings.defeatCooldown;
			if (ImGuiMCP::SliderFloat(Tr("smf.cooldown", "Defeat cooldown").c_str(), &cooldown, 10.0f, 600.0f, SliderFormat("smf.unitSeconds", "s").c_str())) {
				g_settings.defeatCooldown = cooldown;
			}
			save |= ImGuiMCP::IsItemDeactivatedAfterEdit();
			ImGuiMCP::EndDisabled();
			if (g_settings.permadeath) {
				ImGuiMCP::SameLine();
				ImGuiMCP::TextDisabled("%s", Tr("smf.faintOnly", "(Faint + Cooldown only)").c_str());
			}
			Tooltip(Tr("smf.cooldownTip", "Real-time seconds a fainted dragon rests. Waiting or sleeping shortens it, like a shout cooldown.").c_str());

			ImGuiMCP::SeparatorText(Tr("smf.headerGeneral", "General").c_str());
			float range = g_settings.captureRange;
			if (ImGuiMCP::SliderFloat(Tr("smf.captureRange", "Capture range").c_str(), &range, 1000.0f, 10000.0f, SliderFormat("smf.unitDistance", "units").c_str())) {
				g_settings.captureRange = range;
			}
			save |= ImGuiMCP::IsItemDeactivatedAfterEdit();
			Tooltip(Tr("smf.captureRangeTip", "How far to look for a friendly dragon when none is under the crosshair.").c_str());

			bool allowUnique = g_settings.allowUnique;
			if (ImGuiMCP::Checkbox(Tr("smf.allowUnique", "Allow capturing unique and quest dragons").c_str(), &allowUnique)) {
				g_settings.allowUnique = allowUnique;
				save = true;
			}
			Tooltip(Tr("smf.allowUniqueTip",
				"Off (recommended): story, named and essential dragons (Paarthurnax, Odahviing, Alduin...) are refused,\n"
				"and so is any dragon an active quest is after (bounties, dragon hunts).\n"
				"On, at your own risk: capturing one removes it from the world and can break its quest for good.\n"
				"Make a save first. Conjured dragons can never be captured.")
						.c_str());

			const auto keyLabel = g_capturingKey ? Tr("smf.pressKey", "Press a key (Esc cancels)") : KeyName(g_settings.menuKey);
			if (ImGuiMCP::Button(std::format("{}###menukey", keyLabel).c_str()) && !g_capturingKey) {
				g_capturingKey = true;
				g_captureFresh = true;
			}
			ImGuiMCP::SameLine();
			ImGuiMCP::Text("%s", Tr("smf.menuKey", "Menu key").c_str());
			if (g_capturingKey) {
				const auto key = PollPressedKey(g_captureFresh);
				g_captureFresh = false;
				if (key) {
					g_capturingKey = false;
					if (key != 0x01) {  // Esc
						g_settings.menuKey = key;
						save = true;
					}
				}
			}

			if (save) {
				SaveSettings();
			}
		}

		void Register()
		{
			if (!SKSEMenuFramework::IsInstalled() || !GetMenuFrameworkModule()) {
				logs::info("SKSE Menu Framework not found; settings come from Dovahmon.ini only");
				return;
			}
			// Everything Render calls. The header doesn't check, so a version without one of them would crash.
			for (const auto* name : { "igBeginDisabled", "igButton", "igCheckbox", "igEndDisabled", "igIsItemDeactivatedAfterEdit", "igIsItemHovered",
					 "igSameLine", "igSeparatorText", "igSetTooltipV", "igSliderFloat", "igTextDisabledV", "igTextV" }) {
				if (!GetProcAddress(GetMenuFrameworkModule(), name)) {
					logs::warn("This SKSE Menu Framework version lacks {}; settings come from Dovahmon.ini only", name);
					return;
				}
			}
			SKSEMenuFramework::SetSection("Dovahmon");
			SKSEMenuFramework::AddSectionItem(Tr("smf.settings", "Settings"), Render);
			logs::info("Settings menu added to SKSE Menu Framework");
		}
	}

	// --- co-save --------------------------------------------------------------

	void WriteString(SKSE::SerializationInterface* a_intfc, const std::string& a_text)
	{
		const auto length = static_cast<std::uint32_t>(a_text.size());
		a_intfc->WriteRecordData(length);
		a_intfc->WriteRecordData(a_text.data(), length);
	}

	bool ReadString(SKSE::SerializationInterface* a_intfc, std::string& a_text)
	{
		std::uint32_t length = 0;
		if (a_intfc->ReadRecordData(length) != sizeof(length) || length > 1024) {
			return false;
		}
		a_text.resize(length);
		return a_intfc->ReadRecordData(a_text.data(), length) == length;
	}

	void OnSave(SKSE::SerializationInterface* a_intfc)
	{
		if (a_intfc->OpenRecord(kCollectionRecord, kCollectionVersion)) {
			a_intfc->WriteRecordData(static_cast<std::uint32_t>(g_collection.size()));
			for (const auto& record : g_collection) {
				WriteString(a_intfc, record.plugin);
				a_intfc->WriteRecordData(record.localID);
				WriteString(a_intfc, record.name);
				a_intfc->WriteRecordData(record.cooldownEnd);
			}
		}
		if (a_intfc->OpenRecord(kActiveRecord, kActiveVersion)) {
			a_intfc->WriteRecordData(g_active.ref);
			a_intfc->WriteRecordData(g_active.base);
			a_intfc->WriteRecordData(g_active.slot);
		}
	}

	void OnLoad(SKSE::SerializationInterface* a_intfc)
	{
		g_collection.clear();
		ClearActive();
		std::uint32_t type = 0;
		std::uint32_t version = 0;
		std::uint32_t length = 0;
		while (a_intfc->GetNextRecordInfo(type, version, length)) {
			if (type == kCollectionRecord && version >= 1 && version <= kCollectionVersion) {
				std::uint32_t count = 0;
				a_intfc->ReadRecordData(count);
				for (std::uint32_t i = 0; i < count; ++i) {
					Record record;
					const bool read = ReadString(a_intfc, record.plugin) && a_intfc->ReadRecordData(record.localID) == sizeof(record.localID) &&
					                  ReadString(a_intfc, record.name) &&
					                  (version < 2 || a_intfc->ReadRecordData(record.cooldownEnd) == sizeof(record.cooldownEnd));  // v1: no cooldown
					if (!read) {
						logs::error("Co-save collection is truncated; kept {} dragon(s)", g_collection.size());
						break;
					}
					if (!std::isfinite(record.cooldownEnd)) {
						record.cooldownEnd = 0.0f;
					}
					if (g_collection.size() < kMaxSlots) {
						g_collection.push_back(std::move(record));
					}
				}
			} else if (type == kActiveRecord && version == kActiveVersion) {
				ActiveDragon active;
				const bool   read = a_intfc->ReadRecordData(active.ref) == sizeof(active.ref) &&
				                  a_intfc->ReadRecordData(active.base) == sizeof(active.base) &&
				                  a_intfc->ReadRecordData(active.slot) == sizeof(active.slot);
				// 0xFF ids resolve to themselves; a base from a removed plugin fails and drops the record.
				if (read && active.ref && a_intfc->ResolveFormID(active.ref, active.ref) && a_intfc->ResolveFormID(active.base, active.base)) {
					g_active = active;
				}
			} else {
				logs::warn("Skipping co-save record {:08X} with unknown version {}", type, version);
			}
		}
		ResetCaptureBlocks();  // keeps the loaded save's summoned dragon uncapturable
		logs::info("Loaded {} stored dragon(s); summoned reference {:08X}", g_collection.size(), g_active.ref);
	}

	void OnRevert(SKSE::SerializationInterface*)
	{
		g_collection.clear();
		ClearActive();
		ResetCaptureBlocks();
	}

	void OnSKSEMessage(SKSE::MessagingInterface::Message* a_message)
	{
		if (!a_message) {
			return;
		}
		if (a_message->type == SKSE::MessagingInterface::kDataLoaded && LoadForms()) {
			RE::BSInputDeviceManager::GetSingleton()->AddEventSink(InputSink::GetSingleton());
			auto* events = RE::ScriptEventSourceHolder::GetSingleton();
			events->AddEventSink<RE::TESDeathEvent>(EventSink::GetSingleton());
			events->AddEventSink<RE::TESEnterBleedoutEvent>(EventSink::GetSingleton());
			events->AddEventSink<RE::TESCombatEvent>(EventSink::GetSingleton());
			g_ready = true;
			Menu::Register();
			logs::info("Ready");
		} else if (a_message->type == SKSE::MessagingInterface::kPostLoadGame && g_ready) {
			GetActiveDragon(false);  // re-applies faint mode; handles a dragon that died before the save
		}
	}
}

SKSE_PLUGIN_LOAD(const SKSE::LoadInterface* a_skse)
{
	SKSE::Init(a_skse);
	KillHook::Install();
	logs::info("{} v{} loading", SKSE::GetPluginName(), SKSE::GetPluginVersion().string("."));

	LoadSettings();
	LoadTranslation();

	const auto* serialization = SKSE::GetSerializationInterface();
	serialization->SetUniqueID(kCosaveID);
	serialization->SetSaveCallback(OnSave);
	serialization->SetLoadCallback(OnLoad);
	serialization->SetRevertCallback(OnRevert);

	return SKSE::GetMessagingInterface()->RegisterListener(OnSKSEMessage);
}
