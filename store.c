#include "store.h"

sqlite3 *db;
int open_store(const wchar_t *path) {
    if (sqlite3_open16(path, &db) != SQLITE_OK) return 0;
    sqlite3_busy_timeout(db, 2000);
    return sqlite3_exec(db,
        "CREATE TABLE IF NOT EXISTS events(id INTEGER PRIMARY KEY,start TEXT,title TEXT,"
        "minute INTEGER,weekly INTEGER,task INTEGER);"
        "CREATE TABLE IF NOT EXISTS states(id INTEGER,day TEXT,done INTEGER,alerted INTEGER,"
        "PRIMARY KEY(id,day));", NULL,NULL,NULL)==SQLITE_OK;
}

static void bind_text(sqlite3_stmt *s,int n,const wchar_t *v) {
    sqlite3_bind_text16(s,n,v,-1,SQLITE_TRANSIENT);
}

int add_item(const wchar_t *day,const wchar_t *title,int minute,int weekly,int task) {
    sqlite3_stmt *s=NULL;
    if(sqlite3_prepare_v2(db,"INSERT INTO events(start,title,minute,weekly,task) VALUES(?,?,?,?,?)",-1,&s,NULL)!=SQLITE_OK) return 0;
    bind_text(s,1,day); bind_text(s,2,title);
    sqlite3_bind_int(s,3,minute); sqlite3_bind_int(s,4,weekly); sqlite3_bind_int(s,5,task);
    int ok=sqlite3_step(s)==SQLITE_DONE;
    sqlite3_finalize(s);
    return ok;
}

sqlite3_stmt *agenda(const wchar_t *day) {
    const char *sql="SELECT e.id,title,minute,weekly,task,coalesce(done,0),coalesce(alerted,0) "
        "FROM events e LEFT JOIN states s ON s.id=e.id AND s.day=?1 "
        "WHERE start=?1 OR (weekly AND start<=?1 AND strftime('%w',start)=strftime('%w',?1)) "
        "ORDER BY minute<0,minute,e.id";
    sqlite3_stmt *s=NULL;
    if(sqlite3_prepare_v2(db,sql,-1,&s,NULL)!=SQLITE_OK) return NULL;
    bind_text(s,1,day);
    return s;
}

int read_item(sqlite3_stmt *s,Item *r) {
    if(!s || sqlite3_step(s)!=SQLITE_ROW) return 0;
    r->id=sqlite3_column_int(s,0);
    wcsncpy_s(r->title,161,sqlite3_column_text16(s,1),_TRUNCATE);
    r->minute=sqlite3_column_int(s,2); r->weekly=sqlite3_column_int(s,3);
    r->task=sqlite3_column_int(s,4); r->done=sqlite3_column_int(s,5); r->alerted=sqlite3_column_int(s,6);
    return 1;
}

int record_state(int id,const wchar_t *day,int done,int alerted) {
    sqlite3_stmt *s=NULL;
    if(sqlite3_prepare_v2(db,"INSERT OR REPLACE INTO states VALUES(?,?,?,?)",-1,&s,NULL)!=SQLITE_OK) return 0;
    sqlite3_bind_int(s,1,id); bind_text(s,2,day); sqlite3_bind_int(s,3,done); sqlite3_bind_int(s,4,alerted);
    int ok=sqlite3_step(s)==SQLITE_DONE;
    sqlite3_finalize(s);
    return ok;
}
