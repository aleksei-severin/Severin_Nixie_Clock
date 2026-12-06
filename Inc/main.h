/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file           : main.h
  * @brief          : Header for main.c file.
  *                   This file contains the common defines of the application.
  ******************************************************************************
  * @attention
  *
  * <h2><center>&copy; Copyright (c) 2019 STMicroelectronics.
  * All rights reserved.</center></h2>
  *
  * This software component is licensed by ST under Ultimate Liberty license
  * SLA0044, the "License"; You may not use this file except in compliance with
  * the License. You may obtain a copy of the License at:
  *                             www.st.com/SLA0044
  *
  ******************************************************************************
  */
/* USER CODE END Header */

/* Define to prevent recursive inclusion -------------------------------------*/
#ifndef __MAIN_H
#define __MAIN_H

#ifdef __cplusplus
extern "C" {
#endif

/* Includes ------------------------------------------------------------------*/
#include "stm32f1xx_hal.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include "stm32f1xx_hal_flash.h"
	

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include <stdbool.h>

/* USER CODE END Includes */

/* Exported types ------------------------------------------------------------*/
/* USER CODE BEGIN ET */
//================================================        СИСТЕМНОЕ          ================================================//
#define htim4InitPeriod				70//125//30
#define htim4InitPrescaler		71//35//54//48
#define APB1_Timer_Clock_Hz 	72000000
//Тиков TIM4 на 1 мс. Таймер делит на (PSC + 1) и (ARR + 1): 72 МГц / 72 / 71 = 14,08 кГц.
//Целая часть — 14, как и по прежней формуле без +1, так что значение не изменилось.
#define takts4mc							(APB1_Timer_Clock_Hz/(htim4InitPeriod + 1)/(htim4InitPrescaler + 1)/1000) 	//14
//================================================        УРОВНИ МЕНЮ        ================================================//
enum {	
	BROWSING = 0,
	SETTINGS = 1,
	
	TIME, DATE, YEAR, SETS1, SETS2, SETS3, SETS4, SETS5, SETS6, SETS7, SETS8, SETS9,
	
	A0_TIME, A0_MELODY, A0_VOLUME, A0_DURATION, A0_REPEATS, A0_INTERVAL,
	
	A1_TIME, A1_MELODY, A1_VOLUME, A1_DURATION, A1_REPEATS, A1_INTERVAL,

	TIMER	
};

//================================================   		     МЕЛОДИИ     		   ================================================//
#define	SONG_TAP						0
#define	SONG_FIRST_START		1
#define	SONG_ERROR					2
#define	SONG_NEXT_PARAM			3
#define	SONG_SAVE						4
#define	SONG_EXIT						5
#define	SONG_A_ON						6
#define	SONG_A_OFF					7
#define	SONG_A_RESET				8
#define	SONG_GOTO_SETTINGS 	9
#define	SONG_GOTO_ALARM			10
#define	SONG_GOTO_TIMER			11
#define	SONG_TAP_DOWN				12		//Значение -1 (левая кнопка); SONG_TAP — значение +1
#define	SONG_PREV_PARAM			13		//Шаг по меню назад (левая кнопка); SONG_NEXT_PARAM — вперёд

//Сдвиг октавы для системных звуков. Тик TIM2 — 4 мкс, поэтому без сдвига плеер играет
//на две октавы ниже записи; сдвиг 2 это компенсирует, и звуки из song_sys[] звучат
//ровно так, как записаны в melodies/melodies_rtttl.c (самая высокая нота — b6, 1976 Гц).
//Раньше у каждого звука был свой сдвиг 0, 1 или 2 прямо в вызове Play_Music().
#define	SYS_OCTAVE					2

//================================================        ПАРАМЕТРЫ КНОПОК        ================================================//
#define LEFT 					0		//Направление сдвига
#define RIGHT					1		//Направление сдвига
#define	IN_CENTER			2		//Направление сдвига
#define	FROM_CENTER		3		//Направление сдвига

#define STOP					0		//Скорость кликов равна нулю
#define SLOW					1		//Медленная скорость кликов
#define FAST					2		//Высокая скорость кликов
#define TURBO					3		//Очень высокая скорость кликов

#define L_BUTTON			0		//Левая кнопка
#define R_BUTTON			1		//Правая кнопка

#define NO_PRESS			0		//Необработанное нажатие отсутствует
#define SHORT_PRESS		1		//Короткое нажатие
#define LONG_PRESS		2		//Длительное нажатие
#define ROTATE				5		//Нажатие с вращением
#define PROCESS_PRESS	6		//Нажатие в обработке

//Кнопки опрашиваются раз в 1 мс (Tick_1ms), поэтому все значения ниже — в миллисекундах.
//Раньше опрос шёл в каждом тике TIM4, и значения задавались в тиках (×takts4mc).
//Нажатие засчитывается, если кнопка нажата RATTLING мс подряд. Раньше было 85 мс, и быстрые
//нажатия (палец отпускает кнопку через 50–80 мс) иногда пропадали; дребезг кнопок короче 10 мс
#define RATTLING					30
//Отпускание засчитывается, если кнопка отпущена RELEASE_DEBOUNCE мс подряд. Иначе одиночный
//«отскок» контакта посреди нажатия дал бы два нажатия: при 30 мс второе успевает набраться
#define RELEASE_DEBOUNCE	10
#define LONG_PRESS_DELAY	1650	//значение длительного нажатия, мс

#define CLICK_PERIOD	300		//Максимальный период для определения скорости кликов, мс
#define CLICK_TURBO		150		//Период кликов на скорости турбо, мс
#define CLICK_FAST		15			//Период кликов на высокой скорости, мс

//Автоповтор при удержании кнопки в режиме настройки. Шаги отсчитывает Buttons_Check() по
//времени, раз в 1 мс. Раньше значение менялось на каждом круге основного цикла, и скорость
//зависела от того, сколько длится круг (тогда 20–25 мс). В режиме просмотра автоповтора нет:
//там длительное нажатие включает будильники. Исключение — отсчёт таймера: там кнопки меняют
//время (если не звенит будильник: его выключает длительное нажатие).
#define REPEAT_DELAY			400		//Удержание до первого шага, мс
#define REPEAT_FIRST			150		//Пауза после первого шага, мс
#define REPEAT_ACCEL			10		//На столько каждая следующая пауза короче, мс
#define REPEAT_MIN				50		//Самая короткая пауза, мс (к ней приходит примерно через 1 с)
//Шаг тоже растёт: после REPEAT_FAST_AFTER шагов (~1,7 с удержания) он в diff_fast раз крупнее,
//после REPEAT_TURBO_AFTER (~3,2 с) — в diff_turbo раз, как при быстрых кликах (Get_Click_Diff).
//Например, минуты: сначала по 1, потом по 10, потом по 30
#define REPEAT_FAST_AFTER	15
#define REPEAT_TURBO_AFTER	45

#define TIME_OUT			0					//Время задержки вышло
//A.any_action_counter уменьшается раз в 1 мс (Tick_1ms), значения в миллисекундах
#define TIME_SETS			25000		//задержка перед выходом из режима настройки
#define TIME_WATCH		(TIME_SETS - 20000)			//задержка перед выходом из режима просмотра
#define TIME_NoTouch	(TIME_SETS - 700)			//задержка перед воспроизведением мелодии в режиме настройки

#define TIMER_START		-1		//Если timer_melody_counter равен TIMER_START, то мелодия доджна начать играть
#define TIMER_STOP		-2		//Если timer_melody_counter равен TIMER_STOP, то мелодия доджна остановиться

//define CHG_TIME			(takts4mc*550)	//Время для смены меню со сдвигом, в мс

//================================================        УРОВНИ АЦП        ================================================//
#define ADC_MAX 			2000 	//(3200 при прямом освещении)
#define ADC_MIN 			200		//(70 если закрыть датчик совсем)
#define ADC_BUF				50		//количество значений в буфере фильтрации

//================================================        ПАРАМЕТРЫ СВЕТОДИОДОВ        ================================================//
//Яркость подсветки считается в целых числах: 1,0 = V_ONE. Раньше — во float, но у Cortex-M3
//нет блока плавающей точки, и её программная библиотека занимала около 2 КБ флеша.
//V_Q16(x) переводит дробную константу в эти единицы при компиляции
#define V_ONE						65536u
#define V_Q16(x)				((uint32_t)((x) * 65536.0 + 0.5))
#define hsv_value_max		V_Q16(0.95)
#define hsv_value_min		V_Q16(0.01)
#define hsv_v_step			23			//Шаг плавного нарастания подсветки за 1 мс (0,00035): 0 → 0,95 примерно за 2,7 с
#define delay_hue_min		7			// минимальный период радуги 4 с

#define COLOR_A0				120		//Зеленый
#define COLOR_A1				240		//Синий
#define COLOR_TIMER			0			//КРАСНЫЙ
//#define delay_hue_max		100000		// максимальный период радуги 5 минут

//================================================       ЛАМПЫ       ***********************************/
#define LAMPS_NUMBER 	5			//Количество ламп в дисплее (разделительные точки 0 и 1 лампы)
//Цифровых ламп в цикле индикации (D.Lamp[1..4]). Разделительные точки (D.Lamp[0]) раньше
//занимали в цикле свою пятую позицию, и цифры 1/5 времени не горели. Теперь точки работают
//независимо (Dots_Tick), кадр — 4 × 32 тика вместо 5 × 32: цифры на 25% ярче, 110 Гц вместо 88
#define DIGIT_LAMPS		4

#define X							99 		//Не изменять состояние точки (для функции Dots_State(uint8_t d_top, uint8_t d_bottom, uint8_t d1, uint8_t d2, uint8_t d3, uint8_t d4))

enum {
	IN8,
	IN12,
	IN14,
	IN16,
	IN18,
	NEON_DOT
};

//================================================        УРОВНИ ЯРКОСТИ ЛАМП				================================================//
#define BRG_MAX				30
#define BRG_MIN				4
#define BRG_START 		BRG_MAX

//================================================        ЭФФЕКТЫ СМЕНЫ ЦИФР       ================================================//
#define E_OFF					0
#define E_POISONING		1
#define E_OVERLAY			2
#define E_SMOOTH			3

//Эффект смены цифр отсчитывается только в тиках своей лампы, то есть 1/DIGIT_LAMPS времени,
//поэтому делитель — число позиций в цикле: длительность эффекта остаётся ~700 мс
#define E_DELAY				((700*takts4mc)/DIGIT_LAMPS)		//В скобках целиком: иначе t * 256 / E_DELAY считалось бы неверно

//================================================        РАЗНОЕ        ================================================//
//#define MAX_FLASH_TIME	5000
#define OVERHEAT				59				//Температура перегрева, при которой происходит отключение преобразователя и запускается сигнал тревоги
#define OVERHEAT_MELODY	1					//Мелодия тревоги при перегреве
/* USER CODE END Includes */

/* Exported types ------------------------------------------------------------*/
/* USER CODE BEGIN ET */

//================================================        ТИП ДАННЫХ "ЛАМПА"        ================================================//
typedef struct  {
	volatile uint8_t Model;       		/*!< Specifies the model of lamp. IN-14, IN-8-2, IN-16, ... */

	volatile	GPIO_TypeDef* A_Port;		/*!< Specifies anode control GPIO port for the selected lamp. */

	volatile	uint16_t	A_Pin;				/*!< Specifies anode control pin for the selected lamp. */

	volatile	int8_t Change;					//Changing number status (-1 - обработка заблокирована 0-обработан, 1-обрабатывается, 2 - должен быть обработан)

	volatile  uint8_t E_Type;      		/*!< Specifies the operating E for the selected lamp. */
	volatile	uint16_t E_Delay;

	volatile	bool Dot1_State;			/*!< Specifies is left dot active or not for the selected lamp. */
	volatile	bool Dot2_State;			/*!< Specifies is right dot active or not for the selected lamp. */

//	volatile	uint8_t BRG_Dot1_Set;		/*Left dot for set*/
//	volatile	uint8_t BRG_Dot2_Set;		/*Right dot for set*/
	volatile	uint8_t BRG;	
	volatile 	uint8_t BRG_Subtraction;	
	volatile	uint8_t BRG_Prew;	
	volatile	uint16_t BRG_Counter;				//the counter for calculating the dynamic display period  for the selected lamp.

	uint8_t Num;						/*!< Specifies is current showing Num for the selected lamp.
											This parameter can be a value from  0 to 9. Everything more than 9 - off lamp. */
	uint8_t Num2;						/*!< Specifies is backgroung showing Num for the selected lamp.
											This parameter can be a value from  0 to 9. Everything more than 9 - off lamp. */
	uint8_t Num_Prew;				/*!< Specifies is prewious showing Num for the selected lamp.
											This parameter can be a value from  0 to 9. Everything more than 9 - off lamp. */								
	uint8_t Num_Set;				/*Num for set*/
	uint8_t E_From;					//Эффект смены цифр: с какой цифры идёт смена (см. Lamp_Effect в main.c)
	uint8_t Ghost;					//Шум: сколько последних горящих тиков кадра лампы отдать фоновой цифре Num2
													//(0 — Num2 не показывается; Num2 = 10 и Ghost = 255 — лампа погашена целиком)
	
} Lamp_TypeDef;	

//================================================        ТИП ДАННЫХ "ДИСПЛЕЙ"        ================================================//
//Структуру D одновременно используют основной цикл и прерывания: TIM4 (Dynamic_Indication,
//вывод на лампы в каждом тике) и SysTick (Tick_1ms: яркость, шум, мигание раз в 1 мс).
//TIM4 и SysTick одного приоритета и не прерывают друг друга, для основного цикла это одна
//«сторона прерывания». Чтобы стороны не перезаписывали друг друга, у каждого поля один хозяин:
//  основной цикл пишет, ЧТО показать: Lamp[].Num, точки Lamp[].Dot1/Dot2_State, menu, state,
//    brg_all (общая яркость ламп), v_all (яркость подсветки), effect_off_mask,
//    а также запрос эффекта смены цифр Lamp[].Change = 1 (Effect_Request);
//  прерывание пишет, КАК это выглядит сейчас: Lamp[].BRG, E_Type, Num2, Ghost, Num_Set, Num_Prew,
//    BRG_Prew, BRG_Subtraction, E_Delay, BRG_Counter, Change (ход эффекта), id, всё про шум
//    (v_noise, noise_freeze), h_all (радуга), counter_1s.
//Если основному циклу нужно поменять сразу несколько полей (меню, режим и запрос эффекта),
//он делает это одной операцией с запретом прерываний — Display_Switch() в main.c.
typedef struct	{
	uint32_t v_all;					//Яркость светодиодов, 0..V_ONE (пишет основной цикл, уже с учётом v_noise)
	uint16_t v_noise;				//Множитель яркости светодиодов от эффекта шума, 256 = 1 — без шума (пишет прерывание)
	uint16_t h_all;					//Цвет светодиодов, оттенок 0..359

	uint32_t LEDS_max;			//Яркость подсветки по настройкам, 0..V_ONE (пишет Light_Update)
	uint32_t LEDS_min;
	
	uint8_t noise_freeze;		//Шум «подвисание»: 1 — разделительные точки не мигают (пишет прерывание, читает Set_Dots)

	uint8_t menu;						//Menu for showing
	uint8_t state;					//0 - browsing, 1 - settings, smth else - in process
	uint8_t chg_menu; 			//требуемое меню отображения
	uint8_t effect_off_mask;	//Меню таймера: бит i — у лампы i выключить эффект смены цифр (пишет Show_TIMER)
	
	uint8_t id;							//номер текущей лампы, находящейся в обработке
	Lamp_TypeDef Lamp[LAMPS_NUMBER];	
	uint8_t brg_all;				//общая яркость для всех ламп
	
	//uint8_t chg_direction;	//Направление смены значения со сдвигом. 0-влево, 1-вправо
	//uint32_t chg_counter;		//системный счетчик задержки смены значения со сдвигом
	//uint32_t chg_delay; 		//Задержка смены значения со сдвигом. (мс)
	//uint16_t data1; 				//XX:xx
	//uint16_t data2; 				//xx:XX
	
	uint32_t counter_1s; 		//Счетчик общего назначения, takts4mc (18) тактов на одну мс

} Display_TypeDef;

/* USER CODE END ET */

/* Exported constants --------------------------------------------------------*/
/* USER CODE BEGIN EC */
/* USER CODE END EC */

/* Exported macro ------------------------------------------------------------*/
/* USER CODE BEGIN EM */

/***********************************        МАКРОСЫ        ***********************************/
// Enable/disable HV converter macros. 
// state != 0 allows the operation of the HV converter
// state = 0 	blocks the operation of the HV converter
#define HV(state)				HAL_GPIO_WritePin(HV_EN_GPIO_Port, HV_EN_Pin, ((state) ? GPIO_PIN_RESET : GPIO_PIN_SET));

#define RAINBOW_PERIOD(r_period) 	(r_period==0 ? 0 : (takts4mc * delay_hue_min * (10-r_period) * (10-r_period)))
/* USER CODE END EM */

void HAL_TIM_MspPostInit(TIM_HandleTypeDef *htim);

/* Exported functions prototypes ---------------------------------------------*/
void Error_Handler(void);

/* USER CODE BEGIN EFP */
void Emergency_Shutdown(void);	//Аварийно погасить 170 В, аноды и пищалку (из обработчиков сбоев)
void Watchdog_Start(void);			//Запустить сторожевой таймер IWDG (~4 с)
void Watchdog_Refresh(void);		//Сбросить счётчик сторожа: «программа жива»
void Tick_1ms(void);					//Работа раз в 1 мс: кнопки, эффекты ламп (из SysTick_Handler)
/* USER CODE END EFP */

/* Private defines -----------------------------------------------------------*/
#define Button_1_Pin GPIO_PIN_0
#define Button_1_GPIO_Port GPIOA
#define Button_2_Pin GPIO_PIN_1
#define Button_2_GPIO_Port GPIOA
#define Control_anode_5_Pin GPIO_PIN_2
#define Control_anode_5_GPIO_Port GPIOA
#define Control_anode_4_Pin GPIO_PIN_3
#define Control_anode_4_GPIO_Port GPIOA
#define Control_anode_2_Pin GPIO_PIN_4
#define Control_anode_2_GPIO_Port GPIOA
#define Control_anode_6_Pin GPIO_PIN_5
#define Control_anode_6_GPIO_Port GPIOA
#define Control_anode_3_Pin GPIO_PIN_6
#define Control_anode_3_GPIO_Port GPIOA
#define Control_anode_1_Pin GPIO_PIN_7
#define Control_anode_1_GPIO_Port GPIOA
#define WS2812B_Pin GPIO_PIN_0
#define WS2812B_GPIO_Port GPIOB
#define Light_sensor_Pin GPIO_PIN_1
#define Light_sensor_GPIO_Port GPIOB
#define HV_EN_Pin GPIO_PIN_10
#define HV_EN_GPIO_Port GPIOB
#define SPI2_LE_Pin GPIO_PIN_12
#define SPI2_LE_GPIO_Port GPIOB
#define SWDIO_Pin GPIO_PIN_13
#define SWDIO_GPIO_Port GPIOA
#define SWCLK_Pin GPIO_PIN_14
#define SWCLK_GPIO_Port GPIOA
#define Buzzer_Pin GPIO_PIN_15
#define Buzzer_GPIO_Port GPIOA
#define DS3231_RST_Pin GPIO_PIN_6
#define DS3231_RST_GPIO_Port GPIOB
/* USER CODE BEGIN Private defines */

/* USER CODE END Private defines */

#ifdef __cplusplus
}
#endif

#endif /* __MAIN_H */

/************************ (C) COPYRIGHT STMicroelectronics *****END OF FILE****/
