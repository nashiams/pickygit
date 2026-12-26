import os
import subprocess
import sys


def limit_windows(size):
    import ctypes
    from ctypes import wintypes

    class Basic(ctypes.Structure):
        _fields_ = [("PerProcessUserTimeLimit", ctypes.c_int64), ("PerJobUserTimeLimit", ctypes.c_int64),
                    ("LimitFlags", wintypes.DWORD), ("MinimumWorkingSetSize", ctypes.c_size_t),
                    ("MaximumWorkingSetSize", ctypes.c_size_t), ("ActiveProcessLimit", wintypes.DWORD),
                    ("Affinity", ctypes.c_size_t), ("PriorityClass", wintypes.DWORD),
                    ("SchedulingClass", wintypes.DWORD)]

    class Extended(ctypes.Structure):
        _fields_ = [("Basic", Basic), ("IoInfo", ctypes.c_uint64 * 6), ("ProcessMemoryLimit", ctypes.c_size_t),
                    ("JobMemoryLimit", ctypes.c_size_t), ("PeakProcessMemoryUsed", ctypes.c_size_t),
                    ("PeakJobMemoryUsed", ctypes.c_size_t)]

    kernel = ctypes.WinDLL("kernel32", use_last_error=True)
    kernel.CreateJobObjectW.restype = wintypes.HANDLE
    kernel.GetCurrentProcess.restype = wintypes.HANDLE
    kernel.SetInformationJobObject.argtypes = [wintypes.HANDLE, ctypes.c_int, ctypes.c_void_p, wintypes.DWORD]
    kernel.AssignProcessToJobObject.argtypes = [wintypes.HANDLE, wintypes.HANDLE]
    job = kernel.CreateJobObjectW(None, None)
    info = Extended()
    info.Basic.LimitFlags = 0x100
    info.ProcessMemoryLimit = size
    if not (job and kernel.SetInformationJobObject(job, 9, ctypes.byref(info), ctypes.sizeof(info))
            and kernel.AssignProcessToJobObject(job, kernel.GetCurrentProcess())):
        sys.exit(f"capped.py: cannot limit memory: error {ctypes.get_last_error()}")


def main():
    size = int(sys.argv[1]) << 20
    command = sys.argv[2:]
    if os.name == "nt":
        limit_windows(size)
        sys.exit(subprocess.run(command).returncode)
    if sys.platform != "darwin":
        import resource
        resource.setrlimit(resource.RLIMIT_AS, (size, size))
    os.execvp(command[0], command)


if __name__ == "__main__":
    main()
