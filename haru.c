#define UNICODE
#define _UNICODE
#include "store.h"
#include <commctrl.h>
#include <shlobj.h>
#include <wctype.h>
#include <stdio.h>

#pragma comment(lib,"comctl32")
#pragma comment(lib,"shell32")
#pragma comment(lib,"ole32")
#pragma comment(lib,"winsqlite3")
#pragma comment(linker,"/manifestdependency:\"type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")

enum { ID_CALENDAR=11, TITLE, TIMESEL, KIND, REPEAT, SAVE, LIST, TOGGLE, TODAY, REMOVE };
static HWND datefield,monthname,days[42],views[100];
static int groups[100],used,group,form;
static DWORD marked; static int offset,limit;
static void page(int n);
static HWND mainwin,cal,edit,timebox,kind,weekly,list,heading,summary,status;
static HFONT normal,strong,large;
static COLORREF paper=RGB(246,248,245),ink=RGB(28,57,49);
static HBRUSH paperbrush;
static BOOL demo, busy;
static wchar_t lastday[16];
static void iso(SYSTEMTIME t,wchar_t *dst) {
    swprintf_s(dst,16,L"%04u-%02u-%02u",t.wYear,t.wMonth,t.wDay);
}
static HWND control(const wchar_t *cls,const wchar_t *txt,DWORD style,int id,int x,int y,int w,int h,HFONT font) {
    HWND c=CreateWindowExW(0,cls,txt,WS_CHILD|WS_VISIBLE|style,x,y,w,h,mainwin,(HMENU)(INT_PTR)id,NULL,NULL);
    views[used]=c;groups[used++]=group;
    SendMessage(c,WM_SETFONT,(WPARAM)font,TRUE);
    return c;
}
static HWND caption(const wchar_t *txt,int x,int y,int w,int h,HFONT f) {
    return control(L"STATIC",txt,SS_LEFT,0,x,y,w,h,f);
}
static SYSTEMTIME selected(void) {
    SYSTEMTIME t={0}; MonthCal_GetCurSel(cal,&t); return t;
}
static void feedback(const wchar_t *s) { SetWindowText(status,s); }
static void marked_days(SYSTEMTIME start,int months,MONTHDAYSTATE *marks) {
    // Expand each weekly rule only over the months currently visible.
    for(int i=0;i<months;i++){
        wchar_t day[16]; start.wDay=1; iso(start,day);
        const char *sql="WITH RECURSIVE days(d) AS (SELECT ?1 UNION ALL SELECT date(d,'+1 day') "
            "FROM days WHERE d<date(?1,'+1 month','-1 day')) SELECT strftime('%d',d) FROM days "
            "WHERE EXISTS(SELECT 1 FROM events WHERE start=d OR (weekly AND start<=d AND "
            "strftime('%w',start)=strftime('%w',d)))";
        sqlite3_stmt *s=NULL; marks[i]=0;
        if(sqlite3_prepare_v2(db,sql,-1,&s,NULL)==SQLITE_OK){
            sqlite3_bind_text16(s,1,day,-1,SQLITE_TRANSIENT);
            while(sqlite3_step(s)==SQLITE_ROW)marks[i]|=1UL<<(sqlite3_column_int(s,0)-1);
        }
        sqlite3_finalize(s);
        if(++start.wMonth==13){start.wMonth=1;++start.wYear;}
    }
}
static void refresh(void) {
    SYSTEMTIME t=selected();
    wchar_t day[16],buf[180]; iso(t,day);
    swprintf_s(buf,180,L"%u월 %u일의 일정",t.wMonth,t.wDay); SetWindowText(heading,buf);
    ListView_DeleteAllItems(list);
    sqlite3_stmt *s=agenda(day);
    Item r; int total=0,done=0;
    while(read_item(s,&r)) {
        wchar_t clock[16]=L"종일";
        if(r.minute>=0) swprintf_s(clock,16,L"%02d:%02d",r.minute/60,r.minute%60);
        LVITEM row={0}; row.mask=LVIF_TEXT|LVIF_PARAM; row.iItem=total++; row.pszText=clock; row.lParam=r.id;
        int i=ListView_InsertItem(list,&row);
        ListView_SetItemText(list,i,1,r.title);
        ListView_SetItemText(list,i,2,r.task?L"할 일":L"일정");
        ListView_SetItemText(list,i,3,r.weekly?L"매주":L"한 번");
        ListView_SetItemText(list,i,4,r.done?L"완료":L"예정"); done+=r.done;
    }
    sqlite3_finalize(s);
    swprintf_s(buf,180,L"전체 %d건   ·   남은 항목 %d건   ·   완료 %d건",total,total-done,done);
    SetWindowText(summary,buf);
    SYSTEMTIME first=t; first.wDay=1; FILETIME f; SystemTimeToFileTime(&first,&f); FileTimeToSystemTime(&f,&first);
    offset=(first.wDayOfWeek+6)%7;
    static const int lengths[]={31,28,31,30,31,30,31,31,30,31,30,31};
    limit=lengths[t.wMonth-1]+(t.wMonth==2 && t.wYear%4==0 && (t.wYear%100!=0||t.wYear%400==0));
    marked_days(first,1,&marked);
    swprintf_s(buf,180,L"%u년  %u월",t.wYear,t.wMonth);SetWindowText(monthname,buf);
    for(int i=0;i<42;i++){InvalidateRect(days[i],NULL,TRUE);}

}
static void trim(wchar_t *s) {
    wchar_t *p=s; while(iswspace(*p)) ++p;
    memmove(s,p,(wcslen(p)+1)*sizeof(*s));
    size_t n=wcslen(s); while(n && iswspace(s[n-1])) s[--n]=0;
}
static int completed_phrase(wchar_t *s) {
    const wchar_t *tails[]={L" 완료했어요",L" 완료했어",L" 끝냈어",L" 했습니다",L"했어요",L"했어",L"했음",L" 완료"};
    for(int i=0;i<ARRAYSIZE(tails);++i) {
        size_t n=wcslen(s),k=wcslen(tails[i]);
        if(n>k && !wcscmp(s+n-k,tails[i])) { s[n-k]=0; trim(s); return 1; }
    }
    return 0;
}
// A relative date at the beginning overrides the selected calendar day.
static void relative_day(wchar_t *title,SYSTEMTIME *t) {
    const wchar_t *prefix[]={L"오늘 ",L"내일 ",L"모레 "};
    for(int i=0;i<3;++i) if(!wcsncmp(title,prefix[i],3)) {
        GetLocalTime(t); FILETIME ft; SystemTimeToFileTime(t,&ft);
        ULARGE_INTEGER ticks; ticks.LowPart=ft.dwLowDateTime; ticks.HighPart=ft.dwHighDateTime;
        ticks.QuadPart+=(ULONGLONG)i*864000000000ULL;
        ft.dwLowDateTime=ticks.LowPart; ft.dwHighDateTime=ticks.HighPart; FileTimeToSystemTime(&ft,t);
        memmove(title,title+3,(wcslen(title+3)+1)*sizeof(*title)); trim(title); return;
    }
}
static int selection_id(void) {
    LVITEM r={0}; r.mask=LVIF_PARAM; r.iItem=ListView_GetNextItem(list,-1,LVNI_SELECTED);
    return r.iItem>=0 && ListView_GetItem(list,&r)?(int)r.lParam:0;
}
// Accept a leading Korean hour or a 24-hour clock as an optional shortcut.
static int time_prefix(wchar_t *text,int *minute) {
    wchar_t *p=text,*end; int pm=-1;
    if(!wcsncmp(p,L"오전",2)||!wcsncmp(p,L"오후",2)){pm=p[1]==L'후';p+=2;while(*p==L' ')++p;}
    if(!iswdigit(*p)) return 1;
    long h=wcstol(p,&end,10),m=0;
    if(*end==L':'){
        p=end+1;if(!iswdigit(*p))return 0;m=wcstol(p,&end,10);
    }else if(*end==L'시'){
        ++end;while(*end==L' ')++end;
        if(*end==L'반'){m=30;++end;}
        else if(iswdigit(*end)){p=end;long v=wcstol(p,&p,10);if(*p==L'분'){m=v;end=p+1;}}
    }else return 1;
    if(h>23||m>59||(pm>=0&&(h<1||h>12)))return 0;
    if(pm>=0) h=h%12+12*pm;
    if(*end==L'에')++end;
    *minute=(int)(60*h+m);
    memmove(text,end,(wcslen(end)+1)*sizeof(*text));trim(text);return 1;
}
static BOOL draft,ready;
static BOOL pending(void){return !sqlite3_get_autocommit(db);}
static BOOL begin_changes(void){
    if(pending() || sqlite3_exec(db,"BEGIN",NULL,NULL,NULL)==SQLITE_OK)return TRUE;
    feedback(L"변경을 시작하지 못했습니다.");return FALSE;
}
static BOOL flush_changes(void){
    if(!pending() || sqlite3_exec(db,"COMMIT",NULL,NULL,NULL)==SQLITE_OK)return TRUE;
    feedback(L"저장하지 못했습니다. 다시 시도하세요.");return FALSE;
}
static void remember_day(const wchar_t *day){
    sqlite3_stmt *s=NULL;
    if(sqlite3_prepare_v2(db,"INSERT OR REPLACE INTO view_settings VALUES(1,?)",-1,&s,NULL)==SQLITE_OK){
        sqlite3_bind_text16(s,1,day,-1,SQLITE_TRANSIENT);sqlite3_step(s);
    }
    sqlite3_finalize(s);
}
static void toggle(void) {
    int id=selection_id(); if(!id){feedback(L"완료 상태를 바꿀 항목을 선택하세요.");return;}
    wchar_t day[16]; iso(selected(),day); sqlite3_stmt *s=agenda(day); Item r;
    int found=0;
    while(read_item(s,&r)) if(r.id==id){found=1;break;}
    sqlite3_finalize(s);
    if(!found || !begin_changes())return;
    if(!record_state(id,day,!r.done,r.alerted)) feedback(L"저장하지 못했습니다.");
    else feedback(r.done?L"선택한 날짜의 완료를 취소했습니다.":L"선택한 날짜의 항목을 완료했습니다.");
    refresh();
}
static void remove_item(void) {
    int id=selection_id();
    if(!id){feedback(L"삭제할 항목을 선택하세요.");return;}
    if(MessageBox(mainwin,L"이 항목을 삭제할까요? 반복 항목은 모든 날짜에서 삭제됩니다.",
        L"일정 삭제",MB_YESNO|MB_DEFBUTTON2|MB_ICONQUESTION)!=IDYES)return;
    if(!begin_changes())return;
    char query[200];
    sprintf_s(query,sizeof(query),"SAVEPOINT deletion;DELETE FROM states WHERE id=%d;DELETE FROM events WHERE id=%d;RELEASE deletion;",id,id);
    if(sqlite3_exec(db,query,NULL,NULL,NULL)!=SQLITE_OK){
        sqlite3_exec(db,"ROLLBACK TO deletion; RELEASE deletion",NULL,NULL,NULL);feedback(L"삭제하지 못했습니다.");
    } else feedback(L"항목을 삭제했습니다.");
    refresh();
}
static BOOL save(void) {
    wchar_t title[161],day[16]; GetWindowText(edit,title,161); trim(title);
    SYSTEMTIME t={0},clock={0}; DateTime_GetSystemtime(datefield,&t); relative_day(title,&t); iso(t,day);
    int minute=DateTime_GetSystemtime(timebox,&clock)==GDT_VALID?clock.wHour*60+clock.wMinute:-1;
    if(!time_prefix(title,&minute)){feedback(L"입력한 시각의 시와 분을 확인하세요.");return FALSE;}
    int complete=completed_phrase(title);
    if(!*title){feedback(L"일정 또는 할 일의 이름을 입력하세요.");return FALSE;}
    int repeat=SendMessage(weekly,BM_GETCHECK,0,0)==BST_CHECKED;
    int task=(int)SendMessage(kind,CB_GETCURSEL,0,0);
    int matches=0, duplicate=0; Item r,match={0};
    sqlite3_stmt *s=agenda(day);
    while(read_item(s,&r)) if(!_wcsicmp(r.title,title)) {
        ++matches; match=r;
        if(r.minute==minute && r.task==task) duplicate=1;
    }
    sqlite3_finalize(s);
    MonthCal_SetCurSel(cal,&t);
    BOOL accepted=FALSE;
    const wchar_t *msg;
    if(complete && matches>1) msg=L"같은 이름이 여러 개입니다. 목록에서 항목을 선택해 완료하세요.";
    else if(complete && !matches) msg=L"이 날짜에 같은 이름의 항목이 없습니다. 이름과 날짜를 확인하세요.";
    else if(complete && match.done) msg=L"이미 완료한 항목입니다.";
    else if(complete) msg=(accepted=record_state(match.id,day,1,match.alerted))?L"이 날짜의 항목을 완료했습니다.":L"저장하지 못했습니다.";
    else if(duplicate) msg=L"선택한 날짜와 시간에 이미 입력한 항목입니다.";
    else if(add_item(day,title,minute,repeat,task)) {
        msg=repeat?L"등록했습니다. 매주 같은 요일과 시간에 표시됩니다.":L"등록했습니다.";
        accepted=TRUE;
    } else msg=L"저장하지 못했습니다.";
    if(accepted){remember_day(day);if(!flush_changes())return FALSE;SetWindowText(edit,L"");draft=FALSE;page(0);}
    refresh(); feedback(msg);return accepted;
}
static void reminders(void) {
    if(busy || demo) return;
    SYSTEMTIME now; GetLocalTime(&now); wchar_t day[16],view[16]; iso(now,day); iso(selected(),view);
    if(wcscmp(lastday,day) && !wcscmp(lastday,view)){MonthCal_SetCurSel(cal,&now);refresh();}
    wcscpy_s(lastday,16,day);
    sqlite3_stmt *s=agenda(day); Item r; int found=0;
    while(read_item(s,&r)) if(!r.done && !r.alerted && (r.minute<0?540:r.minute)<=now.wHour*60+now.wMinute) {found=1;break;}
    sqlite3_finalize(s);
    if(found) {
        busy=TRUE;
        MessageBox(mainwin,r.title,L"하루비서  ·  오늘의 알림",MB_OK|MB_ICONINFORMATION|MB_SETFOREGROUND|MB_TOPMOST);
        if(!record_state(r.id,day,r.done,1)) feedback(L"알림 확인 상태를 저장하지 못했습니다.");
        busy=FALSE;
    }
}
static void build(void) {
    group=2;
    caption(L"하루비서",32,18,220,52,large);
    control(L"BUTTON",L"캘린더",BS_OWNERDRAW|WS_TABSTOP,80,572,25,118,40,strong);
    control(L"BUTTON",L"+ 새 일정",BS_OWNERDRAW|WS_TABSTOP,81,702,25,135,40,strong);
    group=0;
    cal=control(MONTHCAL_CLASS,L"",0,ID_CALENDAR,0,0,1,1,normal);
    monthname=caption(L"",32,117,245,40,large);
    control(L"BUTTON",L"‹",BS_OWNERDRAW|WS_TABSTOP,82,293,115,40,38,strong);
    control(L"BUTTON",L"›",BS_OWNERDRAW|WS_TABSTOP,83,340,115,40,38,strong);
    const wchar_t *wd[]={L"월",L"화",L"수",L"목",L"금",L"토",L"일"};
    for(int i=0;i<7;i++)caption(wd[i],49+i*51,185,32,26,normal);
    for(int i=0;i<42;i++)days[i]=control(L"BUTTON",L"",BS_OWNERDRAW|WS_TABSTOP,100+i,32+i%7*51,220+i/7*46,46,42,normal);
    control(L"BUTTON",L"오늘로 이동",BS_OWNERDRAW|WS_TABSTOP,TODAY,32,515,140,36,normal);
    caption(L"●  일정이 있는 날",196,525,194,26,normal);
    heading=caption(L"",420,117,416,42,large);
    summary=caption(L"",421,174,416,30,normal);
    list=control(WC_LISTVIEW,L"",WS_TABSTOP|LVS_REPORT|LVS_SINGLESEL|LVS_SHOWSELALWAYS,LIST,420,220,418,274,normal);
    ListView_SetExtendedListViewStyle(list,LVS_EX_FULLROWSELECT|LVS_EX_DOUBLEBUFFER);
    const wchar_t *names[]={L"시간",L"일정",L"종류",L"반복",L"상태"};
    int widths[]={58,178,60,52,51};
    for(int i=0;i<5;i++){LVCOLUMN c={0};c.mask=LVCF_WIDTH|LVCF_TEXT;c.cx=widths[i];c.pszText=(LPWSTR)names[i];ListView_InsertColumn(list,i,&c);}
    control(L"BUTTON",L"삭제",BS_OWNERDRAW|WS_TABSTOP,REMOVE,626,515,70,36,normal);
    control(L"BUTTON",L"완료 / 취소",BS_OWNERDRAW|WS_TABSTOP,TOGGLE,704,515,134,36,normal);
    group=1;
    caption(L"새 일정",92,105,500,48,large);
    caption(L"일정 이름",94,180,300,26,strong);
    edit=control(L"EDIT",L"",WS_BORDER|WS_TABSTOP|ES_AUTOHSCROLL,TITLE,94,216,678,39,normal);
    SendMessage(edit,EM_SETLIMITTEXT,160,0);SendMessage(edit,EM_SETCUEBANNER,TRUE,(LPARAM)L"예: 자료구조 수업");
    caption(L"등록 날짜",94,285,300,28,strong);
    datefield=control(DATETIMEPICK_CLASS,L"",WS_TABSTOP,88,94,323,312,39,normal);
    DateTime_SetFormat(datefield,L"yyyy-MM-dd");
    caption(L"시간",454,285,300,28,strong);
    timebox=control(DATETIMEPICK_CLASS,L"",WS_TABSTOP|DTS_TIMEFORMAT|DTS_SHOWNONE|DTS_UPDOWN,TIMESEL,454,323,318,39,normal);
    DateTime_SetFormat(timebox,L"HH':'mm");DateTime_SetSystemtime(timebox,GDT_NONE,NULL);
    caption(L"일정 종류",94,390,320,30,strong);
    kind=control(WC_COMBOBOX,L"",CBS_DROPDOWNLIST|WS_TABSTOP,KIND,94,429,312,100,normal);
    SendMessage(kind,CB_ADDSTRING,0,(LPARAM)L"일정");SendMessage(kind,CB_ADDSTRING,0,(LPARAM)L"할 일");SendMessage(kind,CB_SETCURSEL,0,0);
    weekly=control(L"BUTTON",L"매주 같은 요일에 반복",BS_AUTOCHECKBOX|WS_TABSTOP,REPEAT,454,422,318,40,normal);
    control(L"BUTTON",L"일정 저장",BS_OWNERDRAW|WS_TABSTOP,SAVE,607,510,165,44,strong);
    group=0;control(L"BUTTON",L"변경 저장",BS_OWNERDRAW|WS_TABSTOP,89,450,515,146,36,normal);
    group=2;status=caption(L"",32,596,790,32,normal);
    page(0);
    SYSTEMTIME t; GetLocalTime(&t); iso(t,lastday);
    if(demo) {
        add_item(lastday,L"자료구조 수업",600,1,0); add_item(lastday,L"팀 프로젝트 회의",840,0,0);
        add_item(lastday,L"실습 보고서 제출",1020,0,1); record_state(3,lastday,1,0);
    }
    sqlite3_exec(db,"CREATE TABLE IF NOT EXISTS view_settings(id INTEGER PRIMARY KEY,day TEXT)",NULL,NULL,NULL);
    sqlite3_stmt *pref=NULL;
    if(sqlite3_prepare_v2(db,"SELECT day FROM view_settings WHERE id=1",-1,&pref,NULL)==SQLITE_OK && sqlite3_step(pref)==SQLITE_ROW){
        int y,m,d;if(sscanf_s((const char*)sqlite3_column_text(pref,0),"%d-%d-%d",&y,&m,&d)==3){SYSTEMTIME last={0};last.wYear=y;last.wMonth=m;last.wDay=d;MonthCal_SetCurSel(cal,&last);}
    }
    sqlite3_finalize(pref);ready=TRUE;
    refresh(); SetTimer(mainwin,1,5000,NULL);
}
static void page(int n){
    form=n;
    for(int i=0;i<used;i++)ShowWindow(views[i],views[i]!=cal&&(groups[i]==2||groups[i]==n)?SW_SHOW:SW_HIDE);
    feedback(n?L"시간을 선택하지 않으면 오전 9시에 알려드립니다.":L"날짜를 선택하면 그날의 일정을 볼 수 있습니다.");
    InvalidateRect(mainwin,NULL,TRUE);
    if(n)SetFocus(edit);
}
static void draw_button(DRAWITEMSTRUCT *d){
    int id=d->CtlID;BOOL cell=id>=100&&id<142;
    int day=id-99-offset;SYSTEMTIME t=selected();
    BOOL active=cell?day==t.wDay:id==SAVE||(id==80&&!form)||(id==81&&form);
    HDC dc=d->hDC;RECT r=d->rcItem;
    COLORREF fill=active?RGB(37,91,80):cell?paper:RGB(222,234,227);
    HBRUSH brush=CreateSolidBrush(fill);FillRect(dc,&r,brush);DeleteObject(brush);
    if(cell&&(day<1||day>limit))return;
    wchar_t txt[64];if(cell)swprintf_s(txt,64,L"%d",day);else GetWindowText(d->hwndItem,txt,64);
    SelectObject(dc,cell?strong:normal);SetBkMode(dc,TRANSPARENT);SetTextColor(dc,active?RGB(255,255,255):ink);
    DrawText(dc,txt,-1,&r,DT_CENTER|DT_VCENTER|DT_SINGLELINE);
    if(cell&&(marked&(1UL<<(day-1)))){RECT dot={20,35,26,38};brush=CreateSolidBrush(active?RGB(244,211,135):RGB(27,123,91));FillRect(dc,&dot,brush);DeleteObject(brush);}
    if(d->itemState&ODS_FOCUS)DrawFocusRect(dc,&r);
}
static LRESULT CALLBACK proc(HWND h,UINT m,WPARAM w,LPARAM l) {
    switch(m) {
    case WM_CREATE: mainwin=h; build(); return 0;
    case WM_CTLCOLORSTATIC: SetTextColor((HDC)w,ink);SetBkColor((HDC)w,paper);return (LRESULT)paperbrush;
    case WM_DRAWITEM:draw_button((DRAWITEMSTRUCT*)l);return TRUE;
    case WM_CLOSE:
        if(draft || pending()){
            int answer=MessageBox(h,L"수정된 일정이 있습니다. 저장하시겠습니까?",L"하루비서 · 저장 확인",MB_YESNOCANCEL|MB_ICONQUESTION);
            if(answer==IDCANCEL)return 0;
            if(answer==IDYES){
                if(draft){page(1);if(!save())return 0;}
                else if(!flush_changes())return 0;
            }
            if(answer==IDNO && pending())sqlite3_exec(db,"ROLLBACK",NULL,NULL,NULL);
        }
        DestroyWindow(h);return 0;
    case WM_COMMAND:
        if(ready && ((LOWORD(w)==TITLE && HIWORD(w)==EN_CHANGE) || (LOWORD(w)==KIND && HIWORD(w)==CBN_SELCHANGE) || LOWORD(w)==REPEAT))draft=TRUE;
        if(LOWORD(w)>=100 && LOWORD(w)<142){int day=LOWORD(w)-99-offset;if(day>=1&&day<=limit){SYSTEMTIME t=selected();t.wDay=day;MonthCal_SetCurSel(cal,&t);refresh();}return 0;}
        switch(LOWORD(w)){
        case 89:if(draft){page(1);save();}else if(flush_changes())feedback(L"변경 사항을 저장했습니다.");break;
        case 80:page(0);break;
        case 81:page(1);break;
        case 82:case 83:{SYSTEMTIME t=selected();int m=t.wMonth+(LOWORD(w)==82?-1:1);if(m==0){m=12;t.wYear--;}if(m==13){m=1;t.wYear++;}t.wMonth=m;t.wDay=1;MonthCal_SetCurSel(cal,&t);refresh();break;}
        case TODAY:{SYSTEMTIME t;GetLocalTime(&t);MonthCal_SetCurSel(cal,&t);refresh();break;}
        case SAVE:save();break;
        case TOGGLE:toggle();break;
        case REMOVE:remove_item();break;
        }return 0;
    case WM_NOTIFY:
        if(ready && (((NMHDR*)l)->hwndFrom==datefield || ((NMHDR*)l)->hwndFrom==timebox) && ((NMHDR*)l)->code==DTN_DATETIMECHANGE)draft=TRUE;
        if(((NMHDR*)l)->idFrom==ID_CALENDAR && ((NMHDR*)l)->code==MCN_GETDAYSTATE){
            NMDAYSTATE *req=(NMDAYSTATE*)l;marked_days(req->stStart,req->cDayState,req->prgDayState);return 0;
        }
        if(((NMHDR*)l)->idFrom==ID_CALENDAR && ((NMHDR*)l)->code==MCN_SELCHANGE && list){refresh();feedback(L"선택한 날짜의 일정을 표시합니다.");}
        return 0;
    case WM_TIMER:reminders();return 0;
    case WM_DESTROY:PostQuitMessage(0);return 0;
    }
    return DefWindowProc(h,m,w,l);
}
int WINAPI wWinMain(HINSTANCE instance,HINSTANCE previous,LPWSTR args,int show) {
    demo=!wcscmp(args,L"--demo");
    HANDLE lock=CreateMutex(NULL,FALSE,demo?L"HaruAssistantDemoV2":L"HaruAssistantLocalV2");
    if(GetLastError()==ERROR_ALREADY_EXISTS){MessageBox(NULL,L"하루비서가 이미 실행 중입니다.",L"하루비서",MB_OK);return 0;}
    wchar_t path[MAX_PATH]=L":memory:";
    if(!demo){
        if(FAILED(SHGetFolderPath(NULL,CSIDL_LOCAL_APPDATA,NULL,0,path)))return 1;
        if(wcscat_s(path,MAX_PATH,L"\\HaruAssistant"))return 1;
        CreateDirectory(path,NULL);
        if(wcscat_s(path,MAX_PATH,L"\\calendar.db"))return 1;
    }
    if(!open_store(path)){MessageBox(NULL,L"일정 저장소를 열 수 없습니다.",L"하루비서",MB_OK);return 1;}
    INITCOMMONCONTROLSEX cc={sizeof(cc),ICC_DATE_CLASSES|ICC_LISTVIEW_CLASSES};InitCommonControlsEx(&cc);
    paperbrush=CreateSolidBrush(paper);
    normal=CreateFont(-16,0,0,0,400,0,0,0,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"맑은 고딕");
    strong=CreateFont(-20,0,0,0,700,0,0,0,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"맑은 고딕");
    large=CreateFont(-35,0,0,0,700,0,0,0,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"맑은 고딕");
    WNDCLASS cls={0};cls.lpfnWndProc=proc;cls.hInstance=instance;cls.hCursor=LoadCursor(NULL,IDC_ARROW);
    cls.hbrBackground=paperbrush;cls.lpszClassName=L"HaruCalendar";RegisterClass(&cls);
    DWORD flags=WS_OVERLAPPED|WS_CAPTION|WS_SYSMENU|WS_MINIMIZEBOX;
    RECT bounds={0,0,866,640};AdjustWindowRect(&bounds,flags,FALSE);
    HWND h=CreateWindow(cls.lpszClassName,demo?L"하루비서 · 시연":L"하루비서",flags,CW_USEDEFAULT,CW_USEDEFAULT,
        bounds.right-bounds.left,bounds.bottom-bounds.top,NULL,NULL,instance,NULL);
    ShowWindow(h,show);
    MSG msg;
    while(GetMessage(&msg,NULL,0,0)>0){
        if(msg.message==WM_KEYDOWN && msg.wParam==VK_RETURN && GetFocus()==edit){save();continue;}
        if(!IsDialogMessage(h,&msg)){TranslateMessage(&msg);DispatchMessage(&msg);}
    }
    sqlite3_close(db); CloseHandle(lock); return 0;
}
