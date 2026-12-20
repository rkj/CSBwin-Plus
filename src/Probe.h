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
inline void ProbeEnding(ProbeEnd) {}
inline void ProbePointer(int, int) {}
inline void ProbeMenu(int) {}
inline void ProbeEntrance() {}
inline void ProbeTick() {}
inline void ProbeMonsterDeath(int, int, int, int, int) {}
inline void ProbeRecordingPrompt() {}
#endif
#endif
