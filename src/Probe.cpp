#include "Probe.h"
#ifdef __linux__
#include "ProbeSocket.h"
#include <sstream>
#include "stdafx.h"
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
  s << R"(],"deaths":[)" << deaths << R"(],"party":[)";
  deaths.clear();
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
      << R"(,"stamina":)" << c.Stamina() << R"(,"mana":)" << c.Mana()
      << R"(,"load":)" << c.load << R"(,"food":)" << c.food << R"(,"water":)" << c.water
      << R"(,"weapon":)" << (c.Possession(1) == RNnul ? -1 : (int)GetBasicObjectType(c.Possession(1)))
      << R"(,"position":)" << (int)c.charPosition
      << R"(,"disabled":)" << ((c.charFlags & CHARFLAG_attackDisable) != 0)
      << R"(,"busy":)" << (c.busyTimer >= 0) << '}';
  }
  s << R"(],"cells":[)";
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
  std::ostringstream monsters, doors;
  for (int y=0; y<d.height; ++y)
    for (int x=0; x<d.width; ++x)
    {
      if (!(d.LevelCellFlags[x][y] & 16)) continue;
      for (RN obj=FindFirstObject(x,y); obj!=RNeof; obj=GetDBRecordLink(obj))
      {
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
        }
        if (obj.dbType() == dbDOOR && GetRecordAddressDB0(obj)->doorSwitch())
        {
          if (doors.tellp() > 0) doors << ',';
          doors << '[' << x << ',' << y << ']';
        }
        if (obj.dbType() != dbACTUATOR || (d.LevelCellFlags[x][y] >> 5) != roomSTONE) continue;
        DB3 *a = GetRecordAddressDB3(obj);
        if (!a || a->actuatorType() != 127 || (a->State() & PORTRAIT_HidePortrait)) continue;
        if (!first) s << ',';
        first = false;
        s << '[' << x << ',' << y << ',' << (int)obj.pos() << ',' << (a->value() & 511) << ']';
      }
    }
  s << R"(],"monsters":[)" << monsters.str() << R"(],"buttons":[)" << doors.str() << "]}";
  ProbeSend(destination(), s.str());
}
#endif
