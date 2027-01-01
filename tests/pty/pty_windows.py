import ctypes
import subprocess
from ctypes import wintypes

kernel = ctypes.WinDLL("kernel32", use_last_error=True)
HANDLE, DWORD = wintypes.HANDLE, wintypes.DWORD
PSEUDO_CONSOLE, EXTENDED, UNICODE, STD_HANDLES = 0x00020016, 0x00080000, 0x00000400, 0x00000100
STDIN, STDOUT, FOREVER, KILLED = -10, -11, 0xFFFFFFFF, 99


class Coord(ctypes.Structure):
    _fields_ = [("x", ctypes.c_short), ("y", ctypes.c_short)]


class Startup(ctypes.Structure):
    _fields_ = [("cb", DWORD), ("reserved", wintypes.LPWSTR), ("desktop", wintypes.LPWSTR), ("title", wintypes.LPWSTR),
                ("numbers", DWORD * 7), ("flags", DWORD), ("show", wintypes.WORD), ("size2", wintypes.WORD),
                ("reserved2", ctypes.c_void_p), ("std", HANDLE * 3), ("attributes", ctypes.c_void_p)]


class Process(ctypes.Structure):
    _fields_ = [("process", HANDLE), ("thread", HANDLE), ("pid", DWORD), ("tid", DWORD)]


kernel.CreatePseudoConsole.argtypes = [Coord, HANDLE, HANDLE, DWORD, ctypes.POINTER(HANDLE)]
kernel.ResizePseudoConsole.argtypes = [HANDLE, Coord]
kernel.ClosePseudoConsole.argtypes = [HANDLE]
kernel.ClosePseudoConsole.restype = None
kernel.UpdateProcThreadAttribute.argtypes = [ctypes.c_void_p, DWORD, ctypes.c_size_t, HANDLE, ctypes.c_size_t,
                                             ctypes.c_void_p, ctypes.c_void_p]
kernel.WaitForSingleObject.argtypes = [HANDLE, DWORD]
kernel.TerminateProcess.argtypes = [HANDLE, wintypes.UINT]
kernel.GetStdHandle.restype = HANDLE
kernel.GetConsoleMode.argtypes = [HANDLE, ctypes.POINTER(DWORD)]
kernel.SetConsoleCtrlHandler(None, False)


def checked(result):
    if not result:
        raise ctypes.WinError(ctypes.get_last_error())


def pipe():
    read, write = HANDLE(), HANDLE()
    checked(kernel.CreatePipe(ctypes.byref(read), ctypes.byref(write), None, 0))
    return read, write


class Pty:
    def __init__(self, command, env, width, height):
        from_us, self.input = pipe()
        self.output, to_us = pipe()
        self.console = HANDLE()
        status = kernel.CreatePseudoConsole(Coord(width, height), from_us, to_us, 0, ctypes.byref(self.console))
        if status:
            raise OSError(f"CreatePseudoConsole: {status:#x}")
        size = ctypes.c_size_t()
        kernel.InitializeProcThreadAttributeList(None, 1, 0, ctypes.byref(size))
        self.attributes = ctypes.create_string_buffer(size.value)
        checked(kernel.InitializeProcThreadAttributeList(self.attributes, 1, 0, ctypes.byref(size)))
        checked(kernel.UpdateProcThreadAttribute(self.attributes, 0, PSEUDO_CONSOLE, self.console,
                                                 ctypes.sizeof(HANDLE), None, None))
        startup = Startup(cb=ctypes.sizeof(Startup), flags=STD_HANDLES, attributes=ctypes.addressof(self.attributes))
        self.process = Process()
        block = ctypes.create_unicode_buffer("".join(f"{k}={v}\0" for k, v in env.items()) + "\0")
        checked(kernel.CreateProcessW(None, ctypes.create_unicode_buffer(subprocess.list2cmdline(command)), None, None,
                                      False, EXTENDED | UNICODE, block, None, ctypes.byref(startup),
                                      ctypes.byref(self.process)))
        kernel.CloseHandle(from_us)
        kernel.CloseHandle(to_us)

    def read(self):
        buffer, count = ctypes.create_string_buffer(65536), DWORD()
        if not kernel.ReadFile(self.output, buffer, 65536, ctypes.byref(count), None):
            return b""
        return buffer.raw[:count.value]

    def write(self, data):
        checked(kernel.WriteFile(self.input, data, len(data), ctypes.byref(DWORD()), None))

    def resize(self, width, height):
        kernel.ResizePseudoConsole(self.console, Coord(width, height))

    def wait(self):
        kernel.WaitForSingleObject(self.process.process, FOREVER)
        kernel.ClosePseudoConsole(self.console)

    def close(self):
        kernel.ClosePseudoConsole(self.console)

    def kill(self):
        kernel.TerminateProcess(self.process.process, KILLED)


def modes():
    found = []
    for number in (STDIN, STDOUT):
        mode = DWORD()
        checked(kernel.GetConsoleMode(kernel.GetStdHandle(number), ctypes.byref(mode)))
        found.append(mode.value)
    return found + [kernel.GetConsoleCP(), kernel.GetConsoleOutputCP()]
