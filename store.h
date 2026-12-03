#pragma once
#include <windows.h>
#include <winsqlite/winsqlite3.h>
#include <wchar.h>

typedef struct {
    int id, minute, weekly, task, done, alerted;
    wchar_t title[161];
} Item;

extern sqlite3 *db;
int open_store(const wchar_t *path);
int add_item(const wchar_t *day, const wchar_t *title, int minute, int weekly, int task);
sqlite3_stmt *agenda(const wchar_t *day);
int read_item(sqlite3_stmt *s, Item *item);
int record_state(int id, const wchar_t *day, int done, int alerted);
