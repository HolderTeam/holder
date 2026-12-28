"""Fail unless a libgit2 library gives up on an SSH server that never answers."""

import ctypes
import socket
import sys
import time

GIT_OPT_SET_SERVER_TIMEOUT = 41

git = ctypes.CDLL(sys.argv[1])
git.git_libgit2_init()
if git.git_libgit2_opts(GIT_OPT_SET_SERVER_TIMEOUT, ctypes.c_int(500)) != 0:
    sys.exit("libgit2 has no server time limit")
with socket.create_server(("127.0.0.1", 0)) as silent:
    url = f"ssh://git@127.0.0.1:{silent.getsockname()[1]}/project.git".encode()
    remote = ctypes.c_void_p()
    if git.git_remote_create_detached(ctypes.byref(remote), url) != 0:
        sys.exit("cannot create a remote")
    started = time.monotonic()
    # Never returns without the limit, so run this under `timeout`.
    result = git.git_remote_connect(remote, 0, None, None, None)
    took = time.monotonic() - started
if result == 0 or took < 0.4:
    sys.exit(f"expected the time limit to end the connection, got {result} after {took:.1f} s")
print(f"{sys.argv[1]} gave up after {took:.1f} s")
