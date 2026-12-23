/* hide.c: hide.exe SECONDS MEGABYTES STOPFILE EXE [ARGUMENTS]: runs a program on a Windows desktop of its own, which is never the one on the screen.
 * Direct3D works there as anywhere; nothing is seen, and it cannot take the keyboard.  The program ends with this one, in any case. */
#include <windows.h>
#include <stdio.h>
int main(int n, char **a)
{
    char cmd[1024]; DWORD code = 0, t0 = GetTickCount();
    if (n < 5) return 2;
    snprintf(cmd, sizeof cmd, "\"%s\"%s%s", a[4], n > 5 ? " " : "", n > 5 ? a[5] : "");
    HDESK d = CreateDesktopA("om-try", NULL, NULL, 0, GENERIC_ALL, NULL);
    HANDLE job = CreateJobObjectA(NULL, NULL);
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION l = { .BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE | JOB_OBJECT_LIMIT_PROCESS_MEMORY, .ProcessMemoryLimit = (SIZE_T)atoi(a[2]) << 20 };
    STARTUPINFOA s = { .cb = sizeof s, .lpDesktop = (char *)"om-try" }; PROCESS_INFORMATION p;
    char dir[MAX_PATH]; lstrcpynA(dir, a[4], MAX_PATH); *strrchr(dir, '\\') = 0;
    if (!d || !job || !SetInformationJobObject(job, JobObjectExtendedLimitInformation, &l, sizeof l)) { printf("no desktop or job: %lu\n", GetLastError()); return 1; }
    if (!CreateProcessA(NULL, cmd, NULL, NULL, FALSE, CREATE_SUSPENDED, NULL, dir, &s, &p)) { printf("no process: %lu\n", GetLastError()); return 1; }
    if (!AssignProcessToJobObject(job, p.hProcess)) { TerminateProcess(p.hProcess, 1); printf("not in the job: %lu\n", GetLastError()); return 1; }
    ResumeThread(p.hThread);
    const char *why = "it ended by itself";
    while (WaitForSingleObject(p.hProcess, 300) == WAIT_TIMEOUT) {
        if (GetFileAttributesA(a[3]) != INVALID_FILE_ATTRIBUTES) why = "stopped";
        else if (GetTickCount() - t0 > 1000u * atoi(a[1])) why = "time over";
        else continue;
        TerminateProcess(p.hProcess, 0);
    }
    GetExitCodeProcess(p.hProcess, &code);
    QueryInformationJobObject(job, JobObjectExtendedLimitInformation, &l, sizeof l, NULL);
    printf("%s after %lu s, exit code %08lx, at most %lu MB\n", why, (GetTickCount() - t0) / 1000, code, (unsigned long)(l.PeakProcessMemoryUsed >> 20));
    return 0;
}
