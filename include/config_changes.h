#ifndef GUARD_CONFIG_CHANGES_H
#define GUARD_CONFIG_CHANGES_H

#include "constants/config_changes.h"
#include "config/battle.h"
#include "config/pokerus.h"
#include "config/ai.h"
#if CUSTOM_BALANCE
#include "custom/balance.h"
#endif

#define UNPACK_CONFIG_STRUCT(_name, _field, _typeMaxValue, ...) INVOKE_WITH_(UNPACK_CONFIG_STRUCT_, _field, UNPACK_B(_typeMaxValue));
#define UNPACK_CONFIG_STRUCT_(_field, _type, ...) _type FIRST(__VA_OPT__(_field:BIT_SIZE(FIRST(__VA_ARGS__)),) _field)

struct ConfigChanges
{
    BATTLE_CONFIG_DEFINITIONS(UNPACK_CONFIG_STRUCT)
    POKEMON_CONFIG_DEFINITIONS(UNPACK_CONFIG_STRUCT)
    AI_CONFIG_DEFINITIONS(UNPACK_CONFIG_STRUCT)
    // Expands to:
    // u32 critChance:4;
    // u32 critMultiplier:4;
    // ...
};

#if TESTING
extern struct ConfigChanges *gConfigChangesTestOverride;
#define GET_CONFIG_VALUE(_field, _default) (gConfigChangesTestOverride == NULL ? (_default) : gConfigChangesTestOverride->_field)
#if CUSTOM_BALANCE
extern u32 gConfigChangesTestExplicitChampionsMask;
#define GET_BATTLE_CONFIG_VALUE(_tag, _field, _default) \
    (CUSTOM_BALANCE_IS_CHAMPIONS_RULE_TAG(_tag) \
        ? ((gConfigChangesTestOverride != NULL && (gConfigChangesTestExplicitChampionsMask & (1u << CUSTOM_BALANCE_CHAMPIONS_RULE_BIT(_tag))) != 0u) \
            ? gConfigChangesTestOverride->_field \
            : ((CUSTOM_BALANCE_CHAMPIONS_MAYBE_ON() && CustomBalance_IsChampionsModeActiveFast()) \
                ? GEN_CHAMPIONS \
                : ((_tag) == CONFIG_B_FAINTING_KEEPS_FORM ? GEN_9 : GET_CONFIG_VALUE(_field, _default)))) \
        : GET_CONFIG_VALUE(_field, _default))
#else
#define GET_BATTLE_CONFIG_VALUE(_tag, _field, _default) GET_CONFIG_VALUE(_field, _default)
#endif
#else
#define GET_CONFIG_VALUE(_field, _default) (_default)
#if CUSTOM_BALANCE
#define GET_BATTLE_CONFIG_VALUE(_tag, _field, _default) \
    (CUSTOM_BALANCE_IS_CHAMPIONS_RULE_TAG(_tag) \
        ? ((CUSTOM_BALANCE_CHAMPIONS_MAYBE_ON() && CustomBalance_IsChampionsModeActiveFast()) \
            ? GEN_CHAMPIONS \
            : ((_tag) == CONFIG_B_FAINTING_KEEPS_FORM ? GEN_9 : (_default))) \
        : (_default))
#else
#define GET_BATTLE_CONFIG_VALUE(_tag, _field, _default) (_default)
#endif
#endif

#define UNPACK_BATTLE_CONFIG_GETTER(_name, _field, ...) static inline u32 GetConfig_##_name(void) { return GET_BATTLE_CONFIG_VALUE(CONFIG_##_name, _field, _name); }
#define UNPACK_POKEMON_CONFIG_GETTER(_name, _field, ...) static inline u32 GetConfig_##_name(void) { return GET_CONFIG_VALUE(_field, P_##_name); }

BATTLE_CONFIG_DEFINITIONS(UNPACK_BATTLE_CONFIG_GETTER)
POKEMON_CONFIG_DEFINITIONS(UNPACK_POKEMON_CONFIG_GETTER)
AI_CONFIG_DEFINITIONS(UNPACK_BATTLE_CONFIG_GETTER)

#undef UNPACK_BATTLE_CONFIG_GETTER
#undef UNPACK_POKEMON_CONFIG_GETTER
#undef GET_BATTLE_CONFIG_VALUE
#undef GET_CONFIG_VALUE

#define GetConfig(name) GetConfig_##name()

ARM_FUNC u32 GetConfigInternal(enum ConfigTag configTag);
void SetConfig(enum ConfigTag configTag, u32 value);

#if TESTING
void TestInitConfigData(void);
void TestFreeConfigData(void);
#endif

#endif // GUARD_CONFIG_CHANGES_H
