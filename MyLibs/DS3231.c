#include "DS3231.h"
//#include "rtttl.h"
#include "i2c_er.h"
#include "main.h"
#define DS3231_addr 	0x68
//Сколько раз DS3231_Get_Data() пробует прочитать DS3231 за один вызов, если данные неверны
//(например, после первого включения DS3231). Хватает, чтобы прошли ступени исправления
//регистров (6-я и 7-я попытки), и цикл не может стать вечным.
#define DS3231_READ_ATTEMPTS	10
//Таймаут одной передачи I2C, мс. Чтение 19 регистров на 88 кГц длится около 2,3 мс.
//Раньше было 1000 мс: если DS3231 не отвечал, основной цикл (меню, кнопки) замирал
//на десятки секунд
#define DS3231_I2C_TIMEOUT		10
//Сколько раз за один вызов DS3231_Get_Data() DS3231 может не ответить: после второй
//неудачи модуль I2C настраивается заново, после третьей вызов сдаётся до следующего опроса
#define DS3231_I2C_FAILURES		3

//------------------------------------------------- Объявление глобальных перемннных -----------------------------------------//
static void MX_I2C1_Init(void);

//HAL_GetTick() последнего удачного чтения DS3231. По нему main.c показывает, что связи
//с DS3231 нет (цифры часто мигают)
volatile uint32_t DS3231_last_ok;

extern void Play_Music(uint8_t play_type, uint8_t play_number, uint8_t play_volume, uint8_t play_octave);
extern volatile DS3231_Struct_TypeDef DS3231;
extern uint16_t check_sum[3];
extern I2C_HandleTypeDef hi2c1;
extern uint8_t DS3231_A_I[2];	//прерывания будильников для проверки

//extern HAL_StatusTypeDef I2C_FLAG_TEST;

static void MX_I2C1_Init(void)
{

  /* USER CODE BEGIN I2C1_Init 0 */

  /* USER CODE END I2C1_Init 0 */

  /* USER CODE BEGIN I2C1_Init 1 */

  /* USER CODE END I2C1_Init 1 */
  hi2c1.Instance = I2C1;
  hi2c1.Init.ClockSpeed = 88000;
  hi2c1.Init.DutyCycle = I2C_DUTYCYCLE_2;
  hi2c1.Init.OwnAddress1 = 0;
  hi2c1.Init.AddressingMode = I2C_ADDRESSINGMODE_7BIT;
  hi2c1.Init.DualAddressMode = I2C_DUALADDRESS_DISABLE;
  hi2c1.Init.OwnAddress2 = 0;
  hi2c1.Init.GeneralCallMode = I2C_GENERALCALL_DISABLE;
  hi2c1.Init.NoStretchMode = I2C_NOSTRETCH_DISABLE;
  if (HAL_I2C_Init(&hi2c1) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN I2C1_Init 2 */

  /* USER CODE END I2C1_Init 2 */

}

void DS3231_Write_Byte(uint8_t address, uint8_t d)	
{
	uint8_t data[2];
	data[0] = address;
	data[1] = d;
	
//	I2C_ClearBusyFlagErratum(&hi2c1, 1);/////////
	uint32_t status = HAL_I2C_Master_Transmit(&hi2c1, 0xD0, data, 2, DS3231_I2C_TIMEOUT);

	if(status != HAL_OK)
	{
		I2C_ClearBusyFlagErratum(&hi2c1, 2);
	}
}

//День и месяц (BCD) одной записью: регистры 0x04 и 0x05 идут подряд, и DS3231 пишет их
//за одну передачу. Так часы ни на миг не показывают смесь старой и новой даты.
//Бит века в регистре месяца сохраняется.
void DS3231_Write_Date(uint8_t date_bcd, uint8_t month_bcd)
{
	uint8_t data[3];
	data[0] = DS3231_DATE;
	data[1] = date_bcd;
	data[2] = (month_bcd & ~DS3231_FLAG_CENTURY) | (DS3231._month & DS3231_FLAG_CENTURY);

	uint32_t status = HAL_I2C_Master_Transmit(&hi2c1, 0xD0, data, 3, DS3231_I2C_TIMEOUT);
	if(status != HAL_OK)
	{
		I2C_ClearBusyFlagErratum(&hi2c1, 2);
	}
}

void DS3231_Init(void)
{
	uint8_t A_I[2];
		
	do {
		HAL_Delay(5);
		DS3231_Get_Data();		//get fresh data
		
		DS3231_A_I[0] = (DS3231.control & DS3231_FLAG_A1IE) ? 1 : 0;
		DS3231_A_I[1] = (DS3231.control & DS3231_FLAG_A2IE) ? 1 : 0;
		
		HAL_Delay(5);
		DS3231_Get_Data();		//get fresh data
		
		A_I[0] = (DS3231.control & DS3231_FLAG_A1IE) ? 1 : 0;
		A_I[1] = (DS3231.control & DS3231_FLAG_A2IE) ? 1 : 0;
		
	} while ((A_I[0] != DS3231_A_I[0]) || (A_I[1] != DS3231_A_I[1]));
	
//DS3231_Write_Byte(DS3231_CONTROL, DS3231.control & ~(DS3231_FLAG_A1IE | DS3231_FLAG_A2IE));		//Off interrupts from alarms		
	DS3231_Write_Byte(DS3231_CONTROL_STAT, DS3231.control_status & ~(DS3231_FLAG_A1F | DS3231_FLAG_A2F));		//Reset alarms	
}


//Прочитать регистры 0x00..0x12 одной передачей
static bool DS3231_Read(uint8_t *data)
{
	data[0] = 0x00;
	if (HAL_I2C_Master_Transmit(&hi2c1, 0xD0, data, 1, DS3231_I2C_TIMEOUT) != HAL_OK) return false;
	return HAL_I2C_Master_Receive(&hi2c1, 0xD0, data, 19, DS3231_I2C_TIMEOUT) == HAL_OK;
}

//Восстановить связь: освободить шину тактами SCL и заново настроить модуль I2C.
//Раньше то же самое шло с паузами в сумме больше 2 с
static void DS3231_I2C_Recover(void)
{
	I2C_ClearBusyFlagErratum(&hi2c1, 2);
	__HAL_RCC_I2C1_FORCE_RESET();
	__HAL_RCC_I2C1_RELEASE_RESET();
	MX_I2C1_Init();
}

//Прочитать DS3231 в структуру DS3231. Возвращает false, если DS3231 не ответил:
//тогда в структуре остаются прежние значения.
//
//Раньше перед каждым чтением стояли две паузы HAL_Delay(2), и вызов занимал 7–8 мс
//вместо 2,3 мс. Основной цикл делал до трёх таких чтений за круг, и круг длился 20–25 мс.
//
//Флаг OSF («генератор останавливался, время неверно») больше не сбрасывается здесь
//молча: пока он стоит, часы мигают временем, а сбрасывает его установка времени
//(DS3231_Clear_OSF)
bool DS3231_Get_Data(void)
{
	uint8_t data[25];

	uint8_t stetchic = 0;		//Сколько раз подряд прочитаны неверные данные
	uint8_t DS3231__control;
	uint8_t DS3231__control_status;
	uint8_t DS3231__day;
	uint8_t DS3231__date;

	uint8_t attempts = 0;		//Сколько раз уже читали DS3231 в этом вызове
	uint8_t failures = 0;		//Сколько из них не удалось из-за ошибки I2C
	bool read_ok = false;		//Последнее чтение прошло без ошибок I2C

	do {
		Watchdog_Refresh();
		if (attempts) HAL_Delay(1);		//Повтор — после короткой паузы, первое чтение сразу
		attempts++;

		read_ok = DS3231_Read(data);
		if (!read_ok) {
			failures++;
			//DS3231 не отвечает: прекращаем попытки до следующего опроса
			if (failures >= DS3231_I2C_FAILURES) break;
			//Шина могла «зависнуть» (DS3231 держит SDA), а со второй неудачи — и сам модуль I2C
			if (failures == 2) DS3231_I2C_Recover();
			else I2C_ClearBusyFlagErratum(&hi2c1, 2);
			continue;
		}

		DS3231__control = data[0x0E];
		DS3231__control_status = data[0x0F];
		DS3231__day = data[0x03];
		DS3231__date = data[0x04];

		//Дальше регистры чинятся по прочитанным значениям — только при удачном чтении,
		//иначе в DS3231 записались бы случайные биты (например, сбросились бы разрешения
		//будильников)

		if (stetchic > 4) {
			//Выход 32 кГц так и остался включённым (так бывает после первого включения DS3231).
			//Раньше здесь писались 0x80 и 0x00 с паузами по 200 мс: это сбрасывало заодно OSF
			//(часы не узнавали, что время неверно) и флаги будильников (терялось срабатывание).
			//Теперь гасится только EN32KHZ; запись единиц в A1F и A2F их не меняет
			DS3231_Write_Byte(DS3231_CONTROL_STAT, (DS3231__control_status & DS3231_FLAG_OSF) | DS3231_FLAG_A1F | DS3231_FLAG_A2F);
			HAL_Delay(2);
		}

		if (stetchic > 5) {
			
			if (DS3231__control & DS3231_FLAG_EOSC) {
				HAL_Delay(5);
				DS3231_Write_Byte(DS3231_CONTROL, DS3231__control & ~DS3231_FLAG_EOSC);
				HAL_Delay(5);
			}
			
			if (DS3231__control & DS3231_FLAG_BBSQW) {
				DS3231_Write_Byte(DS3231_CONTROL, DS3231__control & ~DS3231_FLAG_BBSQW);
				HAL_Delay(5);
			}
			
			if (~DS3231__control & DS3231_FLAG_INTCN) { 
				//INTCN bit is set to logic 1, then a match between the timekeeping registers and either of the alarm registers activates the INT/SQW output (if the alarm is also enabled)
				DS3231_Write_Byte(DS3231_CONTROL, DS3231__control | DS3231_FLAG_INTCN);
				HAL_Delay(5);
			}
			
			//Если выход 32 кГц разрешен, значит это первое включение и необходима настройка
			if (DS3231__control_status & DS3231_FLAG_EN32KHZ) {
				
		  		//Play_Music(PLAY_SYSTEM, 12, 2, 1); //Мелодия - обновите батарейку
				
				DS3231_Write_Byte(DS3231_CONTROL_STAT, DS3231__control_status & ~DS3231_FLAG_EN32KHZ);
				HAL_Delay(3);

				DS3231_Write_Byte(DS3231_CONTROL_STAT, DS3231__control_status & ~(DS3231_FLAG_A1F | DS3231_FLAG_A2F));		//Reset alarms	
				HAL_Delay(3);						
				DS3231_Write_Byte(DS3231_CONTROL, DS3231__control & ~(DS3231_FLAG_A1IE | DS3231_FLAG_A2IE));		//Off interrupts from alarms		
				HAL_Delay(3);
				
				//Дефолтное время будильников
				DS3231_Write_Byte(DS3231_A1_MINUTES,0x30);
				HAL_Delay(3);
				//24 часовой формат 
				DS3231_Write_Byte(DS3231_A1_HOURS,0x08);
				HAL_Delay(3);
				
				DS3231_Write_Byte(DS3231_A2_MINUTES,0x00);
				HAL_Delay(3);
				//24 часовой формат 
				DS3231_Write_Byte(DS3231_A2_HOURS,0x09);
				HAL_Delay(3);
				
				//Отключили будильники
				DS3231_Alarm_Every_Time(0, 0);
				HAL_Delay(3);
				DS3231_Alarm_Every_Time(1, 0);
			}
		}
		
		//сброс флагов будильника, если будильник отключен
		if ((~DS3231__control & DS3231_FLAG_A1IE) && (DS3231__control_status & DS3231_FLAG_A1F)) {
			HAL_Delay(5);
			DS3231_Write_Byte(DS3231_CONTROL_STAT, DS3231__control_status & ~DS3231_FLAG_A1F);		//Reset alarm 1 flag
			HAL_Delay(5);
		}
		if ((~DS3231__control & DS3231_FLAG_A2IE) && (DS3231__control_status & DS3231_FLAG_A2F)) {
			HAL_Delay(5);
			DS3231_Write_Byte(DS3231_CONTROL_STAT, DS3231__control_status & ~DS3231_FLAG_A2F);		//Reset alarm 2 flag
			HAL_Delay(5);
		}		
		
		//Нулевые день недели или дата бывают только при сбое DS3231. Раньше цикл
		//ждал, пока они «исправятся сами», и часы зависали навсегда; теперь пишем 1.
		if (DS3231__day == 0) {
			DS3231_Write_Byte(DS3231_DAY, 1);
			HAL_Delay(2);
		}
		if (DS3231__date == 0) {
			DS3231_Write_Byte(DS3231_DATE, 1);
			HAL_Delay(2);
		}

		//Увеличили счетчик некорректных данных
		stetchic++;
		
		//Если данные невалидны - запрашиваем их снова (OSF сюда больше не входит, см. выше)
	} while(attempts < DS3231_READ_ATTEMPTS && (!read_ok ||
	(DS3231__control_status & DS3231_FLAG_EN32KHZ) || 
	(DS3231__control & (DS3231_FLAG_EOSC | DS3231_FLAG_BBSQW)) || (~DS3231__control & DS3231_FLAG_INTCN) || DS3231__day == 0 || DS3231__date == 0 || 
	((~DS3231__control & DS3231_FLAG_A1IE) && (DS3231__control_status & DS3231_FLAG_A1F)) || ((~DS3231__control & DS3231_FLAG_A2IE) && (DS3231__control_status & DS3231_FLAG_A2F))));

	//DS3231 так и не ответил: оставляем прежние значения, а не мусор из буфера.
	//Часы продолжат работать и попробуют снова при следующем опросе.
	if (!read_ok) return false;
	DS3231_last_ok = HAL_GetTick();

	DS3231.seconds = data[0x00];// & 0x7F;
	DS3231.minutes = data[0x01];// & 0x7F;
	DS3231._hours = data[0x02];
	DS3231.hours = DS3231._hours & 0x3F; //remove extra bits
	DS3231.day = data[0x03];// & 0x07;
	DS3231.date = data[0x04];// & 0x3F;
	DS3231._month = data[0x05];
	DS3231.month = DS3231._month & 0x1F; //remove extra bits
	DS3231.year = data[0x06];
		
	DS3231.A[0]._seconds	= data[0x07];
	DS3231.A[0]._minutes = data[0x08];
	DS3231.A[0]._hours = data[0x09];
	DS3231.A[0]._date = data[0x0A];
		
	DS3231.A[1]._minutes = data[0x0B];
	DS3231.A[1]._hours = data[0x0C];
	DS3231.A[1]._date = data[0x0D];

	DS3231.control = data[0x0E];
	DS3231.control_status = data[0x0F];
	DS3231.aging_offset = data[0x10];
	DS3231.MSB_temp = data[0x11];
	DS3231.LSB_temp = data[0x12];
	
	//remove extra bits
	DS3231.A[0].seconds	= DS3231.A[0]._seconds & 0x7F;
	DS3231.A[0].minutes = DS3231.A[0]._minutes & 0x7F;
	DS3231.A[0].hours = DS3231.A[0]._hours & 0x3F;
	DS3231.A[0].date = DS3231.A[0]._date & 0x7F;
		
	DS3231.A[1].minutes = DS3231.A[1]._minutes & 0x7F;
	DS3231.A[1].hours = DS3231.A[1]._hours & 0x3F;
	DS3231.A[1].date = DS3231.A[1]._date & 0x7F;
	return true;
}

//Записывает время и дату. Оба числа в BCD: date = 0xYYYYMMDD, time = 0x00HHMMSS,
//часы в 24-часовом формате. Век (YY старшие) DS3231 не хранит, он в настройках (S.centuary).
//Секунды пишутся первыми: запись секунд обнуляет делитель DS3231, и новая секунда
//начинается с этого момента, а остальные регистры надо успеть записать за 1 с.
void DS3231_Set_Time(uint32_t date, uint32_t time)
{
	DS3231_Write_Byte(DS3231_SECONDS, time & 0xFF);
	DS3231_Write_Byte(DS3231_MINUTES, (time >> 8) & 0xFF);
	DS3231_Write_Byte(DS3231_HOURS, (time >> 16) & 0xFF);	//бит 12/24 = 0: 24-часовой формат

	DS3231_Write_Byte(DS3231_DATE, date & 0xFF);
	DS3231_Write_Byte(DS3231_MONTH, ((date >> 8) & 0xFF) & ~DS3231_FLAG_CENTURY);
	DS3231_Write_Byte(DS3231_YEAR, (date >> 16) & 0xFF);

	DS3231_Clear_OSF();
}

//Время снова верное: сбросить флаг OSF («генератор останавливался»). Пока он стоит,
//часы мигают временем (см. Display_Effects_1ms в main.c). Вызывается после установки
//времени. A1F и A2F пишутся единицами: запись единицы их не меняет, поэтому срабатывание
//будильника, случившееся после последнего чтения, не потеряется
void DS3231_Clear_OSF(void)
{
	DS3231_Write_Byte(DS3231_CONTROL_STAT, (DS3231.control_status & ~DS3231_FLAG_OSF) | DS3231_FLAG_A1F | DS3231_FLAG_A2F);
	DS3231.control_status &= ~DS3231_FLAG_OSF;		//Мигание прекращается сразу, не дожидаясь опроса
}


void DS3231_Alarm_Every_Time(uint8_t alarm_number, uint8_t enable)
{
	HAL_Delay(5);
	//Play_Music(2, SONG_FIRST_START, 1, 1);
	DS3231_Get_Data();		//get fresh data
	
	if(alarm_number==0){
		DS3231_Write_Byte(DS3231_A1_SECONDS, DS3231.A[0]._seconds	& ~DS3231_FLAG_A1M1);
		HAL_Delay(5);
		DS3231_Write_Byte(DS3231_A1_MINUTES, DS3231.A[0]._minutes & ~DS3231_FLAG_A1M2);	
		HAL_Delay(5);
		DS3231_Write_Byte(DS3231_A1_HOURS, DS3231.A[0]._hours & ~DS3231_FLAG_A1M3);
		HAL_Delay(5);
		DS3231_Write_Byte(DS3231_A1_DATE, DS3231.A[0]._date | DS3231_FLAG_A1M4);
		HAL_Delay(5);
		//Если будильник должен быть активирован - активируем
		if(enable == 1) {
			DS3231_Write_Byte(DS3231_CONTROL, DS3231.control | DS3231_FLAG_A1IE); //Разрешить прерывания 1 будильника
			HAL_Delay(5);
		}	else if(enable == 0) {
			DS3231_Write_Byte(DS3231_CONTROL, DS3231.control & ~DS3231_FLAG_A1IE); //Запретить прерывания 1 будильника
			HAL_Delay(5);
		}
		DS3231_Write_Byte(DS3231_CONTROL_STAT, DS3231.control_status & ~DS3231_FLAG_A1F);		//Reset alarm flag
		HAL_Delay(5);
	} 
	
	else if (alarm_number==1){
		DS3231_Write_Byte(DS3231_A2_MINUTES, DS3231.A[1]._minutes & ~DS3231_FLAG_A2M2);	
		HAL_Delay(5);
		DS3231_Write_Byte(DS3231_A2_HOURS, DS3231.A[1]._hours & ~DS3231_FLAG_A2M3);
		HAL_Delay(5);
		DS3231_Write_Byte(DS3231_A2_DATE, DS3231.A[1]._date | DS3231_FLAG_A2M4);
		HAL_Delay(5);
		//Если будильник должен быть активирован - активируем
		if(enable == 1) {
			DS3231_Write_Byte(DS3231_CONTROL, DS3231.control | DS3231_FLAG_A2IE); //Разрешить прерывания 2 будильника
			HAL_Delay(5);
		}
		else if(enable == 0) {
			DS3231_Write_Byte(DS3231_CONTROL, DS3231.control & ~DS3231_FLAG_A2IE); //Запретить прерывания 2 будильника
			HAL_Delay(5);
		}
		DS3231_Write_Byte(DS3231_CONTROL_STAT, DS3231.control_status & ~DS3231_FLAG_A2F);		//Reset alarm flag
		HAL_Delay(5);
	}
}

void DS3231_Alarm_Every_Min(uint8_t alarm_number){
	HAL_Delay(10);
	//Play_Music(2, SONG_FIRST_START, 1, 1);
	DS3231_Get_Data();		//get fresh data
	
	if(alarm_number==0){
		DS3231_Write_Byte(DS3231_A1_SECONDS, DS3231.A[0]._seconds	& ~DS3231_FLAG_A1M1);	
		HAL_Delay(5);
		DS3231_Write_Byte(DS3231_A1_MINUTES, DS3231.A[0]._minutes | DS3231_FLAG_A1M2);	
		HAL_Delay(5);
		DS3231_Write_Byte(DS3231_A1_HOURS, DS3231.A[0]._hours | DS3231_FLAG_A1M3);	
		HAL_Delay(5);
		DS3231_Write_Byte(DS3231_A1_DATE, DS3231.A[0]._date | DS3231_FLAG_A1M4);	
		HAL_Delay(5);
		DS3231_Write_Byte(DS3231_CONTROL, DS3231.control | DS3231_FLAG_A1IE); //Разрешить прерывания 1 будильника	
		HAL_Delay(5);
		DS3231_Write_Byte(DS3231_CONTROL_STAT, DS3231.control_status & ~DS3231_FLAG_A1F);		//Reset alarm flag	
		HAL_Delay(5);
	} 
	
	else if (alarm_number==1){
		DS3231_Write_Byte(DS3231_A2_MINUTES, DS3231.A[1]._minutes | DS3231_FLAG_A2M2);		
		HAL_Delay(5);
		DS3231_Write_Byte(DS3231_A2_HOURS, DS3231.A[1]._hours | DS3231_FLAG_A2M3);	
		HAL_Delay(5);
		DS3231_Write_Byte(DS3231_A2_DATE, DS3231.A[1]._date | DS3231_FLAG_A2M4);	
		HAL_Delay(5);
		DS3231_Write_Byte(DS3231_CONTROL, DS3231.control | DS3231_FLAG_A2IE); //Разрешить прерывания 2 будильника	
		HAL_Delay(5);
		DS3231_Write_Byte(DS3231_CONTROL_STAT, DS3231.control_status & ~DS3231_FLAG_A2F);		//Reset alarm flag	
		HAL_Delay(5);
	}
}
