#include <algorithm>
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#define BOOST_FILESYSTEM_NO_LIB
#define BOOST_SYSTEM_NO_LIB
#define BOOST_ERROR_CODE_HEADER_ONLY

#include <Windows.h>
#include <limits.h>
#include <kenshi/gui/DatapanelGUI.h>
#include <kenshi/gui/MainBarGUI.h>
#include <kenshi/gui/ForgottenGUI.h>
#include <mygui/MyGUI_TextBox.h>
#include <mygui/MyGUI_TabControl.h>
#include <mygui/MyGUI_TabItem.h>
#include <kenshi/gui/OptionsWindow.h>
#include <cstdlib>
#include <intrin.h>
#include <string.h>
#include <stdio.h>
#include <wchar.h>
#include <float.h>
#include <string>
#include <map>
#include <set>
#include <vector>

#include <Debug.h>
#include <core/Functions.h>

#include <deque>
#include <kenshi/CharStats.h>
#include <kenshi/Damages.h>
#include <kenshi/Building/ProductionBuilding.h>
#include <kenshi/Building/CraftingBuilding.h>
#include <kenshi/Research.h>
#include <kenshi/combat/CombatClass.h>
#include <kenshi/Building/ResearchBuilding.h>
#include <kenshi/Building/CraftingBuilding.h>
#include <kenshi/Building/FarmBuilding.h>
#include <kenshi/Research.h>
#include <kenshi/Character.h>
#include <kenshi/RaceData.h>
#include <kenshi/MedicalSystem.h>
#include <kenshi/Inventory.h>
#include <kenshi/Item.h>
#include <kenshi/Gear.h>
#include <kenshi/GunClass.h>
#include <kenshi/GameData.h>
#include <kenshi/util/StringPair.h>
#include <kenshi/util/lektor.h>
#include <kenshi/gui/DataPanelLine.h>
#include <kenshi/gui/ToolTip.h>
#include <kenshi/gui/CharacterStatsWindow.h>
#include <kenshi/ModInfo.h>
#include <kenshi/GameWorld.h>
#include <kenshi/Globals.h>
#include <kenshi/Kenshi.h>
#include <new>
#include <kenshi/LocaleInfo.h>

namespace
{
    // フックで呼び出す元のゲーム関数の型。
    typedef void (*RecalculateFn)(Character*);
    typedef void (*EquipmentChangeFn)(Character*, const std::string&, Item*);
    typedef void (*SetWeaponFn)(CharStats*, Weapon*);
    typedef void (*StatsDestructorFn)(CharStats*);
    typedef float (*StrengthFn)(const CharStats*);
    typedef float (*StealthFn)(const CharStats*, bool);

    RecalculateFn Recalculate_Original = NULL;
    EquipmentChangeFn EquipItem_Original = NULL;
    EquipmentChangeFn UnequipItem_Original = NULL;
    SetWeaponFn SetWeapon_Original = NULL;
    StatsDestructorFn StatsDestructor_Original = NULL;
    StrengthFn Strength_Original = NULL;
    StealthFn Stealth_Original = NULL;

    volatile LONG enabled = 0;
    volatile LONG accessoryEquipmentEnabled = 0;
    volatile LONG prostheticsEnabled = 0;
    volatile LONG updateLogCount = 0;
    volatile LONG strengthLogCount = 0;
    volatile LONG stealthLogCount = 0;
    volatile LONG invalidLogCount = 0;

    SRWLOCK cacheLock = SRWLOCK_INIT;
    SRWLOCK logLock = SRWLOCK_INIT;

    __declspec(thread) bool inspecting = false;

    const std::string hungerRateKey("ese hunger rate mult");
    volatile LONG hungerRateEnabled = 0;
    const std::string healRateKey("ese heal rate mult");
    const std::string darknessReductionKey("ese darkness penalty reduction");
    volatile LONG darknessReductionEnabled = 0;
    volatile LONG healRateEnabled = 0;

    const std::string indoorCombatSpeedKey("ese indoor combat speed mult");
    volatile LONG indoorCombatSpeedEnabled = 0;

    const std::string strengthKey("ese strength mult");
    const std::string strengthAddKey("ese strength bonus");
    const std::string legacyStrengthAddKey("ese strength add");
    const std::string dexterityAddKey("ese dexterity bonus");
    const std::string legacyDexterityAddKey("ese dexterity add");
    const std::string stealthKey("ese stealth mult");
    const std::string assassinationKey("ese assassination mult");
    const std::string dexterityKey("ese dexterity mult");
    const std::string dodgeKey("ese dodge mult");
    const std::string meleeDefenceKey("ese melee defence mult");
    const std::string lockpickingKey("ese lockpicking mult");
    const std::string scienceKey("ese science mult");
    const std::string labouringKey("ese labouring mult");
    const std::string meleeAttackKey("ese melee attack mult");

    struct ConfiguredStat
    {
        StatsEnumerated stat;
        std::string key;
        const char* japaneseLabel;
        const char* englishLabel;
        const char* logName;
    };

    const ConfiguredStat configuredStats[] =
    {
        {STAT_FARMING, "ese farming mult", "\xE8\xBE\xB2\xE4\xBD\x9C (ESE)", "Farming (ESE)", "Farming"},
        {STAT_COOKING, "ese cooking mult", "\xE6\x96\x99\xE7\x90\x86 (ESE)", "Cooking (ESE)", "Cooking"},
        {STAT_ENGINEERING, "ese engineering mult", "\xE3\x82\xA8\xE3\x83\xB3\xE3\x82\xB8\xE3\x83\x8B\xE3\x82\xA2 (ESE)", "Engineer (ESE)", "Engineering"},
        {STAT_SMITHING_WEAPON, "ese weapon smithing mult", "\xE9\x8D\x9B\xE5\x86\xB6 (\xE6\xAD\xA6\xE5\x99\xA8) (ESE)", "Weapon smith (ESE)", "Weapon Smithing"},
        {STAT_SMITHING_ARMOUR, "ese armour smithing mult", "\xE9\x8D\x9B\xE5\x86\xB6 (\xE9\x98\xB2\xE5\x85\xB7) (ESE)", "Armour smith (ESE)", "Armour Smithing"},
        {STAT_SMITHING_BOW, "ese bow smithing mult", "\xE3\x82\xAF\xE3\x83\xAD\xE3\x82\xB9\xE3\x83\x9C\xE3\x82\xA6\xE9\x8D\x9B\xE5\x86\xB6 (ESE)", "Crossbow smith (ESE)", "Bow Smithing"},
        {STAT_PERCEPTION, "ese perception mult", "\xE7\x9F\xA5\xE8\xA6\x9A (ESE)", "Perception (ESE)", "Perception"},
        {STAT_CROSSBOWS, "ese crossbows mult", "\xE3\x82\xAF\xE3\x83\xAD\xE3\x82\xB9\xE3\x83\x9C\xE3\x82\xA6 (ESE)", "Crossbows (ESE)", "Crossbows"},
        {STAT_TURRETS, "ese turrets mult", "\xE7\xA0\xB2\xE5\x8F\xB0 (ESE)", "Turrets (ESE)", "Turrets"},
        {STAT_FRIENDLY_FIRE, "ese friendly fire avoidance mult", "\xE9\xAB\x98\xE7\xB2\xBE\xE5\xBA\xA6\xE5\xB0\x84\xE6\x92\x83 (ESE)", "Precision shooting (ESE)", "Friendly Fire Avoidance"},
        {STAT_MEDIC, "ese medic mult", "\xE5\x8C\xBB\xE7\x99\x82 (ESE)", "Field medic (ESE)", "Medic"},
        {STAT_ROBOTICS, "ese robotics mult", "\xE3\x83\xAD\xE3\x83\x9C\xE3\x83\x83\xE3\x83\x88\xE5\xB7\xA5\xE5\xAD\xA6 (ESE)", "Robotics (ESE)", "Robotics"},
        {STAT_ATHLETICS, "ese athletics mult", "\xE9\x81\x8B\xE5\x8B\x95\xE8\x83\xBD\xE5\x8A\x9B (ESE)", "Athletics (ESE)", "Athletics"},
        {STAT_SWIMMING, "ese swimming mult", "\xE6\xB0\xB4\xE6\xB3\xB3 (ESE)", "Swimming (ESE)", "Swimming"},
        {STAT_THIEVING, "ese thieving mult", "\xE7\xAA\x83\xE7\x9B\x97 (ESE)", "Thievery (ESE)", "Thievery"},
        {STAT_TOUGHNESS, "ese toughness mult", "\xE6\x89\x93\xE3\x81\x9F\xE3\x82\x8C\xE5\xBC\xB7\xE3\x81\x95 (ESE)", "Toughness (ESE)", "Toughness"},
        {STAT_MARTIALARTS, "ese martial arts mult", "\xE6\xAD\xA6\xE8\xA1\x93 (ESE)", "Martial arts (ESE)", "MartialArts"},
    };
    const size_t configuredStatCount = sizeof(configuredStats) / sizeof(configuredStats[0]);

    struct FlatBonusStat
    {
        StatsEnumerated stat;
        std::string key;
    };

    const FlatBonusStat flatBonusStats[] =
    {
        {STAT_ASSASSINATION, "ese assassination bonus"},
        {STAT_TOUGHNESS, "ese toughness bonus"},
        {STAT_MELEE_ATTACK, "ese melee attack bonus"},
        {STAT_MELEE_DEFENCE, "ese melee defence bonus"},
        {STAT_DODGE, "ese dodge bonus"},
        {STAT_LOCKPICKING, "ese lockpicking bonus"},
        {STAT_ATHLETICS, "ese athletics bonus"},
        {STAT_SWIMMING, "ese swimming bonus"},
        {STAT_STEALTH, "ese stealth bonus"},
        {STAT_MARTIALARTS, "ese martial arts bonus"},
        {STAT_SCIENCE, "ese science bonus"},
        {STAT_LABOURING, "ese labouring bonus"},
        {STAT_FARMING, "ese farming bonus"},
        {STAT_COOKING, "ese cooking bonus"},
        {STAT_ENGINEERING, "ese engineering bonus"},
        {STAT_SMITHING_WEAPON, "ese weapon smithing bonus"},
        {STAT_SMITHING_ARMOUR, "ese armour smithing bonus"},
        {STAT_SMITHING_BOW, "ese bow smithing bonus"},
        {STAT_PERCEPTION, "ese perception bonus"},
        {STAT_CROSSBOWS, "ese crossbows bonus"},
        {STAT_TURRETS, "ese turrets bonus"},
        {STAT_FRIENDLY_FIRE, "ese friendly fire avoidance bonus"},
        {STAT_MEDIC, "ese medic bonus"},
        {STAT_ROBOTICS, "ese robotics bonus"},
        {STAT_THIEVING, "ese thieving bonus"},
    };
    const size_t flatBonusStatCount = sizeof(flatBonusStats) / sizeof(flatBonusStats[0]);

    struct WeatherProtectionField
    {
        WeatherAffecting weather;
        std::string key;
    };

    const WeatherProtectionField weatherProtectionFields[] = {
        { WA_ACID, "ese acid protection" },
        { WA_BURNING, "ese burning protection" },
        { WA_DUSTSTORM, "ese duststorm protection" },
        { WA_GAS, "ese gas protection" }
    };
    const size_t weatherProtectionFieldCount =
        sizeof(weatherProtectionFields) / sizeof(weatherProtectionFields[0]);

    struct Modifiers
    {
        float strength;
        float strengthAdd;
        float dexterityAdd;
        float stealth;
        float assassination;
        float dexterity;
        float dodge;
        float meleeDefence;
        float lockpicking;
        float science;
        float labouring;
        float configured[configuredStatCount];
        float flatBonus[STAT_END];
        float meleeAttack;
        float indoorAccessorySpeed;
        float hungerRate;
        float healRate;
        float darknessReduction;
        float criticalEquipmentChance;
        float weatherDeltas[weatherProtectionFieldCount];

        Modifiers()
            : strength(1.0f),
              strengthAdd(0.0f),
              dexterityAdd(0.0f),
              stealth(1.0f),
              assassination(1.0f),
              dexterity(1.0f),
              dodge(1.0f),
              meleeDefence(1.0f),
              lockpicking(1.0f),
              science(1.0f),
              labouring(1.0f),
              meleeAttack(1.0f),
              indoorAccessorySpeed(1.0f),
              hungerRate(1.0f),
              healRate(1.0f), darknessReduction(0.0f), criticalEquipmentChance(0.0f)
        {
            for (size_t i = 0; i < configuredStatCount; ++i)
                configured[i] = 1.0f;
            for (size_t i = 0; i < STAT_END; ++i)
                flatBonus[i] = 0.0f;
            for (size_t i = 0; i < weatherProtectionFieldCount; ++i)
                weatherDeltas[i] = 0.0f;
        }
    };


    // 装備ツールチップにESE補正欄を追加するための定義。
    typedef Ogre::vector<StringPair>::type TooltipLines;

    typedef void (*ArmourTooltipFn)(Armour*, TooltipLines&);
    typedef void (*SwordTooltipFn)(Sword*, TooltipLines&);
    typedef void (*CrossbowTooltipFn)(Crossbow*, TooltipLines&);

    typedef void (*ContainerTooltipFn)(ContainerItem*, TooltipLines&);
    typedef void (*ItemTooltipFn)(Item*, TooltipLines&);

    ContainerTooltipFn BackpackTooltip_Original = NULL;
    ItemTooltipFn BeltTooltip_Original = NULL;
    ArmourTooltipFn ArmourTooltip_Original = NULL;
    SwordTooltipFn SwordTooltip_Original = NULL;
    CrossbowTooltipFn CrossbowTooltip_Original = NULL;

    volatile LONG tooltipEnabled = 0;
    volatile LONG tooltipLogCount = 0;
    volatile LONG tooltipErrorCount = 0;

    typedef std::map<const CharStats*, Modifiers> ModifierCache;

    ModifierCache cache;

    class ExclusiveLock
    {
        SRWLOCK* lock;

        ExclusiveLock(const ExclusiveLock&);
        ExclusiveLock& operator=(const ExclusiveLock&);

    public:
        explicit ExclusiveLock(SRWLOCK* value)
            : lock(value)
        {
            AcquireSRWLockExclusive(lock);
        }

        ~ExclusiveLock()
        {
            ReleaseSRWLockExclusive(lock);
        }
    };

    class SharedLock
    {
        SRWLOCK* lock;

        SharedLock(const SharedLock&);
        SharedLock& operator=(const SharedLock&);

    public:
        explicit SharedLock(SRWLOCK* value)
            : lock(value)
        {
            AcquireSRWLockShared(lock);
        }

        ~SharedLock()
        {
            ReleaseSRWLockShared(lock);
        }
    };

    class InspectionGuard
    {
    public:
        InspectionGuard()
        {
            inspecting = true;
        }

        ~InspectionGuard()
        {
            inspecting = false;
        }
    };

    bool IsEnabled()
    {
        return InterlockedCompareExchange(
            &enabled, 0, 0
        ) != 0;
    }

    void WriteLog(const char* message)
    {
        ExclusiveLock guard(&logLock);
        DebugLog(message);
    }

    bool IsValidMultiplier(float value)
    {
        return _finite(value) != 0 &&
               value >= 0.0f;
    }

    float ReadMultiplier(
        const GameData* data,
        const std::string& key
    )
    {
        if (!data)
            return 1.0f;

        const auto it = data->fdata.find(key);

        if (it == data->fdata.end())
            return 1.0f;

        const float value = it->second;

        if (!IsValidMultiplier(value))
        {
            if (InterlockedIncrement(&invalidLogCount) <= 30)
            {
                char message[512];

                _snprintf_s(
                    message,
                    sizeof(message),
                    _TRUNCATE,
                    "[ESE] Invalid multiplier: item=%s key=%s value=%g",
                    data->stringID.c_str(),
                    key.c_str(),
                    value
                );

                WriteLog(message);
            }

            return 1.0f;
        }

        return value;
    }

    float ReadHungerRateMultiplier(const GameData* data)
    {
        if (!data)
            return 1.0f;

        // 空腹率では負の倍率も有効。通常の減少を回復方向に反転させる設定として扱う。
        const auto entry = data->fdata.find(hungerRateKey);
        return entry != data->fdata.end() && _finite(entry->second) ? entry->second : 1.0f;
    }

    float ReadCriticalChance(const GameData* data)
    {
        if (!data) return 0.0f;
        switch (data->type) {
        case WEAPON: case CROSSBOW: case ARMOUR: case CONTAINER: case ITEM: case LIMB_REPLACEMENT: break;
        default: return 0.0f;
        }
        const auto entry = data->fdata.find("ese critical hit chance");
        if (entry == data->fdata.end() || !_finite(entry->second) || entry->second <= 0.0f) return 0.0f;
        return entry->second < 1.0f ? entry->second : 1.0f;
    }

    float ReadCrossbowArmourPenetration(const GameData* data)
    {
        if (!data || data->type != CROSSBOW)
            return 0.0f;
        const auto entry = data->fdata.find("armour penetration");
        if (entry == data->fdata.end() || !_finite(entry->second))
            return 0.0f;
        return (std::min)(1.0f, entry->second);
    }

    bool crossbowHarpoonReady = false;
    bool crossbowShotReady = false;

    float ReadDarknessReduction(const GameData* data)
    {
        if (!data) return 0.0f;
        const auto entry = data->fdata.find(darknessReductionKey);
        if (entry == data->fdata.end() || !_finite(entry->second) || entry->second <= 0.0f)
            return 0.0f;
        return entry->second < 1.0f ? entry->second : 1.0f;
    }

    bool ReadWeatherProtection(const GameData* data, size_t field, float& fraction)
    {
        if (!data)
            return false;

        const auto entry = data->fdata.find(weatherProtectionFields[field].key);
        if (entry == data->fdata.end() || !_finite(entry->second) ||
            entry->second < 0.0f || entry->second > 1.0f)
            return false;

        // バニラと同じ 0～1 の保護率を、単位変換をせずに渡す。
        fraction = entry->second;
        return true;
    }

    void AccumulateWeatherProtection(const Item* item, const GameData* data, Modifiers& result)
    {
        switch (data->type)
        {
        case ARMOUR:
        case WEAPON:
        case CROSSBOW:
        case CONTAINER:
        case ITEM:
        case LIMB_REPLACEMENT:
            break;
        default:
            return;
        }

        const Armour* const armour = data->type == ARMOUR ? static_cast<const Armour*>(item) : NULL;
        for (size_t field = 0; field < weatherProtectionFieldCount; ++field)
        {
            float configured;
            if (!ReadWeatherProtection(data, field, configured))
                continue;

            // 防具は元の保護率との差分を加える。他の装備は設定値をそのまま加える。
            const WeatherAffecting weather = weatherProtectionFields[field].weather;
            const float native = armour && armour->weatherProtections.count(weather)
                ? armour->weatherProtectionAmount : 0.0f;
            if (_finite(native))
                result.weatherDeltas[field] += configured - native;
        }
    }

    bool ReadIndoorCombatSpeed(const GameData* data, float& multiplier)
    {
        if (!data)
            return false;

        const auto entry = data->fdata.find(indoorCombatSpeedKey);
        // 1.0 は追加補正なし。項目のない防具と同様に通常倍率を使う。
        if (entry == data->fdata.end() || !IsValidMultiplier(entry->second) || entry->second == 1.0f)
            return false;

        multiplier = entry->second;
        return true;
    }

    void EraseModifiers(const CharStats* stats)
    {
        if (!stats)
            return;

        ExclusiveLock guard(&cacheLock);
        cache.erase(stats);
    }

    Modifiers GetModifiers(const CharStats* stats)
    {
        Modifiers result;

        if (!stats || !IsEnabled())
            return result;

        SharedLock guard(&cacheLock);

        ModifierCache::const_iterator it =
            cache.find(stats);

        if (it != cache.end())
            result = it->second;

        return result;
    }

    float ReadFlatAddition(const GameData* data, const std::string& key,
        const std::string& legacyKey)
    {
        if (!data)
            return 0.0f;

        const auto current = data->fdata.find(key);
        if (current != data->fdata.end())
            return _finite(current->second) ? current->second : 0.0f;

        const auto legacy = data->fdata.find(legacyKey);
        return legacy != data->fdata.end() && _finite(legacy->second) ?
            legacy->second : 0.0f;
    }

    void ReadConfiguredFlatBonuses(const GameData* data, float* bonuses)
    {
        for (size_t i = 0; i < flatBonusStatCount; ++i)
        {
            const FlatBonusStat& entry = flatBonusStats[i];
            const auto found = data->fdata.find(entry.key);
            if (found != data->fdata.end() && _finite(found->second))
                bonuses[entry.stat] += found->second;
        }
    }

    void AccumulateItem(
        const Item* item,
        std::set<const Item*>& seen,
        Modifiers& result,
        bool installedLimb = false,
        bool accessorySlot = false
    )
    {
        if (!item || (!installedLimb && !item->isEquipped))
            return;

        if (!seen.insert(item).second)
            return;

        const GameData* data = item->data;

        if (!data)
            return;

        AccumulateWeatherProtection(item, data, result);
        // Only the actual attacking weapon is added at impact, never spare weapons.
        if (data->type != WEAPON && data->type != CROSSBOW)
        {
            result.criticalEquipmentChance += ReadCriticalChance(data);
            if (result.criticalEquipmentChance > 1.0f) result.criticalEquipmentChance = 1.0f;
        }
        result.darknessReduction += ReadDarknessReduction(data);
        if (result.darknessReduction > 1.0f) result.darknessReduction = 1.0f;

        // 装備の倍率は積、固定値は和として result に集計し、キャラクター単位の補正に使う。
        result.strength *=
            ReadMultiplier(data, strengthKey);
        result.strengthAdd += ReadFlatAddition(data, strengthAddKey, legacyStrengthAddKey);
        result.dexterityAdd += ReadFlatAddition(data, dexterityAddKey, legacyDexterityAddKey);

        result.stealth *=
            ReadMultiplier(data, stealthKey);
        result.assassination *= ReadMultiplier(data, assassinationKey);
        result.dexterity *= ReadMultiplier(data, dexterityKey);
        result.dodge *= ReadMultiplier(data, dodgeKey);
        result.meleeDefence *= ReadMultiplier(data, meleeDefenceKey);
        result.lockpicking *= ReadMultiplier(data, lockpickingKey);
        result.science *= ReadMultiplier(data, scienceKey);
        result.labouring *= ReadMultiplier(data, labouringKey);
        for (size_t i = 0; i < configuredStatCount; ++i)
            result.configured[i] *= ReadMultiplier(data, configuredStats[i].key);
        result.meleeAttack *= ReadMultiplier(data, meleeAttackKey);
        result.hungerRate *= ReadHungerRateMultiplier(data);
        const float healRate = ReadMultiplier(data, healRateKey);
        result.healRate *= healRate;
        if (healRate != 1.0f)
        {
            static volatile LONG healItemSamples = 0;
            if (InterlockedCompareExchange(&healItemSamples, 0, 0) < 16 &&
                InterlockedIncrement(&healItemSamples) <= 16)
            {
                char message[320];
                sprintf_s(message, sizeof(message),
                    "[ESE] HEAL_RATE_ITEM item=%s mult=%.6f combined=%.6f",
                    data->stringID.c_str(), healRate, result.healRate);
                WriteLog(message);
            }
        }
        ReadConfiguredFlatBonuses(data, result.flatBonus);

        // 防具と戦闘中の武器は別経路で集計する。ここでは装備中の小物と義肢だけを加える。
        float indoorSpeed;
        if ((installedLimb || accessorySlot) &&
            (data->type == CONTAINER || data->type == ITEM || data->type == LIMB_REPLACEMENT) &&
            ReadIndoorCombatSpeed(data, indoorSpeed))
        {
            result.indoorAccessorySpeed *= indoorSpeed;
        }
    }

    bool AllowNpcEquipmentSample(volatile LONG& count)
    {
        return InterlockedCompareExchange(&count, 0, 0) < 32 &&
            InterlockedIncrement(&count) <= 32;
    }

    void LogNpcInput(const char* route, const CharStats* stats, float before,
        float used, bool applied, volatile LONG& count, bool alreadyEffective = false)
    {
        if (!AllowNpcEquipmentSample(count))
            return;

        char message[256];
        sprintf_s(message, sizeof(message),
            "[ESE] NPC_INPUT route=%s stats=%p before=%.6f used=%.6f applied=%d alreadyEffective=%d",
            route, static_cast<const void*>(stats), before, used, applied ? 1 : 0,
            alreadyEffective ? 1 : 0);
        WriteLog(message);
    }

    void StoreModifiers(
        CharStats* stats,
        const Modifiers& result,
        const Character* character,
        const char* source
    )
    {
        bool changed = false;
        float previousHealRate = 1.0f;
        unsigned int weatherChanges = 0;

        {
            ExclusiveLock guard(&cacheLock);

            ModifierCache::iterator it =
                cache.find(stats);
            if (it != cache.end())
                previousHealRate = it->second.healRate;

            bool configuredStatsNeutral = true;
            bool configuredStatsChanged = false;
            for (size_t i = 0; i < weatherProtectionFieldCount; ++i)
            {
                configuredStatsNeutral = configuredStatsNeutral && result.weatherDeltas[i] == 0.0f;
                const float previous = it != cache.end() ? it->second.weatherDeltas[i] : 0.0f;
                if (previous != result.weatherDeltas[i])
                    weatherChanges |= 1u << i;
            }
            configuredStatsChanged = weatherChanges != 0;
            for (size_t i = 0; i < configuredStatCount; ++i)
            {
                configuredStatsNeutral = configuredStatsNeutral && result.configured[i] == 1.0f;
                configuredStatsChanged = configuredStatsChanged ||
                    (it != cache.end() && it->second.configured[i] != result.configured[i]);
            }

            for (size_t i = 0; i < flatBonusStatCount; ++i)
            {
                const StatsEnumerated stat = flatBonusStats[i].stat;
                configuredStatsNeutral =
                    configuredStatsNeutral && result.flatBonus[stat] == 0.0f;
                configuredStatsChanged = configuredStatsChanged ||
                    (it != cache.end() && it->second.flatBonus[stat] != result.flatBonus[stat]);
            }

            if (configuredStatsNeutral && result.criticalEquipmentChance == 0.0f && result.darknessReduction == 0.0f && result.indoorAccessorySpeed == 1.0f &&
                result.hungerRate == 1.0f && result.healRate == 1.0f && result.strengthAdd == 0.0f &&
                result.dexterityAdd == 0.0f && result.strength == 1.0f &&
                result.stealth == 1.0f && result.assassination == 1.0f && result.dexterity == 1.0f && result.dodge == 1.0f && result.meleeAttack == 1.0f && result.meleeDefence == 1.0f && result.lockpicking == 1.0f && result.science == 1.0f && result.labouring == 1.0f)
            {
                if (it != cache.end())
                {
                    cache.erase(it);
                    changed = true;
                }
            }
            else
            {
                if (configuredStatsChanged || it == cache.end() ||
                    it->second.indoorAccessorySpeed != result.indoorAccessorySpeed ||
                    it->second.hungerRate != result.hungerRate ||
                    it->second.healRate != result.healRate ||
                    it->second.darknessReduction != result.darknessReduction ||
                    it->second.criticalEquipmentChance != result.criticalEquipmentChance ||
                    it->second.strengthAdd != result.strengthAdd ||
                    it->second.dexterityAdd != result.dexterityAdd ||
                    it->second.strength != result.strength ||
                    it->second.stealth != result.stealth ||
                    it->second.assassination != result.assassination ||
                    it->second.dexterity != result.dexterity ||
                    it->second.dodge != result.dodge ||
                    it->second.meleeAttack != result.meleeAttack ||
                    it->second.meleeDefence != result.meleeDefence ||
                    it->second.lockpicking != result.lockpicking ||
                    it->second.science != result.science ||
                    it->second.labouring != result.labouring)
                {
                    cache[stats] = result;
                    changed = true;
                }
            }
        }

        const bool player = character->isPlayerCharacter();
        if (player && weatherChanges != 0)
        {
            char message[384];
            sprintf_s(message, sizeof(message),
                "[ESE] WEATHER_EQUIPMENT stats=%p character=\"%s\" source=%s acid=%+.4f"
                " burning=%+.4f duststorms=%+.4f gas=%+.4f",
                static_cast<const void*>(stats), character->displayName.c_str(), source,
                result.weatherDeltas[0], result.weatherDeltas[1],
                result.weatherDeltas[2], result.weatherDeltas[3]);
            WriteLog(message);
        }
        if (previousHealRate != result.healRate ||
            (player && (strcmp(source, "equipItem") == 0 || strcmp(source, "unequipItem") == 0)))
        {
            char message[512];
            sprintf_s(message, sizeof(message),
                "[ESE] HEAL_RATE_CACHE stats=%p character=\"%s\" source=%s before=%.6f mult=%.6f",
                static_cast<const void*>(stats), character->displayName.c_str(),
                source, previousHealRate, result.healRate);
            WriteLog(message);
        }

        if (!changed)
            return;

        if (!player)
        {
            static volatile LONG npcEquipmentSamples = 0;
            if (AllowNpcEquipmentSample(npcEquipmentSamples))
            {
                char message[512];
                sprintf_s(message, sizeof(message),
                    "[ESE] NPC_EQUIPMENT stats=%p character=\"%s\" source=%s"
                    " defenceMult=%.4f defenceBonus=%.4f toughnessBonus=%.4f",
                    static_cast<const void*>(stats), character->displayName.c_str(), source,
                    result.meleeDefence, result.flatBonus[STAT_MELEE_DEFENCE],
                    result.flatBonus[STAT_TOUGHNESS]);
                WriteLog(message);
            }
            return;
        }

        if (InterlockedIncrement(&updateLogCount) <= 2000)
        {
            char message[1024];

            _snprintf_s(
                message,
                sizeof(message),
                _TRUNCATE,
                "[ESE] UPDATE character=\"%s\" stats=%p source=%s strength=%.4f stealth=%.4f assassination=%.4f dexterity=%.4f dodge=%.4f meleeAttack=%.4f meleeDefence=%.4f lockpicking=%.4f science=%.4f labouring=%.4f thread=%lu",
                character->displayName.c_str(),
                static_cast<const void*>(stats),
                source,
                result.strength,
                result.stealth,
                result.assassination,
                result.dexterity,
                result.dodge,
                result.meleeAttack,
                result.meleeDefence,
                result.lockpicking,
                result.science,
                result.labouring,
                GetCurrentThreadId()
            );

            WriteLog(message);
        }
    }

    void AccumulateEquipmentSection(
        Inventory* inventory,
        AttachSlot slot,
        std::set<const Item*>& seen,
        Modifiers& result
    )
    {
        const InventorySection* section = inventory->getSectionOfType(slot);
        if (!section || !section->isAnEquippedItemSection)
            return;

        const Ogre::vector<InventorySection::SectionItem>::type& items =
            section->getItems();
        for (size_t i = 0; i < items.size(); ++i)
        {
            AccumulateItem(items[i].item, seen, result, false, true);
        }
    }

    // バックパックなどに入っている予備の義肢は集計しない。
    // 装着状態とアイテム種別の両方を確かめ、欠損部位や義肢以外のデータを除外する。
    void AccumulateInstalledLimbs(Character* character,
        std::set<const Item*>& seen, Modifiers& result)
    {
        const RobotLimbs* const limbs = character->medical.robotLimbs;
        if (InterlockedCompareExchange(&prostheticsEnabled, 0, 0) == 0 ||
            !limbs || limbs->character != character)
            return;

        for (int slot = RobotLimbs::LEFT_ARM; slot < RobotLimbs::NULL_LIMB; ++slot)
        {
            const Item* const item = limbs->items[slot];
            if (limbs->states[slot] == LIMB_REPLACED && item &&
                item->data && item->data->type == LIMB_REPLACEMENT)
                // 装着状態の義肢だけを、他の装備と共通の補正集計 AccumulateItem に渡す。
                AccumulateItem(item, seen, result, true);
        }
    }

    // 現在の装備から result を組み直し、装備を外したときも古い補正が残らないようにする。
    void RefreshModifiers(
        Character* character,
        const char* source
    )
    {
        if (!character || inspecting || !IsEnabled())
            return;

        InspectionGuard inspection;

        CharStats* stats = character->getStats();

        if (!stats)
            return;

        if (stats->me != character)
            return;

        Modifiers result;

        try
        {
            std::set<const Item*> seen;

            Inventory* inventory =
                character->getInventory();

            if (!inventory)
            {
                StoreModifiers(stats, Modifiers(), character, source);
                return;
            }

            AccumulateItem(
                inventory->getPrimaryWeapon(),
                seen,
                result
            );

            AccumulateItem(
                inventory->getSecondaryWeapon(),
                seen,
                result
            );

            const lektor<Armour*>& armourList =
                character->medical.armourList;

            if (armourList.size() > armourList.capacity() ||
                armourList.size() > 256 ||
                (armourList.size() != 0 && !armourList.valid()))
            {
                StoreModifiers(stats, Modifiers(), character, source);
                WriteLog("[ESE] Invalid armour list. Modifiers cleared.");
                return;
            }

            for (uint32_t i = 0; i < armourList.size(); ++i)
            {
                AccumulateItem(
                    armourList[i],
                    seen,
                    result
                );
            }

            if (InterlockedCompareExchange(
                &accessoryEquipmentEnabled, 0, 0) != 0)
            {
                AccumulateEquipmentSection(
                    inventory, ATTACH_BACKPACK, seen, result);
                AccumulateEquipmentSection(
                    inventory, ATTACH_BELT, seen, result);
            }

            AccumulateInstalledLimbs(character, seen, result);

            for (size_t i = 0; i < flatBonusStatCount; ++i)
            {
                float& bonus = result.flatBonus[flatBonusStats[i].stat];
                if (!_finite(bonus))
                    bonus = 0.0f;
            }

            if (!_finite(result.strengthAdd))
                result.strengthAdd = 0.0f;
            if (!_finite(result.dexterityAdd))
                result.dexterityAdd = 0.0f;

            if (!IsValidMultiplier(result.strength))
                result.strength = 1.0f;

            if (!IsValidMultiplier(result.stealth))
                result.stealth = 1.0f;

            if (!IsValidMultiplier(result.assassination))
                result.assassination = 1.0f;

            if (!IsValidMultiplier(result.dexterity))
                result.dexterity = 1.0f;

            if (!IsValidMultiplier(result.dodge))
                result.dodge = 1.0f;

            if (!IsValidMultiplier(result.meleeDefence))
                result.meleeDefence = 1.0f;

            if (!IsValidMultiplier(result.lockpicking))
                result.lockpicking = 1.0f;

            if (!IsValidMultiplier(result.science))
                result.science = 1.0f;

            if (!IsValidMultiplier(result.labouring))
                result.labouring = 1.0f;
            for (size_t i = 0; i < configuredStatCount; ++i)
            {
                if (!IsValidMultiplier(result.configured[i]))
                    result.configured[i] = 1.0f;
            }

            if (!IsValidMultiplier(result.meleeAttack))
                result.meleeAttack = 1.0f;

            if (!IsValidMultiplier(result.indoorAccessorySpeed))
                result.indoorAccessorySpeed = 1.0f;
            if (!_finite(result.hungerRate))
                result.hungerRate = 1.0f;
            if (!IsValidMultiplier(result.healRate))
                result.healRate = 1.0f;

            StoreModifiers(
                stats,
                result,
                character,
                source
            );
        }
        catch (...)
        {
            EraseModifiers(stats);
            WriteLog("[ESE] Equipment refresh exception. Modifiers cleared.");
        }
    }

    float ApplyMultiplier(
        const char* statName,
        const CharStats* self,
        float originalValue,
        float multiplier,
        volatile LONG* counter,
        float addition = 0.0f
    )
    {
        if (multiplier == 1.0f && addition == 0.0f)
            return originalValue;

        // 呼び出し元に返す補正値は、元の値に装備倍率を掛けたあとで固定値を加えて求める。
        const float scaled = originalValue * multiplier + addition;
        const float result =
            _finite(scaled) && addition != 0.0f && scaled < 0.0f ? 0.0f : scaled;

        if (!_finite(result))
            return originalValue;

        const LONG count =
            InterlockedIncrement(counter);

        if (count <= 20 ||
            (count > 0 && count % 5000 == 0))
        {
            char message[512];

            sprintf_s(
                message,
                sizeof(message),
                "[ESE] APPLY stat=%s original=%.4f multiplier=%.4f result=%.4f stats=%p count=%ld add=%.4f",
                statName,
                originalValue,
                multiplier,
                result,
                static_cast<const void*>(self),
                count,
                addition
            );

            WriteLog(message);
        }

        return result;
    }

    float CaptureIndoorAccessorySpeed(Character* character);
    void RefreshAfterAccessoryChange(Character* character, const char* source, float previous);

    void EquipItem_Hook(
        Character* self, const std::string& section, Item* item)
    {
        const float previous = CaptureIndoorAccessorySpeed(self);
        EquipItem_Original(self, section, item);
        if (InterlockedCompareExchange(&accessoryEquipmentEnabled, 0, 0) != 0)
            RefreshAfterAccessoryChange(self, "equipItem", previous);
    }

    void UnequipItem_Hook(
        Character* self, const std::string& section, Item* item)
    {
        const float previous = CaptureIndoorAccessorySpeed(self);
        UnequipItem_Original(self, section, item);
        if (InterlockedCompareExchange(&accessoryEquipmentEnabled, 0, 0) != 0)
            RefreshAfterAccessoryChange(self, "unequipItem", previous);
    }

    typedef void (*NotifyIndoorsFn)(Character*, const hand&);
    NotifyIndoorsFn NotifyIndoors_Original = NULL;
    typedef void (*IndoorCharacterUpdateFn)(Character*);
    IndoorCharacterUpdateFn IndoorCharacterUpdate_Original = NULL;
    __declspec(thread) Character* updatingIndoorCombatSpeed = NULL;

    SRWLOCK indoorSpeedLock = SRWLOCK_INIT;
    std::map<const CharStats*, float> indoorSpeedApplied;

    bool HasAppliedIndoorSpeed(const CharStats* stats)
    {
        if (!stats)
            return false;

        SharedLock guard(&indoorSpeedLock);
        return indoorSpeedApplied.find(stats) != indoorSpeedApplied.end();
    }

    float GetAppliedIndoorSpeed(const CharStats* stats)
    {
        SharedLock guard(&indoorSpeedLock);
        const auto found = indoorSpeedApplied.find(stats);
        return found != indoorSpeedApplied.end() ? found->second : 1.0f;
    }

    void SetAppliedIndoorSpeed(const CharStats* stats, bool applied, float multiplier = 1.0f)
    {
        if (!stats)
            return;

        ExclusiveLock guard(&indoorSpeedLock);
        if (applied)
            indoorSpeedApplied[stats] = multiplier;
        else
            indoorSpeedApplied.erase(stats);
    }

    bool CanUpdateIndoorCombatSpeed(const Character* character)
    {
        return character && character != updatingIndoorCombatSpeed && !inspecting && IsEnabled() &&
            InterlockedCompareExchange(&indoorCombatSpeedEnabled, 0, 0) != 0;
    }

    class IndoorArmourSpeeds
    {
    public:
        explicit IndoorArmourSpeeds(Character* character) : count(0)
        {
            Inventory* inventory = character->getInventory();
            if (!inventory)
                return;

            const lektor<InventorySection*>& sections = inventory->getAllSections();
            if (sections.size() > sections.capacity() ||
                (sections.size() != 0 && !sections.valid()))
                return;

            // 装備一覧を先に取得する。元の再計算中に medical.armourList が組み直されても、
            // 装着したばかりの防具を今回の計算に含められる。
            for (uint32_t i = 0; i < sections.size(); ++i)
            {
                const InventorySection* section = sections[i];
                if (!section || !section->isAnEquippedItemSection)
                    continue;

                const Ogre::vector<InventorySection::SectionItem>::type& items = section->getItems();
                for (size_t j = 0; j < items.size(); ++j)
                {
                    Item* item = items[j].item;
                    float indoors;
                    if (!item || !item->isEquipped || !item->data || item->data->type != ARMOUR ||
                        !ReadIndoorCombatSpeed(item->data, indoors))
                        continue;

                    Armour* armour = static_cast<Armour*>(item);
                    const float outdoors = armour->combatSpeedMult;
                    const float effective = outdoors * indoors;
                    if (!IsValidMultiplier(outdoors) || !IsValidMultiplier(effective) ||
                        effective == outdoors)
                        continue;

                    size_t k = 0;
                    while (k < count && entries[k].armour != armour)
                        ++k;
                    if (k != count)
                        continue;

                    if (count == sizeof(entries) / sizeof(entries[0]))
                    {
                        count = 0;
                        return;
                    }

                    Entry& entry = entries[count++];
                    entry.armour = armour;
                    entry.outdoors = outdoors;
                    entry.indoors = effective;
                    entry.multiplier = indoors;
                }
            }
        }

        bool empty() const { return count == 0; }
        size_t size() const { return count; }

        float multiplier() const
        {
            float effective = 1.0f;
            for (size_t i = 0; i < count; ++i)
                effective *= entries[i].multiplier;
            return effective;
        }

        void recalculate(Character* character, bool indoors) const
        {
            // 防具単体の倍率だけを元の集計処理に渡す。他の防具やバックパックも通常どおり集計される。
            RestoreOutdoorSpeeds restore(entries, indoors ? count : 0);
            Recalculate_Original(character);
        }

    private:
        struct Entry
        {
            Armour* armour;
            float outdoors;
            float indoors;
            float multiplier;
        };

        class RestoreOutdoorSpeeds
        {
        public:
            RestoreOutdoorSpeeds(const Entry* entries, size_t count) : entries(entries), count(count)
            {
                for (size_t i = 0; i < count; ++i)
                    entries[i].armour->combatSpeedMult = entries[i].indoors;
            }

            ~RestoreOutdoorSpeeds()
            {
                for (size_t i = 0; i < count; ++i)
                    entries[i].armour->combatSpeedMult = entries[i].outdoors;
            }

        private:
            const Entry* entries;
            size_t count;
        };

        Entry entries[64];
        size_t count;
    };

    class IndoorEquipmentRecalculation
    {
    public:
        explicit IndoorEquipmentRecalculation(Character* character)
            : previous(updatingIndoorCombatSpeed)
        {
            updatingIndoorCombatSpeed = character;
        }

        ~IndoorEquipmentRecalculation()
        {
            updatingIndoorCombatSpeed = previous;
        }

    private:
        Character* previous;
    };

    float GetIndoorWeaponSpeed(const CharStats* stats)
    {
        // 装備枠ではなく、現在の戦闘計算で使われている武器だけを読む。
        const Item* weapon = stats ? stats->weapon.getItem() : NULL;
        float multiplier;
        if (weapon && weapon->data &&
            (weapon->data->type == WEAPON || weapon->data->type == CROSSBOW) &&
            ReadIndoorCombatSpeed(weapon->data, multiplier))
            return multiplier;

        return 1.0f;
    }

    float CaptureIndoorAccessorySpeed(Character* character)
    {
        if (CanUpdateIndoorCombatSpeed(character) && static_cast<bool>(character->isIndoors()))
            return GetModifiers(character->getStats()).indoorAccessorySpeed;

        return 1.0f;
    }

    float ApplyIndoorSpeedFactor(float& equipmentSpeed, float factor)
    {
        if (factor != 1.0f)
        {
            const float adjusted = equipmentSpeed * factor;
            if (IsValidMultiplier(adjusted))
            {
                equipmentSpeed = adjusted;
                return factor;
            }
        }

        return 1.0f;
    }

    bool RefreshIndoorWeaponWeightSpeed(CharStats* stats);

    void LogIndoorCombatSpeed(CharStats* stats, const char* route, bool indoors,
        size_t armourCount, float weaponFactor, float accessoryFactor, float gearBefore,
        float weightBefore, bool weightRefreshed)
    {
        if (!stats || !stats->me || !stats->me->isPlayerCharacter())
            return;

        const Item* const weapon = stats->weapon.getItem();
        const GameData* const data = weapon ? weapon->data : NULL;
        bool weaponConfigured = false;
        float weaponSetting = 1.0f;
        if (data)
        {
            const auto found = data->fdata.find(indoorCombatSpeedKey);
            if (found != data->fdata.end())
            {
                weaponConfigured = true;
                weaponSetting = found->second;
            }
        }

        char message[640];
        _snprintf_s(message, sizeof(message), _TRUNCATE,
            "[ESE] INDOOR_COMBAT_SPEED route=%s stats=%p indoors=%d armour=%u weaponFactor=%.6f"
            " accessoryFactor=%.6f gearBefore=%.6f gearUsed=%.6f attackSpeed=%.6f blockSpeed=%.6f"
            " weightBefore=%.6f weightUsed=%.6f weightRefreshed=%d"
            " weaponConfigured=%d weaponSetting=%.6f weaponId=\"%s\"",
            route, static_cast<void*>(stats), indoors ? 1 : 0,
            static_cast<unsigned int>(armourCount), weaponFactor, accessoryFactor, gearBefore,
            stats->combatSpeedMultiplier, stats->attackSpeed, stats->blockSpeed,
            weightBefore, stats->weaponWeightSpeedMult, weightRefreshed ? 1 : 0,
            weaponConfigured ? 1 : 0, weaponSetting, data ? data->stringID.c_str() : "");
        WriteLog(message);
    }

    void RecalculateIndoorEquipment(Character* character, const IndoorArmourSpeeds& armour,
        bool indoors, bool forceSpeedRefresh, const char* route, float before)
    {
        IndoorEquipmentRecalculation recalculating(character);
        armour.recalculate(character, indoors);
        RefreshModifiers(character, "recalculateTotalEquipmentSkillBonus");

        CharStats* const stats = character->getStats();
        if (!stats)
            return;

        // 元の装備集計が書いた倍率に、武器・小物・義肢の屋内倍率を一度だけ掛ける。
        float weaponFactor = 1.0f;
        float accessoryFactor = 1.0f;
        if (indoors)
        {
            weaponFactor = ApplyIndoorSpeedFactor(stats->combatSpeedMultiplier, GetIndoorWeaponSpeed(stats));
            accessoryFactor = ApplyIndoorSpeedFactor(stats->combatSpeedMultiplier,
                GetModifiers(stats).indoorAccessorySpeed);
        }

        const bool adjusted = weaponFactor != 1.0f || accessoryFactor != 1.0f;
        const float indoorFactor = armour.multiplier() * weaponFactor * accessoryFactor;
        SetAppliedIndoorSpeed(stats, indoors && (!armour.empty() || adjusted),
            IsValidMultiplier(indoorFactor) ? indoorFactor : 1.0f);
        const bool gearChanged = before != stats->combatSpeedMultiplier;
        const float weightBefore = stats->weaponWeightSpeedMult;
        bool weightRefreshed = false;
        if (forceSpeedRefresh || adjusted || gearChanged)
        {
            // 装備倍率を書き替えた直後に、攻撃・防御速度が読む重量込みの倍率も更新する。
            weightRefreshed = RefreshIndoorWeaponWeightSpeed(stats);
            stats->_recalculateStats();
        }

        if (forceSpeedRefresh || ((!armour.empty() || adjusted) && gearChanged))
        {
            LogIndoorCombatSpeed(stats, route, indoors, armour.size(), weaponFactor, accessoryFactor,
                before, weightBefore, weightRefreshed);
        }
    }

    void RefreshAfterAccessoryChange(Character* character, const char* source, float previous)
    {
        RefreshModifiers(character, source);

        if (!CanUpdateIndoorCombatSpeed(character) || !static_cast<bool>(character->isIndoors()))
            return;

        const CharStats* const stats = character->getStats();
        if (stats && GetModifiers(stats).indoorAccessorySpeed != previous)
        {
            const IndoorArmourSpeeds armour(character);
            RecalculateIndoorEquipment(character, armour, true, true, source,
                stats->combatSpeedMultiplier);
        }
    }

    // 出口の通知を受け取れなかった場合も、屋内補正済みのキャラクターだけ通常倍率に戻す。
    void RestoreOutdoorCombatSpeed(Character* character, const char* route)
    {
        if (!CanUpdateIndoorCombatSpeed(character))
            return;

        const CharStats* const stats = character->getStats();
        if (HasAppliedIndoorSpeed(stats) && !static_cast<bool>(character->isIndoors()))
        {
            const IndoorArmourSpeeds armour(character);
            RecalculateIndoorEquipment(character, armour, false, true, route,
                stats->combatSpeedMultiplier);
        }
    }

    void IndoorCharacterUpdate_Hook(Character* self)
    {
        IndoorCharacterUpdate_Original(self);
        RestoreOutdoorCombatSpeed(self, "exitUpdate");
    }

    // 装備の再計算に合わせてESE補正を集計し直すフック。
    void Recalculate_Hook(Character* self)
    {
        if (CanUpdateIndoorCombatSpeed(self))
        {
            const bool indoors = static_cast<bool>(self->isIndoors());
            const CharStats* const stats = self->getStats();
            const bool restoring = !indoors && HasAppliedIndoorSpeed(stats);
            if (indoors || restoring)
            {
                const IndoorArmourSpeeds armour(self);
                const float before = stats ? stats->combatSpeedMultiplier : 1.0f;
                RecalculateIndoorEquipment(self, armour, indoors, restoring, "equipment", before);
                return;
            }
        }

        Recalculate_Original(self);
        RefreshModifiers(self, "recalculateTotalEquipmentSkillBonus");
    }

    void NotifyIndoors_Hook(Character* self, const hand& building)
    {
        if (!CanUpdateIndoorCombatSpeed(self))
        {
            NotifyIndoors_Original(self, building);
            return;
        }

        const bool wasIndoors = static_cast<bool>(self->isIndoors());
        const CharStats* const previousStats = self->getStats();
        const float previousWeaponFactor = GetIndoorWeaponSpeed(previousStats);
        const float previousAccessoryFactor = GetModifiers(previousStats).indoorAccessorySpeed;
        const float before = previousStats ? previousStats->combatSpeedMultiplier : 1.0f;
        NotifyIndoors_Original(self, building);
        const bool indoors = static_cast<bool>(self->isIndoors());
        if (!indoors)
        {
            RestoreOutdoorCombatSpeed(self, "transition");
            return;
        }

        if (wasIndoors)
            return;

        const IndoorArmourSpeeds armour(self);
        const CharStats* const stats = self->getStats();
        if (!armour.empty() || previousWeaponFactor != 1.0f || previousAccessoryFactor != 1.0f ||
            GetIndoorWeaponSpeed(stats) != 1.0f || GetModifiers(stats).indoorAccessorySpeed != 1.0f)
        {
            RecalculateIndoorEquipment(self, armour, indoors, true, "transition", before);
        }
    }

    // 武器の持ち替えに合わせてESE補正を集計し直すフック。
    void SetWeapon_Hook(CharStats* self, Weapon* weapon)
    {
        Character* const character = self ? self->me : NULL;
        const bool indoors = CanUpdateIndoorCombatSpeed(character) &&
            static_cast<bool>(character->isIndoors());
        const float previousWeaponFactor = indoors ? GetIndoorWeaponSpeed(self) : 1.0f;
        const float before = indoors ? self->combatSpeedMultiplier : 1.0f;

        SetWeapon_Original(self, weapon);

        if (indoors && (previousWeaponFactor != 1.0f || GetIndoorWeaponSpeed(self) != 1.0f))
        {
            const IndoorArmourSpeeds armour(character);
            RecalculateIndoorEquipment(character, armour, true, true, "weapon", before);
            return;
        }

        if (self)
            RefreshModifiers(self->me, "setWeapon");
    }

    // 破棄されるキャラクターの補正キャッシュを消す。
    void StatsDestructor_Hook(CharStats* self)
    {
        SetAppliedIndoorSpeed(self, false);
        EraseModifiers(self);

        StatsDestructor_Original(self);
    }

    typedef float (*WeatherProtectionFn)(const CharStats*, WeatherAffecting);
    typedef void (*WeatherUpdateFn)(Character*, float);
    WeatherProtectionFn WeatherProtection_Original = NULL;
    WeatherUpdateFn WeatherUpdate_Original = NULL;

    struct WeatherUpdateSample
    {
        const CharStats* stats;
        WeatherAffecting weather;
        unsigned int reads;
        unsigned int armourReads;
        float native;
        float used;
    };

    // WA_NONE は天候更新全体を追う。被害処理では対象の天候の読み出しだけを数える。
    __declspec(thread) WeatherUpdateSample* activeWeatherSample = NULL;
    struct ScopedWeatherSample
    {
        WeatherUpdateSample* previous;

        ScopedWeatherSample(WeatherUpdateSample& sample) : previous(activeWeatherSample)
        {
            activeWeatherSample = &sample;
        }

        ~ScopedWeatherSample()
        {
            activeWeatherSample = previous;
        }
    };

    size_t WeatherFieldIndex(WeatherAffecting weather)
    {
        for (size_t field = 0; field < weatherProtectionFieldCount; ++field)
        {
            if (weatherProtectionFields[field].weather == weather)
                return field;
        }
        return weatherProtectionFieldCount;
    }

    float GetWeatherEquipmentDelta(const CharStats* stats, size_t field)
    {
        SharedLock guard(&cacheLock);
        const ModifierCache::const_iterator found = cache.find(stats);
        return found != cache.end() ? found->second.weatherDeltas[field] : 0.0f;
    }

    float ApplyWeatherEquipmentDelta(float native, float delta)
    {
        if (delta == 0.0f || !_finite(native))
            return native;

        const float combined = native + delta;
        return _finite(combined) ? (std::max)(0.0f, combined) : native;
    }

    bool nativeBurningTotal = false;
    bool nativeGasTotal = false;

    bool UsesNativeWeatherTotal(WeatherAffecting weather)
    {
        return weather == WA_ACID || (weather == WA_BURNING && nativeBurningTotal) ||
            (weather == WA_GAS && nativeGasTotal);
    }

    struct ScopedWeatherProtection;
    __declspec(thread) ScopedWeatherProtection* activeWeatherProtection = NULL;

    struct ScopedWeatherProtection
    {
        struct Entry
        {
            float native;
            float used;
            bool existed;
            bool written;
        };

        CharStats* stats;
        ScopedWeatherProtection* previous;
        Entry entries[weatherProtectionFieldCount];

        static const ScopedWeatherProtection* Find(const CharStats* owner)
        {
            for (const ScopedWeatherProtection* scope = activeWeatherProtection;
                 scope; scope = scope->previous)
            {
                if (scope->stats == owner)
                    return scope;
            }
            return NULL;
        }

        ScopedWeatherProtection(CharStats* owner)
            : stats(NULL), previous(activeWeatherProtection)
        {
            if (!owner || inspecting || !IsEnabled() || Find(owner))
                return;

            const Modifiers modifiers = GetModifiers(owner);
            stats = owner;
            for (size_t field = 0; field < weatherProtectionFieldCount; ++field)
                entries[field].written = false;

            try
            {
                for (size_t field = 0; field < weatherProtectionFieldCount; ++field)
                {
                    const float delta = modifiers.weatherDeltas[field];
                    if (delta == 0.0f || UsesNativeWeatherTotal(weatherProtectionFields[field].weather))
                        continue;

                    const WeatherAffecting weather = weatherProtectionFields[field].weather;
                    auto found = owner->_weatherProtections.find(weather);
                    Entry& entry = entries[field];
                    entry.existed = found != owner->_weatherProtections.end();
                    entry.native = entry.existed ? found->second :
                        WeatherProtection_Original(owner, weather);
                    entry.used = ApplyWeatherEquipmentDelta(entry.native, delta);
                    if (!_finite(entry.used) || entry.used == entry.native)
                        continue;

                    // 被害判定と表示が読むバニラの合計値に、ESE 差分を一度だけ加える。
                    owner->_weatherProtections[weather] = entry.used;
                    entry.written = true;
                }
                activeWeatherProtection = this;
            }
            catch (...)
            {
                Restore();
                stats = NULL;
            }
        }

        void Restore()
        {
            for (size_t field = 0; field < weatherProtectionFieldCount; ++field)
            {
                const Entry& entry = entries[field];
                if (!entry.written)
                    continue;

                const WeatherAffecting weather = weatherProtectionFields[field].weather;
                auto found = stats->_weatherProtections.find(weather);
                // 内側で装備が再計算された場合は、ゲームが書いた値を優先する。
                if (found == stats->_weatherProtections.end() || found->second != entry.used)
                    continue;
                if (entry.existed)
                    found->second = entry.native;
                else
                    stats->_weatherProtections.erase(found);
            }
        }

        ~ScopedWeatherProtection()
        {
            if (stats)
            {
                Restore();
                activeWeatherProtection = previous;
            }
        }
    };

    float WeatherProtection_Hook(const CharStats* self, WeatherAffecting weather)
    {
        const float native = WeatherProtection_Original(self, weather);
        const size_t field = WeatherFieldIndex(weather);
        if (UsesNativeWeatherTotal(weather) || field == weatherProtectionFieldCount ||
            !self || !IsEnabled() || inspecting)
            return native;

        const ScopedWeatherProtection* const scope = ScopedWeatherProtection::Find(self);
        float used = native;
        const auto raw = self->_weatherProtections.find(weather);
        if (scope)
        {
            // すでに合算した値を返す。100% を超える値も HUD に渡す。
            if (scope->entries[field].written && raw != self->_weatherProtections.end() &&
                raw->second == scope->entries[field].used)
                used = raw->second;
        }
        else
        {
            const float delta = GetWeatherEquipmentDelta(self, field);
            const float baseline = raw != self->_weatherProtections.end() ? raw->second : native;
            used = delta == 0.0f ? native : ApplyWeatherEquipmentDelta(baseline, delta);
        }

        WeatherUpdateSample* const sample = activeWeatherSample;
        if (sample && sample->stats == self && (sample->weather == WA_NONE || sample->weather == weather))
        {
            ++sample->reads;
            sample->native = native;
            sample->used = used;
        }
        return used;
    }

    typedef void (*WeatherMedicalGuiFn)(MedicalSystem*, DatapanelGUI*);
    WeatherMedicalGuiFn WeatherMedicalGui_Original = NULL;

    void WeatherMedicalGui_Hook(MedicalSystem* self, DatapanelGUI* panel)
    {
        ScopedWeatherProtection protection(self ? self->stats : NULL);
        WeatherMedicalGui_Original(self, panel);
    }

    void WeatherUpdate_Hook(Character* self, float dt)
    {
        CharStats* const stats = self ? self->getStats() : NULL;
        ScopedWeatherProtection protection(stats);
        if (!stats || !IsEnabled() || !self->isPlayerCharacter())
        {
            WeatherUpdate_Original(self, dt);
            return;
        }
        const WeatherAffecting before = self->medical.currentWeatherAffect;
        WeatherUpdateSample sample = {stats, WA_NONE, 0, 0, 0.0f, 0.0f};
        {
            ScopedWeatherSample scope(sample);
            WeatherUpdate_Original(self, dt);
        }

        const WeatherAffecting after = self->medical.currentWeatherAffect;
        const WeatherAffecting weather = after != WA_NONE ? after : before;
        const size_t field = WeatherFieldIndex(weather);
        if (!stats || field == weatherProtectionFieldCount)
            return;

        static __declspec(thread) DWORD last[weatherProtectionFieldCount][2] = {};
        const float delta = GetWeatherEquipmentDelta(stats, field);
        DWORD& tick = last[field][delta != 0.0f ? 1 : 0];
        const DWORD now = GetTickCount();
        if (!tick || now - tick >= 1500)
        {
            tick = now;
            char message[320];
            sprintf_s(message, sizeof(message),
                "[ESE] WEATHER_TICK stats=%p weather=%d protectionReads=%u"
                " delta=%+.6f effectBefore=%d effectAfter=%d strength=%.6f",
                static_cast<const void*>(stats), static_cast<int>(weather), sample.reads, delta,
                static_cast<int>(before), static_cast<int>(after), self->medical.currentWeatherAffectStrength);
            WriteLog(message);
        }
    }

    typedef float (*ArmourWeatherProtectionFn)(Armour*, WeatherAffecting);
    ArmourWeatherProtectionFn ArmourWeatherProtection_Original = NULL;

    float ArmourWeatherProtection_Hook(Armour* self, WeatherAffecting weather)
    {
        const float native = ArmourWeatherProtection_Original(self, weather);
        WeatherUpdateSample* const sample = activeWeatherSample;
        if (sample && sample->weather == weather)
            ++sample->armourReads;
        return native;
    }

    typedef bool (*WeatherExposureFn)(MedicalSystem*, float);
    WeatherExposureFn WeatherAcidRain_Original = NULL;
    WeatherExposureFn WeatherBurning_Original = NULL;
    WeatherExposureFn WeatherDuststorm_Original = NULL;
    WeatherExposureFn WeatherGas_Original = NULL;

    double SumWeatherFlesh(const MedicalSystem* medical)
    {
        const lektor<MedicalSystem::HealthPartStatus*>& parts = medical->anatomy;
        if (!parts.valid() || parts.size() > parts.capacity() || parts.size() > 256)
            return 0.0;

        double total = 0.0;
        for (uint32_t i = 0; i < parts.size(); ++i)
        {
            const MedicalSystem::HealthPartStatus* part = parts[i];
            if (part && _finite(part->flesh))
                total += part->flesh;
        }
        return total;
    }

    bool TraceWeatherExposure(MedicalSystem* medical, float incoming, WeatherAffecting weather,
                               WeatherExposureFn original)
    {
        if (!medical || !medical->stats || !medical->me || !IsEnabled() || inspecting)
            return original(medical, incoming);

        CharStats* const stats = medical->stats;
        ScopedWeatherProtection protection(stats);
        if (!medical->me->isPlayerCharacter())
            return original(medical, incoming);

        const size_t field = WeatherFieldIndex(weather);
        const float delta = GetWeatherEquipmentDelta(stats, field);
        static __declspec(thread) DWORD last[weatherProtectionFieldCount][2] = {};
        DWORD& tick = last[field][delta != 0.0f ? 1 : 0];
        const DWORD now = GetTickCount();
        if (tick && now - tick < 1000)
            return original(medical, incoming);

        tick = now;
        const ScopedWeatherProtection* const scope = ScopedWeatherProtection::Find(stats);
        const auto raw = stats->_weatherProtections.find(weather);
        const float mapUsed = raw != stats->_weatherProtections.end() ? raw->second :
            WeatherProtection_Original(stats, weather);
        const float mapBefore = scope && scope->entries[field].written ?
            scope->entries[field].native : mapUsed;
        const WeatherAffecting effectBefore = medical->currentWeatherAffect;
        WeatherUpdateSample sample = {stats, weather, 0, 0, 0.0f, 0.0f};
        const double fleshBefore = SumWeatherFlesh(medical);
        bool result;
        {
            ScopedWeatherSample scope(sample);
            result = original(medical, incoming);
        }
        const double fleshLoss = fleshBefore - SumWeatherFlesh(medical);

        char message[512];
        sprintf_s(message, sizeof(message),
            "[ESE] WEATHER_EXPOSURE stats=%p weather=%d incoming=%.8f mapBefore=%.6f"
            " mapUsed=%.6f delta=%+.6f protectionReads=%u armourReads=%u fleshLoss=%.8f"
            " effectBefore=%d effectAfter=%d result=%d",
            static_cast<const void*>(stats), static_cast<int>(weather), incoming, mapBefore,
            mapUsed, delta, sample.reads, sample.armourReads, fleshLoss, static_cast<int>(effectBefore),
            static_cast<int>(medical->currentWeatherAffect), result ? 1 : 0);
        WriteLog(message);
        return result;
    }

    struct NativeWeatherSample
    {
        const MedicalSystem* medical;
        WeatherAffecting weather;
        bool combined;
        float before;
        float diff;
        float used;
    };

    __declspec(thread) NativeWeatherSample* activeNativeWeatherSample = NULL;

    struct ScopedNativeWeatherSample
    {
        NativeWeatherSample* previous;

        ScopedNativeWeatherSample(NativeWeatherSample& sample) : previous(activeNativeWeatherSample)
        {
            activeNativeWeatherSample = &sample;
        }

        ~ScopedNativeWeatherSample()
        {
            activeNativeWeatherSample = previous;
        }
    };

    float CombineNativeWeatherProtection(const MedicalSystem* medical, float nativeTotal,
                                         WeatherAffecting weather)
    {
        if (!medical || !medical->stats || !IsEnabled() || inspecting)
            return nativeTotal;

        const size_t field = WeatherFieldIndex(weather);
        const float delta = GetWeatherEquipmentDelta(medical->stats, field);
        const float used = ApplyWeatherEquipmentDelta(nativeTotal, delta);
        NativeWeatherSample* const sample = activeNativeWeatherSample;
        if (sample && sample->medical == medical && sample->weather == weather)
        {
            sample->combined = true;
            sample->before = nativeTotal;
            sample->diff = delta;
            sample->used = used;
        }
        return used;
    }

    float CombineAcidRainProtection(const MedicalSystem* medical, float nativeTotal)
    {
        return CombineNativeWeatherProtection(medical, nativeTotal, WA_ACID);
    }

    float CombineBurningProtection(const MedicalSystem* medical, float nativeTotal)
    {
        return CombineNativeWeatherProtection(medical, nativeTotal, WA_BURNING);
    }

    float CombineGasProtection(const MedicalSystem* medical, float nativeTotal)
    {
        return CombineNativeWeatherProtection(medical, nativeTotal, WA_GAS);
    }

    double SumWeatherStun(const MedicalSystem* medical)
    {
        const lektor<MedicalSystem::HealthPartStatus*>& parts = medical->anatomy;
        if (!parts.valid() || parts.size() > parts.capacity() || parts.size() > 256)
            return 0.0;

        double total = 0.0;
        for (uint32_t i = 0; i < parts.size(); ++i)
        {
            const MedicalSystem::HealthPartStatus* part = parts[i];
            if (part && _finite(part->fleshStun))
                total += part->fleshStun;
        }
        return total;
    }

    bool TraceNativeWeather(MedicalSystem* self, float incoming, WeatherAffecting weather,
                            const char* label, WeatherExposureFn original)
    {
        if (!self || !self->stats || !self->me || !IsEnabled() || inspecting ||
            !self->me->isPlayerCharacter())
            return original(self, incoming);

        const CharStats* const stats = self->stats;
        const bool equipped = GetWeatherEquipmentDelta(stats, WeatherFieldIndex(weather)) != 0.0f;
        static __declspec(thread) DWORD last[weatherProtectionFieldCount][2] = {};
        DWORD& tick = last[WeatherFieldIndex(weather)][equipped ? 1 : 0];
        const DWORD now = GetTickCount();
        if (tick && now - tick < 1000)
            return original(self, incoming);

        tick = now;
        NativeWeatherSample sample = {self, weather, false, 0.0f, 0.0f, 0.0f};
        ScopedNativeWeatherSample scope(sample);
        const double before = SumWeatherFlesh(self);
        const double stunBefore = SumWeatherStun(self);
        const bool result = original(self, incoming);
        const double fleshLoss = before - SumWeatherFlesh(self);
        const double stunGain = SumWeatherStun(self) - stunBefore;

        char message[384];
        sprintf_s(message, sizeof(message),
            "[ESE] %s stats=%p incoming=%.8f combined=%d native=%.6f"
            " delta=%+.6f used=%.6f fleshLoss=%.8f stunGain=%.8f result=%d",
            label, static_cast<const void*>(stats), incoming, sample.combined ? 1 : 0, sample.before,
            sample.diff, sample.used, fleshLoss, stunGain, result ? 1 : 0);
        WriteLog(message);
        return result;
    }

    bool WeatherAcidRain_Hook(MedicalSystem* self, float incoming)
    {
        return TraceNativeWeather(self, incoming, WA_ACID, "ACID_RAIN_NATIVE", WeatherAcidRain_Original);
    }

    bool WeatherBurning_Hook(MedicalSystem* self, float incoming)
    {
        if (nativeBurningTotal)
            return TraceNativeWeather(self, incoming, WA_BURNING, "BURNING_NATIVE", WeatherBurning_Original);
        return TraceWeatherExposure(self, incoming, WA_BURNING, WeatherBurning_Original);
    }

    bool WeatherDuststorm_Hook(MedicalSystem* self, float incoming)
    {
        return TraceWeatherExposure(self, incoming, WA_DUSTSTORM, WeatherDuststorm_Original);
    }

    bool WeatherGas_Hook(MedicalSystem* self, float incoming)
    {
        if (nativeGasTotal)
            return TraceNativeWeather(self, incoming, WA_GAS, "GAS_NATIVE", WeatherGas_Original);
        return TraceWeatherExposure(self, incoming, WA_GAS, WeatherGas_Original);
    }

    typedef float (*HungerRateFn)(CharStats*);
    HungerRateFn HungerRate_Original = NULL;

    float HungerRate_Hook(CharStats* self)
    {
        const float native = HungerRate_Original(self);
        if (!self || !IsEnabled() || inspecting)
            return native;

        const float multiplier = GetModifiers(self).hungerRate;
        const float adjusted = native * multiplier;
        const float used = _finite(native) && native > 0.0f && _finite(adjusted) ? adjusted : native;

        // 比較時に装備を外したあとの空腹値も追えるように、補正ありと補正なしを別々に間引く。
        if (self->me && self->medical && self->me->isPlayerCharacter())
        {
            static __declspec(thread) DWORD lastSample[2] = {};
            const bool modified = multiplier != 1.0f;
            DWORD& last = lastSample[modified ? 1 : 0];
            const DWORD now = GetTickCount();
            if (!last || now - last >= 1500)
            {
                last = now;
                const ULONG_PTR image = reinterpret_cast<ULONG_PTR>(GetModuleHandleW(NULL));
                const ULONG_PTR caller = reinterpret_cast<ULONG_PTR>(_ReturnAddress());
                char message[320];
                sprintf_s(message, sizeof(message),
                    "[ESE] HUNGER_RATE stats=%p native=%.6f mult=%.6f used=%.6f"
                    " hunger=%.6f fed=%.6f callerRva=0x%IX",
                    static_cast<void*>(self), native, multiplier, used, self->medical->hunger,
                    self->medical->fed, static_cast<size_t>(caller >= image ? caller - image : 0));
                WriteLog(message);
            }
        }

        return used;
    }

    // 空腹ゲージの描画に回復中の判定を渡す。食事による回復量は読み取り専用。
    float HungerGaugeRecoveryInput(MedicalSystem* medical)
    {
        const float fed = medical->fed;
        if (fed > 0.0f || !IsEnabled() || inspecting || !HungerRate_Original)
            return fed;

        CharStats* const stats = medical->stats;
        if (!stats || !stats->me || stats->medical != medical)
            return fed;

        const float mult = GetModifiers(stats).hungerRate;
        if (!(mult < 0.0f))
            return fed;

        const float native = HungerRate_Original(stats);
        const float used = native * mult;
        if (!_finite(native) || native <= 0.0f || !_finite(used) || used >= 0.0f)
            return fed;

        static volatile LONG samples = 0;
        if (InterlockedCompareExchange(&samples, 0, 0) < 16 &&
            InterlockedIncrement(&samples) <= 16)
        {
            char message[256];
            sprintf_s(message, sizeof(message),
                "[ESE] HUNGER_GAUGE stats=%p hunger=%.6f fed=%.6f rate=%.6f recovery=1",
                static_cast<void*>(stats), medical->hunger, fed, used);
            WriteLog(message);
        }
        return 1.0f;
    }

    bool InstallHungerGaugeRecovery()
    {
        BYTE* const image = reinterpret_cast<BYTE*>(GetModuleHandleW(NULL));
        if (!image)
            return false;

        // 空腹ゲージ専用の fed 読み取りだけを置き換える。後続の比較と分岐はそのまま使う。
        BYTE* const site = image + 0x88B440;
        const BYTE expected[] = { 0xF3,0x0F,0x10,0x46,0x64,0x0F,0x2F,0xC7,0x76,0x25 };
        if (memcmp(site, expected, sizeof(expected)) != 0)
            return false;

        // RSI の MedicalSystem を RCX に渡して描画用の値を XMM0 へ返す。
        // 呼び出し先へ直接ジャンプし、戻り先は元の COMISS とする。
        BYTE relayCode[17] = { 0x48,0x8B,0xCE,0xFF,0x25,0,0,0,0 };
        const ULONG_PTR target = reinterpret_cast<ULONG_PTR>(&HungerGaugeRecoveryInput);
        memcpy(relayCode + 9, &target, sizeof(target));

        SYSTEM_INFO info;
        GetSystemInfo(&info);
        const ULONG_PTR step = info.dwAllocationGranularity;
        const ULONG_PTR aligned = reinterpret_cast<ULONG_PTR>(site) & ~(step - 1);
        BYTE* relay = NULL;
        for (ULONG_PTR offset = step; offset <= 0x40000000; offset += step)
        {
            relay = static_cast<BYTE*>(VirtualAlloc(reinterpret_cast<void*>(aligned + offset),
                sizeof(relayCode), MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
            if (relay)
                break;
        }
        if (!relay)
            return false;

        memcpy(relay, relayCode, sizeof(relayCode));
        DWORD protection;
        const bool ready =
            VirtualProtect(relay, sizeof(relayCode), PAGE_EXECUTE_READ, &protection) &&
            FlushInstructionCache(GetCurrentProcess(), relay, sizeof(relayCode));
        BYTE call[5] = { 0xE8,0,0,0,0 };
        if (!ready || !VirtualProtect(site, sizeof(call), PAGE_EXECUTE_READWRITE, &protection))
        {
            VirtualFree(relay, 0, MEM_RELEASE);
            return false;
        }

        const LONG displacement = static_cast<LONG>(
            reinterpret_cast<LONG_PTR>(relay) - reinterpret_cast<LONG_PTR>(site + sizeof(call)));
        memcpy(call + 1, &displacement, sizeof(displacement));
        memcpy(site, call, sizeof(call));
        const BOOL flushed = FlushInstructionCache(GetCurrentProcess(), site, sizeof(call));
        if (!flushed)
        {
            memcpy(site, expected, sizeof(call));
            FlushInstructionCache(GetCurrentProcess(), site, sizeof(call));
            VirtualFree(relay, 0, MEM_RELEASE);
        }
        DWORD ignored;
        VirtualProtect(site, sizeof(call), protection, &ignored);
        return flushed != FALSE;
    }

    typedef void (*BloodMedicalUpdateFn)(MedicalSystem*, float);
    BloodMedicalUpdateFn bloodMedicalUpdateOriginal = NULL;
    float bloodRecoveryTraumaThreshold = 0.0f;

    float ScaleBloodRecovery(float before, float after, float maximum, float multiplier)
    {
        if (!_finite(before) || !_finite(after) || !_finite(maximum) ||
            !IsValidMultiplier(multiplier) || multiplier == 1.0f ||
            after <= before || before >= maximum)
            return after;

        const double adjusted = before +
            (static_cast<double>(after) - before) * multiplier;
        return static_cast<float>((std::min)(static_cast<double>(maximum), adjusted));
    }

    void BloodMedicalUpdate_Hook(MedicalSystem* medical, float frameTime)
    {
        if (!medical || !medical->stats || !IsEnabled() || inspecting)
        {
            bloodMedicalUpdateOriginal(medical, frameTime);
            return;
        }

        const CharStats* const stats = medical->stats;
        const float multiplier = GetModifiers(stats).healRate;
        if (multiplier == 1.0f)
        {
            bloodMedicalUpdateOriginal(medical, frameTime);
            return;
        }

        const float before = medical->blood;
        const bool hadTrauma = medical->bloodlossTrauma;
        bloodMedicalUpdateOriginal(medical, frameTime);

        const float after = medical->blood;
        const bool gained = _finite(before) && _finite(after) && after > before;
        if (gained)
        {
            // バニラが増やした血液だけを補正する。上限はこのキャラクターの最大血液量を使う。
            const float scaled = ScaleBloodRecovery(before, after, medical->getMaxBlood(), multiplier);
            medical->blood = scaled;
            if (hadTrauma)
            {
                // バニラと同じ血液量のしきい値を、補正後の血液量で判定し直す。
                medical->bloodlossTrauma = scaled <= bloodRecoveryTraumaThreshold;
            }
        }

        static volatile LONG sampleCounts[2] = {};
        if (AllowNpcEquipmentSample(sampleCounts[gained ? 1 : 0]))
        {
            char message[384];
            sprintf_s(message, sizeof(message),
                "[ESE] HEAL_RATE_BLOOD stats=%p mult=%.6f before=%.6f nativeAfter=%.6f"
                " usedAfter=%.6f nativeGain=%.8f usedGain=%.8f bleedRate=%.8f",
                static_cast<const void*>(stats), multiplier, before, after, medical->blood,
                after - before, medical->blood - before, medical->currentBleedRate);
            WriteLog(message);
        }
    }

    // 筋力に装備補正を適用する。
    float Strength_Hook(const CharStats* self)
    {
        const float originalValue =
            Strength_Original(self);

        if (!IsEnabled() || inspecting)
            return originalValue;

        const Modifiers modifiers =
            GetModifiers(self);

        // 筋力に装備倍率と固定値を適用し、元の筋力取得処理を呼んだ側へ返す。
        return ApplyMultiplier(
            "Strength",
            self,
            originalValue,
            modifiers.strength,
            &strengthLogCount, modifiers.strengthAdd
        );
    }

    // 隠密に装備補正を適用する。
    __declspec(thread) DWORD stealthBonusLogTick = 0;

    float Stealth_Hook(
        const CharStats* self,
        bool modded
    )
    {
        const float originalValue =
            Stealth_Original(self, modded);

        if (!modded || !IsEnabled() || inspecting)
            return originalValue;

        const Modifiers modifiers =
            GetModifiers(self);

        const float bonus = modifiers.flatBonus[STAT_STEALTH];
        const float result = ApplyMultiplier("Stealth", self, originalValue,
            modifiers.stealth, &stealthLogCount, bonus * 0.01f);

        // _ReturnAddress で、この能力値フックを呼んだゲーム側の処理を識別する。
        const BYTE* const module = reinterpret_cast<const BYTE*>(GetModuleHandleW(NULL));
        const ULONG_PTR returnAddress = reinterpret_cast<ULONG_PTR>(_ReturnAddress());
        const ULONG_PTR imageBase = reinterpret_cast<ULONG_PTR>(module);
        const ULONG_PTR caller = module && returnAddress >= imageBase
            ? returnAddress - imageBase : 0;
        const bool spotting = caller == 0x85709E;
        const bool hearing = caller == 0x8569F4;
        const bool vision = caller == 0x8522C8;

        if ((spotting || hearing || vision) && self->me && self->me->isPlayerCharacter())
        {
            static __declspec(thread) DWORD lastSample[3] = {0, 0, 0};
            DWORD& last = lastSample[spotting ? 0 : (hearing ? 1 : 2)];
            const DWORD now = GetTickCount();
            if (!last || now - last >= 500)
            {
                last = now;
                char message[320];
                if (spotting)
                {
                    float timeAtMinFov;
                    float timeAtMaxFovScale;
                    memcpy(&timeAtMinFov, module + 0x167D8D8, sizeof(float));
                    memcpy(&timeAtMaxFovScale, module + 0x1684340, sizeof(float));
                    sprintf_s(message, sizeof(message),
                        "[ESE] STEALTH_DETECTION route=spotting stats=%p native=%.4f mult=%.4f bonus=%.4f used=%.4f timeAtMinFov=%.6f timeAtMaxFov=%.6f",
                        static_cast<const void*>(self), originalValue * 100.0f,
                        modifiers.stealth, bonus, result * 100.0f,
                        timeAtMinFov, result * timeAtMaxFovScale);
                }
                else
                {
                    sprintf_s(message, sizeof(message),
                        "[ESE] STEALTH_DETECTION route=%s stats=%p native=%.4f mult=%.4f bonus=%.4f used=%.4f",
                        hearing ? "hearing" : "vision", static_cast<const void*>(self),
                        originalValue * 100.0f, modifiers.stealth, bonus, result * 100.0f);
                }
                WriteLog(message);
            }
        }

        if (bonus != 0.0f)
        {
            DWORD& lastBonusLog = stealthBonusLogTick;
            const DWORD now = GetTickCount();
            if (!lastBonusLog || now - lastBonusLog >= 1000)
            {
                lastBonusLog = now;
                char message[240];
                sprintf_s(message, sizeof(message),
                    "[ESE] STEALTH_BONUS stats=%p before=%.4f mult=%.4f bonus=%.4f after=%.4f",
                    static_cast<const void*>(self), originalValue * 100.0f,
                    modifiers.stealth, bonus, result * 100.0f);
                WriteLog(message);
            }
        }
        return result;
    }


    // 同じESE補正欄がすでにあるか確認する。
    // 行の構造を照合する前に、MyGUIの色指定を先頭から取り除く。
    bool IsHexDigit(char c)
    {
        return (c >= '0' && c <= '9') ||
               (c >= 'a' && c <= 'f') ||
               (c >= 'A' && c <= 'F');
    }

    std::string StripTooltipColour(
        const std::string& text
    )
    {
        size_t pos = 0;

        while (pos + 7 <= text.size() &&
               text[pos] == '#')
        {
            bool valid = true;

            for (size_t i = 1; i <= 6; ++i)
            {
                if (!IsHexDigit(text[pos + i]))
                {
                    valid = false;
                    break;
                }
            }

            if (!valid)
                break;

            pos += 7;
        }

        return text.substr(pos);
    }

    // コンパイラーのコードページに依存しないUTF-8の表示名。
    const char* skillsJapanese =
        "[\xE3\x82\xB9\xE3\x82\xAD\xE3\x83\xAB]";

    const char* coverageJapanese =
        "[\xE4\xBF\x9D\xE8\xAD\xB7\xE9\x83\xA8\xE4\xBD\x8D]";

    const char* noCoverageJapanese =
        "[\xE4\xBF\x9D\xE8\xAD\xB7\xE9\x83\xA8\xE4\xBD\x8D"
        "\xE3\x81\xAA\xE3\x81\x97]";


    // 言語別のツールチップ表示名をUTF-8で定義する。
    const char* strengthJapanese =
        "\xE7\xAD\x8B\xE5\x8A\x9B (ESE)";

    const char* stealthJapanese =
        "\xE9\x9A\xA0\xE5\xAF\x86 (ESE)";

    volatile LONG localeLogCount = 0;

    bool IsJapaneseLocaleCode(
        const std::string& value
    )
    {
        std::string code = value;

        for (size_t i = 0; i < code.size(); ++i)
        {
            if (code[i] >= 'A' && code[i] <= 'Z')
            {
                code[i] = static_cast<char>(
                    code[i] - 'A' + 'a'
                );
            }
        }

        return code == "ja" ||
               code == "jp" ||
               code == "japanese" ||
               code.compare(0, 3, "ja_") == 0 ||
               code.compare(0, 3, "ja-") == 0;
    }

    enum TooltipLanguage
    {
        TOOLTIP_ENGLISH,
        TOOLTIP_JAPANESE,
        TOOLTIP_SIMPLIFIED_CHINESE,
        TOOLTIP_GERMAN,
        TOOLTIP_FRENCH,
        TOOLTIP_RUSSIAN,
        TOOLTIP_PORTUGUESE,
        TOOLTIP_SPANISH,
        TOOLTIP_KOREAN
    };

    bool IsSimplifiedChineseLocaleCode(const std::string& value)
    {
        std::string code = value;
        for (size_t i = 0; i < code.size(); ++i)
        {
            if (code[i] >= 'A' && code[i] <= 'Z')
                code[i] = static_cast<char>(code[i] - 'A' + 'a');
            else if (code[i] == '_')
                code[i] = '-';
        }
        const size_t suffix = code.find_first_of(".@");
        if (suffix != std::string::npos)
            code.erase(suffix);
        return code == "zh" || code == "cn" || code == "zh-cn" ||
               code == "zh-hans" || code.compare(0, 8, "zh-hans-") == 0 ||
               code == "schinese" || code == "chinese" ||
               code == "chinese-simplified" || code == "simplified-chinese";
    }

    struct TooltipLocale
    {
        TooltipLanguage language;
        const char* code;
        const char* steamCode;
        const wchar_t* folder;
        const char* modifierLabel;
    };

    const TooltipLocale additionalTooltipLocales[] = {
        {TOOLTIP_SIMPLIFIED_CHINESE, "zh", "schinese", L"zh_CN", "\xE8\xA3\x85\xE5\xA4\x87\xE4\xBF\xAE\xE6\xAD\xA3 (ESE)\xEF\xBC\x9A"},
        {TOOLTIP_GERMAN, "de", "german", L"de_DE", "Ausr\xC3\xBCstungsmodifikator (ESE):"},
        {TOOLTIP_FRENCH, "fr", "french", L"fr_FR", "Modificateur d\xE2\x80\x99\xC3\xA9quipement (ESE) :"},
        {TOOLTIP_RUSSIAN, "ru", "russian", L"ru_RU", "\xD0\x9C\xD0\xBE\xD0\xB4\xD0\xB8\xD1\x84\xD0\xB8\xD0\xBA\xD0\xB0\xD1\x82\xD0\xBE\xD1\x80 \xD1\x8D\xD0\xBA\xD0\xB8\xD0\xBF\xD0\xB8\xD1\x80\xD0\xBE\xD0\xB2\xD0\xBA\xD0\xB8 (ESE):"},
        {TOOLTIP_PORTUGUESE, "pt", "brazilian", L"pt_BR", "Modificador de equipamento (ESE):"},
        {TOOLTIP_SPANISH, "es", "spanish", L"es_ES", "Modificador de equipo (ESE):"},
        {TOOLTIP_KOREAN, "ko", "koreana", L"ko_KR", "\xEC\x9E\xA5\xEB\xB9\x84 \xEB\xB3\xB4\xEC\xA0\x95 (ESE):"},
    };

    const size_t additionalTooltipLocaleCount =
        sizeof(additionalTooltipLocales) / sizeof(additionalTooltipLocales[0]);

    const TooltipLocale* GetAdditionalTooltipLocale(TooltipLanguage language)
    {
        for (size_t i = 0; i < additionalTooltipLocaleCount; ++i)
        {
            if (additionalTooltipLocales[i].language == language)
                return &additionalTooltipLocales[i];
        }
        return NULL;
    }

    bool MatchesTooltipLocale(const std::string& value, const TooltipLocale& locale)
    {
        const size_t end = value.find_first_of("_-.@");
        const std::string prefix = value.substr(0, end);
        return _stricmp(prefix.c_str(), locale.code) == 0 ||
               _stricmp(value.c_str(), locale.steamCode) == 0 ||
               (locale.language == TOOLTIP_PORTUGUESE && _stricmp(value.c_str(), "portuguese") == 0) ||
               (locale.language == TOOLTIP_KOREAN && _stricmp(value.c_str(), "korean") == 0);
    }

    TooltipLanguage GetTooltipLanguage()
    {
        LocaleManager* manager = LocaleManager::getInstance();
        const LocaleInfo* locale = manager ? manager->getCurrentLocale() : NULL;
        if (!locale)
            return TOOLTIP_ENGLISH;

        const bool chinese = IsSimplifiedChineseLocaleCode(locale->id) ||
                             IsSimplifiedChineseLocaleCode(locale->steamCode);
        const bool japanese = IsJapaneseLocaleCode(locale->id) ||
                              IsJapaneseLocaleCode(locale->steamCode);

        TooltipLanguage language = chinese ? TOOLTIP_SIMPLIFIED_CHINESE :
            (japanese ? TOOLTIP_JAPANESE : TOOLTIP_ENGLISH);
        if (language == TOOLTIP_ENGLISH)
        {
            for (size_t i = 0; i < additionalTooltipLocaleCount; ++i)
            {
                const TooltipLocale& candidate = additionalTooltipLocales[i];
                if (MatchesTooltipLocale(locale->id, candidate) ||
                    MatchesTooltipLocale(locale->steamCode, candidate))
                {
                    language = candidate.language;
                    break;
                }
            }
        }

        if (InterlockedCompareExchange(&localeLogCount, 1, 0) == 0)
        {
            char message[512];
            _snprintf_s(message, sizeof(message), _TRUNCATE,
                "[ESE] LOCALE id=\"%s\" steamCode=\"%s\" japanese=%d simplifiedChinese=%d language=%d",
                locale->id.c_str(), locale->steamCode.c_str(),
                japanese ? 1 : 0, chinese ? 1 : 0, static_cast<int>(language));
            WriteLog(message);
        }

        return language;
    }

    bool HasHanCharacters(const std::string& text)
    {
        wchar_t decoded[128];
        if (text.empty() || text.size() > sizeof(decoded))
            return false;

        const int count = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS,
            text.c_str(), static_cast<int>(text.size()), decoded, 128);
        for (int i = 0; i < count; ++i)
        {
            if (decoded[i] >= 0x3400 && decoded[i] <= 0x9fff)
                return true;
        }
        return false;
    }

    const char* SimplifiedChineseStatName(StatsEnumerated stat)
    {
        switch (stat)
        {
        case STAT_STRENGTH: return "\xE5\x8A\x9B\xE9\x87\x8F";
        case STAT_STEALTH: return "\xE6\xBD\x9C\xE8\xA1\x8C";
        case STAT_ASSASSINATION: return "\xE6\x9A\x97\xE6\x9D\x80";
        case STAT_DEXTERITY: return "\xE7\x81\xB5\xE5\xB7\xA7\xE6\x80\xA7";
        case STAT_DODGE: return "\xE8\xBA\xB2\xE9\x97\xAA";
        case STAT_MELEE_ATTACK: return "\xE8\xBF\x91\xE6\x88\x98\xE6\x94\xBB\xE5\x87\xBB";
        case STAT_MELEE_DEFENCE: return "\xE8\xBF\x91\xE6\x88\x98\xE9\x98\xB2\xE5\xBE\xA1";
        case STAT_LOCKPICKING: return "\xE6\x92\xAC\xE9\x94\x81";
        case STAT_SCIENCE: return "\xE7\xA7\x91\xE5\xAD\xA6";
        case STAT_LABOURING: return "\xE5\x8A\xB3\xE5\x8A\xA8";
        case STAT_FARMING: return "\xE8\x80\x95\xE4\xBD\x9C";
        case STAT_COOKING: return "\xE7\x83\xB9\xE9\xA5\xAA";
        case STAT_ENGINEERING: return "\xE5\xB7\xA5\xE7\xA8\x8B\xE5\xB8\x88";
        case STAT_SMITHING_WEAPON: return "\xE6\xAD\xA6\xE5\x99\xA8\xE5\xB7\xA5\xE5\x8C\xA0";
        case STAT_SMITHING_ARMOUR: return "\xE7\x9B\x94\xE7\x94\xB2\xE5\xB7\xA5\xE5\x8C\xA0";
        case STAT_SMITHING_BOW: return "\xE5\x8D\x81\xE5\xAD\x97\xE5\xBC\xA9\xE5\xB7\xA5\xE5\x8C\xA0";
        case STAT_PERCEPTION: return "\xE7\x9F\xA5\xE8\xA7\x89";
        case STAT_CROSSBOWS: return "\xE5\x8D\x81\xE5\xAD\x97\xE5\xBC\xA9";
        case STAT_TURRETS: return "\xE7\x82\xAE\xE5\xA1\x94";
        case STAT_FRIENDLY_FIRE: return "\xE7\xB2\xBE\xE5\x87\x86\xE5\xB0\x84\xE5\x87\xBB";
        case STAT_MEDIC: return "\xE6\x88\x98\xE5\x9C\xB0\xE5\x8C\xBB\xE7\x94\x9F";
        case STAT_ROBOTICS: return "\xE6\x9C\xBA\xE5\x99\xA8\xE4\xBA\xBA\xE5\xAD\xA6";
        case STAT_ATHLETICS: return "\xE5\xA5\x94\xE8\xB7\x91";
        case STAT_SWIMMING: return "\xE6\xB8\xB8\xE6\xB3\xB3";
        case STAT_THIEVING: return "\xE5\x81\xB7\xE7\xAA\x83";
        case STAT_TOUGHNESS: return "\xE9\x9F\xA7\xE6\x80\xA7";
        case STAT_MARTIALARTS: return "\xE6\xAD\xA6\xE6\x9C\xAF";
        default: return "";
        }
    }

    typedef std::map<std::string, std::string> TooltipTranslations;

    unsigned long ReadCatalogWord(const unsigned char* bytes, bool bigEndian)
    {
        unsigned long word = 0;
        for (int i = 0; i < 4; ++i)
            word = (word << 8) | bytes[bigEndian ? i : 3 - i];
        return word;
    }

    bool ReadCatalogString(const std::vector<unsigned char>& bytes, size_t entry,
                           bool bigEndian, std::string& value)
    {
        const size_t length = ReadCatalogWord(&bytes[entry], bigEndian);
        const size_t offset = ReadCatalogWord(&bytes[entry + 4], bigEndian);
        if (offset >= bytes.size() || length >= bytes.size() - offset ||
            bytes[offset + length] != 0)
            return false;

        const char* first = reinterpret_cast<const char*>(&bytes[offset]);
        const char* stop = static_cast<const char*>(memchr(first, 0, length));
        value.assign(first, stop ? stop - first : length);
        return true;
    }

    bool ParseTooltipCatalog(const std::vector<unsigned char>& bytes, TooltipTranslations& output)
    {
        if (bytes.size() < 28)
            return false;

        const unsigned long magic = ReadCatalogWord(&bytes[0], false);
        const bool bigEndian = magic == 0xde120495UL;
        if (magic != 0x950412deUL && !bigEndian)
            return false;
        if ((ReadCatalogWord(&bytes[4], bigEndian) >> 16) > 1)
            return false;

        const size_t count = ReadCatalogWord(&bytes[8], bigEndian);
        const size_t originals = ReadCatalogWord(&bytes[12], bigEndian);
        const size_t translations = ReadCatalogWord(&bytes[16], bigEndian);
        if (originals > bytes.size() || translations > bytes.size() ||
            count > (bytes.size() - originals) / 8 || count > (bytes.size() - translations) / 8)
            return false;

        TooltipTranslations parsed;
        for (size_t i = 0; i < count; ++i)
        {
            std::string key, value;
            if (!ReadCatalogString(bytes, originals + i * 8, bigEndian, key) ||
                !ReadCatalogString(bytes, translations + i * 8, bigEndian, value))
                return false;

            // 画面の固定ラベルは文脈なしの単数形を照合する。
            if (!key.empty() && !value.empty() && key.find('\004') == std::string::npos)
                parsed.insert(std::make_pair(key, value));
        }
        if (parsed.empty())
            return false;
        output.swap(parsed);
        return true;
    }

    bool LoadTooltipCatalog(const std::wstring& folder, TooltipTranslations& output)
    {
        if (folder.empty())
            return false;

        wchar_t executable[MAX_PATH];
        const DWORD length = GetModuleFileNameW(NULL, executable, MAX_PATH);
        if (!length || length >= MAX_PATH)
            return false;

        const wchar_t* fileName = wcsrchr(executable, L'\\');
        if (!fileName)
            return false;
        std::wstring gameDirectory(executable, fileName + 1 - executable);
        const std::wstring loaderFolder = L"\\RE_Kenshi\\";
        // RE_Kenshi 配下の実行ファイルからは、親にあるゲーム本体の locale を読む。
        if (gameDirectory.size() >= loaderFolder.size() &&
            _wcsicmp(gameDirectory.c_str() + gameDirectory.size() - loaderFolder.size(),
                     loaderFolder.c_str()) == 0)
        {
            gameDirectory.erase(gameDirectory.size() - loaderFolder.size() + 1);
        }

        const std::wstring path = gameDirectory + L"locale\\" + folder + L"\\LC_MESSAGES\\main.mo";
        FILE* input = NULL;
        if (_wfopen_s(&input, path.c_str(), L"rb") != 0 || !input)
            return false;

        // 読み込みに失敗してもツールチップは従来どおり表示する。
        std::vector<unsigned char> bytes;
        if (fseek(input, 0, SEEK_END) == 0)
        {
            const long size = ftell(input);
            if (size >= 28 && size <= 16 * 1024 * 1024 && fseek(input, 0, SEEK_SET) == 0)
            {
                try
                {
                    bytes.resize(static_cast<size_t>(size));
                }
                catch (...)
                {
                    fclose(input);
                    throw;
                }
                if (fread(&bytes[0], 1, bytes.size(), input) != bytes.size())
                    bytes.clear();
            }
        }
        fclose(input);
        return ParseTooltipCatalog(bytes, output);
    }

    struct CachedTooltipCatalog
    {
        bool loaded;
        TooltipTranslations translations;

        CachedTooltipCatalog() : loaded(false) {}
    };

    const char* FindGameTooltipText(TooltipLanguage language, const std::string& english)
    {
        const TooltipLocale* locale = GetAdditionalTooltipLocale(language);
        if (!locale)
            return NULL;

        // ツールチップを組み立てるUIスレッドで、言語ごとに初回だけ読み込む。
        static CachedTooltipCatalog catalogs[additionalTooltipLocaleCount];
        CachedTooltipCatalog& catalog = catalogs[locale - additionalTooltipLocales];
        if (!catalog.loaded)
        {
            catalog.loaded = true;
            const LocaleManager* manager = LocaleManager::getInstance();
            const LocaleInfo* active = manager ? manager->getCurrentLocale() : NULL;
            const std::string id = active ? active->id : "";
            std::wstring folder;
            if (id.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-") == std::string::npos)
                folder.assign(id.begin(), id.end());

            const bool loaded = LoadTooltipCatalog(folder, catalog.translations) ||
                (folder != locale->folder && LoadTooltipCatalog(locale->folder, catalog.translations)) ||
                LoadTooltipCatalog(std::wstring(locale->code, locale->code + 2), catalog.translations);
            char message[160];
            sprintf_s(message, sizeof(message), "[ESE] UI language %s catalog=%d",
                locale->code, loaded ? 1 : 0);
            WriteLog(message);
        }

        const TooltipTranslations::const_iterator found = catalog.translations.find(english);
        return found != catalog.translations.end() ? found->second.c_str() : NULL;
    }

    const char* AlternateStatCaption(StatsEnumerated stat)
    {
        switch (stat)
        {
        case STAT_MELEE_ATTACK: return "Melee Attack";
        case STAT_MELEE_DEFENCE: return "Melee Defence";
        case STAT_MARTIALARTS: return "Martial Arts";
        case STAT_MEDIC: return "Field Medic";
        case STAT_FRIENDLY_FIRE: return "Precision Shooting";
        case STAT_SMITHING_WEAPON: return "Weapon Smith";
        case STAT_SMITHING_ARMOUR: return "Armour Smith";
        case STAT_SMITHING_BOW: return "Crossbow Smith";
        default: return NULL;
        }
    }

    std::string GetEquipmentStatLabel(StatsEnumerated stat, TooltipLanguage language,
                                      const char* japanese, const char* english)
    {
        if (language == TOOLTIP_ENGLISH)
            return english;
        if (language == TOOLTIP_JAPANESE)
            return japanese;

        const CharacterStatsWindow::Stat* entry = gui && !gui->characterStatsWindows.empty()
            ? CharacterStatsWindow::getStat(stat) : NULL;
        if (language == TOOLTIP_SIMPLIFIED_CHINESE)
        {
            if (entry && HasHanCharacters(entry->name))
                return entry->name + " (ESE)";

            const char* fallback = SimplifiedChineseStatName(stat);
            return *fallback ? std::string(fallback) + " (ESE)" : english;
        }

        // 能力画面の名前を優先し、画面を開く前は本体のUI翻訳から探す。
        const std::string key(english, strlen(english) - strlen(" (ESE)"));
        const char* alternate = AlternateStatCaption(stat);
        if (entry && !entry->name.empty() &&
            _stricmp(entry->name.c_str(), key.c_str()) != 0)
        {
            const char* translated = FindGameTooltipText(language, entry->name);
            return (translated ? std::string(translated) : entry->name) + " (ESE)";
        }

        const char* translated = FindGameTooltipText(language, key);
        if (!translated && alternate)
            translated = FindGameTooltipText(language, alternate);
        return translated ? std::string(translated) + " (ESE)" : english;
    }

    const char* skillsSimplifiedChinese = "\xE3\x80\x96\xE6\x8A\x80\xE8\x83\xBD\xE3\x80\x97";

    std::string GetSkillsHeader(TooltipLanguage language)
    {
        if (language == TOOLTIP_JAPANESE)
            return skillsJapanese;
        if (language == TOOLTIP_SIMPLIFIED_CHINESE)
            return skillsSimplifiedChinese;

        const char* translated = FindGameTooltipText(language, "[Skills]");
        if (translated)
            return translated;
        translated = FindGameTooltipText(language, "Skills");
        return translated ? "[" + std::string(translated) + "]" : "[Skills]";
    }

    bool MatchesGameHeader(const std::string& text, TooltipLanguage language, const char* english)
    {
        const std::string bracketed = "[" + std::string(english) + "]";
        const char* translated = FindGameTooltipText(language, bracketed);
        if (translated && text == translated)
            return true;
        translated = FindGameTooltipText(language, english);
        return translated && (text == translated || text == "[" + std::string(translated) + "]");
    }

    bool IsSkillsHeader(const std::string& text, TooltipLanguage language)
    {
        return text == "[Skills]" || text == "[Skill]" ||
               text == skillsJapanese || text == skillsSimplifiedChinese ||
               text == "[\xE6\x8A\x80\xE8\x83\xBD]" ||
               MatchesGameHeader(text, language, "Skills") ||
               MatchesGameHeader(text, language, "Skill");
    }

    bool IsCoverageHeader(const std::string& text, TooltipLanguage language)
    {
        return text == "[Coverage]" || text == "[No coverage]" ||
               text == "[No Coverage]" || text == coverageJapanese ||
               text == noCoverageJapanese ||
               text == "[\xE8\xA6\x86\xE7\x9B\x96]" || text == "[\xE6\x97\xA0\xE9\x93\xA0\xE7\x94\xB2\xE8\xA6\x86\xE7\x9B\x96]" ||
               text == "\xE3\x80\x96\xE8\xA6\x86\xE7\x9B\x96\xE3\x80\x97" || text == "\xE3\x80\x96\xE6\x97\xA0\xE9\x93\xA0\xE7\x94\xB2\xE8\xA6\x86\xE7\x9B\x96\xE3\x80\x97" ||
               MatchesGameHeader(text, language, "Coverage") ||
               MatchesGameHeader(text, language, "Armour Coverage") ||
               MatchesGameHeader(text, language, "No coverage") ||
               MatchesGameHeader(text, language, "No Coverage") ||
               MatchesGameHeader(text, language, "No Armour Coverage");
    }

    bool IsSectionHeader(const std::string& text)
    {
        return text.size() >= 2 &&
               text[0] == '[' &&
               text[text.size() - 1] == ']';
    }

    bool IsSeparator(const StringPair& row)
    {
        if (!StripTooltipColour(row.s2).empty())
            return false;

        const std::string text =
            StripTooltipColour(row.s1);

        if (text.size() < 4)
            return false;

        for (size_t i = 0; i < text.size(); ++i)
        {
            if (text[i] != '-')
                return false;
        }

        return true;
    }

    bool IsStatRow(const StringPair& row)
    {
        const std::string left =
            StripTooltipColour(row.s1);

        const std::string right =
            StripTooltipColour(row.s2);

        return !left.empty() &&
               left[0] == '-' &&
               !right.empty();
    }

    // StringPair has no owner field. Only mark our own zero-valued UI rows.
    // IEEE negative zero compares equal to zero, survives row copies and adds
    // no text or colour tags. Never mark game records or original game rows.
    void MarkEseTooltipRow(StringPair& row)
    {
        const unsigned int bits = 0x80000000u;
        memcpy(&row.val1, &bits, sizeof(bits));
    }

    bool IsMarkedEseRow(const StringPair& row)
    {
        unsigned int bits = 0;
        memcpy(&bits, &row.val1, sizeof(bits));
        return bits == 0x80000000u;
    }

    bool HasTooltipRow(
        const TooltipLines& lines,
        const std::string& label
    )
    {
        for (size_t i = 0; i < lines.size(); ++i)
        {
            const std::string current =
                StripTooltipColour(lines[i].s1);

            if (current == label ||
                current == "-" + label)
                return true;

            // Hidden ESE captions still carry the leading dash. Do not treat
            // an ordinary vanilla row with the same label and value as ESE.
            if (current.size() > 1 && current[0] == '-' &&
                label.size() == current.size() + 5 &&
                label.compare(label.size() - 6, 6, " (ESE)") == 0 &&
                current.compare(1, std::string::npos, label, 0, label.size() - 6) == 0 &&
                IsMarkedEseRow(lines[i]))
                return true;
        }

        return false;
    }

    size_t FindWeaponInsertPosition(
        const TooltipLines& lines
    )
    {
        for (size_t i = 0; i < lines.size(); ++i)
        {
            if (IsSeparator(lines[i]))
                return i;
        }

        return lines.size();
    }

    bool FindArmourInsertPosition(
        const TooltipLines& lines,
        size_t& position,
        bool& addHeader,
        TooltipLanguage language
    )
    {
        addHeader = false;

        // 既存のスキル欄があれば、その中に補正を追加する。
        for (size_t i = 0; i < lines.size(); ++i)
        {
            const std::string text =
                StripTooltipColour(lines[i].s1);

            if (!IsSkillsHeader(text, language))
                continue;

            position = i + 1;

            while (position < lines.size() &&
                   IsStatRow(lines[position]))
            {
                ++position;
            }

            return true;
        }

        // 防具の保護範囲の後ろにスキル欄を作る。
        for (size_t i = 0; i < lines.size(); ++i)
        {
            const std::string text =
                StripTooltipColour(lines[i].s1);

            if (!IsCoverageHeader(text, language))
                continue;

            position = i + 1;

            while (position < lines.size() &&
                   IsStatRow(lines[position]))
            {
                ++position;
            }

            addHeader = true;
            return true;
        }

        return false;
    }

    bool darkUiFromConfig = false;
    volatile LONG equipmentTooltipPaletteLogged = 0;

    bool IsDarkUiModLine(const char* line)
    {
        if (strncmp(line, "\xEF\xBB\xBF", 3) == 0)
            line += 3;

        line += strspn(line, " \t");
        size_t length = strlen(line);
        while (length && strchr(" \t\r\n", line[length - 1]))
            --length;

        const char* basename = line;
        for (size_t i = 0; i < length; ++i)
        {
            if (line[i] == '/' || line[i] == '\\')
                basename = line + i + 1;
        }
        length -= basename - line;

        const char* const names[] = { "Dark UI.mod", "Dark UI", "DarkUI.mod", "DarkUI" };
        for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); ++i)
        {
            if (length == strlen(names[i]) && _strnicmp(basename, names[i], length) == 0)
                return true;
        }
        return false;
    }

    bool ReadDarkUiFromConfig()
    {
        wchar_t path[MAX_PATH];
        const DWORD length = GetModuleFileNameW(NULL, path, MAX_PATH);
        if (!length || length >= MAX_PATH)
            return false;

        wchar_t* const fileName = wcsrchr(path, L'\\');
        if (!fileName || wcscpy_s(fileName + 1, MAX_PATH - (fileName + 1 - path),
                                  L"data\\mods.cfg") != 0)
            return false;

        FILE* mods = NULL;
        if (_wfopen_s(&mods, path, L"rb") != 0 || !mods)
            return false;

        char line[512];
        bool found = false;
        while (fgets(line, sizeof(line), mods))
        {
            if (IsDarkUiModLine(line))
            {
                found = true;
                break;
            }
        }

        fclose(mods);
        return found;
    }

    bool IsDarkUiActive()
    {
        if (ou)
        {
            const lektor<ModInfo*>& mods = ou->activeMods;
            if (mods.valid() && mods.size() && mods.size() <= mods.capacity())
            {
                for (uint32_t i = 0; i < mods.size(); ++i)
                {
                    const ModInfo* const mod = mods[i];
                    if (!mod)
                        continue;
                    if (IsDarkUiModLine(mod->name.c_str()) || IsDarkUiModLine(mod->file.c_str()))
                        return true;

                    if (mod->isWorkshop)
                    {
                        std::string path = "/" + mod->path + "/";
                        std::replace(path.begin(), path.end(), '\\', '/');
                        if (path.find("/1200632417/") != std::string::npos)
                            return true;
                    }
                }
                return false;
            }
        }
        return darkUiFromConfig;
    }

    namespace EseOptions
    {
        bool UseCustomColors();
    }

    // Main / Secondary / Bad / Good: Kenshi GUI colour table, also used by
    // Lucius's KEP (kep-core/src/kep.cpp, GUIColor::init). Never write to it.
    namespace EsePalette
    {
        size_t TableRva(const std::string& version, int platform)
        {
            if (platform == KenshiLib::BinaryVersion::STEAM)
            {
                if (version == "1.0.65") return 0x01F48238;
                if (version == "1.0.68") return 0x01F49248;
            }
            if (platform == KenshiLib::BinaryVersion::GOG)
            {
                if (version == "1.0.65") return 0x01F46248;
                if (version == "1.0.68") return 0x01F48248;
            }
            return 0;
        }

        const BYTE* table = NULL;
        volatile LONG lastMode = 0;

        void Init()
        {
            try
            {
                KenshiLib::BinaryVersion info = KenshiLib::GetKenshiVersion();
                const size_t rva = TableRva(info.GetVersion(), info.GetPlatform());
                const BYTE* base = reinterpret_cast<const BYTE*>(GetModuleHandleW(NULL));
                if (base && rva) table = base + rva;
            }
            catch (...) { table = NULL; }
        }

        // The x64 game uses 32-byte MSVC strings spaced 0x28 bytes apart.
        // Read a local snapshot, not a C++ object with foreign ownership.
        bool CopyBytes(const void* src, void* dest, size_t count)
        {
            SIZE_T actual = 0;
            return src && ReadProcessMemory(GetCurrentProcess(), src, dest, count, &actual)
                && actual == count;
        }

        bool Decode(const BYTE* slot, char* out)
        {
            size_t length = 0, capacity = 0;
            memcpy(&length, slot + 16, sizeof(length));
            memcpy(&capacity, slot + 24, sizeof(capacity));
            if (length != 7 || capacity < 15 || capacity > 4096) return false;
            if (capacity == 15)
                memcpy(out, slot, 8);
            else
            {
                const char* data = NULL;
                memcpy(&data, slot, sizeof(data));
                if (!CopyBytes(data, out, 8)) return false;
            }
            if (out[0] != '#' || out[7] != 0) return false;
            for (size_t i = 1; i < 7; ++i)
                if (!IsHexDigit(out[i])) return false;
            return true;
        }

        struct Colors
        {
            char mainInk[8], secondaryInk[8], goodInk[8], badInk[8];
            bool native;
            bool light;

            explicit Colors(bool lightBackground) : native(false), light(lightBackground)
            {
                const bool custom = EseOptions::UseCustomColors();
                if (!custom && table)
                {
                    BYTE snapshot[0xC8 + 32];
                    native = CopyBytes(table, snapshot, sizeof(snapshot)) &&
                        Decode(snapshot, mainInk) && Decode(snapshot + 0x28, secondaryInk) &&
                        Decode(snapshot + 0x78, badInk) && Decode(snapshot + 0xC8, goodInk);
                }
                const LONG mode = custom ? 1 : (native ? 2 : 3);
                if (InterlockedExchange(&lastMode, mode) == mode) return;
                if (native)
                {
                    char msg[160];
                    sprintf_s(msg, sizeof(msg), "[ESE] PALETTE GAME Main=%s Secondary=%s Good=%s Bad=%s",
                        mainInk, secondaryInk, goodInk, badInk);
                    WriteLog(msg);
                }
                else WriteLog(custom ? "[ESE] PALETTE ESE" :
                    "[ESE] PALETTE FALLBACK game colours unavailable, using ESE.");
            }

            const char* Good() const { return native ? goodInk : (light ? "#12340D" : "#a8b774"); }
            const char* Bad() const { return native ? badInk : (light ? "#580D18" : "#d95353"); }
            const char* Heading() const { return native ? mainInk : ""; }
            const char* Label(bool backpack) const
            {
                return native ? (backpack ? mainInk : secondaryInk) : "";
            }
        };
    }

    std::string FormatEquipmentModifier(float multiplier, float addition, const EsePalette::Colors& ink,
                                        bool lowerMultiplierIsBetter = false)
    {
        char value[128];
        const char* buffColour = ink.Good();
        const char* debuffColour = ink.Bad();
        const bool beneficial = lowerMultiplierIsBetter ? multiplier < 1.0f : multiplier > 1.0f;
        const char* multColour = beneficial ? buffColour : debuffColour;
        const char* addColour = addition > 0.0f ? buffColour : debuffColour;

        if (addition == 0.0f)
            sprintf_s(value, sizeof(value), "%s%.2fx", multColour, multiplier);
        else if (multiplier == 1.0f)
            sprintf_s(value, sizeof(value), "%s%+.2f", addColour, addition);
        else
            sprintf_s(value, sizeof(value), "%s%.2fx %s%+.2f",
                multColour, multiplier, addColour, addition);

        return std::string(value);
    }

    bool InsertTooltipMultiplier(
        TooltipLines& lines,
        size_t& position,
        const EsePalette::Colors& ink,
        const std::string& label,
        float multiplier,
        float addition = 0.0f,
        bool lowerMultiplierIsBetter = false
    )
    {
        const bool validMultiplier = lowerMultiplierIsBetter ? _finite(multiplier) != 0 : IsValidMultiplier(multiplier);
        if (!validMultiplier || !_finite(addition) ||
            (multiplier == 1.0f && addition == 0.0f))
            return false;

        if (HasTooltipRow(lines, label))
            return false;

        const std::string value = FormatEquipmentModifier(multiplier, addition, ink,
            lowerMultiplierIsBetter);

        StringPair row(
            "-" + label,
            std::string(value)
        );

        row.val1 = 0.0f;

        lines.insert(
            lines.begin() + position,
            row
        );

        ++position;
        return true;
    }

    // 能力画面を左の列から順に読み、各列の上から下へ並べる。
    const StatsEnumerated equipmentTooltipOrder[] =
    {
        STAT_STRENGTH, STAT_TOUGHNESS, STAT_DEXTERITY, STAT_PERCEPTION,
        STAT_MELEE_ATTACK, STAT_MELEE_DEFENCE, STAT_DODGE, STAT_MARTIALARTS,
        STAT_TURRETS, STAT_CROSSBOWS, STAT_FRIENDLY_FIRE,
        STAT_STEALTH, STAT_LOCKPICKING, STAT_THIEVING, STAT_ASSASSINATION,
        STAT_ATHLETICS, STAT_SWIMMING,
        STAT_MEDIC, STAT_ENGINEERING, STAT_ROBOTICS, STAT_SCIENCE,
        STAT_SMITHING_WEAPON, STAT_SMITHING_ARMOUR, STAT_SMITHING_BOW,
        STAT_LABOURING, STAT_FARMING, STAT_COOKING
    };

    struct EquipmentTooltipModifier
    {
        StatsEnumerated stat;
        const char* japanese;
        const char* english;
        float multiplier;
        float addition;
    };

    const char* IndoorCombatSpeedLabel(TooltipLanguage language)
    {
        switch (language)
        {
        case TOOLTIP_JAPANESE: return "\xE5\xB1\x8B\xE5\x86\x85\xE6\x88\xA6\xE9\x97\x98\xE9\x80\x9F\xE5\xBA\xA6 (ESE)";
        case TOOLTIP_SIMPLIFIED_CHINESE: return "\xE5\xAE\xA4\xE5\x86\x85\xE6\x88\x98\xE6\x96\x97\xE9\x80\x9F\xE5\xBA\xA6 (ESE)";
        case TOOLTIP_GERMAN: return "Kampfgeschwindigkeit in Innenr\xC3\xA4umen (ESE)";
        case TOOLTIP_FRENCH: return "Vitesse de combat en int\xC3\xA9rieur (ESE)";
        case TOOLTIP_RUSSIAN: return "\xD0\xA1\xD0\xBA\xD0\xBE\xD1\x80\xD0\xBE\xD1\x81\xD1\x82\xD1\x8C \xD0\xB1\xD0\xBE\xD1\x8F \xD0\xB2 \xD0\xBF\xD0\xBE\xD0\xBC\xD0\xB5\xD1\x89\xD0\xB5\xD0\xBD\xD0\xB8\xD0\xB8 (ESE)";
        case TOOLTIP_PORTUGUESE: return "Velocidade de combate em interiores (ESE)";
        case TOOLTIP_SPANISH: return "Velocidad de combate en interiores (ESE)";
        case TOOLTIP_KOREAN: return "\xEC\x8B\xA4\xEB\x82\xB4 \xEC\xA0\x84\xED\x88\xAC \xEC\x86\x8D\xEB\x8F\x84 (ESE)";
        default: return "Indoor combat speed (ESE)";
        }
    }

    const char* HungerRateLabel(TooltipLanguage language)
    {
        switch (language)
        {
        case TOOLTIP_JAPANESE: return "\xE7\xA9\xBA\xE8\x85\xB9\xE9\x80\x9F\xE5\xBA\xA6 (ESE)";
        case TOOLTIP_SIMPLIFIED_CHINESE: return "\xE9\xA5\xA5\xE9\xA5\xBF\xE9\x80\x9F\xE5\xBA\xA6 (ESE)";
        case TOOLTIP_GERMAN: return "Hungerrate (ESE)";
        case TOOLTIP_FRENCH: return "Taux de faim (ESE)";
        case TOOLTIP_RUSSIAN: return "\xD0\xA1\xD0\xBA\xD0\xBE\xD1\x80\xD0\xBE\xD1\x81\xD1\x82\xD1\x8C \xD1\x80\xD0\xBE\xD1\x81\xD1\x82\xD0\xB0 \xD0\xB3\xD0\xBE\xD0\xBB\xD0\xBE\xD0\xB4\xD0\xB0 (ESE)";
        case TOOLTIP_PORTUGUESE: return "Taxa de fome (ESE)";
        case TOOLTIP_SPANISH: return "Tasa de hambre (ESE)";
        case TOOLTIP_KOREAN: return "\xED\x97\x88\xEA\xB8\xB0 \xEC\xA6\x9D\xEA\xB0\x80\xEC\x9C\xA8 (ESE)";
        default: return "Hunger rate (ESE)";
        }
    }

    const char* CriticalChanceLabel(TooltipLanguage language)
    {
        static const char* const labels[] = {
            "\x43\x72\x69\x74\x69\x63\x61\x6C\x20\x48\x69\x74\x20\x43\x68\x61\x6E\x63\x65 (ESE)",
            "\xE3\x82\xAF\xE3\x83\xAA\xE3\x83\x86\xE3\x82\xA3\xE3\x82\xAB\xE3\x83\xAB\xE7\x8E\x87 (ESE)",
            "\xE6\x9A\xB4\xE5\x87\xBB\xE7\x8E\x87 (ESE)",
            "\x4B\x72\x69\x74\x69\x73\x63\x68\x65\x20\x54\x72\x65\x66\x66\x65\x72\x63\x68\x61\x6E\x63\x65 (ESE)",
            "\x43\x68\x61\x6E\x63\x65\x20\x64\x65\x20\x63\x6F\x75\x70\x20\x63\x72\x69\x74\x69\x71\x75\x65 (ESE)",
            "\xD0\xA8\xD0\xB0\xD0\xBD\xD1\x81\x20\xD0\xBA\xD1\x80\xD0\xB8\xD1\x82\xD0\xB8\xD1\x87\xD0\xB5\xD1\x81\xD0\xBA\xD0\xBE\xD0\xB3\xD0\xBE\x20\xD1\x83\xD0\xB4\xD0\xB0\xD1\x80\xD0\xB0 (ESE)",
            "\x43\x68\x61\x6E\x63\x65\x20\x64\x65\x20\x61\x63\x65\x72\x74\x6F\x20\x63\x72\xC3\xAD\x74\x69\x63\x6F (ESE)",
            "\x50\x72\x6F\x62\x61\x62\x69\x6C\x69\x64\x61\x64\x20\x64\x65\x20\x67\x6F\x6C\x70\x65\x20\x63\x72\xC3\xAD\x74\x69\x63\x6F (ESE)",
            "\xEC\xB9\x98\xEB\xAA\x85\xED\x83\x80\x20\xED\x99\x95\xEB\xA5\xA0 (ESE)"
        };
        return labels[language >= TOOLTIP_ENGLISH && language <= TOOLTIP_KOREAN ? language : TOOLTIP_ENGLISH];
    }

    const char* DarknessReductionLabel(TooltipLanguage language)
    {
        static const char* const labels[] = {
            "Darkness Penalty Reduction (ESE)",
            "\xE6\x9A\x97\xE9\x97\x87\xE3\x83\x9A\xE3\x83\x8A\xE3\x83\xAB\xE3\x83\x86\xE3\x82\xA3\xE8\xBB\xBD\xE6\xB8\x9B (ESE)",
            "\xE9\xBB\x91\xE6\x9A\x97\xE6\x83\xA9\xE7\xBD\x9A\xE5\x87\x8F\xE5\x85\x8D (ESE)",
            "Verringerung des Dunkelheitsmalus (ESE)",
            "\x52\xC3\xA9\x64\x75\x63\x74\x69\x6F\x6E\x20\x64\x75\x20\x6D\x61\x6C\x75\x73\x20\x64\xE2\x80\x99\x6F\x62\x73\x63\x75\x72\x69\x74\xC3\xA9 (ESE)",
            "\xD0\xA1\xD0\xBD\xD0\xB8\xD0\xB6\xD0\xB5\xD0\xBD\xD0\xB8\xD0\xB5\x20\xD1\x88\xD1\x82\xD1\x80\xD0\xB0\xD1\x84\xD0\xB0\x20\xD0\xB7\xD0\xB0\x20\xD1\x82\xD0\xB5\xD0\xBC\xD0\xBD\xD0\xBE\xD1\x82\xD1\x83 (ESE)",
            "\x52\x65\x64\x75\xC3\xA7\xC3\xA3\x6F\x20\x64\x61\x20\x70\x65\x6E\x61\x6C\x69\x64\x61\x64\x65\x20\x70\x6F\x72\x20\x65\x73\x63\x75\x72\x69\x64\xC3\xA3\x6F (ESE)",
            "\x52\x65\x64\x75\x63\x63\x69\xC3\xB3\x6E\x20\x64\x65\x20\x70\x65\x6E\x61\x6C\x69\x7A\x61\x63\x69\xC3\xB3\x6E\x20\x70\x6F\x72\x20\x6F\x73\x63\x75\x72\x69\x64\x61\x64 (ESE)",
            "\xEC\x96\xB4\xEB\x91\xA0\x20\xED\x8E\x98\xEB\x84\x90\xED\x8B\xB0\x20\xEA\xB0\x90\xEC\x86\x8C (ESE)"
        };
        return labels[language >= TOOLTIP_ENGLISH && language <= TOOLTIP_KOREAN ? language : TOOLTIP_ENGLISH];
    }

    const char* HealRateLabel(TooltipLanguage language)
    {
        switch (language)
        {
        case TOOLTIP_JAPANESE: return "\xE5\x9B\x9E\xE5\xBE\xA9\xE9\x80\x9F\xE5\xBA\xA6 (ESE)";
        case TOOLTIP_SIMPLIFIED_CHINESE: return "\xE6\x81\xA2\xE5\xA4\x8D\xE9\x80\x9F\xE5\xBA\xA6 (ESE)";
        case TOOLTIP_GERMAN: return "Heilungsrate (ESE)";
        case TOOLTIP_FRENCH: return "\x56\x69\x74\x65\x73\x73\x65\x20\x64\x65\x20\x67\x75\xC3\xA9\x72\x69\x73\x6F\x6E (ESE)";
        case TOOLTIP_RUSSIAN: return "\xD0\xA1\xD0\xBA\xD0\xBE\xD1\x80\xD0\xBE\xD1\x81\xD1\x82\xD1\x8C\x20\xD0\xB2\xD0\xBE\xD1\x81\xD1\x81\xD1\x82\xD0\xB0\xD0\xBD\xD0\xBE\xD0\xB2\xD0\xBB\xD0\xB5\xD0\xBD\xD0\xB8\xD1\x8F (ESE)";
        case TOOLTIP_PORTUGUESE: return "\x54\x61\x78\x61\x20\x64\x65\x20\x72\x65\x63\x75\x70\x65\x72\x61\xC3\xA7\xC3\xA3\x6F (ESE)";
        case TOOLTIP_SPANISH: return "\x54\x61\x73\x61\x20\x64\x65\x20\x63\x75\x72\x61\x63\x69\xC3\xB3\x6E (ESE)";
        case TOOLTIP_KOREAN: return "\xED\x9A\x8C\xEB\xB3\xB5\x20\xEC\x86\x8D\xEB\x8F\x84 (ESE)";
        default: return "Heal rate (ESE)";
        }
    }

    const char* const weatherTooltipNames[][weatherProtectionFieldCount] = {
        {"Acid", "Burning", "Duststorms", "Gas"},
        {"\xE9\x85\xB8", "\xE7\x81\xAB\xE5\x82\xB7", "\xE7\xA0\x82\xE5\xB5\x90", "\xE3\x82\xAC\xE3\x82\xB9"},
        {"\xE9\x85\xB8", "\xE7\x83\xA7\xE4\xBC\xA4", "\xE6\xB2\x99\xE5\xB0\x98\xE6\x9A\xB4", "\xE6\xAF\x92\xE6\xB0\x94"},
        {"S\xC3\xA4ure", "Verbrennungen", "Sandst\xC3\xBCrme", "Gas"},
        {"Acide", "Br\xC3\xBBlures", "Temp\xC3\xAAtes de sable", "Gaz"},
        {"\xD0\x9A\xD0\xB8\xD1\x81\xD0\xBB\xD0\xBE\xD1\x82\xD0\xB0", "\xD0\x9E\xD0\xB6\xD0\xBE\xD0\xB3\xD0\xB8", "\xD0\x9F\xD1\x8B\xD0\xBB\xD1\x8C\xD0\xBD\xD1\x8B\xD0\xB5 \xD0\xB1\xD1\x83\xD1\x80\xD0\xB8", "\xD0\x93\xD0\xB0\xD0\xB7"},
        {"\xC3\x81" "cido", "Queimaduras", "Tempestades de areia", "G\xC3\xA1s"},
        {"\xC3\x81" "cido", "Quemaduras", "Tormentas de arena", "Gas"},
        {"\xEC\x82\xB0\xEC\x84\xB1", "\xED\x99\x94\xEC\x83\x81", "\xEB\xAA\xA8\xEB\x9E\x98\xED\x8F\xAD\xED\x92\x8D", "\xEA\xB0\x80\xEC\x8A\xA4"},
    };

    std::string WeatherTooltipName(TooltipLanguage language, size_t field)
    {
        const char* const key = weatherTooltipNames[TOOLTIP_ENGLISH][field];
        if (language != TOOLTIP_JAPANESE)
        {
            // 装備ツールチップに使われる短い天候名をゲームの翻訳から取得する。
            const char* translated = FindGameTooltipText(language, key);
            if (!translated && field == 2)
                translated = FindGameTooltipText(language, "Duststorm");
            if (translated)
                return translated;
        }
        return weatherTooltipNames[language][field];
    }

    std::string GetWeatherTooltipHeader(TooltipLanguage language)
    {
        static const char* const fallback[] = {
            "[Weather Protection]",
            "[\xE8\x80\x90\xE5\xA4\xA9\xE5\x80\x99\xE6\x80\xA7\xE8\x83\xBD]",
            "[\xE5\xA4\xA9\xE6\xB0\x94\xE9\x98\xB2\xE6\x8A\xA4]",
            "[Wetterschutz]",
            "[Protection climatique]",
            "[\xD0\x97\xD0\xB0\xD1\x89\xD0\xB8\xD1\x82\xD0\xB0 \xD0\xBE\xD1\x82 \xD0\xBF\xD0\xBE\xD0\xB3\xD0\xBE\xD0\xB4\xD1\x8B]",
            "[Prote\xC3\xA7\xC3\xA3o clim\xC3\xA1tica]",
            "[Protecci\xC3\xB3n clim\xC3\xA1tica]",
            "[\xEB\x82\xA0\xEC\x94\xA8 \xEB\xB3\xB4\xED\x98\xB8]"
        };
        // 日本語の見出しはバニラ装備の表示に合わせる。
        if (language == TOOLTIP_JAPANESE)
            return fallback[language];

        static const char* const keys[] = {
            "[Weather Protection]", "[Weather protection]", "Weather Protection", "Weather protection"
        };
        for (size_t i = 0; i < sizeof(keys) / sizeof(keys[0]); ++i)
        {
            const char* translated = FindGameTooltipText(language, keys[i]);
            if (translated && translated[0] != '\0')
                return translated[0] == '[' ? std::string(translated) : "[" + std::string(translated) + "]";
        }
        return fallback[language];
    }

    std::string FormatWeatherTooltipValue(float fraction)
    {
        const double percent = static_cast<double>(fraction) * 100.0;
        const double whole = static_cast<int>(percent + 0.5);
        char value[32];
        if (percent - whole < 0.00001 && whole - percent < 0.00001)
            sprintf_s(value, sizeof(value), "%.0f%%", whole);
        else
            sprintf_s(value, sizeof(value), "%.1f%%", percent);
        return value;
    }

    size_t FindNativeWeatherTooltipRow(const TooltipLines& lines, const std::string& name, bool isArmour)
    {
        for (size_t i = 0; i < lines.size(); ++i)
        {
            if (!isArmour && !IsMarkedEseRow(lines[i])) continue;
            const std::string caption = StripTooltipColour(lines[i].s1);
            if ((caption == name || caption == "-" + name || caption == "- " + name) &&
                StripTooltipColour(lines[i].s2).find('%') != std::string::npos)
                return i;
        }
        return lines.size();
    }

    size_t InsertWeatherTooltipSection(TooltipLines& lines, size_t position,
                                       TooltipLanguage language, bool isArmour, const EsePalette::Colors& ink,
                                       const bool* configured, const float* fractions)
    {
        const size_t missing = lines.size();
        std::string names[weatherProtectionFieldCount];
        size_t nativeRows[weatherProtectionFieldCount];
        size_t firstNativeRow = missing;
        size_t lastNativeRow = 0;
        size_t nativeCount = 0;
        bool hasNativeSection = false;
        for (size_t field = 0; field < weatherProtectionFieldCount; ++field)
        {
            names[field] = WeatherTooltipName(language, field);
            nativeRows[field] = FindNativeWeatherTooltipRow(lines, names[field], isArmour);
            if (nativeRows[field] != missing)
            {
                hasNativeSection = true;
                firstNativeRow = (std::min)(firstNativeRow, nativeRows[field]);
                lastNativeRow = (std::max)(lastNativeRow, nativeRows[field]);
                ++nativeCount;
            }
        }

        size_t changedRows = 0;
        size_t hiddenRows[weatherProtectionFieldCount];
        size_t hiddenCount = 0;
        for (size_t field = 0; field < weatherProtectionFieldCount; ++field)
        {
            if (!configured[field] || nativeRows[field] == missing)
                continue;

            if (fractions[field] == 0.0f)
            {
                hiddenRows[hiddenCount++] = nativeRows[field];
                continue;
            }

            // 元の行名・色指定・表示属性を維持して、保護率だけを差し替える。
            StringPair& row = lines[nativeRows[field]];
            const size_t prefixLength = row.s2.size() - StripTooltipColour(row.s2).size();
            row.s2 = row.s2.substr(0, prefixLength) + FormatWeatherTooltipValue(fractions[field]);
            ++changedRows;
        }

        if (hasNativeSection)
            position = lastNativeRow + 1;

        // 新しい欄は既存のスキル補正の後ろにまとめ、バニラの耐天候欄と同じ順に表示する。
        const char* colour = ink.Good();
        const size_t displayOrder[] = { 2, 0, 1, 3 };
        bool addedRows = false;
        for (size_t i = 0; i < weatherProtectionFieldCount; ++i)
        {
            const size_t field = displayOrder[i];
            if (!configured[field] || fractions[field] == 0.0f || nativeRows[field] != missing)
                continue;

            if (!hasNativeSection)
            {
                StringPair header(ink.Heading() + GetWeatherTooltipHeader(language), "");
                header.val1 = 0.0f;
                lines.insert(lines.begin() + position, header);
                ++position;
                ++changedRows;
                hasNativeSection = true;
            }

            StringPair row(std::string(colour) + "-" + names[field],
                           colour + FormatWeatherTooltipValue(fractions[field]));
            row.val1 = 0.0f;
            if (!isArmour) MarkEseTooltipRow(row);
            lines.insert(lines.begin() + position, row);
            ++position;
            ++changedRows;
            addedRows = true;
        }

        const bool removeHeader = hiddenCount != 0 && hiddenCount == nativeCount && !addedRows &&
            firstNativeRow != 0 && lastNativeRow - firstNativeRow + 1 == nativeCount &&
            StripTooltipColour(lines[firstNativeRow - 1].s1) == GetWeatherTooltipHeader(language);
        // 元の行番号がずれないように末尾から、0% に上書きした行だけを消す。
        std::sort(hiddenRows, hiddenRows + hiddenCount);
        for (size_t i = hiddenCount; i > 0; --i)
            lines.erase(lines.begin() + hiddenRows[i - 1]);
        if (removeHeader)
            lines.erase(lines.begin() + firstNativeRow - 1);
        return changedRows + hiddenCount + (removeHeader ? 1 : 0);
    }

    namespace EseOptions
    {
        bool ShowLabel();

        // Only ESE-generated labels reach this function, after lookup and duplicate checks.
        void HideSuffix(std::string& label)
        {
            const size_t pos = label.rfind(" (ESE)");
            if (pos == std::string::npos) return;
            const size_t tail = pos + 6;
            if (tail == label.size() || label.compare(tail, std::string::npos, ":") == 0 ||
                label.compare(tail, std::string::npos, " :") == 0 ||
                label.compare(tail, std::string::npos, "\xEF\xBC\x9A") == 0)
                label.erase(pos, 6);
        }

        void FormatItemLabels(TooltipLines& lines, size_t first, size_t count, const char* prefix)
        {
            const bool show = ShowLabel();
            for (size_t i = 0; i < count; ++i)
            {
                std::string& label = lines[first + i].s1;
                if (!show)
                {
                    HideSuffix(label);
                    MarkEseTooltipRow(lines[first + i]);
                }
                if (*prefix) label.insert(0, prefix);
            }
        }
    }

    void AppendEquipmentTooltip(
        const Item* item,
        TooltipLines& lines,
        const char* source
    )
    {
        if (!item || !item->data || !IsEnabled())
            return;

        if (InterlockedCompareExchange(
            &tooltipEnabled, 0, 0) == 0)
            return;

        size_t insertedCount = 0;
        size_t startPosition = 0;
        bool weatherCommitted = false;

        try
        {
            const GameData* data = item->data;

            const float strength =
                ReadMultiplier(data, strengthKey);

            const float stealth =
                ReadMultiplier(data, stealthKey);

            const float assassination = ReadMultiplier(data, assassinationKey);

            const float dexterity = ReadMultiplier(data, dexterityKey);

            const float dodge = ReadMultiplier(data, dodgeKey);
            const float meleeDefence = ReadMultiplier(data, meleeDefenceKey);
            const float lockpicking = ReadMultiplier(data, lockpickingKey);
            const float science = ReadMultiplier(data, scienceKey);
            const float labouring = ReadMultiplier(data, labouringKey);
            const float meleeAttack = ReadMultiplier(data, meleeAttackKey);

            const float strengthAdd = ReadFlatAddition(data, strengthAddKey, legacyStrengthAddKey);
            const float dexterityAdd = ReadFlatAddition(data, dexterityAddKey, legacyDexterityAddKey);
            float flatBonus[STAT_END] = {};
            ReadConfiguredFlatBonuses(data, flatBonus);

            const EquipmentTooltipModifier dedicated[] =
            {
                {STAT_STRENGTH, strengthJapanese, "Strength (ESE)", strength, strengthAdd},
                {STAT_STEALTH, stealthJapanese, "Stealth (ESE)", stealth, flatBonus[STAT_STEALTH]},
                {STAT_ASSASSINATION, "\xE6\x9A\x97\xE6\xAE\xBA (ESE)", "Assassination (ESE)", assassination, flatBonus[STAT_ASSASSINATION]},
                {STAT_DEXTERITY, "\xE5\x99\xA8\xE7\x94\xA8\xE3\x81\x95 (ESE)", "Dexterity (ESE)", dexterity, dexterityAdd},
                {STAT_DODGE, "\xE5\x9B\x9E\xE9\x81\xBF (ESE)", "Dodge (ESE)", dodge, flatBonus[STAT_DODGE]},
                {STAT_MELEE_ATTACK, "\xE8\xBF\x91\xE6\x8E\xA5\xE6\x94\xBB\xE6\x92\x83 (ESE)", "Melee attack (ESE)", meleeAttack, flatBonus[STAT_MELEE_ATTACK]},
                {STAT_MELEE_DEFENCE, "\xE8\xBF\x91\xE6\x8E\xA5\xE9\x98\xB2\xE5\xBE\xA1 (ESE)", "Melee defence (ESE)", meleeDefence, flatBonus[STAT_MELEE_DEFENCE]},
                {STAT_LOCKPICKING, "\xE3\x83\x94\xE3\x83\x83\xE3\x82\xAD\xE3\x83\xB3\xE3\x82\xB0 (ESE)", "Lockpicking (ESE)", lockpicking, flatBonus[STAT_LOCKPICKING]},
                {STAT_SCIENCE, "\xE7\xA7\x91\xE5\xAD\xA6 (ESE)", "Science (ESE)", science, flatBonus[STAT_SCIENCE]},
                {STAT_LABOURING, "\xE5\x8A\xB4\xE5\x83\x8D (ESE)", "Labouring (ESE)", labouring, flatBonus[STAT_LABOURING]}
            };

            EquipmentTooltipModifier modifiers[STAT_END] = {};
            for (size_t i = 0; i < sizeof(dedicated) / sizeof(dedicated[0]); ++i)
                modifiers[dedicated[i].stat] = dedicated[i];

            for (size_t i = 0; i < configuredStatCount; ++i)
            {
                const ConfiguredStat& config = configuredStats[i];
                const EquipmentTooltipModifier modifier =
                {
                    config.stat, config.japaneseLabel, config.englishLabel,
                    ReadMultiplier(data, config.key), flatBonus[config.stat]
                };
                modifiers[config.stat] = modifier;
            }

            const size_t orderCount = sizeof(equipmentTooltipOrder) / sizeof(equipmentTooltipOrder[0]);
            std::string labels[orderCount];
            bool hasRows = false;
            bool languageKnown = false;
            TooltipLanguage language = TOOLTIP_ENGLISH;

            for (size_t i = 0; i < orderCount; ++i)
            {
                const EquipmentTooltipModifier& modifier = modifiers[equipmentTooltipOrder[i]];
                if (!modifier.english || !IsValidMultiplier(modifier.multiplier) ||
                    !_finite(modifier.addition) ||
                    (modifier.multiplier == 1.0f && modifier.addition == 0.0f))
                    continue;

                if (!languageKnown)
                {
                    language = GetTooltipLanguage();
                    languageKnown = true;
                }
                const std::string label = GetEquipmentStatLabel(modifier.stat, language,
                    modifier.japanese, modifier.english);
                if (HasTooltipRow(lines, label))
                    continue;

                labels[i] = label;
                hasRows = true;
            }
            float indoorSpeed = 1.0f;
            std::string indoorLabel;
            if (InterlockedCompareExchange(&indoorCombatSpeedEnabled, 0, 0) != 0 &&
                ReadIndoorCombatSpeed(data, indoorSpeed))
            {
                if (!languageKnown)
                {
                    language = GetTooltipLanguage();
                    languageKnown = true;
                }
                const char* label = IndoorCombatSpeedLabel(language);
                if (!HasTooltipRow(lines, label))
                    indoorLabel = label;
            }
            const float hungerRate = ReadHungerRateMultiplier(data);
            std::string hungerLabel;
            if (InterlockedCompareExchange(&hungerRateEnabled, 0, 0) != 0 && hungerRate != 1.0f)
            {
                if (!languageKnown)
                    language = GetTooltipLanguage();
                const char* label = HungerRateLabel(language);
                if (!HasTooltipRow(lines, label))
                    hungerLabel = label;
            }
            const float healRate = ReadMultiplier(data, healRateKey);
            std::string healLabel;
            if (InterlockedCompareExchange(&healRateEnabled, 0, 0) != 0 && healRate != 1.0f)
            {
                if (!languageKnown)
                    language = GetTooltipLanguage();
                const char* label = HealRateLabel(language);
                if (!HasTooltipRow(lines, label))
                    healLabel = label;
            }
            const float reduction = ReadDarknessReduction(data);
            std::string darknessLabel;
            if (reduction > 0.0f && InterlockedCompareExchange(&darknessReductionEnabled, 0, 0))
            {
                if (!languageKnown) language = GetTooltipLanguage();
                languageKnown = true;
                const char* label = DarknessReductionLabel(language);
                if (!HasTooltipRow(lines, label)) darknessLabel = label;
            }
            const float criticalChance = ReadCriticalChance(data);
            std::string criticalLabel;
            if (criticalChance > 0.0f)
            {
                if (!languageKnown) language = GetTooltipLanguage();
                languageKnown = true;
                const char* label = CriticalChanceLabel(language);
                if (!HasTooltipRow(lines, label)) criticalLabel = label;
            }
            float weatherFractions[weatherProtectionFieldCount] = {};
            bool weatherConfigured[weatherProtectionFieldCount] = {};
            bool hasWeatherRows = false;
            for (size_t field = 0; field < weatherProtectionFieldCount; ++field)
            {
                weatherConfigured[field] = ReadWeatherProtection(data, field, weatherFractions[field]);
                if (weatherConfigured[field] && !languageKnown)
                {
                    language = GetTooltipLanguage();
                    languageKnown = true;
                }
                hasWeatherRows = hasWeatherRows || weatherConfigured[field];
            }
            const bool hasSkillRows = hasRows || !indoorLabel.empty() ||
                !hungerLabel.empty() || !healLabel.empty() || !darknessLabel.empty() || !criticalLabel.empty();
            if (!hasSkillRows && !hasWeatherRows)
                return;

            size_t position = lines.size();

            bool addHeader = false;
            bool fallback = false;

            if (std::string(source) == "Armour")
            {
                if (!FindArmourInsertPosition(
                    lines,
                    position,
                    addHeader,
                    language))
                {
                    fallback = true;
                    position = lines.size();
                    addHeader = true;
                }
            }
            else
            {
                position =
                    FindWeaponInsertPosition(lines);

                fallback = position == lines.size();
            }

            startPosition = position;
            // 起動時の設定ファイルより、ゲームで実際に有効なMOD一覧を優先する。
            const bool lightBackground = !IsDarkUiActive();
            if (InterlockedCompareExchange(&equipmentTooltipPaletteLogged, 1, 0) == 0)
            {
                WriteLog(lightBackground
                    ? "[ESE] Equipment tooltip palette: light background."
                    : "[ESE] Equipment tooltip palette: Dark UI.");
            }

            const EsePalette::Colors ink(lightBackground);
            if (addHeader && hasSkillRows)
            {
                StringPair header(
                    ink.Heading() + GetSkillsHeader(language),
                    ""
                );

                header.val1 = 0.0f;

                lines.insert(
                    lines.begin() + position,
                    header
                );

                ++position;
                ++insertedCount;
            }

            for (size_t i = 0; i < orderCount; ++i)
            {
                const EquipmentTooltipModifier& modifier = modifiers[equipmentTooltipOrder[i]];
                if (!labels[i].empty() &&
                    InsertTooltipMultiplier(lines, position, ink, labels[i],
                        modifier.multiplier, modifier.addition))
                {
                    ++insertedCount;
                }
            }

            if (!indoorLabel.empty())
            {
                StringPair row("-" + indoorLabel,
                    FormatEquipmentModifier(indoorSpeed, 0.0f, ink));
                row.val1 = 0.0f;
                lines.insert(lines.begin() + position, row);
                ++insertedCount;
            }

            if (!hungerLabel.empty() &&
                InsertTooltipMultiplier(lines, position, ink, hungerLabel, hungerRate, 0.0f, true))
                ++insertedCount;

            if (!criticalLabel.empty())
            {
                const char* colour = ink.Good();
                StringPair row("-" + criticalLabel, colour + FormatWeatherTooltipValue(criticalChance));
                row.val1 = 0.0f;
                lines.insert(lines.begin() + position, row);
                ++insertedCount;
            }
            if (!darknessLabel.empty())
            {
                const char* colour = ink.Good();
                StringPair row("-" + darknessLabel, colour + FormatWeatherTooltipValue(reduction));
                row.val1 = 0.0f;
                lines.insert(lines.begin() + position, row);
                ++insertedCount;
            }

            if (!healLabel.empty() &&
                InsertTooltipMultiplier(lines, position, ink, healLabel, healRate, 0.0f))
                ++insertedCount;

            // The new skill rows are contiguous until the weather section is merged.
            const size_t headerCount = addHeader && hasSkillRows ? 1 : 0;
            if (insertedCount > headerCount)
                EseOptions::FormatItemLabels(lines, startPosition + headerCount, insertedCount - headerCount,
                    ink.Label(strcmp(source, "Backpack") == 0));

            if (hasWeatherRows)
            {
                // 天候欄は既存行も変更するため、整形が完了してから一括で反映する。
                TooltipLines updated(lines);
                insertedCount += InsertWeatherTooltipSection(updated, position, language,
                    data->type == ARMOUR, ink, weatherConfigured, weatherFractions);
                lines.swap(updated);
                weatherCommitted = true;
            }

            if (insertedCount != 0)
            {
                const LONG count =
                    InterlockedIncrement(&tooltipLogCount);

                if (count <= 30 ||
                    (count > 0 && count % 2000 == 0))
                {
                    char message[1024];

                    _snprintf_s(
                        message,
                        sizeof(message),
                        _TRUNCATE,
                        "[ESE] TOOLTIP source=%s item=\"%s\" id=\"%s\" strength=%.4f stealth=%.4f assassination=%.4f dexterity=%.4f dodge=%.4f meleeAttack=%.4f meleeDefence=%.4f lockpicking=%.4f science=%.4f labouring=%.4f position=%u inserted=%u newHeader=%d fallback=%d count=%ld",
                        source,
                        data->name.c_str(),
                        data->stringID.c_str(),
                        strength,
                        stealth,
                        assassination,
                        dexterity,
                        dodge,
                        meleeAttack,
                        meleeDefence,
                        lockpicking,
                        science,
                        labouring,
                        static_cast<unsigned int>(startPosition),
                        static_cast<unsigned int>(insertedCount),
                        addHeader ? 1 : 0,
                        fallback ? 1 : 0,
                        count
                    );

                    WriteLog(message);
                }
            }
        }
        catch (...)
        {
            // ESEが追加した行だけを取り除く。
            if (!weatherCommitted && insertedCount != 0 &&
                startPosition <= lines.size() &&
                insertedCount <= lines.size() - startPosition)
            {
                lines.erase(
                    lines.begin() + startPosition,
                    lines.begin() +
                        startPosition + insertedCount
                );
            }

            if (InterlockedIncrement(
                &tooltipErrorCount) <= 20)
            {
                WriteLog(
                    "[ESE] Tooltip insertion exception."
                );
            }
        }
    }

    void ArmourTooltip_Hook(
        Armour* self,
        TooltipLines& lines
    )
    {
        ArmourTooltip_Original(self, lines);

        AppendEquipmentTooltip(
            self,
            lines,
            "Armour"
        );
    }

    void SwordTooltip_Hook(
        Sword* self,
        TooltipLines& lines
    )
    {
        SwordTooltip_Original(self, lines);

        AppendEquipmentTooltip(
            self,
            lines,
            "Sword"
        );
    }

    void AppendCrossbowPenetrationTooltip(Crossbow* self, TooltipLines& lines)
    {
        if (!IsEnabled() || !crossbowShotReady || !crossbowHarpoonReady || !self || !self->data)
            return;
        const float value = ReadCrossbowArmourPenetration(self->data);
        if (value == 0.0f)
            return;
        const TooltipLanguage language = GetTooltipLanguage();
        static const char* const names[] = {
            "Armour penetration",
            "\xE8\xA3\x85\xE7\x94\xB2\xE8\xB2\xAB\xE9\x80\x9A\xE7\x8E\x87",
            "\xE6\x8A\xA4\xE7\x94\xB2\xE7\xA9\xBF\xE9\x80\x8F",
            "R\xC3\xBCstungsdurchdringung",
            "P\xC3\xA9n\xC3\xA9tration d\xE2\x80\x99" "armure",
            "\xD0\x9F\xD1\x80\xD0\xBE\xD0\xB1\xD0\xB8\xD0\xB2\xD0\xB0\xD0\xBD\xD0\xB8\xD0\xB5 \xD0\xB1\xD1\x80\xD0\xBE\xD0\xBD\xD0\xB8",
            "Penetra\xC3\xA7\xC3\xA3o de armadura",
            "Penetraci\xC3\xB3n de armadura",
            "\xEB\xB0\xA9\xEC\x96\xB4\xEA\xB5\xAC \xEA\xB4\x80\xED\x86\xB5",
        };
        const char* translated = FindGameTooltipText(language, names[0]);
        const std::string label = translated && translated[0] ? translated : names[language];
        if (HasTooltipRow(lines, label))
            return;
        const EsePalette::Colors ink(!IsDarkUiActive());
        const char* colour = value > 0.0f ? ink.Good() : ink.Bad();
        char text[64];
        sprintf_s(text, sizeof(text), "%s%.1f%%", colour, static_cast<double>(value) * 100.0);
        StringPair row(std::string(ink.Label(false)) + "-" + label, std::string(text));
        row.val1 = 0.0f;
        lines.push_back(row);
    }

    void CrossbowTooltip_Hook(
        Crossbow* self,
        TooltipLines& lines
    )
    {
        CrossbowTooltip_Original(self, lines);
        AppendCrossbowPenetrationTooltip(self, lines);

        AppendEquipmentTooltip(
            self,
            lines,
            "Crossbow"
        );
    }

    void BackpackTooltip_Hook(ContainerItem* self, TooltipLines& lines)
    {
        BackpackTooltip_Original(self, lines);
        if (self->slotType == ATTACH_BACKPACK)
            AppendEquipmentTooltip(self, lines, "Backpack");
    }

    void BeltTooltip_Hook(Item* self, TooltipLines& lines)
    {
        BeltTooltip_Original(self, lines);
        if (self->slotType == ATTACH_BELT)
            AppendEquipmentTooltip(self, lines, "Belt");
    }

    template<typename T>
    bool InstallHook(
        const char* name,
        intptr_t target,
        void* detour,
        T** original
    )
    {
        char message[256];

        if (!target)
        {
            sprintf_s(
                message,
                sizeof(message),
                "[ESE] ERROR: %s address not resolved.",
                name
            );

            WriteLog(message);
            return false;
        }

        if (KenshiLib::SUCCESS != KenshiLib::AddHook(
            target,
            detour,
            original))
        {
            sprintf_s(
                message,
                sizeof(message),
                "[ESE] ERROR: %s hook failed.",
                name
            );

            WriteLog(message);
            return false;
        }

        sprintf_s(
            message,
            sizeof(message),
            "[ESE] %s hook installed successfully.",
            name
        );

        WriteLog(message);
        return true;
    }

    bool IsReadableExecutableRange(const BYTE* address, size_t length)
    {
        MEMORY_BASIC_INFORMATION memory;
        if (!address || !VirtualQuery(address, &memory, sizeof(memory)) ||
            memory.State != MEM_COMMIT ||
            (memory.Protect & (PAGE_GUARD | PAGE_NOACCESS)) != 0)
            return false;

        const DWORD protection = memory.Protect & 0xFF;
        if (protection != PAGE_EXECUTE_READ && protection != PAGE_EXECUTE_READWRITE &&
            protection != PAGE_EXECUTE_WRITECOPY)
            return false;

        const ULONG_PTR offset = reinterpret_cast<ULONG_PTR>(address) -
            reinterpret_cast<ULONG_PTR>(memory.BaseAddress);
        return offset < memory.RegionSize && length <= memory.RegionSize - offset;
    }

    const BYTE* FindBloodMedicalUpdateTarget(const BYTE* entry, const BYTE (&expected)[17])
    {
        if (memcmp(entry, expected, sizeof(expected)) == 0)
            return entry;

        // 実機で確認した E9 → FF25 の中継だけを扱う。入口の残りの命令も照合する。
        const size_t jumpSize = 5;
        if (entry[0] != 0xE9 ||
            memcmp(entry + jumpSize, expected + jumpSize, sizeof(expected) - jumpSize) != 0)
            return NULL;

        LONG displacement;
        memcpy(&displacement, entry + 1, sizeof(displacement));
        const BYTE* const relay = reinterpret_cast<const BYTE*>(
            reinterpret_cast<LONG_PTR>(entry + jumpSize) + displacement);

        const BYTE indirectJump[] = { 0xFF,0x25,0,0,0,0 };
        const size_t relayJumpSize = sizeof(indirectJump) + sizeof(ULONG_PTR);
        const size_t copiedLength = 7;
        if (!IsReadableExecutableRange(relay, relayJumpSize * 2 + copiedLength) ||
            memcmp(relay, indirectJump, sizeof(indirectJump)) != 0)
            return NULL;

        // 中継直後に元のプロローグと、その続きへ戻るジャンプがあることを確かめる。
        const BYTE* const original = relay + relayJumpSize;
        if (memcmp(original, expected, copiedLength) != 0 ||
            memcmp(original + copiedLength, indirectJump, sizeof(indirectJump)) != 0)
            return NULL;

        ULONG_PTR resumeAddress;
        memcpy(&resumeAddress, original + copiedLength + sizeof(indirectJump), sizeof(resumeAddress));
        if (resumeAddress != reinterpret_cast<ULONG_PTR>(entry + copiedLength))
            return NULL;

        // 置き換え先を包むことで、既存の処理が元の関数を呼ばない場合にも血液更新を観測する。
        ULONG_PTR destination;
        memcpy(&destination, relay + sizeof(indirectJump), sizeof(destination));
        const BYTE* const target = reinterpret_cast<const BYTE*>(destination);
        if (target == entry || target == relay || target == original ||
            !IsReadableExecutableRange(target, 1))
            return NULL;

        return target;
    }

    void InstallBloodHealRate()
    {
        const BYTE* const image = reinterpret_cast<const BYTE*>(GetModuleHandleW(NULL));
        if (!image)
        {
            WriteLog("[ESE] Blood heal rate hook skipped: game module unavailable.");
            return;
        }

        const BYTE* const nativeEntry = image + 0x651570;
        const BYTE entry[] = {
            0x48,0x8B,0xC4, 0x48,0x89,0x58,0x20, 0x55,0x56,0x57, 0x48,0x81,0xEC,0xD0,0,0,0
        };
        const BYTE traumaCheck[] = {
            0x0F,0x2F,0x05,0x95,0xA8,0x05,0x01, 0x76,0x07, 0xC6,0x86,0x63,0x01,0,0,0
        };
        if (memcmp(image + 0x651C14, traumaCheck, sizeof(traumaCheck)) != 0)
        {
            WriteLog("[ESE] Blood heal rate hook skipped: blood update signature mismatch.");
            return;
        }

        const BYTE* const target = FindBloodMedicalUpdateTarget(nativeEntry, entry);
        if (!target)
        {
            WriteLog("[ESE] Blood heal rate hook skipped: unrecognized medical update entry.");
            return;
        }

        memcpy(&bloodRecoveryTraumaThreshold, image + 0x16AC4B0,
            sizeof(bloodRecoveryTraumaThreshold));
        if (!_finite(bloodRecoveryTraumaThreshold))
        {
            WriteLog("[ESE] Blood heal rate hook skipped: invalid blood recovery threshold.");
            return;
        }

        char message[256];
        sprintf_s(message, sizeof(message),
            "[ESE] Blood heal rate target route=%s native=%p target=%p",
            target == nativeEntry ? "native" : "existing-detour",
            static_cast<const void*>(nativeEntry), static_cast<const void*>(target));
        WriteLog(message);

        if (InstallHook("Blood heal rate", reinterpret_cast<intptr_t>(target),
            reinterpret_cast<void*>(&BloodMedicalUpdate_Hook), &bloodMedicalUpdateOriginal))
        {
            InterlockedExchange(&healRateEnabled, 1);
        }
    }

    // キャラクターの能力値詳細にESE補正欄を追加する処理。

    typedef bool (*StatPenaltiesFn)(
        CharStats*,
        const std::string&,
        StatsEnumerated,
        lektor<StringPair>&
    );

    typedef void (*StealthTooltipFn)(
        CharStats*,
        lektor<StringPair>*
    );

    typedef void (*PanelStatTooltipFn)(
        DataPanelLine*,
        const lektor<StringPair>&,
        bool
    );

    typedef void (*StatTooltipSetupFn)(
        ToolTip*,
        MyGUI::Widget*,
        const lektor<StringPair>&
    );

    StatPenaltiesFn StatPenalties_Original = NULL;
    StealthTooltipFn StealthTooltip_Original = NULL;
    PanelStatTooltipFn PanelStatTooltip_Original = NULL;
    StatTooltipSetupFn StatTooltipSetup_Original = NULL;

    volatile LONG statTooltipEnabled = 0;
    volatile LONG statTooltipLogCounts[STAT_END] = {0};

    const uint32_t maxStatTooltipRows = 64;
    volatile LONG hungerTooltipLogCount = 0;

    const char* equipmentModifierJP =
        "\xE8\xA3\x85\xE5\x82\x99"
        "\xE8\xA3\x9C\xE6\xAD\xA3 (ESE):";

    const char* equipmentModifierEN =
        "Equipment Modifier (ESE):";

    const char* equipmentModifierZH = "\xE8\xA3\x85\xE5\xA4\x87\xE4\xBF\xAE\xE6\xAD\xA3 (ESE)\xEF\xBC\x9A";

    const char* GetEquipmentModifierLabel(TooltipLanguage language)
    {
        const TooltipLocale* locale = GetAdditionalTooltipLocale(language);
        if (locale)
            return locale->modifierLabel;
        if (language == TOOLTIP_SIMPLIFIED_CHINESE)
            return equipmentModifierZH;
        return language == TOOLTIP_JAPANESE ? equipmentModifierJP : equipmentModifierEN;
    }

    std::string TrimTooltipLabel(const std::string& text)
    {
        const size_t start = text.find_first_not_of(" \t");
        size_t end = text.find_last_not_of(" \t:");
        if (start == std::string::npos || end == std::string::npos || end < start)
            return "";

        const char* fullWidthColon = "\xEF\xBC\x9A";
        if (end >= 2 && text.compare(end - 2, 3, fullWidthColon) == 0)
        {
            if (end - 2 <= start)
                return "";
            end = text.find_last_not_of(" \t", end - 3);
        }
        return end != std::string::npos && end >= start
            ? text.substr(start, end - start + 1) : "";
    }

    bool MatchesGameLabel(const std::string& label, TooltipLanguage language, const char* english)
    {
        const char* translated = FindGameTooltipText(language, english);
        if (translated && TrimTooltipLabel(label) == TrimTooltipLabel(translated))
            return true;

        const std::string key = std::string(english) + ":";
        translated = FindGameTooltipText(language, key);
        return translated && TrimTooltipLabel(label) == TrimTooltipLabel(translated);
    }

    const char* totalLabelJP =
        "\xE5\x90\x88\xE8\xA8\x88:";

    struct StatTooltipContext
    {
        const lektor<StringPair>* source;
        const StringPair* storage;
        uint32_t count;
        int stat;
        float multiplier;
        float addition;
        float indoorCombatSpeed;
        bool hasModifier;
        bool allowAppend;
        bool hungerRate;
        bool hasHudTotal;
        int hudTotal;
        DWORD tick;
        unsigned __int64 signature;
    };

    __declspec(thread)
    StatTooltipContext pendingStatTooltip = {0};

    __declspec(thread)
    const StatTooltipContext* activeStatTooltip = NULL;

    bool IsStatTooltipEnabled()
    {
        return IsEnabled() &&
            InterlockedCompareExchange(
                &statTooltipEnabled, 0, 0) != 0;
    }

    void ClearPendingStatTooltip()
    {
        StatTooltipContext empty = {0};
        pendingStatTooltip = empty;
    }

    bool IsValidStatTooltip(
        const lektor<StringPair>& lines
    )
    {
        return lines.valid() &&
            lines.size() > 0 &&
            lines.size() <= lines.capacity() &&
            lines.size() <= maxStatTooltipRows;
    }

    void HashTooltipString(
        unsigned __int64& hash,
        const std::string& text
    )
    {
        for (size_t i = 0; i < text.size(); ++i)
        {
            hash ^= static_cast<unsigned char>(text[i]);
            hash *= 1099511628211ULL;
        }

        hash ^= 255;
        hash *= 1099511628211ULL;
    }

    unsigned __int64 StatTooltipSignature(
        const lektor<StringPair>& lines, uint32_t count
    )
    {
        unsigned __int64 hash =
            14695981039346656037ULL;

        for (uint32_t i = 0; i < count; ++i)
        {
            HashTooltipString(hash, lines[i].s1);
            HashTooltipString(hash, lines[i].s2);
        }

        return hash;
    }

    bool IsStatTotalLabel(const std::string& label, TooltipLanguage language)
    {
        const std::string plain =
            StripTooltipColour(label);

        return plain == totalLabelJP ||
               plain == "Total:" ||
               plain == "Total" ||
               plain == "\xE6\x80\xBB\xE8\xAE\xA1\xEF\xBC\x9A" || plain == "\xE6\x80\xBB\xE8\xAE\xA1:" || plain == "\xE6\x80\xBB\xE8\xAE\xA1" ||
               MatchesGameLabel(plain, language, "Total");
    }

    bool IsESEStatTooltipLabel(
        const std::string& label
    )
    {
        const std::string plain =
            StripTooltipColour(label);

        if (plain == equipmentModifierJP || plain == equipmentModifierEN ||
            plain == equipmentModifierZH)
            return true;
        for (size_t i = 0; i < additionalTooltipLocaleCount; ++i)
        {
            if (plain == additionalTooltipLocales[i].modifierLabel)
                return true;
        }
        return false;
    }

    int FindStatTooltipInsertPosition(
        const lektor<StringPair>& lines, StatsEnumerated stat, bool allowAppend
    )
    {
        int position = -1;
        const TooltipLanguage language = GetTooltipLanguage();

        for (uint32_t i = 0; i < lines.size(); ++i)
        {
            if (IsESEStatTooltipLabel(lines[i].s1))
                return -1;

            const std::string label = StripTooltipColour(lines[i].s1);
            if (IsStatTotalLabel(label, language) ||
                (stat == STAT_DODGE &&
                    (label == "-End total:" || label == "End total:" ||
                     label == "-" + std::string(totalLabelJP) ||
                     MatchesGameLabel(label, language, "-End total") ||
                     MatchesGameLabel(label, language, "End total") ||
                     label == "- \xE6\x80\xBB\xE8\xAE\xA1\xEF\xBC\x9A" || label == "-\xE6\x80\xBB\xE8\xAE\xA1\xEF\xBC\x9A")))
            {
                if (position >= 0)
                    return -1;

                position = static_cast<int>(i);
            }
        }

        if (position < 0 && allowAppend)
            return static_cast<int>(lines.size());

        return position;
    }

    void CaptureStatTooltip(
        const CharStats* stats,
        StatsEnumerated stat,
        const lektor<StringPair>& lines,
        bool allowAppend = false,
        const int* hudTotal = NULL,
        bool hungerRate = false
    )
    {
        ClearPendingStatTooltip();

        if (!stats || !IsStatTooltipEnabled())
            return;

        if (activeStatTooltip)
            return;

        size_t configuredStatIndex = 0;
        while (configuredStatIndex < configuredStatCount && configuredStats[configuredStatIndex].stat != stat)
            ++configuredStatIndex;

        if (!hungerRate && configuredStatIndex == configuredStatCount && stat != STAT_STRENGTH &&
            stat != STAT_STEALTH && stat != STAT_ASSASSINATION &&
            stat != STAT_DEXTERITY && stat != STAT_DODGE &&
            stat != STAT_MELEE_ATTACK && stat != STAT_MELEE_DEFENCE && stat != STAT_LOCKPICKING && stat != STAT_SCIENCE && stat != STAT_LABOURING)
            return;

        if (!IsValidStatTooltip(lines))
            return;

        try
        {
            const Modifiers modifiers =
                GetModifiers(stats);

            const float multiplier =
                hungerRate ? modifiers.hungerRate :
                configuredStatIndex < configuredStatCount ? modifiers.configured[configuredStatIndex] :
                stat == STAT_LABOURING ? modifiers.labouring :
                stat == STAT_SCIENCE ? modifiers.science :
                stat == STAT_LOCKPICKING ?
                    (stats->lockpicking > 0.0f ? modifiers.lockpicking : 1.0f) :
                stat == STAT_STRENGTH ?
                    modifiers.strength :
                    (stat == STAT_STEALTH ? modifiers.stealth :
                    (stat == STAT_DEXTERITY ? modifiers.dexterity :
                    (stat == STAT_DODGE ? modifiers.dodge :
                    (stat == STAT_MELEE_ATTACK ? modifiers.meleeAttack :
                    (stat == STAT_MELEE_DEFENCE ? modifiers.meleeDefence : modifiers.assassination)))));

            const float addition =
                hungerRate ? 0.0f :
                stat == STAT_LOCKPICKING && stats->lockpicking <= 0.0f ? 0.0f :
                stat == STAT_STRENGTH ? modifiers.strengthAdd :
                                (stat == STAT_DEXTERITY ? modifiers.dexterityAdd :
                    (stat > STAT_NONE && stat < STAT_END ? modifiers.flatBonus[stat] : 0.0f));
            const bool valid = hungerRate ? _finite(multiplier) != 0 : IsValidMultiplier(multiplier);
            const bool hasModifier = valid && (multiplier != 1.0f || addition != 0.0f) &&
                FindStatTooltipInsertPosition(lines, stat, allowAppend) >= 0;
            const float indoorSpeed = !hungerRate && stat == STAT_DEXTERITY
                ? GetAppliedIndoorSpeed(stats) : 1.0f;
            if (!hasModifier && indoorSpeed == 1.0f)
                return;

            StatTooltipContext context = {0};

            context.source = &lines;
            context.storage = lines.stuff;
            context.count = lines.size();
            context.stat = static_cast<int>(stat);
            context.multiplier = multiplier;
            context.addition = addition;
            context.indoorCombatSpeed = indoorSpeed;
            context.hasModifier = hasModifier;
            context.allowAppend = allowAppend;
            context.hungerRate = hungerRate;
            context.hasHudTotal = hasModifier && hudTotal != NULL;
            if (context.hasHudTotal)
                context.hudTotal = *hudTotal;
            context.tick = GetTickCount();
            context.signature =
                StatTooltipSignature(lines, lines.size());

            pendingStatTooltip = context;
        }
        catch (...)
        {
            ClearPendingStatTooltip();
        }
    }

    bool MatchesStatTooltip(
        const StatTooltipContext& context,
        const lektor<StringPair>& lines
    )
    {
        if (!context.source || !IsValidStatTooltip(lines) ||
            GetTickCount() - context.tick > 250)
            return false;

        if (context.hungerRate)
        {
            // 空腹ゲージは共通の空腹速度内訳の後ろに体調の説明を追加できる。
            // 元の全行が先頭に残っていれば、格納先が変わっても同じ内訳と判断する。
            if (lines.size() < context.count)
                return false;
        }
        else if (context.source != &lines || context.storage != lines.stuff ||
            context.count != lines.size())
        {
            return false;
        }

        return context.signature == StatTooltipSignature(lines, context.count);
    }

    class ScopedStatTooltipContext
    {
    public:
        explicit ScopedStatTooltipContext(
            const StatTooltipContext* context
        )
            : previous(activeStatTooltip)
        {
            activeStatTooltip = context;
        }

        ~ScopedStatTooltipContext()
        {
            activeStatTooltip = previous;
        }

    private:
        const StatTooltipContext* previous;

        ScopedStatTooltipContext(
            const ScopedStatTooltipContext&
        );

        ScopedStatTooltipContext& operator=(
            const ScopedStatTooltipContext&
        );
    };

    // 初期化済みの StringPair を並べた一時配列を、このオブジェクトが所有する。
    // lektor はその配列を読み取り専用で参照する。

    class TemporaryStatTooltip
    {
    public:
        TemporaryStatTooltip()
            : storage(NULL),
              constructed(0),
              allocated(0)
        {
        }

        ~TemporaryStatTooltip()
        {
            view.stuff = NULL;
            view.count = 0;
            view.maxSize = 0;

            while (constructed > 0)
            {
                --constructed;
                storage[constructed].~StringPair();
            }

            ::operator delete(storage);
        }

        bool Build(
            const lektor<StringPair>& source,
            int position,
            const StatTooltipContext& context
        )
        {
            const bool showModifier = context.hasModifier && position >= 0 &&
                position <= static_cast<int>(source.size());
            const bool showIndoorSpeed = context.indoorCombatSpeed != 1.0f &&
                IsValidMultiplier(context.indoorCombatSpeed);

            if (storage || !IsValidStatTooltip(source) || (!showModifier && !showIndoorSpeed))
                return false;

            // A second setup on an already built temporary view must pass it
            // through unchanged, including its original total and row order.
            for (uint32_t i = 0; i < source.size(); ++i)
            {
                if (!IsMarkedEseRow(source[i])) continue;
                const TooltipLanguage lang = GetTooltipLanguage();
                std::string modifier = GetEquipmentModifierLabel(lang);
                std::string indoor = std::string(IndoorCombatSpeedLabel(lang)) + ":";
                EseOptions::HideSuffix(modifier);
                EseOptions::HideSuffix(indoor);
                if (source[i].s1 == modifier || source[i].s1 == indoor) return false;
            }

            allocated = source.size() + (showModifier ? 1 : 0) + (showIndoorSpeed ? 1 : 0);
            storage = static_cast<StringPair*>(::operator new(sizeof(StringPair) * allocated));

            const TooltipLanguage language = GetTooltipLanguage();
            const EsePalette::Colors ink(false);
            std::string modifierLabel = GetEquipmentModifierLabel(language);
            const std::string modifierValue = showModifier
                ? FormatEquipmentModifier(context.multiplier, context.addition, ink, context.hungerRate)
                : std::string();
            std::string indoorLabel = std::string(IndoorCombatSpeedLabel(language)) + ":";
            const bool hidden = !EseOptions::ShowLabel();
            if (hidden)
            {
                EseOptions::HideSuffix(modifierLabel);
                EseOptions::HideSuffix(indoorLabel);
            }
            const std::string indoorValue = showIndoorSpeed
                ? FormatEquipmentModifier(context.indoorCombatSpeed, 0.0f, ink)
                : std::string();
            const uint32_t indoorPosition = (std::min)(static_cast<uint32_t>(2), source.size());

            for (uint32_t i = 0; i <= source.size(); ++i)
            {
                if (showIndoorSpeed && i == indoorPosition)
                {
                    Append(indoorLabel, indoorValue, 0.0f);
                    if (hidden) MarkEseTooltipRow(storage[constructed - 1]);
                }

                if (showModifier && i == static_cast<uint32_t>(position))
                {
                    Append(modifierLabel, modifierValue, 0.0f);
                    if (hidden) MarkEseTooltipRow(storage[constructed - 1]);
                }

                if (i == source.size())
                    break;

                const StringPair& row = source[i];
                if (showModifier && context.hasHudTotal && i == static_cast<uint32_t>(position))
                {
                    char total[24];
                    sprintf_s(total, sizeof(total), "%d", context.hudTotal);
                    Append(row.s1, total, row.val1);
                }
                else
                {
                    Append(row.s1, row.s2, row.val1);
                }
            }

            view.stuff = storage;
            view.count = constructed;
            view.maxSize = allocated;

            return constructed == allocated;
        }

        const lektor<StringPair>& GetView() const
        {
            return view;
        }

    private:
        void Append(
            const std::string& left,
            const std::string& right,
            float value
        )
        {
            StringPair* row =
                ::new (
                    static_cast<void*>(
                        storage + constructed
                    )
                ) StringPair(left, right);

            row->val1 = value;
            ++constructed;
        }

        StringPair* storage;
        uint32_t constructed;
        uint32_t allocated;

        lektor<StringPair> view;

        TemporaryStatTooltip(
            const TemporaryStatTooltip&
        );

        TemporaryStatTooltip& operator=(
            const TemporaryStatTooltip&
        );
    };

    bool StatPenalties_Hook(
        CharStats* self,
        const std::string& statName,
        StatsEnumerated stat,
        lektor<StringPair>& lines
    )
    {
        ClearPendingStatTooltip();

        const bool result =
            StatPenalties_Original(
                self,
                statName,
                stat,
                lines
            );

        CaptureStatTooltip(self, stat, lines, stat == STAT_DODGE);

        return result;
    }

    void StealthTooltip_Hook(
        CharStats* self,
        lektor<StringPair>* lines
    )
    {
        ClearPendingStatTooltip();

        StealthTooltip_Original(self, lines);

        if (lines)
        {
            CaptureStatTooltip(
                self,
                STAT_STEALTH,
                *lines
            );
        }
    }

    typedef void (*HungerTooltipFn)(CharStats*, lektor<StringPair>*);
    HungerTooltipFn HungerTooltip_Original = NULL;

    void HungerTooltip_Hook(CharStats* self, lektor<StringPair>* lines)
    {
        ClearPendingStatTooltip();
        HungerTooltip_Original(self, lines);
        if (!lines || InterlockedCompareExchange(&hungerRateEnabled, 0, 0) == 0)
            return;

        // バニラの空腹速度内訳を受け取り、同じHUDツールチップへ装備倍率を1行追加する。
        CaptureStatTooltip(self, STAT_NONE, *lines, true, NULL, true);
    }

    void CaptureMainHudStatTooltip(DataPanelLine*, const lektor<StringPair>&);

    void PanelStatTooltip_Hook(
        DataPanelLine* self,
        const lektor<StringPair>& lines,
        bool updateable
    )
    {
        CaptureMainHudStatTooltip(self, lines);
        const StatTooltipContext context =
            pendingStatTooltip;

        ClearPendingStatTooltip();

        bool matched = false;

        if (IsStatTooltipEnabled() &&
            !activeStatTooltip)
        {
            try
            {
                matched =
                    MatchesStatTooltip(context, lines);
            }
            catch (...)
            {
                matched = false;
            }
        }

        ScopedStatTooltipContext scope(
            matched ? &context : NULL
        );

        PanelStatTooltip_Original(
            self,
            lines,
            updateable
        );
    }

    void StatTooltipSetup_Hook(
        ToolTip* self,
        MyGUI::Widget* widget,
        const lektor<StringPair>& lines
    )
    {
        TemporaryStatTooltip temporary;

        const StatTooltipContext* context = activeStatTooltip;
        StatTooltipContext directContext = {0};
        if (!context && pendingStatTooltip.hungerRate)
        {
            // ゲージがパネルの中継を経由せず、直接 setup を呼ぶ場合も拾う。
            directContext = pendingStatTooltip;
            ClearPendingStatTooltip();
            context = &directContext;
        }

        bool built = false;
        int position = -1;

        if (IsStatTooltipEnabled() && context)
        {
            try
            {
                if (MatchesStatTooltip(*context, lines))
                {
                    position =
                        FindStatTooltipInsertPosition(
                            lines, static_cast<StatsEnumerated>(context->stat), context->allowAppend
                        );

                    if (context->hungerRate && position > static_cast<int>(context->count))
                        position = static_cast<int>(context->count);

                    built = temporary.Build(lines, position, *context);
                }
            }
            catch (...)
            {
                built = false;
            }
        }

        if (built)
        {
            const LONG count =
                InterlockedIncrement(
                    context->hungerRate ? &hungerTooltipLogCount : &statTooltipLogCounts[context->stat]
                );

            if (count <= 8 || count % 2000 == 0)
            {
                char message[256];

                _snprintf_s(
                    message,
                    sizeof(message),
                    _TRUNCATE,
                    "[ESE] %s stat=%d multiplier=%.4f position=%d rows=%u->%u count=%ld bonus=%.4f hudTotalWritten=%d shownTotal=%d indoorCombatSpeed=%.4f",
                    context->hungerRate ? "HUNGER_TOOLTIP" : "STATTOOLTIP", context->stat,
                    context->multiplier,
                    position,
                    static_cast<unsigned int>(
                        lines.size()),
                    static_cast<unsigned int>(
                        temporary.GetView().size()),
                    count,
                    context->addition,
                    context->hasHudTotal && position < static_cast<int>(lines.size()) ? 1 : 0,
                    context->hudTotal,
                    context->indoorCombatSpeed
                );

                WriteLog(message);
            }

            ScopedStatTooltipContext scope(NULL);

            StatTooltipSetup_Original(
                self,
                widget,
                temporary.GetView()
            );

            return;
        }

        StatTooltipSetup_Original(
            self,
            widget,
            lines
        );
    }

    void InstallStatTooltipHooks()
    {
        if (sizeof(StringPair) != 0x60 ||
            sizeof(lektor<StringPair>) != 0x18)
        {
            WriteLog(
                "[ESE] Stat tooltip ABI size mismatch. DISABLED."
            );

            return;
        }

        typedef void (DataPanelLine::*PanelMember)(
            const lektor<StringPair>&,
            bool
        );

        typedef void (ToolTip::*SetupMember)(
            MyGUI::Widget*,
            const lektor<StringPair>&
        );

        int installed = 0;

        if (InstallHook(
            "Stat penalties tooltip",
            KenshiLib::GetRealAddress(
                &CharStats::getStatPenaltiesForGUI),
            reinterpret_cast<void*>(
                &StatPenalties_Hook),
            &StatPenalties_Original))
        {
            ++installed;
        }

        if (InstallHook(
            "Stealth stat tooltip",
            KenshiLib::GetRealAddress(
                &CharStats::getStealthTooltip),
            reinterpret_cast<void*>(
                &StealthTooltip_Hook),
            &StealthTooltip_Original))
        {
            ++installed;
        }

        if (InstallHook(
            "Panel stat tooltip",
            KenshiLib::GetRealAddress(
                static_cast<PanelMember>(
                    &DataPanelLine::_NV_setToolTipMainBar)),
            reinterpret_cast<void*>(
                &PanelStatTooltip_Hook),
            &PanelStatTooltip_Original))
        {
            ++installed;
        }

        if (InstallHook(
            "Stat tooltip setup",
            KenshiLib::GetRealAddress(
                static_cast<SetupMember>(
                    &ToolTip::setup)),
            reinterpret_cast<void*>(
                &StatTooltipSetup_Hook),
            &StatTooltipSetup_Original))
        {
            ++installed;
        }

        char message[128];

        sprintf_s(
            message,
            sizeof(message),
            "[ESE] Stat tooltip hooks installed: %d/4",
            installed
        );

        WriteLog(message);

        if (installed == 4 && IsEnabled())
        {
            InterlockedExchange(
                &statTooltipEnabled, 1);

            WriteLog(
                "[ESE] Character stat tooltips ENABLED."
            );
            if (InterlockedCompareExchange(&hungerRateEnabled, 0, 0) != 0)
            {
                InstallHook("Hunger rate tooltip",
                    KenshiLib::GetRealAddress(&CharStats::printExertionHungerMultTooltip),
                    reinterpret_cast<void*>(&HungerTooltip_Hook), &HungerTooltip_Original);
            }
        }
        else
        {
            WriteLog(
                "[ESE] Character stat tooltips DISABLED."
            );
        }
    }

    typedef float (*HealthFn)(
        const MedicalSystem*, StatsEnumerated, bool, bool, bool, bool, bool, bool);
    typedef float (*ChanceFn)(Character*, Character*, bool);
    typedef float (*EffectiveStatFn)(const CharStats*, StatsEnumerated, bool);

    HealthFn AssassinationHealth_Original = NULL;
    ChanceFn AssassinationChance_Original = NULL;
    EffectiveStatFn AssassinationStat_Original = NULL;
    volatile LONG assassinationEnabled = 0;
    volatile LONG assassinationLogCount = 0;
    volatile LONG lockpickingLogCount = 0;
    volatile LONG scienceLogCount = 0;
    volatile LONG labouringLogCount = 0;
    volatile LONG configuredStatLogCounts[configuredStatCount] = {};

    struct AssassinationContext
    {
        const MedicalSystem* actor;
        float multiplier;
    };

    __declspec(thread) AssassinationContext assassinationContext = {NULL, 1.0f};

    class AssassinationScope
    {
        AssassinationContext previous;

    public:
        AssassinationScope(const MedicalSystem* actor, float multiplier)
            : previous(assassinationContext)
        {
            assassinationContext.actor = actor;
            assassinationContext.multiplier = multiplier;
        }

        ~AssassinationScope()
        {
            assassinationContext = previous;
        }
    };

    float AssassinationHealth_Hook(const MedicalSystem* self, StatsEnumerated stat,
        bool hunger, bool wounds, bool darkness, bool robotParts, bool weather, bool gear)
    {
        float original = AssassinationHealth_Original(
            self, stat, hunger, wounds, darkness, robotParts, weather, gear);
        // Share the existing hook. Never change world lighting or the stealth skill.
        static __declspec(thread) bool comparing = false;
        if (darkness && !comparing && !inspecting && self && self->stats &&
            stat > STAT_NONE && stat < STAT_END && stat != STAT_STEALTH &&
            IsEnabled() && _finite(original))
        {
            float reduction = 0.0f;
            {
                SharedLock guard(&cacheLock);
                ModifierCache::const_iterator it = cache.find(self->stats);
                if (it != cache.end()) reduction = it->second.darknessReduction;
            }
            if (reduction > 0.0f)
            {
                comparing = true;
                const float off = AssassinationHealth_Original(
                    self, stat, hunger, wounds, false, robotParts, weather, gear);
                const float before = original;
                if (_finite(off) && off > before)
                    original = reduction >= 1.0f ? off : before + (off - before) * reduction;
                if (self->me && self->me->isPlayerCharacter())
                {
                    static __declspec(thread) DWORD last[STAT_END][2] = {};
                    DWORD& stamp = last[stat][gear ? 1 : 0];
                    const DWORD now = GetTickCount();
                    if (!stamp || now - stamp >= 3000)
                    {
                        stamp = now;
                        char line[320];
                        sprintf_s(line, sizeof(line),
                            "[ESE] DARKNESS_REDUCTION stats=%p stat=%d gear=%d reduction=%.5f"
                            " native=%.7f off=%.7f used=%.7f",
                            static_cast<const void*>(self->stats), static_cast<int>(stat),
                            static_cast<int>(gear), reduction, before, off, original);
                        WriteLog(line);
                    }
                }
                comparing = false;
            }
        }
        if (stat != STAT_ASSASSINATION || !gear ||
            !assassinationContext.actor || self != assassinationContext.actor)
            return original;

        return ApplyMultiplier("Assassination", NULL, original,
            assassinationContext.multiplier, &assassinationLogCount);
    }

    float AssassinationChance_Hook(Character* self, Character* victim, bool factors)
    {
        const CharStats* stats = NULL;
        if (InterlockedCompareExchange(&assassinationEnabled, 0, 0) != 0 &&
            self && self != victim)
        {
            stats = self->getStats();
        }

        AssassinationScope scope(stats ? stats->medical : NULL,
            stats ? GetModifiers(stats).assassination : 1.0f);
        return AssassinationChance_Original(self, victim, factors);
    }

    float ReadESEEffectiveStat(const CharStats* self, StatsEnumerated stat, bool unmodified)
    {
        // 能力一覧などが unmodified を指定した場合は、ゲームが返した値にESE補正を加えず返す。
        const float original = AssassinationStat_Original(self, stat, unmodified);
        if (!unmodified)
        {
            for (size_t i = 0; i < configuredStatCount; ++i)
            {
                if (stat == configuredStats[i].stat)
                {
                    const Modifiers modifiers = GetModifiers(self);
                    const float multiplier = modifiers.configured[i];
                    const float bonus = modifiers.flatBonus[stat];
                    // 補正込みの読み出しでは、対象ステータスの倍率と固定値を適用した値をゲーム側へ返す。
                    const float result = ApplyMultiplier(configuredStats[i].logName,
                        self, original, multiplier, &configuredStatLogCounts[i], bonus);
                    if (stat == STAT_ENGINEERING)
                    {
                        char message[256];
                        sprintf_s(message, sizeof(message),
                            "[ESE] ENGINEERING_SKILL stats=%p native=%.9g mult=%.9g bonus=%.9g effective=%.9g",
                            static_cast<const void*>(self), original, multiplier, bonus, result);
                        WriteLog(message);
                    }
                    return result;
                }
            }
        }

        if (!unmodified && stat == STAT_LABOURING)
        {
            const Modifiers modifiers = GetModifiers(self);
            // 労働の補正値を、採掘などで作業者の労働スキルを参照する処理へ返す。
            return ApplyMultiplier("Labouring", self, original,
                modifiers.labouring, &labouringLogCount, modifiers.flatBonus[stat]);
        }

        if (!unmodified && stat == STAT_SCIENCE)
        {
            const Modifiers modifiers = GetModifiers(self);
            // 科学の補正値を、研究などで作業者の科学スキルを参照する処理へ返す。
            return ApplyMultiplier("Science", self, original,
                modifiers.science, &scienceLogCount, modifiers.flatBonus[stat]);
        }

        if (!unmodified && stat == STAT_LOCKPICKING && original > 0.0f)
        {
            const Modifiers modifiers = GetModifiers(self);
            // 解錠の補正値を、解錠スキルを参照するゲーム側の処理へ返す。
            return ApplyMultiplier("Lockpicking", self, original,
                modifiers.lockpicking, &lockpickingLogCount, modifiers.flatBonus[STAT_LOCKPICKING]);
        }

        if (unmodified || stat != STAT_ASSASSINATION || assassinationContext.actor ||
            InterlockedCompareExchange(&assassinationEnabled, 0, 0) == 0)
            return original;

        const float adjusted = original * GetModifiers(self).assassination;
        return _finite(adjusted) ? adjusted : original;
    }

    volatile LONG blockProbeCount = 0;
    volatile LONG impactProbeCount = 0;

    struct BlockProbe
    {
        const CharStats* stats;
        unsigned chanceReads;
        Character* attacker;
        float versus;
        float chance;
        unsigned defenceReads;
        float defence;
    };

    struct ImpactProbe
    {
        const Character* defender;
        unsigned hits;
        unsigned blocks;
    };

    template<class T>
    class ProbeScope
    {
        T*& slot;
        T* previous;
    public:
        ProbeScope(T*& target, T* value) : slot(target), previous(target)
        {
            slot = value;
        }

        ~ProbeScope() { slot = previous; }
    };

    __declspec(thread) BlockProbe* activeBlockProbe = NULL;
    __declspec(thread) ImpactProbe* activeImpactProbe = NULL;

    bool ProbePlayer(const Character* character)
    {
        return character && character->isPlayerCharacter();
    }

    void TraceBlockDefence(const CharStats* self, float value)
    {
        if (activeBlockProbe && self == activeBlockProbe->stats)
        {
            ++activeBlockProbe->defenceReads;
            activeBlockProbe->defence = value;
        }
    }

    typedef CombatTechniqueData* (*ChooseBlockProbeFn)(
        CharStats*, CutDirection, float, CutOrigination, Character*);
    ChooseBlockProbeFn ChooseBlockProbe_Original = NULL;

    CombatTechniqueData* ChooseBlockProbe_Hook(CharStats* self, CutDirection direction,
        float attack, CutOrigination from, Character* opponent)
    {
        Character* const defender = self->me;
        const LONG id = (ProbePlayer(defender) || ProbePlayer(opponent)) ?
            InterlockedIncrement(&blockProbeCount) : 0;
        const bool trace = id > 0 && id <= 300;
        BlockProbe probe = {self, 0, opponent, 0.0f, 0.0f, 0, 0.0f};
        ProbeScope<BlockProbe> scope(activeBlockProbe, trace ? &probe : NULL);
        CombatTechniqueData* const result =
            ChooseBlockProbe_Original(self, direction, attack, from, opponent);
        if (trace)
        {
            char message[384];
            sprintf_s(message, sizeof(message),
                "[ESE] BLOCK_PROBE id=%ld attacker=%p defender=%p attack=%.4f selected=%d chanceReads=%u versus=%.4f chanceRaw=%.6f defenceGetterReads=%u defenceGetterValue=%.4f",
                id, static_cast<void*>(opponent), static_cast<void*>(defender), attack,
                result ? 1 : 0, probe.chanceReads, probe.versus, probe.chance,
                probe.defenceReads, probe.defence);
            WriteLog(message);
        }
        return result;
    }

    struct BlockChanceProbeAccess : CharStats
    {
        static intptr_t Address()
        {
            return KenshiLib::GetRealAddress(&BlockChanceProbeAccess::_calculateBlockChance);
        }
    };

    typedef float (*BlockChanceProbeFn)(CharStats*, float);
    BlockChanceProbeFn BlockChanceProbe_Original = NULL;

    bool blockInputReady = false;
    volatile LONG blockInputApplyCount = 0;
    volatile LONG blockInputComparisonCount = 0;

    void CheckBlockInputLayout(intptr_t chanceAddress)
    {
        const BYTE* const module = reinterpret_cast<const BYTE*>(GetModuleHandleW(NULL));
        const intptr_t meleeDefence =
            KenshiLib::GetRealAddress(&CharStats::getMeleeDefence_melee);
        if (module &&
            chanceAddress == reinterpret_cast<intptr_t>(module + 0x885400) &&
            meleeDefence == reinterpret_cast<intptr_t>(module + 0x884080))
        {
            const BYTE difference[] = {0xF3, 0x0F, 0x5C, 0xEE};
            const BYTE defenceField[] = {0xF3, 0x0F, 0x58, 0x83, 0x24, 0x01, 0x00, 0x00};
            blockInputReady =
                memcmp(module + 0x8854F5, difference, sizeof(difference)) == 0 &&
                memcmp(module + 0x88415E, defenceField, sizeof(defenceField)) == 0;
        }
        WriteLog(blockInputReady ? "[ESE] Block input layout verified." :
            "[ESE] Block input correction disabled: unknown game code.");
    }

    void TraceAttackChance(CharStats*, float, float, float);

    float BlockChanceProbe_Hook(CharStats* self, float versus)
    {
        float usedVersus = versus;
        float nativeDefence = 0.0f;
        float effectiveDefence = 0.0f;
        if (blockInputReady && self->currentWeaponType != SKILL_UNARMED)
        {
            const Modifiers modifiers = GetModifiers(self);
            const float bonus = modifiers.flatBonus[STAT_MELEE_DEFENCE];
            if (modifiers.meleeDefence != 1.0f || bonus != 0.0f)
            {
                nativeDefence = self->getMeleeDefence_melee(true);
                if (_finite(nativeDefence))
                {
                    effectiveDefence = ApplyMultiplier("MeleeDefenceBlockInput", self,
                        nativeDefence, modifiers.meleeDefence, &blockInputApplyCount, bonus);
                    // ゲーム本来の関数は、防御値から対抗値 versus を引いて計算する。
                    const float corrected = versus - (effectiveDefence - nativeDefence);
                    if (_finite(corrected))
                        usedVersus = corrected;
                }
            }
        }

        // 防御補正を織り込んだ対抗値 usedVersus を、ゲーム本来のブロック確率計算へ渡す。
        const float chance = BlockChanceProbe_Original(self, usedVersus);
        TraceAttackChance(self, versus, usedVersus, chance);
        const bool npc = self->me && !ProbePlayer(self->me);
        if (npc && usedVersus != versus)
        {
            static volatile LONG npcBlockSamples = 0;
            LogNpcInput("BLOCK_VERSUS", self, versus, usedVersus, true, npcBlockSamples);
        }
        if (!npc && usedVersus != versus &&
            InterlockedIncrement(&blockInputComparisonCount) <= 80)
        {
            const float baseChance = BlockChanceProbe_Original(self, versus);
            char message[320];
            sprintf_s(message, sizeof(message),
                "[ESE] BLOCK_INPUT stats=%p attack=%.4f defenceBefore=%.4f defenceAfter=%.4f chanceBefore=%.6f chanceAfter=%.6f",
                static_cast<void*>(self), versus, nativeDefence, effectiveDefence, baseChance, chance);
            WriteLog(message);
        }
        if (activeBlockProbe && self == activeBlockProbe->stats)
        {
            ++activeBlockProbe->chanceReads;
            activeBlockProbe->versus = versus;
            activeBlockProbe->chance = chance;
        }
        return chance;
    }

    // Configured critical chance: one independent roll per impact; preserve native coverage RNG.
    struct CriticalTrace
    {
        LONG id;
        Character* actor;
        Character* target;
        Harpoon* projectile;
        unsigned wounds;
        int combo;
        const char* route;
        bool decided, passed;
        float chance, roll;
    };
    struct CriticalWound
    {
        const Damages* input;
        LONG id;
        unsigned index;
        unsigned reads;
        float cut, blunt, pierce, stun, resistance;
        bool bypassCoverage;
        bool crossbowShot;
        float crossbowPenetration;
        unsigned harpoonReads;
        float nativeHarpoon, usedHarpoon;
    };
    __declspec(thread) CriticalTrace* criticalTrace = NULL;
    __declspec(thread) CriticalWound* criticalWound = NULL;
    volatile LONG criticalSerial = 0;
    bool crossbowTraceEnabled = false;
    volatile LONG crossbowAPLogCount = 0;
    volatile LONG crossbowNpcLogCount = 0;

    // Wound-scope only: never edit the armour item or its shared GameData.
    float AdjustCrossbowHarpoon(const Damages* damages, float native)
    {
        CriticalWound* const scope = criticalWound;
        if (!scope || scope->input != damages || !scope->crossbowShot || !_finite(native))
            return native;
        const float result = native * (1.0f - scope->crossbowPenetration);
        const float used = _finite(result) ? result : native;
        if (crossbowTraceEnabled)
        {
            ++scope->harpoonReads;
            scope->nativeHarpoon = native;
            scope->usedHarpoon = used;
        }
        return used;
    }
    bool criticalCoverageReady = false;
    bool criticalTraceEnabled = false;
    volatile LONG criticalRandomCounter = 0;
    unsigned long criticalRandomSeed = 0;
    float CriticalRoll()
    {
        unsigned long x = static_cast<unsigned long>(InterlockedIncrement(&criticalRandomCounter)) + criticalRandomSeed;
        x ^= x >> 16; x *= 0x7feb352dUL;
        x ^= x >> 15; x *= 0x846ca68bUL;
        x ^= x >> 16;
        return static_cast<float>(x >> 8) / 16777216.0f;
    }

    const char* CriticalItemId(const Item* item)
    {
        return item && item->data ? item->data->stringID.c_str() : "-";
    }
    void CriticalSummary(const CriticalTrace& t)
    {
        if (!criticalTraceEnabled || !t.id) return;
        char line[300];
        sprintf_s(line, sizeof(line),
            "[ESE] CRIT_IMPACT id=%ld route=%s actor=%p target=%p combo=%d wounds=%u",
            t.id, t.route, static_cast<void*>(t.actor), static_cast<void*>(t.target), t.combo, t.wounds);
        WriteLog(line);
    }

    typedef void (*CriticalShootFn)(GunClass*, Character*, RootObject*, StatsEnumerated, const Ogre::Vector3&);
    typedef bool (*CriticalShotFn)(Character*, Character*, Harpoon*, bool);
    typedef GameData* (*CriticalWoundFn)(MedicalSystem*, bool, CutDirection, Damages&, int&,
        RootObject*, AttackDirection::Enum&, Harpoon*);
    CriticalShootFn criticalShootOriginal = NULL;
    CriticalShotFn criticalShotOriginal = NULL;
    CriticalWoundFn criticalWoundOriginal = NULL;

    void CriticalShootHook(GunClass* gun, Character* actor, RootObject* target,
        StatsEnumerated stat, const Ogre::Vector3& aim)
    {
        if (ProbePlayer(actor))
        {
            const CharStats* stats = actor->getStats();
            const Item* held = stats ? stats->weapon.getItem() : NULL;
            Crossbow* ranged = actor->getRangedWeapon();
            char line[512];
            sprintf_s(line, sizeof(line),
                "[ESE] CRIT_FIRE actor=%p target=%p stat=%d gun=%p match=%d held=%.100s ranged=%.100s",
                static_cast<void*>(actor), static_cast<void*>(target), static_cast<int>(stat),
                static_cast<void*>(gun), (ranged && ranged->gunClass == gun) ? 1 : 0,
                CriticalItemId(held), CriticalItemId(ranged));
            WriteLog(line);
        }
        criticalShootOriginal(gun, actor, target, stat, aim);
    }
    bool CriticalShotHook(Character* target, Character* actor, Harpoon* projectile, bool intentional)
    {
        CriticalTrace t = { actor && target ? InterlockedIncrement(&criticalSerial) : 0,
            actor, target, projectile, 0, -1, "shot", false, false, 0.0f, -1.0f };
        ProbeScope<CriticalTrace> scope(criticalTrace, &t);
        const bool result = criticalShotOriginal(target, actor, projectile, intentional);
        CriticalSummary(t);
        return result;
    }
    GameData* CriticalWoundHook(MedicalSystem* self, bool low, CutDirection area, Damages& d,
        int& material, RootObject* source, AttackDirection::Enum& direction, Harpoon* projectile)
    {
        CriticalTrace* t = criticalTrace;
        if (!t || !t->id || !t->target || &t->target->medical != self)
        {
            ProbeScope<CriticalWound> empty(criticalWound, NULL);
            return criticalWoundOriginal(self, low, area, d, material, source, direction, projectile);
        }
        const unsigned index = ++t->wounds;
        const float cut = d.cut, blunt = d.blunt, pierce = d.pierce, ap = d.armourPenetration;
        const CharStats* stats = t->actor ? t->actor->getStats() : NULL;
        const Item* held = stats ? stats->weapon.getItem() : NULL;
        const Item* ranged = projectile && t->actor ? t->actor->getRangedWeapon() : NULL;
        char line[768];
        if (criticalTraceEnabled)
        {
            sprintf_s(line, sizeof(line),
                "[ESE] CRIT_IN id=%ld n=%u route=%s actor=%p target=%p sourceMatch=%d projectile=%p"
                " projectileMatch=%d held=%.100s ranged=%.100s armour=%u ap=%.5f cut=%.4f blunt=%.4f pierce=%.4f",
                t->id, index, t->route, static_cast<void*>(t->actor), static_cast<void*>(t->target),
                source == static_cast<RootObject*>(t->actor) ? 1 : 0, static_cast<void*>(projectile),
                projectile == t->projectile ? 1 : 0, CriticalItemId(held), CriticalItemId(ranged),
                static_cast<unsigned>(self->armourList.size()), ap, cut, blunt, pierce);
            WriteLog(line);
        }
        const bool eligible = IsEnabled() && t->actor && source == static_cast<RootObject*>(t->actor) &&
            projectile == t->projectile && criticalCoverageReady;
        const bool unarmed = stats && stats->currentWeaponType == SKILL_UNARMED;
        const bool melee = eligible && !projectile && stats &&
            (unarmed || (held && held->data && held->data->type == WEAPON)) &&
            (cut > 0 || blunt > 0 || pierce > 0 || d.extraStun > 0);
        const bool shot = eligible && projectile && ranged && ranged->data && ranged->data->type == CROSSBOW && pierce > 0;
        if (!t->decided && (melee || shot))
        {
            t->decided = true;
            const Item* attackItem = melee ? (unarmed ? NULL : held) : ranged;
            const float weaponChance = ReadCriticalChance(attackItem ? attackItem->data : NULL);
            const float equipmentChance = GetModifiers(stats).criticalEquipmentChance;
            t->chance = weaponChance + equipmentChance;
            if (t->chance > 1.0f) t->chance = 1.0f;
            if (t->chance > 0.0f && t->chance < 1.0f) t->roll = CriticalRoll();
            t->passed = t->chance >= 1.0f || (t->chance > 0.0f && t->roll < t->chance);
            if (criticalTraceEnabled)
            {
                sprintf_s(line, sizeof(line),
                    "[ESE] CRIT_ROLL id=%ld route=%s item=%.100s chance=%.6f roll=%.6f passed=%d weaponChance=%.6f equipmentChance=%.6f unarmed=%d",
                    t->id, t->route, CriticalItemId(attackItem), t->chance, t->roll, t->passed ? 1 : 0,
                    weaponChance, equipmentChance, (melee && unarmed) ? 1 : 0);
                WriteLog(line);
            }
        }
        const bool forceMelee = melee && t->passed;
        const bool forceShot = shot && t->passed;
        const float stunBefore = d.extraStun;
        // Qualify a personal crossbow shot separately from the existing critical chance logic.
        // The shooter/weapon is resolved at impact, just as in the critical hit implementation.
        const bool crossbow = crossbowShotReady && eligible && projectile && ranged &&
            ranged->data && ranged->data->type == CROSSBOW && pierce > 0.0f &&
            stats && stats->currentWeaponType != SKILL_TURRET && t->actor->isUsingTurret.isNull();
        // Race damage is already handled by vanilla. Do not scale incoming damage.
        const float configuredAP = crossbow ? ReadCrossbowArmourPenetration(ranged->data) : 0.0f;
        const float usedAP = forceShot ? 1.0f : (crossbowHarpoonReady ? configuredAP : 0.0f);
        if (forceMelee) d.armourPenetration = 1.0f;
        if (criticalTraceEnabled)
        {
            sprintf_s(line, sizeof(line),
                "[ESE] CRIT_FORCE id=%ld n=%u melee=%d shot=%d apBefore=%.5f apUsed=%.5f stunBefore=%.4f",
                t->id, index, forceMelee ? 1 : 0, forceShot ? 1 : 0, ap, d.armourPenetration, stunBefore);
            WriteLog(line);
        }
        CriticalWound sample = { &d, t->id, index, 0, 0, 0, 0, 0, 0, (forceMelee || forceShot),
            crossbow, usedAP, 0, 0.0f, 0.0f };
        ProbeScope<CriticalWound> scope(criticalWound, &sample);
        GameData* part = criticalWoundOriginal(self, low, area, d, material, source, direction, projectile);
        if (forceMelee) d.armourPenetration = ap;
        if (crossbowTraceEnabled && crossbow && ((ProbePlayer(t->actor) || ProbePlayer(t->target)) ?
            InterlockedIncrement(&crossbowAPLogCount) <= 500 :
            (configuredAP != 0.0f &&
             InterlockedIncrement(&crossbowNpcLogCount) <= 100)))
        {
            sprintf_s(line, sizeof(line),
                "[ESE] CROSSBOW_AP id=%ld n=%u actor=%p target=%p item=%.100s"
                " apConfigured=%.6f apUsed=%.6f critical=%d"
                " pierceIn=%.6f harpoonReads=%u harpoonNative=%.6f harpoonUsed=%.6f"
                " toughReads=%u preToughPierce=%.6f preToughStun=%.6f exitPierce=%.6f exitStun=%.6f",
                t->id, index, static_cast<void*>(t->actor), static_cast<void*>(t->target),
                CriticalItemId(ranged), configuredAP, usedAP, forceShot ? 1 : 0,
                pierce, sample.harpoonReads, sample.nativeHarpoon, sample.usedHarpoon,
                sample.reads, sample.pierce, sample.stun, d.pierce, d.extraStun);
            WriteLog(line);
        }
        if (criticalTraceEnabled)
        {
            sprintf_s(line, sizeof(line),
                "[ESE] CRIT_OUT id=%ld n=%u route=%s part=%p reads=%u preToughCut=%.4f preToughBlunt=%.4f"
                " preToughPierce=%.4f preToughStun=%.4f toughnessResist=%.4f"
                " exitCut=%.4f exitBlunt=%.4f exitPierce=%.4f exitStun=%.4f",
                t->id, index, t->route, static_cast<void*>(part), sample.reads, sample.cut, sample.blunt,
                sample.pierce, sample.stun, sample.resistance, d.cut, d.blunt, d.pierce, d.extraStun);
            WriteLog(line);
        }
        return part;
    }
    typedef bool (*CriticalCoverageFn)(Armour*, GameData*);
    CriticalCoverageFn criticalCoverageOriginal = NULL;
    bool CriticalCoverageHook(Armour* armour, GameData* body)
    {
        const bool flesh = criticalCoverageOriginal(armour, body);
        const bool used = flesh || (criticalWound && criticalWound->bypassCoverage);
        if (criticalTraceEnabled && criticalWound && armour)
        {
            char line[420];
            sprintf_s(line, sizeof(line),
                "[ESE] CRIT_LAYER id=%ld n=%u item=%.100s flesh=%d usedFlesh=%d cut=%.4f blunt=%.4f harpoon=%.4f toStun=%.4f",
                criticalWound->id, criticalWound->index, CriticalItemId(armour), flesh ? 1 : 0, used ? 1 : 0,
                armour->cutResistance, armour->bluntResistance, armour->pierceResistance, armour->cutToStun);
            WriteLog(line);
        }
        return used;
    }
    void InstallCriticalTrace()
    {
        criticalRandomSeed = GetTickCount() ^ GetCurrentProcessId();
        // Read once at startup. Diagnostic output is opt-in for public builds.
        char traceSetting[2] = { 0, 0 };
        criticalTraceEnabled =
            GetEnvironmentVariableA("ESE_CRITICAL_TRACE", traceSetting, sizeof(traceSetting)) == 1 &&
            traceSetting[0] == '1';
        WriteLog(criticalTraceEnabled
            ? "[ESE] Critical hit detailed trace ENABLED."
            : "[ESE] Critical hit detailed trace DISABLED.");
        criticalCoverageReady = InstallHook("Critical coverage trace", KenshiLib::GetRealAddress(&Armour::didIHitFlesh),
            reinterpret_cast<void*>(&CriticalCoverageHook), &criticalCoverageOriginal);
        const bool woundReady = InstallHook("Critical wound trace", KenshiLib::GetRealAddress(&MedicalSystem::addWound),
            reinterpret_cast<void*>(&CriticalWoundHook), &criticalWoundOriginal);
        const bool shotReady = InstallHook("Critical shot trace", KenshiLib::GetRealAddress(&Character::iShotYou),
            reinterpret_cast<void*>(&CriticalShotHook), &criticalShotOriginal);
        crossbowShotReady = woundReady && shotReady && criticalCoverageReady;
        WriteLog(crossbowShotReady && crossbowHarpoonReady
            ? "[ESE] Crossbow armour penetration ENABLED."
            : "[ESE] Crossbow armour penetration DISABLED.");
        if (criticalTraceEnabled)
            InstallHook("Critical fire trace", KenshiLib::GetRealAddress(&GunClass::shoot),
                reinterpret_cast<void*>(&CriticalShootHook), &criticalShootOriginal);
    }

    typedef HitMaterialType (*ImpactProbeFn)(
        Character*, CutDirection, Damages&, Character*, CombatTechniqueData*, int);
    ImpactProbeFn ImpactProbe_Original = NULL;

    HitMaterialType ImpactProbe_Hook(Character* self, CutDirection direction,
        Damages& damage, Character* attacker, CombatTechniqueData* attack, int combo)
    {
        const LONG id = (ProbePlayer(self) || ProbePlayer(attacker)) ?
            InterlockedIncrement(&impactProbeCount) : 0;
        const bool trace = id > 0 && id <= 300;
        ImpactProbe probe = {self, 0, 0};
        ProbeScope<ImpactProbe> scope(activeImpactProbe, trace ? &probe : NULL);
        CriticalTrace t = { attacker && self ? InterlockedIncrement(&criticalSerial) : 0,
            attacker, self, NULL, 0, combo, "melee", false, false, 0.0f, -1.0f };
        ProbeScope<CriticalTrace> criticalScope(criticalTrace, &t);
        const HitMaterialType material =
            ImpactProbe_Original(self, direction, damage, attacker, attack, combo);
        CriticalSummary(t);
        if (trace)
        {
            char message[256];
            sprintf_s(message, sizeof(message),
                "[ESE] IMPACT_PROBE id=%ld attacker=%p defender=%p combo=%d hitCalls=%u blockCalls=%u material=%d",
                id, static_cast<void*>(attacker), static_cast<void*>(self),
                combo, probe.hits, probe.blocks, static_cast<int>(material));
            WriteLog(message);
        }
        return material;
    }

    typedef void (*HitProbeFn)(CombatClass*, CutDirection, const Damages&, RootObject*, bool);
    typedef void (*BlockedProbeFn)(CombatClass*, CutDirection, const Damages&, RootObject*);
    HitProbeFn HitProbe_Original = NULL;
    BlockedProbeFn BlockedProbe_Original = NULL;

    struct CombatProbeAccess : CombatClass
    {
        static Character* Defender(const CombatClass* combat)
        {
            return combat->*(&CombatProbeAccess::me);
        }
    };

    void HitProbe_Hook(CombatClass* self, CutDirection direction,
        const Damages& damage, RootObject* attacker, bool stumble)
    {
        if (activeImpactProbe && CombatProbeAccess::Defender(self) == activeImpactProbe->defender)
            ++activeImpactProbe->hits;
        HitProbe_Original(self, direction, damage, attacker, stumble);
    }

    void BlockedProbe_Hook(CombatClass* self, CutDirection direction,
        const Damages& damage, RootObject* attacker)
    {
        if (activeImpactProbe && CombatProbeAccess::Defender(self) == activeImpactProbe->defender)
            ++activeImpactProbe->blocks;
        BlockedProbe_Original(self, direction, damage, attacker);
    }

    struct WorkProbe
    {
        const CharStats* worker;
        const void* building;
        float input;
        unsigned reads;
        int kind;
    };

    __declspec(thread) WorkProbe* activeWorkProbe = NULL;
    __declspec(thread) DWORD workProbeTick[5] = {};
    __declspec(thread) DWORD researchProbeTick = 0;

    template<class BuildingType, int Kind>
    struct WorkProbeHook
    {
        typedef void (*Function)(BuildingType*, Character*, float);
        static Function original;

        static void Run(BuildingType* self, Character* worker, float amount)
        {
            DWORD& lastSample = workProbeTick[Kind];
            const DWORD now = GetTickCount();
            const bool sample = (lastSample == 0 || now - lastSample >= 1000) &&
                ProbePlayer(worker);
            WorkProbe work = {sample ? worker->getStats() : NULL, self, amount, 0, Kind};
            if (sample)
                lastSample = now;
            ProbeScope<WorkProbe> scope(activeWorkProbe, sample ? &work : NULL);
            original(self, worker, amount);

            if (sample && work.reads == 0)
            {
                char message[192];
                sprintf_s(message, sizeof(message),
                    "[ESE] WORK_PROBE kind=%d building=%p workerStats=%p input=%.6f statReads=0",
                    Kind, static_cast<void*>(self), static_cast<const void*>(work.worker), amount);
                WriteLog(message);
            }
        }
    };

    template<class BuildingType, int Kind>
    typename WorkProbeHook<BuildingType, Kind>::Function
        WorkProbeHook<BuildingType, Kind>::original = NULL;

    typedef WorkProbeHook<ResearchBuilding, 1> ResearchWorkProbe;
    typedef WorkProbeHook<ProductionBuilding, 2> ProductionWorkProbe;
    typedef WorkProbeHook<CraftingBuilding, 3> CraftWorkProbe;
    typedef WorkProbeHook<FarmBuilding, 4> FarmWorkProbe;

    typedef void (*ResearchProgressProbeFn)(Research*, float);
    ResearchProgressProbeFn ResearchProgressProbe_Original = NULL;

    void ResearchProgressProbe_Hook(Research* self, float amount)
    {
        const DWORD now = GetTickCount();
        if (amount <= 0.0f || (researchProbeTick && now - researchProbeTick < 1000))
        {
            ResearchProgressProbe_Original(self, amount);
            return;
        }

        researchProbeTick = now;
        const auto& queue = self->getResearchQueue();
        const GameData* const project = queue.empty() ? NULL : queue.front().data;
        const float before = project ? queue.front().progress : 0.0f;
        ResearchProgressProbe_Original(self, amount);
        const bool sameProject = project && !queue.empty() && queue.front().data == project;
        const float delta = sameProject ? queue.front().progress - before : 0.0f;

        char message[192];
        sprintf_s(message, sizeof(message),
            "[ESE] RESEARCH_PROGRESS amount=%.8f sameProject=%d queueHeadDelta=%.8f",
            amount, sameProject ? 1 : 0, delta);
        WriteLog(message);
    }

    volatile LONG athleticsTooltipLogCount = 0;

    float ApplyAthleticsDisplay(const CharStats* stats, float base,
        const char* logName, volatile LONG* logCount)
    {
        const Modifiers mods = GetModifiers(stats);
        for (size_t i = 0; i < configuredStatCount; ++i)
        {
            if (configuredStats[i].stat == STAT_ATHLETICS)
            {
                return ApplyMultiplier(logName, stats, base, mods.configured[i],
                    logCount, mods.flatBonus[STAT_ATHLETICS]);
            }
        }
        return base;
    }

    typedef void (*AthleticsTooltipFn)(CharStats*, lektor<StringPair>*);
    AthleticsTooltipFn AthleticsTooltip_Original = NULL;

    void UpdateAthleticsTooltipSkill(CharStats* self, lektor<StringPair>& lines)
    {
        // 対象のゲーム版では、先頭行に _athletics を整数化して表示する。
        const double base = self->_athletics;
        if (!_finite(base) || base < 0.0 || base > INT_MAX)
            return;

        const int shownBase = static_cast<int>(base);
        char originalText[24];
        sprintf_s(originalText, sizeof(originalText), "%d", shownBase);
        StringPair& first = lines.stuff[0];
        const std::string shownText = StripTooltipColour(first.s2);
        const size_t firstChar = shownText.find_first_not_of(" \t");
        const size_t lastChar = shownText.find_last_not_of(" \t");
        if (firstChar == std::string::npos ||
            shownText.substr(firstChar, lastChar - firstChar + 1) != originalText)
            return;

        const double adjusted = ApplyAthleticsDisplay(self, self->_athletics,
            "AthleticsTooltip", &athleticsTooltipLogCount);
        if (!_finite(adjusted) || adjusted < 0.0 || adjusted > INT_MAX)
            return;

        const int shownEffective = static_cast<int>(adjusted);
        if (shownEffective != shownBase)
        {
            // 運動能力の詳細表示に、元の値と補正後の値を渡して装備による差分を表示する。
            first.s2 = self->formatWholeStatStringWithBonuses(shownBase, shownEffective);
        }
    }

    void AthleticsTooltip_Hook(CharStats* self, lektor<StringPair>* lines)
    {
        AthleticsTooltip_Original(self, lines);
        if (!self || !lines || !IsValidStatTooltip(*lines))
            return;

        UpdateAthleticsTooltipSkill(self, *lines);
        CaptureStatTooltip(self, STAT_ATHLETICS, *lines, true);
    }

    void InstallAthleticsDisplayHooks()
    {
        const BYTE* const module = reinterpret_cast<const BYTE*>(GetModuleHandleW(NULL));
        if (!module)
            return;

        const intptr_t tooltip = KenshiLib::GetRealAddress(&CharStats::getAthleticsTooltip);
        const BYTE originalRead[] = {0xF3, 0x0F, 0x2C, 0x81, 0x94, 0x00, 0x00, 0x00};
        // 詳細ツールチップが _athletics を読み、先頭行を整数で組み立てる版だけで表示を差し替える。
        // 命令が違う場合は詳細表示フックだけをスキップする。走行速度のフックは別経路。
        if (tooltip == reinterpret_cast<intptr_t>(module + 0x88D8B0) &&
            memcmp(module + 0x88D900, originalRead, sizeof(originalRead)) == 0)
        {
            InstallHook("Athletics tooltip display", tooltip,
                reinterpret_cast<void*>(&AthleticsTooltip_Hook), &AthleticsTooltip_Original);
        }
        else
            WriteLog("[ESE] Athletics tooltip display skipped: unknown game code.");
    }

    float AssassinationStat_Hook(const CharStats* self, StatsEnumerated stat, bool unmodified)
    {
        const float value = ReadESEEffectiveStat(self, stat, unmodified);
        WorkProbe* const work = activeWorkProbe;
        if (work && work->worker == self && !unmodified && work->reads++ < 8)
        {
            char message[224];
            sprintf_s(message, sizeof(message),
                "[ESE] WORK_STAT kind=%d building=%p workerStats=%p stat=%d input=%.6f value=%.4f",
                work->kind, work->building, static_cast<const void*>(self),
                static_cast<int>(stat), work->input, value);
            WriteLog(message);
        }
        return value;
    }

    void InstallDecisionAndWorkProbes()
    {
        InstallHook("Block selection probe", KenshiLib::GetRealAddress(&CharStats::chooseBlock),
            reinterpret_cast<void*>(&ChooseBlockProbe_Hook), &ChooseBlockProbe_Original);
        const intptr_t blockChanceAddress = BlockChanceProbeAccess::Address();
        CheckBlockInputLayout(blockChanceAddress);
        InstallHook("Block chance probe", blockChanceAddress,
            reinterpret_cast<void*>(&BlockChanceProbe_Hook), &BlockChanceProbe_Original);
        InstallHook("Melee impact probe", KenshiLib::GetRealAddress(&Character::_NV_hitByMeleeAttack),
            reinterpret_cast<void*>(&ImpactProbe_Hook), &ImpactProbe_Original);
        InstallHook("Melee hit probe", KenshiLib::GetRealAddress(&CombatClass::_getHit),
            reinterpret_cast<void*>(&HitProbe_Hook), &HitProbe_Original);
        InstallHook("Melee block probe", KenshiLib::GetRealAddress(&CombatClass::_blockHit),
            reinterpret_cast<void*>(&BlockedProbe_Hook), &BlockedProbe_Original);
        InstallHook("Research work probe", KenshiLib::GetRealAddress(&ResearchBuilding::_NV_operate),
            reinterpret_cast<void*>(&ResearchWorkProbe::Run), &ResearchWorkProbe::original);
        InstallHook("Production work probe", KenshiLib::GetRealAddress(&ProductionBuilding::_NV_operate),
            reinterpret_cast<void*>(&ProductionWorkProbe::Run), &ProductionWorkProbe::original);
        InstallHook("Crafting work probe", KenshiLib::GetRealAddress(&CraftingBuilding::_NV_operate),
            reinterpret_cast<void*>(&CraftWorkProbe::Run), &CraftWorkProbe::original);
        InstallHook("Farm work probe", KenshiLib::GetRealAddress(&FarmBuilding::_NV_operate),
            reinterpret_cast<void*>(&FarmWorkProbe::Run), &FarmWorkProbe::original);
        InstallHook("Research progress probe", KenshiLib::GetRealAddress(&Research::progressResearch),
            reinterpret_cast<void*>(&ResearchProgressProbe_Hook), &ResearchProgressProbe_Original);
    }

    const BYTE* lockpickProbeModule = NULL;
    typedef float (*LockpickChanceProbeFn)(DoorLock*, float);
    LockpickChanceProbeFn LockpickChanceProbe_Original = NULL;
    volatile LONG lockpickDisplayCount = 0;
    volatile LONG lockpickCheckCount = 0;

    float LockpickChanceProbe_Hook(DoorLock* lock, float skill)
    {
        const void* const caller = _ReturnAddress();
        const float chance = LockpickChanceProbe_Original(lock, skill);
        const bool display = caller == lockpickProbeModule + 0x7F5BCF;
        const bool check = caller == lockpickProbeModule + 0x8C9426;
        if ((display || check) &&
            InterlockedIncrement(display ? &lockpickDisplayCount : &lockpickCheckCount) <= 300)
        {
            char message[224];
            sprintf_s(message, sizeof(message),
                "[ESE] LOCKPICK_CHANCE route=%s lock=%p skill=%.4f chanceRaw=%.8f",
                display ? "display" : "check", static_cast<void*>(lock), skill, chance);
            WriteLog(message);
        }
        return chance;
    }

    typedef void (*LockpickAttemptProbeFn)(CharStats*, int, bool);
    LockpickAttemptProbeFn LockpickAttemptProbe_Original = NULL;

    void LockpickAttemptProbe_Hook(CharStats* self, int lockLevel, bool success)
    {
        if (ProbePlayer(self->me))
        {
            const Modifiers mods = GetModifiers(self);
            char message[224];
            sprintf_s(message, sizeof(message),
                "[ESE] LOCKPICK_ATTEMPT stats=%p level=%d mult=%.4f bonus=%.4f success=%d",
                static_cast<void*>(self), lockLevel, mods.lockpicking,
                mods.flatBonus[STAT_LOCKPICKING], success ? 1 : 0);
            WriteLog(message);
        }
        LockpickAttemptProbe_Original(self, lockLevel, success);
    }

    // 表示確率の読み出しと実際の解錠試行を区別するため、呼び出し元とジャンプ先を照合する。
    // 一致しない場合は該当する確率診断を追加しない。
    void InstallLockpickDiagnosticHooks()
    {
        lockpickProbeModule = reinterpret_cast<const BYTE*>(GetModuleHandleW(NULL));
        const BYTE displayCall[] = {0xE8, 0xFD, 0xC9, 0x85, 0xFF};
        const BYTE checkCall[] = {0xE8, 0xA6, 0x91, 0x78, 0xFF};

        if (lockpickProbeModule &&
            memcmp(lockpickProbeModule + 0x7F5BCA, displayCall, sizeof(displayCall)) == 0 &&
            memcmp(lockpickProbeModule + 0x8C9421, checkCall, sizeof(checkCall)) == 0)
        {
            const BYTE* const thunk = lockpickProbeModule + 0x525CC;
            if (thunk[0] == 0xE9)
            {
                LONG displacement;
                memcpy(&displacement, thunk + 1, sizeof(displacement));
                const intptr_t address = reinterpret_cast<intptr_t>(thunk + 5) + displacement;
                const intptr_t base = reinterpret_cast<intptr_t>(lockpickProbeModule);
                if (address >= base + 0x1000 && address < base + 0x1671000)
                {
                    InstallHook("Lockpick chance probe", address,
                        reinterpret_cast<void*>(&LockpickChanceProbe_Hook), &LockpickChanceProbe_Original);
                }
                else
                    WriteLog("[ESE] Lockpick chance probe skipped: unexpected jump target.");
            }
            else
                WriteLog("[ESE] Lockpick chance probe skipped: unexpected entry.");
        }
        else
            WriteLog("[ESE] Lockpick chance probe skipped: unknown call sites.");

        InstallHook("Lockpick attempt probe", KenshiLib::GetRealAddress(&CharStats::xpLockpicking),
            reinterpret_cast<void*>(&LockpickAttemptProbe_Hook), &LockpickAttemptProbe_Original);
    }

    bool GetMedicDiagnosticValues(const CharStats* stats,
        float& nativeSkill, float& effectiveSkill, float& multiplier, float& bonus, StatsEnumerated treatmentStat = STAT_MEDIC,
        bool requireModifier = false)
    {
        if (!stats || !AssassinationStat_Original)
            return false;

        const Modifiers mods = GetModifiers(stats);
        for (size_t i = 0; i < configuredStatCount; ++i)
        {
            if (configuredStats[i].stat != treatmentStat)
                continue;

            multiplier = mods.configured[i];
            bonus = mods.flatBonus[treatmentStat];
            if (requireModifier && multiplier == 1.0f && bonus == 0.0f)
                return false;
            nativeSkill = AssassinationStat_Original(stats, treatmentStat, false);
            const float scaled = nativeSkill * multiplier + bonus;
            if (!_finite(nativeSkill) || !_finite(scaled))
                return false;

            effectiveSkill = bonus != 0.0f && scaled < 0.0f ? 0.0f : scaled;
            return true;
        }
        return false;
    }

    typedef bool (*FirstAidProbeFn)(MedicalSystem*, float, Item*, float, Character*);
    FirstAidProbeFn FirstAidProbe_Original = NULL;
    __declspec(thread) DWORD firstAidProbeTick = 0;

    bool ReadTotalBandaging(const MedicalSystem* patient, double& total)
    {
        total = 0.0;
        if (!patient || !patient->anatomy.stuff ||
            patient->anatomy.size() == 0 || patient->anatomy.size() > 128)
            return false;

        for (uint32_t i = 0; i < patient->anatomy.size(); ++i)
        {
            const MedicalSystem::HealthPartStatus* const part = patient->anatomy[i];
            if (!part || !_finite(part->bandaging))
                return false;
            total += part->bandaging;
        }
        return _finite(total) != 0;
    }

    bool FirstAidProbe_Hook(MedicalSystem* patient, float skill, Item* kit,
        float frameTime, Character* who)
    {
        if (!who || !_finite(skill))
            return FirstAidProbe_Original(patient, skill, kit, frameTime, who);

        const bool player = who->isPlayerCharacter();
        const CharStats* const stats = who->getStats();
        float nativeSkill, effectiveSkill, multiplier, bonus;
        const bool robotics = kit && kit->itemFunction == ITEM_ROBOTREPAIR;
        const StatsEnumerated treatmentStat = robotics ? STAT_ROBOTICS : STAT_MEDIC;
        if (!GetMedicDiagnosticValues(stats, nativeSkill, effectiveSkill, multiplier, bonus,
            treatmentStat, !player))
            return FirstAidProbe_Original(patient, skill, kit, frameTime, who);

        const float tolerance = 0.01f;
        const float baseSkill = robotics ? stats->robotics : stats->medic;
        float effectiveBase = baseSkill * multiplier + bonus;
        float effectiveInput = skill * multiplier + bonus;
        if (bonus != 0.0f && effectiveBase < 0.0f)
            effectiveBase = 0.0f;
        if (bonus != 0.0f && effectiveInput < 0.0f)
            effectiveInput = 0.0f;

        const float nativeDifference = skill - nativeSkill;
        const float baseDifference = skill - baseSkill;
        const bool matchesNative =
            nativeDifference >= -tolerance && nativeDifference <= tolerance;
        const bool matchesBase = _finite(baseSkill) &&
            baseDifference >= -tolerance && baseDifference <= tolerance;

        const float effectiveDifference = skill - effectiveSkill;
        const float effectiveBaseDifference = skill - effectiveBase;
        // 呼び出し元によって skill は素の値、状態補正込み、ESE補正済みのいずれかになる。
        // 補正済みの値に近ければ再適用しない。素の入力と確認できない場合も、その値を維持する。
        const bool alreadyEffective =
            (effectiveDifference >= -tolerance && effectiveDifference <= tolerance) ||
            (_finite(effectiveBase) &&
                effectiveBaseDifference >= -tolerance && effectiveBaseDifference <= tolerance);
        const bool apply = (multiplier != 1.0f || bonus != 0.0f) &&
            (matchesNative || matchesBase) && !alreadyEffective && _finite(effectiveInput);
        // 医療またはロボット工学の補正後スキルを forwarded として応急処置へ渡す。補正済みの入力はそのまま使う。
        const float forwarded = apply ? effectiveInput : skill;

        if (!player)
        {
            static volatile LONG npcAidSamples[2] = {0};
            LogNpcInput(robotics ? "FIRST_AID_ROBOTICS" : "FIRST_AID_MEDIC",
                stats, skill, forwarded, apply, npcAidSamples[robotics ? 1 : 0], alreadyEffective);
            return FirstAidProbe_Original(patient, forwarded, kit, frameTime, who);
        }

        const DWORD now = GetTickCount();
        if (!firstAidProbeTick || now - firstAidProbeTick >= 1000)
        {
            firstAidProbeTick = now;
            char message[352];
            sprintf_s(message, sizeof(message),
                "[ESE] MEDIC_FIRST_AID stats=%p patient=%p native=%.4f mult=%.4f bonus=%.4f expected=%.4f skillArg=%.4f forwarded=%.4f applied=%d base=%.4f matchesBase=%d",
                static_cast<const void*>(stats), static_cast<void*>(patient), nativeSkill,
                multiplier, bonus, effectiveSkill, skill, forwarded, apply ? 1 : 0, baseSkill, matchesBase ? 1 : 0);
            WriteLog(message);
        }
        if (!patient)
            return FirstAidProbe_Original(patient, forwarded, kit, frameTime, who);

        const bool hasKit = kit != NULL;
        const hand kitHandle = hasKit ? hand(kit) : hand();
        const void* const kitAddress = static_cast<void*>(kit);
        const float chargesBefore = hasKit ? kit->chargesLeft : 0.0f;
        const int quantityBefore = hasKit ? kit->quantity : 0;
        const float kitQuality = hasKit ? kit->quality : 0.0f;
        const bool qualityMeasured = hasKit && _finite(kitQuality);
        const bool validFrame = _finite(frameTime) && frameTime > 0.0f;

        const float bleedBefore = patient->currentBleedRate;
        double bandagingBefore;
        const bool sampledBefore = ReadTotalBandaging(patient, bandagingBefore);
        const bool result = FirstAidProbe_Original(patient, forwarded, kit, frameTime, who);
        const float bleedAfter = patient->currentBleedRate;
        double bandagingAfter;
        const bool sampledAfter = ReadTotalBandaging(patient, bandagingAfter);
        const bool bleedMeasured = _finite(bleedBefore) && _finite(bleedAfter);
        const double bleedReduced = bleedMeasured ? static_cast<double>(bleedBefore) - bleedAfter : 0.0;
        const bool progressMeasured = sampledBefore && sampledAfter;
        const double bandagingDelta = progressMeasured ? bandagingAfter - bandagingBefore : 0.0;

        Item* const remainingKit = hasKit ? kitHandle.getItem() : NULL;
        const bool sameKit = remainingKit &&
            static_cast<void*>(remainingKit) == kitAddress &&
            remainingKit->quantity == quantityBefore;
        const float chargesAfter = sameKit ? remainingKit->chargesLeft : 0.0f;
        const bool measured = sameKit && _finite(chargesBefore) && _finite(chargesAfter) &&
            chargesBefore >= chargesAfter && chargesAfter >= 0.0f;
        const float used = measured ? chargesBefore - chargesAfter : 0.0f;

        char message[768];
        sprintf_s(message, sizeof(message),
            "[ESE] MEDIC_MEASURE stats=%p patient=%p mult=%.4f bonus=%.4f skill=%.4f frameTime=%.8f chargesUsed=%.8f measured=%d bandagingDelta=%+.8f progressMeasured=%d"
            " validFrame=%d hasKit=%d kitQuality=%.6g qualityMeasured=%d"
            " bleedBefore=%.6g bleedAfter=%.6g bleedReduced=%+.6g bleedMeasured=%d"
            " bandagingBefore=%.6g bandagingAfter=%.6g returnedDone=%d patientDead=%d",
            static_cast<const void*>(stats), static_cast<void*>(patient), multiplier, bonus,
            forwarded, validFrame ? frameTime : 0.0f, used, measured ? 1 : 0,
            bandagingDelta, progressMeasured ? 1 : 0, validFrame ? 1 : 0,
            hasKit ? 1 : 0, qualityMeasured ? kitQuality : 0.0f, qualityMeasured ? 1 : 0,
            bleedMeasured ? bleedBefore : 0.0f, bleedMeasured ? bleedAfter : 0.0f,
            bleedReduced, bleedMeasured ? 1 : 0, sampledBefore ? bandagingBefore : 0.0,
            sampledAfter ? bandagingAfter : 0.0, result ? 1 : 0, patient->dead ? 1 : 0);
        WriteLog(message);
        return result;
    }

    FirstAidProbeFn DoctoringDirect_Original = NULL;
    const void* doctoringDirectReturn = NULL;
    float doctoringSelfScale = 1.0f;

    bool DoctoringDirect_Hook(MedicalSystem* patient, float skill, Item* kit,
        float frameTime, Character* who)
    {
        if (_ReturnAddress() != doctoringDirectReturn || !patient || !who ||
            !kit || !_finite(skill))
            return DoctoringDirect_Original(patient, skill, kit, frameTime, who);

        const bool player = who->isPlayerCharacter();
        const CharStats* const stats = who->getStats();
        float nativeSkill, effectiveSkill, multiplier, bonus;
        const bool robotics = kit->itemFunction == ITEM_ROBOTREPAIR;
        const StatsEnumerated treatmentStat = robotics ? STAT_ROBOTICS : STAT_MEDIC;
        if (!GetMedicDiagnosticValues(stats, nativeSkill, effectiveSkill, multiplier, bonus,
            treatmentStat, !player))
            return DoctoringDirect_Original(patient, skill, kit, frameTime, who);

        // 自己治療時の係数は、呼び出し元ですでに元のスキル値に適用されている。
        // 直接治療に渡すスキルを補正する。自己治療では元の入力と同じ係数を固定値ボーナスにも掛ける。
        const float bonusScale = patient->me == who ? doctoringSelfScale : 1.0f;
        float forwarded = skill;
        if (multiplier != 1.0f || bonus != 0.0f)
        {
            const float adjusted = skill * multiplier + bonus * bonusScale;
            if (_finite(adjusted))
                forwarded = bonus != 0.0f && adjusted < 0.0f ? 0.0f : adjusted;
        }

        if (!player)
        {
            static volatile LONG npcDoctorSamples[2] = {0};
            LogNpcInput(robotics ? "DOCTORING_ROBOTICS" : "DOCTORING_MEDIC",
                stats, skill, forwarded, forwarded != skill, npcDoctorSamples[robotics ? 1 : 0]);
            return DoctoringDirect_Original(patient, forwarded, kit, frameTime, who);
        }

        const float quality = kit->quality;
        double before;
        const bool sampledBefore = ReadTotalBandaging(patient, before);
        const bool done = DoctoringDirect_Original(patient, forwarded, kit, frameTime, who);
        double after;
        const bool sampledAfter = ReadTotalBandaging(patient, after);
        const bool measured = sampledBefore && sampledAfter;
        const double delta = measured ? after - before : 0.0;

        char message[544];
        sprintf_s(message, sizeof(message),
            "[ESE] %s stats=%p patient=%p mult=%.4f bonus=%.4f"
            " skillArg=%.4f forwarded=%.4f kitQuality=%.4f frameTime=%.8f"
            " bandagingBefore=%.8f bandagingAfter=%.8f bandagingDelta=%+.8f"
            " measured=%d returnedDone=%d",
            robotics ? "ROBOTICS_REPAIR" : "MEDIC_DOCTORING",
            static_cast<const void*>(stats), static_cast<void*>(patient), multiplier,
            bonus, skill, forwarded, quality, frameTime, sampledBefore ? before : 0.0,
            sampledAfter ? after : 0.0, delta, measured ? 1 : 0, done ? 1 : 0);
        WriteLog(message);
        return done;
    }

    void InstallDoctoringDirectHook()
    {
        const BYTE* const module = reinterpret_cast<const BYTE*>(GetModuleHandleW(NULL));
        const intptr_t target = KenshiLib::GetRealAddress(&MedicalSystem::applyDoctoring);
        const BYTE callBytes[] = { 0xE8, 0x1B, 0x22, 0xCE, 0xFF, 0x84, 0xC0 };
        const BYTE jumpBytes[] = { 0xE9, 0x4F, 0xA7, 0x62, 0x00 };
        if (!module || target != reinterpret_cast<intptr_t>(module + 0x648F70) ||
            memcmp(module + 0x33C5FC, callBytes, sizeof(callBytes)) != 0 ||
            memcmp(module + 0x1E81C, jumpBytes, sizeof(jumpBytes)) != 0)
        {
            WriteLog("[ESE] Medic direct doctoring hook skipped: unexpected call site.");
            return;
        }

        double selfScale;
        memcpy(&selfScale, module + 0x1692EA8, sizeof(selfScale));
        if (!_finite(selfScale) || selfScale <= 0.0 || selfScale > 1.0)
        {
            WriteLog("[ESE] Medic direct doctoring hook skipped: unexpected self-treatment scale.");
            return;
        }

        doctoringSelfScale = static_cast<float>(selfScale);
        doctoringDirectReturn = module + 0x33C601;
        InstallHook("Medic direct doctoring", target,
            reinterpret_cast<void*>(&DoctoringDirect_Hook), &DoctoringDirect_Original);
    }

    typedef void (*ResearchProgressFn)(Research*, float);
    ResearchProgressFn ResearchProgress_Original = NULL;

    void ResearchProgress_Hook(Research* self, float amount)
    {
        if (!self || !_finite(amount) || amount <= 0.0f)
        {
            ResearchProgress_Original(self, amount);
            return;
        }

        const std::deque<ResearchItem,
            Ogre::STLAllocator<ResearchItem, Ogre::GeneralAllocPolicy > >& queue =
                self->getResearchQueue();
        if (queue.empty() || !queue.front().data)
        {
            ResearchProgress_Original(self, amount);
            return;
        }

        const GameData* const topic = queue.front().data;
        // 進捗更新へは受け取った amount をそのまま渡し、同じ研究項目の更新前後をログに記録する。
        const float before = queue.front().progress;
        ResearchProgress_Original(self, amount);

        // 研究完了でキューの先頭が変わることがある。別項目の進捗を差し引かないよう、
        // 同一項目を追えた場合だけ measured を立てる。
        const bool sameTopic = !queue.empty() && queue.front().data == topic;
        const float after = sameTopic ? queue.front().progress : before;
        const bool measured = sameTopic && _finite(before) && _finite(after);
        const double delta = measured ? static_cast<double>(after) - before : 0.0;

        char message[320];
        sprintf_s(message, sizeof(message),
            "[ESE] RESEARCH_PROGRESS topic=%p amount=%.9g before=%.9g after=%.9g delta=%+.9g measured=%d queueChanged=%d",
            static_cast<const void*>(topic), amount, before, after, delta,
            measured ? 1 : 0, sameTopic ? 0 : 1);
        WriteLog(message);
    }

    void InstallResearchProgressHook()
    {
        InstallHook("Research progress diagnostics",
            KenshiLib::GetRealAddress(&Research::progressResearch),
            reinterpret_cast<void*>(&ResearchProgress_Hook), &ResearchProgress_Original);
    }

    typedef void (*LabourOperateFn)(ProductionBuilding*, Character*, float);
    typedef void (*LabourOutputFn)(ProductionBuilding*, float);
    LabourOperateFn LabourOperate_Original = NULL;
    LabourOutputFn LabourOutput_Original = NULL;

    void LabourOperate_Hook(ProductionBuilding* building, Character* worker, float amount)
    {
        if (building && worker && worker->isPlayerCharacter() &&
            building->usesStat == STAT_LABOURING && _finite(amount) && amount > 0.0f)
        {
            const CharStats* const stats = worker->getStats();
            if (stats)
            {
                const Modifiers modifiers = GetModifiers(stats);
                char message[256];
                sprintf_s(message, sizeof(message),
                    "[ESE] LABOUR_OPERATE building=%p stats=%p base=%.6g mult=%.6g bonus=%.6g amount=%.9g",
                    static_cast<void*>(building), static_cast<const void*>(stats),
                    stats->labouring, modifiers.labouring, modifiers.flatBonus[STAT_LABOURING], amount);
                WriteLog(message);
            }
        }

        LabourOperate_Original(building, worker, amount);
    }

    void LabourOutput_Hook(ProductionBuilding* building, float rate)
    {
        if (!building || building->usesStat != STAT_LABOURING ||
            !building->productionItem || !_finite(rate) || rate <= 0.0f)
        {
            LabourOutput_Original(building, rate);
            return;
        }

        const StorageBuilding::ConsumptionItem* const output = building->productionItem;
        const float amountBefore = output->amount;
        const int oreBefore = building->getCurrentProductionQuantity();
        LabourOutput_Original(building, rate);

        const StorageBuilding::ConsumptionItem* const current = building->productionItem;
        const bool sameOutput = current && current == output;
        const float amountAfter = sameOutput ? current->amount : 0.0f;
        const int oreAfter = building->getCurrentProductionQuantity();
        const bool measured = sameOutput && _finite(amountBefore) && _finite(amountAfter);

        char message[320];
        sprintf_s(message, sizeof(message),
            "[ESE] LABOUR_OUTPUT building=%p rate=%.9g amountBefore=%.9g amountAfter=%.9g"
            " oreBefore=%d oreAfter=%d measured=%d",
            static_cast<void*>(building), rate, amountBefore, amountAfter,
            oreBefore, oreAfter, measured ? 1 : 0);
        WriteLog(message);
    }

    void InstallLabouringProductionHooks()
    {
        InstallHook("Labouring operate diagnostics",
            KenshiLib::GetRealAddress(&ProductionBuilding::_NV_operate),
            reinterpret_cast<void*>(&LabourOperate_Hook), &LabourOperate_Original);
        InstallHook("Labouring output diagnostics",
            KenshiLib::GetRealAddress(&ProductionBuilding::_NV_updateOutput),
            reinterpret_cast<void*>(&LabourOutput_Hook), &LabourOutput_Original);
    }

    typedef void (*CraftOperateFn)(CraftingBuilding*, Character*, float);
    typedef void (*CraftOutputFn)(CraftingBuilding*, float);
    CraftOperateFn CraftOperate_Original = NULL;
    CraftOutputFn CraftOutput_Original = NULL;

    typedef float (*ArmourCritChanceFn)(CraftingBuilding*, Character*);
    typedef int (*ArmourGradeFn)(Research*, GameData*, int, bool);
    typedef void (*ArmourFinishedFn)(CraftingBuilding*, Item*);
    ArmourCritChanceFn ArmourCritChance_Original = NULL;
    ArmourGradeFn ArmourGrade_Original = NULL;
    ArmourFinishedFn ArmourFinished_Original = NULL;

    __declspec(thread) CraftingBuilding* armourOutputBuilding = NULL;
    __declspec(thread) const void* armourOutputItem = NULL;

    struct ArmourOutputScope
    {
        CraftingBuilding* previousBuilding;
        const void* previousItem;

        ArmourOutputScope(CraftingBuilding* building, const void* item)
            : previousBuilding(armourOutputBuilding), previousItem(armourOutputItem)
        {
            armourOutputBuilding = building;
            armourOutputItem = item;
        }

        ~ArmourOutputScope()
        {
            armourOutputBuilding = previousBuilding;
            armourOutputItem = previousItem;
        }
    };

    typedef float (*ArmourRandomFn)();
    ArmourRandomFn ArmourRandom_Original = NULL;

    const BYTE* armourRollModule = NULL;
    __declspec(thread) int armourPendingRollSite = 0;
    __declspec(thread) float armourPendingRoll = 0.0f;

    float ArmourRandom_Hook()
    {
        const void* const returnAddress = _ReturnAddress();
        const float roll = ArmourRandom_Original();
        if (returnAddress == armourRollModule + 0x2B5B0F)
        {
            armourPendingRoll = roll;
            armourPendingRollSite = 1;
        }
        else if (returnAddress == armourRollModule + 0x2BCB61)
        {
            armourPendingRoll = roll;
            armourPendingRollSite = 2;
        }
        return roll;
    }

    bool TakeArmourRoll(const void* chanceReturn, float& roll, int& site)
    {
        if (!armourRollModule)
            return false;

        if (chanceReturn == armourRollModule + 0x2B5B1D)
            site = 1;
        else if (chanceReturn == armourRollModule + 0x2BCB7B)
            site = 2;
        else
            return false;

        const bool matched = armourPendingRollSite == site;
        roll = armourPendingRoll;
        armourPendingRollSite = 0;
        return matched && _finite(roll);
    }

    void InstallArmourRollHook()
    {
        const BYTE* const module = reinterpret_cast<const BYTE*>(GetModuleHandleW(NULL));
        const BYTE startRoll[] = { 0xE8, 0xCA, 0x09, 0xD9, 0xFF };
        const BYTE startChance[] = { 0xE8, 0x65, 0x0E, 0xD6, 0xFF, 0x0F, 0x2F, 0xC6 };
        const BYTE finishRoll[] = { 0xE8, 0x78, 0x99, 0xD8, 0xFF };
        const BYTE finishChance[] = { 0xE8, 0x07, 0x9E, 0xD5, 0xFF, 0x0F, 0x2F, 0xC6 };
        if (!module || !ArmourCritChance_Original ||
            memcmp(module + 0x2B5B0A, startRoll, sizeof(startRoll)) != 0 ||
            memcmp(module + 0x2B5B18, startChance, sizeof(startChance)) != 0 ||
            memcmp(module + 0x2BCB5C, finishRoll, sizeof(finishRoll)) != 0 ||
            memcmp(module + 0x2BCB76, finishChance, sizeof(finishChance)) != 0)
        {
            WriteLog("[ESE] Armour roll diagnostics skipped: unexpected call sites.");
            return;
        }

        const BYTE* const thunk = module + 0x464D9;
        if (thunk[0] != 0xE9)
        {
            WriteLog("[ESE] Armour roll diagnostics skipped: unexpected random entry.");
            return;
        }

        int displacement;
        memcpy(&displacement, thunk + 1, sizeof(displacement));
        const intptr_t target = reinterpret_cast<intptr_t>(thunk + 5) + displacement;
        armourRollModule = module;
        if (!InstallHook("Armour roll diagnostics", target,
            reinterpret_cast<void*>(&ArmourRandom_Hook), &ArmourRandom_Original))
            armourRollModule = NULL;
    }

    float ArmourCritChance_Hook(CraftingBuilding* building, Character* smith)
    {
        const void* const chanceReturn = _ReturnAddress();
        // 製作者をゲーム本来の大成功確率計算に渡し、その戻り値と取得できた乱数を診断に使う。
        const float chance = ArmourCritChance_Original(building, smith);
        float roll = 0.0f;
        int rollSite = 0;
        const bool hasRoll = TakeArmourRoll(chanceReturn, roll, rollSite);
        if (!building || (building->usesStat != STAT_SMITHING_ARMOUR &&
            building->usesStat != STAT_SMITHING_WEAPON &&
            building->usesStat != STAT_SMITHING_BOW) ||
            !smith || !smith->isPlayerCharacter())
            return chance;

        const CharStats* const stats = smith->getStats();
        if (!stats)
            return chance;

        const void* item = NULL;
        if (!building->crafting.empty())
            item = static_cast<const void*>(building->crafting.front().item);

        float nativeSkill, expectedSkill, multiplier, bonus;
        const bool skillRead = GetMedicDiagnosticValues(stats, nativeSkill, expectedSkill,
            multiplier, bonus, building->usesStat);

        if (hasRoll)
        {
            char rollMessage[352];
            sprintf_s(rollMessage, sizeof(rollMessage),
                "[ESE] %s_CRIT_ROLL building=%p item=%p stats=%p site=%d"
                " native=%.6g mult=%.6g bonus=%.6g expected=%.6g skillRead=%d"
                " chance=%.9g roll=%.9g passed=%d",
                building->usesStat == STAT_SMITHING_BOW ? "BOW" :
                (building->usesStat == STAT_SMITHING_WEAPON ? "WEAPON" : "ARMOUR"),
                static_cast<void*>(building), item, static_cast<const void*>(stats), rollSite,
                skillRead ? nativeSkill : 0.0f, skillRead ? multiplier : 0.0f,
                skillRead ? bonus : 0.0f, skillRead ? expectedSkill : 0.0f,
                skillRead ? 1 : 0, chance, roll, chance > roll ? 1 : 0);
            WriteLog(rollMessage);
        }

        char message[352];
        sprintf_s(message, sizeof(message),
            "[ESE] %s_CRIT_CHANCE building=%p item=%p stats=%p duringOutput=%d"
            " native=%.6g mult=%.6g bonus=%.6g expected=%.6g skillRead=%d chanceRaw=%.9g",
            building->usesStat == STAT_SMITHING_BOW ? "BOW" :
                (building->usesStat == STAT_SMITHING_WEAPON ? "WEAPON" : "ARMOUR"),
            static_cast<void*>(building), item, static_cast<const void*>(stats),
            armourOutputBuilding == building ? 1 : 0,
            skillRead ? nativeSkill : 0.0f, skillRead ? multiplier : 0.0f,
            skillRead ? bonus : 0.0f, skillRead ? expectedSkill : 0.0f,
            skillRead ? 1 : 0, chance);
        WriteLog(message);
        return chance;
    }

    int ArmourGrade_Hook(Research* research, GameData* armour, int skill, bool crit)
    {
        // 製作スキル skill と大成功フラグ crit を等級計算に渡し、ゲームが返した等級を記録する。
        const int level = ArmourGrade_Original(research, armour, skill, crit);
        if (armourOutputBuilding)
        {
            char message[256];
            sprintf_s(message, sizeof(message),
                "[ESE] ARMOUR_GRADE building=%p item=%p armourData=%p skill=%d crit=%d level=%d",
                static_cast<void*>(armourOutputBuilding), armourOutputItem,
                static_cast<void*>(armour), skill, crit ? 1 : 0, level);
            WriteLog(message);
        }
        return level;
    }

    void ArmourFinished_Hook(CraftingBuilding* building, Item* item)
    {
        if (building && item && building->usesStat == STAT_SMITHING_ARMOUR)
        {
            const bool sameQueueItem = !building->crafting.empty() &&
                building->crafting.front().item == item;
            const int queueCrit = sameQueueItem
                ? static_cast<int>(building->crafting.front().criticalSuccess.key) : -1;

            char message[288];
            sprintf_s(message, sizeof(message),
                "[ESE] ARMOUR_FINISHED building=%p item=%p outputItem=%p duringOutput=%d"
                " sameQueueItem=%d queueCrit=%d itemLevel=%d itemQuality=%.9g",
                static_cast<void*>(building), static_cast<void*>(item),
                armourOutputBuilding == building ? armourOutputItem : NULL,
                armourOutputBuilding == building ? 1 : 0, sameQueueItem ? 1 : 0,
                queueCrit, item->getLevel(), item->quality);
            WriteLog(message);
        }

        if (building && item && building->usesStat == STAT_SMITHING_WEAPON)
        {
            const bool sameItem = !building->crafting.empty() &&
                building->crafting.front().item == item;
            const int queueCrit = sameItem
                ? static_cast<int>(building->crafting.front().criticalSuccess.key) : -1;
            char message[256];
            sprintf_s(message, sizeof(message),
                "[ESE] WEAPON_FINISHED building=%p item=%p sameQueueItem=%d queueCrit=%d entryLevel=%d",
                static_cast<void*>(building), static_cast<void*>(item), sameItem ? 1 : 0,
                queueCrit, item->getLevel());
            WriteLog(message);
        }

        if (building && item && building->usesStat == STAT_SMITHING_BOW)
        {
            const bool sameItem = !building->crafting.empty() &&
                building->crafting.front().item == item;
            const int queueCrit = sameItem
                ? static_cast<int>(building->crafting.front().criticalSuccess.key) : -1;

            char message[256];
            sprintf_s(message, sizeof(message),
                "[ESE] BOW_FINISHED building=%p item=%p sameQueueItem=%d queueCrit=%d entryLevel=%d",
                static_cast<void*>(building), static_cast<void*>(item), sameItem ? 1 : 0,
                queueCrit, item->getLevel());
            WriteLog(message);
        }

        ArmourFinished_Original(building, item);
    }

    void InstallArmourCriticalHooks()
    {
        InstallHook("Armour critical chance diagnostics",
            KenshiLib::GetRealAddress(&CraftingBuilding::calculateCriticalChance),
            reinterpret_cast<void*>(&ArmourCritChance_Hook), &ArmourCritChance_Original);
        InstallHook("Armour grade diagnostics",
            KenshiLib::GetRealAddress(&Research::getArmourCraftLevel),
            reinterpret_cast<void*>(&ArmourGrade_Hook), &ArmourGrade_Original);
        InstallHook("Armour finished item diagnostics",
            KenshiLib::GetRealAddress(&CraftingBuilding::addFinishedCraftItem),
            reinterpret_cast<void*>(&ArmourFinished_Hook), &ArmourFinished_Original);
    }

    bool IsMeasuredCraftStat(StatsEnumerated stat)
    {
        return stat == STAT_COOKING || stat == STAT_SMITHING_ARMOUR ||
            stat == STAT_SMITHING_WEAPON || stat == STAT_SMITHING_BOW;
    }

    const char* MeasuredCraftLogName(StatsEnumerated stat)
    {
        if (stat == STAT_COOKING)
            return "COOKING";
        if (stat == STAT_SMITHING_BOW)
            return "BOW_SMITHING";
        return stat == STAT_SMITHING_WEAPON ? "WEAPON_SMITHING" : "ARMOUR_SMITHING";
    }

    void CraftOperate_Hook(CraftingBuilding* building, Character* worker, float amount)
    {
        if (building && IsMeasuredCraftStat(building->usesStat) && worker &&
            worker->isPlayerCharacter() && _finite(amount) && amount > 0.0f)
        {
            const CharStats* const stats = worker->getStats();
            if (stats)
            {
                const StatsEnumerated stat = building->usesStat;
                const Modifiers modifiers = GetModifiers(stats);
                for (size_t i = 0; i < configuredStatCount; ++i)
                {
                    if (configuredStats[i].stat != stat)
                        continue;

                    float base = stats->armourSmith;
                    if (stat == STAT_COOKING)
                        base = stats->cooking;
                    else if (stat == STAT_SMITHING_WEAPON)
                        base = stats->weaponSmith;
                    else if (stat == STAT_SMITHING_BOW)
                        base = stats->bowSmith;
                    char message[288];
                    sprintf_s(message, sizeof(message),
                        "[ESE] %s_OPERATE building=%p stats=%p base=%.6g mult=%.6g bonus=%.6g amount=%.9g",
                        MeasuredCraftLogName(stat), static_cast<void*>(building),
                        static_cast<const void*>(stats), base, modifiers.configured[i],
                        modifiers.flatBonus[stat], amount);
                    WriteLog(message);
                    break;
                }
            }
        }

        CraftOperate_Original(building, worker, amount);
    }

    void CraftOutput_Hook(CraftingBuilding* building, float rate)
    {
        if (!building || !IsMeasuredCraftStat(building->usesStat) ||
            !_finite(rate) || rate <= 0.0f || building->crafting.empty() ||
            !building->crafting.front().item)
        {
            CraftOutput_Original(building, rate);
            return;
        }

        const StatsEnumerated stat = building->usesStat;
        const void* const item = static_cast<const void*>(building->crafting.front().item);
        const size_t queueSize = building->crafting.size();
        const float before = building->crafting.front().progress01;
        {
            const bool armour = stat == STAT_SMITHING_ARMOUR;
            ArmourOutputScope scope(armour ? building : NULL, armour ? item : NULL);
            CraftOutput_Original(building, rate);
        }

        const bool sameItem = building->crafting.size() == queueSize &&
            static_cast<const void*>(building->crafting.front().item) == item;
        const float after = sameItem ? building->crafting.front().progress01 : before;
        const bool measured = sameItem && _finite(before) && _finite(after) && after >= before;
        const double delta = measured ? static_cast<double>(after) - before : 0.0;

        char message[352];
        sprintf_s(message, sizeof(message),
            "[ESE] %s_PROGRESS building=%p item=%p rate=%.9g before=%.9g after=%.9g delta=%+.9g measured=%d queueChanged=%d",
            MeasuredCraftLogName(stat), static_cast<void*>(building), item,
            rate, before, after, delta, measured ? 1 : 0, sameItem ? 0 : 1);
        WriteLog(message);
    }

    void InstallCraftProgressHooks()
    {
        InstallHook("Cooking and armour smithing operate diagnostics",
            KenshiLib::GetRealAddress(&CraftingBuilding::_NV_operate),
            reinterpret_cast<void*>(&CraftOperate_Hook), &CraftOperate_Original);
        InstallHook("Cooking and armour smithing output diagnostics",
            KenshiLib::GetRealAddress(&CraftingBuilding::_NV_updateOutput),
            reinterpret_cast<void*>(&CraftOutput_Hook), &CraftOutput_Original);
    }

    typedef void (*FarmOperateFn)(FarmBuilding*, Character*, float);
    typedef void (*FarmUpdateFn)(FarmBuilding*);
    typedef float (*FarmYieldFn)(FarmBuilding*, float);
    FarmOperateFn FarmOperate_Original = NULL;
    FarmUpdateFn FarmUpdate_Original = NULL;
    FarmYieldFn FarmYield_Original = NULL;

    __declspec(thread) const FarmBuilding* farmingScopeFarm = NULL;
    __declspec(thread) const char* farmingScopePhase = NULL;

    struct FarmingScope
    {
        const FarmBuilding* previousFarm;
        const char* previousPhase;

        FarmingScope(const FarmBuilding* farm, const char* phase)
            : previousFarm(farmingScopeFarm), previousPhase(farmingScopePhase)
        {
            farmingScopeFarm = farm;
            farmingScopePhase = phase;
        }

        ~FarmingScope()
        {
            farmingScopeFarm = previousFarm;
            farmingScopePhase = previousPhase;
        }
    };

    struct FarmHarvestSnapshot
    {
        const StorageBuilding::ConsumptionItem* output;
        float amount;
        int harvested;

        explicit FarmHarvestSnapshot(const FarmBuilding* farm)
            : output(farm->productionItem), amount(output ? output->amount : 0.0f),
              harvested(farm->harvested)
        {
        }
    };

    void LogFarmHarvestChange(FarmBuilding* farm, const char* phase,
        const FarmHarvestSnapshot& before)
    {
        const FarmHarvestSnapshot after(farm);
        const bool measured = before.output && before.output == after.output &&
            _finite(before.amount) && _finite(after.amount);
        if (before.harvested == after.harvested &&
            (!measured || before.amount == after.amount))
            return;

        char message[304];
        sprintf_s(message, sizeof(message),
            "[ESE] FARMING_HARVEST farm=%p phase=%s harvestedBefore=%d harvestedAfter=%d"
            " outputBefore=%.9g outputAfter=%.9g outputMeasured=%d",
            static_cast<void*>(farm), phase, before.harvested, after.harvested,
            before.amount, after.amount, measured ? 1 : 0);
        WriteLog(message);
    }

    void FarmOperate_Hook(FarmBuilding* farm, Character* worker, float amount)
    {
        if (!farm || !worker || !worker->isPlayerCharacter() ||
            !_finite(amount) || amount <= 0.0f)
        {
            FarmOperate_Original(farm, worker, amount);
            return;
        }

        const CharStats* const stats = worker->getStats();
        float nativeSkill, expectedSkill, multiplier, bonus;
        if (GetMedicDiagnosticValues(stats, nativeSkill, expectedSkill,
            multiplier, bonus, STAT_FARMING))
        {
            char message[304];
            sprintf_s(message, sizeof(message),
                "[ESE] FARMING_OPERATE farm=%p stats=%p native=%.6g mult=%.6g"
                " bonus=%.6g expected=%.6g amount=%.9g",
                static_cast<void*>(farm), static_cast<const void*>(stats),
                nativeSkill, multiplier, bonus, expectedSkill, amount);
            WriteLog(message);
        }

        const FarmHarvestSnapshot before(farm);
        {
            FarmingScope scope(farm, "operate");
            FarmOperate_Original(farm, worker, amount);
        }
        LogFarmHarvestChange(farm, "operate", before);
    }

    void FarmUpdate_Hook(FarmBuilding* farm)
    {
        if (!farm)
        {
            FarmUpdate_Original(farm);
            return;
        }

        const FarmHarvestSnapshot before(farm);
        {
            FarmingScope scope(farm, "update");
            FarmUpdate_Original(farm);
        }
        LogFarmHarvestChange(farm, "update", before);
    }

    float FarmYield_Hook(FarmBuilding* farm, float skillMult)
    {
        const float chance = FarmYield_Original(farm, skillMult);
        const char* const phase = farm && farmingScopeFarm == farm ?
            farmingScopePhase : "other";

        char message[256];
        sprintf_s(message, sizeof(message),
            "[ESE] FARMING_YIELD farm=%p phase=%s skillMult=%.9g chanceRaw=%.9g",
            static_cast<void*>(farm), phase, skillMult, chance);
        WriteLog(message);
        return chance;
    }

    void InstallFarmingHarvestHooks()
    {
        InstallHook("Farming operate diagnostics",
            KenshiLib::GetRealAddress(&FarmBuilding::_NV_operate),
            reinterpret_cast<void*>(&FarmOperate_Hook), &FarmOperate_Original);
        InstallHook("Farming update diagnostics",
            KenshiLib::GetRealAddress(&FarmBuilding::_NV_update),
            reinterpret_cast<void*>(&FarmUpdate_Hook), &FarmUpdate_Original);
        InstallHook("Farming yield diagnostics",
            KenshiLib::GetRealAddress(
                static_cast<float (FarmBuilding::*)(float)>(&FarmBuilding::getYieldChancePerCrop)),
            reinterpret_cast<void*>(&FarmYield_Hook), &FarmYield_Original);
    }

    typedef void (*EngineeringProgressFn)(Building*, float);
    EngineeringProgressFn EngineeringProgress_Original = NULL;

    void EngineeringProgress_Hook(Building* building, float amount)
    {
        if (!building || !_finite(amount) || amount <= 0.0f)
        {
            EngineeringProgress_Original(building, amount);
            return;
        }

        const Building::ConstructionState* const beforeState = building->getBuildState();
        if (!beforeState || beforeState->isComplete)
        {
            EngineeringProgress_Original(building, amount);
            return;
        }

        const HMODULE module = GetModuleHandleW(NULL);
        const ULONG_PTR address = reinterpret_cast<ULONG_PTR>(_ReturnAddress());
        const ULONG_PTR base = reinterpret_cast<ULONG_PTR>(module);
        static __declspec(thread) ULONG_PTR lastCaller = 0;
        if (module && address > base && address != lastCaller)
        {
            lastCaller = address;
            char callerMessage[256];
            sprintf_s(callerMessage, sizeof(callerMessage),
                "[ESE] ENGINEERING_CALLER building=%p returnRva=0x%I64X amount=%.9g",
                static_cast<void*>(building), static_cast<unsigned __int64>(address - base),
                amount);
            WriteLog(callerMessage);
        }

        const float before = beforeState->constructionProgress;
        EngineeringProgress_Original(building, amount);

        const Building::ConstructionState* const afterState = building->getBuildState();
        const float after = afterState ? afterState->constructionProgress : before;
        const bool measured = afterState == beforeState &&
            _finite(before) && _finite(after) && after >= before;
        const double delta = measured ? static_cast<double>(after) - before : 0.0;

        char message[304];
        sprintf_s(message, sizeof(message),
            "[ESE] ENGINEERING_PROGRESS building=%p amount=%.9g before=%.9g after=%.9g"
            " delta=%+.9g measured=%d complete=%d",
            static_cast<void*>(building), amount, before, after, delta,
            measured ? 1 : 0, afterState && afterState->isComplete ? 1 : 0);
        WriteLog(message);
    }

    void InstallEngineeringProgressHook()
    {
        InstallHook("Engineering progress diagnostics",
            KenshiLib::GetRealAddress(&Building::_NV_addConstructionProgress),
            reinterpret_cast<void*>(&EngineeringProgress_Hook), &EngineeringProgress_Original);
    }

    void InstallAssassinationHooks()
    {
        const bool health = InstallHook(
            "Assassination modifier input",
            KenshiLib::GetRealAddress(&MedicalSystem::getHealthStatModifier),
            reinterpret_cast<void*>(&AssassinationHealth_Hook),
            &AssassinationHealth_Original);
        InterlockedExchange(&darknessReductionEnabled, health ? 1 : 0);
        WriteLog(health ? "[ESE] Darkness penalty reduction ENABLED." :
            "[ESE] Darkness penalty reduction DISABLED: health modifier hook failed.");
        const bool chance = InstallHook(
            "Assassination chance scope",
            KenshiLib::GetRealAddress(&Character::getStealthKOChance),
            reinterpret_cast<void*>(&AssassinationChance_Hook),
            &AssassinationChance_Original);
        const bool stat = InstallHook(
            "Assassination effective stat",
            KenshiLib::GetRealAddress(&CharStats::getStat),
            reinterpret_cast<void*>(&AssassinationStat_Hook),
            &AssassinationStat_Original);

        if (health && chance && stat)
        {
            InterlockedExchange(&assassinationEnabled, 1);
            WriteLog("[ESE] Assassination equipment modifiers ENABLED.");
        }
        else
        {
            WriteLog("[ESE] Assassination equipment modifiers DISABLED due to hook failure.");
        }
    }

    typedef float (*DexterityFn)(const CharStats*);
    DexterityFn Dexterity_Original = NULL;
    volatile LONG dexterityLogCount = 0;

    float Dexterity_Hook(const CharStats* self)
    {
        const float original = Dexterity_Original(self);
        const Modifiers modifiers = GetModifiers(self);
        return ApplyMultiplier("Dexterity", self, original,
            modifiers.dexterity, &dexterityLogCount, modifiers.dexterityAdd);
    }

    typedef float (*DodgeFn)(const CharStats*, bool);
    DodgeFn Dodge_Original = NULL;
    volatile LONG dodgeLogCount = 0;
    volatile LONG dodgeChanceInputLogCount = 0;
    __declspec(thread) const CharStats* dodgeComparisonStats = NULL;

    float Dodge_Hook(const CharStats* self, bool bonuses)
    {
        const float original = Dodge_Original(self, bonuses);
        if (!bonuses)
            return original;

        const Modifiers modifiers = GetModifiers(self);
        const float bonus = modifiers.flatBonus[STAT_DODGE];
        if (modifiers.dodge == 1.0f && bonus == 0.0f)
            return original;

        const BYTE* const module = reinterpret_cast<const BYTE*>(GetModuleHandleW(NULL));
        const bool chanceInput = module && _ReturnAddress() == module + 0x884EC3;
        if (chanceInput && self == dodgeComparisonStats)
            return original;
        // 装備補正を適用した回避値を返す。回避確率の計算中は chanceInput でその経路を区別する。
        return ApplyMultiplier(chanceInput ? "DodgeChanceInput" : "Dodge",
            self, original, modifiers.dodge,
            chanceInput ? &dodgeChanceInputLogCount : &dodgeLogCount, bonus);
    }

    typedef float (*DodgeChanceFn)(CharStats*, float, bool);
    DodgeChanceFn DodgeChance_Original = NULL;
    volatile LONG dodgeChanceLogCount = 0;

    float DodgeChance_Hook(CharStats* self, float versus, bool stumbling)
    {
        const float chance = DodgeChance_Original(self, versus, stumbling);
        const Modifiers modifiers = GetModifiers(self);
        if ((modifiers.dodge == 1.0f && modifiers.flatBonus[STAT_DODGE] == 0.0f) ||
            InterlockedIncrement(&dodgeChanceLogCount) > 80)
            return chance;

        float originalChance;
        {
            ProbeScope<const CharStats> scope(dodgeComparisonStats, self);
            originalChance = DodgeChance_Original(self, versus, stumbling);
        }

        char message[256];
        sprintf_s(message, sizeof(message),
            "[ESE] DODGE_CHANCE stats=%p attack=%.4f mult=%.4f bonus=%.4f chanceBefore=%.6f chanceAfter=%.6f",
            static_cast<void*>(self), versus, modifiers.dodge,
            modifiers.flatBonus[STAT_DODGE], originalChance, chance);
        WriteLog(message);
        return chance;
    }

    void InstallDodgeChanceHook()
    {
        const BYTE* const module = reinterpret_cast<const BYTE*>(GetModuleHandleW(NULL));
        const intptr_t target = KenshiLib::GetRealAddress(&CharStats::calculateDodgeChance);
        const intptr_t getter = KenshiLib::GetRealAddress(&CharStats::getDodge);
        const BYTE expectedCall[] = {0xE8, 0xE4, 0x70, 0x7B, 0xFF};
        if (!module || target != reinterpret_cast<intptr_t>(module + 0x884EB0) ||
            getter != reinterpret_cast<intptr_t>(module + 0x8842C0) ||
            memcmp(module + 0x884EBE, expectedCall, sizeof(expectedCall)) != 0)
        {
            WriteLog("[ESE] Dodge chance probe skipped: unknown game code.");
            return;
        }

        InstallHook("Dodge chance probe", target,
            reinterpret_cast<void*>(&DodgeChance_Hook), &DodgeChance_Original);
    }

    typedef float (*MeleeAttackFn)(const CharStats*);
    MeleeAttackFn MeleeAttack_Original = NULL;
    volatile LONG meleeAttackLogCount = 0;
    volatile LONG martialArtsEnabled = 0;

    float MeleeAttack_Hook(const CharStats* self)
    {
        const float original = MeleeAttack_Original(self);
        if (self && self->currentWeaponType == SKILL_UNARMED &&
            InterlockedCompareExchange(&martialArtsEnabled, 0, 0) != 0)
            return original;

        const Modifiers modifiers = GetModifiers(self);
        // 近接攻撃の補正後の値を攻撃側のスキルとして返す。相手のブロック確率計算はこの値を参照する。
        return ApplyMultiplier("MeleeAttack", self, original,
            modifiers.meleeAttack, &meleeAttackLogCount, modifiers.flatBonus[STAT_MELEE_ATTACK]);
    }

    volatile LONG attackChanceLogCount = 0;
    volatile LONG attackOutcomeLogCount = 0;

    void TraceAttackChance(CharStats* defender, float versus, float usedVersus, float chance)
    {
        const BlockProbe* const probe = activeBlockProbe;
        if (!probe || probe->stats != defender || !ProbePlayer(probe->attacker) ||
            !MeleeAttack_Original)
            return;

        const CharStats* const attackerStats = probe->attacker->getStats();
        if (!attackerStats || attackerStats->currentWeaponType == SKILL_UNARMED)
            return;

        const Modifiers mods = GetModifiers(attackerStats);
        const float bonus = mods.flatBonus[STAT_MELEE_ATTACK];
        if (mods.meleeAttack == 1.0f && bonus == 0.0f)
            return;

        const float base = MeleeAttack_Original(attackerStats);
        float expected = base * mods.meleeAttack + bonus;
        if (bonus != 0.0f && expected < 0.0f)
            expected = 0.0f;

        // 実際の判定入力がESEで補正した攻撃値と一致する場合だけ比較する。
        const float mismatch = expected - versus;
        if (!_finite(base) || !_finite(expected) || !_finite(versus) ||
            mismatch < -0.01f || mismatch > 0.01f)
            return;

        const float baselineInput = usedVersus - (versus - base);
        if (!_finite(baselineInput) || InterlockedIncrement(&attackChanceLogCount) > 100)
            return;

        // blockBefore は防御側の条件を保ち、攻撃側のESE補正分だけを引いて再計算した値。
        // blockAfter は実際の判定入力で得た値。ログはブロックの成否そのものを示すものではない。
        const float baseline = BlockChanceProbe_Original(defender, baselineInput);
        char message[320];
        sprintf_s(message, sizeof(message),
            "[ESE] ATTACK_CHANCE attacker=%p defender=%p attackBefore=%.4f attackAfter=%.4f mult=%.4f bonus=%.4f blockBefore=%.6f blockAfter=%.6f",
            static_cast<void*>(probe->attacker), static_cast<void*>(defender->me),
            base, versus, mods.meleeAttack, bonus, baseline, chance);
        WriteLog(message);
    }

    typedef void (*AttackOutcomeFn)(CharStats*, CharStats::DeadTimeState, Character*, const Damages&);
    AttackOutcomeFn AttackOutcome_Original = NULL;

    void AttackOutcome_Hook(CharStats* self, CharStats::DeadTimeState state,
        Character* target, const Damages& damage)
    {
        const char* outcome = NULL;
        switch (state)
        {
        case CharStats::ATTACK_HIT: outcome = "hit"; break;
        case CharStats::ATTACK_WAS_BLOCKED: outcome = "blocked"; break;
        case CharStats::ATTACK_MISSED: outcome = "missed"; break;
        case CharStats::ATTACK_INTERRUPTED: outcome = "interrupted"; break;
        }

        if (outcome && ProbePlayer(self->me) && self->currentWeaponType != SKILL_UNARMED &&
            InterlockedIncrement(&attackOutcomeLogCount) <= 600)
        {
            const Modifiers mods = GetModifiers(self);
            char message[240];
            sprintf_s(message, sizeof(message),
                "[ESE] ATTACK_OUTCOME attacker=%p target=%p mult=%.4f bonus=%.4f outcome=%s",
                static_cast<void*>(self->me), static_cast<void*>(target),
                mods.meleeAttack, mods.flatBonus[STAT_MELEE_ATTACK], outcome);
            WriteLog(message);
        }

        AttackOutcome_Original(self, state, target, damage);
    }

    void InstallAttackOutcomeHook()
    {
        InstallHook("Attack outcome probe", KenshiLib::GetRealAddress(&CharStats::xpMelee),
            reinterpret_cast<void*>(&AttackOutcome_Hook), &AttackOutcome_Original);
    }

    typedef float (*MeleeDefenceFn)(const CharStats*, bool);
    MeleeDefenceFn MeleeDefence_Original = NULL;
    volatile LONG meleeDefenceLogCount = 0;

    float MeleeDefence_Hook(const CharStats* self, bool includeDefensiveMode)
    {
        const float original = MeleeDefence_Original(self, includeDefensiveMode);
        const Modifiers modifiers = GetModifiers(self);
        const float result = ApplyMultiplier("MeleeDefence", self, original,
            modifiers.meleeDefence, &meleeDefenceLogCount, modifiers.flatBonus[STAT_MELEE_DEFENCE]);
        TraceBlockDefence(self, result);
        return result;
    }

    const BYTE* meleeHudModule = NULL;
    const size_t meleeAttackHudReturns[] = { 0x89247A, 0x892544, 0x892607 };
    const size_t meleeDefenceHudReturns[] = { 0x892B28, 0x892BDA, 0x892C9D };
    MeleeAttackFn MeleeAttackHud_Original = NULL;
    MeleeDefenceFn MeleeDefenceHud_Original = NULL;
    volatile LONG meleeAttackHudLogCount = 0;
    volatile LONG meleeDefenceHudLogCount = 0;

    bool IsMeleeHudCaller(const void* address, const size_t (&returns)[3])
    {
        for (size_t i = 0; i < 3; ++i)
        {
            if (address == meleeHudModule + returns[i])
                return true;
        }
        return false;
    }

    struct MeleeHudValue
    {
        bool seen;
        float nativeValue;
        float effectiveValue;
    };

    struct MeleeHudValues
    {
        const CharStats* stats;
        MeleeHudValue attack;
        MeleeHudValue defence;
    };

    __declspec(thread) MeleeHudValues* activeMeleeHud = NULL;

    void CaptureMeleeHudValue(const CharStats* stats, bool defence, float nativeValue, float effective)
    {
        if (!activeMeleeHud || activeMeleeHud->stats != stats)
            return;
        MeleeHudValue& value = defence ? activeMeleeHud->defence : activeMeleeHud->attack;
        value.seen = true;
        value.nativeValue = nativeValue;
        value.effectiveValue = effective;
    }

    float MeleeAttackHud_Hook(const CharStats* self)
    {
        const void* const caller = _ReturnAddress();
        const float original = MeleeAttackHud_Original(self);
        if (!IsMeleeHudCaller(caller, meleeAttackHudReturns))
            return original;

        const Modifiers modifiers = GetModifiers(self);
        const float effective = ApplyMultiplier("MeleeAttackHUD", self, original,
            modifiers.meleeAttack, &meleeAttackHudLogCount, modifiers.flatBonus[STAT_MELEE_ATTACK]);
        CaptureMeleeHudValue(self, false, original, effective);
        return effective;
    }

    float MeleeDefenceHud_Hook(const CharStats* self, bool includeDefensiveMode)
    {
        const void* const caller = _ReturnAddress();
        const float original = MeleeDefenceHud_Original(self, includeDefensiveMode);
        if (!IsMeleeHudCaller(caller, meleeDefenceHudReturns))
            return original;

        const Modifiers modifiers = GetModifiers(self);
        const float effective = ApplyMultiplier("MeleeDefenceHUD", self, original,
            modifiers.meleeDefence, &meleeDefenceHudLogCount, modifiers.flatBonus[STAT_MELEE_DEFENCE]);
        CaptureMeleeHudValue(self, true, original, effective);
        return effective;
    }

    bool CheckMeleeHudCalls(intptr_t target, size_t body, size_t thunk,
        const size_t (&returns)[3])
    {
        const BYTE* const entry = meleeHudModule + thunk;
        if (target != reinterpret_cast<intptr_t>(meleeHudModule + body) ||
            entry[0] != 0xE9)
            return false;

        LONG displacement;
        memcpy(&displacement, entry + 1, sizeof(displacement));
        if (reinterpret_cast<intptr_t>(entry + 5) + displacement != target)
            return false;

        for (size_t i = 0; i < 3; ++i)
        {
            const BYTE* const next = meleeHudModule + returns[i];
            if (next[-5] != 0xE8)
                return false;

            memcpy(&displacement, next - 4, sizeof(displacement));
            if (reinterpret_cast<intptr_t>(next) + displacement !=
                reinterpret_cast<intptr_t>(entry))
                return false;
        }
        return true;
    }

    void InstallMeleeHudHooks()
    {
        meleeHudModule = reinterpret_cast<const BYTE*>(GetModuleHandleW(NULL));
        const intptr_t mainInfo =
            KenshiLib::GetRealAddress(&CharStats::getGUIDataForMainInfo);
        if (!meleeHudModule ||
            mainInfo != reinterpret_cast<intptr_t>(meleeHudModule + 0x891250))
        {
            WriteLog("[ESE] Melee HUD hooks skipped: unknown HUD layout.");
            return;
        }

        const intptr_t attack =
            KenshiLib::GetRealAddress(&CharStats::getMeleeAttack_melee);
        if (CheckMeleeHudCalls(attack, 0x883FB0, 0x1F721, meleeAttackHudReturns))
            InstallHook("Melee attack HUD", attack,
                reinterpret_cast<void*>(&MeleeAttackHud_Hook), &MeleeAttackHud_Original);
        else
            WriteLog("[ESE] Melee attack HUD hook skipped: unexpected call sites.");

        const intptr_t defence =
            KenshiLib::GetRealAddress(&CharStats::getMeleeDefence_melee);
        if (CheckMeleeHudCalls(defence, 0x884080, 0x48DBF, meleeDefenceHudReturns))
            InstallHook("Melee defence HUD", defence,
                reinterpret_cast<void*>(&MeleeDefenceHud_Hook), &MeleeDefenceHud_Original);
        else
            WriteLog("[ESE] Melee defence HUD hook skipped: unexpected call sites.");
    }

    typedef float (*MovementSpeedFn)(CharStats*);
    typedef float (*SpeedInterpolationFn)(float, float, float);

    MovementSpeedFn RunSpeed_Original = NULL;
    MovementSpeedFn SwimSpeed_Original = NULL;
    SpeedInterpolationFn SpeedInterpolation_Original = NULL;

    const BYTE* movementModule = NULL;
    const void* runInputReturn = NULL;
    const void* swimInputReturn = NULL;
    volatile LONG athleticsInputLogCount = 0;
    volatile LONG swimmingInputLogCount = 0;

    struct MovementInputContext
    {
        const CharStats* stats;
        const void* returnAddress;
        float multiplier;
        const char* logName;
        volatile LONG* logCount;
        float bonusPoints;
        float inputBonus;
        bool inputSeen;
    };

    __declspec(thread) MovementInputContext movementInput = {};

    class MovementInputScope
    {
        MovementInputContext previous;

    public:
        MovementInputScope(const CharStats* stats, StatsEnumerated stat,
            const void* returnAddress, const char* logName, volatile LONG* count)
            : previous(movementInput)
        {
            movementInput.stats = stats;
            movementInput.returnAddress = returnAddress;
            movementInput.multiplier = 1.0f;
            movementInput.logName = logName;
            movementInput.logCount = count;
            movementInput.bonusPoints = 0.0f;
            movementInput.inputBonus = 0.0f;
            movementInput.inputSeen = false;

            for (size_t i = 0; i < configuredStatCount; ++i)
            {
                if (configuredStats[i].stat == stat)
                {
                    const Modifiers mods = GetModifiers(stats);
                    movementInput.multiplier = mods.configured[i];
                    movementInput.bonusPoints = mods.flatBonus[stat];
                    if (movementInput.bonusPoints != 0.0f && movementModule)
                    {
                        float factor = 0.0f;
                        if (stat == STAT_ATHLETICS)
                        {
                            memcpy(&factor, movementModule + 0x1681AD8, sizeof(factor));
                        }
                        else if (stats && stats->me)
                        {
                            const RaceData* const race = stats->me->getRace();
                            if (race)
                            {
                                memcpy(&factor, movementModule + 0x169AD10, sizeof(factor));
                                factor *= race->swimSpeed;
                            }
                        }
                        const float scaledBonus = movementInput.bonusPoints * factor;
                        if (_finite(scaledBonus))
                            movementInput.inputBonus = scaledBonus;
                    }
                    break;
                }
            }
        }

        ~MovementInputScope()
        {
            movementInput = previous;
        }
    };

    float SpeedInterpolation_Hook(float input, float low, float high)
    {
        if (movementInput.stats && _ReturnAddress() == movementInput.returnAddress)
        {
            movementInput.inputSeen = true;
            input = ApplyMultiplier(movementInput.logName, movementInput.stats,
                input, movementInput.multiplier, movementInput.logCount, movementInput.inputBonus);
        }
        // 走行・水泳の補正を反映した input を、実際の移動速度を求める補間処理へ渡す。
        return SpeedInterpolation_Original(input, low, high);
    }

    __declspec(thread) DWORD lastRunSpeedSample = 0;
    __declspec(thread) DWORD lastSwimSpeedSample = 0;

    float CalculateLoggedMovementSpeed(CharStats* self, MovementSpeedFn original,
        DWORD& lastSample)
    {
        // 実際の速度は補正を有効にした最初の呼び出しで確定する。
        // ログ用の speedBefore は同じキャラクターでESEだけを一時的に無効化して求める。
        const float actual = original(self);
        if (!movementInput.inputSeen ||
            (movementInput.multiplier == 1.0f && movementInput.inputBonus == 0.0f))
            return actual;

        const DWORD now = GetTickCount();
        if (lastSample && now - lastSample < 1000)
            return actual;

        lastSample = now;
        const MovementInputContext applied = movementInput;
        movementInput.multiplier = 1.0f;
        movementInput.inputBonus = 0.0f;
        const float baseline = original(self);
        movementInput = applied;

        char message[288];
        sprintf_s(message, sizeof(message),
            "[ESE] MOVEMENT_SPEED stat=%s stats=%p mult=%.4f bonusPoints=%.4f speedBefore=%.6f speedAfter=%.6f",
            applied.logName, static_cast<void*>(self), applied.multiplier,
            applied.bonusPoints, baseline, actual);
        WriteLog(message);
        return actual;
    }

    float RunSpeed_Hook(CharStats* self)
    {
        MovementInputScope scope(self, STAT_ATHLETICS, runInputReturn,
            "AthleticsInput", &athleticsInputLogCount);
        return CalculateLoggedMovementSpeed(self, RunSpeed_Original, lastRunSpeedSample);
    }

    float SwimSpeed_Hook(CharStats* self)
    {
        MovementInputScope scope(self, STAT_SWIMMING, swimInputReturn,
            "SwimmingInput", &swimmingInputLogCount);
        return CalculateLoggedMovementSpeed(self, SwimSpeed_Original, lastSwimSpeedSample);
    }

    void InstallMovementHooks()
    {
        const BYTE* module = reinterpret_cast<const BYTE*>(GetModuleHandleW(NULL));
        const intptr_t run = KenshiLib::GetRealAddress(
            &CharStats::calculateTheoreticalIdealMaxRunSpeed);
        const intptr_t swim = KenshiLib::GetRealAddress(&CharStats::calculateSwimSpeed);
        if (!module || run != reinterpret_cast<intptr_t>(module + 0x882EE0) ||
            swim != reinterpret_cast<intptr_t>(module + 0x884FE0))
        {
            WriteLog("[ESE] Movement input hooks skipped: unexpected function addresses.");
            return;
        }

        const BYTE runCall[] = {0xE8, 0x41, 0x2C, 0x79, 0xFF};
        const BYTE swimCall[] = {0xE8, 0x25, 0x0B, 0x79, 0xFF};
        const BYTE thunk[] = {0xE9, 0x12, 0xA5, 0x99, 0x00};
        const BYTE helper[] = {
            0xF3, 0x0F, 0x5C, 0xD1, 0xF3, 0x0F, 0x59, 0xD0,
            0xF3, 0x0F, 0x58, 0xD1, 0x0F, 0x28, 0xC2, 0xC3
        };
        const BYTE* const target = module + 0x9B0070;
        // 走行・水泳が同じ補間関数を呼ぶことを、両方の呼び出し命令と補間関数の先頭で確認する。
        // 一致しなければ専用の速度入力フックを導入せず、ゲーム本来の速度計算に任せる。
        if (memcmp(module + 0x882F13, runCall, sizeof(runCall)) != 0 ||
            memcmp(module + 0x88502F, swimCall, sizeof(swimCall)) != 0 ||
            memcmp(module + 0x15B59, thunk, sizeof(thunk)) != 0 ||
            memcmp(target, helper, sizeof(helper)) != 0)
        {
            WriteLog("[ESE] Movement input hooks skipped: executable bytes differ.");
            return;
        }

        movementModule = module;
        runInputReturn = module + 0x882F18;
        swimInputReturn = module + 0x885034;

        if (!InstallHook("Movement interpolation", reinterpret_cast<intptr_t>(target),
            reinterpret_cast<void*>(&SpeedInterpolation_Hook), &SpeedInterpolation_Original))
            return;

        InstallHook("Athletics run input", run,
            reinterpret_cast<void*>(&RunSpeed_Hook), &RunSpeed_Original);
        InstallHook("Swimming speed input", swim,
            reinterpret_cast<void*>(&SwimSpeed_Hook), &SwimSpeed_Original);
    }

    typedef float (*ToughnessEffectFn)(CharStats*);
    ToughnessEffectFn ToughnessDamage_Original = NULL;
    ToughnessEffectFn ToughnessWounds_Original = NULL;

    const BYTE* toughnessModule = NULL;
    volatile LONG toughnessEffectsEnabled = 0;
    volatile LONG toughnessDamageLogCount = 0;
    volatile LONG toughnessWoundsLogCount = 0;

    float ReadToughnessConstant(size_t rva)
    {
        float value;
        memcpy(&value, toughnessModule + rva, sizeof(value));
        return value;
    }

    float GetToughnessEquipmentMultiplier(const CharStats* stats)
    {
        if (InterlockedCompareExchange(&toughnessEffectsEnabled, 0, 0) == 0)
            return 1.0f;

        for (size_t i = 0; i < configuredStatCount; ++i)
        {
            if (configuredStats[i].stat == STAT_TOUGHNESS)
                return GetModifiers(stats).configured[i];
        }
        return 1.0f;
    }

    float GetToughnessDamageBonus(const CharStats* stats)
    {
        if (InterlockedCompareExchange(&toughnessEffectsEnabled, 0, 0) == 0)
            return 0.0f;
        return GetModifiers(stats).flatBonus[STAT_TOUGHNESS];
    }

    float ToughnessDamage_Hook(CharStats* self)
    {
        const float multiplier = GetToughnessEquipmentMultiplier(self);
        const float bonus = GetToughnessDamageBonus(self);
        if (multiplier == 1.0f && bonus == 0.0f)
            return ToughnessDamage_Original(self);

        const float scale = ReadToughnessConstant(0x1681AD8);
        const float input = self->_toughness * self->ageMult * scale;
        const float adjusted = ApplyMultiplier("ToughnessDamageInput", self,
            input, multiplier, &toughnessDamageLogCount, bonus * scale);
        const float inputMin = ReadToughnessConstant(0x1680B38);
        const float inputMax = ReadToughnessConstant(0x167B308);
        const float low = ReadToughnessConstant(0x2132DA0);
        const float high = ReadToughnessConstant(0x2132DA4);

        if (!_finite(adjusted) || !_finite(inputMin) || !_finite(inputMax) ||
            !_finite(low) || !_finite(high))
            return ToughnessDamage_Original(self);

        const float clamped = (std::max)(inputMin, (std::min)(inputMax, adjusted));
        // 補正後の打たれ強さを被ダメージ耐性に換算し、耐性を取得したゲーム側へ返す。
        return low + (high - low) * clamped;
    }

    float WoundRateFromToughness(float effective)
    {
        const float input = effective * ReadToughnessConstant(0x1681AD8);
        const float low = ReadToughnessConstant(0x2132DC0);
        const float high = ReadToughnessConstant(0x2132DC4);
        return low + (high - low) * input;
    }

    float ToughnessWounds_Hook(CharStats* self)
    {
        if (!self || !IsEnabled() || inspecting ||
            InterlockedCompareExchange(&toughnessEffectsEnabled, 0, 0) == 0)
            return ToughnessWounds_Original(self);

        const float mult = GetToughnessEquipmentMultiplier(self);
        const float bonus = GetModifiers(self).flatBonus[STAT_TOUGHNESS];
        if (mult == 1.0f && bonus == 0.0f)
            return ToughnessWounds_Original(self);

        const float effective = self->_toughness * self->ageMult * mult + bonus;
        if (!_finite(effective))
            return ToughnessWounds_Original(self);

        const float rate = WoundRateFromToughness((std::max)(0.0f, effective));
        return _finite(rate) ? (std::max)(0.0f, rate) : ToughnessWounds_Original(self);
    }

    typedef MedicalSystem::HealthPartStatus WoundRatePart;
    typedef bool (*WoundRatePartUpdateFn)(WoundRatePart*, float, float, float, float, float, float);
    WoundRatePartUpdateFn woundRatePartUpdateOriginal = NULL;
    __declspec(thread) DWORD woundRateLastLog = 0;
    __declspec(thread) DWORD woundRateLastLossLog = 0;

    float ScaleBodyHealInput(float incoming, float multiplier)
    {
        const float used = incoming * multiplier;
        return IsValidMultiplier(incoming) && _finite(used) ? used : incoming;
    }

    bool WoundRatePartUpdate_Hook(WoundRatePart* part, float dt, float healFlesh,
        float healRobot, float rate, float age, float robotWear)
    {
        if (!part || !part->medical || !part->medical->stats || !part->me ||
            !IsEnabled() || inspecting)
            return woundRatePartUpdateOriginal(
                part, dt, healFlesh, healRobot, rate, age, robotWear);

        CharStats* const stats = part->medical->stats;
        const float healMultiplier = GetModifiers(stats).healRate;
        if (healMultiplier != 1.0f)
        {
            // 部位更新に渡された種族・寝床等の倍率に、装備倍率だけを掛ける。
            const float fleshBefore = healFlesh;
            const float robotBefore = healRobot;
            healFlesh = ScaleBodyHealInput(healFlesh, healMultiplier);
            healRobot = ScaleBodyHealInput(healRobot, healMultiplier);

            static volatile LONG samples = 0;
            if (AllowNpcEquipmentSample(samples))
            {
                char message[320];
                sprintf_s(message, sizeof(message),
                    "[ESE] HEAL_RATE route=body stats=%p mult=%.6f"
                    " fleshBefore=%.6f fleshUsed=%.6f robotBefore=%.6f robotUsed=%.6f",
                    static_cast<void*>(stats), healMultiplier,
                    fleshBefore, healFlesh, robotBefore, healRobot);
                WriteLog(message);
            }
        }

        if (InterlockedCompareExchange(&toughnessEffectsEnabled, 0, 0) == 0)
            return woundRatePartUpdateOriginal(part, dt, healFlesh, healRobot, rate, age, robotWear);

        const float base = stats->_toughness * stats->ageMult;
        const float mult = GetToughnessEquipmentMultiplier(stats);
        const float bonus = GetModifiers(stats).flatBonus[STAT_TOUGHNESS];
        const bool player = part->me->isPlayerCharacter();
        if (!player && mult == 1.0f && bonus == 0.0f)
            return woundRatePartUpdateOriginal(part, dt, healFlesh, healRobot, rate, age, robotWear);

        const float effective = base * mult + bonus;
        const float nativeRate = WoundRateFromToughness(base);
        const float adjustedRate = WoundRateFromToughness((std::max)(0.0f, effective));
        const float difference = rate - nativeRate;
        const bool nativeInput = _finite(rate) && _finite(nativeRate) &&
            difference >= -0.000001f && difference <= 0.000001f;
        // 別経路で調整された rate を上書きしないよう、元の打たれ強さから再現できた入力だけを置き換える。
        const bool applied = nativeInput && _finite(effective) && _finite(adjustedRate) &&
            (mult != 1.0f || bonus != 0.0f);
        // 補正後の打たれ強さから求めた傷の悪化率を rateUsed として、部位の更新処理へ渡す。
        const float rateUsed = applied ? (std::max)(0.0f, adjustedRate) : rate;

        if (!player)
        {
            static volatile LONG npcWoundSamples = 0;
            if (nativeInput && !part->robotLimb && _finite(dt) && dt > 0.0f)
                LogNpcInput("WOUND_RATE", stats, rate, rateUsed, applied, npcWoundSamples);
            return woundRatePartUpdateOriginal(part, dt, healFlesh, healRobot, rateUsed, age, robotWear);
        }

        const float fleshBefore = part->flesh;
        const float stunBefore = part->fleshStun;
        const float bandagingBefore = part->bandaging;
        const bool result = woundRatePartUpdateOriginal(
            part, dt, healFlesh, healRobot, rateUsed, age, robotWear);

        const float delta = part->flesh - fleshBefore;
        if ((delta > 0.0f || part->fleshStun < stunBefore) &&
            GetModifiers(stats).healRate != 1.0f)
        {
            static volatile LONG samples = 0;
            if (AllowNpcEquipmentSample(samples))
            {
                char healMessage[384];
                sprintf_s(healMessage, sizeof(healMessage),
                    "[ESE] HEAL_RATE_PART stats=%p part=%p type=%d side=%d"
                    " dt=%.8f healFlesh=%.8f healRobot=%.8f hpGain=%.8f stunRecovered=%.8f",
                    static_cast<void*>(stats), static_cast<void*>(part),
                    static_cast<int>(part->whatAmI), static_cast<int>(part->side),
                    dt, healFlesh, healRobot, delta, stunBefore - part->fleshStun);
                WriteLog(healMessage);
            }
        }
        DWORD& lastLog = delta < 0.0f ? woundRateLastLossLog : woundRateLastLog;
        const DWORD now = GetTickCount();
        if (part->robotLimb || !_finite(dt) || dt <= 0.0f ||
            (lastLog && now - lastLog < 500))
            return result;

        lastLog = now;
        const size_t callerRva = reinterpret_cast<size_t>(_ReturnAddress()) -
            reinterpret_cast<size_t>(toughnessModule);
        char message[640];
        sprintf_s(message, sizeof(message),
            "[ESE] TOUGHNESS_WOUND_UPDATE stats=%p part=%p type=%d side=%d"
            " base=%.6f mult=%.6f bonus=%.6f effective=%.6f"
            " rateIncoming=%.8f nativeRate=%.8f rateUsed=%.8f nativeInput=%d applied=%d callerRva=0x%IX"
            " dt=%.8f fleshBefore=%.8f fleshAfter=%.8f fleshDelta=%+.8f"
            " bandagingBefore=%.8f bandagingAfter=%.8f",
            static_cast<void*>(stats), static_cast<void*>(part),
            static_cast<int>(part->whatAmI), static_cast<int>(part->side),
            base, mult, bonus, effective, rate, nativeRate, rateUsed,
            nativeInput ? 1 : 0, applied ? 1 : 0, callerRva,
            dt, fleshBefore, part->flesh, delta, bandagingBefore, part->bandaging);
        WriteLog(message);
        return result;
    }

    typedef void (*StrengthWeaponSpeedFn)(CharStats*, float);
    StrengthWeaponSpeedFn strengthWeaponSpeedOriginal = NULL;
    const BYTE* strengthWeaponSpeedModule = NULL;
    __declspec(thread) DWORD strengthWeaponSpeedLastLog = 0;

    float StrengthWeaponSpeedFromXp(float xp, float xpMax, float env, float floor,
        float one, float equipmentSpeed)
    {
        const float penalty = (std::max)(0.0f, (std::min)(one, xp / xpMax));
        return (floor + (one - floor) * (env * (one - penalty))) * equipmentSpeed;
    }

    void StrengthWeaponSpeed_Hook(CharStats* self, float weight)
    {
        strengthWeaponSpeedOriginal(self, weight);

        if (!IsEnabled() || inspecting || !self->medical || !self->me ||
            !_finite(weight) || weight <= 0.0f)
            return;

        const Modifiers mods = GetModifiers(self);
        const bool player = self->me->isPlayerCharacter();
        const bool hasModifier = mods.strength != 1.0f || mods.strengthAdd != 0.0f;
        if (!player && !hasModifier)
            return;

        const float nativeStrength = self->strengthBase() * self->medical->getHealthStatModifier(
            STAT_STRENGTH, true, true, false, true, false, true);
        const float effective = nativeStrength * mods.strength + mods.strengthAdd;
        const float adjustedWeight = weight - (effective - nativeStrength);
        const float xp = self->weaponWeightXPMult;
        const float speedBefore = self->weaponWeightSpeedMult;
        const float equipmentSpeed = self->combatSpeedMultiplier;

        float xpMax, speedFloor, one;
        double envOffset;
        memcpy(&xpMax, strengthWeaponSpeedModule + 0x2132E84, sizeof(xpMax));
        memcpy(&speedFloor, strengthWeaponSpeedModule + 0x172287C, sizeof(speedFloor));
        memcpy(&one, strengthWeaponSpeedModule + 0x167B308, sizeof(one));
        memcpy(&envOffset, strengthWeaponSpeedModule + 0x1683440, sizeof(envOffset));

        if (!_finite(adjustedWeight) || !_finite(xp) || !_finite(xpMax) || xpMax <= 0.0f ||
            !_finite(speedFloor) || !_finite(one) || one != 1.0f || !_finite(envOffset) ||
            !_finite(equipmentSpeed) || !_finite(speedBefore) || !_finite(self->encumbranceMult))
            return;

        const float env = (std::min)(one, static_cast<float>(self->encumbranceMult + envOffset));
        const float nativeReplay = StrengthWeaponSpeedFromXp(
            xp, xpMax, env, speedFloor, one, equipmentSpeed);
        const float error = nativeReplay - speedBefore;
        // 装備重量による速度倍率を元の条件で再現できたときだけ補正後の値に置き換える。
        // 再現できない場合はゲームがすでに書いた倍率を使う。
        const bool formulaMatches = error >= -0.00001f && error <= 0.00001f;
        float adjustedXp = xp;
        bool applied = false;
        if (formulaMatches && hasModifier)
        {
            const float candidateXp = self->calculateWeaponWeightXPMult(adjustedWeight);
            const float candidateSpeed = StrengthWeaponSpeedFromXp(
                candidateXp, xpMax, env, speedFloor, one, equipmentSpeed);
            if (_finite(candidateXp) && _finite(candidateSpeed))
            {
                adjustedXp = candidateXp;
                // 補正後の筋力で求めた速度倍率を保存し、重い武器の攻撃・防御速度計算で使わせる。
                self->weaponWeightSpeedMult = candidateSpeed;
                applied = true;
            }
        }

        if (!player)
        {
            static volatile LONG npcWeaponSpeedSamples = 0;
            LogNpcInput("WEAPON_SPEED", self, speedBefore, self->weaponWeightSpeedMult,
                applied, npcWeaponSpeedSamples);
            return;
        }

        const DWORD now = GetTickCount();
        if (strengthWeaponSpeedLastLog && now - strengthWeaponSpeedLastLog < 750)
            return;
        strengthWeaponSpeedLastLog = now;

        const float speedCap = StrengthWeaponSpeedFromXp(
            0.0f, xpMax, env, speedFloor, one, equipmentSpeed);
        char message[640];
        sprintf_s(message, sizeof(message),
            "[ESE] STRENGTH_WEAPON_SPEED stats=%p weaponWeight=%.6f strengthBefore=%.6f mult=%.6f"
            " bonus=%.6f strengthAfter=%.6f nativeWeightFactor=%.6f adjustedWeightFactor=%.6f"
            " speedBefore=%.6f speedUsed=%.6f speedCap=%.6f encumbranceMult=%.6f gearSpeed=%.6f"
            " formulaMatches=%d applied=%d",
            static_cast<void*>(self), weight, nativeStrength, mods.strength, mods.strengthAdd,
            effective, xp, adjustedXp, speedBefore, self->weaponWeightSpeedMult, speedCap,
            self->encumbranceMult, equipmentSpeed, formulaMatches ? 1 : 0, applied ? 1 : 0);
        WriteLog(message);
    }

    bool RefreshIndoorWeaponWeightSpeed(CharStats* stats)
    {
        // 命令列を照合済みの既存フックを通し、ESEの筋力補正も通常と同じ経路で反映する。
        if (!strengthWeaponSpeedOriginal || !IsValidMultiplier(stats->weaponWeight))
            return false;

        StrengthWeaponSpeed_Hook(stats, stats->weaponWeight);
        return true;
    }

    void InstallStrengthWeaponSpeed()
    {
        const BYTE* module = reinterpret_cast<const BYTE*>(GetModuleHandleW(NULL));
        const BYTE speedEntry[] = { 0x40, 0x53, 0x48, 0x83, 0xEC, 0x50,
                                    0xC6, 0x44, 0x24, 0x38, 0x01 };
        const BYTE weightCall[] = { 0xE8, 0x6D, 0xC4, 0x7A, 0xFF };
        const BYTE speedStore[] = { 0xF3, 0x0F, 0x11, 0x83, 0x80, 0x01, 0x00, 0x00 };
        if (!module ||
            KenshiLib::GetRealAddress(&CharStats::calculateWeaponWeightXPMult) !=
                reinterpret_cast<intptr_t>(module + 0x882A10) ||
            memcmp(module + 0x882AD0, speedEntry, sizeof(speedEntry)) != 0 ||
            memcmp(module + 0x882B1A, weightCall, sizeof(weightCall)) != 0 ||
            memcmp(module + 0x882B8D, speedStore, sizeof(speedStore)) != 0)
        {
            WriteLog("[ESE] Strength weapon speed diagnostics skipped: unexpected code.");
            return;
        }

        strengthWeaponSpeedModule = module;
        InstallHook("Strength weapon speed diagnostics", reinterpret_cast<intptr_t>(module + 0x882AD0),
            reinterpret_cast<void*>(&StrengthWeaponSpeed_Hook), &strengthWeaponSpeedOriginal);
    }

    void InstallWoundRateUpdateDiagnostic()
    {
        const BYTE* const module = reinterpret_cast<const BYTE*>(GetModuleHandleW(NULL));
        const intptr_t target = KenshiLib::GetRealAddress(&WoundRatePart::update);
        const BYTE start[] = { 0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x81,
                               0xEC, 0x90, 0x00, 0x00, 0x00, 0x8B, 0x41, 0x08 };
        if (!module || target != reinterpret_cast<intptr_t>(module + 0x64EB30) ||
            memcmp(reinterpret_cast<const void*>(target), start, sizeof(start)) != 0)
        {
            WriteLog("[ESE] Toughness wound update diagnostics skipped: unexpected entry.");
            return;
        }

        if (InstallHook("Wound recovery and degeneration", target,
            reinterpret_cast<void*>(&WoundRatePartUpdate_Hook), &woundRatePartUpdateOriginal))
        {
            InterlockedExchange(&healRateEnabled, 1);
        }
    }

    float ReadToughnessForHit(CharStats* stats, const Damages* damage)
    {
        const float resistance = ToughnessDamage_Hook(stats);
        if (damage && criticalWound && criticalWound->input == damage &&
            (criticalTraceEnabled || (crossbowTraceEnabled && criticalWound->crossbowShot)))
        {
            ++criticalWound->reads;
            criticalWound->cut = damage->cut;
            criticalWound->blunt = damage->blunt;
            criticalWound->pierce = damage->pierce;
            criticalWound->stun = damage->extraStun;
            criticalWound->resistance = resistance;
        }
        if (damage && stats->me && stats->me->isPlayerCharacter())
        {
            const float cut = damage->cut;
            const float blunt = damage->blunt;
            const float pierce = damage->pierce;
            char message[384];
            sprintf_s(message, sizeof(message),
                "[ESE] TOUGHNESS_HIT stats=%p native=%.6f mult=%.6f bonus=%.6f resistance=%.6f"
                " cutBefore=%.6f cutAfterToughness=%.6f bluntBefore=%.6f bluntAfterToughness=%.6f"
                " pierceBefore=%.6f pierceAfterToughness=%.6f",
                static_cast<const void*>(stats), stats->_toughness * stats->ageMult,
                GetToughnessEquipmentMultiplier(stats), GetToughnessDamageBonus(stats), resistance,
                cut, cut - cut * resistance, blunt, blunt - blunt * resistance,
                pierce, pierce - pierce * resistance);
            WriteLog(message);
        }
        return resistance;
    }

    void InstallToughnessHitProbe()
    {
        unsigned char* const image = reinterpret_cast<unsigned char*>(GetModuleHandleW(NULL));
        if (!image || !ToughnessDamage_Original)
        {
            WriteLog("[ESE] Toughness hit diagnostics: prerequisite hook unavailable.");
            return;
        }

        unsigned char* const site = image + 0x65040D;
        const unsigned char expected[] = {
            0x49,0x8B,0x84,0x24,0xA8,0x01,0x00,0x00,0xF3,0x0F,0x10,0x80,
            0x90,0x00,0x00,0x00,0xF3,0x0F,0x59,0x40,0x34,0xF3,0x0F,0x59,
            0x05,0xAE,0x16,0x03,0x01,0xF3,0x41,0x0F,0x10,0xC9,0xF3,0x0F,
            0x5D,0xC1,0xF3,0x0F,0x11,0x44,0x24,0x30,0xF3,0x41,0x0F,0x10,
            0xCA,0xF3,0x0F,0x10,0x44,0x24,0x30,0xF3,0x0F,0x5F,0xC1,0xF3,
            0x0F,0x11,0x44,0x24,0x30,0xF3,0x0F,0x10,0x15,0x4E,0x29,0xAE,
            0x01,0xF3,0x0F,0x10,0x0D,0x42,0x29,0xAE,0x01,0xF3,0x0F,0x10,
            0x44,0x24,0x30,0xE8,0xF0,0x56,0x9C,0xFF
        };
        const unsigned char applyStart[] = { 0x0F,0x28,0xE8,0xF3,0x41,0x0F,0x10,0x17 };
        if (memcmp(site, expected, sizeof(expected)) != 0 ||
            memcmp(site + sizeof(expected), applyStart, sizeof(applyStart)) != 0)
        {
            WriteLog("[ESE] Toughness hit diagnostics: unexpected game instructions.");
            return;
        }

        // 防御側の能力値とダメージ情報を補助関数へ渡す。
        unsigned char relayCode[25] = {
            0x49,0x8B,0x8C,0x24,0xA8,0x01,0,0,0x49,0x8B,0xD7,0xFF,0x25,0,0,0,0
        };
        const ULONG_PTR destination = reinterpret_cast<ULONG_PTR>(&ReadToughnessForHit);
        memcpy(relayCode + 17, &destination, sizeof(destination));

        SYSTEM_INFO info;
        GetSystemInfo(&info);
        const ULONG_PTR step = info.dwAllocationGranularity;
        const ULONG_PTR aligned = reinterpret_cast<ULONG_PTR>(site) & ~(step - 1);
        unsigned char* relay = NULL;
        for (ULONG_PTR offset = step; offset <= 0x40000000; offset += step)
        {
            relay = static_cast<unsigned char*>(VirtualAlloc(
                reinterpret_cast<void*>(aligned + offset), sizeof(relayCode),
                MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
            if (relay) break;
        }
        if (!relay)
        {
            WriteLog("[ESE] Toughness hit diagnostics: relay allocation failed.");
            return;
        }

        memcpy(relay, relayCode, sizeof(relayCode));
        DWORD relayProtection;
        if (!VirtualProtect(relay, sizeof(relayCode), PAGE_EXECUTE_READ, &relayProtection) ||
            !FlushInstructionCache(GetCurrentProcess(), relay, sizeof(relayCode)))
        {
            VirtualFree(relay, 0, MEM_RELEASE);
            WriteLog("[ESE] Toughness hit diagnostics: relay initialization failed.");
            return;
        }

        unsigned char replacement[sizeof(expected)];
        memset(replacement, 0x90, sizeof(replacement));
        replacement[0] = 0xE8;
        const LONG displacement = static_cast<LONG>(
            reinterpret_cast<LONG_PTR>(relay) - reinterpret_cast<LONG_PTR>(site + 5));
        memcpy(replacement + 1, &displacement, sizeof(displacement));

        DWORD oldProtection;
        if (!VirtualProtect(site, sizeof(replacement), PAGE_EXECUTE_READWRITE, &oldProtection))
        {
            VirtualFree(relay, 0, MEM_RELEASE);
            WriteLog("[ESE] Toughness hit diagnostics: game code is not writable.");
            return;
        }
        memcpy(site, replacement, sizeof(replacement));
        const BOOL flushed = FlushInstructionCache(GetCurrentProcess(), site, sizeof(replacement));
        if (!flushed)
        {
            memcpy(site, expected, sizeof(expected));
            FlushInstructionCache(GetCurrentProcess(), site, sizeof(expected));
        }
        DWORD ignored;
        VirtualProtect(site, sizeof(replacement), oldProtection, &ignored);
        if (!flushed) VirtualFree(relay, 0, MEM_RELEASE);

        WriteLog(flushed
            ? "[ESE] Toughness hit diagnostics installed at RVA 0x65040D."
            : "[ESE] Toughness hit diagnostics: instruction cache flush failed.");
    }

    void InstallToughnessHooks()
    {
        const BYTE* module = reinterpret_cast<const BYTE*>(GetModuleHandleW(NULL));
        const intptr_t damage = KenshiLib::GetRealAddress(
            &CharStats::calculateToughnessDamageResistanceMult);
        const intptr_t wounds = KenshiLib::GetRealAddress(
            &CharStats::calculateToughnessWoundDegenerationRate);
        if (!module || damage != reinterpret_cast<intptr_t>(module + 0x643CE0) ||
            wounds != reinterpret_cast<intptr_t>(module + 0x6431E0))
        {
            WriteLog("[ESE] Toughness effect hooks skipped: unexpected function addresses.");
            return;
        }

        const BYTE damageStart[] = {
            0xF3, 0x0F, 0x10, 0x05, 0x20, 0x76, 0x03, 0x01,
            0xF3, 0x0F, 0x10, 0x89, 0x90, 0x00, 0x00, 0x00
        };
        const BYTE woundStart[] = {
            0xF3, 0x0F, 0x10, 0x81, 0x90, 0x00, 0x00, 0x00,
            0xF3, 0x0F, 0x10, 0x15, 0xD4, 0xFB, 0xAE, 0x01
        };
        if (memcmp(reinterpret_cast<const void*>(damage), damageStart, sizeof(damageStart)) != 0 ||
            memcmp(reinterpret_cast<const void*>(wounds), woundStart, sizeof(woundStart)) != 0)
        {
            WriteLog("[ESE] Toughness effect hooks skipped: executable bytes differ.");
            return;
        }

        toughnessModule = module;
        const bool damageInstalled = InstallHook("Toughness damage resistance", damage,
            reinterpret_cast<void*>(&ToughnessDamage_Hook), &ToughnessDamage_Original);
        const bool woundsInstalled = InstallHook("Toughness wound degeneration", wounds,
            reinterpret_cast<void*>(&ToughnessWounds_Hook), &ToughnessWounds_Original);
        if (damageInstalled && woundsInstalled)
        {
            InterlockedExchange(&toughnessEffectsEnabled, 1);
            InstallToughnessHitProbe();
        }
    }

    typedef void (*ToughnessMainInfoFn)(CharStats*, DatapanelGUI*, int, bool);
    typedef DataPanelLine* (*ToughnessStatRowFn)(
        DatapanelGUI*, const std::string&, const std::string&, int);

    ToughnessMainInfoFn ToughnessMainInfo_Original = NULL;
    ToughnessStatRowFn ToughnessStatRow_Original = NULL;
    volatile LONG toughnessDisplayLogCount = 0;

    struct ToughnessDisplayContext
    {
        CharStats* stats;
        DatapanelGUI* panel;
        DataPanelLine* tooltipRows[STAT_END];
        float multiplier;
        bool hasDexterityTotal;
        int dexterityTotal;
    };

    __declspec(thread) ToughnessDisplayContext toughnessDisplay = {};

    class ToughnessDisplayScope
    {
        ToughnessDisplayContext previous;

    public:
        ToughnessDisplayScope(CharStats* stats, DatapanelGUI* panel)
            : previous(toughnessDisplay)
        {
            ToughnessDisplayContext context = {};
            toughnessDisplay = context;
            toughnessDisplay.stats = stats;
            toughnessDisplay.panel = panel;
            toughnessDisplay.multiplier = GetToughnessEquipmentMultiplier(stats);
        }

        ~ToughnessDisplayScope()
        {
            toughnessDisplay = previous;
        }
    };

    typedef void (*AthleticsMainBarFn)(ForgottenGUI*);
    AthleticsMainBarFn AthleticsMainBar_Original = NULL;
    volatile LONG athleticsFixedHudLogCount = 0;


    bool IsAthleticsMainBarLabel(const std::string& value)
    {
        std::string label = StripTooltipColour(value);
        const size_t first = label.find_first_not_of(" \t");
        const size_t last = label.find_last_not_of(" \t:");
        if (first == std::string::npos || last == std::string::npos || last < first)
            return false;

        label = label.substr(first, last - first + 1);
        const char* const japanese =
            "\xE9\x81\x8B\xE5\x8B\x95\xE8\x83\xBD\xE5\x8A\x9B";
        const char* const japaneseWithColon =
            "\xE9\x81\x8B\xE5\x8B\x95\xE8\x83\xBD\xE5\x8A\x9B\xEF\xBC\x9A";
        return label == japanese || label == japaneseWithColon || label == "Athletics" ||
               MatchesGameLabel(label, GetTooltipLanguage(), "Athletics") ||
               label == "\xE5\xA5\x94\xE8\xB7\x91" || label == "\xE5\xA5\x94\xE8\xB7\x91\xEF\xBC\x9A" || label == "\xE8\xBF\x90\xE5\x8A\xA8\xE6\x8A\x80\xE8\x83\xBD" || label == "\xE8\xBF\x90\xE5\x8A\xA8\xE6\x8A\x80\xE8\x83\xBD\xEF\xBC\x9A";
    }

    volatile LONG meleeHudFormatLogCount = 0;

    StatsEnumerated GetMeleeHudRowStat(const void* caller)
    {
        if (!meleeHudModule)
            return STAT_NONE;
        if (caller == meleeHudModule + 0x8926D3)
            return STAT_MELEE_ATTACK;
        if (caller == meleeHudModule + 0x892D69)
            return STAT_MELEE_DEFENCE;
        return STAT_NONE;
    }

    bool FormatMeleeHudValue(DatapanelGUI* panel, StatsEnumerated stat,
        const std::string& originalText, std::string& output)
    {
        if (!activeMeleeHud || !meleeHudModule || panel != toughnessDisplay.panel)
            return false;

        if (stat != STAT_MELEE_ATTACK && stat != STAT_MELEE_DEFENCE)
            return false;

        const bool attack = stat == STAT_MELEE_ATTACK;
        const MeleeHudValue& value = attack ? activeMeleeHud->attack : activeMeleeHud->defence;
        const double native = value.nativeValue;
        const double effective = value.effectiveValue;
        if (!value.seen || native == effective || !_finite(native) || !_finite(effective) ||
            native < INT_MIN || native > INT_MAX || effective < INT_MIN || effective > INT_MAX)
            return false;

        const int shownNative = static_cast<int>(native);
        const int shown = static_cast<int>(effective);
        const std::string plain = StripTooltipColour(originalText);
        char* end = NULL;
        if (std::strtol(plain.c_str(), &end, 10) != shown || end == plain.c_str())
            return false;

        long vanillaDelta = 0;
        const size_t open = plain.find('(');
        if (open != std::string::npos)
        {
            const std::string suffix = StripTooltipColour(plain.substr(open + 1));
            vanillaDelta = std::strtol(suffix.c_str(), &end, 10);
            if (end == suffix.c_str() || *end != ')')
                return false;
        }

        const double displayedBase = static_cast<double>(shownNative) - vanillaDelta;
        if (displayedBase < INT_MIN || displayedBase > INT_MAX ||
            static_cast<double>(shown) - displayedBase < INT_MIN ||
            static_cast<double>(shown) - displayedBase > INT_MAX)
            return false;

        const int base = static_cast<int>(displayedBase);
        output = activeMeleeHud->stats->formatWholeStatStringWithBonuses(base, shown);
        if (InterlockedIncrement(&meleeHudFormatLogCount) <= 24)
        {
            char message[176];
            sprintf_s(message, sizeof(message),
                "[ESE] MELEE_HUD_FORMAT stat=%s base=%d shown=%d delta=%d",
                attack ? "attack" : "defence", base, shown, shown - base);
            WriteLog(message);
        }
        return true;
    }

    volatile LONG athleticsCaptionWriteCount = 0;

    bool IsMedicHudLabel(const std::string& text)
    {
        std::string plain = StripTooltipColour(text);
        const size_t first = plain.find_first_not_of(" \t");
        const size_t last = plain.find_last_not_of(" \t:");
        if (first == std::string::npos || last == std::string::npos || last < first)
            return false;

        plain = plain.substr(first, last - first + 1);
        const char* const firstAid = "\xE5\xBF\x9C\xE6\x80\xA5\xE5\x87\xA6\xE7\xBD\xAE";
        const char* const medic = "\xE5\x8C\xBB\xE7\x99\x82";
        const char* const fullColon = "\xEF\xBC\x9A";
        const TooltipLanguage language = GetTooltipLanguage();
        return plain == firstAid || plain == medic ||
            plain == std::string(firstAid) + fullColon ||
            plain == std::string(medic) + fullColon ||
            plain == "First Aid" || plain == "Field Medic" || plain == "Medic" ||
            MatchesGameLabel(plain, language, "First Aid") ||
            MatchesGameLabel(plain, language, "First aid") ||
            MatchesGameLabel(plain, language, "Field medic") ||
            MatchesGameLabel(plain, language, "Field Medic") ||
            MatchesGameLabel(plain, language, "Medic") ||
               plain == "\xE6\x80\xA5\xE6\x95\x91" || plain == "\xE6\x80\xA5\xE6\x95\x91\xEF\xBC\x9A" || plain == "\xE6\x88\x98\xE5\x9C\xB0\xE5\x8C\xBB\xE7\x94\x9F" || plain == "\xE6\x88\x98\xE5\x9C\xB0\xE5\x8C\xBB\xE7\x94\x9F\xEF\xBC\x9A";
    }

    volatile LONG medicHudLogCount = 0;

    void UpdateMedicHudRow(CharStats* stats, DataPanelLine* row)
    {
        float nativeSkill, effectiveSkill, multiplier, bonus;
        if (!GetMedicDiagnosticValues(stats, nativeSkill, effectiveSkill, multiplier, bonus))
            return;

        const std::string plain = StripTooltipColour(row->s2);
        char* tail = NULL;
        const long base = std::strtol(plain.c_str(), &tail, 10);
        if (tail == plain.c_str())
            return;
        while (*tail == ' ' || *tail == '\t')
            ++tail;
        if (*tail || base < 0 || base > 100000 ||
            effectiveSkill < -100000.0f || effectiveSkill > 100000.0f)
            return;

        // ゲーム側で作った表示文に、ESE補正後の値がすでに含まれている場合がある。
        if (nativeSkill < -100000.0f || nativeSkill > 100000.0f)
            return;

        const int nativeShown = static_cast<int>(nativeSkill);
        const int shown = static_cast<int>(effectiveSkill);
        const std::string text = multiplier == 1.0f && bonus == 0.0f ? row->s2 :
            stats->formatWholeStatStringWithBonuses(nativeShown, shown);
        const MyGUI::UString caption(text);
        if (row->w2->getCaption() == caption)
            return;

        row->w2->setCaption(caption);
        if (InterlockedIncrement(&medicHudLogCount) <= 30)
        {
            char message[192];
            sprintf_s(message, sizeof(message),
                "[ESE] MEDIC_HUD base=%ld shown=%d mult=%.4f bonus=%.4f",
                static_cast<long>(nativeShown), multiplier == 1.0f && bonus == 0.0f ? static_cast<int>(base) : shown,
                multiplier, bonus);
            WriteLog(message);
        }
    }

    // 左下HUDに運動能力の補正値を出す経路。能力ウィンドウの一覧は unmodified の値を使い、
    // 走行速度は SpeedInterpolation_Hook 側で補正する。
    void AthleticsMainBar_Hook(ForgottenGUI* gui)
    {
        AthleticsMainBar_Original(gui);
        MainBarGUI* const self = gui->mainbar;
        if (!self)
            return;

        Character* const selected = gui->getSelectedObject().getCharacter();
        for (auto panelEntry = self->datapanels.begin();
            panelEntry != self->datapanels.end(); ++panelEntry)
        {
            DatapanelGUI* const panel = panelEntry->second;
            if (!panel)
                continue;

            for (auto page = panel->content.begin(); page != panel->content.end(); ++page)
            {
                for (auto entry = page->second.begin(); entry != page->second.end(); ++entry)
                {
                    DataPanelLine* const row = entry->second;
                    if (!row || !row->w2 || !row->w2->getVisible())
                        continue;

                    const bool athletics =
                        IsAthleticsMainBarLabel(row->s1) || IsAthleticsMainBarLabel(entry->first);
                    const bool medic =
                        IsMedicHudLabel(row->s1) || IsMedicHudLabel(entry->first);
                    if (!athletics && !medic)
                        continue;

                    Character* actor = panel->getObject().getCharacter();
                    if (!actor)
                        actor = selected;
                    if (!actor)
                        continue;

                    CharStats* const stats = actor->getStats();
                    if (!stats)
                        continue;
                    if (medic)
                    {
                        UpdateMedicHudRow(stats, row);
                        continue;
                    }

                    const double base = stats->_athletics;
                    if (!_finite(base) || base < 0.0 || base > INT_MAX)
                        return;

                    const double effective = ApplyAthleticsDisplay(stats, stats->_athletics,
                        "AthleticsFixedHUD", &athleticsFixedHudLogCount);
                    if (!_finite(effective) || effective < 0.0 || effective > INT_MAX)
                        return;

                    const int shownBase = static_cast<int>(base);
                    const int shown = static_cast<int>(effective);
                    const std::string text = shown == shownBase ? row->s2 :
                        stats->formatWholeStatStringWithBonuses(shownBase, shown);
                    const MyGUI::UString caption(text);
                    if (row->w2->getCaption() != caption)
                    {
                        const bool wasNative =
                            row->w2->getCaption() == MyGUI::UString(row->s2);
                        row->w2->setCaption(caption);
                        if (InterlockedIncrement(&athleticsCaptionWriteCount) <= 20)
                        {
                            char message[176];
                            sprintf_s(message, sizeof(message),
                                "[ESE] ATHLETICS_GUI_END base=%d shown=%d previousWasNative=%d",
                                shownBase, shown, wasNative ? 1 : 0);
                            WriteLog(message);
                        }
                    }
                    continue;
                }
            }
        }
    }

    void InstallAthleticsFixedHudHook()
    {
        InstallHook("Athletics GUI end caption", KenshiLib::GetRealAddress(&ForgottenGUI::update),
            reinterpret_cast<void*>(&AthleticsMainBar_Hook), &AthleticsMainBar_Original);
    }

    void ToughnessMainInfo_Hook(CharStats* self, DatapanelGUI* panel,
        int category, bool combatMode)
    {
        ToughnessDisplayScope scope(self, panel);
        MeleeHudValues meleeValues = {};
        meleeValues.stats = self;
        ProbeScope<MeleeHudValues> meleeScope(activeMeleeHud, &meleeValues);
        ToughnessMainInfo_Original(self, panel, category, combatMode);
    }

    DataPanelLine* ToughnessStatRow_Hook(DatapanelGUI* self,
        const std::string& label, const std::string& value, int category)
    {
        const StatsEnumerated meleeStat = GetMeleeHudRowStat(_ReturnAddress());
        if (meleeStat != STAT_NONE && self == toughnessDisplay.panel && activeMeleeHud)
        {
            std::string formatted;
            const bool hasFormatted = FormatMeleeHudValue(self, meleeStat, value, formatted);
            DataPanelLine* const row = ToughnessStatRow_Original(
                self, label, hasFormatted ? formatted : value, category);
            const MeleeHudValue& melee = meleeStat == STAT_MELEE_ATTACK ?
                activeMeleeHud->attack : activeMeleeHud->defence;
            if (melee.seen)
                toughnessDisplay.tooltipRows[meleeStat] = row;
            return row;
        }

        CharStats* const stats = toughnessDisplay.stats;
        if (!stats || self != toughnessDisplay.panel)
            return ToughnessStatRow_Original(self, label, value, category);

        std::string plain = StripTooltipColour(label);
        const std::string fullColon = "\xEF\xBC\x9A";
        if (plain.size() >= fullColon.size() &&
            plain.compare(plain.size() - fullColon.size(), fullColon.size(), fullColon) == 0)
            plain.erase(plain.size() - fullColon.size());
        const size_t last = plain.find_last_not_of(" \t:");
        if (last != std::string::npos)
            plain.erase(last + 1);

        const TooltipLanguage language = GetTooltipLanguage();
        const bool dexterity = plain == "Dexterity" || plain == "DEXTERITY" ||
            plain == "\xE5\x99\xA8\xE7\x94\xA8\xE3\x81\x95" ||
            MatchesGameLabel(plain, language, "Dexterity") ||
            MatchesGameLabel(plain, language, "DEXTERITY");
        const bool dodge = plain == "Dodge" || plain == "DODGE" ||
            plain == "\xE5\x9B\x9E\xE9\x81\xBF" ||
            MatchesGameLabel(plain, language, "Dodge") ||
            MatchesGameLabel(plain, language, "DODGE");
        if (dexterity || dodge)
        {
            DataPanelLine* const row = ToughnessStatRow_Original(self, label, value, category);
            toughnessDisplay.tooltipRows[dexterity ? STAT_DEXTERITY : STAT_DODGE] = row;
            if (dexterity)
            {
                // ゲーム本来の負傷補正も含め、HUDと同じ整数値を表示する。
                const std::string shown = StripTooltipColour(value);
                char* end = NULL;
                const long total = std::strtol(shown.c_str(), &end, 10);
                toughnessDisplay.hasDexterityTotal = end != shown.c_str() &&
                    (*end == '\0' || *end == ' ' || *end == '(');
                if (toughnessDisplay.hasDexterityTotal)
                    toughnessDisplay.dexterityTotal = static_cast<int>(total);
            }
            return row;
        }

        const char* const japanese =
            "\xE6\x89\x93\xE3\x81\x9F\xE3\x82\x8C\xE5\xBC\xB7\xE3\x81\x95";
        if (plain != japanese && plain != "Toughness" && plain != "TOUGHNESS" &&
            !MatchesGameLabel(plain, language, "Toughness") &&
            !MatchesGameLabel(plain, language, "TOUGHNESS"))
            return ToughnessStatRow_Original(self, label, value, category);

        const float multiplier = toughnessDisplay.multiplier;
        const float bonus = GetToughnessDamageBonus(stats);
        if (multiplier == 1.0f && bonus == 0.0f)
            return ToughnessStatRow_Original(self, label, value, category);

        const double base = stats->toughness();
        const double adjustedValue = base * multiplier + bonus;
        const double effective = adjustedValue < 0.0 ? 0.0 : adjustedValue;
        if (!_finite(base) || !_finite(effective) ||
            base < 0.0 || base > INT_MAX || effective < 0.0 || effective > INT_MAX)
            return ToughnessStatRow_Original(self, label, value, category);

        const int displayedBase = static_cast<int>(base);
        const int displayedEffective = static_cast<int>(effective);
        const std::string adjusted = stats->formatWholeStatStringWithBonuses(
            displayedBase, displayedEffective);
        DataPanelLine* const row =
            ToughnessStatRow_Original(self, label, adjusted, category);
        toughnessDisplay.tooltipRows[STAT_TOUGHNESS] = row;

        const LONG count = InterlockedIncrement(&toughnessDisplayLogCount);
        if (count <= 20)
        {
            char message[224];
            sprintf_s(message, sizeof(message),
                "[ESE] TOUGHNESSHUD base=%.4f multiplier=%.4f bonus=%.4f effective=%.4f shown=%d",
                base, multiplier, bonus, effective, displayedEffective);
            WriteLog(message);
        }
        return row;
    }

    void CaptureMainHudStatTooltip(
        DataPanelLine* row, const lektor<StringPair>& lines)
    {
        if (!row || !toughnessDisplay.stats || !IsStatTooltipEnabled())
            return;

        const StatsEnumerated stats[] = {
            STAT_MELEE_ATTACK, STAT_MELEE_DEFENCE, STAT_DEXTERITY, STAT_TOUGHNESS, STAT_DODGE
        };
        for (size_t i = 0; i < sizeof(stats) / sizeof(stats[0]); ++i)
        {
            const StatsEnumerated stat = stats[i];
            if (row != toughnessDisplay.tooltipRows[stat])
                continue;

            const bool useHudTotal = stat == STAT_DEXTERITY && toughnessDisplay.hasDexterityTotal;
            CaptureStatTooltip(toughnessDisplay.stats, stat, lines, stat != STAT_DEXTERITY,
                useHudTotal ? &toughnessDisplay.dexterityTotal : NULL);
            return;
        }
    }

    void InstallToughnessDisplayHooks()
    {
        const bool rowInstalled = InstallHook("Toughness HUD row",
            KenshiLib::GetRealAddress(&DatapanelGUI::setLineStatInfo),
            reinterpret_cast<void*>(&ToughnessStatRow_Hook), &ToughnessStatRow_Original);
        if (rowInstalled)
        {
            InstallHook("Toughness HUD context",
                KenshiLib::GetRealAddress(&CharStats::getGUIDataForMainInfo),
                reinterpret_cast<void*>(&ToughnessMainInfo_Hook), &ToughnessMainInfo_Original);
        }
    }

    typedef float (*MartialArtsFn)(const CharStats*, bool);
    MartialArtsFn MartialArts_Original = NULL;
    volatile LONG martialArtsLogCount = 0;

    __declspec(thread) DWORD martialArtsBonusLogTick = 0;

    float MartialArts_Hook(const CharStats* self, bool bonuses)
    {
        const float original = MartialArts_Original(self, bonuses);
        if (!bonuses || !self || !self->me)
            return original;

        for (size_t i = 0; i < configuredStatCount; ++i)
        {
            if (configuredStats[i].stat != STAT_MARTIALARTS)
                continue;

            const Modifiers mods = GetModifiers(self);
            const float multiplier = mods.configured[i];
            const float bonus = mods.flatBonus[STAT_MARTIALARTS];
            const float base = self->unarmed;
            if (bonus == 0.0f && (multiplier == 1.0f || base <= 0.0f))
                return original;

            const BYTE* const module =
                reinterpret_cast<const BYTE*>(GetModuleHandleW(NULL));
            if (!module)
                return original;

            float low;
            float high;
            memcpy(&low, module + 0x16875D8, sizeof(low));
            memcpy(&high, module + 0x167B308, sizeof(high));
            const float encumbranceFactor =
                low + (high - low) * self->encumbranceMult;
            const float scale = self->me->getAge0to1() * encumbranceFactor;

            const float scaledSkill = base * multiplier + bonus;
            const float skill = bonus != 0.0f && scaledSkill < 0.0f ? 0.0f : scaledSkill;
            const float delta = (skill - base) * scale;
            const float adjusted = original + delta;
            if (!_finite(scaledSkill) || !_finite(adjusted) || !_finite(scale) || scale < 0.0f)
                return original;

            const LONG count = InterlockedIncrement(&martialArtsLogCount);
            const DWORD now = GetTickCount();
            const bool sampleBonus = bonus != 0.0f &&
                (!martialArtsBonusLogTick || now - martialArtsBonusLogTick >= 1000);
            if (sampleBonus || count <= 20 || count % 5000 == 0)
            {
                if (sampleBonus)
                    martialArtsBonusLogTick = now;

                char message[320];
                sprintf_s(message, sizeof(message),
                    "[ESE] MARTIALARTSCOMBAT stats=%p skillBefore=%.4f mult=%.4f bonus=%.4f skillAfter=%.4f scale=%.4f attackBefore=%.4f attackAfter=%.4f",
                    static_cast<const void*>(self), base, multiplier, bonus, skill,
                    scale, original, adjusted);
                WriteLog(message);
            }
            return adjusted;
        }

        return original;
    }

    void InstallMartialArtsHook()
    {
        const BYTE* module = reinterpret_cast<const BYTE*>(GetModuleHandleW(NULL));
        const intptr_t unarmed = KenshiLib::GetRealAddress(&CharStats::getMeleeAttack_unarmed);
        const intptr_t melee = KenshiLib::GetRealAddress(&CharStats::getMeleeAttack);
        if (!module || unarmed != reinterpret_cast<intptr_t>(module + 0x883F30) ||
            melee != reinterpret_cast<intptr_t>(module + 0x884010))
        {
            WriteLog("[ESE] Martial arts combat hook skipped: unexpected function addresses.");
            return;
        }

        const BYTE* const thunk = module + 0x3FF53;
        if (thunk[0] != 0xE9)
        {
            WriteLog("[ESE] Martial arts combat hook skipped: unexpected unarmed jump.");
            return;
        }

        LONG offset;
        memcpy(&offset, thunk + 1, sizeof(offset));
        if (reinterpret_cast<intptr_t>(thunk + 5) + offset != unarmed)
        {
            WriteLog("[ESE] Martial arts combat hook skipped: unarmed branch points elsewhere.");
            return;
        }

        if (InstallHook("Martial arts combat", unarmed,
            reinterpret_cast<void*>(&MartialArts_Hook), &MartialArts_Original))
        {
            InterlockedExchange(&martialArtsEnabled, 1);
        }
    }

    typedef void (*SetRobotLimbFn)(RobotLimbs*, RobotLimbs::Limb, LimbState, Item*);
    typedef void (*LoadRobotLimbsFn)(RobotLimbs*, GameData*);
    typedef void (*RobotLimbTooltipFn)(RobotLimbItem*, TooltipLines&);
    SetRobotLimbFn SetRobotLimb_Original = NULL;
    LoadRobotLimbsFn LoadRobotLimbs_Original = NULL;
    RobotLimbTooltipFn RobotLimbTooltip_Original = NULL;

    void RefreshAfterLimbChange(RobotLimbs* limbs, const char* source, float previous)
    {
        Character* const owner = limbs->character;
        if (owner && owner->medical.robotLimbs == limbs)
            RefreshAfterAccessoryChange(owner, source, previous);
    }

    void SetRobotLimb_Hook(RobotLimbs* self, RobotLimbs::Limb slot,
        LimbState state, Item* item)
    {
        const float previous = CaptureIndoorAccessorySpeed(self->character);
        SetRobotLimb_Original(self, slot, state, item);
        // 着脱後の義肢スロットを読み直し、所有者の装備補正を更新する。
        // 元の着脱処理より先に集計すると、外した義肢をまだ装着中として拾ってしまう。
        RefreshAfterLimbChange(self, "setRobotLimb", previous);
    }

    void LoadRobotLimbs_Hook(RobotLimbs* self, GameData* state)
    {
        const float previous = CaptureIndoorAccessorySpeed(self->character);
        LoadRobotLimbs_Original(self, state);
        // セーブから復元された義肢を読み直し、所有者の装備補正を更新する。
        // ロード前のスロットには保存内容が反映されていないため、復元後に集計する。
        RefreshAfterLimbChange(self, "loadRobotLimbs", previous);
    }

    void RobotLimbTooltip_Hook(RobotLimbItem* self, TooltipLines& lines)
    {
        RobotLimbTooltip_Original(self, lines);
        // 義肢のアイテムデータを装備ツールチップの共通処理へ渡し、補正欄を追加する。
        AppendEquipmentTooltip(self, lines, "Prosthetic");
    }

    void InstallProstheticsHooks()
    {
        const bool change = InstallHook("Prosthetic equipment change",
            KenshiLib::GetRealAddress(&RobotLimbs::setLimb),
            reinterpret_cast<void*>(&SetRobotLimb_Hook), &SetRobotLimb_Original);
        const bool load = InstallHook("Prosthetic equipment load",
            KenshiLib::GetRealAddress(&RobotLimbs::load),
            reinterpret_cast<void*>(&LoadRobotLimbs_Hook), &LoadRobotLimbs_Original);
        if (!change || !load)
            return;

        InterlockedExchange(&prostheticsEnabled, 1);
        WriteLog("[ESE] Prosthetic equipment modifiers ENABLED.");
        InstallHook("Prosthetic tooltip",
            KenshiLib::GetRealAddress(&RobotLimbItem::_NV_getTooltipData2),
            reinterpret_cast<void*>(&RobotLimbTooltip_Hook), &RobotLimbTooltip_Original);
    }

    void InstallAccessoryHooks()
    {
        const bool equip = InstallHook(
            "Character equipItem",
            KenshiLib::GetRealAddress(&Character::_NV_equipItem),
            reinterpret_cast<void*>(&EquipItem_Hook),
            &EquipItem_Original);

        const bool unequip = InstallHook(
            "Character unequipItem",
            KenshiLib::GetRealAddress(&Character::_NV_unequipItem),
            reinterpret_cast<void*>(&UnequipItem_Hook),
            &UnequipItem_Original);

        if (!equip || !unequip)
        {
            WriteLog("[ESE] Backpack and belt modifiers DISABLED due to hook failure.");
            return;
        }

        InterlockedExchange(&accessoryEquipmentEnabled, 1);
        WriteLog("[ESE] Backpack and belt modifiers ENABLED.");

        InstallHook(
            "Backpack tooltip",
            KenshiLib::GetRealAddress(&ContainerItem::_NV_getTooltipData2),
            reinterpret_cast<void*>(&BackpackTooltip_Hook),
            &BackpackTooltip_Original);

        InstallHook(
            "Belt tooltip",
            KenshiLib::GetRealAddress(&Item::_NV_getTooltipData2),
            reinterpret_cast<void*>(&BeltTooltip_Hook),
            &BeltTooltip_Original);
    }

    void InstallTooltipHooks()
    {
        int installed = 0;

        if (InstallHook(
            "Armour tooltip",
            KenshiLib::GetRealAddress(
                &Armour::_NV_getTooltipData2),
            reinterpret_cast<void*>(&ArmourTooltip_Hook),
            &ArmourTooltip_Original))
        {
            ++installed;
        }

        if (InstallHook(
            "Sword tooltip",
            KenshiLib::GetRealAddress(
                &Sword::_NV_getTooltipData2),
            reinterpret_cast<void*>(&SwordTooltip_Hook),
            &SwordTooltip_Original))
        {
            ++installed;
        }

        if (InstallHook(
            "Crossbow tooltip",
            KenshiLib::GetRealAddress(
                &Crossbow::_NV_getTooltipData1),
            reinterpret_cast<void*>(&CrossbowTooltip_Hook),
            &CrossbowTooltip_Original))
        {
            ++installed;
        }

        char message[128];

        sprintf_s(
            message,
            sizeof(message),
            "[ESE] Tooltip hook initialization completed: %d/3",
            installed
        );

        WriteLog(message);

        if (installed == 3)
        {
            InterlockedExchange(&tooltipEnabled, 1);

            WriteLog("[ESE] Equipment tooltips ENABLED.");
        }
        else
        {
            WriteLog(
                "[ESE] Equipment tooltips DISABLED due to hook failure."
            );
        }
    }
}

#include <string.h>

namespace
{
    float ReadEngineeringSpeedInput(const CharStats* stats)
    {
        const float native = stats->engineer;
        const float modified = stats->getStat(STAT_ENGINEERING, false);
        const float effective = _finite(modified) ? modified : native;

        static volatile LONG lastSample = 0;
        const DWORD now = GetTickCount();
        const LONG previous = InterlockedCompareExchange(&lastSample, 0, 0);
        if (now - static_cast<DWORD>(previous) >= 250 &&
            InterlockedCompareExchange(&lastSample, static_cast<LONG>(now), previous) == previous)
        {
            char message[192];
            sprintf_s(message, sizeof(message),
                "[ESE] ENGINEERING_SPEED_INPUT stats=%p native=%.6f effective=%.6f",
                static_cast<const void*>(stats), native, effective);
            WriteLog(message);
        }
        // 装備補正込みのエンジニア値を、建築の作業速度計算に返す。
        return effective;
    }

    void InstallEngineeringSpeedInput()
    {
        unsigned char* const image =
            reinterpret_cast<unsigned char*>(GetModuleHandleW(NULL));
        if (!image)
        {
            WriteLog("[ESE] Engineering speed input: executable module unavailable.");
            return;
        }

        unsigned char* const site = image + 0x34A50C;
        const unsigned char original[] = { 0xF3, 0x0F, 0x10, 0x89, 0xCC, 0, 0, 0 };
        const unsigned char messageKind[] = { 0xC7, 0x45, 0x8F, 0x0B, 0, 0, 0 };
        const unsigned char messageNumber[] = { 0xF3, 0x0F, 0x11, 0x75, 0xDB };
        if (memcmp(site, original, sizeof(original)) != 0 ||
            memcmp(image + 0x34A587, messageKind, sizeof(messageKind)) != 0 ||
            memcmp(image + 0x34A5E2, messageNumber, sizeof(messageNumber)) != 0)
        {
            WriteLog("[ESE] Engineering speed input: unexpected game instructions.");
            return;
        }

        SYSTEM_INFO info;
        GetSystemInfo(&info);
        const ULONG_PTR granularity = info.dwAllocationGranularity;
        const ULONG_PTR alignedSite = reinterpret_cast<ULONG_PTR>(site) & ~(granularity - 1);
        const SIZE_T relaySize = 14;
        unsigned char* relay = NULL;
        for (ULONG_PTR offset = granularity; offset <= 0x40000000; offset += granularity)
        {
            relay = static_cast<unsigned char*>(VirtualAlloc(
                reinterpret_cast<void*>(alignedSite + offset), relaySize,
                MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
            if (relay) break;
        }
        if (!relay)
        {
            WriteLog("[ESE] Engineering speed input: nearby allocation failed.");
            return;
        }

        // C++の補助関数へ末尾ジャンプする。補助関数からは site + 5 に戻る。
        unsigned char relayCode[14] = { 0xFF, 0x25, 0, 0, 0, 0 };
        const ULONG_PTR destination = reinterpret_cast<ULONG_PTR>(&ReadEngineeringSpeedInput);
        memcpy(relayCode + 6, &destination, sizeof(destination));
        memcpy(relay, relayCode, sizeof(relayCode));

        DWORD relayProtection;
        if (!VirtualProtect(relay, relaySize, PAGE_EXECUTE_READ, &relayProtection) ||
            !FlushInstructionCache(GetCurrentProcess(), relay, relaySize))
        {
            VirtualFree(relay, 0, MEM_RELEASE);
            WriteLog("[ESE] Engineering speed input: relay initialization failed.");
            return;
        }

        // 中継コードを call で呼び、movaps xmm1,xmm0 で戻り値を移す。元の計算は xmm1 を参照する。
        unsigned char replacement[] = { 0xE8, 0, 0, 0, 0, 0x0F, 0x28, 0xC8 };
        const LONG displacement = static_cast<LONG>(
            reinterpret_cast<LONG_PTR>(relay) - reinterpret_cast<LONG_PTR>(site + 5));
        memcpy(replacement + 1, &displacement, sizeof(displacement));

        DWORD oldProtection;
        if (!VirtualProtect(site, sizeof(replacement), PAGE_EXECUTE_READWRITE, &oldProtection))
        {
            VirtualFree(relay, 0, MEM_RELEASE);
            WriteLog("[ESE] Engineering speed input: could not make the site writable.");
            return;
        }

        memcpy(site, replacement, sizeof(replacement));
        const BOOL flushed = FlushInstructionCache(GetCurrentProcess(), site, sizeof(replacement));
        if (!flushed)
        {
            memcpy(site, original, sizeof(original));
            FlushInstructionCache(GetCurrentProcess(), site, sizeof(original));
            VirtualFree(relay, 0, MEM_RELEASE);
        }
        DWORD ignored;
        VirtualProtect(site, sizeof(replacement), oldProtection, &ignored);
        WriteLog(flushed
            ? "[ESE] Engineering speed input installed at RVA 0x34A50C."
            : "[ESE] Engineering speed input: patch cache flush failed.");
    }
}

namespace
{
    typedef float (*FriendlyFireShotStatFn)(const CharStats*, StatsEnumerated, bool);
    FriendlyFireShotStatFn friendlyFireShotStat = NULL;
    float friendlyFireShotScale = 0.0f;
    float friendlyFireShotCap = 0.0f;

    float LogFriendlyFireShot(const CharStats* stats, StatsEnumerated stat, bool unmodified)
    {
        const float skill = friendlyFireShotStat(stats, stat, unmodified);
        if (stats && stat == STAT_FRIENDLY_FIRE && !unmodified && _finite(skill))
        {
            const float scaled = skill * friendlyFireShotScale;
            const float chance = scaled > friendlyFireShotCap ? friendlyFireShotCap : scaled;
            char message[224];
            sprintf_s(message, sizeof(message),
                "[ESE] FRIENDLY_FIRE_SHOT stats=%p native=%.6f skillUsed=%.6f avoidChance=%.8f cap=%.8f",
                static_cast<const void*>(stats), stats->friendlyFire, skill, chance, friendlyFireShotCap);
            WriteLog(message);
        }
        // 取得した誤射回避スキルを射撃処理へ返す。このフックはスキルと回避確率を記録する。
        return skill;
    }

    void InstallFriendlyFireShotLog()
    {
        unsigned char* const image =
            reinterpret_cast<unsigned char*>(GetModuleHandleW(NULL));
        if (!image)
        {
            WriteLog("[ESE] Friendly-fire shot diagnostics: game module unavailable.");
            return;
        }

        unsigned char* const site = image + 0x43A749;
        const unsigned char expected[] = {
            0xE8, 0xE0, 0x79, 0xBE, 0xFF,
            0xF3, 0x0F, 0x59, 0x05, 0x26, 0x61, 0x27, 0x01,
            0x0F, 0x2F, 0x05, 0xAB, 0x0B, 0x24, 0x01
        };
        const unsigned char chanceStore[] = { 0xF3, 0x0F, 0x11, 0x46, 0x48 };
        if (memcmp(site, expected, sizeof(expected)) != 0 ||
            memcmp(image + 0x43A767, chanceStore, sizeof(chanceStore)) != 0)
        {
            WriteLog("[ESE] Friendly-fire shot diagnostics: unexpected game instructions.");
            return;
        }

        friendlyFireShotStat = reinterpret_cast<FriendlyFireShotStatFn>(image + 0x2212E);
        memcpy(&friendlyFireShotScale, image + 0x16B087C, sizeof(float));
        memcpy(&friendlyFireShotCap, image + 0x167B308, sizeof(float));

        SYSTEM_INFO info;
        GetSystemInfo(&info);
        const ULONG_PTR granularity = info.dwAllocationGranularity;
        const ULONG_PTR aligned = reinterpret_cast<ULONG_PTR>(site) & ~(granularity - 1);
        const SIZE_T relaySize = 14;
        unsigned char* relay = NULL;
        for (ULONG_PTR offset = granularity; offset <= 0x40000000; offset += granularity)
        {
            relay = static_cast<unsigned char*>(VirtualAlloc(
                reinterpret_cast<void*>(aligned + offset), relaySize,
                MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
            if (relay) break;
        }
        if (!relay)
        {
            WriteLog("[ESE] Friendly-fire shot diagnostics: relay allocation failed.");
            return;
        }

        unsigned char relayCode[14] = { 0xFF, 0x25, 0, 0, 0, 0 };
        const ULONG_PTR destination = reinterpret_cast<ULONG_PTR>(&LogFriendlyFireShot);
        memcpy(relayCode + 6, &destination, sizeof(destination));
        memcpy(relay, relayCode, sizeof(relayCode));
        DWORD previousProtection;
        if (!VirtualProtect(relay, relaySize, PAGE_EXECUTE_READ, &previousProtection) ||
            !FlushInstructionCache(GetCurrentProcess(), relay, relaySize))
        {
            VirtualFree(relay, 0, MEM_RELEASE);
            WriteLog("[ESE] Friendly-fire shot diagnostics: relay initialization failed.");
            return;
        }

        unsigned char replacement[5] = { 0xE8, 0, 0, 0, 0 };
        const LONG displacement = static_cast<LONG>(
            reinterpret_cast<LONG_PTR>(relay) - reinterpret_cast<LONG_PTR>(site + 5));
        memcpy(replacement + 1, &displacement, sizeof(displacement));

        DWORD oldProtection;
        if (!VirtualProtect(site, sizeof(replacement), PAGE_EXECUTE_READWRITE, &oldProtection))
        {
            VirtualFree(relay, 0, MEM_RELEASE);
            WriteLog("[ESE] Friendly-fire shot diagnostics: call site is not writable.");
            return;
        }

        memcpy(site, replacement, sizeof(replacement));
        const BOOL flushed = FlushInstructionCache(GetCurrentProcess(), site, sizeof(replacement));
        if (!flushed)
        {
            memcpy(site, expected, sizeof(replacement));
            FlushInstructionCache(GetCurrentProcess(), site, sizeof(replacement));
        }
        DWORD ignored;
        VirtualProtect(site, sizeof(replacement), oldProtection, &ignored);
        if (!flushed) VirtualFree(relay, 0, MEM_RELEASE);

        WriteLog(flushed
            ? "[ESE] Friendly-fire shot diagnostics installed at RVA 0x43A749."
            : "[ESE] Friendly-fire shot diagnostics: instruction cache flush failed.");
    }
}

#include <kenshi/combat/RangedCombatClass.h>

namespace
{
    typedef bool (*CrossbowReloadCheckFn)(RangedCombatClass*);
    typedef float (*CrossbowReloadSkillFn)(CharStats*, StatsEnumerated);
    CrossbowReloadCheckFn crossbowReloadCheckOriginal = NULL;
    CrossbowReloadSkillFn crossbowReloadSkill = NULL;

    bool CrossbowReloadCheckLog(RangedCombatClass* ranged)
    {
        const bool wasReloading = ranged->_isReloading;
        const bool result = crossbowReloadCheckOriginal(ranged);
        if (wasReloading || !ranged->_isReloading || !ranged->me)
            return result;

        const StatsEnumerated stat = ranged->currentStat;
        if (stat != STAT_CROSSBOWS && stat != STAT_TURRETS)
            return result;

        CharStats* const stats = ranged->me->getStats();
        if (!stats) return result;

        const bool turret = stat == STAT_TURRETS;
        const float reloadTime = ranged->reloadTimerMax;
        const float effective = stats->getStat(stat, false);
        const float reloadSkill = crossbowReloadSkill(stats, stat);
        char message[256];
        sprintf_s(message, sizeof(message),
            "[ESE] %s stats=%p gun=%p base=%.6f effective=%.6f reloadSkill=%.6f duration=%.6f",
            turret ? "TURRET_RELOAD" : "CROSSBOW_RELOAD",
            static_cast<const void*>(stats), static_cast<const void*>(ranged->gun),
            turret ? stats->turrets : stats->bows, effective, reloadSkill, reloadTime);
        WriteLog(message);
        return result;
    }

    void InstallCrossbowReloadLog()
    {
        const unsigned char* const image =
            reinterpret_cast<const unsigned char*>(GetModuleHandleW(NULL));
        if (!image)
        {
            WriteLog("[ESE] Crossbow reload diagnostics: game module unavailable.");
            return;
        }

        const unsigned char prologue[] = {
            0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10
        };
        const unsigned char skillCall[] = { 0xE8, 0x73, 0x47, 0xC0, 0xFF };
        const unsigned char timerStore[] = {
            0xF3, 0x0F, 0x11, 0x47, 0x74, 0xF3, 0x0F, 0x11, 0x47, 0x78
        };
        // リロード処理の入口・スキル取得・タイマー書き込みを照合する。
        // 配置が違えば計測フックをスキップし、別の処理をリロードとして記録するのを避ける。
        if (memcmp(image + 0x437940, prologue, sizeof(prologue)) != 0 ||
            memcmp(image + 0x437965, skillCall, sizeof(skillCall)) != 0 ||
            memcmp(image + 0x437B63, timerStore, sizeof(timerStore)) != 0)
        {
            WriteLog("[ESE] Crossbow reload diagnostics: unexpected game instructions.");
            return;
        }

        crossbowReloadSkill = reinterpret_cast<CrossbowReloadSkillFn>(image + 0x3C0DD);
        InstallHook("Crossbow reload diagnostics",
            reinterpret_cast<intptr_t>(image + 0x437940),
            reinterpret_cast<void*>(&CrossbowReloadCheckLog),
            &crossbowReloadCheckOriginal);
    }
}

namespace
{
    typedef float (*PerceptionSpreadFn)(float, float, float);
    PerceptionSpreadFn perceptionSpreadOriginal = NULL;

    float LogPerceptionSpread(float blend, float weaponSpread, float upperSkillSpread,
        const CharStats* stats)
    {
        const float rawSpread = perceptionSpreadOriginal(blend, weaponSpread, upperSkillSpread);
        if (stats)
        {
            const float spread = rawSpread < 0.0f ? 0.0f : rawSpread;
            const float effective = stats->getStat(STAT_PERCEPTION, false);
            char message[256];
            sprintf_s(message, sizeof(message),
                "[ESE] PERCEPTION_SPREAD stats=%p base=%.6f effective=%.6f blend=%.6f weaponSpread=%.6f spread=%.6f",
                static_cast<const void*>(stats), stats->perception, effective,
                blend, weaponSpread, spread);
            WriteLog(message);
        }
        // 実際の散布計算結果を射撃処理へ返す。このフックでは結果を記録するだけ。
        return rawSpread;
    }

    void InstallPerceptionSpreadLog()
    {
        unsigned char* const image =
            reinterpret_cast<unsigned char*>(GetModuleHandleW(NULL));
        if (!image)
        {
            WriteLog("[ESE] Perception spread diagnostics: game module unavailable.");
            return;
        }

        unsigned char* const site = image + 0x43A5D9;
        const unsigned char statsLoad[] = { 0x48, 0x8B, 0x9D, 0x50, 0x04, 0, 0 };
        const unsigned char expected[] = {
            0xE8, 0x7B, 0xB5, 0xBD, 0xFF, 0x0F, 0x28, 0xF0, 0x0F, 0x2F, 0xFE
        };
        if (memcmp(image + 0x43A593, statsLoad, sizeof(statsLoad)) != 0 ||
            memcmp(site, expected, sizeof(expected)) != 0)
        {
            WriteLog("[ESE] Perception spread diagnostics: unexpected game instructions.");
            return;
        }

        perceptionSpreadOriginal = reinterpret_cast<PerceptionSpreadFn>(image + 0x15B59);

        SYSTEM_INFO info;
        GetSystemInfo(&info);
        const ULONG_PTR granularity = info.dwAllocationGranularity;
        const ULONG_PTR aligned = reinterpret_cast<ULONG_PTR>(site) & ~(granularity - 1);
        // mov r9,rbx で射手の CharStats を第4引数として渡す。
        // 末尾ジャンプで元の呼び出しのスタックと戻り先を維持する。
        unsigned char relayCode[17] = { 0x4C, 0x8B, 0xCB, 0xFF, 0x25, 0, 0, 0, 0 };
        const ULONG_PTR destination = reinterpret_cast<ULONG_PTR>(&LogPerceptionSpread);
        memcpy(relayCode + 9, &destination, sizeof(destination));

        unsigned char* relay = NULL;
        for (ULONG_PTR offset = granularity; offset <= 0x40000000; offset += granularity)
        {
            relay = static_cast<unsigned char*>(VirtualAlloc(
                reinterpret_cast<void*>(aligned + offset), sizeof(relayCode),
                MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
            if (relay) break;
        }
        if (!relay)
        {
            WriteLog("[ESE] Perception spread diagnostics: relay allocation failed.");
            return;
        }

        memcpy(relay, relayCode, sizeof(relayCode));
        DWORD relayProtection;
        if (!VirtualProtect(relay, sizeof(relayCode), PAGE_EXECUTE_READ, &relayProtection) ||
            !FlushInstructionCache(GetCurrentProcess(), relay, sizeof(relayCode)))
        {
            VirtualFree(relay, 0, MEM_RELEASE);
            WriteLog("[ESE] Perception spread diagnostics: relay initialization failed.");
            return;
        }

        unsigned char replacement[5] = { 0xE8, 0, 0, 0, 0 };
        const LONG displacement = static_cast<LONG>(
            reinterpret_cast<LONG_PTR>(relay) - reinterpret_cast<LONG_PTR>(site + 5));
        memcpy(replacement + 1, &displacement, sizeof(displacement));

        DWORD oldProtection;
        if (!VirtualProtect(site, sizeof(replacement), PAGE_EXECUTE_READWRITE, &oldProtection))
        {
            VirtualFree(relay, 0, MEM_RELEASE);
            WriteLog("[ESE] Perception spread diagnostics: call site is not writable.");
            return;
        }

        memcpy(site, replacement, sizeof(replacement));
        const BOOL flushed = FlushInstructionCache(GetCurrentProcess(), site, sizeof(replacement));
        if (!flushed)
        {
            memcpy(site, expected, sizeof(replacement));
            FlushInstructionCache(GetCurrentProcess(), site, sizeof(replacement));
        }
        DWORD ignored;
        VirtualProtect(site, sizeof(replacement), oldProtection, &ignored);
        if (!flushed) VirtualFree(relay, 0, MEM_RELEASE);

        WriteLog(flushed
            ? "[ESE] Perception spread diagnostics installed at RVA 0x43A5D9."
            : "[ESE] Perception spread diagnostics: instruction cache flush failed.");
    }
}

#include <kenshi/Damages.h>

namespace
{
    void LogDexCombatSpeed(CharStats* stats, float attackSpeed)
    {
        stats->attackSpeed = attackSpeed;
        if (!stats->me || !stats->me->isPlayerCharacter()) return;

        static volatile LONG previousSample = 0;
        const DWORD now = GetTickCount();
        const LONG previous = InterlockedCompareExchange(&previousSample, 0, 0);
        if (now - static_cast<DWORD>(previous) < 250 ||
            InterlockedCompareExchange(&previousSample, static_cast<LONG>(now), previous) != previous)
            return;

        char message[256];
        sprintf_s(message, sizeof(message),
            "[ESE] DEX_COMBAT_SPEED stats=%p base=%.6f effective=%.6f attackSpeed=%.6f blockSpeed=%.6f weightSpeed=%.6f",
            static_cast<const void*>(stats), stats->_dexterity, Dexterity_Hook(stats),
            stats->attackSpeed, stats->blockSpeed, stats->weaponWeightSpeedMult);
        WriteLog(message);
    }

    Damages* LogDexCombatDamage(CharStats* stats, Damages* damage, Character* target)
    {
        if (target && damage && stats->me && stats->me->isPlayerCharacter())
        {
            char message[256];
            sprintf_s(message, sizeof(message),
                "[ESE] DEX_COMBAT_DAMAGE stats=%p target=%p base=%.6f effective=%.6f strength=%.6f cut=%.6f blunt=%.6f pierce=%.6f",
                static_cast<const void*>(stats), static_cast<const void*>(target),
                stats->_dexterity, Dexterity_Hook(stats),
                Strength_Original ? Strength_Hook(stats) : stats->strengthActual(),
                damage->cut, damage->blunt, damage->pierce);
            WriteLog(message);
        }
        return damage;
    }

    struct DexCombatPatch
    {
        unsigned char* site;
        const unsigned char* original;
        size_t size;
        size_t keepBegin;
        size_t keepEnd;
    };

    void WriteDexCombatCall(const DexCombatPatch& patch, const unsigned char* relay)
    {
        const LONG displacement = static_cast<LONG>(
            reinterpret_cast<LONG_PTR>(relay) - reinterpret_cast<LONG_PTR>(patch.site + 5));
        memset(patch.site, 0x90, patch.size);
        patch.site[0] = 0xE8;
        memcpy(patch.site + 1, &displacement, sizeof(displacement));
        memcpy(patch.site + patch.keepBegin, patch.original + patch.keepBegin,
            patch.keepEnd - patch.keepBegin);
    }

    // 近接戦闘中に器用さを直接読む箇所を置き換える。対象の命令をすべて照合し、
    // 一か所でも違う場合はこの一連の置き換えを行わない。
    void InstallDexterityCombatInputs()
    {
        unsigned char* const image =
            reinterpret_cast<unsigned char*>(GetModuleHandleW(NULL));
        if (!image || !Dexterity_Original)
        {
            WriteLog("[ESE] Dexterity combat inputs: prerequisite hook unavailable.");
            return;
        }

        const unsigned char speed[] = {
            0xF3,0x0F,0x10,0xB1,0x88,0x00,0x00,0x00,0xC6,0x44,0x24,0x38,
            0x01,0x41,0xB1,0x01,0xC6,0x44,0x24,0x30,0x00,0xBA,0x12,0x00,
            0x00,0x00,0x45,0x0F,0xB6,0xC1,0xF3,0x0F,0x59,0x71,0x34,0x48,
            0x8B,0x49,0x08,0xC6,0x44,0x24,0x28,0x01,0xC6,0x44,0x24,0x20,
            0x00,0xE8,0x28,0x6C,0x78,0xFF,0xF3,0x44,0x0F,0x59,0x15,0x51,
            0x30,0xE1,0x00,0x0F,0x28,0xD7,0x41,0x0F,0x28,0xC8,0xF3,0x0F,
            0x59,0xC6
        };
        const unsigned char cut[] = {
            0xF3,0x0F,0x10,0xB9,0x88,0x00,0x00,0x00,0x45,0x0F,0xB6,0xC1,
            0xBA,0x12,0x00,0x00,0x00,0xC6,0x44,0x24,0x28,0x01,0xF3,0x0F,
            0x59,0x79,0x34,0x48,0x8B,0x49,0x08,0xC6,0x44,0x24,0x20,0x00,
            0xE8,0x45,0x6B,0x78,0xFF,0x48,0x8B,0x03,0x48,0x8B,0xCB,0x0F,
            0x28,0xF0,0xF3,0x0F,0x59,0xF7
        };
        unsigned char pierce[sizeof(cut)];
        memcpy(pierce, cut, sizeof(pierce));
        const unsigned char pierceMedicalCall[] = { 0xE8,0xD5,0x69,0x78,0xFF };
        memcpy(pierce + 0x24, pierceMedicalCall, sizeof(pierceMedicalCall));


        // RIP相対のオペランドを含む命令を元のオフセットに保つ。
        const DexCombatPatch patches[] = {
            { image + 0x882C00, speed, sizeof(speed), 0x36, 0x46 },
            { image + 0x882CF0, cut, sizeof(cut), 0x29, 0x32 },
            { image + 0x882E60, pierce, sizeof(pierce), 0x29, 0x32 }
        };
        const size_t count = sizeof(patches) / sizeof(patches[0]);
        for (size_t i = 0; i < count; ++i)
        {
            if (memcmp(patches[i].site, patches[i].original, patches[i].size) != 0)
            {
                WriteLog("[ESE] Dexterity combat inputs: unexpected game instructions.");
                return;
            }
        }

        SYSTEM_INFO info;
        GetSystemInfo(&info);
        const ULONG_PTR step = info.dwAllocationGranularity;
        const ULONG_PTR aligned = reinterpret_cast<ULONG_PTR>(patches[0].site) & ~(step - 1);
        unsigned char relayCode[72] = { 0xFF,0x25,0,0,0,0 };
        const ULONG_PTR destination = reinterpret_cast<ULONG_PTR>(&Dexterity_Hook);
        memcpy(relayCode + 6, &destination, sizeof(destination));

        // 速度計算の結果を受け取る呼び出しでは、RCX が能力値、XMM0 が計算済みの速度を保持する。
        const unsigned char speedRelay[] = { 0x0F,0x28,0xC8,0xFF,0x25,0,0,0,0 };
        const ULONG_PTR speedLogger = reinterpret_cast<ULONG_PTR>(&LogDexCombatSpeed);
        memcpy(relayCode + 16, speedRelay, sizeof(speedRelay));
        memcpy(relayCode + 25, &speedLogger, sizeof(speedLogger));

        // RSI、RDI、RBP から、それぞれ能力値、ダメージ情報、対象を渡す。
        // ログ関数の呼び出し中は、フレーム復元先のアドレスを RBX に保持する。
        const unsigned char damageRelay[] = {
            0x48,0x8B,0xCE, 0x48,0x8B,0xD7, 0x4C,0x8B,0xC5,
            0x48,0x8D,0x9C,0x24,0x98,0,0,0, 0xFF,0x25,0,0,0,0
        };
        const ULONG_PTR damageLogger = reinterpret_cast<ULONG_PTR>(&LogDexCombatDamage);
        memcpy(relayCode + 40, damageRelay, sizeof(damageRelay));
        memcpy(relayCode + 63, &damageLogger, sizeof(damageLogger));

        unsigned char* relay = NULL;
        for (ULONG_PTR offset = step; offset <= 0x40000000; offset += step)
        {
            relay = static_cast<unsigned char*>(VirtualAlloc(
                reinterpret_cast<void*>(aligned + offset), sizeof(relayCode),
                MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
            if (relay) break;
        }
        if (!relay)
        {
            WriteLog("[ESE] Dexterity combat inputs: relay allocation failed.");
            return;
        }
        memcpy(relay, relayCode, sizeof(relayCode));
        DWORD relayProtection;
        if (!VirtualProtect(relay, sizeof(relayCode), PAGE_EXECUTE_READ, &relayProtection) ||
            !FlushInstructionCache(GetCurrentProcess(), relay, sizeof(relayCode)))
        {
            VirtualFree(relay, 0, MEM_RELEASE);
            WriteLog("[ESE] Dexterity combat inputs: relay initialization failed.");
            return;
        }

        unsigned char* const first = patches[0].site;
        const SIZE_T span = 0x260 + sizeof(pierce);
        DWORD oldProtection;
        if (!VirtualProtect(first, span, PAGE_EXECUTE_READWRITE, &oldProtection))
        {
            VirtualFree(relay, 0, MEM_RELEASE);
            WriteLog("[ESE] Dexterity combat inputs: game code is not writable.");
            return;
        }

        for (size_t i = 0; i < count; ++i)
            WriteDexCombatCall(patches[i], relay);
        const BOOL flushed = FlushInstructionCache(GetCurrentProcess(), first, span);
        if (!flushed)
        {
            for (size_t i = 0; i < count; ++i)
                memcpy(patches[i].site, patches[i].original, patches[i].size);
            FlushInstructionCache(GetCurrentProcess(), first, span);
            VirtualFree(relay, 0, MEM_RELEASE);
        }
        DWORD ignored;
        VirtualProtect(first, span, oldProtection, &ignored);
        if (!flushed)
        {
            WriteLog("[ESE] Dexterity combat inputs: instruction cache flush failed.");
            return;
        }

        WriteLog("[ESE] Dexterity combat inputs installed: speed, cut and pierce.");
        const unsigned char speedOutput[] = {
            0xF3,0x0F,0x11,0x87,0x88,0x01,0x00,0x00,0x0F,0x28,0x74,0x24,0x20
        };
        const unsigned char damageOutput[] = {
            0x48,0x8B,0xC7,0x4C,0x8D,0x9C,0x24,0x90,0x00,0x00,0x00
        };
        unsigned char* const speedSite = image + 0x8859BA;
        unsigned char* const damageSite = image + 0x885CD2;
        if (memcmp(speedSite, speedOutput, sizeof(speedOutput)) != 0 ||
            memcmp(damageSite, damageOutput, sizeof(damageOutput)) != 0)
        {
            WriteLog("[ESE] Dexterity output diagnostics: unexpected result instructions.");
            return;
        }

        // ゲーム側の速度関数を末尾呼び出しするために RCX を復元し、XMM6 を再読み込みする。
        unsigned char speedCall[] = {
            0xE8,0,0,0,0,0x48,0x8B,0xCF,0x0F,0x28,0x74,0x24,0x20
        };
        // ログ関数はゲーム本来のダメージ情報へのポインターを RAX で返す。
        // ゲーム側の関数終了処理に備え、退避したフレームアドレスを R11 に戻す。
        unsigned char damageCall[] = {
            0xE8,0,0,0,0,0x4C,0x8B,0xDB,0x90,0x90,0x90
        };
        const LONG speedDisplacement = static_cast<LONG>(
            reinterpret_cast<LONG_PTR>(relay + 16) - reinterpret_cast<LONG_PTR>(speedSite + 5));
        const LONG damageDisplacement = static_cast<LONG>(
            reinterpret_cast<LONG_PTR>(relay + 40) - reinterpret_cast<LONG_PTR>(damageSite + 5));
        memcpy(speedCall + 1, &speedDisplacement, sizeof(speedDisplacement));
        memcpy(damageCall + 1, &damageDisplacement, sizeof(damageDisplacement));

        const SIZE_T outputSpan = 0x318 + sizeof(damageOutput);
        DWORD outputProtection;
        if (!VirtualProtect(speedSite, outputSpan, PAGE_EXECUTE_READWRITE, &outputProtection))
        {
            WriteLog("[ESE] Dexterity output diagnostics: game code is not writable.");
            return;
        }
        memcpy(speedSite, speedCall, sizeof(speedCall));
        memcpy(damageSite, damageCall, sizeof(damageCall));
        const BOOL outputsFlushed = FlushInstructionCache(GetCurrentProcess(), speedSite, outputSpan);
        if (!outputsFlushed)
        {
            memcpy(speedSite, speedOutput, sizeof(speedOutput));
            memcpy(damageSite, damageOutput, sizeof(damageOutput));
            FlushInstructionCache(GetCurrentProcess(), speedSite, outputSpan);
        }
        VirtualProtect(speedSite, outputSpan, outputProtection, &ignored);
        WriteLog(outputsFlushed
            ? "[ESE] Dexterity output diagnostics installed: speed and damage."
            : "[ESE] Dexterity output diagnostics: instruction cache flush failed.");
    }
}

namespace
{
    typedef float (*StrengthCarryLoadFn)(CharStats*);
    StrengthCarryLoadFn strengthCarryLoadOriginal = NULL;
    const float* strengthCarryOffset = NULL;
    const float* strengthCarryScale = NULL;
    __declspec(thread) bool strengthCarrySample = false;

    float ReadStrengthForLoad(const CharStats* stats, float condition)
    {
        const float native = condition * stats->strengthBase();
        float effective = native;
        if (IsEnabled() && !inspecting)
        {
            const Modifiers mods = GetModifiers(stats);
            static volatile LONG applyLogCount = 0;
            effective = ApplyMultiplier("StrengthCarry", stats, native,
                mods.strength, &applyLogCount, mods.strengthAdd);
        }
        if (strengthCarrySample)
        {
            char message[240];
            sprintf_s(message, sizeof(message),
                "[ESE] STRENGTH_CARRY_INPUT stats=%p native=%.6f effective=%.6f capacity=%.6f",
                static_cast<const void*>(stats), native, effective,
                *strengthCarryOffset + *strengthCarryScale * effective);
            WriteLog(message);
        }
        // 負傷などの状態と装備補正を反映した筋力を、所持重量・負荷計算の入力として返す。
        return effective;
    }

    float ReadStrengthForInventoryOrBlunt(const CharStats* stats, float condition)
    {
        const float native = condition * stats->strengthBase();
        if (!IsEnabled() || inspecting) return native;
        const Modifiers mods = GetModifiers(stats);
        static volatile LONG applyLogCount = 0;
        // 装備補正込みの筋力を、重量上限の表示または打撃ダメージの計算に返す。
        return ApplyMultiplier("StrengthPhysical", stats, native,
            mods.strength, &applyLogCount, mods.strengthAdd);
    }

    float LogStrengthCarryLoad(CharStats* stats)
    {
        const bool previousSample = strengthCarrySample;
        strengthCarrySample = false;
        if (stats->me && stats->me->isPlayerCharacter())
        {
            static volatile LONG lastSample = 0;
            const DWORD now = GetTickCount();
            const LONG previous = InterlockedCompareExchange(&lastSample, 0, 0);
            strengthCarrySample = now - static_cast<DWORD>(previous) >= 250 &&
                InterlockedCompareExchange(&lastSample, static_cast<LONG>(now), previous) == previous;
        }

        const bool sampled = strengthCarrySample;
        const float result = strengthCarryLoadOriginal(stats);
        strengthCarrySample = previousSample;
        if (sampled)
        {
            char message[128];
            sprintf_s(message, sizeof(message),
                "[ESE] STRENGTH_CARRY_RESULT stats=%p loadMultiplier=%.6f",
                static_cast<const void*>(stats), result);
            WriteLog(message);
        }
        return result;
    }

    struct StrengthCarryPatch
    {
        unsigned char* site;
        const unsigned char* original;
        size_t size;
        size_t relayOffset;
        bool copyToXmm6;
        size_t keepOffset;
        size_t keepLength;
    };

    bool WriteStrengthCarryPatch(const StrengthCarryPatch& patch,
        const unsigned char* relay, bool restore)
    {
        DWORD oldProtection;
        if (!VirtualProtect(patch.site, patch.size, PAGE_EXECUTE_READWRITE, &oldProtection))
            return false;

        if (restore)
            memcpy(patch.site, patch.original, patch.size);
        else
        {
            const LONG displacement = static_cast<LONG>(
                reinterpret_cast<LONG_PTR>(relay + patch.relayOffset) -
                reinterpret_cast<LONG_PTR>(patch.site + 5));
            memset(patch.site, 0x90, patch.size);
            patch.site[0] = 0xE8;
            memcpy(patch.site + 1, &displacement, sizeof(displacement));
            if (patch.copyToXmm6)
            {
                const unsigned char resultCopy[] = { 0x0F,0x28,0xF0 };
                memcpy(patch.site + 5, resultCopy, sizeof(resultCopy));
            }
            if (patch.keepLength)
                memcpy(patch.site + patch.keepOffset, patch.original + patch.keepOffset, patch.keepLength);
        }

        const BOOL flushed = FlushInstructionCache(GetCurrentProcess(), patch.site, patch.size);
        if (!flushed && !restore)
        {
            memcpy(patch.site, patch.original, patch.size);
            FlushInstructionCache(GetCurrentProcess(), patch.site, patch.size);
        }
        DWORD ignored;
        VirtualProtect(patch.site, patch.size, oldProtection, &ignored);
        return flushed != FALSE;
    }

    // 所持重量、重量上限表示、打撃計算には筋力を直接読む経路がある。
    // 各経路の命令を先に照合し、一致しない場合はこの一連の置き換えを行わない。
    void InstallStrengthCarryProbes()
    {
        unsigned char* const image = reinterpret_cast<unsigned char*>(GetModuleHandleW(NULL));
        if (!image || !Strength_Original)
        {
            WriteLog("[ESE] Strength carry: prerequisite hook unavailable.");
            return;
        }

        const unsigned char loadInput[] = {
            0x48,0x8B,0x03,0x48,0x8B,0xCB,0x0F,0x28,0xF0,0xFF,0x50,0x10,
            0x0F,0x28,0xCF,0x0F,0x28,0xD7,0xF3,0x0F,0x59,0x0D,0x62,0x23,
            0xE1,0x00,0xF3,0x0F,0x59,0xF0
        };
        const unsigned char inventoryInput[] = {
            0x0F,0x28,0xF0,0x48,0x8B,0x03,0x48,0x8B,0xCB,0xFF,0x50,0x10,
            0xF3,0x0F,0x59,0xF0
        };
        const unsigned char panelCallA[] = { 0xE8,0x68,0xDE,0x79,0xFF };
        const unsigned char panelCallB[] = { 0xE8,0x75,0x09,0x78,0xFF };
        const unsigned char loadCall[] = { 0xE8,0x6D,0xBD,0x7B,0xFF };
        const unsigned char bluntInput[] = {
            0x48,0x8B,0x03,0x48,0x8B,0xCB,0x0F,0x28,0xF0,0xFF,0x50,0x10,
            0x48,0x8B,0x03,0x48,0x8B,0xCB,0xF3,0x0F,0x59,0xF0
        };
        const StrengthCarryPatch patches[] = {
            { image + 0x8838F8, loadInput, sizeof(loadInput), 0, true, 12, 14 },
            { image + 0x5D3897, inventoryInput, sizeof(inventoryInput), 24, true, 0, 0 },
            { image + 0x89317C, panelCallA, sizeof(panelCallA), 48, false, 0, 0 },
            { image + 0x8B066F, panelCallB, sizeof(panelCallB), 48, false, 0, 0 },
            { image + 0x8857EE, loadCall, sizeof(loadCall), 64, false, 0, 0 },
            // 後続の仮想関数呼び出しで使う RAX と RCX の設定を維持する。
            { image + 0x882DC7, bluntInput, sizeof(bluntInput), 24, true, 12, 6 }
        };
        const size_t count = sizeof(patches) / sizeof(patches[0]);
        for (size_t i = 0; i < count; ++i)
        {
            if (memcmp(patches[i].site, patches[i].original, patches[i].size) != 0)
            {
                WriteLog("[ESE] Strength carry: unexpected game instructions.");
                return;
            }
        }

        strengthCarryLoadOriginal = reinterpret_cast<StrengthCarryLoadFn>(image + 0x8838B0);
        strengthCarryOffset = reinterpret_cast<const float*>(image + 0x2132E98);
        strengthCarryScale = reinterpret_cast<const float*>(image + 0x2132E9C);

        // インラインの処理経路では、XMM0 が健康状態の係数、RBX が CharStats を保持する。
        const unsigned char inlineRelay[] = {
            0x48,0x8B,0xCB,0x0F,0x28,0xC8,0xFF,0x25,0,0,0,0
        };
        const unsigned char directRelay[] = { 0xFF,0x25,0,0,0,0 };
        unsigned char relayCode[80] = {};
        memcpy(relayCode, inlineRelay, sizeof(inlineRelay));
        memcpy(relayCode + 24, inlineRelay, sizeof(inlineRelay));
        memcpy(relayCode + 48, directRelay, sizeof(directRelay));
        memcpy(relayCode + 64, directRelay, sizeof(directRelay));
        const ULONG_PTR loadInputFn = reinterpret_cast<ULONG_PTR>(&ReadStrengthForLoad);
        const ULONG_PTR inventoryFn = reinterpret_cast<ULONG_PTR>(&ReadStrengthForInventoryOrBlunt);
        const ULONG_PTR panelFn = reinterpret_cast<ULONG_PTR>(&Strength_Hook);
        const ULONG_PTR loadLogger = reinterpret_cast<ULONG_PTR>(&LogStrengthCarryLoad);
        memcpy(relayCode + 12, &loadInputFn, sizeof(loadInputFn));
        memcpy(relayCode + 36, &inventoryFn, sizeof(inventoryFn));
        memcpy(relayCode + 54, &panelFn, sizeof(panelFn));
        memcpy(relayCode + 70, &loadLogger, sizeof(loadLogger));

        SYSTEM_INFO info;
        GetSystemInfo(&info);
        const ULONG_PTR step = info.dwAllocationGranularity;
        const ULONG_PTR aligned = reinterpret_cast<ULONG_PTR>(patches[0].site) & ~(step - 1);
        unsigned char* relay = NULL;
        for (ULONG_PTR offset = step; offset <= 0x40000000; offset += step)
        {
            relay = static_cast<unsigned char*>(VirtualAlloc(
                reinterpret_cast<void*>(aligned + offset), sizeof(relayCode),
                MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
            if (relay) break;
        }
        if (!relay)
        {
            WriteLog("[ESE] Strength carry: relay allocation failed.");
            return;
        }

        memcpy(relay, relayCode, sizeof(relayCode));
        DWORD previousProtection;
        if (!VirtualProtect(relay, sizeof(relayCode), PAGE_EXECUTE_READ, &previousProtection) ||
            !FlushInstructionCache(GetCurrentProcess(), relay, sizeof(relayCode)))
        {
            VirtualFree(relay, 0, MEM_RELEASE);
            WriteLog("[ESE] Strength carry: relay initialization failed.");
            return;
        }

        size_t applied = 0;
        for (; applied < count; ++applied)
        {
            if (!WriteStrengthCarryPatch(patches[applied], relay, false)) break;
        }
        if (applied != count)
        {
            bool restored = true;
            while (applied != 0)
            {
                --applied;
                if (!WriteStrengthCarryPatch(patches[applied], relay, true)) restored = false;
            }
            if (restored) VirtualFree(relay, 0, MEM_RELEASE);
            WriteLog(restored
                ? "[ESE] Strength carry: patch failed and was rolled back."
                : "[ESE] Strength carry: patch rollback incomplete.");
            return;
        }

        WriteLog("[ESE] Strength carry and blunt inputs installed.");
    }
}

namespace
{
    typedef float (*AssassinationRollFn)(float, float);
    AssassinationRollFn assassinationRollOriginal = NULL;

    float LogAssassinationRoll(float low, float high, float chance, Character* actor)
    {
        const float roll = assassinationRollOriginal(low, high);
        if (actor && actor->isPlayerCharacter())
        {
            const CharStats* const stats = actor->getStats();
            if (stats)
            {
                const Modifiers mods = GetModifiers(stats);
                char message[256];
                sprintf_s(message, sizeof(message),
                    "[ESE] ASSASSINATION_ROLL stats=%p base=%.6f mult=%.6f bonus=%.6f chance=%.6f roll=%.6f passed=%d",
                    static_cast<const void*>(stats), stats->assassin, mods.assassination,
                    mods.flatBonus[STAT_ASSASSINATION],
                    chance, roll, chance > roll ? 1 : 0);
                WriteLog(message);
            }
        }
        return roll;
    }

    void InstallAssassinationRollLog()
    {
        unsigned char* const image = reinterpret_cast<unsigned char*>(GetModuleHandleW(NULL));
        if (!image)
        {
            WriteLog("[ESE] Assassination roll diagnostics: game module unavailable.");
            return;
        }

        unsigned char* const site = image + 0x34D03A;
        const unsigned char chanceCall[] = { 0xE8,0x83,0xD9,0xCE,0xFF,0x0F,0x28,0xF0 };
        const unsigned char rollAndCompare[] = { 0xE8,0xCE,0xE7,0xCF,0xFF,0x0F,0x2F,0xF0,0x76,0x04 };
        if (memcmp(image + 0x34D026, chanceCall, sizeof(chanceCall)) != 0 ||
            memcmp(site, rollAndCompare, sizeof(rollAndCompare)) != 0)
        {
            WriteLog("[ESE] Assassination roll diagnostics: unexpected game instructions.");
            return;
        }

        assassinationRollOriginal = reinterpret_cast<AssassinationRollFn>(image + 0x4B80D);
        // 乱数範囲を渡す XMM0 と XMM1 は維持し、XMM2 で成功率、R9 で実行者を渡す。
        unsigned char relayCode[20] = {
            0x0F,0x28,0xD6,0x4D,0x8B,0xCD,0xFF,0x25,0,0,0,0
        };
        const ULONG_PTR destination = reinterpret_cast<ULONG_PTR>(&LogAssassinationRoll);
        memcpy(relayCode + 12, &destination, sizeof(destination));

        SYSTEM_INFO info;
        GetSystemInfo(&info);
        const ULONG_PTR step = info.dwAllocationGranularity;
        const ULONG_PTR aligned = reinterpret_cast<ULONG_PTR>(site) & ~(step - 1);
        unsigned char* relay = NULL;
        for (ULONG_PTR offset = step; offset <= 0x40000000; offset += step)
        {
            relay = static_cast<unsigned char*>(VirtualAlloc(
                reinterpret_cast<void*>(aligned + offset), sizeof(relayCode),
                MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
            if (relay) break;
        }
        if (!relay)
        {
            WriteLog("[ESE] Assassination roll diagnostics: relay allocation failed.");
            return;
        }
        memcpy(relay, relayCode, sizeof(relayCode));
        DWORD relayProtection;
        if (!VirtualProtect(relay, sizeof(relayCode), PAGE_EXECUTE_READ, &relayProtection) ||
            !FlushInstructionCache(GetCurrentProcess(), relay, sizeof(relayCode)))
        {
            VirtualFree(relay, 0, MEM_RELEASE);
            WriteLog("[ESE] Assassination roll diagnostics: relay initialization failed.");
            return;
        }

        unsigned char replacement[5] = { 0xE8,0,0,0,0 };
        const LONG displacement = static_cast<LONG>(
            reinterpret_cast<LONG_PTR>(relay) - reinterpret_cast<LONG_PTR>(site + 5));
        memcpy(replacement + 1, &displacement, sizeof(displacement));
        DWORD oldProtection;
        if (!VirtualProtect(site, sizeof(replacement), PAGE_EXECUTE_READWRITE, &oldProtection))
        {
            VirtualFree(relay, 0, MEM_RELEASE);
            WriteLog("[ESE] Assassination roll diagnostics: game code is not writable.");
            return;
        }

        memcpy(site, replacement, sizeof(replacement));
        const BOOL flushed = FlushInstructionCache(GetCurrentProcess(), site, sizeof(replacement));
        if (!flushed)
        {
            memcpy(site, rollAndCompare, sizeof(replacement));
            FlushInstructionCache(GetCurrentProcess(), site, sizeof(replacement));
        }
        DWORD ignored;
        VirtualProtect(site, sizeof(replacement), oldProtection, &ignored);
        if (!flushed) VirtualFree(relay, 0, MEM_RELEASE);
        WriteLog(flushed
            ? "[ESE] Assassination roll diagnostics installed at RVA 0x34D03A."
            : "[ESE] Assassination roll diagnostics: instruction cache flush failed.");
    }
}

namespace
{
    typedef float (*AssassinationSkillConditionFn)(const MedicalSystem*, StatsEnumerated,
        bool, bool, bool, bool, bool, bool);
    AssassinationSkillConditionFn assassinationSkillCondition = NULL;

    float ReadAssassinationAttackSkill(const MedicalSystem* medical, StatsEnumerated stat,
        bool hunger, bool wounds, bool darkness, bool robotParts, bool weather, bool gear)
    {
        const float factor = assassinationSkillCondition(
            medical, stat, hunger, wounds, darkness, robotParts, weather, gear);
        const CharStats* const stats = medical->me ? medical->me->getStats() : NULL;
        if (!stats) return 0.0f;

        const float native = stats->assassin * factor;
        if (InterlockedCompareExchange(&assassinationEnabled, 0, 0) == 0)
            return native;

        const float bonus = GetModifiers(stats).flatBonus[STAT_ASSASSINATION];
        if (bonus == 0.0f) return native;

        static volatile LONG skillLogCount = 0;
        // ゲーム側の条件補正を適用済みの暗殺値に固定値ボーナスを足し、成功率計算へ返す。
        return ApplyMultiplier("AssassinationChanceSkill", stats, native,
            1.0f, &skillLogCount, bonus);
    }

    const BYTE acidRainTotalOriginal[] = {
        0x8B,0xF7,                          // mov esi, edi
        0x41,0x39,0xBD,0x98,0x01,0x00,0x00  // cmp [r13+198h], edi
    };

    const BYTE acidRainSumTail[] = {
        0xF3,0x44,0x0F,0x58,0xC0,0x41,0xFF,0xC1,
        0x49,0x83,0xC2,0x08,0x45,0x3B,0xCB,0x72,0x85
    };

    bool MatchesWeatherCode(const BYTE* address, const BYTE* expected, size_t length)
    {
        return IsReadableExecutableRange(address, length) &&
            memcmp(address, expected, length) == 0;
    }

    // 合算、酸効果の検索、後続の被害・表示経路をそれぞれ照合する。
    bool MatchesAcidRainTotalSite(const BYTE* site)
    {
        const BYTE acidSelector[] = {0x83,0x78,0x18,0x02,0x7D,0x06};
        const BYTE next[] = {0x0F,0x86,0x48,0x01,0x00,0x00};
        const BYTE damageRead[] = {0x41,0x0F,0x28,0xC0,0xF3,0x41,0x0F,0x59,0xC1};
        const BYTE displayRead[] = {0x41,0x0F,0x28,0xC0,0xF3,0x0F,0x59,0x05};
        return MatchesWeatherCode(site, acidRainTotalOriginal, sizeof(acidRainTotalOriginal)) &&
            MatchesWeatherCode(site - sizeof(acidRainSumTail), acidRainSumTail, sizeof(acidRainSumTail)) &&
            MatchesWeatherCode(site - 0x5D, acidSelector, sizeof(acidSelector)) &&
            MatchesWeatherCode(site + sizeof(acidRainTotalOriginal), next, sizeof(next)) &&
            MatchesWeatherCode(site + 0x7A, damageRead, sizeof(damageRead)) &&
            MatchesWeatherCode(site + 0x190, displayRead, sizeof(displayRead));
    }

    void LogAcidRainCode(const char* label, const BYTE* image, const BYTE* address)
    {
        char bytes[3 * 32 + 1] = "";
        if (IsReadableExecutableRange(address, 32))
        {
            for (size_t i = 0; i < 32; ++i)
                sprintf_s(bytes + i * 3, sizeof(bytes) - i * 3, "%02X ", address[i]);
        }

        char message[240];
        sprintf_s(message, sizeof(message), "[ESE] Acid rain runtime code %s rva=0x%IX bytes=%s",
            label, static_cast<size_t>(reinterpret_cast<ULONG_PTR>(address) -
                reinterpret_cast<ULONG_PTR>(image)), bytes[0] ? bytes : "unreadable");
        WriteLog(message);
    }

    template<size_t Span, size_t CodeSize>
    bool WriteNativeWeatherRelay(BYTE* site, const BYTE (&original)[Span], const BYTE (&code)[CodeSize])
    {
        SYSTEM_INFO info;
        GetSystemInfo(&info);
        const ULONG_PTR step = info.dwAllocationGranularity;
        const ULONG_PTR aligned = reinterpret_cast<ULONG_PTR>(site) & ~(step - 1);
        unsigned char* relay = NULL;
        for (ULONG_PTR offset = step; offset <= 0x40000000; offset += step)
        {
            relay = static_cast<unsigned char*>(VirtualAlloc(
                reinterpret_cast<void*>(aligned + offset), sizeof(code),
                MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
            if (relay)
                break;
        }
        if (!relay)
        {
            WriteLog("[ESE] Weather native total: relay allocation failed.");
            return false;
        }

        memcpy(relay, code, sizeof(code));
        DWORD prior;
        if (!VirtualProtect(relay, sizeof(code), PAGE_EXECUTE_READ, &prior) ||
            !FlushInstructionCache(GetCurrentProcess(), relay, sizeof(code)) ||
            !VirtualProtect(site, sizeof(original), PAGE_EXECUTE_READWRITE, &prior))
        {
            VirtualFree(relay, 0, MEM_RELEASE);
            WriteLog("[ESE] Weather native total: could not prepare patch.");
            return false;
        }

        const LONG displacement = static_cast<LONG>(
            reinterpret_cast<LONG_PTR>(relay) - reinterpret_cast<LONG_PTR>(site + 5));
        unsigned char replacement[Span];
        memset(replacement, 0x90, Span);
        replacement[0] = 0xE8;
        memcpy(replacement + 1, &displacement, sizeof(displacement));
        memcpy(site, replacement, sizeof(replacement));
        const BOOL flushed = FlushInstructionCache(GetCurrentProcess(), site, sizeof(replacement));
        if (!flushed)
        {
            memcpy(site, original, sizeof(original));
            FlushInstructionCache(GetCurrentProcess(), site, sizeof(original));
        }

        DWORD ignored;
        VirtualProtect(site, sizeof(original), prior, &ignored);
        if (!flushed)
        {
            VirtualFree(relay, 0, MEM_RELEASE);
            WriteLog("[ESE] Weather native total: patch reverted after flush failure.");
            return false;
        }
        return true;
    }

    bool InstallCrossbowHarpoonTotal()
    {
        const BYTE* const image = reinterpret_cast<const BYTE*>(GetModuleHandleW(NULL));
        const BYTE* const entry = reinterpret_cast<const BYTE*>(
            KenshiLib::GetRealAddress(&MedicalSystem::addWound));
        // Exact instruction sequence from the user's Kenshi executable:
        // load incoming pierce, subtract total harpoon, store and clamp.
        const BYTE original[] = {0xF3,0x41,0x0F,0x10,0x4F,0x08,0x0F,0x28,0xC1};
        const BYTE following[] = {
            0xF3,0x0F,0x5C,0xC7,0xF3,0x41,0x0F,0x11,0x47,0x08,
            0x44,0x0F,0x2F,0xD0,0x76,0x0B,0xF3,0x0F,0x58,0xC7,
            0x0F,0x28,0xF8,0x41,0x89,0x77,0x08,
            0xF3,0x41,0x0F,0x5C,0x4F,0x08,0xF3,0x0F,0x59,0xCA
        };
        const BYTE accumulation[] = {0xF3,0x0F,0x58,0xBB,0x30,0x02,0x00,0x00};
        if (!image || !entry || !IsReadableExecutableRange(entry, 1))
        {
            WriteLog("[ESE] Crossbow harpoon total skipped: runtime function unresolved.");
            return false;
        }
        const BYTE* candidate = NULL;
        for (size_t offset = 0x100; offset < 0x900; ++offset)
        {
            const BYTE* site = entry + offset;
            if (!MatchesWeatherCode(site, original, sizeof(original)) ||
                !MatchesWeatherCode(site + sizeof(original), following, sizeof(following)))
                continue;
            // Require the unique matching armour accumulation in the same function.
            unsigned matches = 0;
            const size_t start = offset > 0x280 ? offset - 0x280 : 0;
            for (size_t i = start; i < offset; ++i)
                if (MatchesWeatherCode(entry + i, accumulation, sizeof(accumulation))) ++matches;
            if (matches != 1) continue;
            if (candidate)
            {
                WriteLog("[ESE] Crossbow harpoon total skipped: multiple runtime matches.");
                return false;
            }
            candidate = site;
        }
        if (!candidate)
        {
            WriteLog("[ESE] Crossbow harpoon total skipped: no matching runtime instructions.");
            // Capture the actual in-memory body for the next diagnostic pass, not file-offset guesses.
            for (size_t offset = 0; crossbowTraceEnabled && offset < 0x900; offset += 32)
            {
                if (!IsReadableExecutableRange(entry + offset, 32)) break;
                char bytes[3 * 32 + 1] = "";
                for (size_t i = 0; i < 32; ++i)
                    sprintf_s(bytes + i * 3, sizeof(bytes) - i * 3, "%02X ", entry[offset + i]);
                char message[200];
                sprintf_s(message, sizeof(message), "[ESE] CROSSBOW_NATIVE_BYTES rva=0x%IX bytes=%s",
                    static_cast<size_t>(entry + offset - image), bytes);
                WriteLog(message);
            }
            return false;
        }

        // Save volatile integer and SIMD registers plus flags; the only changed value
        // is XMM7 (the total harpoon resistance). Original two instructions are replayed.
        BYTE code[] = {
            0x9C,0x50,0x51,0x52,0x41,0x50,0x41,0x51,0x41,0x52,0x41,0x53,
            0x48,0x81,0xEC,0x88,0x00,0x00,0x00,0x0F,0x29,0x44,0x24,0x20,
            0x0F,0x29,0x4C,0x24,0x30,0x0F,0x29,0x54,0x24,0x40,0x0F,0x29,
            0x5C,0x24,0x50,0x0F,0x29,0x64,0x24,0x60,0x0F,0x29,0x6C,0x24,
            0x70,0x4C,0x89,0xF9,0x0F,0x28,0xCF,0x48,0xB8,0x00,0x00,0x00,
            0x00,0x00,0x00,0x00,0x00,0xFF,0xD0,0xF3,0x0F,0x10,0xF8,0x0F,
            0x28,0x44,0x24,0x20,0x0F,0x28,0x4C,0x24,0x30,0x0F,0x28,0x54,
            0x24,0x40,0x0F,0x28,0x5C,0x24,0x50,0x0F,0x28,0x64,0x24,0x60,
            0x0F,0x28,0x6C,0x24,0x70,0x48,0x81,0xC4,0x88,0x00,0x00,0x00,
            0x41,0x5B,0x41,0x5A,0x41,0x59,0x41,0x58,0x5A,0x59,0x58,0x9D,
            0xF3,0x41,0x0F,0x10,0x4F,0x08,0x0F,0x28,0xC1,0xC3,
        };
        const ULONG_PTR callback = reinterpret_cast<ULONG_PTR>(&AdjustCrossbowHarpoon);
        memcpy(code + 57, &callback, sizeof(callback));
        if (!WriteNativeWeatherRelay(const_cast<BYTE*>(candidate), original, code))
        {
            WriteLog("[ESE] Crossbow harpoon total skipped: relay installation failed.");
            return false;
        }
        char message[192];
        sprintf_s(message, sizeof(message),
            "[ESE] Crossbow harpoon total installed successfully. entryRva=0x%IX siteRva=0x%IX",
            static_cast<size_t>(entry - image), static_cast<size_t>(candidate - image));
        WriteLog(message);
        return true;
    }

    bool InstallAcidRainProtectionTotal()
    {
        const BYTE* const image = reinterpret_cast<const BYTE*>(GetModuleHandleW(NULL));
        const BYTE* const entry = reinterpret_cast<const BYTE*>(
            KenshiLib::GetRealAddress(&MedicalSystem::gettingAcidRain));
        if (!image || !entry || !IsReadableExecutableRange(entry, 1))
        {
            WriteLog("[ESE] Acid rain native total skipped: runtime function unresolved.");
            return false;
        }

        // SDK が解決した実行中の関数を起点に、既知の関数内にある候補だけを探す。
        const BYTE* candidate = entry + 0x10D;
        if (!MatchesAcidRainTotalSite(candidate))
        {
            candidate = NULL;
            for (size_t offset = 0x5D; offset < 0x680; ++offset)
            {
                if (!MatchesAcidRainTotalSite(entry + offset))
                    continue;

                if (candidate)
                {
                    WriteLog("[ESE] Acid rain native total skipped: multiple runtime matches.");
                    return false;
                }
                candidate = entry + offset;
            }
        }
        if (!candidate)
        {
            LogAcidRainCode("expected-total", image, entry + 0x10D);
            LogAcidRainCode("file-total", image, image + 0x6473CD);
            for (size_t offset = 0; offset < 0x400; offset += 32)
            {
                if (!IsReadableExecutableRange(entry + offset, 32))
                    break;
                LogAcidRainCode("body", image, entry + offset);
            }
            WriteLog("[ESE] Acid rain native total skipped: no matching runtime instructions.");
            return false;
        }

        BYTE* const site = const_cast<BYTE*>(candidate);
        const BYTE (&original)[sizeof(acidRainTotalOriginal)] = acidRainTotalOriginal;

        // 呼び出し用の領域を確保し、合計だけを XMM8 へ戻して元の比較命令を実行する。
        unsigned char code[] = {
            0x48,0x83,0xEC,0x28,                // sub rsp, 28h
            0x49,0x8B,0xCD,                     // mov rcx, r13
            0x41,0x0F,0x28,0xC8,                // movaps xmm1, xmm8
            0x48,0xB8,0,0,0,0,0,0,0,0,         // mov rax, コールバック
            0xFF,0xD0,                          // call rax
            0x48,0x83,0xC4,0x28,                // add rsp, 28h
            0x44,0x0F,0x28,0xC0,                // movaps xmm8, xmm0
            0x8B,0xF7,                          // mov esi, edi
            0x41,0x39,0xBD,0x98,0x01,0x00,0x00,// cmp [r13+198h], edi
            0xC3                               // ret
        };
        const ULONG_PTR callback = reinterpret_cast<ULONG_PTR>(&CombineAcidRainProtection);
        memcpy(code + 13, &callback, sizeof(callback));

        if (!WriteNativeWeatherRelay(site, original, code))
            return false;

        char message[200];
        const ULONG_PTR base = reinterpret_cast<ULONG_PTR>(image);
        sprintf_s(message, sizeof(message),
            "[ESE] Acid rain native total installed successfully. entryRva=0x%IX siteRva=0x%IX",
            static_cast<size_t>(reinterpret_cast<ULONG_PTR>(entry) - base),
            static_cast<size_t>(reinterpret_cast<ULONG_PTR>(site) - base));
        WriteLog(message);
        return true;
    }

    template<bool Burning>
    bool MatchesBurningOrGasTotalSite(const BYTE* site)
    {
        const BYTE selector[] = {0x83,0x78,0x18,Burning ? 0x03 : 0x04,0x7D,0x06};
        const BYTE burningTail[] = {
            0xF3,0x0F,0x58,0xF8,0x41,0xFF,0xC1,0x49,0x83,0xC2,0x08,0x45,0x3B,0xCB,0x72,0x8D
        };
        const BYTE gasTail[] = {
            0xF3,0x44,0x0F,0x58,0xC0,0x41,0xFF,0xC1,0x49,0x83,0xC2,0x08,0x45,0x3B,0xCB,0x72,0x8C
        };
        const BYTE burningDisplay[] = {0x0F,0x28,0xC7,0xF3,0x0F,0x59,0x05};
        const BYTE gasDisplay[] = {0x41,0x0F,0x28,0xC0,0xF3,0x0F,0x59,0x05};
        const BYTE burningDamage[] = {0xF3,0x44,0x0F,0x5C,0xC0,0x41,0x0F,0x2F,0xF0,0x0F,0x83};
        const BYTE gasDamage[] = {0xF3,0x0F,0x5C,0xF8,0x0F,0x2F,0xF7,0x0F,0x83};
        const BYTE multiply[] = {0x41,0x0F,0x28,0xC0,0xF3,0x0F,0x59,0xC7};
        return MatchesWeatherCode(site, multiply, sizeof(multiply)) &&
            MatchesWeatherCode(site - (Burning ? 0x5C : 0x5D), selector, sizeof(selector)) &&
            (Burning ?
                MatchesWeatherCode(site - sizeof(burningTail), burningTail, sizeof(burningTail)) &&
                MatchesWeatherCode(site + 8, burningDamage, sizeof(burningDamage)) &&
                MatchesWeatherCode(site + 0x171, burningDisplay, sizeof(burningDisplay)) :
                MatchesWeatherCode(site - sizeof(gasTail), gasTail, sizeof(gasTail)) &&
                MatchesWeatherCode(site + 8, gasDamage, sizeof(gasDamage)) &&
                MatchesWeatherCode(site + 0x12C, gasDisplay, sizeof(gasDisplay)));
    }

    template<bool Burning>
    bool InstallBurningOrGasProtectionTotal()
    {
        const char* const label = Burning ? "Burning" : "Gas";
        const BYTE* const image = reinterpret_cast<const BYTE*>(GetModuleHandleW(NULL));
        const BYTE* const entry = reinterpret_cast<const BYTE*>(Burning ?
            KenshiLib::GetRealAddress(&MedicalSystem::gettingBurnt) :
            KenshiLib::GetRealAddress(&MedicalSystem::gettingGassed));
        char message[200];
        if (!image || !entry || !IsReadableExecutableRange(entry, 1))
        {
            sprintf_s(message, sizeof(message), "[ESE] %s native total skipped: runtime function unresolved.", label);
            WriteLog(message);
            return false;
        }

        const BYTE* candidate = NULL;
        for (size_t offset = 0x5D; offset < 0x200; ++offset)
        {
            if (!MatchesBurningOrGasTotalSite<Burning>(entry + offset))
                continue;
            if (candidate)
            {
                sprintf_s(message, sizeof(message), "[ESE] %s native total skipped: multiple runtime matches.", label);
                WriteLog(message);
                return false;
            }
            candidate = entry + offset;
        }
        if (!candidate)
        {
            sprintf_s(message, sizeof(message), "[ESE] %s native total skipped: no matching runtime instructions.", label);
            WriteLog(message);
            return false;
        }

        const BYTE original[] = {0x41,0x0F,0x28,0xC0,0xF3,0x0F,0x59,0xC7};
        // 火傷は RSI と XMM7、ガスは RBX と XMM8 が MedicalSystem と保護合計。
        BYTE code[] = {
            0x48,0x83,0xEC,0x28,          // sub rsp, 28h
            0x48,0x8B,0xCE,               // mov rcx, rsi（ガスでは rbx）
            0x40,0x0F,0x28,0xCF,          // movaps xmm1, xmm7（ガスでは xmm8）
            0x48,0xB8,0,0,0,0,0,0,0,0,   // mov rax, callback
            0xFF,0xD0,                    // call rax
            0x48,0x83,0xC4,0x28,          // add rsp, 28h
            0x40,0x0F,0x28,0xF8,          // movaps xmm7, xmm0（ガスでは xmm8）
            0x41,0x0F,0x28,0xC0,          // movaps xmm0, xmm8
            0xF3,0x0F,0x59,0xC7,          // mulss xmm0, xmm7
            0xC3
        };
        if (!Burning)
        {
            code[6] = 0xCB;
            code[7] = 0x41;
            code[10] = 0xC8;
            code[27] = 0x44;
            code[30] = 0xC0;
        }
        const ULONG_PTR callback = reinterpret_cast<ULONG_PTR>(Burning ?
            &CombineBurningProtection : &CombineGasProtection);
        memcpy(code + 13, &callback, sizeof(callback));

        if (!WriteNativeWeatherRelay(const_cast<BYTE*>(candidate), original, code))
            return false;

        const ULONG_PTR base = reinterpret_cast<ULONG_PTR>(image);
        sprintf_s(message, sizeof(message),
            "[ESE] %s native total installed successfully. entryRva=0x%IX siteRva=0x%IX", label,
            static_cast<size_t>(reinterpret_cast<ULONG_PTR>(entry) - base),
            static_cast<size_t>(reinterpret_cast<ULONG_PTR>(candidate) - base));
        WriteLog(message);
        return true;
    }

    void InstallAssassinationBonusInput()
    {
        unsigned char* const image = reinterpret_cast<unsigned char*>(GetModuleHandleW(NULL));
        if (!image)
        {
            WriteLog("[ESE] Assassination bonus input: game module unavailable.");
            return;
        }

        unsigned char* const call = image + 0x8844B2;
        unsigned char* const multiply = image + 0x8844D8;
        const unsigned char oldCall[] = { 0xE8,0xA7,0x53,0x78,0xFF };
        const unsigned char oldMultiply[] = { 0xF3,0x44,0x0F,0x59,0xC0 };
        const unsigned char newMove[] = { 0x44,0x0F,0x28,0xC0,0x90 };
        // 暗殺スキルの条件補正を読む呼び出しと、それに続く乗算が想定どおりかを確認する。
        // 一致しない版では、この経路への固定値加算を有効にしない。
        if (memcmp(call, oldCall, sizeof(oldCall)) != 0 ||
            memcmp(multiply, oldMultiply, sizeof(oldMultiply)) != 0)
        {
            WriteLog("[ESE] Assassination bonus input: unexpected game instructions.");
            return;
        }

        // ゲーム本来の健康状態・装備の計算と、既存のESE倍率フックを通す。
        assassinationSkillCondition = reinterpret_cast<AssassinationSkillConditionFn>(image + 0x985E);
        unsigned char relayCode[14] = { 0xFF,0x25,0,0,0,0 };
        const ULONG_PTR target = reinterpret_cast<ULONG_PTR>(&ReadAssassinationAttackSkill);
        memcpy(relayCode + 6, &target, sizeof(target));

        SYSTEM_INFO info;
        GetSystemInfo(&info);
        const ULONG_PTR step = info.dwAllocationGranularity;
        const ULONG_PTR aligned = reinterpret_cast<ULONG_PTR>(call) & ~(step - 1);
        unsigned char* relay = NULL;
        for (ULONG_PTR offset = step; offset <= 0x40000000; offset += step)
        {
            relay = static_cast<unsigned char*>(VirtualAlloc(
                reinterpret_cast<void*>(aligned + offset), sizeof(relayCode),
                MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
            if (relay) break;
        }
        if (!relay)
        {
            WriteLog("[ESE] Assassination bonus input: relay allocation failed.");
            return;
        }

        memcpy(relay, relayCode, sizeof(relayCode));
        DWORD relayProtection;
        if (!VirtualProtect(relay, sizeof(relayCode), PAGE_EXECUTE_READ, &relayProtection) ||
            !FlushInstructionCache(GetCurrentProcess(), relay, sizeof(relayCode)))
        {
            VirtualFree(relay, 0, MEM_RELEASE);
            WriteLog("[ESE] Assassination bonus input: relay initialization failed.");
            return;
        }

        const SIZE_T span = 0x26 + sizeof(newMove);
        DWORD oldProtection;
        if (!VirtualProtect(call, span, PAGE_EXECUTE_READWRITE, &oldProtection))
        {
            VirtualFree(relay, 0, MEM_RELEASE);
            WriteLog("[ESE] Assassination bonus input: game code is not writable.");
            return;
        }
        const LONG displacement = static_cast<LONG>(
            reinterpret_cast<LONG_PTR>(relay) - reinterpret_cast<LONG_PTR>(call + 5));
        memcpy(call + 1, &displacement, sizeof(displacement));
        memcpy(multiply, newMove, sizeof(newMove));

        const BOOL flushed = FlushInstructionCache(GetCurrentProcess(), call, span);
        if (!flushed)
        {
            memcpy(call, oldCall, sizeof(oldCall));
            memcpy(multiply, oldMultiply, sizeof(oldMultiply));
            FlushInstructionCache(GetCurrentProcess(), call, span);
        }
        DWORD ignored;
        VirtualProtect(call, span, oldProtection, &ignored);
        if (!flushed) VirtualFree(relay, 0, MEM_RELEASE);
        WriteLog(flushed
            ? "[ESE] Assassination bonus input installed."
            : "[ESE] Assassination bonus input: instruction cache flush failed.");
    }
}

namespace
{
    typedef float (*ThieveryRandomFn)();
    ThieveryRandomFn thieveryRandomOriginal = NULL;

    float LogThieveryRoll(float chance, Character* actor,
        RootObject* source, Character* witness)
    {
        const float roll = thieveryRandomOriginal();
        if (actor && actor->isPlayerCharacter())
        {
            const CharStats* const stats = actor->getStats();
            if (stats)
            {
                const Modifiers mods = GetModifiers(stats);
                char message[256];
                sprintf_s(message, sizeof(message),
                    "[ESE] THIEVERY_ROLL stats=%p source=%p witness=%p base=%.6f bonus=%.6f chance=%.8f roll=%.8f noticed=%d",
                    static_cast<const void*>(stats), static_cast<const void*>(source),
                    static_cast<const void*>(witness), stats->thieving,
                    mods.flatBonus[STAT_THIEVING], chance, roll, roll > chance ? 1 : 0);
                WriteLog(message);
            }
        }
        return roll;
    }

    void InstallThieveryRollLog()
    {
        unsigned char* const image = reinterpret_cast<unsigned char*>(GetModuleHandleW(NULL));
        if (!image) return;

        unsigned char* const site = image + 0x793CBA;
        const unsigned char expected[] = {
            0xE8,0xC1,0xE3,0x8A,0xFF,0x0F,0x28,0xF8,
            0xE8,0x1A,0x28,0x8B,0xFF,0x0F,0x2F,0xC7,
            0x0F,0x86,0xCC,0x00,0x00,0x00
        };
        if (memcmp(site - 8, expected, sizeof(expected)) != 0)
        {
            WriteLog("[ESE] Thievery roll diagnostics: unexpected game instructions.");
            return;
        }

        thieveryRandomOriginal = reinterpret_cast<ThieveryRandomFn>(image + 0x464D9);
        // XMM0 に成功率、RDX に実行者、R8 に窃盗元、R9 に目撃者を渡す。
        // 目撃者のスロットは、呼び出し元では RSP+0x78、中継コード内では RSP+0x80 にある。
        unsigned char relayCode[31] = {
            0x0F,0x28,0xC7, 0x48,0x8B,0xD6, 0x4D,0x8B,0xC4,
            0x4C,0x8B,0x8C,0x24,0x80,0,0,0, 0xFF,0x25,0,0,0,0
        };
        const ULONG_PTR target = reinterpret_cast<ULONG_PTR>(&LogThieveryRoll);
        memcpy(relayCode + 23, &target, sizeof(target));

        SYSTEM_INFO info;
        GetSystemInfo(&info);
        const ULONG_PTR step = info.dwAllocationGranularity;
        const ULONG_PTR aligned = reinterpret_cast<ULONG_PTR>(site) & ~(step - 1);
        unsigned char* relay = NULL;
        for (ULONG_PTR offset = step; offset <= 0x40000000; offset += step)
        {
            relay = static_cast<unsigned char*>(VirtualAlloc(
                reinterpret_cast<void*>(aligned + offset), sizeof(relayCode),
                MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
            if (relay) break;
        }
        if (!relay)
        {
            WriteLog("[ESE] Thievery roll diagnostics: relay allocation failed.");
            return;
        }

        memcpy(relay, relayCode, sizeof(relayCode));
        DWORD relayProtection;
        if (!VirtualProtect(relay, sizeof(relayCode), PAGE_EXECUTE_READ, &relayProtection) ||
            !FlushInstructionCache(GetCurrentProcess(), relay, sizeof(relayCode)))
        {
            VirtualFree(relay, 0, MEM_RELEASE);
            WriteLog("[ESE] Thievery roll diagnostics: relay initialization failed.");
            return;
        }

        unsigned char replacement[5] = { 0xE8,0,0,0,0 };
        const LONG displacement = static_cast<LONG>(
            reinterpret_cast<LONG_PTR>(relay) - reinterpret_cast<LONG_PTR>(site + 5));
        memcpy(replacement + 1, &displacement, sizeof(displacement));
        DWORD oldProtection;
        if (!VirtualProtect(site, sizeof(replacement), PAGE_EXECUTE_READWRITE, &oldProtection))
        {
            VirtualFree(relay, 0, MEM_RELEASE);
            WriteLog("[ESE] Thievery roll diagnostics: game code is not writable.");
            return;
        }
        memcpy(site, replacement, sizeof(replacement));
        const BOOL flushed = FlushInstructionCache(GetCurrentProcess(), site, sizeof(replacement));
        if (!flushed)
        {
            memcpy(site, expected + 8, sizeof(replacement));
            FlushInstructionCache(GetCurrentProcess(), site, sizeof(replacement));
        }
        DWORD ignored;
        VirtualProtect(site, sizeof(replacement), oldProtection, &ignored);
        if (!flushed) VirtualFree(relay, 0, MEM_RELEASE);
        WriteLog(flushed
            ? "[ESE] Thievery roll diagnostics installed at RVA 0x793CBA."
            : "[ESE] Thievery roll diagnostics: instruction cache flush failed.");
    }
}

namespace
{
    typedef float (*FencingChanceFn)(Character*, Item*, RootObject*);
    typedef bool (*FencingCheckFn)(Character*, Item*, RootObject*);
    FencingChanceFn fencingChanceOriginal = NULL;
    FencingCheckFn fencingCheckOriginal = NULL;

    struct FencingCheckSample
    {
        Character* buyer;
        Item* item;
        RootObject* seller;
        float chance;
        unsigned reads;
        const CharStats* stats;
        float base;
        float mult;
        float bonus;
        float skillUsed;
        unsigned skillReads;
    };
    __declspec(thread) FencingCheckSample* activeFencingCheck = NULL;
    typedef float (*FencingGetStatFn)(const CharStats*, StatsEnumerated, bool);
    FencingGetStatFn fencingGetStat = NULL;

    void CaptureFencingModifiers(FencingCheckSample& sample, const CharStats* stats)
    {
        if (!stats)
            return;

        sample.stats = stats;
        sample.base = stats->thieving;
        const Modifiers mods = GetModifiers(stats);
        sample.bonus = mods.flatBonus[STAT_THIEVING];
        for (size_t i = 0; i < configuredStatCount; ++i)
        {
            if (configuredStats[i].stat == STAT_THIEVING)
            {
                sample.mult = mods.configured[i];
                break;
            }
        }
    }

    float FencingSkillRead_Hook(const CharStats* stats, StatsEnumerated stat, bool unmodified)
    {
        const float used = fencingGetStat(stats, stat, unmodified);
        FencingCheckSample* const sample = activeFencingCheck;
        if (sample && stats && stats->me == sample->seller && stat == STAT_THIEVING && !unmodified)
        {
            CaptureFencingModifiers(*sample, stats);
            sample->skillUsed = used;
            ++sample->skillReads;
        }
        return used;
    }

    bool InstallFencingSkillProbe(const BYTE* module)
    {
        BYTE* const site = const_cast<BYTE*>(module + 0x792A88);
        const BYTE expected[] = { 0xE8, 0xA1, 0xF6, 0x88, 0xFF };
        if (memcmp(site, expected, sizeof(expected)) != 0)
            return false;

        SYSTEM_INFO systemInfo;
        GetSystemInfo(&systemInfo);
        const uintptr_t granularity = systemInfo.dwAllocationGranularity;
        const uintptr_t aligned = reinterpret_cast<uintptr_t>(site) & ~(granularity - 1);
        BYTE* relay = NULL;
        for (uintptr_t offset = granularity; offset < 0x7FFF0000; offset += granularity)
        {
            relay = static_cast<BYTE*>(VirtualAlloc(reinterpret_cast<void*>(aligned + offset),
                4096, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
            if (relay)
                break;
        }
        if (!relay)
            return false;

        const uintptr_t target = reinterpret_cast<uintptr_t>(&FencingSkillRead_Hook);
        const BYTE jump[] = { 0xFF, 0x25, 0x00, 0x00, 0x00, 0x00 };
        memcpy(relay, jump, sizeof(jump));
        memcpy(relay + sizeof(jump), &target, sizeof(target));

        DWORD previousProtect;
        if (!VirtualProtect(relay, 4096, PAGE_EXECUTE_READ, &previousProtect) ||
            !FlushInstructionCache(GetCurrentProcess(), relay, sizeof(jump) + sizeof(target)) ||
            !VirtualProtect(site, sizeof(expected), PAGE_EXECUTE_READWRITE, &previousProtect))
        {
            VirtualFree(relay, 0, MEM_RELEASE);
            return false;
        }

        fencingGetStat = reinterpret_cast<FencingGetStatFn>(module + 0x2212E);
        const LONG displacement = static_cast<LONG>(
            reinterpret_cast<intptr_t>(relay) - reinterpret_cast<intptr_t>(site + sizeof(expected)));
        memcpy(site + 1, &displacement, sizeof(displacement));
        FlushInstructionCache(GetCurrentProcess(), site, sizeof(expected));
        DWORD ignored;
        VirtualProtect(site, sizeof(expected), previousProtect, &ignored);
        return true;
    }

    float FencingChanceDiagnostic_Hook(Character* buyer, Item* item, RootObject* seller)
    {
        const float chance = fencingChanceOriginal(buyer, item, seller);
        FencingCheckSample* const sample = activeFencingCheck;
        if (sample && sample->buyer == buyer && sample->item == item && sample->seller == seller)
        {
            sample->chance = chance;
            ++sample->reads;
        }
        return chance;
    }

    bool FencingCheckDiagnostic_Hook(Character* buyer, Item* item, RootObject* seller)
    {
        FencingCheckSample sample = {0};
        sample.buyer = buyer;
        sample.item = item;
        sample.seller = seller;
        sample.mult = 1.0f;
        if (seller)
        {
            const itemType type = seller->getDataType();
            if (type == CHARACTER || type == GAMESTATE_CHARACTER)
                CaptureFencingModifiers(sample, static_cast<Character*>(seller)->getStats());
        }
        FencingCheckSample* const previous = activeFencingCheck;
        activeFencingCheck = &sample;
        const bool noticed = fencingCheckOriginal(buyer, item, seller);
        activeFencingCheck = previous;

        char skillText[32] = "NA";
        if (sample.skillReads)
            sprintf_s(skillText, sizeof(skillText), "%.6f", sample.skillUsed);

        char message[512];
        sprintf_s(message, sizeof(message),
            "[ESE] FENCING_CHECK buyer=%p seller=%p item=%p stats=%p modifiersKnown=%d"
            " base=%.6f mult=%.6f bonus=%.6f skillReads=%u skillUsed=%s"
            " chanceReads=%u chance=%.8f noticed=%d",
            static_cast<void*>(buyer), static_cast<void*>(seller), static_cast<void*>(item),
            static_cast<const void*>(sample.stats), sample.stats ? 1 : 0,
            sample.base, sample.mult, sample.bonus, sample.skillReads, skillText,
            sample.reads, sample.chance, noticed ? 1 : 0);
        WriteLog(message);
        return noticed;
    }

    void InstallFencingDiagnostics()
    {
        const BYTE* const module = reinterpret_cast<const BYTE*>(GetModuleHandleW(NULL));
        const intptr_t chance = KenshiLib::GetRealAddress(&Character::getFencingSuccessChance);
        const intptr_t check = KenshiLib::GetRealAddress(&Character::_NV_stolenGoodsDetectionCheck);
        const BYTE chanceEntry[] = { 0x48, 0x89, 0x6C, 0x24, 0x18, 0x48, 0x89, 0x7C, 0x24, 0x20 };
        const BYTE checkEntry[] = { 0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10 };
        const BYTE comparison[] = { 0xE8, 0x11, 0x41, 0x8A, 0xFF, 0x0F, 0x28, 0xF8,
            0xE8, 0x2F, 0x38, 0x8B, 0xFF, 0x0F, 0x2F, 0xC7, 0x76, 0x6D };
        if (!module || chance != reinterpret_cast<intptr_t>(module + 0x7928F0) ||
            check != reinterpret_cast<intptr_t>(module + 0x792BD0) ||
            memcmp(module + 0x7928F0, chanceEntry, sizeof(chanceEntry)) != 0 ||
            memcmp(module + 0x792BD0, checkEntry, sizeof(checkEntry)) != 0 ||
            memcmp(module + 0x792C9D, comparison, sizeof(comparison)) != 0)
        {
            WriteLog("[ESE] Fencing diagnostics skipped: unexpected executable addresses or bytes.");
            return;
        }
        if (InstallHook("Fencing chance probe", chance,
            reinterpret_cast<void*>(&FencingChanceDiagnostic_Hook), &fencingChanceOriginal))
        {
            if (InstallHook("Fencing sale check", check,
                reinterpret_cast<void*>(&FencingCheckDiagnostic_Hook), &fencingCheckOriginal))
            {
                WriteLog(InstallFencingSkillProbe(module)
                    ? "[ESE] Fencing skill input probe installed successfully."
                    : "[ESE] Fencing skill input probe failed to install.");
            }
        }
    }
}

namespace
{
    typedef float (*ComaThresholdFn)(const MedicalSystem*);
    typedef MedicalSystem::CollapseStage (*ComaCollapseFn)(
        MedicalSystem*, MedicalSystem::HealthPartStatus*, float);

    ComaThresholdFn comaThresholdOriginal = NULL;
    ComaCollapseFn comaCollapseOriginal = NULL;
    const BYTE* comaModule = NULL;

    struct ComaSample
    {
        MedicalSystem* medical;
        unsigned reads;
        float base;
        float mult;
        float bonus;
        float effective;
        float before;
        float used;
        bool applied;
    };

    __declspec(thread) ComaSample* activeComaSample = NULL;
    __declspec(thread) DWORD comaLogTick = 0;
    __declspec(thread) const CharStats* comaLogStats = NULL;
    __declspec(thread) float comaLogMult = 0.0f;
    __declspec(thread) float comaLogBonus = 0.0f;

    float ComaThreshold_Hook(const MedicalSystem* medical)
    {
        const float native = comaThresholdOriginal(medical);
        ComaSample* const sample = activeComaSample;
        if (!sample || sample->medical != medical || !medical->stats)
            return native;

        const CharStats* const stats = medical->stats;
        const float base = stats->_toughness * stats->ageMult;
        const float mult = GetToughnessEquipmentMultiplier(stats);
        const float bonus = GetModifiers(stats).flatBonus[STAT_TOUGHNESS];
        const float effective = base * mult + bonus;

        float scale, low, high;
        memcpy(&scale, comaModule + 0x1681AD8, sizeof(scale));
        memcpy(&low, comaModule + 0x2132EE0, sizeof(low));
        memcpy(&high, comaModule + 0x2132EE4, sizeof(high));

        const float nativeReplay = -(low + (high - low) * (base * scale));
        const float error = nativeReplay - native;
        const float adjusted = -(low + (high - low) *
            ((std::max)(0.0f, effective) * scale));
        const bool applied = (mult != 1.0f || bonus != 0.0f) &&
            _finite(effective) && _finite(adjusted) &&
            error >= -0.0001f && error <= 0.0001f;
        const float used = applied ? adjusted : native;

        ++sample->reads;
        sample->base = base;
        sample->mult = mult;
        sample->bonus = bonus;
        sample->effective = effective;
        sample->before = native;
        sample->used = used;
        sample->applied = applied;
        // 補正後の打たれ強さで再計算したKOしきい値を、倒れるかどうかの判定へ返す。
        return used;
    }

    MedicalSystem::CollapseStage ComaCollapse_Hook(
        MedicalSystem* medical, MedicalSystem::HealthPartStatus* part, float bias)
    {
        if (!medical || !part || !medical->stats || !medical->me ||
            !IsEnabled() || inspecting)
            return comaCollapseOriginal(medical, part, bias);

        const float hp = part->flesh - part->fleshStun +
            (part->whatAmI == MedicalSystem::HealthPartStatus::PART_LEG ?
                part->bandaging : part->juryRigging);
        const int type = static_cast<int>(part->whatAmI);
        const bool fatal = part->fatal;
        ComaSample sample = {0};
        sample.medical = medical;
        ComaSample* const previous = activeComaSample;
        activeComaSample = &sample;
        const MedicalSystem::CollapseStage stage = comaCollapseOriginal(medical, part, bias);
        activeComaSample = previous;

        if (!sample.reads)
            return stage;

        const CharStats* const stats = medical->stats;
        if (!medical->me->isPlayerCharacter())
        {
            static volatile LONG npcComaSamples = 0;
            if (sample.mult != 1.0f || sample.bonus != 0.0f)
                LogNpcInput("KO_THRESHOLD", stats, sample.before, sample.used, sample.applied,
                    npcComaSamples);
            return stage;
        }

        const DWORD now = GetTickCount();
        if (comaLogStats == stats && comaLogMult == sample.mult && comaLogBonus == sample.bonus &&
            comaLogTick && now - comaLogTick < 750)
            return stage;

        comaLogTick = now;
        comaLogStats = stats;
        comaLogMult = sample.mult;
        comaLogBonus = sample.bonus;

        char message[512];
        sprintf_s(message, sizeof(message),
            "[ESE] TOUGHNESS_COMA stats=%p part=%p type=%d fatal=%d"
            " base=%.5f mult=%.5f bonus=%.5f effective=%.5f"
            " hpCompared=%.5f thresholdBefore=%.5f thresholdUsed=%.5f"
            " thresholdReads=%u applied=%d belowThreshold=%d collapseStage=%d",
            static_cast<const void*>(stats), static_cast<void*>(part), type, fatal ? 1 : 0,
            sample.base, sample.mult, sample.bonus, sample.effective, hp, sample.before, sample.used,
            sample.reads, sample.applied ? 1 : 0, hp < sample.used ? 1 : 0,
            static_cast<int>(stage));
        WriteLog(message);
        return stage;
    }

    __declspec(thread) const CharStats* koDisplayLastStats = NULL;
    __declspec(thread) float koDisplayLastMult = 0.0f;
    __declspec(thread) float koDisplayLastBonus = 0.0f;
    __declspec(thread) int koDisplayLastValue = 0;

    float KOPointDisplay_Hook(const MedicalSystem* medical)
    {
        if (!medical || !medical->stats || !medical->me ||
            !IsEnabled() || inspecting)
            return comaThresholdOriginal(medical);

        ComaSample sample = {0};
        sample.medical = medical->stats->medical;
        if (sample.medical != medical)
            return comaThresholdOriginal(medical);

        float used;
        {
            ProbeScope<ComaSample> scope(activeComaSample, &sample);
            used = ComaThreshold_Hook(medical);
        }

        if (medical->me->isPlayerCharacter() && sample.reads && _finite(used) &&
            used >= -2147483648.0 && used < 2147483648.0)
        {
            const CharStats* const stats = medical->stats;
            const int shown = static_cast<int>(used);
            if (stats != koDisplayLastStats || sample.mult != koDisplayLastMult ||
                sample.bonus != koDisplayLastBonus || shown != koDisplayLastValue)
            {
                koDisplayLastStats = stats;
                koDisplayLastMult = sample.mult;
                koDisplayLastBonus = sample.bonus;
                koDisplayLastValue = shown;

                char message[384];
                sprintf_s(message, sizeof(message),
                    "[ESE] KO_POINT_DISPLAY stats=%p base=%.5f mult=%.5f bonus=%.5f"
                    " thresholdBefore=%.5f thresholdUsed=%.5f shown=%d applied=%d",
                    static_cast<const void*>(stats), sample.base, sample.mult, sample.bonus,
                    sample.before, used, shown, sample.applied ? 1 : 0);
                WriteLog(message);
            }
        }
        return used;
    }

    bool InstallKOCallPair(const BYTE* module, size_t firstRva, size_t secondRva,
        const BYTE (&expected)[2][9], uintptr_t target)
    {
        BYTE* sites[] = {
            const_cast<BYTE*>(module + firstRva),
            const_cast<BYTE*>(module + secondRva)
        };
        for (size_t i = 0; i < 2; ++i)
        {
            if (memcmp(sites[i], expected[i], sizeof(expected[i])) != 0)
                return false;
        }

        SYSTEM_INFO info;
        GetSystemInfo(&info);
        const uintptr_t granularity = info.dwAllocationGranularity;
        const uintptr_t aligned = reinterpret_cast<uintptr_t>(sites[1]) & ~(granularity - 1);
        BYTE* relay = NULL;
        for (uintptr_t offset = granularity; offset < 0x7FFE0000; offset += granularity)
        {
            relay = static_cast<BYTE*>(VirtualAlloc(reinterpret_cast<void*>(aligned + offset),
                4096, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
            if (relay)
                break;
        }
        if (!relay)
            return false;

        const BYTE jump[] = {0xFF, 0x25, 0x00, 0x00, 0x00, 0x00};
        // 中継コードから指定されたコールバックに制御を移す。
        memcpy(relay, jump, sizeof(jump));
        memcpy(relay + sizeof(jump), &target, sizeof(target));
        DWORD ignored;
        if (!VirtualProtect(relay, 4096, PAGE_EXECUTE_READ, &ignored) ||
            !FlushInstructionCache(GetCurrentProcess(), relay, sizeof(jump) + sizeof(target)))
        {
            VirtualFree(relay, 0, MEM_RELEASE);
            return false;
        }

        DWORD protect[2];
        size_t writable = 0;
        for (; writable < 2; ++writable)
        {
            if (!VirtualProtect(sites[writable], 5, PAGE_EXECUTE_READWRITE, &protect[writable]))
                break;
        }
        bool installed = writable == 2;
        if (installed)
        {
            for (size_t i = 0; i < 2; ++i)
            {
                const LONG rel32 = static_cast<LONG>(
                    reinterpret_cast<intptr_t>(relay) - reinterpret_cast<intptr_t>(sites[i] + 5));
                memcpy(sites[i] + 1, &rel32, sizeof(rel32));
            }
            for (size_t i = 0; i < 2; ++i)
            {
                if (!FlushInstructionCache(GetCurrentProcess(), sites[i], 5))
                    installed = false;
            }
            if (!installed)
            {
                for (size_t i = 0; i < 2; ++i)
                {
                    memcpy(sites[i], expected[i], 5);
                    FlushInstructionCache(GetCurrentProcess(), sites[i], 5);
                }
            }
        }
        while (writable > 0)
        {
            --writable;
            VirtualProtect(sites[writable], 5, protect[writable], &ignored);
        }
        if (!installed)
            VirtualFree(relay, 0, MEM_RELEASE);
        return installed;
    }

    bool InstallKOPointDisplay(const BYTE* module)
    {
        const BYTE expected[2][9] = {
            {0xE8, 0x27, 0x54, 0x79, 0xFF, 0xF3, 0x0F, 0x2C, 0xC0},
            {0xE8, 0x4B, 0x35, 0x79, 0xFF, 0xF3, 0x0F, 0x2C, 0xC0}
        };
        return InstallKOCallPair(module, 0x89398B, 0x895867, expected,
            reinterpret_cast<uintptr_t>(&KOPointDisplay_Hook));
    }

    typedef void (*KOStartTimerFn)(MedicalSystem*);
    typedef void (*KOSkillTimerFn)(MedicalSystem*, float);

    KOStartTimerFn koStartTimerOriginal = NULL;
    KOSkillTimerFn koSkillTimerOriginal = NULL;
    float koTimerToughnessScale = 0.0f;

    struct KOTimerSample
    {
        const CharStats* stats;
        float base;
        float mult;
        float bonus;
        float effective;
        float factorBefore;
        float factorUsed;
        unsigned reads;
        bool applied;
    };

    __declspec(thread) KOTimerSample* activeKOTimerSample = NULL;

    void PrepareKOTimerSample(MedicalSystem* medical, KOTimerSample& sample)
    {
        if (!medical || !medical->stats || !medical->me ||
            !IsEnabled() || inspecting)
            return;

        sample.stats = medical->stats;
        sample.base = sample.stats->_toughness * sample.stats->ageMult;
        sample.mult = GetToughnessEquipmentMultiplier(sample.stats);
        sample.bonus = GetModifiers(sample.stats).flatBonus[STAT_TOUGHNESS];
        sample.effective = sample.base * sample.mult + sample.bonus;
    }

    float KOTimerFactor_Hook(float input, float low, float high)
    {
        const float before = low + (high - low) * input;
        KOTimerSample* const sample = activeKOTimerSample;
        if (!sample || !sample->stats)
            return before;

        const float error = input - sample->base * koTimerToughnessScale;
        const float adjustedInput = (std::max)(0.0f, sample->effective) * koTimerToughnessScale;
        const float adjusted = low + (high - low) * adjustedInput;
        const bool applied = (sample->mult != 1.0f || sample->bonus != 0.0f) &&
            _finite(sample->effective) && _finite(adjusted) &&
            error >= -0.000001f && error <= 0.000001f;
        const float used = applied ? (std::max)(0.0f, adjusted) : before;

        ++sample->reads;
        sample->factorBefore = before;
        sample->factorUsed = used;
        sample->applied = applied;
        // 補正後の打たれ強さから求めた係数を、気絶時間の計算へ返す。
        return used;
    }

    void LogKOTimer(const char* route, const KOTimerSample& sample,
        float skillArg, float timerSeconds)
    {
        if (!sample.reads)
            return;

        if (!ProbePlayer(sample.stats->me))
        {
            static volatile LONG npcTimerSamples = 0;
            if (sample.mult != 1.0f || sample.bonus != 0.0f)
                LogNpcInput("KO_TIMER_FACTOR", sample.stats, sample.factorBefore,
                    sample.factorUsed, sample.applied, npcTimerSamples);
            return;
        }

        char message[512];
        sprintf_s(message, sizeof(message),
            "[ESE] TOUGHNESS_KO_TIMER route=%s stats=%p base=%.5f mult=%.5f bonus=%.5f"
            " effective=%.5f factorBefore=%.6f factorUsed=%.6f factorReads=%u"
            " skillArg=%.6f timerSeconds=%.6f applied=%d",
            route, static_cast<const void*>(sample.stats), sample.base, sample.mult,
            sample.bonus, sample.effective, sample.factorBefore, sample.factorUsed,
            sample.reads, skillArg, timerSeconds, sample.applied ? 1 : 0);
        WriteLog(message);
    }

    volatile LONG koTimerComparisonDone = 0;

    struct KOTimerRestore
    {
        MedicalSystem* medical;
        const float saved;

        explicit KOTimerRestore(MedicalSystem* self)
            : medical(self), saved(self->knockoutTimer)
        {
        }

        ~KOTimerRestore()
        {
            medical->knockoutTimer = saved;
        }
    };

    void CompareKOSkillTimers(MedicalSystem* medical, const KOTimerSample& live)
    {
        if (!koSkillTimerOriginal || !live.stats || !live.reads || !live.applied ||
            InterlockedCompareExchange(&koTimerComparisonDone, 1, 0) != 0)
            return;

        const float skill = 1.0f;
        // 比較用の nativeSeconds と adjustedSeconds は同じ skill で計算する。
        // liveTimer は実戦のタイマーであり、比較後にその値へ戻す。
        const float liveTimer = medical->knockoutTimer;
        KOTimerSample native = live;
        native.mult = 1.0f;
        native.bonus = 0.0f;
        native.effective = native.base;
        native.reads = 0;
        native.applied = false;

        KOTimerSample adjusted = live;
        adjusted.reads = 0;
        adjusted.applied = false;

        float nativeSeconds;
        float adjustedSeconds;
        {
            KOTimerRestore restore(medical);
            {
                ProbeScope<KOTimerSample> scope(activeKOTimerSample, &native);
                koSkillTimerOriginal(medical, skill);
                nativeSeconds = medical->knockoutTimer;
            }
            medical->knockoutTimer = restore.saved;
            {
                ProbeScope<KOTimerSample> scope(activeKOTimerSample, &adjusted);
                koSkillTimerOriginal(medical, skill);
                adjustedSeconds = medical->knockoutTimer;
            }
        }

        char message[640];
        sprintf_s(message, sizeof(message),
            "[ESE] TOUGHNESS_KO_TIMER_COMPARE stats=%p skillArg=%.3f base=%.5f"
            " mult=%.5f bonus=%.5f effective=%.5f nativeReads=%u adjustedReads=%u"
            " factorBefore=%.6f factorUsed=%.6f nativeSeconds=%.6f"
            " adjustedSeconds=%.6f liveSeconds=%.6f restoredSeconds=%.6f applied=%d",
            static_cast<const void*>(live.stats), skill, live.base, live.mult, live.bonus,
            live.effective, native.reads, adjusted.reads, native.factorUsed, adjusted.factorUsed,
            nativeSeconds, adjustedSeconds, liveTimer, medical->knockoutTimer,
            adjusted.applied ? 1 : 0);
        WriteLog(message);
    }

    void KOStartTimer_Hook(MedicalSystem* medical)
    {
        KOTimerSample sample = {0};
        PrepareKOTimerSample(medical, sample);
        {
            ProbeScope<KOTimerSample> scope(activeKOTimerSample, &sample);
            koStartTimerOriginal(medical);
        }
        if (sample.reads)
        {
            LogKOTimer("start", sample, 0.0f, medical->knockoutTimer);
            if (ProbePlayer(medical->me))
                CompareKOSkillTimers(medical, sample);
        }
    }

    void KOSkillTimer_Hook(MedicalSystem* medical, float skill)
    {
        KOTimerSample sample = {0};
        PrepareKOTimerSample(medical, sample);
        {
            ProbeScope<KOTimerSample> scope(activeKOTimerSample, &sample);
            koSkillTimerOriginal(medical, skill);
        }
        if (sample.reads)
            LogKOTimer("skill", sample, skill, medical->knockoutTimer);
    }

    void InstallKOTimerDiagnostics()
    {
        const BYTE* const module = reinterpret_cast<const BYTE*>(GetModuleHandleW(NULL));
        const intptr_t start = KenshiLib::GetRealAddress(&MedicalSystem::startKnockoutTimer);
        const intptr_t skill = KenshiLib::GetRealAddress(&MedicalSystem::knockout);
        const BYTE startEntry[] = {0x40, 0x53, 0x48, 0x83, 0xEC, 0x50, 0x48, 0x8B, 0x81};
        const BYTE skillEntry[] = {0x40, 0x53, 0x48, 0x83, 0xEC, 0x40, 0xF3, 0x0F, 0x10};
        const BYTE expected[2][9] = {
            {0xE8, 0xBF, 0x1D, 0x9D, 0xFF, 0xF2, 0x0F, 0x10, 0x35},
            {0xE8, 0x08, 0x1C, 0x9D, 0xFF, 0x48, 0x8B, 0xCB, 0x0F}
        };
        if (!module || start != reinterpret_cast<intptr_t>(module + 0x643D40) ||
            skill != reinterpret_cast<intptr_t>(module + 0x643EF0) ||
            memcmp(module + 0x643D40, startEntry, sizeof(startEntry)) != 0 ||
            memcmp(module + 0x643EF0, skillEntry, sizeof(skillEntry)) != 0 ||
            memcmp(module + 0x643D95, expected[0], sizeof(expected[0])) != 0 ||
            memcmp(module + 0x643F4C, expected[1], sizeof(expected[1])) != 0)
        {
            WriteLog("[ESE] KO timer diagnostics skipped: unexpected executable addresses or bytes.");
            return;
        }

        memcpy(&koTimerToughnessScale, module + 0x1681AD8, sizeof(koTimerToughnessScale));
        const bool startInstalled = InstallHook("KO timer start", start,
            reinterpret_cast<void*>(&KOStartTimer_Hook), &koStartTimerOriginal);
        const bool skillInstalled = InstallHook("KO timer skill", skill,
            reinterpret_cast<void*>(&KOSkillTimer_Hook), &koSkillTimerOriginal);
        const bool installed = startInstalled && skillInstalled &&
            InstallKOCallPair(module, 0x643D95, 0x643F4C, expected,
                reinterpret_cast<uintptr_t>(&KOTimerFactor_Hook));
        WriteLog(installed
            ? "[ESE] KO timer diagnostics installed successfully."
            : "[ESE] KO timer diagnostics failed to install.");
    }

    void InstallComaThresholdDiagnostics()
    {
        const BYTE* const module = reinterpret_cast<const BYTE*>(GetModuleHandleW(NULL));
        const intptr_t threshold = KenshiLib::GetRealAddress(&MedicalSystem::pointOfNoReturn);
        const intptr_t collapse = KenshiLib::GetRealAddress(&MedicalSystem::getCollapseStage);
        const BYTE thresholdEntry[] = {
            0x48, 0x83, 0xEC, 0x28, 0x48, 0x8B, 0x81, 0xA8, 0x01, 0x00, 0x00
        };
        const BYTE collapseEntry[] = {
            0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83, 0xEC, 0x40
        };
        const BYTE legComparison[] = {0xE8, 0x2D, 0x53, 0x9E, 0xFF, 0x0F, 0x2F, 0xC7};
        const BYTE otherComparison[] = {0xE8, 0x01, 0x53, 0x9E, 0xFF, 0x0F, 0x2F, 0xC6};
        if (!module || threshold != reinterpret_cast<intptr_t>(module + 0x643050) ||
            collapse != reinterpret_cast<intptr_t>(module + 0x6439C0) ||
            memcmp(module + 0x643050, thresholdEntry, sizeof(thresholdEntry)) != 0 ||
            memcmp(module + 0x6439C0, collapseEntry, sizeof(collapseEntry)) != 0 ||
            memcmp(module + 0x643A85, legComparison, sizeof(legComparison)) != 0 ||
            memcmp(module + 0x643AB1, otherComparison, sizeof(otherComparison)) != 0)
        {
            WriteLog("[ESE] Coma diagnostics skipped: unexpected executable addresses or bytes.");
            return;
        }

        const BYTE* const thunk = module + 0x28DB7;
        LONG displacement = 0;
        memcpy(&displacement, thunk + 1, sizeof(displacement));
        if (thunk[0] != 0xE9 || reinterpret_cast<intptr_t>(thunk + 5) + displacement != threshold)
        {
            WriteLog("[ESE] Coma diagnostics skipped: threshold call target differs.");
            return;
        }

        comaModule = module;
        if (InstallHook("Coma threshold", threshold, reinterpret_cast<void*>(&ComaThreshold_Hook),
            &comaThresholdOriginal))
        {
            if (InstallHook("Coma collapse diagnostics", collapse,
                reinterpret_cast<void*>(&ComaCollapse_Hook), &comaCollapseOriginal))
            {
                WriteLog(InstallKOPointDisplay(module)
                    ? "[ESE] KO point display installed successfully."
                    : "[ESE] KO point display failed to install.");
            }
        }
    }

    namespace EseOptions
    {
        struct Values
        {
            bool label;
            bool colors;
            Values() : label(true), colors(true) {}
        };
        Values current; // The checkboxes retain pointers to these members.
        bool ShowLabel() { return current.label; }
        bool UseCustomColors() { return current.colors; }
        Values saved;
        bool haveFile = false;
        bool writable = false;
        bool tabReady = false;
        std::wstring path;
        typedef void (*WindowFn)(OptionsWindow*);
        WindowFn originalCreate = NULL;
        WindowFn originalSave = NULL;

        // Accept only our two boolean keys. Preserve unknown/newer files unchanged.
        bool Take(const std::string& s, size_t& pos, const char* token)
        {
            while (pos < s.size() && strchr(" \t\r\n", s[pos]) && s[pos] != 0) ++pos;
            const size_t n = strlen(token);
            if (s.compare(pos, n, token) != 0) return false;
            pos += n;
            return true;
        }

        bool Parse(const std::string& s, Values& out)
        {
            size_t pos = s.compare(0, 3, "\xEF\xBB\xBF") == 0 ? 3 : 0;
            if (!Take(s, pos, "{")) return false;
            Values result;
            int seen = 0;
            do
            {
                int key = 0;
                if (Take(s, pos, "\"show_ese_label\"")) key = 1;
                else if (Take(s, pos, "\"use_ese_text_colors\"")) key = 2;
                if (!key || (seen & key) || !Take(s, pos, ":")) return false;
                seen |= key;
                const bool value = Take(s, pos, "true");
                if (!value && !Take(s, pos, "false")) return false;
                if (key == 1) result.label = value;
                else result.colors = value;
            } while (Take(s, pos, ","));
            if (!Take(s, pos, "}") || !Take(s, pos, "") || pos != s.size()) return false;
            out = result;
            return true;
        }

        std::string Encode(const Values& v)
        {
            return std::string("{\r\n    \"show_ese_label\": ") + (v.label ? "true" : "false") +
                ",\r\n    \"use_ese_text_colors\": " + (v.colors ? "true" : "false") + "\r\n}\r\n";
        }

        void Report(const char* action)
        {
            char message[160];
            sprintf_s(message, sizeof(message), "[ESE] SETTINGS %s show_ese_label=%d use_ese_text_colors=%d",
                action, current.label ? 1 : 0, current.colors ? 1 : 0);
            WriteLog(message);
        }

        bool ReadSettings(const std::wstring& source, bool& missing)
        {
            missing = false;
            HANDLE file = CreateFileW(source.c_str(), GENERIC_READ, FILE_SHARE_READ, NULL,
                OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
            if (file == INVALID_HANDLE_VALUE)
            {
                const DWORD error = GetLastError();
                missing = error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND;
                return missing;
            }
            char bytes[4097];
            DWORD count = 0;
            const BOOL ok = ReadFile(file, bytes, sizeof(bytes), &count, NULL);
            CloseHandle(file);
            if (!ok || count >= sizeof(bytes) || !Parse(std::string(bytes, count), current))
                return false;
            return true;
        }

        bool Save()
        {
            if (haveFile && saved.label == current.label && saved.colors == current.colors)
                return true;
            wchar_t suffix[24];
            swprintf_s(suffix, 24, L".%lu.tmp", GetCurrentProcessId());
            const std::wstring temp = path + suffix;
            const std::string data = Encode(current);
            HANDLE file = CreateFileW(temp.c_str(), GENERIC_WRITE, 0, NULL, CREATE_ALWAYS,
                FILE_ATTRIBUTE_NORMAL, NULL);
            if (file == INVALID_HANDLE_VALUE) return false;
            DWORD count = 0;
            const BOOL ok = WriteFile(file, data.c_str(), static_cast<DWORD>(data.size()), &count, NULL)
                && count == data.size() && FlushFileBuffers(file);
            if (!CloseHandle(file) || !ok || !MoveFileExW(temp.c_str(), path.c_str(),
                MOVEFILE_WRITE_THROUGH | (haveFile ? MOVEFILE_REPLACE_EXISTING : 0)))
            {
                DeleteFileW(temp.c_str());
                return false;
            }
            saved = current;
            haveFile = true;
            Report("SAVE");
            return true;
        }

        bool Load()
        {
            // Resolve this DLL for both local mods and Workshop installations.
            HMODULE module = NULL;
            if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                reinterpret_cast<LPCWSTR>(&current), &module)) return false;
            wchar_t location[MAX_PATH];
            const DWORD n = GetModuleFileNameW(module, location, MAX_PATH);
            if (!n || n >= MAX_PATH) return false;
            const std::wstring dll(location, n);
            const size_t slash = dll.find_last_of(L"\\/");
            if (slash == std::wstring::npos) return false;
            path = dll.substr(0, slash + 1) + L"ese_settings.json";
            if (path.size() + 20 >= MAX_PATH) return false;
            haveFile = false;
            bool missing = false;
            if (!ReadSettings(path, missing)) return false;
            if (!missing)
            {
                saved = current;
                haveFile = true;
                Report("LOAD");
                return true;
            }

            // Import only when no mod-local file exists. Never modify the old file.
            wchar_t root[MAX_PATH];
            const DWORD length = GetEnvironmentVariableW(L"LOCALAPPDATA", root, MAX_PATH);
            if (length >= MAX_PATH) return false;
            if (length)
            {
                const std::wstring legacy = std::wstring(root) + L"\\EquipmentStatExtension\\ese_settings.json";
                if (!ReadSettings(legacy, missing))
                {
                    WriteLog("[ESE] SETTINGS legacy file invalid or unreadable.");
                    return false;
                }
            }
            if (missing) current = Values();
            Report(missing ? "DEFAULT" : "IMPORT");
            if (!Save())
                WriteLog("[ESE] SETTINGS SAVE failed. Check mod folder permissions. Using session settings.");
            return true;
        }

        struct Text
        {
            const char* label;
            const char* colors;
            const char* labelHint;
            const char* colorHint;
        };
        const Text translations[] =
        {
            { "Show (ESE) Label", "Use ESE Text Colors", "Show (ESE) on equipment modifiers in item and stat tooltips.", "Use ESE text colors. Uncheck to use the current game UI colors." },
            { "(ESE)\xE3\x82\x92\xE8\xA1\xA8\xE7\xA4\xBA\xE3\x81\x99\xE3\x82\x8B", "ESE\xE7\x8B\xAC\xE8\x87\xAA\xE3\x81\xAE\xE6\x96\x87\xE5\xAD\x97\xE8\x89\xB2\xE3\x82\x92\xE4\xBD\xBF\xE7\x94\xA8\xE3\x81\x99\xE3\x82\x8B", "\xE8\xA3\x85\xE5\x82\x99\xE3\x81\xA8\xE8\x83\xBD\xE5\x8A\x9B\xE5\x80\xA4\xE3\x81\xAE\xE3\x83\x84\xE3\x83\xBC\xE3\x83\xAB\xE3\x83\x81\xE3\x83\x83\xE3\x83\x97\xE3\x81\xA7\xE3\x80\x81\xE8\xA3\x85\xE5\x82\x99\xE8\xA3\x9C\xE6\xAD\xA3\xE3\x81\xAE\xE9\xA0\x85\xE7\x9B\xAE\xE5\x90\x8D\xE3\x81\xAB (ESE) \xE3\x82\x92\xE8\xA1\xA8\xE7\xA4\xBA\xE3\x81\x97\xE3\x81\xBE\xE3\x81\x99\xE3\x80\x82", "ESE\xE7\x8B\xAC\xE8\x87\xAA\xE3\x81\xAE\xE6\x96\x87\xE5\xAD\x97\xE8\x89\xB2\xE3\x82\x92\xE4\xBD\xBF\xE7\x94\xA8\xE3\x81\x97\xE3\x81\xBE\xE3\x81\x99\xE3\x80\x82\xE3\x83\x81\xE3\x82\xA7\xE3\x83\x83\xE3\x82\xAF\xE3\x82\x92\xE5\xA4\x96\xE3\x81\x99\xE3\x81\xA8\xE7\x8F\xBE\xE5\x9C\xA8\xE3\x81\xAE\xE3\x82\xB2\xE3\x83\xBC\xE3\x83\xA0UI\xE3\x81\xAE\xE9\x85\x8D\xE8\x89\xB2\xE3\x81\xAB\xE5\x90\x88\xE3\x82\x8F\xE3\x81\x9B\xE3\x81\xBE\xE3\x81\x99\xE3\x80\x82" },
            { "\xE6\x98\xBE\xE7\xA4\xBA (ESE) \xE6\xA0\x87\xE8\xAE\xB0", "\xE4\xBD\xBF\xE7\x94\xA8 ESE \xE4\xB8\x93\xE7\x94\xA8\xE6\x96\x87\xE5\xAD\x97\xE9\xA2\x9C\xE8\x89\xB2", "\xE5\x9C\xA8\xE7\x89\xA9\xE5\x93\x81\xE5\x92\x8C\xE5\xB1\x9E\xE6\x80\xA7\xE6\x8F\x90\xE7\xA4\xBA\xE7\x9A\x84\xE8\xA3\x85\xE5\xA4\x87\xE4\xBF\xAE\xE6\xAD\xA3\xE9\xA1\xB9\xE5\x90\x8E\xE6\x98\xBE\xE7\xA4\xBA (ESE)\xE3\x80\x82", "\xE4\xBD\xBF\xE7\x94\xA8 ESE \xE4\xB8\x93\xE7\x94\xA8\xE6\x96\x87\xE5\xAD\x97\xE9\xA2\x9C\xE8\x89\xB2\xE3\x80\x82\xE5\x8F\x96\xE6\xB6\x88\xE5\x8B\xBE\xE9\x80\x89\xE5\x90\x8E\xE4\xBD\xBF\xE7\x94\xA8\xE5\xBD\x93\xE5\x89\x8D\xE6\xB8\xB8\xE6\x88\x8F\xE7\x95\x8C\xE9\x9D\xA2\xE7\x9A\x84\xE9\x85\x8D\xE8\x89\xB2\xE3\x80\x82" },
            { "(ESE) anzeigen", "ESE-Textfarben verwenden", "(ESE) bei Ausr\xC3\xBCstungsmodifikatoren in Gegenstands- und Werte-Tooltips anzeigen.", "ESE-Textfarben verwenden. Deaktivieren, um die Farben der Spieloberfl\xC3\xA4\x63he zu verwenden." },
            { "Afficher la mention (ESE)", "Utiliser les couleurs de texte ESE", "Afficher (ESE) pour les modificateurs d\xE2\x80\x99\xC3\xA9quipement dans les infobulles des objets et des statistiques.", "Utiliser les couleurs de texte ESE. D\xC3\xA9\x63ochez pour utiliser les couleurs de l\xE2\x80\x99interface du jeu." },
            { "\xD0\x9F\xD0\xBE\xD0\xBA\xD0\xB0\xD0\xB7\xD1\x8B\xD0\xB2\xD0\xB0\xD1\x82\xD1\x8C \xD0\xBC\xD0\xB5\xD1\x82\xD0\xBA\xD1\x83 (ESE)", "\xD0\x98\xD1\x81\xD0\xBF\xD0\xBE\xD0\xBB\xD1\x8C\xD0\xB7\xD0\xBE\xD0\xB2\xD0\xB0\xD1\x82\xD1\x8C \xD1\x86\xD0\xB2\xD0\xB5\xD1\x82\xD0\xB0 \xD1\x82\xD0\xB5\xD0\xBA\xD1\x81\xD1\x82\xD0\xB0 ESE", "\xD0\x9F\xD0\xBE\xD0\xBA\xD0\xB0\xD0\xB7\xD1\x8B\xD0\xB2\xD0\xB0\xD1\x82\xD1\x8C (ESE) \xD0\xB4\xD0\xBB\xD1\x8F \xD0\xBC\xD0\xBE\xD0\xB4\xD0\xB8\xD1\x84\xD0\xB8\xD0\xBA\xD0\xB0\xD1\x82\xD0\xBE\xD1\x80\xD0\xBE\xD0\xB2 \xD1\x8D\xD0\xBA\xD0\xB8\xD0\xBF\xD0\xB8\xD1\x80\xD0\xBE\xD0\xB2\xD0\xBA\xD0\xB8 \xD0\xB2 \xD0\xBF\xD0\xBE\xD0\xB4\xD1\x81\xD0\xBA\xD0\xB0\xD0\xB7\xD0\xBA\xD0\xB0\xD1\x85 \xD0\xBF\xD1\x80\xD0\xB5\xD0\xB4\xD0\xBC\xD0\xB5\xD1\x82\xD0\xBE\xD0\xB2 \xD0\xB8 \xD1\x85\xD0\xB0\xD1\x80\xD0\xB0\xD0\xBA\xD1\x82\xD0\xB5\xD1\x80\xD0\xB8\xD1\x81\xD1\x82\xD0\xB8\xD0\xBA.", "\xD0\x98\xD1\x81\xD0\xBF\xD0\xBE\xD0\xBB\xD1\x8C\xD0\xB7\xD0\xBE\xD0\xB2\xD0\xB0\xD1\x82\xD1\x8C \xD1\x86\xD0\xB2\xD0\xB5\xD1\x82\xD0\xB0 \xD1\x82\xD0\xB5\xD0\xBA\xD1\x81\xD1\x82\xD0\xB0 ESE. \xD0\xA1\xD0\xBD\xD0\xB8\xD0\xBC\xD0\xB8\xD1\x82\xD0\xB5 \xD1\x84\xD0\xBB\xD0\xB0\xD0\xB6\xD0\xBE\xD0\xBA, \xD1\x87\xD1\x82\xD0\xBE\xD0\xB1\xD1\x8B \xD0\xB8\xD1\x81\xD0\xBF\xD0\xBE\xD0\xBB\xD1\x8C\xD0\xB7\xD0\xBE\xD0\xB2\xD0\xB0\xD1\x82\xD1\x8C \xD1\x86\xD0\xB2\xD0\xB5\xD1\x82\xD0\xB0 \xD0\xB8\xD0\xBD\xD1\x82\xD0\xB5\xD1\x80\xD1\x84\xD0\xB5\xD0\xB9\xD1\x81\xD0\xB0 \xD0\xB8\xD0\xB3\xD1\x80\xD1\x8B." },
            { "Mostrar a indica\xC3\xA7\xC3\xA3o (ESE)", "Usar as cores de texto do ESE", "Mostrar (ESE) nos modificadores de equipamento nas dicas de itens e atributos.", "Usar as cores de texto do ESE. Desmarque para usar as cores da interface do jogo." },
            { "Mostrar la etiqueta (ESE)", "Usar los colores de texto de ESE", "Mostrar (ESE) en los modificadores de equipo de las descripciones de objetos y atributos.", "Usar los colores de texto de ESE. Desmarca la opci\xC3\xB3n para usar los colores de la interfaz del juego." },
            { "(ESE) \xED\x91\x9C\xEC\x8B\x9C", "ESE \xEC\xA0\x84\xEC\x9A\xA9 \xEA\xB8\x80\xEC\x9E\x90\xEC\x83\x89 \xEC\x82\xAC\xEC\x9A\xA9", "\xEC\x95\x84\xEC\x9D\xB4\xED\x85\x9C\xEA\xB3\xBC \xEB\x8A\xA5\xEB\xA0\xA5\xEC\xB9\x98 \xEC\x84\xA4\xEB\xAA\x85\xEC\x97\x90\xEC\x84\x9C \xEC\x9E\xA5\xEB\xB9\x84 \xEB\xB3\xB4\xEC\xA0\x95 \xED\x95\xAD\xEB\xAA\xA9\xEC\x97\x90 (ESE)\xEB\xA5\xBC \xED\x91\x9C\xEC\x8B\x9C\xED\x95\xA9\xEB\x8B\x88\xEB\x8B\xA4.", "ESE \xEC\xA0\x84\xEC\x9A\xA9 \xEA\xB8\x80\xEC\x9E\x90\xEC\x83\x89\xEC\x9D\x84 \xEC\x82\xAC\xEC\x9A\xA9\xED\x95\xA9\xEB\x8B\x88\xEB\x8B\xA4. \xED\x95\xB4\xEC\xA0\x9C\xED\x95\x98\xEB\xA9\xB4 \xED\x98\x84\xEC\x9E\xAC \xEA\xB2\x8C\xEC\x9E\x84 UI\xEC\x9D\x98 \xEC\x83\x89\xEC\x83\x81\xEC\x9D\x84 \xEC\x82\xAC\xEC\x9A\xA9\xED\x95\xA9\xEB\x8B\x88\xEB\x8B\xA4." }
        };

        bool AddTab(OptionsWindow* win)
        {
            if (!win || !win->tabs || !gui) return false;
            MyGUI::TabControl* tabs = win->tabs;
            const MyGUI::UString title("ESE");
            if (tabs->findItemWith(title)) return tabReady;
            const size_t count = tabs->getItemCount();
            int category = 48;
            for (size_t i = 0; i < count; ++i)
            {
                DatapanelGUI** item = tabs->getItemDataAt<DatapanelGUI*>(i, false);
                if (item && *item && (*item)->currentCategory >= category)
                {
                    if ((*item)->currentCategory == INT_MAX) return false;
                    category = (*item)->currentCategory + 1;
                }
            }
            const Text& text = translations[GetTooltipLanguage()];
            MyGUI::TabItem* tab = tabs->insertItemAt(count < 5 ? count : 5, title);
            if (!tab) return false;
            try
            {
                DatapanelGUI* panel = gui->createDatapanel("ese_options", tab, true);
                if (panel)
                {
                    panel->changeCategory(category);
                    panel->setLineSpacing(25.0f);
                    DataPanelLine* a = panel->setLineCheckbox(text.label, &current.label, category);
                    DataPanelLine* b = panel->setLineCheckbox(text.colors, &current.colors, category);
                    if (a && b)
                    {
                        if (win->tooltip)
                        {
                            a->setToolTip(text.labelHint, win->tooltip);
                            b->setToolTip(text.colorHint, win->tooltip);
                        }
                        tab->setVisible(false);
                        tabs->setItemData(tab, panel);
                        return true;
                    }
                }
            }
            catch (...) { WriteLog("[ESE] SETTINGS panel initialization failed."); }
            tabs->removeItem(tab);
            return false;
        }

        void Create(OptionsWindow* win)
        {
            originalCreate(win);
            try { tabReady = AddTab(win); }
            catch (...) { tabReady = false; }
            WriteLog(tabReady ? "[ESE] SETTINGS TAB ready." : "[ESE] SETTINGS TAB unavailable.");
        }

        void SaveOptions(OptionsWindow* win)
        {
            originalSave(win);
            if (!tabReady || !writable) return;
            try { if (Save()) return; } catch (...) {}
            WriteLog("[ESE] SETTINGS SAVE failed. Check mod folder permissions. Using session settings.");
        }

        void Install()
        {
            try
            {
                writable = Load();
                if (!writable)
                {
                    WriteLog("[ESE] SETTINGS LOAD failed. File preserved. Settings tab disabled.");
                    return;
                }
                if (InstallHook("ESE OptionsWindow saveOptions", KenshiLib::GetRealAddress(&OptionsWindow::saveOptions),
                    reinterpret_cast<void*>(&SaveOptions), &originalSave))
                    InstallHook("ESE OptionsWindow create", KenshiLib::GetRealAddress(&OptionsWindow::create),
                        reinterpret_cast<void*>(&Create), &originalCreate);
            }
            catch (...) { WriteLog("[ESE] SETTINGS installation failed."); }
        }
    }
}

__declspec(dllexport) void startPlugin()
{
    InstallFencingDiagnostics();
    WriteLog("[ESE] EquipmentStatExtension v0.0.152-TabVisibility");
    EsePalette::Init();
    EseOptions::Install();
    char crossbowTraceSetting[2] = { 0, 0 };
    crossbowTraceEnabled = GetEnvironmentVariableA("ESE_CROSSBOW_TRACE",
        crossbowTraceSetting, sizeof(crossbowTraceSetting)) == 1 && crossbowTraceSetting[0] == '1';
    WriteLog(crossbowTraceEnabled ? "[ESE] Crossbow armour penetration trace ENABLED." :
        "[ESE] Crossbow armour penetration trace DISABLED.");
    darkUiFromConfig = ReadDarkUiFromConfig();
    InstallComaThresholdDiagnostics();
    InstallKOTimerDiagnostics();
    InstallThieveryRollLog();
    InstallAssassinationRollLog();
    InstallAssassinationBonusInput();
    InstallPerceptionSpreadLog();
    InstallCrossbowReloadLog();
    InstallFriendlyFireShotLog();
    InstallEngineeringSpeedInput();
    WriteLog("[ESE] FCS equipment modifiers. Player and NPC equipment.");

    int installed = 0;

    if (InstallHook(
        "CharStats destructor",
        KenshiLib::GetRealAddress(&CharStats::_DESTRUCTOR),
        reinterpret_cast<void*>(&StatsDestructor_Hook),
        &StatsDestructor_Original))
    {
        ++installed;
    }

    if (InstallHook(
        "recalculateTotalEquipmentSkillBonus",
        KenshiLib::GetRealAddress(
            &Character::recalculateTotalEquipmentSkillBonus),
        reinterpret_cast<void*>(&Recalculate_Hook),
        &Recalculate_Original))
    {
        ++installed;
    }

    if (InstallHook(
        "setWeapon",
        KenshiLib::GetRealAddress(&CharStats::setWeapon),
        reinterpret_cast<void*>(&SetWeapon_Hook),
        &SetWeapon_Original))
    {
        ++installed;
    }

    if (InstallHook(
        "strengthActual",
        KenshiLib::GetRealAddress(&CharStats::strengthActual),
        reinterpret_cast<void*>(&Strength_Hook),
        &Strength_Original))
    {
        ++installed;
        InstallStrengthCarryProbes();
    }

    if (InstallHook(
        "getStealthSkill01",
        KenshiLib::GetRealAddress(&CharStats::getStealthSkill01),
        reinterpret_cast<void*>(&Stealth_Hook),
        &Stealth_Original))
    {
        ++installed;
    }

    char message[128];

    sprintf_s(
        message,
        sizeof(message),
        "[ESE] Hook initialization completed: %d/5",
        installed
    );

    WriteLog(message);

    if (installed == 5)
    {
        InterlockedExchange(&enabled, 1);
        WriteLog("[ESE] Equipment modifiers ENABLED.");
        nativeBurningTotal = InstallBurningOrGasProtectionTotal<true>();
        nativeGasTotal = InstallBurningOrGasProtectionTotal<false>();
        if (InstallHook("Weather protection getter",
            KenshiLib::GetRealAddress(&CharStats::getWeatherProtection),
            reinterpret_cast<void*>(&WeatherProtection_Hook), &WeatherProtection_Original))
        {
            InstallHook("Weather update diagnostics",
                KenshiLib::GetRealAddress(&Character::_NV_weatherUpdate),
                reinterpret_cast<void*>(&WeatherUpdate_Hook), &WeatherUpdate_Original);
            InstallHook("Weather medical display",
                KenshiLib::GetRealAddress(&MedicalSystem::getMedicalGUIData),
                reinterpret_cast<void*>(&WeatherMedicalGui_Hook), &WeatherMedicalGui_Original);
            InstallHook("Weather armour getter diagnostics",
                KenshiLib::GetRealAddress(&Armour::getWeatherProtection_simple),
                reinterpret_cast<void*>(&ArmourWeatherProtection_Hook), &ArmourWeatherProtection_Original);
            InstallHook("Weather burning exposure",
                KenshiLib::GetRealAddress(&MedicalSystem::gettingBurnt),
                reinterpret_cast<void*>(&WeatherBurning_Hook), &WeatherBurning_Original);
            InstallHook("Weather duststorm exposure",
                KenshiLib::GetRealAddress(&MedicalSystem::gettingWindyface),
                reinterpret_cast<void*>(&WeatherDuststorm_Hook), &WeatherDuststorm_Original);
            InstallHook("Weather gas exposure",
                KenshiLib::GetRealAddress(&MedicalSystem::gettingGassed),
                reinterpret_cast<void*>(&WeatherGas_Hook), &WeatherGas_Original);
        }
        if (InstallAcidRainProtectionTotal())
            InstallHook("Weather acid rain exposure",
                KenshiLib::GetRealAddress(&MedicalSystem::gettingAcidRain),
                reinterpret_cast<void*>(&WeatherAcidRain_Hook), &WeatherAcidRain_Original);
        if (InstallHook("Hunger rate",
            KenshiLib::GetRealAddress(&CharStats::calculateHungerMult),
            reinterpret_cast<void*>(&HungerRate_Hook), &HungerRate_Original))
        {
            InterlockedExchange(&hungerRateEnabled, 1);
            WriteLog(InstallHungerGaugeRecovery()
                ? "[ESE] Hunger gauge recovery hook installed successfully."
                : "[ESE] Hunger gauge recovery hook unavailable.");
        }

        InstallBloodHealRate();

        if (InstallHook("Indoor combat speed",
            KenshiLib::GetRealAddress(&Character::_NV_notifyIndoors),
            reinterpret_cast<void*>(&NotifyIndoors_Hook), &NotifyIndoors_Original))
        {
            InterlockedExchange(&indoorCombatSpeedEnabled, 1);
            InstallHook("Indoor combat speed exit update",
                KenshiLib::GetRealAddress(&Character::_NV_update),
                reinterpret_cast<void*>(&IndoorCharacterUpdate_Hook), &IndoorCharacterUpdate_Original);
        }
        InstallTooltipHooks();
        InstallStatTooltipHooks();
        InstallAccessoryHooks();
        InstallProstheticsHooks();
        InstallAssassinationHooks();
        InstallLabouringProductionHooks();
        InstallCraftProgressHooks();
        InstallFarmingHarvestHooks();
        InstallEngineeringProgressHook();
        InstallArmourCriticalHooks();
        InstallArmourRollHook();
        InstallResearchProgressHook();
        InstallDoctoringDirectHook();
        InstallHook("Medic first aid probe",
            KenshiLib::GetRealAddress(&MedicalSystem::applyFirstAid),
            reinterpret_cast<void*>(&FirstAidProbe_Hook), &FirstAidProbe_Original);
        InstallLockpickDiagnosticHooks();
        InstallMovementHooks();
        InstallAthleticsDisplayHooks();
        InstallToughnessHooks();
        InstallWoundRateUpdateDiagnostic();
        InstallStrengthWeaponSpeed();
        InstallToughnessDisplayHooks();
        InstallAthleticsFixedHudHook();
        InstallMeleeHudHooks();
        InstallDodgeChanceHook();
        InstallDecisionAndWorkProbes();
        // Install before detouring addWound so the exact native code can be validated.
        crossbowHarpoonReady = InstallCrossbowHarpoonTotal();
        InstallCriticalTrace();
        InstallAttackOutcomeHook();
        InstallMartialArtsHook();
        InstallHook(
            "Dexterity actual",
            KenshiLib::GetRealAddress(&CharStats::dexterityActual),
            reinterpret_cast<void*>(&Dexterity_Hook),
            &Dexterity_Original);
        InstallDexterityCombatInputs();
        InstallHook(
            "Dodge with bonuses",
            KenshiLib::GetRealAddress(&CharStats::getDodge),
            reinterpret_cast<void*>(&Dodge_Hook),
            &Dodge_Original);
        InstallHook(
            "Melee attack",
            KenshiLib::GetRealAddress(&CharStats::getMeleeAttack),
            reinterpret_cast<void*>(&MeleeAttack_Hook),
            &MeleeAttack_Original);
        InstallHook(
            "Melee defence",
            KenshiLib::GetRealAddress(&CharStats::getMeleeDefence),
            reinterpret_cast<void*>(&MeleeDefence_Hook),
            &MeleeDefence_Original);
    }
    else
    {
        WriteLog("[ESE] Equipment modifiers DISABLED due to hook failure.");
    }
}








