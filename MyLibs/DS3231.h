#include <stdint.h>
#include <stdbool.h>
#include "stm32f1xx_hal.h"
#include <string.h>
#include <stdio.h>
#include <stdlib.h>

/*********************************** РЕГИСТРЫ DS3231 ***********************************/ 

#define DS3231_SECONDS 0x00 
#define DS3231_MINUTES 0x01 
#define DS3231_HOURS 0x02 
#define DS3231_DAY 0x03 
#define DS3231_DATE 0x04 
#define DS3231_MONTH 0x05 
#define DS3231_YEAR 0x06 

#define DS3231_A1_SECONDS 0x07 
#define DS3231_A1_MINUTES 0x08 
#define DS3231_A1_HOURS 0x09 
#define DS3231_A1_DATE 0x0A 

#define DS3231_A2_MINUTES 0x0B 
#define DS3231_A2_HOURS 0x0C 
#define DS3231_A2_DATE 0x0D 

#define DS3231_CONTROL 0x0E 
#define DS3231_CONTROL_STAT 0x0F 
#define DS3231_AGING_OFFSET 0x10 
#define DS3231_HSB_TEMP 0x11 
#define DS3231_LSB_TEMP 0x12

/*********************************** МАСКИ И ФЛАГИ DS3231 ***********************************/ 
#define DS3231_FLAG_1224 		(1 << 6)
#define DS3231_FLAG_AMPM 		(1 << 5)		//(0 - AM, 1 - PM)
#define DS3231_FLAG_CENTURY (1 << 7)

#define DS3231_FLAG_A1M1				(1 << 7)
#define DS3231_FLAG_A1M2				(1 << 7)
#define DS3231_FLAG_A1M3				(1 << 7)
#define DS3231_FLAG_A1M4				(1 << 7)

#define DS3231_FLAG_A2M2				(1 << 7)
#define DS3231_FLAG_A2M3				(1 << 7)
#define DS3231_FLAG_A2M4				(1 << 7)
/*
Table 2. Alarm Mask Bits
DY/DT ALARM 1 REGISTER MASK BITS (BIT 7) 	ALARM RATE
			A1M4 A1M3 A1M2 A1M1
X 			1 	1 		1 	1		 								Alarm once per second
X 			1 	1 		1 	0 									Alarm when seconds match
X 			1 	1 		0 	0 									Alarm when minutes and seconds match
X 			1 	0 		0 	0 									Alarm when hours, minutes, and seconds match
0 			0 	0 		0 	0 									Alarm when date, hours, minutes, and seconds match
1 			0 	0 		0 	0 									Alarm when day, hours, minutes, and seconds match
DY/DT ALARM 2 REGISTER MASK BITS (BIT 7) 	ALARM RATE
			A2M4 A2M3 A2M2 
X 			1 	1 		1 		 									Alarm once per minute (00 seconds of every minute)
X 			1 	1 		0 		 									Alarm when minutes match
X 			1 	0 		0 		 									Alarm when hours, minutes match
0 			0 	0 		0 											Alarm when date, hours, minutes match
1 			0 	0 		0 											Alarm when day, hours, minutes match
*/
#define DS3231_FLAG_A1F (1 << 0)
#define DS3231_FLAG_A2F (1 << 1)

#define DS3231_FLAG_A1IE (1 << 0)
#define DS3231_FLAG_A2IE (1 << 1)
#define DS3231_FLAG_INTCN (1 << 2)
#define DS3231_FLAG_RS1 (1 << 3)
#define DS3231_FLAG_RS2 (1 << 4)
#define DS3231_FLAG_CONV (1 << 5)
#define DS3231_FLAG_BBSQW (1 << 6)
#define DS3231_FLAG_EOSC (1 << 7)
#define DS3231_FLAG_BSY (1 << 2)
#define DS3231_FLAG_OSF (1 << 7)
#define DS3231_FLAG_EN32KHZ (1 << 3)

#define DS3231_ALARM_NO_MATCH 0x50
#define DS3231_ALARM_MATCH 0x00
#define DS3231_ALARM_DAY_MATCH 0x28// DY
#define DS3231_ALARM_DATE_MATCH 0x00// DT

//#define alarm_max	2000000	//время для пробуждения
//#define buzzer_max	70000		//период писка

//------------------------------------------------- Определение Новых Типов Данных -----------------------------------------//

typedef struct
{
	uint8_t seconds;
	uint8_t _seconds;		//full data with flags
	uint8_t minutes;
	uint8_t _minutes;		//full data with flags
	uint8_t hours;
	uint8_t _hours;			//full data with flags
	uint8_t date;
	uint8_t _date;			//full data with flags
	
}	DS3231_Alarm_TypeDef;

typedef struct
{
	uint8_t seconds;
	uint8_t minutes;
	uint8_t hours;
	uint8_t _hours;		//full data with flags
	uint8_t day;
	uint8_t date;
	uint8_t month;
	uint8_t _month;		//full data with flags
	uint8_t year;
	
	DS3231_Alarm_TypeDef A[2];	//Массив структур для будильников

	uint8_t control;
	uint8_t control_status;
	uint8_t aging_offset;
	uint8_t MSB_temp;
	uint8_t LSB_temp;
	
	uint16_t mseconds;		//Системные миллисекунды
	uint8_t seconds_prew;	//Предыдущее значение секунд
	uint32_t mseconds_counter;	//Счетчик для вычисления мс
}	DS3231_Struct_TypeDef;

void DS3231_Write_Byte(uint8_t address, uint8_t data);
void DS3231_Write_Date(uint8_t date_bcd, uint8_t month_bcd);	//День и месяц одной записью

void DS3231_Init(void);

bool DS3231_Get_Data(void);		//false — DS3231 не ответил, в структуре прежние значения
extern volatile uint32_t DS3231_last_ok;	//HAL_GetTick() последнего удачного чтения


void DS3231_Set_Time(uint32_t date, uint32_t time);	//BCD: 0xYYYYMMDD, 0x00HHMMSS
void DS3231_Clear_OSF(void);		//Время снова верное: сбросить флаг остановки генератора

void DS3231_Alarm_Every_Time(uint8_t alarm_number, uint8_t enable);
void DS3231_Alarm_Every_Min(uint8_t alarm_number);

//void TestI2CAccess(void);

//--------------------------------------	COMPUTE_BUILD TIME and DATE	--------------------------------------//

// __DATE__ и __TIME__ раскрываются при компиляции того файла, где использованы.
// Свежими они будут только в файлах, которые CMake перекомпилирует при каждой
// сборке (сейчас это main.c, см. CMakeLists.txt). В других файлах BUILD_* не используйте.
//
// Example of __DATE__ string: "Jul 27 2012"
// Example of __TIME__ string: "21:06:19"

#define COMPUTE_BUILD_YEAR \
    ( \
        (__DATE__[ 7] - '0') * 1000 + \
        (__DATE__[ 8] - '0') *  100 + \
        (__DATE__[ 9] - '0') *   10 + \
        (__DATE__[10] - '0') \
    )

#define COMPUTE_BUILD_DAY \
    ( \
        ((__DATE__[4] >= '0') ? (__DATE__[4] - '0') * 10 : 0) + \
        (__DATE__[5] - '0') \
    )

#define BUILD_MONTH_IS_JAN (__DATE__[0] == 'J' && __DATE__[1] == 'a' && __DATE__[2] == 'n')
#define BUILD_MONTH_IS_FEB (__DATE__[0] == 'F')
#define BUILD_MONTH_IS_MAR (__DATE__[0] == 'M' && __DATE__[1] == 'a' && __DATE__[2] == 'r')
#define BUILD_MONTH_IS_APR (__DATE__[0] == 'A' && __DATE__[1] == 'p')
#define BUILD_MONTH_IS_MAY (__DATE__[0] == 'M' && __DATE__[1] == 'a' && __DATE__[2] == 'y')
#define BUILD_MONTH_IS_JUN (__DATE__[0] == 'J' && __DATE__[1] == 'u' && __DATE__[2] == 'n')
#define BUILD_MONTH_IS_JUL (__DATE__[0] == 'J' && __DATE__[1] == 'u' && __DATE__[2] == 'l')
#define BUILD_MONTH_IS_AUG (__DATE__[0] == 'A' && __DATE__[1] == 'u')
#define BUILD_MONTH_IS_SEP (__DATE__[0] == 'S')
#define BUILD_MONTH_IS_OCT (__DATE__[0] == 'O')
#define BUILD_MONTH_IS_NOV (__DATE__[0] == 'N')
#define BUILD_MONTH_IS_DEC (__DATE__[0] == 'D')

#define COMPUTE_BUILD_MONTH \
    ( \
        (BUILD_MONTH_IS_JAN) ?  1 : \
        (BUILD_MONTH_IS_FEB) ?  2 : \
        (BUILD_MONTH_IS_MAR) ?  3 : \
        (BUILD_MONTH_IS_APR) ?  4 : \
        (BUILD_MONTH_IS_MAY) ?  5 : \
        (BUILD_MONTH_IS_JUN) ?  6 : \
        (BUILD_MONTH_IS_JUL) ?  7 : \
        (BUILD_MONTH_IS_AUG) ?  8 : \
        (BUILD_MONTH_IS_SEP) ?  9 : \
        (BUILD_MONTH_IS_OCT) ? 10 : \
        (BUILD_MONTH_IS_NOV) ? 11 : \
        (BUILD_MONTH_IS_DEC) ? 12 : \
        /* error default */  99 \
    )

#define COMPUTE_BUILD_HOUR ((__TIME__[0] - '0') * 10 + __TIME__[1] - '0')
#define COMPUTE_BUILD_MIN  ((__TIME__[3] - '0') * 10 + __TIME__[4] - '0')
#define COMPUTE_BUILD_SEC  ((__TIME__[6] - '0') * 10 + __TIME__[7] - '0')

#define BUILD_DATE_IS_BAD (__DATE__[0] == '?')

#define BUILD_YEAR  ((BUILD_DATE_IS_BAD) ? 99 : COMPUTE_BUILD_YEAR)
#define BUILD_MONTH ((BUILD_DATE_IS_BAD) ? 99 : COMPUTE_BUILD_MONTH)
#define BUILD_DAY   ((BUILD_DATE_IS_BAD) ? 99 : COMPUTE_BUILD_DAY)

#define BUILD_TIME_IS_BAD (__TIME__[0] == '?')

#define BUILD_HOUR  ((BUILD_TIME_IS_BAD) ? 99 :  COMPUTE_BUILD_HOUR)
#define BUILD_MIN   ((BUILD_TIME_IS_BAD) ? 99 :  COMPUTE_BUILD_MIN)
#define BUILD_SEC   ((BUILD_TIME_IS_BAD) ? 99 :  COMPUTE_BUILD_SEC)

// Время сборки в BCD, в том же виде, что принимает DS3231_Set_Time()
#define BUILD_BCD2(x)   ((((x) / 10) << 4) | ((x) % 10))
#define BUILD_DATE_BCD  ((uint32_t)BUILD_BCD2(BUILD_YEAR / 100) << 24 | (uint32_t)BUILD_BCD2(BUILD_YEAR % 100) << 16 | \
                         BUILD_BCD2(BUILD_MONTH) << 8 | BUILD_BCD2(BUILD_DAY))
#define BUILD_TIME_BCD  ((uint32_t)BUILD_BCD2(BUILD_HOUR) << 16 | BUILD_BCD2(BUILD_MIN) << 8 | BUILD_BCD2(BUILD_SEC))
