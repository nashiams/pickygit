import ctypes
import subprocess
import sys
from ctypes import wintypes

kernel = ctypes.WinDLL("kernel32", use_last_error=True)
security = ctypes.WinDLL("advapi32", use_last_error=True)
HANDLE, DWORD, WORDS, ADDRESS = wintypes.HANDLE, wintypes.DWORD, wintypes.LPCWSTR, ctypes.c_void_p
READ_WRITE_RUN, CHANGE_TOKEN, DEFAULT_ACCESS, DEEPEST = "D:(A;;GRGWGX;;;WD)", 0xA8, 6, 10000
NO_DEBUGGING = (DWORD * 4)(1, 20, 0, 0)

kernel.GetCurrentProcess.restype = HANDLE
kernel.CreateJobObjectW.argtypes = [ADDRESS, WORDS]
kernel.CreateJobObjectW.restype = HANDLE
kernel.AssignProcessToJobObject.argtypes = [HANDLE, HANDLE]
security.ConvertStringSecurityDescriptorToSecurityDescriptorW.argtypes = [WORDS, DWORD, ADDRESS, ADDRESS]
security.GetSecurityDescriptorDacl.argtypes = [ADDRESS] * 4
security.OpenProcessToken.argtypes = [HANDLE, DWORD, ADDRESS]
security.SetTokenInformation.argtypes = [HANDLE, ctypes.c_int, ADDRESS, DWORD]
security.AdjustTokenPrivileges.argtypes = [HANDLE, wintypes.BOOL, ADDRESS, DWORD, ADDRESS, ADDRESS]


def checked(result):
    if not result:
        raise ctypes.WinError(ctypes.get_last_error())


def no_more_jobs():
    for _ in range(DEEPEST):
        if not kernel.AssignProcessToJobObject(kernel.CreateJobObjectW(None, None), kernel.GetCurrentProcess()):
            return
    sys.exit(f"still joins a job after {DEEPEST}")


def no_full_access():
    described, access, token, flag = ADDRESS(), ADDRESS(), HANDLE(), wintypes.BOOL()
    checked(security.ConvertStringSecurityDescriptorToSecurityDescriptorW(READ_WRITE_RUN, 1, ctypes.byref(described),
                                                                         None))
    checked(security.GetSecurityDescriptorDacl(described, ctypes.byref(flag), ctypes.byref(access),
                                               ctypes.byref(flag)))
    checked(security.OpenProcessToken(kernel.GetCurrentProcess(), CHANGE_TOKEN, ctypes.byref(token)))
    checked(security.AdjustTokenPrivileges(token, False, NO_DEBUGGING, 0, None, None))
    checked(security.SetTokenInformation(token, DEFAULT_ACCESS, ctypes.byref(access), ctypes.sizeof(access)))


{"jobs": no_more_jobs, "access": no_full_access}[sys.argv[1]]()
sys.exit(subprocess.run(sys.argv[2:]).returncode)
