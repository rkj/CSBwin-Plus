#ifndef CSB_PROBE_SOCKET_H
#define CSB_PROBE_SOCKET_H
#ifdef __linux__
#include <climits>
#include <cstdlib>
#include <string>
#include <sys/socket.h>
#include <sys/un.h>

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

inline bool ProbeSend(int fd, const std::string &message)
{
  return send(fd, message.data(), message.size(), MSG_DONTWAIT | MSG_NOSIGNAL)
           == (ssize_t)message.size();
}
#endif
#endif
