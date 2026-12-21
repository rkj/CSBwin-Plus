#include "Probe.h"
#ifdef __linux__
#include "ProbeSocket.h"
#include <algorithm>
#include <array>
#include <sstream>
#include <vector>
#include "stdafx.h"
#include "ExportHtml.h"
#include "GameRules.h"
#include "UI.h"
#include "Dispatch.h"
#include "CSB.h"
#include "Data.h"

static int destination()
{
  static const int fd = ProbeSocket(std::getenv("CSB_PROBE_FD"));
  return fd;
}

// The ending advances outside the normal tick loop. Keep its milestones
// separate from snapshots and report the engine clock as it stands.
void ProbeEnding(ProbeEnd phase)
{
  if (destination() < 0) return;
  const bool exporting = ExportHtml_IsOn();
  ProbeSend(destination(), ProbeEndingMessage(phase, d.Time, exporting), exporting);
}

// Report damage deaths with the same group id as the live roster. An
// empty square alone cannot distinguish a kill from a monster moving.
static std::string deaths;

void ProbeMonsterDeath(int level, int id, int type, int x, int y)
{
  if (destination() < 0) return;
  std::ostringstream entry;
  if (!deaths.empty()) entry << ',';
  entry << R"({"level":)" << level << R"(,"id":)" << id << R"(,"type":)" << type
        << R"(,"x":)" << x << R"(,"y":)" << y << '}';
  deaths += entry.str();
}

#ifdef CSB_COMBAT_PROBE
#include "ProbeBlow.h"
extern ui32 numRandomCalls;

// Each blow is reported in the snapshot of the tick that resolved it, the
// same snapshot that first shows its damage. Values are copied, never
// recomputed with a helper that draws a random number.
static ProbeBlowRecord blow;
static bool blowOpen = false;
static std::string blows;

static void closeBlow()
{
  if (!blowOpen) return;
  if (!blows.empty()) blows += ',';
  blows += ProbeBlowJson(blow);
  blowOpen = false;
}

static void groupHp(int monster, int (&hp)[4])
{
  RN obj;
  obj.ConstructFromInteger(monster);
  DB4 *group = GetRecordAddressDB4(obj);
  for (int i=0; i<4; ++i) hp[i] = i <= group->numMonM1() ? (int)group->hitPoints6[i] : -1;
}

void ProbeBlowStart(int hero, int attack, int skill, int hitChance, int damageFactor,
                    bool vorpalOrDisrupt, int monster, int ordinal)
{
  if (destination() < 0) return;
  closeBlow();
  blow = ProbeBlowRecord();
  blowOpen = true;
  ProbeBlowRecord &b = blow;
  b.tick = (int)d.Time;
  b.hero = hero;
  b.attack = attack;
  b.skill = skill;
  b.hitChance = hitChance;
  b.damageFactor = damageFactor;
  b.vorpalOrDisrupt = vorpalOrDisrupt;
  b.seed = d.RandomNumber;
  b.calls = numRandomCalls;
  b.levelDifficulty = d.pCurLevelDesc->experienceMultiplier();
  RN obj;
  obj.ConstructFromInteger(monster);
  DB4 *group = GetRecordAddressDB4(obj);
  b.group = obj.idx();
  b.monsterType = group->monsterType();
  b.member = ordinal - 1;
  groupHp(monster, b.hpBefore);
  const MONSTERDESC &m = d.MonsterDescriptor[group->monsterType()];
  b.monsterDexterity = m.dexterity12;
  b.monsterDefense = m.defense08;
  b.nonMaterial = m.nonMaterial();
  b.invincible = m.invincible();
  b.experienceFactor = m.word16_8_11();
  if (GameRules_Current().vulnerableOnAttack && ordinal > 0 && group->groupIndex() < d.MaxITEM16)
    b.attackingBonus = d.Item16[group->groupIndex()].singleMonsterStatus[ordinal-1].TestAttacking();
  if (hero < 0 || hero >= d.NumCharacter) return;
  CHARDESC &c = d.hero[hero];
  b.heroHp = c.HP();
  b.strength = c.Attributes[Strength].Current();
  b.dexterity = c.Attributes[Dexterity].Current();
  b.luck = c.Attributes[Luck].Current();
  b.luckMin = c.Attributes[Luck].Minimum();
  b.luckMax = c.Attributes[Luck].Maximum();
  b.load = c.load;
  b.maxLoad = MaxLoad(&c);
  b.sleeping = d.PartySleeping != 0;
  b.stamina = c.Stamina();
  b.maxStamina = c.MaxStamina();
  b.wounds = c.ouches;
  RN hand = c.Possession(1);
  if (hand != RNnul)
  {
    b.handObject = GetBasicObjectType(hand);
    b.handWeight = GetObjectWeight(hand);
    OBJ_NAME_INDEX name = hand.NameIndex();
    b.diamondEdge = name == objNI_DiamondEdge;
    b.executioner = name == objNI_Executioner;
    b.vorpalBlade = name == objNI_VorpalBlade;
    if (hand.dbType() == dbWEAPON)
    {
      b.handWeapon = GetRecordAddressDB5(hand)->weaponType();
      const WEAPONDESC *w = TAG0099d2(hand);
      b.weaponDamage = w->damage;
      b.weaponClass = w->uByte1;
    }
  }
  b.masterySkill = DetermineMastery(hero, skill);
  b.mastery4 = DetermineMastery(hero, 4);
  b.mastery10 = DetermineMastery(hero, 10);
  b.mastery11 = DetermineMastery(hero, 11);
}

void ProbeBlowResolved(int damage, int staminaAdjust, int skillAdjust)
{
  if (!blowOpen) return;
  blow.resolved = 1;
  blow.seedResolved = d.RandomNumber;
  blow.callsResolved = numRandomCalls;
  blow.damage = damage;
  blow.staminaAdjust = staminaAdjust;
  blow.skillAdjust = skillAdjust;
  if (blow.hero >= 0 && blow.hero < d.NumCharacter)
    blow.luckAfter = d.hero[blow.hero].Attributes[Luck].Current();
}

void ProbeBlowApplied(int monster, int died)
{
  if (!blowOpen) return;
  blow.applied = 1;
  blow.died = died;
  blow.callsApplied = numRandomCalls;
  // DamageMonster compacts the list when a member dies and deletes the
  // record with its last member.
  if (died != ALL_MONSTERS_DIED) groupHp(monster, blow.hpAfter);
  closeBlow();
}
#endif

// The live click handler consumes the last position sampled on a VBL.
// The OS receiving a motion event alone does not confirm this happened.
void ProbePointer(int x, int y)
{
  static int lastX = -1, lastY = -1;
  if (destination() < 0 || (lastX == x && lastY == y)) return;
  std::ostringstream s;
  s << R"({"event":"pointer","xy":[)" << x << ',' << y << "]}";
  if (ProbeSend(destination(), s.str()))
  {
    lastX = x;
    lastY = y;
  }
}

void ProbeRecordingPrompt()
{
  if (destination() >= 0) ProbeSend(destination(), R"({"event":"record_prompt"})");
}

static void center(std::ostream &s, const btn &button)
{
  s << '[' << (button.xMin + button.xMax)/2 << ',' << (button.yMin + button.yMax)/2 << ']';
}

void ProbeMenu(int count)
{
  if (destination() < 0) return;
  std::ostringstream s;
  s << R"({"event":"menu","buttons":[)";
  for (int n=0; n<count; ++n)
  {
    if (n) s << ',';
    center(s, d.PrimaryButtonList[n]);
  }
  s << "]}";
  ProbeSend(destination(), s.str());
}

void ProbeEntrance()
{
  if (destination() < 0) return;
  std::ostringstream s;
  s << R"({"event":"entrance","enter":)";
  center(s, d.Buttons16932[0]);
  s << '}';
  ProbeSend(destination(), s.str());
}

static int torchFuel(RN item)
{
  if (item == RNnul || item == RNeof || item.dbType() != dbWEAPON) return 0;
  DB5 *weapon = GetRecordAddressDB5(item);
  return weapon->weaponType() == weapon_Torch ? weapon->charges() : 0;
}

// Mouse.cpp TouchWall only considers types 11, 16 and 17 when they are
// the last actuator on their side. Type 16 exchanges the item in hand.
static bool goldKeyhole(RN obj, DB3 *a, int x, int y)
{
  if (a->value() != objNI_GoldKey) return false;
  int type = a->actuatorType();
  if (type != 16 && a->normallyClosed()) return false;
  if (type == 3 || type == 4) return true;
  if (type != 11 && type != 16 && type != 17) return false;
  for (RN next=GetDBRecordLink(obj); next!=RNeof && next.dbType()<dbMONSTER; next=GetDBRecordLink(next))
    if (next.dbType() == dbACTUATOR && next.pos() == obj.pos()) return false;
  return type != 16 || FindFirstDrawableObject(x,y) != RNnul;
}

// Match HandleClickInViewport and TAG01a148. An earlier rectangle wins
// overlaps and a grounded monster can cover the far pickup position.
static bool pickupTarget(int i)
{
  const BUTTON_DEF &b = d.ViewportObjectButtons[i];
  if (!d.EmptyHanded || d.HandChar < 0 || b.x1 == 0xff) return false;
  RN item = d.rn10574[i];
  if (item == RNnul || item == RNeof) return false;
  for (int j=0; j<i; ++j)
    if (TestInRectangle((ui8 *)&d.ViewportObjectButtons[j], (b.x1+b.x2)/2, (b.y1+b.y2)/2)) return false;
  if (i < 2) return true;
  RN group = FindFirstMonster(d.partyX+d.DeltaX[d.partyFacing], d.partyY+d.DeltaY[d.partyFacing]);
  return group == RNeof || group.Levitating()
      || !OrdinalOfMonsterAtPosition(GetRecordAddressDB4(group), (d.partyFacing+i)&3);
}

// TT_LIGHT also drives Darkness. Only negative steps remove a positive
// light effect. Its remaining steps count down every four ticks after expiry.
static int lightTicks()
{
  int remaining = 0;
  for (int i=0; i<gameTimers.QueuedTimerCount(); ++i)
  {
    TIMER *timer = gameTimers.QueuedTimer(i);
    if (timer->Function() != TT_LIGHT || timer->timerWord6() >= 0) continue;
    int ticks = (int)timer->Time() - (int)d.Time + 4 * (-timer->timerWord6() - 1);
    if (ticks > remaining) remaining = ticks;
  }
  return remaining;
}

// Keep the queue read-only. A group can have several independent timers,
// including reactions to a hit or collision. SetMonsterTimerB stores the
// later A/B update as a delta from the queued one. Neither guarantees a hit.
static void monsterTimers(std::ostream &s)
{
  std::vector<std::array<int, 5>> timers;
  for (int i=0; i<gameTimers.QueuedTimerCount(); ++i)
  {
    TIMER *t = gameTimers.QueuedTimer(i);
    int fn = t->Function();
    if (t->Level() != d.partyLevel || fn < TT_FIRST_MONSTER_AI || fn > TT_LAST_MONSTER_AI)
      continue;
    timers.push_back({{t->timerUByte6(), t->timerUByte7(), fn, (int)t->Time() - (int)d.Time,
                       fn >= TT_MONSTER_Agroup ? t->timerUByte8() : 0}});
  }
  // Compare replay observations independently of the heap layout.
  std::sort(timers.begin(), timers.end());
  s << R"(,"monster_timers":[)";
  for (size_t i=0; i<timers.size(); ++i)
  {
    const auto &t = timers[i];
    if (i) s << ',';
    s << '[' << t[0] << ',' << t[1] << ',' << t[2] << ',' << t[3] << ',' << t[4] << ']';
  }
  s << ']';
}

// After the viewport, timers and movement delay have been updated. All
// coordinates are level-local. Click targets use the 320 x 200 game space.
void ProbeTick()
{
  if (destination() < 0) return;
  std::ostringstream s;
  const GameRules &r = GameRules_Current();
  s << R"({"event":"tick","tick":)" << d.Time
    << R"(,"x":)" << d.partyX << R"(,"y":)" << d.partyY
    << R"(,"facing":)" << d.partyFacing << R"(,"level":)" << d.partyLevel
    << R"(,"palette":)" << d.CurrentPalette
    << R"(,"ambient":)" << (d.pCurLevelDesc->experienceMultiplier() == 0)
    << R"(,"brightness":)" << d.Brightness
    << R"(,"light_ticks":)" << lightTicks()
    << R"(,"lo_ful_cost":[)" << (int)d.Byte19010[0] << ','
    << (((int)d.Byte19010[9] * d.Byte19016[0]) >> 3) << ']'
    << R"(,"cursor":)" << (d.EmptyHanded ? -1 : (int)GetBasicObjectType(d.objectInHand))
    << R"(,"hand_owner":)" << (int)d.HandChar
    << R"(,"fountain":)" << (int)d.FacingWaterFountain
    << R"(,"gold_key_type":)" << (int)objNI_GoldKey
    << R"(,"cursor_fuel":)" << (d.EmptyHanded ? 0 : torchFuel(d.objectInHand))
    << R"(,"full_light":)" << d.PaletteBrightness[0]
    << R"(,"torch_light":[)";
  for (int i=0; i<16; ++i) s << (i ? "," : "") << d.Word1074[i];
  s << R"(],"light_fades":[)";
  bool firstFade = true;
  for (int i=0; i<gameTimers.QueuedTimerCount(); ++i)
  {
    TIMER *t = gameTimers.QueuedTimer(i);
    if (t->Function() != TT_LIGHT || t->timerWord6() >= 0) continue;
    if (!firstFade) s << ',';
    firstFade = false;
    s << '[' << (int)t->Time() - (int)d.Time << ',' << -t->timerWord6() << ']';
  }
  s << ']';
  monsterTimers(s);
  s << R"(,"xp_multiplier":)" << (int)d.pCurLevelDesc->experienceMultiplier()
    << R"(,"move_delay":)" << d.partyMoveDisableTimer
    << R"(,"speed":)" << (int)gameSpeed << R"(,"sleeping":)" << (int)d.PartySleeping
    << R"(,"lost":)" << (int)d.GameIsLost << R"(,"candidate":)" << (int)d.PotentialCharacterOrdinal
    << R"(,"inventory":)" << (int)d.SelectedCharacterOrdinal << R"(,"caster":)" << (int)d.MagicCaster
    << R"(,"rules":{"launcher":)" << r.shotDamageFactor
    << R"(,"recharge":)" << r.viAltarRecharge << R"(,"drink":)" << r.fountainDrink
    << R"(,"shoot20":)" << r.shootExperience20 << R"(,"vulnerable":)" << r.vulnerableOnAttack
    << R"(},"resurrect":)";
  center(s, d.Buttons18372[0]);
  const BUTTON_DEF &b = d.ViewportObjectButtons[5];
  s << R"(,"wall":)";
  // Viewport.cpp invalidates only the first byte of each rectangle.
  if (b.x1 == 0xff) s << "null";
  else s << '[' << (b.x1+b.x2)/2 << ',' << 33+(b.y1+b.y2)/2 << ']';
  // A damage flash temporarily hides the weapon buttons even for ready heroes.
  s << R"(,"weapons_ready":)" << (d.Word20252 != 0);
  s << R"(,"attacker":)" << d.AttackingCharacterOrdinal << R"(,"attacks":[)";
  if (d.AttackingCharacterOrdinal)
    for (int i=0; i<d.Word20248 && i<3; ++i)
    {
      if (i) s << ',';
      s << (int)d.PossibleAttackTypes[i];
    }
  s << ']';
  // With the action panel open, report the acting champion's inputs to
  // physical damage. DetermineMastery includes temporary and item bonuses.
  const int actor = d.AttackingCharacterOrdinal - 1;
  if (actor >= 0 && actor < d.NumCharacter)
  {
    CHARDESC &c = d.hero[actor];
    RN hand = c.Possession(1);
    int weapon = hand == RNnul ? -1 : -2; // bare hand or a non-weapon
    if (hand != RNnul && hand.dbType() == dbWEAPON)
      weapon = (int)GetRecordAddressDB5(hand)->weaponType();
    // DetermineAttackOrdinal would consume RNG for a secondary direction.
    // For an adjacent square the primary direction is always back at us.
    int x = d.partyX + d.DeltaX[c.facing], y = d.partyY + d.DeltaY[c.facing];
    int target = -1, ordinal = 0;
    if (x >= 0 && y >= 0 && x < d.width && y < d.height)
    {
      RN group = FindFirstMonster(x, y);
      if (group != RNeof)
      {
        target = group.idx();
        int from = (c.facing + 2) & 3;
        int row = 2*from + (((c.charPosition + !(from & 1))/2) & 1);
        for (int k=0; k<4 && !ordinal; ++k)
          ordinal = OrdinalOfMonsterAtPosition(GetRecordAddressDB4(group), d.Byte586[row][k]);
      }
    }
    s << R"(,"melee":{"weapon_type":)" << weapon
      << R"(,"target":)" << target << R"(,"ordinal":)" << ordinal
      << R"(,"strength":)" << (int)c.Attributes[Strength].Current()
      << R"(,"dexterity":)" << (int)c.Attributes[Dexterity].Current()
      << R"(,"luck":)" << (int)c.Attributes[Luck].Current()
      << R"(,"luck_min":)" << (int)c.Attributes[Luck].Minimum()
      << R"(,"luck_max":)" << (int)c.Attributes[Luck].Maximum()
      << R"(,"wounds":)" << c.ouches
      << R"(,"elven_boots":)" << (c.Possession(5).NameIndex() == objNI_ElvenBoots)
      << R"(,"mastery":[)";
    for (int skill=0; skill<20; ++skill)
      s << (skill ? "," : "") << DetermineMastery(actor, skill);
    s << "]}";
  }
  s << R"(,"deaths":[)" << deaths << ']';
  deaths.clear();
#ifdef CSB_COMBAT_PROBE
  closeBlow();
  s << R"(,"blows":[)" << blows << ']';
  blows.clear();
#endif
  s << R"(,"party":[)";
  for (int i=0; i<d.NumCharacter; ++i)
  {
    CHARDESC &c = d.hero[i];
    if (i) s << ',';
    s << R"({"name":")";
    for (unsigned char ch : c.name)
    {
      if (!ch) break;
      if (ch == '"' || ch == '\\') s << '\\';
      s << (char)(ch >= 32 && ch < 127 ? ch : '?');
    }
    s << R"(","hp":)" << c.HP() << R"(,"max_hp":)" << c.MaxHP()
      << R"(,"max_stamina":)" << c.MaxStamina()
      << R"(,"stamina":)" << c.Stamina() << R"(,"mana":)" << c.Mana()
      << R"(,"max_mana":)" << c.MaxMana()
      << R"(,"xp":[)" << c.skills92[0].experience << ',' << c.skills92[1].experience
      << ',' << c.skills92[2].experience << ',' << c.skills92[3].experience << ']'
      << R"(,"load":)" << c.load << R"(,"food":)" << c.food << R"(,"water":)" << c.water
      << R"(,"offhand":)" << (c.Possession(0) == RNnul ? -1 : (int)GetBasicObjectType(c.Possession(0)))
      << R"(,"offhand_target":[)" << d.IconDisplay[2*i].pixelX + 8 << ',' << d.IconDisplay[2*i].pixelY + 8 << ']'
      << R"(,"fuel":[)" << torchFuel(c.Possession(0)) << ',' << torchFuel(c.Possession(1)) << ']'
      << R"(,"runes":[)";
    for (int j=0; j<4 && c.incantation[j]; ++j)
    {
      if (j) s << ',';
      s << c.incantation[j] - 95 - j*6;
    }
    s << R"(],"pack":[)";
    for (int j=13; j<30; ++j)
    {
      if (j != 13) s << ',';
      RN item = c.Possession(j);
      s << (item == RNnul ? -1 : (int)GetBasicObjectType(item));
    }
    s << ']' << R"(,"weapon":)" << (c.Possession(1) == RNnul ? -1 : (int)GetBasicObjectType(c.Possession(1)))
      << R"(,"position":)" << (int)c.charPosition
      << R"(,"disabled":)" << ((c.charFlags & CHARFLAG_attackDisable) != 0)
      << R"(,"busy":)" << (c.busyTimer >= 0) << '}';
  }
  // RepackChest clears objOpenChest but leaves the panel code and slots behind.
  const bool chestOpen = d.DisplayResurrectChestOrScroll == 4 && d.objOpenChest != RNnul;
  s << R"(],"chest":[)";
  if (chestOpen)
    for (int i=0; i<8; ++i)
    {
      RN item = d.rnChestContents[i];
      s << (i ? "," : "") << (item == RNnul ? -1 : (int)GetBasicObjectType(item));
    }
  // An open chest uses its own hit list inside the inventory panel.
  s << R"(],"controls":[)";
  bool comma = false;
  for (const btn *list : {d.PrimaryButtonList, d.SecondaryButtonList,
                          !d.PartySleeping && !d.SelectedCharacterOrdinal ? d.Buttons18216 : nullptr,
                          chestOpen ? d.Buttons18324 : nullptr})
    for (const btn *p=list; p && p->word0; ++p)
    {
      int id = p->word0;
      if ((id < 7 || id > 11) && (id < 16 || id > 19) && id != 29 && (id < 41 || id > 57)
          && !(chestOpen && id >= 58 && id <= 65)
          && id != 83 && id != 145 && id != 146) continue;
      if (comma) s << ',';
      comma = true;
      s << '[' << id << ',' << p->button << ',';
      center(s, *p);
      s << ']';
    }
  s << R"(],"alcove":)";
  if (d.PartySleeping || d.SelectedCharacterOrdinal || !d.FacingAlcove || !pickupTarget(4))
    s << "null";
  else
  {
    const BUTTON_DEF &slot = d.ViewportObjectButtons[4];
    s << '[' << (int)GetBasicObjectType(d.rn10574[4]) << ',' << (slot.x1+slot.x2)/2
      << ',' << 33+(slot.y1+slot.y2)/2 << ']';
  }
  s << R"(,"cells":[)";
  // Row-major cell flags. Re-read every tick so doors, pits and changes
  // of level are represented even when the consumer dropped a datagram.
  for (int y=0; y<d.height; ++y)
  {
    if (y) s << ',';
    s << '[';
    for (int x=0; x<d.width; ++x)
    {
      if (x) s << ',';
      s << (int)d.LevelCellFlags[x][y];
    }
    s << ']';
  }
  s << R"(],"mirrors":[)";
  bool first = true;
  std::ostringstream monsters, doors, torches, keys, keyholes;
  std::ostringstream items, switches, materialized;
  for (int y=0; y<d.height; ++y)
    for (int x=0; x<d.width; ++x)
    {
      if (!(d.LevelCellFlags[x][y] & 16)) continue;
      unsigned holders = 0;
      unsigned locks = 0;
      bool wall = (d.LevelCellFlags[x][y] >> 5) == roomSTONE;
      for (RN obj=FindFirstObject(x,y); obj!=RNeof; obj=GetDBRecordLink(obj))
      {
        // Actuators precede items. A torch in a portrait belongs to the
        // champion and cannot be picked up like one in a wall holder.
        if (obj.dbType() == dbACTUATOR && GetRecordAddressDB3(obj)->actuatorType() == 13)
          holders |= 1u << obj.pos();
        if ((holders & (1u << obj.pos())) && torchFuel(obj))
        {
          if (torches.tellp() > 0) torches << ',';
          torches << '[' << x << ',' << y << ',' << (int)obj.pos() << ',' << torchFuel(obj) << ']';
        }
        if (obj.dbType() == dbMONSTER)
        {
          DB4 *group = GetRecordAddressDB4(obj);
          if (monsters.tellp() > 0) monsters << ',';
          monsters << R"({"id":)" << obj.idx() << R"(,"type":)" << (int)group->monsterType()
                   << R"(,"x":)" << x << R"(,"y":)" << y << R"(,"hp":[)";
          for (int i=0; i<=group->numMonM1() && i<4; ++i)
          {
            if (i) monsters << ',';
            monsters << group->hitPoints6[i];
          }
          monsters << "]}";
          // Timer.cpp applies Dispell damage to each attacking Zytaz
          // individually. Keep the group id and zero-based member paired.
          if (group->monsterType() == mon_Zytaz && d.LoadedLevel == d.partyLevel &&
              group->groupIndex() < d.MaxITEM16)
          {
            ITEM16 &active = d.Item16[group->groupIndex()];
            for (int i=0; i<=group->numMonM1() && i<4; ++i)
              if (active.singleMonsterStatus[i].TestAttacking())
              {
                if (materialized.tellp() > 0) materialized << ',';
                materialized << '[' << obj.idx() << ',' << i << ']';
              }
          }
        }
        if (obj.dbType() == dbDOOR && GetRecordAddressDB0(obj)->doorSwitch())
        {
          if (doors.tellp() > 0) doors << ',';
          doors << '[' << x << ',' << y << ']';
        }
        if (!wall && obj.dbType() >= dbWEAPON && obj.dbType() <= dbMISC)
        {
          if (items.tellp() > 0) items << ',';
          items << '[' << x << ',' << y << ',' << (int)obj.pos() << ',' << (int)GetBasicObjectType(obj) << ']';
        }
        if (!wall && obj.dbType() == dbMISC)
        {
          int type = GetBasicObjectType(obj);
          if (type >= objNI_FirstKey && type <= objNI_LastKey)
          {
            if (keys.tellp() > 0) keys << ',';
            keys << '[' << x << ',' << y << ',' << type << ']';
          }
        }
        if (!wall || obj.dbType() != dbACTUATOR) continue;
        DB3 *a = GetRecordAddressDB3(obj);
        if (!a) continue;
        if (!a->localActionOnly() && a->actuatorType() && a->actuatorType() != 127)
        {
          if (switches.tellp() > 0) switches << ',';
          switches << '[' << x << ',' << y << ',' << (int)obj.pos() << ',' << a->actuatorType()
                   << ',' << a->value() << ',' << a->targetX() << ',' << a->targetY() << ']';
        }
        if (!(locks & (1u << obj.pos())) && goldKeyhole(obj,a,x,y))
        {
          locks |= 1u << obj.pos();
          if (keyholes.tellp() > 0) keyholes << ',';
          keyholes << '[' << x << ',' << y << ',' << (int)obj.pos() << ',' << a->value() << ']';
        }
        if (a->actuatorType() != 127 || (a->State() & PORTRAIT_HidePortrait)) continue;
        if (!first) s << ',';
        first = false;
        s << '[' << x << ',' << y << ',' << (int)obj.pos() << ',' << (a->value() & 511) << ']';
      }
    }
  s << R"(],"monsters":[)" << monsters.str()
    << R"(],"materialized":[)" << materialized.str() << R"(],"buttons":[)" << doors.str()
    << R"(],"torches":[)" << torches.str() << R"(],"keys":[)" << keys.str()
    << R"(],"keyholes":[)" << keyholes.str() << R"(],"key_pickup":[)";
  for (int i=0; i<5; ++i)
  {
    if (i) s << ',';
    const BUTTON_DEF &slot = d.ViewportObjectButtons[i];
    if (!pickupTarget(i) || GetBasicObjectType(d.rn10574[i]) != objNI_GoldKey) s << "null";
    else s << '[' << (slot.x1+slot.x2)/2 << ',' << 33+(slot.y1+slot.y2)/2 << ']';
  }
  s << R"(],"items":[)" << items.str() << R"(],"switches":[)" << switches.str()
    << R"(],"floor_targets":[)";
  for (int i=0; i<4; ++i)
  {
    if (i) s << ',';
    const BUTTON_DEF &slot = d.ViewportObjectButtons[i];
    if (!pickupTarget(i)) s << "null";
    else s << '[' << (int)d.rn10574[i].pos() << ',' << (int)GetBasicObjectType(d.rn10574[i])
           << ',' << (slot.x1+slot.x2)/2 << ',' << 33+(slot.y1+slot.y2)/2 << ']';
  }
  s << R"(],"drop_targets":[)";
  for (int i=0; i<4; ++i)
  {
    if (i) s << ',';
    const ui8 *area = d.DropAreas + 4*i;
    s << '[' << (area[0]+area[1])/2 << ',' << (area[2]+area[3])/2 << ']';
  }
  s << R"(],"pickup":[)";
  for (int i=0; i<5; ++i)
  {
    if (i) s << ',';
    const BUTTON_DEF &slot = d.ViewportObjectButtons[i];
    if (slot.x1 == 0xff || !torchFuel(d.rn10574[i])) s << "null";
    else s << '[' << (slot.x1+slot.x2)/2 << ',' << 33+(slot.y1+slot.y2)/2 << ']';
  }
  s << "]}";
  ProbeSend(destination(), s.str(), ExportHtml_IsOn());
}
#endif
