#include <windows.h>

#define ID_FILE 100
#define ID_PATH 101
#define ID_STATUS 102

static char spec[124];
static char picked[124];
static int stage;

static int fill(HWND hwnd, LPCSTR path)
{
    lstrcpy(spec,path);
    return DlgDirList(hwnd, spec, ID_FILE, ID_PATH, DDL_DIRECTORY) != 0;
}

BOOL CALLBACK __export Picker(HWND hwnd, UINT msg, WPARAM id, LPARAM data)
{
    HFILE file;
    (void)data;
    if (msg == WM_INITDIALOG) {
        stage = 0;
        if (!fill(hwnd,"C:\\ROOT\\*.*"))
            SetDlgItemText(hwnd, ID_STATUS, "Cannot list C:\\ROOT");
        return TRUE;
    }
    if (msg != WM_COMMAND) return FALSE;
    if (id == IDCANCEL) {
        EndDialog(hwnd, 2);
        return TRUE;
    }
    if (id != IDOK) return FALSE;
    picked[0] = 0;
    if (DlgDirSelect(hwnd,picked,ID_FILE)) {
        lstrcat(picked,"*.*");
        if (!fill(hwnd,picked))
            SetDlgItemText(hwnd,ID_STATUS,"Cannot open folder");
        else {
            stage = 1;
            SetDlgItemText(hwnd,ID_STATUS,"Select a BMP");
        }
    } else if (stage && !lstrcmp(picked,"colors.bmp")) {
        char sig[2];
        file = _lopen(picked,OF_READ);
        if (file >= 0) {
            UINT n = _lread(file,sig,sizeof(sig));
            _lclose(file);
            if (n == sizeof(sig) && sig[0] == 'B' && sig[1] == 'M') {
                SetDlgItemText(hwnd,ID_STATUS,"BMP opened OK");
                return TRUE;
            }
        }
        SetDlgItemText(hwnd,ID_STATUS,"Failed to open BMP");
    }
    return TRUE;
}

int PASCAL WinMain(HANDLE inst,HANDLE prev,LPSTR cmd,int show)
{
    FARPROC proc;
    int result;
    (void)prev;(void)cmd;(void)show;
    proc = MakeProcInstance((FARPROC)Picker,inst);
    result=DialogBox(inst,"PickerDlg",NULL,(DLGPROC)proc);
    FreeProcInstance(proc);
    return result;
}
