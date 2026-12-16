#include <process.h>
#include <ctime>
inline tm *localtime_r(const time_t *t, tm *value) {return localtime_s(value, t)==0?value:nullptr;}
