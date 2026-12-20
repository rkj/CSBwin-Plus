#ifndef CSB_PROBE_SOCKET_H
#define CSB_PROBE_SOCKET_H
#ifdef __linux__
#include "Probe.h"
#include <cerrno>
#include <climits>
#include <cstdlib>
#include <poll.h>
#include <string>
#include <sys/socket.h>
#include <sys/un.h>

inline std::string ProbeEndingMessage(ProbeEnd phase, int tick, bool exporting)
{
  const char *name = "";
  switch (phase)
  {
    case ProbeEnd::Fusion:  name = "fusion"; break;
    case ProbeEnd::Victory: name = "victory"; break;
    case ProbeEnd::Credits: name = "credits"; break;
    case ProbeEnd::Lost:    name = "lost"; break;
  }
  return std::string(R"({"event":"ending","phase":")") + name
      + R"(","tick":)" + std::to_string(tick) + R"(,"export":)" + (exporting ? "1}" : "0}");
}

// Only a connected, inherited local datagram socket. Never open a listener,
// accept a command, block play, or deliver part of a snapshot.
inline int ProbeSocket(const char *value)
{
  if (!value || !*value) return -1;
  char *end;
  long fd = std::strtol(value, &end, 10);
  if (*end || fd < 3 || fd > INT_MAX) return -1;
  sockaddr_un peer = {};
  socklen_t size = sizeof peer;
  if (getpeername(fd, (sockaddr *)&peer, &size) || peer.sun_family != AF_UNIX) return -1;
  int type = 0;
  size = sizeof type;
  if (getsockopt(fd, SOL_SOCKET, SO_TYPE, &type, &size) || type != SOCK_DGRAM) return -1;
  return (int)fd;
}

inline bool ProbeSend(int fd, const std::string &message, bool exportTick = false)
{
  const int flags = MSG_DONTWAIT | MSG_NOSIGNAL;
  ssize_t n = send(fd, message.data(), message.size(), flags);
  // Accelerated HTML exports may outrun the local reader. Allow one
  // bounded retry for a whole datagram, never for live play.
  if (exportTick && n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK))
  {
    pollfd out = {fd, POLLOUT, 0};
    if (poll(&out, 1, 100) > 0 && (out.revents & POLLOUT))
      n = send(fd, message.data(), message.size(), flags);
  }
  return n == (ssize_t)message.size();
}
#endif
#endif
