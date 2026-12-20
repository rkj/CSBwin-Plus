#include "TestSupport.h"
#include "../ProbeSocket.h"
#ifdef __linux__
#include <unistd.h>
#endif

void TestProbe()
{
#ifdef __linux__
  CHECK(ProbeSocket(NULL) == -1);
  CHECK(ProbeSocket("1") == -1);
  CHECK(ProbeSocket("3bad") == -1);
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
