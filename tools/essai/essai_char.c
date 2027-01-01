// "Essai char VR.exe": one double click opens the tank's test map in VR (essai.ps1 -Carte char), apart from the mod's launcher.
// It goes at the root of the project's folder. Until the tank is in that folder's own version, it takes the tools and the DLL
// of the tank's working copy, .local\tank\src.
// The script runs without a window of its own: closing this one leaves it at work, to put the game's DLL back at the end.
#include <windows.h>
#include <stdio.h>

static int Exists(const wchar_t *dir, const wchar_t *file)
{
    wchar_t p[1024];
    _snwprintf(p, 1023, L"%s\\%s", dir, file); p[1023] = 0;
    return GetFileAttributesW(p) != INVALID_FILE_ATTRIBUTES;
}

static int End(const char *why, int code)
{
    if (why) printf("%s\n", why);
    printf("\nAppuie sur Entree pour fermer.\n");
    getchar();
    return code;
}

int wmain(int argc, wchar_t **argv)
{
    static wchar_t dir[1024], cmd[4096];
    SECURITY_ATTRIBUTES sa = { sizeof(sa), NULL, TRUE };
    STARTUPINFOW si = { sizeof(si) };
    PROCESS_INFORMATION pi;
    HANDLE rd, wr;
    char buf[512];
    DWORD n, code = 1;
    int i;
    wchar_t *cut;
    SetConsoleTitleW(L"CoD2 VR - essai du char");
    GetModuleFileNameW(NULL, dir, 900);
    if ((cut = wcsrchr(dir, L'\\')) != NULL) *cut = 0;
    if (!Exists(dir, L"tools\\essai\\char.gsc")) wcscat(dir, L"\\.local\\tank\\src");
    if (!Exists(dir, L"tools\\essai\\char.gsc"))
        return End("Outils d'essai introuvables : ce programme se lance depuis le dossier du projet cod2-vr.", 1);
    printf("Terrain d'essai du char. Mets le casque.\n\n"
           "Stick de deplacement : avancer et tourner. La main de l'arme dirige la tourelle, la gachette tire.\n"
           "A maintenu : la caisse s'aligne sur la main.\n\n");
    _snwprintf(cmd, 3000, L"powershell.exe -NoProfile -ExecutionPolicy Bypass -File \"%s\\tools\\essai\\essai.ps1\" -Carte char", dir);
    if (Exists(dir, L"proxy\\out\\d3d9.dll")) {
        wcscat(cmd, L" -Dll \""); wcscat(cmd, dir); wcscat(cmd, L"\\proxy\\out\\d3d9.dll\"");
    } else
        printf("Pas de DLL compilee a cote des outils : celle du jeu est utilisee.\n");
    for (i = 1; i < argc; i++)   // the options of essai.ps1, such as -Faux 60
        if (wcslen(cmd) + wcslen(argv[i]) < 4000) { wcscat(cmd, L" \""); wcscat(cmd, argv[i]); wcscat(cmd, L"\""); }
    if (!CreatePipe(&rd, &wr, &sa, 0)) return End("CreatePipe", 1);
    SetHandleInformation(rd, HANDLE_FLAG_INHERIT, 0);
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdOutput = si.hStdError = wr;
    if (!CreateProcessW(NULL, cmd, NULL, NULL, TRUE, CREATE_NO_WINDOW, NULL, dir, &si, &pi)) return End("PowerShell ne demarre pas.", 1);
    CloseHandle(wr);
    while (ReadFile(rd, buf, sizeof(buf), &n, NULL) && n) { fwrite(buf, 1, n, stdout); fflush(stdout); }
    WaitForSingleObject(pi.hProcess, INFINITE);
    GetExitCodeProcess(pi.hProcess, &code);
    return code ? End(NULL, (int)code) : 0;
}
