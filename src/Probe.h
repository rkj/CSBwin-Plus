#ifndef CSB_PROBE_H
#define CSB_PROBE_H
// Fusion starts the successful sequence. Victory is shared with other wins.
// Credits follows the final fade in the GUI only. A party wipe is Lost.
enum class ProbeEnd { Fusion, Victory, Credits, Lost };
#ifdef __linux__
void ProbeEnding(ProbeEnd phase);
void ProbePointer(int x, int y);
void ProbeMenu(int count);
void ProbeEntrance();
void ProbeTick();
void ProbeMonsterDeath(int level, int id, int type, int x, int y);
void ProbeRecordingPrompt();
#else
#undef CSB_COMBAT_PROBE
#endif
#ifdef CSB_COMBAT_PROBE
// Separate combat probe build only. Read-only copies of one melee blow.
void ProbeBlowStart(int hero, int attack, int skill, int hitChance, int damageFactor,
                    bool vorpalOrDisrupt, int monster, int ordinal);
void ProbeBlowResolved(int damage, int staminaAdjust, int skillAdjust);
void ProbeBlowApplied(int monster, int died);
#else
inline void ProbeBlowStart(int, int, int, int, int, bool, int, int) {}
inline void ProbeBlowResolved(int, int, int) {}
inline void ProbeBlowApplied(int, int) {}
#endif
#ifndef __linux__
inline void ProbeEnding(ProbeEnd) {}
inline void ProbePointer(int, int) {}
inline void ProbeMenu(int) {}
inline void ProbeEntrance() {}
inline void ProbeTick() {}
inline void ProbeMonsterDeath(int, int, int, int, int) {}
inline void ProbeRecordingPrompt() {}
#endif
#endif
