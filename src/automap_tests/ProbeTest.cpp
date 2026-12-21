#include "TestSupport.h"
#include "../ProbeSocket.h"
#include "../ProbeBlow.h"
#ifdef __linux__
#include <unistd.h>
#endif

static void TestProbeBlow()
{
  ProbeBlowRecord b;
  b.tick = 194; b.hero = 1; b.attack = 9; b.skill = 5; b.hitChance = 42; b.damageFactor = 60;
  b.group = 169; b.monsterType = 10; b.member = 0; b.levelDifficulty = 1;
  b.seed = 4294967295u; b.calls = 12;
  b.hpBefore[0] = 20; b.hpBefore[1] = 7;
  b.monsterDexterity = 30; b.monsterDefense = 5; b.experienceFactor = 2;
  b.heroHp = 50; b.handObject = 51; b.handWeapon = 27; b.handWeight = 2;
  b.masterySkill = 2;
  const std::string open = ProbeBlowJson(b);
  CHECK(open.find(R"("seed":4294967295,"calls":12,"hp_before":[20,7])") != std::string::npos);
  CHECK(open.find(R"("resolved":null,"applied":null})") != std::string::npos);
  b.resolved = 1; b.seedResolved = 7; b.callsResolved = 31; b.damage = 9;
  b.staminaAdjust = 5; b.skillAdjust = 4; b.luckAfter = 40;
  b.applied = 1; b.died = 0; b.callsApplied = 31; b.hpAfter[0] = 11; b.hpAfter[1] = 7;
  const std::string done = ProbeBlowJson(b);
  CHECK(done.find(R"("resolved":{"seed":7,"calls":31,"damage":9,"stamina_adjust":5,"skill_adjust":4,"luck":40})")
        != std::string::npos);
  CHECK(done.find(R"("applied":{"died":0,"calls":31,"hp_after":[11,7]}})") != std::string::npos);
  // A deleted group reports no list.
  b.died = 2; b.hpAfter[0] = b.hpAfter[1] = -1;
  CHECK(ProbeBlowJson(b).find(R"("hp_after":[]})") != std::string::npos);
  CHECK(ProbeBlowJson(b).front() == '{' && ProbeBlowJson(b).back() == '}');
}

void TestProbe()
{
  TestProbeBlow();
#ifdef __linux__
  CHECK(ProbeSocket(NULL) == -1);
  CHECK(ProbeSocket("1") == -1);
  CHECK(ProbeSocket("3bad") == -1);
  CHECK(ProbeEndingMessage(ProbeEnd::Fusion, 12345, false) ==
        R"({"event":"ending","phase":"fusion","tick":12345,"export":0})");
  CHECK(ProbeEndingMessage(ProbeEnd::Victory, 12367, true) ==
        R"({"event":"ending","phase":"victory","tick":12367,"export":1})");
  CHECK(ProbeEndingMessage(ProbeEnd::Credits, 12367, false) ==
        R"({"event":"ending","phase":"credits","tick":12367,"export":0})");
  CHECK(ProbeEndingMessage(ProbeEnd::Lost, 1337, true) ==
        R"({"event":"ending","phase":"lost","tick":1337,"export":1})");
  int fd[2];
  if (socketpair(AF_UNIX, SOCK_STREAM, 0, fd)) { CHECK(false); return; }
  CHECK(ProbeSocket(std::to_string(fd[0]).c_str()) == -1);
  close(fd[0]);
  close(fd[1]);
  if (socketpair(AF_UNIX, SOCK_DGRAM, 0, fd)) { CHECK(false); return; }
  CHECK(ProbeSocket(std::to_string(fd[0]).c_str()) == fd[0]);
  CHECK(ProbeSend(fd[0], "snapshot"));
  char buf[16] = {};
  CHECK(recv(fd[1], buf, sizeof buf, MSG_DONTWAIT) == 8);
  CHECK(std::string(buf, 8) == "snapshot");
  const std::string full(4096, 'x');
  int n = 0;
  while (n < 10000 && ProbeSend(fd[0], full)) ++n;
  CHECK(n > 0 && n < 10000);
  CHECK(!ProbeSend(fd[0], full, true));
  for (int i=0; i<n; ++i)
    CHECK(recv(fd[1], buf, sizeof buf, MSG_DONTWAIT | MSG_TRUNC) == (ssize_t)full.size());
  CHECK(ProbeSend(fd[0], "export tick", true));
  CHECK(recv(fd[1], buf, sizeof buf, MSG_DONTWAIT) == 11);
  close(fd[1]);
  CHECK(!ProbeSend(fd[0], "closed"));
  close(fd[0]);
#endif
}
