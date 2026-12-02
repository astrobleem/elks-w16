/* Win16 port of the TStart Browse interaction, using the application's
   confined C: filesystem view rather than TStart's DOS-drive/FAT scanning. */
#include <windows.h>
#include "picker.h"

static char spec[128], item[128];
static unsigned char bitmap_header[2];

/* Do not change host CWD. W16's DlgDirList confines navigation to C:. */
static BOOL listfiles(HWND w, const char *dir)
{
    LPSTR p = spec;
    unsigned n = 0;
    while (*dir && n < sizeof(spec)-6) {
        *p++ = *dir++;
        ++n;
    }
    if (*dir) return FALSE;
    *p++ = '*';
    *p++ = '.';
    *p++ = 'B';
    *p++ = 'M';
    *p++ = 'P';
    *p = 0;
    if (!DlgDirList(w, spec, FILELIST, PATHBOX, DDL_DIRECTORY))
        return FALSE;
    SetDlgItemText(w, SELECTED, "");
    return TRUE;
}

BOOL FAR PASCAL __export BrowseProc(HWND w, unsigned m, WPARAM wp, LPARAM lp)
{
    BOOL dir;
    HFILE f;
    switch (m) {
    case WM_INITDIALOG:
        if (!listfiles(w, "")) EndDialog(w, 4);
        SetFocus(GetDlgItem(w, FILELIST));
        return FALSE;
    case WM_CLOSE:
        EndDialog(w, IDCANCEL);
        return TRUE;
    case WM_COMMAND:
        if (wp == IDCANCEL) {
            EndDialog(w, IDCANCEL);
            return TRUE;
        }
        if (wp == FILELIST && HIWORD(lp) == LBN_SELCHANGE) {
            item[0] = 0;
            DlgDirSelect(w, item, FILELIST);
            SetDlgItemText(w, SELECTED, item);
            return TRUE;
        }
        if (wp != IDOK && !(wp == FILELIST && HIWORD(lp) == LBN_DBLCLK))
            break;
        item[0] = 0;
        dir = DlgDirSelect(w, item, FILELIST);
        if (!item[0]) return TRUE;
        if (dir) {
            if (!listfiles(w, item)) SetDlgItemText(w, SELECTED, "Cannot open directory");
            return TRUE;
        }
        f = _lopen(item, OF_READ);
        if (f == HFILE_ERROR) {
            SetDlgItemText(w, SELECTED, "Cannot open file");
            return TRUE;
        }
        dir = _lread(f, bitmap_header, sizeof(bitmap_header)) == sizeof(bitmap_header);
        _lclose(f);
        if (dir && bitmap_header[0] == 'B' && bitmap_header[1] == 'M') {
            EndDialog(w, IDOK);
        } else {
            SetDlgItemText(w, SELECTED, "Not a Windows bitmap");
        }
        return TRUE;
    }
    return FALSE;
}

int PASCAL WinMain(HINSTANCE h, HINSTANCE prev, LPSTR cmdline, int show)
{
    FARPROC callback;
    int result;
    (void)cmdline;
    (void)show;
    if (prev) return 3;
    callback = MakeProcInstance((FARPROC)BrowseProc, h);
    result = DialogBox(h, MAKEINTRESOURCE(PICKER), NULL, (DLGPROC)callback);
    FreeProcInstance(callback);
    return result;
}
