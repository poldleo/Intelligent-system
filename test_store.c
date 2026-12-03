#include "store.h"
#include <assert.h>
#include <stdio.h>

static int count(const wchar_t *day,int expected_done) {
    sqlite3_stmt *s=agenda(day); Item r; int n=0,done=0;
    while(read_item(s,&r)){n++; done+=r.done;}
    sqlite3_finalize(s); assert(done==expected_done); return n;
}
int main(void) {
    assert(open_store(L":memory:"));
    assert(add_item(L"2026-12-03",L"자료구조",600,1,0));
    assert(add_item(L"2026-12-03",L"보고서 제출",-1,0,1));
    assert(count(L"2026-11-26",0)==0);
    assert(count(L"2026-12-03",0)==2);
    assert(count(L"2026-12-04",0)==0);
    assert(count(L"2026-12-10",0)==1);
    assert(record_state(1,L"2026-12-03",1,1));
    assert(count(L"2026-12-03",1)==2);
    assert(count(L"2027-01-07",0)==1);
    assert(record_state(1,L"2026-12-03",0,1));
    sqlite3_stmt *s=agenda(L"2026-12-03"); Item r;
    assert(read_item(s,&r) && r.id==1 && !r.done && r.alerted);
    assert(read_item(s,&r) && r.minute==-1 && !r.alerted);
    sqlite3_finalize(s);sqlite3_close(db);
    puts("PASS: weekly dates, one-time events, occurrence state, undo, alert state, ordering.");
}
