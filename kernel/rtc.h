#ifndef RTC_H
#define RTC_H
#include <stdint.h>
typedef struct {
    uint8_t hours, minutes, seconds;
} rtc_time_t;
void rtc_get_time(rtc_time_t* t);
#endif
