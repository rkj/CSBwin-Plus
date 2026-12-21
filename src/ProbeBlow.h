#ifndef CSB_PROBE_BLOW_H
#define CSB_PROBE_BLOW_H
// One party melee blow as DeterminePhysicalAttackDamage sees it. Filled
// only by the separate combat probe build (CSB_COMBAT_PROBE). Every value
// is copied from the engine before or after the attack code runs. Nothing
// here draws from the game's random number generator.
#include <cstdint>
#include <sstream>
#include <string>

struct ProbeBlowRecord
{
  // Before the first draw of DeterminePhysicalAttackDamage.
  int tick = 0, hero = 0, attack = 0, skill = 0, hitChance = 0, damageFactor = 0;
  int vorpalOrDisrupt = 0, group = -1, monsterType = -1, member = -1, levelDifficulty = 0;
  int attackingBonus = 0;
  uint32_t seed = 0, calls = 0;
  int hpBefore[4] = {-1, -1, -1, -1};
  // MonsterDescriptor as loaded by the native reader.
  int monsterDexterity = 0, monsterDefense = 0, nonMaterial = 0, invincible = 0;
  int experienceFactor = 0;
  // The acting champion and the object in the weapon hand.
  int heroHp = 0, strength = 0, dexterity = 0, luck = 0, luckMin = 0, luckMax = 0;
  int load = 0, maxLoad = 0, sleeping = 0, stamina = 0, maxStamina = 0, wounds = 0;
  int handObject = -1, handWeapon = -1, handWeight = 0, weaponDamage = 0, weaponClass = 0;
  int diamondEdge = 0, executioner = 0, vorpalBlade = 0;
  int masterySkill = 0, mastery4 = 0, mastery10 = 0, mastery11 = 0;
  // After the attack filter, before stamina, experience and DamageMonster.
  int resolved = 0;
  uint32_t seedResolved = 0, callsResolved = 0;
  int damage = 0, staminaAdjust = 0, skillAdjust = 0, luckAfter = 0;
  // After DamageMonster.
  int applied = 0, died = -1;
  uint32_t callsApplied = 0;
  int hpAfter[4] = {-1, -1, -1, -1};
};

inline std::string ProbeBlowJson(const ProbeBlowRecord &b)
{
  std::ostringstream s;
  auto list = [&s](const int (&v)[4]) {
    s << '[';
    bool comma = false;
    for (int x : v)
    {
      if (x < 0) continue;
      if (comma) s << ',';
      comma = true;
      s << x;
    }
    s << ']';
  };
  s << R"({"tick":)" << b.tick << R"(,"hero":)" << b.hero << R"(,"attack":)" << b.attack
    << R"(,"skill":)" << b.skill << R"(,"hit_chance":)" << b.hitChance
    << R"(,"damage_factor":)" << b.damageFactor << R"(,"vorpal_or_disrupt":)" << b.vorpalOrDisrupt
    << R"(,"group":)" << b.group << R"(,"monster_type":)" << b.monsterType
    << R"(,"member":)" << b.member << R"(,"level_difficulty":)" << b.levelDifficulty
    << R"(,"attacking_bonus":)" << b.attackingBonus
    << R"(,"seed":)" << b.seed << R"(,"calls":)" << b.calls << R"(,"hp_before":)";
  list(b.hpBefore);
  s << R"(,"monster":{"dexterity":)" << b.monsterDexterity << R"(,"defense":)" << b.monsterDefense
    << R"(,"non_material":)" << b.nonMaterial << R"(,"invincible":)" << b.invincible
    << R"(,"experience_factor":)" << b.experienceFactor
    << R"(},"champion":{"hp":)" << b.heroHp << R"(,"strength":)" << b.strength
    << R"(,"dexterity":)" << b.dexterity << R"(,"luck":)" << b.luck
    << R"(,"luck_min":)" << b.luckMin << R"(,"luck_max":)" << b.luckMax
    << R"(,"load":)" << b.load << R"(,"max_load":)" << b.maxLoad
    << R"(,"sleeping":)" << b.sleeping << R"(,"stamina":)" << b.stamina
    << R"(,"max_stamina":)" << b.maxStamina << R"(,"wounds":)" << b.wounds
    << R"(,"hand_object":)" << b.handObject << R"(,"hand_weapon":)" << b.handWeapon
    << R"(,"hand_weight":)" << b.handWeight << R"(,"weapon_damage":)" << b.weaponDamage
    << R"(,"weapon_class":)" << b.weaponClass << R"(,"diamond_edge":)" << b.diamondEdge
    << R"(,"executioner":)" << b.executioner << R"(,"vorpal_blade":)" << b.vorpalBlade
    << R"(,"mastery_skill":)" << b.masterySkill << R"(,"mastery4":)" << b.mastery4
    << R"(,"mastery10":)" << b.mastery10 << R"(,"mastery11":)" << b.mastery11 << '}';
  if (b.resolved)
    s << R"(,"resolved":{"seed":)" << b.seedResolved << R"(,"calls":)" << b.callsResolved
      << R"(,"damage":)" << b.damage << R"(,"stamina_adjust":)" << b.staminaAdjust
      << R"(,"skill_adjust":)" << b.skillAdjust << R"(,"luck":)" << b.luckAfter << '}';
  else
    s << R"(,"resolved":null)";
  if (b.applied)
  {
    s << R"(,"applied":{"died":)" << b.died << R"(,"calls":)" << b.callsApplied << R"(,"hp_after":)";
    list(b.hpAfter);
    s << '}';
  }
  else
    s << R"(,"applied":null)";
  s << '}';
  return s.str();
}
#endif
