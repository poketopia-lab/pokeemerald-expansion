/*
 * Isolated Poketopia original ability definitions appended into
 * gAbilitiesInfo[ABILITIES_COUNT] when CUSTOM_ABILITIES is enabled.
 * Kept in src/data/custom/ so upstream src/data/abilities.h merges stay
 * confined to a 3-line include hook.
 *
 * Every .name fits Summary Screen (FONT_NORMAL <= 144 px) and Battle Ability
 * Pop-Up (FONT_SMALL_NARROWER <= 76 px); every .description fits Summary
 * Screen (FONT_NARROWER <= 146 px).
 */
    [ABILITY_CUSTOM_FROST_AURA] =
    {
        .name = _("Frost Aura"),
        .description = COMPOUND_STRING("Powers up Ice moves; prevents freeze."),
        .aiRating = 7,
        .breakable = FALSE,
    },

    [ABILITY_CUSTOM_TEMPEST_VEIL] =
    {
        .name = _("Tempest Veil"),
        .description = COMPOUND_STRING("Dodges Ground; halves Flying damage."),
        .aiRating = 8,
        .breakable = TRUE,
    },

    [ABILITY_CUSTOM_LUNAR_GUARD] =
    {
        .name = _("Lunar Guard"),
        .description = COMPOUND_STRING("Cuts Dark/Ghost hits; blocks crits."),
        .aiRating = 7,
        .breakable = TRUE,
    },

    [ABILITY_CUSTOM_CHRONO_STEP] =
    {
        .name = _("Chrono Step"),
        .description = COMPOUND_STRING("Boosts Speed 1.5x at half HP or less."),
        .aiRating = 7,
        .breakable = FALSE,
    },

    [ABILITY_CUSTOM_IRON_WILL] =
    {
        .name = _("Iron Will"),
        .description = COMPOUND_STRING("Blocks flinch/Intimidate; ups Steel."),
        .aiRating = 7,
        .breakable = TRUE,
    },

    [ABILITY_CUSTOM_SOLAR_BLOOM] =
    {
        .name = _("Solar Bloom"),
        .description = COMPOUND_STRING("Ups Grass/Fire and heals HP in sun."),
        .aiRating = 7,
        .breakable = FALSE,
    },

    [ABILITY_CUSTOM_ARCANE_LENS] =
    {
        .name = _("Arcane Lens"),
        .description = COMPOUND_STRING("Boosts accuracy and Sp. Atk."),
        .aiRating = 8,
        .breakable = FALSE,
    },

    [ABILITY_CUSTOM_VENOM_CLOAK] =
    {
        .name = _("Venom Cloak"),
        .description = COMPOUND_STRING("Absorbs Poison moves; resists poison."),
        .aiRating = 7,
        .breakable = TRUE,
    },

    [ABILITY_CUSTOM_MYSTIC_CHORUS] =
    {
        .name = _("Mystic Chorus"),
        .description = COMPOUND_STRING("Ups Sp. Atk/Def/Sp. Def per ally."),
        .aiRating = 8,
        .breakable = FALSE,
    },

    [ABILITY_CUSTOM_FAST_EATER] =
    {
        .name = _("Fast Eater"),
        .description = COMPOUND_STRING("Eats held Berry on entry or Recycle."),
        .aiRating = 7,
        .breakable = FALSE,
    },

    [ABILITY_CUSTOM_LAST_SPARK] =
    {
        .name = _("Last Spark"),
        .description = COMPOUND_STRING("Sturdy; 1.5x Electric at low HP."),
        .aiRating = 8,
        .breakable = TRUE,
    },
