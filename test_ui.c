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
static int choice;
static VOID CALLBACK answer_close(HWND h,UINT m,UINT_PTR timer,DWORD t){
    HWND dlg=FindWindowW(L"#32770",L"하루비서 · 저장 확인");
    if(dlg && GetWindow(dlg,GW_OWNER)==mainwin){
        KillTimer(NULL,timer);PostMessage(dlg,WM_COMMAND,choice,0);
    }
}
static void close_with(int answer){
    choice=answer;SetTimer(NULL,0,50,answer_close);SendMessage(mainwin,WM_CLOSE,0,0);
}
int main(void) {
    wchar_t tmp[MAX_PATH],file[MAX_PATH];
    GetTempPathW(MAX_PATH,tmp);GetTempFileNameW(tmp,L"hr_",0,file);
    assert(open_store(file));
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
    SetWindowText(edit,L"저장 검증");close_with(IDCANCEL);assert(IsWindow(mainwin) && draft);
    close_with(IDYES);assert(!IsWindow(mainwin));sqlite3_close(db);
    MSG quit;while(PeekMessage(&quit,NULL,WM_QUIT,WM_QUIT,PM_REMOVE)){}
    assert(open_store(file));used=0;ready=FALSE;group=0;list=NULL;
    assert(CreateWindow(wc.lpszClassName,L"Restart test",WS_OVERLAPPEDWINDOW,0,0,900,700,NULL,NULL,wc.hInstance,NULL));
    assert(ListView_GetItemCount(list)==2);
    ListView_SetItemState(list,0,LVIS_SELECTED,LVIS_SELECTED);toggle();assert(pending());
    SetWindowText(edit,L"버릴 일정");close_with(IDNO);assert(!IsWindow(mainwin));sqlite3_close(db);
    assert(open_store(file));s=agenda(day);
    assert(read_item(s,&r) && r.done);assert(read_item(s,&r) && !wcscmp(r.title,L"저장 검증"));
    assert(!read_item(s,&r));sqlite3_finalize(s);sqlite3_close(db);DeleteFileW(file);
    puts("PASS: exit Cancel, Save, reopen persisted calendar, Discard edits and draft.");
    puts("PASS: time selector, repeat control, duplicate input, reminder popup and completion command.");
}
