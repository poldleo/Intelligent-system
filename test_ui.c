// Exercise the same window procedure and controls as the desktop executable.
#include "haru.c"
#include <assert.h>

static int saw_popup;
static VOID CALLBACK dismiss(HWND h,UINT message,UINT_PTR timer,DWORD tick) {
    HWND dlg=FindWindowW(L"#32770",L"하루비서  ·  오늘의 알림");
    if(dlg && GetWindow(dlg,GW_OWNER)==mainwin){
        saw_popup=1;PostMessage(dlg,WM_COMMAND,IDOK,0);KillTimer(NULL,timer);
    }
}
int main(void) {
    assert(open_store(L":memory:"));
    INITCOMMONCONTROLSEX cc={sizeof(cc),ICC_DATE_CLASSES|ICC_LISTVIEW_CLASSES};
    InitCommonControlsEx(&cc);
    WNDCLASS wc={0};wc.lpfnWndProc=proc;wc.hInstance=GetModuleHandle(NULL);wc.lpszClassName=L"HaruUITest";
    RegisterClass(&wc);
    assert(CreateWindow(wc.lpszClassName,L"UI test",WS_OVERLAPPEDWINDOW,0,0,900,700,NULL,NULL,wc.hInstance,NULL));
    SYSTEMTIME now;GetLocalTime(&now);now.wHour=0;now.wMinute=0;
    DateTime_SetSystemtime(timebox,GDT_VALID,&now);SendMessage(weekly,BM_SETCHECK,BST_CHECKED,0);
    SetWindowText(edit,L"실습 수업");save();
    SetWindowText(edit,L"실습 수업");save();assert(ListView_GetItemCount(list)==1);
    SetTimer(NULL,0,100,dismiss);reminders();assert(saw_popup);
    wchar_t day[16];iso(now,day);Item r;sqlite3_stmt *s=agenda(day);
    assert(read_item(s,&r) && r.alerted && r.weekly && r.minute==0);sqlite3_finalize(s);
    SetWindowText(edit,L"실습 수업 했어");save();
    s=agenda(day);assert(read_item(s,&r) && r.done && r.alerted);sqlite3_finalize(s);
    DestroyWindow(mainwin);sqlite3_close(db);
    puts("PASS: time selector, repeat control, duplicate input, reminder popup and completion command.");
}
