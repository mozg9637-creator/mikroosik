#ifndef BBBD_H
#define BBBD_H
// Программы Manjo (.bbbd): встроенные при сборке (папка programs/) и
// сохранённые пользователем на диск (команда write / Notepad-слоты fs.c).
int         bbbd_builtin_count_get(void);
const char* bbbd_builtin_name(int i);
// Загружает программу: сначала с диска (fs), затем из встроенных.
// Возвращает длину или -1.
int         bbbd_load(const char* name, char* buf, int max_len);
#endif
