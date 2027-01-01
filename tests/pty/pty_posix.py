import fcntl
import os
import pty
import signal
import struct
import sys
import termios

PENDIN = 0x20000000 if sys.platform == "darwin" else 0


class Pty:
    def __init__(self, command, env, width, height):
        self.pid, self.fd = pty.fork()
        if self.pid == 0:
            fcntl.ioctl(0, termios.TIOCSWINSZ, struct.pack("HHHH", height, width, 0, 0))
            os.execvpe(command[0], command, env)

    def read(self):
        try:
            return os.read(self.fd, 65536)
        except OSError:
            return b""

    def write(self, data):
        os.write(self.fd, data)

    def resize(self, width, height):
        fcntl.ioctl(self.fd, termios.TIOCSWINSZ, struct.pack("HHHH", height, width, 0, 0))

    def wait(self):
        os.waitpid(self.pid, 0)

    def close(self):
        os.close(self.fd)

    def kill(self):
        os.killpg(self.pid, signal.SIGKILL)


def modes():
    found = termios.tcgetattr(0)
    found[3] &= ~PENDIN
    return [[value.hex() if isinstance(value, bytes) else value for value in part] if isinstance(part, list) else part
            for part in found]
