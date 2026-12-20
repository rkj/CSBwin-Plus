#ifndef CSB_PROBE_H
#define CSB_PROBE_H
#ifdef __linux__
void ProbePointer(int x, int y);
void ProbeMenu(int count);
void ProbeEntrance();
void ProbeTick();
void ProbeRecordingPrompt();
#else
inline void ProbePointer(int, int) {}
inline void ProbeMenu(int) {}
inline void ProbeEntrance() {}
inline void ProbeTick() {}
inline void ProbeRecordingPrompt() {}
#endif
#endif
