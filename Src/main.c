/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file           : main.c
  * @brief          : Main program body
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

/* Includes ------------------------------------------------------------------*/
#include "main.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include "HV509.h"
#include "ws2812.h"
#include "DS3231.h"
#include "rtttl.h"
#include "melodies.h"		//Таблицы мелодий, создаются из melodies/melodies_rtttl.c
/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */
/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */
//Мелодии song[], song_sys[] и pause_sys[] хранятся в двоичном формате (см. MyLibs/melody.h).
//Их тексты RTTTL лежат в melodies/melodies_rtttl.c, а при сборке tools/rtttl2bin.py переводит
//их в Src/melodies.c. Число мелодий (SONG_COUNT, SONG_SYS_COUNT, PAUSE_SYS_COUNT) —
//в Inc/melodies.h, оно считается по самому файлу мелодий.
//Номера 1..SONG_LAST выбираются в меню, 0 у будильника — режим «новая мелодия каждый день».
#define SONG_LAST		(SONG_COUNT - 1)
//Номер мелодии выводится на две лампы, поэтому больше 99 быть не может
_Static_assert(SONG_COUNT <= 100, "song[]: номер мелодии выводится двумя цифрами, максимум 99");
//Системных звуков и пауз должно хватать на все номера, которые использует прошивка
_Static_assert(SONG_SYS_COUNT > SONG_PREV_PARAM, "song_sys[]: не хватает системных звуков из main.h");
_Static_assert(PAUSE_SYS_COUNT >= 2, "pause_sys[]: нужны паузы 0 и 1");

//Мелодия таймера по умолчанию
#define TIMER_DEFAULT_MELODY	79		//«Миссия невыполнима» (MISSION)
_Static_assert(TIMER_DEFAULT_MELODY <= SONG_LAST, "TIMER_DEFAULT_MELODY за пределами song[]");

//Время будильников после прошивки (Set_Default): I — 8:00, II — 9:30
#define A0_DEFAULT_HOURS		8
#define A0_DEFAULT_MINUTES	0
#define A1_DEFAULT_HOURS		9
#define A1_DEFAULT_MINUTES	30
_Static_assert(A0_DEFAULT_HOURS < 24 && A0_DEFAULT_MINUTES < 60 &&
               A1_DEFAULT_HOURS < 24 && A1_DEFAULT_MINUTES < 60, "время будильника по умолчанию");

//Максимальная громкость (шкала 0..9): с ней после прошивки играет SONG_FIRST_START
#define VOLUME_MAX					9

//Основной цикл без пауз проходит круг за доли миллисекунды, поэтому медленная работа идёт
//по часам SysTick. Раньше всё это делалось на каждом круге, а круг растягивали паузы внутри
//чтения DS3231 (20–25 мс)
#define DS3231_POLL_MS			10		//Опрос DS3231 (время, флаги будильников), мс
#define DS3231_RETRY_MS			1000	//Если DS3231 не ответил — следующая попытка через, мс
//Датчик света и подсветка, мс (фильтр АЦП — ADC_BUF замеров, 0,85 с). Не 20 мс: лампы
//освещения мерцают с частотой 100 Гц, и при опросе ровно 50 раз в секунду каждый замер
//попадал бы в одну и ту же фазу мерцания — оно не усреднялось бы, а медленно «плыло»
//вместе с частотой сети. При 17 мс за 10 замеров фаза обходит весь период мерцания
#define LIGHT_POLL_MS				17
#define RTC_NO_LINK_MS			2000	//DS3231 не отвечает дольше — цифры часто мигают, мс

/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/
ADC_HandleTypeDef hadc1;

I2C_HandleTypeDef hi2c1;

SPI_HandleTypeDef hspi2;

TIM_HandleTypeDef htim2;
TIM_HandleTypeDef htim3;
TIM_HandleTypeDef htim4;
DMA_HandleTypeDef hdma_tim2_ch1;
DMA_HandleTypeDef hdma_tim3_ch3;

/* USER CODE BEGIN PV */
PWR_PVDTypeDef pwr_pvd;
/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
static void MX_GPIO_Init(void);
static void MX_DMA_Init(void);
static void MX_TIM2_Init(void);
static void MX_TIM3_Init(void);
static void MX_ADC1_Init(void);
static void MX_SPI2_Init(void);
static void MX_TIM4_Init(void);
static void MX_I2C1_Init(void);
/* USER CODE BEGIN PFP */
//static void MX_PVD_Init(void); //Настройка порога срабатывания PVD

//void Temp_Test(void);
void Display_Init(void);
//void Display_Change(void);
//void Display_Request(uint8_t chg_status, uint32_t chg_delay, uint8_t chg_dir);
void Show_Menu(int8_t dir);
uint8_t Effect_Demo_Digit(uint8_t value);

void Chg_BRG_All(uint8_t);
void Lamps_BRG_Normal(void);
void Tick_1ms_Enable(void);
void Chg_Effect_All(uint8_t effect);
void Effect_Request(void);
void Display_Switch(uint8_t menu, uint8_t state);
void Effect_Noise(void);
void Effect_Noise_Off(void);

uint8_t Anode_Set(uint8_t num);
void Anode_Reset(void);
void Dots_Tick(void);
static inline void Pin_Toggle(GPIO_TypeDef *port, uint16_t pin);
void Catode_Set(uint8_t Num, uint8_t Num2);
void Catode_Clear(void);
void Set_HV509(uint8_t n);
void Dynamic_Indication(void);

void BCD_to_Display(uint8_t data1, uint8_t data2);
uint8_t BCD_to_Dec(uint8_t data);
uint8_t Dec_to_BCD(uint8_t data);
bool Is_Leap_Year(uint16_t year);
uint8_t Days_In_Month(uint8_t month, uint16_t year);
uint16_t Current_Year(void);

void DotState(bool *d);
void Set_Dots(void);

void Show_TIME(void);
void Show_TIMER(void);
void Show_Alarm_Time(uint8_t a_number);
void Check_Alarms(void);
void Alarm_Play(uint8_t i, uint8_t melody);
void Alarm_Finish(uint8_t i);
bool Alarm_Snooze(uint8_t i);
static void Alarm_Show(void);
static void Alarm_Melody_Play(uint8_t i, uint8_t melody);
void Show_Year(void);
void Buttons_Check(void);
void Buttons_Reset(void);
bool Buttons_Step_Pending(void);
int8_t Get_Click_Diff(uint8_t diff_slow, uint8_t diff_fast, uint8_t diff_turbo);

void Set_LEDs(void);
void Play_Music(uint8_t play_type, uint8_t play_number, uint8_t play_volume, uint8_t play_octave);
void Play_Music_Ramp(uint8_t play_number, uint8_t play_volume, uint8_t play_octave);

uint8_t Get_Octave(uint8_t melody_number);
void Set_Octave(uint8_t melody_number, uint8_t melody_octave);
void Set_Default_Octave(void);
	
void Set_Default(void);
bool Check_Settings(void);
void Check_All_Data(bool mistake_flag);
void Light_Update(void);
void Light_Init(void);
void Set_Time_Format(bool hours_format, bool a1_hours_format, bool a2_hours_format);
void Set_Alarm(uint8_t a_number);
void Reset_Alarm(uint8_t Alarm_Number);
void Set_Time(void);
void Set_Date(void);
void Set_Year(void);

void DS3231_Set_Melody(uint8_t a_number, uint8_t melody_number);
uint8_t DS3231_Get_Melody(uint8_t alarm_number);

uint16_t ADC_filter(uint16_t adc_v);

void FLASH_Init(void);
void FLASH_ReadSettings(void);
void FLASH_WriteSettings(void);

/* USER CODE END PFP */

/* Private user code ---------------------------------------------------------*/
/* USER CODE BEGIN 0 */

//------------------------------------------------- 	FLASH MEMORY	 -----------------------------------------//
#define MY_FLASH_PAGE_ADDR 0x0800FC00 //The last page of 64 kb flash
#define SETTINGS_WORDS sizeof(S)/sizeof(uint32_t)

typedef struct
{
	uint8_t state;							// 1 byte //состояние будильника
	//3 - Воспроизводится мелодия
	//2 - Воспроизведение в фоне, ожидание своей очереди
	//1 - Обрабатывается
	//0 - Не сработал или уже обработан
	
	uint32_t melody_counter;  	// 4 byte	//Счетчик количества повторов одной мелодии с паузами
	uint16_t repeats_counter;   // 2 byte	//Счетчик количества повторов	будильника
	uint32_t fake_play_counter;	// 4 byte	//Счетчик на случай фонового воспроизведения мелодии (симуляция таймера для rtttl)
	
	uint32_t melody_duration;		// 4 byte	//Длительность мелодии в мс
	uint32_t pause_duration;		// 4 byte	//Длительность паузы в мс

	uint8_t quiet;							//Звонок ещё не звучал (шёл в фоне): первая слышимая мелодия — с нарастанием громкости
	
} ALARM_RAM_TypeDef;					//Параметры будильника для обработки в оперативной памяти

volatile ALARM_RAM_TypeDef Alarm[2];  // volatile: fake_play_counter уменьшается в прерывании TIM4		//Параметры будильника для обработки в оперативной памяти

typedef struct
{
	uint8_t melody;       			// 1 byte	//Номер мелодии 1-99, 0 - рандомная
	uint8_t volume;       			// 1 byte	//Громкость (1-9)
	uint16_t duration;       		// 2 byte	//Длительность воспроизведения мелодии в минутах
	uint16_t repeats;       		// 2 byte	//количество повторов будильника	
	uint16_t interval;       		// 2 byte	//интервал между повторами в минутах
								
}	ALARM_TypeDef;							// in total - 8 byte 

typedef struct
{
	int8_t minutes;    					// 1 byte	//Сохраненное значение минут таймера
	int8_t seconds;    					// 1 byte	//Сохраненное значение секунд таймера
	uint8_t melody;    					// 1 byte	//Мелодия таймера
	
	uint8_t reserve1;    				// 1 byte
	uint8_t reserve2;    				// 1 byte	
	uint8_t reserve3;    				// 1 byte
	uint8_t reserve4;    				// 1 byte
	uint8_t reserve5;    				// 1 byte
								
} TIMER_TypeDef;							// in total - 8 byte

typedef struct
{
	int8_t minutes;							//Минуты таймера для обратного отсчёта
	int8_t seconds;							//Секунды таймера для обратного отсчёта	
	uint8_t melody_00;					//Последний сохраненный номер мелодии таймера
	int16_t melody_counter;			//Счетчик мелодий таймера
	
} TIMER_RAM_TypeDef;					//Параметры таймера для обработки в оперативной памяти

TIMER_RAM_TypeDef Timer;			//Параметры таймера для обработки в оперативной памяти

typedef struct {
	uint8_t centuary;       		// 1 byte
	uint8_t time_format;    		// 1 byte
	uint8_t	effect_dots;				// 1 byte
	uint8_t	noise;    					// 1 byte
	uint8_t	rainbow_period;    	// 1 byte
	uint8_t	effect_change;    	// 1 byte
	uint16_t leds_hue;    			// 2 byte

	uint8_t volume_menu;    		// 1 byte //Громкость меню
	uint8_t leds_min;    				// 1 byte	//Минимальная яркость светодиодов (0-9)
	uint8_t leds_max;    				// 1 byte	//Максимальная яркость светодиодов (0-9)
	uint8_t brg_min;    				// 1 byte	//Минимальная яркость ламп (0-9)
	uint8_t brg_max;    				// 1 byte	//Максимальная яркость ламп (0-9)
//	uint8_t BRG_min;    				// 1 byte	//Минимальная яркость ламп (BRG_MIN - BRG_MAX)	
//	uint8_t BRG_max;    				// 1 byte	//Максимальная яркость ламп (BRG_MIN - BRG_MAX)
	uint8_t reserve0;    				// 1 byte	
	uint8_t reserve1;    				// 1 byte
	uint8_t effect_seconds;    	// 1 byte	//Скрытый эффект бегущих секунд
	
	uint16_t ADC_max;    				// 2 byte	//Максимальное значение освещенности 
	uint16_t ADC_min;    				// 2 byte	//Минимальное значение освещенности
	uint8_t reserve2;    				// 1 byte	
	uint8_t reserve3;    				// 1 byte
	uint8_t reserve4;    				// 1 byte
	uint8_t reserve5;    				// 1 byte
	uint8_t reserve6;    				// 1 byte
	
	TIMER_TypeDef Timer;				//Параметры таймера для сохранения во FLASH
	ALARM_TypeDef Alarm[2];			//Параметры будильника для сохранения во FLASH
	
	uint32_t oct[8];						// 4*8=32 byte //Настройки октав для мелодий
	
	// !!! Full size (bytes) must be a multiple of 4 bytes (32 bit) !!!
} Settings_TypeDef;						//Структура с настройками для записи во FLASH

volatile Settings_TypeDef S;

//================================================ 	BUTTONS	 ================================================//
typedef struct {
	
	uint8_t state;					//Состояние кнопки (0 - не нажата, 1 - короткое нажатие, 2 - длительное нажатие, 5 - кнопка обрабатывается)
	uint32_t buttoncounter;	//Счетчик для кнопки
	
	uint32_t click_counter;	//Счетчик для вычисления скорости кликов
	uint8_t click_speed;		//Скорость кликов

	//Автоповтор при удержании (в режиме настройки). Всё пишет прерывание (Buttons_Check),
	//основной цикл только забирает накопленные шаги — см. Get_Click_Diff()
	uint8_t repeat_pending;		//Шаги, которые основной цикл ещё не забрал
	uint8_t repeat_count;			//Сколько шагов уже было за это удержание (0 — автоповтора нет)
	uint8_t repeat_interval;	//Текущая пауза между шагами, мс
	uint8_t repeat_timer;			//мс до следующего шага

	uint8_t release_counter;	//Сколько мс подряд кнопка отпущена (подтверждение отпускания, RELEASE_DEBOUNCE)

} Button_TypeDef;

typedef struct {
	
	Button_TypeDef Button[2];
	uint8_t id;										//Номер кнопки, находящейстя в данный момент в обработке
	int32_t any_action_counter;		//Счетчик с момента любого действия
	
	uint8_t both_press;						//Состояние двойного нажатия
	
	bool melody_flag;							//Флаг необходимости воспроизведения мелодии
	
} ButtonArray_TypeDef;

volatile ButtonArray_TypeDef A;		//структура для кнопок

//================================================ 	LEDS & ADC ================================================//
extern uint16_t LEDbuffer[LED_BUFFER_SIZE];
//volatile double  hue = 0.0;
//volatile double  hue_menu = 0.0;
volatile uint32_t delay_hue_user = 0; 	//период радуги, заданный пользователем
volatile float hsv_v_user = 0.0;
volatile float hsv_v_increase = 0.0;		//variable for smooth increase of LEDs brightness

uint32_t adc_value = 0;
float light = 0.0;
uint8_t BRG_min;    										//Минимальная яркость ламп (BRG_MIN - BRG_MAX)	
uint8_t BRG_max;    										//Максимальная яркость ламп (BRG_MIN - BRG_MAX)
//================================================ 	DS3231	 ================================================//
volatile DS3231_Struct_TypeDef DS3231;  //There are saving all DS3231 data

//================================================ 	OTHERS	 ================================================//
volatile Display_TypeDef D;		//struct of Nixie Display
uint32_t dlit;
uint8_t DS3231_A_I[2];	//прерывания будильников для проверки
//HAL_StatusTypeDef I2C_FLAG_TEST;
uint32_t reset_flags;		//Причина последнего сброса (копия RCC->CSR при старте), см. main()

//Текущее время, которое OpenOCD записывает после прошивки (tools/openocd_time.tcl).
//Лежит по адресу 0x20000000 вне .data/.bss (секция .prog_time в линкер-скрипте):
//стартовый код его не трогает, и оно переживает программный сброс. Если OpenOCD его
//не записал (другой прошивальщик, отладчик), Set_Default() берёт время сборки.
#define PROG_TIME_MAGIC 0x54494D45UL	//"TIME"
typedef struct {
	uint32_t magic;		//PROG_TIME_MAGIC
	uint32_t date;		//BCD 0xYYYYMMDD
	uint32_t time;		//BCD 0x00HHMMSS
	uint32_t check;		//magic ^ date ^ time
} Prog_Time_TypeDef;
static volatile Prog_Time_TypeDef prog_time __attribute__((section(".prog_time")));

/* USER CODE END 0 */

/**
  * @brief  The application entry point.
  * @retval int
  */
int main(void)
{
  /* USER CODE BEGIN 1 */
	//Запоминаем причину сброса и сразу очищаем флаги. Сами они сбрасываются
	//только при отключении питания: без очистки флаг программного сброса после
	//прошивки оставался бы взведённым, и любой следующий сброс (кнопкой NRST или
	//сторожевым таймером) снова сбрасывал бы настройки и время в Set_Default().
	reset_flags = RCC->CSR;
	__HAL_RCC_CLEAR_RESET_FLAGS();

	//Щелчок пищалки при включении. После сброса PA15 работает как вход JTAG (JTDI)
	//со встроенной подтяжкой к питанию: через R27 она приоткрывает VT12, и пищалка
	//щёлкает, пока TIM2 не заберёт вывод себе (несколько миллисекунд: запуск кварца,
	//HAL_Init, инициализация периферии). Поэтому первым делом отключаем JTAG (SWD для
	//программатора остаётся) и держим PA15 обычным выходом в нуле.
	__HAL_RCC_GPIOA_CLK_ENABLE();
	__HAL_RCC_AFIO_CLK_ENABLE();
	__HAL_AFIO_REMAP_SWJ_NOJTAG();
	GPIOA->BRR = GPIO_PIN_15;
	GPIOA->CRH = (GPIOA->CRH & ~(0xFUL << 28)) | (0x2UL << 28);	//PA15: выход 2 МГц, 0
  /* USER CODE END 1 */

  /* MCU Configuration--------------------------------------------------------*/

  /* Reset of all peripherals, Initializes the Flash interface and the Systick. */
  HAL_Init();

  /* USER CODE BEGIN Init */

  /* USER CODE END Init */

  /* Configure the system clock */
  SystemClock_Config();

  /* USER CODE BEGIN SysInit */
	//MX_PVD_Init();		//Init PVD level and interrupt mode  
	
//	__HAL_RCC_I2C1_CLK_ENABLE();
 // HAL_Delay(10);
 // __HAL_RCC_I2C1_FORCE_RESET();
 // HAL_Delay(10);
 // __HAL_RCC_I2C1_RELEASE_RESET();
 // HAL_Delay(10);
	
  /* USER CODE END SysInit */

  /* Initialize all configured peripherals */
  MX_GPIO_Init();
	HV(0);
  MX_DMA_Init();
  MX_TIM2_Init();
  MX_TIM3_Init();
  MX_ADC1_Init();
  MX_SPI2_Init();
  MX_TIM4_Init();
	//Быстрый старт: преобразователь 170 В включаем заранее, пока все аноды закрыты и лампы
	//не горят. За оставшуюся инициализацию (~40 мс) он успевает зарядиться, и лампы загораются
	//сразу с запуском индикации. HV509_Clear() переводит выходы катодов в известное состояние.
	HV509_Clear();
	HV(1);
	__HAL_RCC_I2C1_CLK_ENABLE();
  HAL_Delay(10);
  __HAL_RCC_I2C1_FORCE_RESET();
  HAL_Delay(10);
  __HAL_RCC_I2C1_RELEASE_RESET();
  HAL_Delay(10);	
  MX_I2C1_Init();
  /* USER CODE BEGIN 2 */
	//Плеер: TIM2 и DMA под синтез синуса (SOUND_SINE в rtttl.h). До первого Play_Music()
	rtttl_init();
	HAL_ADC_Start(&hadc1);

	FLASH_Init();
	ws2812_init();		
	Chg_BRG_All(0);
	
	//---- Быстрый старт. Раньше лампы загорались через ~300 мс после подачи питания: до них
	//шли настройка будильников в DS3231 (~100 мс пауз) и 50 замеров освещённости через 2 мс
	//(~125 мс). Теперь до запуска индикации делается только нужное для первого кадра,
	//а медленное — уже при горящих лампах.

	//Set Time, Date, Year if it's Software reset.
	Set_Default();
	//Проверка настроек во Flash (быстро, без DS3231)
	bool settings_fixed = Check_Settings();
	//Текущее время для первого кадра
	DS3231_Get_Data();

	//Calculate max LEDs brightness
	delay_hue_user = RAINBOW_PERIOD(S.rainbow_period);
	
	//Получаем стартовый цвет светодиодов из настроек
	D.h_all = S.leds_hue;
	D.rand_h_all = S.leds_hue;
	
	Display_Init();
	//Яркость по освещённости для первого кадра. Строго после Display_Init(): та ставит
	//D.brg_all = BRG_START (максимум), и лампы вспыхнули бы на полную яркость
	Light_Init();

	HV509_Clear();
	D.menu = TIME;
	D.state = BROWSING;
	Chg_BRG_All(D.brg_all);
	
	//Первый кадр — сразу текущее время, без эффекта смены цифр (иначе цифры проявлялись бы из пустоты)
	Show_TIME();
	for (uint8_t i = 1; i < LAMPS_NUMBER; i++)
		D.Lamp[i].Num_Prew = D.Lamp[i].Num_Set = D.Lamp[i].Num;

	DS3231.seconds_prew = X;

	Buttons_Reset();

	//Индикация запущена — лампы загораются (170 В включено заранее, сразу после MX_TIM4_Init).
	//Раньше перед ним стоял ещё и HAL_TIM_Base_Start(): TIM4 запускался дважды.
	//Вместе с ней — работа раз в 1 мс из SysTick: кнопки, яркость ламп, эффекты
	Tick_1ms_Enable();
	HAL_TIM_Base_Start_IT(&htim4);

	//---- Дальше — уже при горящих лампах
	//Установка базовых параметров RTC и сброс прерываний будильников
	DS3231_Init();
	//HAL_Delay(5);
	//Будильники в DS3231, калибровка датчика света кнопками, сохранение исправленных настроек
	Check_All_Data(settings_fixed);
	FLASH_ReadSettings();   	//Read settings from FLASH
	//Сторожевой таймер запускаем последним: до этого места старт может идти
	//долго (опрос DS3231, мелодия первого запуска), а дальше его сбрасывает основной цикл
	Watchdog_Start();
  /* USER CODE END 2 */

  /* Infinite loop */
  /* USER CODE BEGIN WHILE */
	uint32_t rtc_poll_tick = HAL_GetTick();	//Когда последний раз опрашивали DS3231
	uint32_t light_tick = rtc_poll_tick;			//Когда последний раз обновляли яркость и подсветку
	bool rtc_ok = true;											//Последний опрос DS3231 удался
	while (1)
  {
		Watchdog_Refresh();	//Основной цикл жив — сторож не перезагружает часы
		uint32_t now = HAL_GetTick();

//================================================		GET DS3231 DATA		================================================//
		//Раз в DS3231_POLL_MS. Если DS3231 не ответил — раз в секунду: каждая неудачная
		//попытка стоит времени, и меню с кнопками иначе начали бы тормозить
		if (now - rtc_poll_tick >= (rtc_ok ? DS3231_POLL_MS : DS3231_RETRY_MS)) {
			rtc_poll_tick = now;
			rtc_ok = DS3231_Get_Data();

			//Проверки ниже — только по свежим данным
			if (rtc_ok) {
//================================================      ПРОВЕРКА БИТА ТЫСЯЧЕЛЕТИЯ      ================================================//
				//If centuary bit is set in month register
				if(DS3231._month & DS3231_FLAG_CENTURY) {
					//reset centuary flag
					DS3231_Write_Byte(DS3231_MONTH, DS3231.month & ~DS3231_FLAG_CENTURY);
					S.centuary = (S.centuary+1 > 99 ? 20 : S.centuary+1); //Годы 2000..9999 (четыре лампы), после 9999 — снова 2000
					FLASH_WriteSettings();        //Write centuary to FLASH
					HAL_Delay(5);
				}
//================================================      29 ФЕВРАЛЯ В НЕВИСОКОСНЫЙ ГОД      ================================================//
				//DS3231 хранит только две цифры года и считает високосным каждый год, кратный 4,
				//включая «00». Поэтому в 2100, 2200, 2300, 2500... годах после 28 февраля он покажет
				//несуществующее 29-е, и дальше часы отставали бы на день. Переводим на 1 марта.
				//(Если часы были выключены весь этот день, DS3231 на батарейке пройдёт его сам,
				//и дату придётся поправить вручную.)
				if (DS3231.month == 0x02 && DS3231.date == 0x29 && !Is_Leap_Year(Current_Year())) {
					DS3231_Write_Date(0x01, 0x03);
					DS3231_Get_Data();		//Сразу показываем исправленную дату
				}
			}
		}

//================================================		OVERHEAT TEST		================================================//
		//Temp_Test();
//================================================		GET ADC		================================================//
		//Раз в LIGHT_POLL_MS — примерно как раньше на каждом круге цикла: с таким шагом фильтр
		//АЦП усредняет освещённость меньше чем за секунду, и яркость меняется так же плавно
		if (now - light_tick >= LIGHT_POLL_MS) {
			light_tick = now;
			//Получаем значение освещенности
			adc_value = (uint16_t)HAL_ADC_GetValue(&hadc1);
			//Производим фильтрацию значения освещенности
			adc_value = ADC_filter(adc_value);

			//Яркость ламп и подсветки по освещенности
			Light_Update();

			//Обновляем подсветку
			Set_LEDs();
		}

		//Проверяем будильники
		Check_Alarms();
		
		//Если находимся в режиме просмотра
		if (D.state == BROWSING) {
			
			//Флаг обработки одного из текущих будильников (необходим, чтобы одновременно не сбрасывались оба будильника при длительном нажатии)
			bool processed_flag = 0;
			//При коротком нажатии откладываем будильник — все звонки, что идут сейчас, в том числе
			//будильник, сработавший «в фоне», пока звенел другой. Раньше откладывался только
			//звучащий, а фоновый тут же начинал звенеть, и казалось, что откладывание не сработало
			if(A.Button[R_BUTTON].state == SHORT_PRESS || A.Button[L_BUTTON].state == SHORT_PRESS || A.both_press == SHORT_PRESS) {

				if(Alarm[0].state > 2 || Alarm[1].state > 2) {
					//Звонок замолкает
					Play_Music(PLAY_PAUSE, 1, 0, 0);
					for (uint8_t i=0; i<2; i++){
						//Если это был последний звонок — будильник отработал: короткий сигнал
						if (Alarm[i].state >= 2 && Alarm_Snooze(i))
							Play_Music(PLAY_SYSTEM, SONG_A_RESET, S.Alarm[i].volume, SYS_OCTAVE);
					}
					Buttons_Reset();
				}
			}
			
			//При длительном нажатии любой нопки или двойном нажатии включаем/выключаем будильник
			if (A.Button[L_BUTTON].state == LONG_PRESS || A.Button[R_BUTTON].state == LONG_PRESS || A.both_press == LONG_PRESS)	{
				//если будильник активен, то при длительном нажатии отключаем звук и отменяем повторы				
				if(Alarm[0].state != 0 || Alarm[1].state != 0) {
					//Перебираем будильники со статусом в порядке 3 -> 2 -> 1
					for (uint8_t j = 3; j > 0; j--){
						//Перебираем будильники с номерами 0 -> 1
						for (uint8_t i=0; i<2; i++){
							//Находясь в меню просмтора времени будильника, \
							При длительном нажатии, если соседний будильник находится в обработке (state==1) \
							Получаем возможность перейти в настройки без отключения будильника
							if(!processed_flag && Alarm[i].state == j && (j==1 ? (D.menu != (i==0 ? A1_TIME : A0_TIME)) : 1)) {
								processed_flag = 1;
								//Воспроизводим паузу
								Play_Music(PLAY_PAUSE, 1, 0, 0);
								//Повторы отменяются, мелодия на следующий день, будильник снова раз в сутки
								Alarm_Finish(i);
								//Воспроизводим короткую мелодию
								Play_Music(PLAY_SYSTEM, SONG_A_RESET, S.Alarm[i].volume, SYS_OCTAVE);
							}
						}
					}
				}
				//Если какой-то будильник обработан - сбрасываем состояние кнопок
				if(processed_flag) Buttons_Reset();
			}

			//Если в режиме таймера нажимаем кнопки - запускаем настройку таймера
			if(A.Button[R_BUTTON].state == SHORT_PRESS || A.Button[L_BUTTON].state == SHORT_PRESS || A.Button[L_BUTTON].state == LONG_PRESS || A.Button[R_BUTTON].state == LONG_PRESS){
				if(D.menu == TIMER) {
					Timer.melody_counter = TIMER_START;
					if (rtttl_check() == PLAY_MELODY) Play_Music(PLAY_PAUSE, 1, 0, 0);
					D.state = SETTINGS;
					//Иначе ходим по параметрам
				} else if(A.Button[R_BUTTON].state == SHORT_PRESS || A.Button[L_BUTTON].state == SHORT_PRESS) {
					//Правая кнопка — шаг вперёд, интонация вверх; левая — назад, интонация вниз
					Play_Music(PLAY_SYSTEM, A.Button[R_BUTTON].state == SHORT_PRESS ? SONG_NEXT_PARAM : SONG_PREV_PARAM, S.volume_menu, SYS_OCTAVE);
					Effect_Request();
					Show_Menu(A.Button[R_BUTTON].state == SHORT_PRESS ? 1 : -1);
					Buttons_Reset();
				}
			}
			
			Show_Menu(0);
			
			//Возвращаемся к просмотру времени с применением эффекта по истечению счетчика
			if (A.any_action_counter < TIME_WATCH && D.menu != TIME && D.menu != TIMER) {
				Display_Switch(TIME, BROWSING);
			}

//================================================		GO TO SETTING MENU	================================================//

			//Если двойное нажатие - переходим в настройки
			if(A.both_press == SHORT_PRESS) {
				//Если в режиме таймера - сохраняем значение таймера
				if(D.menu == TIMER) {
					//Сохраняем в структуру, если значение не 00:00
					if (Timer.minutes != 0 || Timer.seconds != 0){
						//Write fresh settings to FLASH
						//FLASH_WriteSettings();
						//HAL_Delay(2);
						//Read fresh settings from FLASH
						//FLASH_ReadSettings();
						Timer.melody_counter = TIMER_START;
						S.Timer.minutes = Timer.minutes;
						S.Timer.seconds = Timer.seconds;
						Play_Music(PLAY_SYSTEM, SONG_SAVE, S.volume_menu, SYS_OCTAVE);
						//Если 00:00 - выходим из таймера
					} else {
						Timer.melody_counter = TIMER_STOP;
						/*if(S.timer_melody == 0 && timer_seconds == 0 && timer_minutes == 0) {
							timer_melody_00 = timer_melody_00+1 > SONG_LAST ? 1 : timer_melody_00+1;
						}*/
						Play_Music(PLAY_SYSTEM, SONG_EXIT, S.volume_menu, SYS_OCTAVE);
						Display_Switch(TIME, BROWSING);
					}
				//В любом другом режиме - переходим в настройки
				} else {
					FLASH_ReadSettings();    		//Get fresh settings from FLASH
					
					//Если перешли в меню настройки - играем звук входа в настройки
					Play_Music(PLAY_SYSTEM, SONG_GOTO_SETTINGS, S.volume_menu, SYS_OCTAVE);
					
					//Зашли в настройку времени
					if(D.menu == TIME){
						//Если формат времени 24 часовой
						if (DS3231_FLAG_1224 & ~DS3231._hours) D.Lamp[0].Dot1_State = D.Lamp[0].Dot2_State = 1;
						//Если формат времени 12 часовой
						else {
							if (DS3231._hours & DS3231_FLAG_AMPM) {
								D.Lamp[0].Dot2_State = 1;//PM - верхняя точка
								D.Lamp[0].Dot1_State = 0; //AM - нижняя точка
							} else {
								D.Lamp[0].Dot2_State = 0;//PM - верхняя точка
								D.Lamp[0].Dot1_State = 1; //AM - нижняя точка
							}
						}
					//Зашли в настройку будильника
					} else if (D.menu == A0_TIME || D.menu == A1_TIME){	//Раньше здесь дважды было A0_TIME
						uint8_t Alarm_Number = D.menu == A0_TIME ? 0 : 1;
						
						//Если формат времени 24 часовой
						if (DS3231_FLAG_1224 & ~DS3231.A[Alarm_Number]._hours) D.Lamp[0].Dot1_State = D.Lamp[0].Dot2_State = 1;
						//Если формат времени 12 часовой
						else {
							if (DS3231.A[Alarm_Number]._hours & DS3231_FLAG_AMPM){
								D.Lamp[0].Dot2_State = 1;//PM - верхняя точка
								D.Lamp[0].Dot1_State = 0; //AM - нижняя точка
							} else {
								D.Lamp[0].Dot2_State = 0;//PM - верхняя точка
								D.Lamp[0].Dot1_State = 1; //AM - нижняя точка
							}
						}
					}
					D.state = SETTINGS;
				}
				Buttons_Reset();
			}
				
			//Если длительное нажатие правой или левой кнопки - работаем с будильниками
			if (D.menu != TIMER && D.state == BROWSING && (A.Button[L_BUTTON].state == LONG_PRESS || A.Button[R_BUTTON].state == LONG_PRESS)) {
					//Если длительно нажата левая кнопка - работаем с I будильником, если правая - со II 
					uint8_t Alarm_Number = (A.Button[L_BUTTON].state == LONG_PRESS) ? 0 : 1;
					
					//Если находились в основном меню или в меню другого будильника - переходим в меню I или II будильника
					if ((D.menu >= TIME && D.menu <= SETS9) || (Alarm_Number != ((D.menu >= A0_TIME && D.menu <= A0_INTERVAL) ? 0 : 1))) {
						Display_Switch(Alarm_Number == 0 ? A0_TIME : A1_TIME, BROWSING);
						Play_Music(PLAY_SYSTEM, SONG_GOTO_ALARM, S.volume_menu, SYS_OCTAVE);
					//Если находились в меню I или II будильника - включаем / отключаем I или II будильник
					} else {

						uint8_t FLAG_AIE = (Alarm_Number == 0 ? DS3231_FLAG_A1IE : DS3231_FLAG_A2IE);
						//Отключить будильник
						if (DS3231.control & FLAG_AIE){
							DS3231_Alarm_Every_Time(Alarm_Number, 0);
							DS3231_A_I[Alarm_Number] = 0;
							Play_Music(PLAY_SYSTEM, SONG_A_OFF, S.volume_menu, SYS_OCTAVE);
						//Включить будильник
						}	else	{
							DS3231_Alarm_Every_Time(Alarm_Number, 1);
							DS3231_A_I[Alarm_Number] = 1;
							Play_Music(PLAY_SYSTEM, SONG_A_ON, S.volume_menu, SYS_OCTAVE);
						}
						//обнуляем все счетчики и выходим
						Reset_Alarm(Alarm_Number);
					}
					Buttons_Reset();
				}
			
			//Действие при длительном нажатии обеих кнопок
			if (A.both_press == LONG_PRESS)	{
				//Читаем данные из FLASH
				FLASH_ReadSettings();
				Timer.melody_counter = TIMER_STOP;
				//Запрос эффекта смены цифр теперь делает Display_Switch() вместе со сменой меню
				//Если находимся в главном меню - запускаем настройку таймера
				if(D.menu == TIME) {
					Play_Music(PLAY_SYSTEM, SONG_GOTO_TIMER, S.volume_menu, SYS_OCTAVE);
					//S.timer_melody_counter = TIMER_STOP;
					Display_Switch(TIMER, SETTINGS);
					Timer.minutes = S.Timer.minutes;
					Timer.seconds = S.Timer.seconds;
					Show_Menu(0);
				//Выходим к просмотру времени
				} else {
					//Сбратываем возможный счетчик таймера
					if(D.menu == TIMER && S.Timer.melody == 0 && Timer.seconds == 0 && Timer.minutes == 0) Timer.melody_00 = Timer.melody_00+1 > SONG_LAST ? 1 : Timer.melody_00+1;
					//S.timer_melody_counter = TIMER_STOP;
					Display_Switch(TIME, BROWSING);
					Play_Music(PLAY_SYSTEM, SONG_EXIT, S.volume_menu, SYS_OCTAVE);
				}
				Buttons_Reset();
			}
		}
		
//================================================		SETTING MENU	================================================//			
		if (D.state == SETTINGS) {
			
			//Определяем дефолтное изменения + или -
			int8_t diff = 0;
			
			uint8_t Alarm_Number = 0;
			
			switch (D.menu) {
				//Настройка таймера
				case TIMER: {
					//XX:YY
					int8_t XX = D.Lamp[1].Num*10 + D.Lamp[2].Num;
					int8_t YY = D.Lamp[3].Num*10 + D.Lamp[4].Num;
					
					//Определяем направление изменения + или -
					diff = Get_Click_Diff(1, 10, 30);
					
					XX = YY+diff > 59 ? (XX+1 > 99 ? 0 : (XX+1 < 0 ? 99 : XX+1)) : (YY+diff < 0 ? (XX-1 < 0 ? 99 : XX-1) : XX);
					YY = YY+diff > 59 ? 0 : (YY+diff < 0 ? 59 : YY+diff);

					//Выводим новые значения на дисплей
					D.Lamp[1].Num = XX/10;		//вывели старший разряд Xx:xx
					D.Lamp[2].Num = XX%10;		//вывели младший разряд xX:xx
					D.Lamp[3].Num = YY/10;		//вывели старший разряд xx:Xx
					D.Lamp[4].Num = YY%10;		//вывели младший разряд xx:xX
				
					//Короткое нажатие при значении таймера 00:00 - выход к просмотру времени
					if (A.both_press == SHORT_PRESS && XX == 0 && YY == 0) {
						Timer.melody_counter = TIMER_STOP;
						D.menu = TIME;
						D.state = BROWSING;
						if(S.Timer.melody == 0 && Timer.seconds == 0 && Timer.minutes == 0) {
							Timer.melody_00 = Timer.melody_00+1 > SONG_LAST ? 1 : Timer.melody_00+1;
						}
						Play_Music(PLAY_SYSTEM, SONG_EXIT, S.volume_menu, SYS_OCTAVE);
						Buttons_Reset();
					}
					
					if ((A.both_press == SHORT_PRESS || Timer.melody_counter > TIMER_STOP) && (XX != 0 || YY != 0)) {
						if (A.both_press == SHORT_PRESS) {
							Play_Music(PLAY_SYSTEM, SONG_SAVE, S.volume_menu, SYS_OCTAVE);
							S.Timer.minutes = XX;
							S.Timer.seconds = YY;
							Buttons_Reset();
						}
						Timer.minutes = XX;
						Timer.seconds = YY;
						D.state = BROWSING;
					}
					//Buttons_Reset();
				}	break;
				
				//Настройка времени
				case A1_TIME:
					Alarm_Number = 1;
				case A0_TIME:	
				case TIME: {
					//XX:YY
					int8_t XX = D.Lamp[1].Num*10 + D.Lamp[2].Num;
					int8_t YY = D.Lamp[3].Num*10 + D.Lamp[4].Num;
					
					//Определяем направление изменения + или -
					diff = Get_Click_Diff(1, 10, 30);
					
					//Если формат времени 24 часовой
					if (DS3231_FLAG_1224 & ~(D.menu==TIME ? DS3231._hours : (D.menu==A0_TIME ? DS3231.A[0]._hours : DS3231.A[1]._hours))) {
						XX = YY+diff > 59 ? (XX+1 > 23 ? 0 : (XX+1 < 0 ? 23 : XX+1)) : (YY+diff < 0 ? (XX-1 < 0 ? 23 : XX-1) : XX);
						YY = YY+diff > 59 ? 0 : (YY+diff < 0 ? 59 : YY+diff);		
					//Если формат времени 12 часовой
					} else {
						uint8_t XX_prew = XX;
						XX = YY+diff > 59 ? (XX+1 > 12 ? 14 : (XX+1 < 1 ? 13 : XX+1)) : (YY+diff < 0 ? (XX-1 < 1 ? 13 : XX-1) : XX);
						YY = YY+diff > 59 ? 0 : (YY+diff < 0 ? 59 : YY+diff);

						if ((XX != XX_prew)  && ((XX==12 && XX_prew==11) || (XX==11 && XX_prew==12))){
							//change dots state
							D.Lamp[0].Dot1_State = !D.Lamp[0].Dot1_State;
							D.Lamp[0].Dot2_State = !D.Lamp[0].Dot2_State;
						}
						
						if (XX==13 || XX==14) XX = (XX==13 ? 12 : (XX==14 ? 1 : XX));
					}

					//Выводим новые значения на дисплей
					D.Lamp[1].Num = XX/10;		//вывели старший разряд Xx:xx
					D.Lamp[2].Num = XX%10;		//вывели младший разряд xX:xx
					D.Lamp[3].Num = YY/10;		//вывели старший разряд xx:Xx
					D.Lamp[4].Num = YY%10;		//вывели младший разряд xx:xX
				
					//При нажатии обеих кнопок сохраняем настройки и никуда не переходим
					if (A.both_press == SHORT_PRESS)	{
						
						if (D.menu == TIME) Set_Time();
						else Set_Alarm(Alarm_Number);
						
						Play_Music(PLAY_SYSTEM, SONG_SAVE, S.volume_menu, SYS_OCTAVE);
						Buttons_Reset();
						//Выходим в режим просмотра
						D.state = BROWSING;
					}
				}	break;
				
				//Настройка мелодии будильника
				case A1_MELODY:
					Alarm_Number = 1;
				case A0_MELODY:	{
					//сохраняем номер мелодии в переменную
					int8_t a_melody = D.Lamp[3].Num*10 + D.Lamp[4].Num;
					
					if (Buttons_Step_Pending()){		//Короткое нажатие или шаг автоповтора при удержании
						//Прерываем текущее воспроизведение и устанавливаем коротку паузу
						Play_Music(PLAY_PAUSE, 1, 0, 0);
						//Определяем направление изменения + или -
						//diff = Get_Click_Diff(1, 5, 10);
						int8_t a_m = a_melody + Get_Click_Diff(1, 5, 10);
						a_melody = (a_m > SONG_LAST ? 0 : (a_m < 0 ? SONG_LAST : a_m));
						//if (a_melody > 99) a_melody = 0;
						
						//Выводим новые значения на дисплей
						D.Lamp[3].Num = a_melody/10;
						D.Lamp[4].Num = a_melody%10;
						//Устанавливаем флаг запроса воспроизведения
						A.melody_flag = 1;
						//Взвели счетчик нахождения в меню
						A.any_action_counter = TIME_SETS;
					}
					
					//Воспроизводим мелодию, если пользователь не трогает ручку дольше, чем TIME_NoTouch
					if (A.any_action_counter < TIME_NoTouch && A.melody_flag) {
						A.melody_flag = 0;
						if(a_melody != 0){
							//Если установлен 0, воспроизводим последнюю сохраненную
							Play_Music(PLAY_MELODY, a_melody, D.menu==A0_MELODY ? S.Alarm[0].volume : S.Alarm[1].volume, Get_Octave(a_melody));
						} else {
							Play_Music(PLAY_MELODY, D.menu==A0_MELODY ? DS3231_Get_Melody(0) : DS3231_Get_Melody(1), \
													D.menu==A0_MELODY ? S.Alarm[0].volume : S.Alarm[1].volume, \
													Get_Octave(D.menu==A0_MELODY ? DS3231_Get_Melody(0) : DS3231_Get_Melody(1)));
						}
					}
					
					//Продлеваем время нахождения в меню, пока мелодия не доиграла
					if (rtttl_check() == PLAY_MELODY && A.melody_flag == 0) A.any_action_counter = TIME_NoTouch-1;
					
					//При нажатии обеих кнопок сохраняем настройки и никуда не переходим
					if (A.both_press == SHORT_PRESS)	{
						
						//Экономим ресурс FLASH, если значение не изменено
						if(S.Alarm[Alarm_Number].melody == a_melody){
							Play_Music(PLAY_SYSTEM, SONG_SAVE, S.volume_menu, SYS_OCTAVE);
							Buttons_Reset();
							//Выходим в режим просмотра
							D.state = BROWSING;							
						} else {
							//Записываем номер мелодии  в FLASH.
							S.Alarm[Alarm_Number].melody = a_melody;						
						}
						//Записываем номер мелодии в EEPROM
						//Если установлен ноль, оставляем предыдущее значение
						if (a_melody != 0 && a_melody < 100) DS3231_Set_Melody(Alarm_Number, a_melody);
					}
				}	break;
				
				//Настройка громкости будильника
				case A1_VOLUME:
					Alarm_Number = 1;
				case A0_VOLUME:	{
					//сохраняем номер мелодии в переменную
					int8_t a_volume = D.Lamp[4].Num;

					if (Buttons_Step_Pending()){		//Короткое нажатие или шаг автоповтора при удержании
						//Определяем направление изменения + или -
						//diff = Get_Click_Diff(1, 1, 1);
						int8_t a_v = a_volume + Get_Click_Diff(1, 1, 1);
						a_volume = (a_v > 9 ? 9 : (a_v < 1 ? 1 : a_v));
						//Выводим новые значения на дисплей
						D.Lamp[4].Num = a_volume;
						//Воспроизводим мелодию для определения громкости
						Play_Music(PLAY_SYSTEM, SONG_FIRST_START, a_volume, SYS_OCTAVE);
					}
					//При нажатии обеих кнопок сохраняем настройки и никуда не переходим
					if (A.both_press == SHORT_PRESS)	{
						S.Alarm[Alarm_Number].volume = a_volume;
					}
				}	break;
				
				//Настройка времени воспроизведения мелодии в минутах
				case A1_DURATION:
					Alarm_Number = 1;
				case A0_DURATION:	{
					//сохраняем интервал в минутах
					int8_t a_duration = D.Lamp[3].Num*10 + D.Lamp[4].Num;

					//Определяем направление изменения + или -
					//diff = Get_Click_Diff(1, 1, 1);
					int8_t a_d = a_duration + Get_Click_Diff(1, 1, 1);
					a_duration = (a_d > 20 ? 20 : (a_d < 1 ? 1 : a_d));
					
					//Выводим новые значения на дисплей
					D.Lamp[3].Num = a_duration/10;
					D.Lamp[4].Num = a_duration%10;
	
					//При нажатии обеих кнопок сохраняем настройки и никуда не переходим
					if (A.both_press == SHORT_PRESS)	{
						S.Alarm[Alarm_Number].duration = a_duration;
					}							
				}	break;
				
				//Настройка количества повторов будильника
				case A1_REPEATS:
					Alarm_Number = 1;
				case A0_REPEATS:	{
					//сохраняем количество повторов
					int8_t a_repeats = D.Lamp[3].Num*10 + D.Lamp[4].Num;

					//Определяем направление изменения + или -
					//diff = Get_Click_Diff(1, 1, 5);
					int8_t a_r = a_repeats + Get_Click_Diff(1, 1, 5);
					a_repeats = (a_r > 30 ? 30 : (a_r < 0 ? 0 : a_r));
					
					//Выводим новые значения на дисплей
					D.Lamp[3].Num = a_repeats/10;
					D.Lamp[4].Num = a_repeats%10;
					
					//При нажатии обеих кнопок сохраняем настройки и никуда не переходим
					if (A.both_press == SHORT_PRESS)	{
						S.Alarm[Alarm_Number].repeats = a_repeats;
					}
				}	break;
				
				//Настройка интервала между повторами
				case A1_INTERVAL:
					Alarm_Number = 1;
				case A0_INTERVAL:	{
					//сохраняем количество повторов
					int8_t a_interval = D.Lamp[3].Num*10 + D.Lamp[4].Num;

					//Определяем направление изменения + или -
					//diff = Get_Click_Diff(1, 5, 10);
					int8_t a_i = a_interval + Get_Click_Diff(1, 1, 5);
					a_interval = (a_i > 60 ? 60 : (a_i < 0 ? 0 : a_i));
					
					//Выводим новые значения на дисплей
					D.Lamp[3].Num = a_interval/10;
					D.Lamp[4].Num = a_interval%10;

					//При нажатии обеих кнопок сохраняем настройки и никуда не переходим
					if (A.both_press == SHORT_PRESS)	{
						S.Alarm[Alarm_Number].interval = a_interval;
					}					
				}	break;
				
				//Настройка даты
				case DATE:	{
					//MM:DD
					int8_t DD = D.Lamp[1].Num*10 + D.Lamp[2].Num;
					int8_t MM = D.Lamp[3].Num*10 + D.Lamp[4].Num;
					
					//определим количество дней в текущем месяце (с учётом високосного года)
					uint16_t year = Current_Year();
					int8_t days_max = Days_In_Month(MM, year);
					
					//Определяем направление изменения + или -
					//При очень большой скорости нажатий прибаляем количество дней	текущего месяца
					diff = Get_Click_Diff(1, 5, days_max);	
					
					uint8_t MM_prew = MM;
					MM = (DD+diff > days_max ? (MM+1 > 12 ? 1 : (MM+1 < 1 ? 12 : MM+1)) : (DD+diff < 1 ? (MM-1 < 1 ? 12 : MM-1) : MM));
					
					if (MM == MM_prew)
						DD = (DD+diff > days_max ? 1 : (DD+diff < 1 ? days_max : DD+diff));
					else {
						//определим количество дней в новом месяце
						days_max = Days_In_Month(MM, year);
						DD = (MM < MM_prew ? (MM == 1 ? 1 : days_max) : ((MM == 12 && MM_prew == 1) ? days_max : 1));
					}
					
					//Выводим новые значения на дисплей
					D.Lamp[1].Num = DD/10;
					D.Lamp[2].Num = DD%10;
					D.Lamp[3].Num = MM/10;
					D.Lamp[4].Num = MM%10;
				
					//При нажатии обеих кнопок сохраняем настройки и никуда не переходим
					if (A.both_press == SHORT_PRESS)	{
						Set_Date();
						Play_Music(PLAY_SYSTEM, SONG_SAVE, S.volume_menu, SYS_OCTAVE);
						Buttons_Reset();
						
						//Выходим в режим просмотра
						D.state = BROWSING;
					}
				}	break;
				
				//Настройка года
				case YEAR:	{
					//XXXX
					uint32_t XXXX = D.Lamp[1].Num*1000 + D.Lamp[2].Num*100 + D.Lamp[3].Num*10 + D.Lamp[4].Num;
					
					//Определяем направление изменения + или -
					//diff = Get_Click_Diff(1, 10, 50);
					int32_t XXXX_new = XXXX + Get_Click_Diff(1, 10, 50);
					XXXX = (XXXX_new > 9999 ? 9999 : (XXXX_new < 2000 ? 2000 : XXXX_new));	//Было до 2399
					
					//Выводим новые значения на дисплей
					D.Lamp[1].Num = XXXX/1000;				//Xxxx
					D.Lamp[2].Num = (XXXX/100)%10;		//xXxx
					D.Lamp[3].Num = (XXXX/10)%10;			//xxXx
					D.Lamp[4].Num = XXXX%10;					//xxxX
					
					//При нажатии обеих кнопок сохраняем настройки и никуда не переходим
					if (A.both_press == SHORT_PRESS)	{
						Set_Year();
						Play_Music(PLAY_SYSTEM, SONG_SAVE, S.volume_menu, SYS_OCTAVE);
						Buttons_Reset();
						
						//Выходим в режим просмотра
						D.state = BROWSING;
					}
				}	break;

				//Настройка мелодии таймера
				case SETS1:	{
					//сохраняем номер мелодии в переменную
					int8_t timer_melody = D.Lamp[3].Num*10 + D.Lamp[4].Num;
					
					if (Buttons_Step_Pending()){		//Короткое нажатие или шаг автоповтора при удержании
						//Прерываем текущее воспроизведение и устанавливаем коротку паузу
						Play_Music(PLAY_PAUSE, 1, 0, 0);
						//Определяем направление изменения + или -
						//diff = Get_Click_Diff(1, 5, 10);
						int8_t t = timer_melody + Get_Click_Diff(1, 5, 10);
						timer_melody = (t > SONG_LAST ? 0 : (t < 0 ? SONG_LAST : t));
						//if (timer_melody > 99) timer_melody = 0;
						
						//Выводим новые значения на дисплей
						D.Lamp[3].Num = timer_melody/10;
						D.Lamp[4].Num = timer_melody%10;
						//Устанавливаем флаг запроса воспроизведения
						A.melody_flag = 1;
						//Взвели счетчик нахождения в меню
						A.any_action_counter = TIME_SETS;
					}
					
					//Воспроизводим мелодию, если пользователь не трогает ручку дольше, чем TIME_NoTouch
					if (A.any_action_counter < TIME_NoTouch && A.melody_flag) {
						A.melody_flag = 0;
						if(timer_melody != 0){
							Play_Music(PLAY_MELODY, timer_melody, S.volume_menu==0 ? 1 : S.volume_menu, Get_Octave(timer_melody));
						//Если установлен 0, воспроизводим последнюю сохраненную
						} else {
							Play_Music(PLAY_MELODY, Timer.melody_00, S.volume_menu==0 ? 1 : S.volume_menu, Get_Octave(Timer.melody_00));
						}
					}
					
					//Продлеваем время нахождения в меню, пока мелодия не доиграла
					if (rtttl_check() == PLAY_MELODY && A.melody_flag == 0) A.any_action_counter = TIME_NoTouch-1;
					
					//При нажатии обеих кнопок сохраняем настройки и никуда не переходим
					if (A.both_press == SHORT_PRESS)	{
						//Записываем номер мелодии в FLASH.
						Timer.melody_00 = (timer_melody == 0 ? (S.Timer.melody == 0 ? Timer.melody_00 : S.Timer.melody) : timer_melody);						
						S.Timer.melody = timer_melody;

						//S.timer_melody_00 = (timer_melody == 0 ? S.timer_melody_00 : timer_melody);
					}
				}	break;
				
				//Настройка эффекта смены цифр
				case SETS2:	{
					//Значение меняется прямо в S.effect_change, как шум и точки: при выходе без
					//сохранения его вернёт FLASH_ReadSettings(). Раньше оно хранилось в цифре
					//лампы, а теперь лампа показывает ещё и пробную цифру (Effect_Demo_Digit)
					int8_t e = S.effect_change + Get_Click_Diff(1, 1, 1);
					S.effect_change = (e > 3 ? 0 : (e < 0 ? 3 : e));

					//Цифра значения раз в несколько секунд сменяется выбранным эффектом, новое
					//значение тоже появляется с ним (эффект лампы 4 работает и в режиме настройки,
					//см. Dynamic_Indication). Тип эффекта лампе ставит прерывание раз в 1 мс, но
					//здесь — сразу и до смены цифры: иначе смена с «без эффекта» на другой эффект
					//могла начаться ещё со старым типом и закончиться мгновенно
					D.Lamp[4].E_Type = S.effect_change;
					D.Lamp[4].Num = Effect_Demo_Digit(S.effect_change);
				}	break;

				//Настройка эффекта шума. Цифра значения шумит с выбранной силой (Effect_Noise_Demo)
				case SETS3:	{
					//Определяем направление изменения + или -
					int8_t n = S.noise + Get_Click_Diff(1, 1, 1);
					S.noise = n > 9 ? 9 : (n < 0 ? 0 : n);
					
					D.Lamp[4].Num = S.noise;				//значение шума эффектов
			
				}	break;
				
				//Настройка эффекта точек
				case SETS4:	{
					//Определяем направление изменения + или -
					int8_t e = S.effect_dots + Get_Click_Diff(1, 1, 1);
					//циклически перебираем эффекты точек
					S.effect_dots = e > 3 ? 0 : (e < 0 ? 3 : e);
					
					//Выводим новые значения на дисплей
					D.Lamp[4].Num = S.effect_dots;					

				}	break;
				
				//Настройка формата 24 или 12 часов
				case SETS5:	{
					//сохраняем значение формата
					//4 - 24 часа, 2 - 12 часов	
					//скопировали текущий формат
					uint8_t time_formar_original = S.time_format;
					int8_t time_format = D.Lamp[4].Num;// == 4 ? 0 : 1;

					//Определяем направление изменения + или -
					int8_t t_f = time_format + Get_Click_Diff(2, 2, 2);
					
					//циклически перебираем 
					time_format = t_f > 4 ? 2 : (t_f < 2 ? 4 : t_f);
					//Выводим новые значения на дисплей
					//24 - 24 часа, 12 - 12 часов
					D.Lamp[3].Num = (time_format == 4 ? 2 : 1);
					D.Lamp[4].Num = time_format;
				
					//При нажатии обеих кнопок сохраняем настройки и никуда не переходим
					if (A.both_press == SHORT_PRESS)	{
						
						time_format = (time_format == 4 ? 0 : 1);
						
						//0 - 24 часовой формат, 1 - 12 часовой формат
						if(time_format != time_formar_original) {
							S.time_format = time_format;
							//HV(0);
							//Write fresh settings to FLASH
							FLASH_WriteSettings();
							HAL_Delay(2);
							//Read fresh settings from FLASH 
							FLASH_ReadSettings();
							//HV(1);
							if (S.time_format==0) Set_Time_Format(0,0,0);
							else Set_Time_Format(1,1,1);
						}
						Play_Music(PLAY_SYSTEM, SONG_SAVE, S.volume_menu, SYS_OCTAVE);
						Buttons_Reset();
						//Выходим в режим просмотра
						D.state = BROWSING;
					}
				}	break;
				
				//Настройка громкости звуков меню
				case SETS6:	{
					//Определяем направление изменения + или -
					int8_t v_m = S.volume_menu + Get_Click_Diff(1, 1, 1);
					S.volume_menu = v_m > 9 ? 9 : (v_m < 0 ? 0 : v_m);
					
					//Выводим новые значения на дисплей
					D.Lamp[4].Num = S.volume_menu;

				}	break;
				
				//Настройка скорости изменения цвета подсветки
				case SETS7:	{
					//Определяем направление изменения + или -
					//diff = Get_Click_Diff(1, 1, 1);
					int8_t r_p = S.rainbow_period + Get_Click_Diff(1, 1, 1);
					S.rainbow_period = r_p > 9 ? 0 : (r_p < 0 ? 9 : r_p);
					
					//Calculate LEDs rainbow period
					delay_hue_user = RAINBOW_PERIOD(S.rainbow_period);
					
					//Выводим новые значения на дисплей
					D.Lamp[4].Num = S.rainbow_period;		 //Период радуги
				
					//При нажатии обеих кнопок сохраняем настройки и никуда не переходим
					if (A.both_press == SHORT_PRESS)	{
						S.leds_hue = (uint16_t)D.h_all;
					}
				}	break;
				
				//Настройка Максимальной и Минимальной яркости подсветки
				case SETS8:	{
					//Определяем направление изменения + или -
					diff = Get_Click_Diff(1, 1, 1);
					
					if (S.leds_min > S.leds_max) S.leds_min = S.leds_max;
						
					if (diff > 0){
						if (S.leds_max < 9) S.leds_max++;
						else {
							if (S.leds_min < S.leds_max) S.leds_min++;
						}
					} else if (diff < 0){
						if (S.leds_min < S.leds_max){
							if (S.leds_max != 0) S.leds_max--;
						} else {
							if (S.leds_min != 0) S.leds_min--;
						}
					}
					//Выводим новые значения на дисплей
					D.Lamp[3].Num = S.leds_min;
					D.Lamp[4].Num = S.leds_max;

				}	break;
				
				//Настройка Максимальной и Минимальной яркости ламп
				case SETS9:	{
					//Новую яркость ламп 3 и 4 (BRG_min и BRG_max) показывает прерывание, см. Lamps_BRG_Normal()

					//Определяем направление изменения + или -
					diff = Get_Click_Diff(1, 1, 1);
					
					if (S.brg_min > S.brg_max) S.brg_min = S.brg_max;
						
					if (diff > 0){
						if (S.brg_max < 9) S.brg_max++;
						else {
							if (S.brg_min < S.brg_max) S.brg_min++;
						}
					} else if (diff < 0){
						if (S.brg_min < S.brg_max){
							if (S.brg_max != 0) S.brg_max--;
						} else {
							if (S.brg_min != 0) S.brg_min--;
						}
					}

					//Выводим новые значения на дисплей
					D.Lamp[3].Num = S.brg_min;
					D.Lamp[4].Num = S.brg_max;

				}	break;
				
				default: break;
			}
				
			//Если состояние кнопок не сброшено, значит требуется сохранение или мелодия
			if (A.both_press == SHORT_PRESS)	{
				//Write fresh settings to FLASH
				FLASH_WriteSettings();
				HAL_Delay(2);
				//Read fresh settings from FLASH 
				FLASH_ReadSettings();
				Play_Music(PLAY_SYSTEM, SONG_SAVE, S.volume_menu, SYS_OCTAVE);
				
				Buttons_Reset();
				
				//Выходим в режим просмотра
				D.state = BROWSING;
			}
			
			//Если нажатия по какой-то причине не сбросили - сбрасываем
			if (A.Button[L_BUTTON].state == SHORT_PRESS || A.Button[R_BUTTON].state == SHORT_PRESS) Buttons_Reset();
					
			//Выход из настройки без сохранения: по тайм-ауту или долгим нажатием обеих кнопок
			if (((A.any_action_counter == TIME_OUT && Timer.melody_counter < 0) || A.both_press == LONG_PRESS) && D.state != BROWSING) {
				bool cancel = (A.both_press == LONG_PRESS);		//Выход кнопками (иначе — тайм-аут)

				//Прежние значения настроек — из флеша
				FLASH_ReadSettings();

				//играем мелодию
				if(cancel) {
					if(D.menu == TIMER && S.Timer.melody == 0 && Timer.seconds == 0 && Timer.minutes == 0) {
						Timer.melody_00 = Timer.melody_00+1 > SONG_LAST ? 1 : Timer.melody_00+1;
					}
					Buttons_Reset();
					Play_Music(PLAY_SYSTEM, SONG_EXIT, S.volume_menu, SYS_OCTAVE);
				}
				//Calculate LEDs rainbow period
				delay_hue_user = RAINBOW_PERIOD(S.rainbow_period);

				D.state = BROWSING;
				//Кнопками — в то же меню, как после сохранения: там снова видно прежнее значение.
				//Раньше выход всегда был на главный экран. По тайм-ауту и из таймера — по-прежнему
				//на главный экран: таймер в режиме просмотра сразу пошёл бы отсчитывать
				if (!cancel || D.menu == TIMER) D.menu = TIME;
				//Яркость ламп после настройки восстановит прерывание (Lamps_BRG_Normal)
			}
		}
		
		Set_Dots();
    /* USER CODE END WHILE */

    /* USER CODE BEGIN 3 */
	}
  /* USER CODE END 3 */
}

/**
  * @brief System Clock Configuration
  * @retval None
  */
void SystemClock_Config(void)
{
  RCC_OscInitTypeDef RCC_OscInitStruct = {0};
  RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};
  RCC_PeriphCLKInitTypeDef PeriphClkInit = {0};

  /** Initializes the CPU, AHB and APB busses clocks 
  */
  RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSE;
  RCC_OscInitStruct.HSEState = RCC_HSE_ON;
  RCC_OscInitStruct.HSEPredivValue = RCC_HSE_PREDIV_DIV1;
  RCC_OscInitStruct.HSIState = RCC_HSI_ON;
  RCC_OscInitStruct.PLL.PLLState = RCC_PLL_ON;
  RCC_OscInitStruct.PLL.PLLSource = RCC_PLLSOURCE_HSE;
  RCC_OscInitStruct.PLL.PLLMUL = RCC_PLL_MUL9;
  if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK)
  {
    Error_Handler();
  }
  /** Initializes the CPU, AHB and APB busses clocks 
  */
  RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK|RCC_CLOCKTYPE_SYSCLK
                              |RCC_CLOCKTYPE_PCLK1|RCC_CLOCKTYPE_PCLK2;
  RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
  RCC_ClkInitStruct.AHBCLKDivider = RCC_SYSCLK_DIV1;
  RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV2;
  RCC_ClkInitStruct.APB2CLKDivider = RCC_HCLK_DIV2;

  if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_2) != HAL_OK)
  {
    Error_Handler();
  }
  PeriphClkInit.PeriphClockSelection = RCC_PERIPHCLK_ADC;
  PeriphClkInit.AdcClockSelection = RCC_ADCPCLK2_DIV6;
  if (HAL_RCCEx_PeriphCLKConfig(&PeriphClkInit) != HAL_OK)
  {
    Error_Handler();
  }
}

/**
  * @brief ADC1 Initialization Function
  * @param None
  * @retval None
  */
static void MX_ADC1_Init(void)
{

  /* USER CODE BEGIN ADC1_Init 0 */

  /* USER CODE END ADC1_Init 0 */

  ADC_ChannelConfTypeDef sConfig = {0};

  /* USER CODE BEGIN ADC1_Init 1 */

  /* USER CODE END ADC1_Init 1 */
  /** Common config 
  */
  hadc1.Instance = ADC1;
  hadc1.Init.ScanConvMode = ADC_SCAN_DISABLE;
  hadc1.Init.ContinuousConvMode = ENABLE;
  hadc1.Init.DiscontinuousConvMode = DISABLE;
  hadc1.Init.ExternalTrigConv = ADC_SOFTWARE_START;
  hadc1.Init.DataAlign = ADC_DATAALIGN_RIGHT;
  hadc1.Init.NbrOfConversion = 1;
  if (HAL_ADC_Init(&hadc1) != HAL_OK)
  {
    Error_Handler();
  }
  /** Configure Regular Channel 
  */
  sConfig.Channel = ADC_CHANNEL_9;
  sConfig.Rank = ADC_REGULAR_RANK_1;
  sConfig.SamplingTime = ADC_SAMPLETIME_239CYCLES_5;
  if (HAL_ADC_ConfigChannel(&hadc1, &sConfig) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN ADC1_Init 2 */
	//Время выборки 239,5 такта (было 1,5): датчик света подключён через делитель
	//с R26 = 10 кОм, и за 1,5 такта (0,25 мкс при 6 МГц) конденсатор выборки АЦП не
	//успевал зарядиться — показания были заниженными и шумными. Теперь ~40 мкс.
	//Калибровка АЦП перед первым запуском (по RM0008 её делают после каждого включения).
	HAL_ADCEx_Calibration_Start(&hadc1);
  /* USER CODE END ADC1_Init 2 */

}

/**
  * @brief I2C1 Initialization Function
  * @param None
  * @retval None
  */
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

/**
  * @brief SPI2 Initialization Function
  * @param None
  * @retval None
  */
static void MX_SPI2_Init(void)
{

  /* USER CODE BEGIN SPI2_Init 0 */

  /* USER CODE END SPI2_Init 0 */

  /* USER CODE BEGIN SPI2_Init 1 */

  /* USER CODE END SPI2_Init 1 */
  /* SPI2 parameter configuration*/
  hspi2.Instance = SPI2;
  hspi2.Init.Mode = SPI_MODE_MASTER;
  hspi2.Init.Direction = SPI_DIRECTION_1LINE;
  hspi2.Init.DataSize = SPI_DATASIZE_16BIT;
  hspi2.Init.CLKPolarity = SPI_POLARITY_LOW;
  hspi2.Init.CLKPhase = SPI_PHASE_1EDGE;
  hspi2.Init.NSS = SPI_NSS_SOFT;
  hspi2.Init.BaudRatePrescaler = SPI_BAUDRATEPRESCALER_64;
  hspi2.Init.FirstBit = SPI_FIRSTBIT_MSB;
  hspi2.Init.TIMode = SPI_TIMODE_DISABLE;
  hspi2.Init.CRCCalculation = SPI_CRCCALCULATION_DISABLE;
  hspi2.Init.CRCPolynomial = 10;
  if (HAL_SPI_Init(&hspi2) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN SPI2_Init 2 */

  /* USER CODE END SPI2_Init 2 */

}

/**
  * @brief TIM2 Initialization Function
  * @param None
  * @retval None
  */
static void MX_TIM2_Init(void)
{

  /* USER CODE BEGIN TIM2_Init 0 */

  /* USER CODE END TIM2_Init 0 */

  TIM_MasterConfigTypeDef sMasterConfig = {0};
  TIM_OC_InitTypeDef sConfigOC = {0};

  /* USER CODE BEGIN TIM2_Init 1 */

  /* USER CODE END TIM2_Init 1 */
  htim2.Instance = TIM2;
  htim2.Init.Prescaler = 287;	//72 МГц / (287 + 1) = 250 кГц, ровно 4 мкс на тик (было 288: деление на 289)
  htim2.Init.CounterMode = TIM_COUNTERMODE_UP;
  htim2.Init.Period = 10;
  htim2.Init.ClockDivision = TIM_CLOCKDIVISION_DIV1;
  htim2.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_DISABLE;
  if (HAL_TIM_PWM_Init(&htim2) != HAL_OK)
  {
    Error_Handler();
  }
  sMasterConfig.MasterOutputTrigger = TIM_TRGO_UPDATE;
  sMasterConfig.MasterSlaveMode = TIM_MASTERSLAVEMODE_DISABLE;
  if (HAL_TIMEx_MasterConfigSynchronization(&htim2, &sMasterConfig) != HAL_OK)
  {
    Error_Handler();
  }
  sConfigOC.OCMode = TIM_OCMODE_PWM1;
  sConfigOC.Pulse = 0;
  sConfigOC.OCPolarity = TIM_OCPOLARITY_HIGH;
  sConfigOC.OCFastMode = TIM_OCFAST_DISABLE;
  if (HAL_TIM_PWM_ConfigChannel(&htim2, &sConfigOC, TIM_CHANNEL_1) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN TIM2_Init 2 */

  /* USER CODE END TIM2_Init 2 */
  HAL_TIM_MspPostInit(&htim2);

}

/**
  * @brief TIM3 Initialization Function
  * @param None
  * @retval None
  */
static void MX_TIM3_Init(void)
{

  /* USER CODE BEGIN TIM3_Init 0 */

  /* USER CODE END TIM3_Init 0 */

  TIM_MasterConfigTypeDef sMasterConfig = {0};
  TIM_OC_InitTypeDef sConfigOC = {0};

  /* USER CODE BEGIN TIM3_Init 1 */

  /* USER CODE END TIM3_Init 1 */
  htim3.Instance = TIM3;
  htim3.Init.Prescaler = 0;
  htim3.Init.CounterMode = TIM_COUNTERMODE_UP;
  htim3.Init.Period = 100;
  htim3.Init.ClockDivision = TIM_CLOCKDIVISION_DIV1;
  htim3.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_DISABLE;
  if (HAL_TIM_PWM_Init(&htim3) != HAL_OK)
  {
    Error_Handler();
  }
  sMasterConfig.MasterOutputTrigger = TIM_TRGO_RESET;
  sMasterConfig.MasterSlaveMode = TIM_MASTERSLAVEMODE_DISABLE;
  if (HAL_TIMEx_MasterConfigSynchronization(&htim3, &sMasterConfig) != HAL_OK)
  {
    Error_Handler();
  }
  sConfigOC.OCMode = TIM_OCMODE_PWM1;
  sConfigOC.Pulse = 0;
  sConfigOC.OCPolarity = TIM_OCPOLARITY_HIGH;
  sConfigOC.OCFastMode = TIM_OCFAST_DISABLE;
  if (HAL_TIM_PWM_ConfigChannel(&htim3, &sConfigOC, TIM_CHANNEL_3) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN TIM3_Init 2 */

  /* USER CODE END TIM3_Init 2 */
  HAL_TIM_MspPostInit(&htim3);

}

/**
  * @brief TIM4 Initialization Function
  * @param None
  * @retval None
  */
static void MX_TIM4_Init(void)
{

  /* USER CODE BEGIN TIM4_Init 0 */

  /* USER CODE END TIM4_Init 0 */

  TIM_SlaveConfigTypeDef sSlaveConfig = {0};
  TIM_MasterConfigTypeDef sMasterConfig = {0};

  /* USER CODE BEGIN TIM4_Init 1 */

  /* USER CODE END TIM4_Init 1 */
  htim4.Instance = TIM4;
  htim4.Init.Prescaler = htim4InitPrescaler;
  htim4.Init.CounterMode = TIM_COUNTERMODE_UP;
  htim4.Init.Period = htim4InitPeriod;
  htim4.Init.ClockDivision = TIM_CLOCKDIVISION_DIV1;
  htim4.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_DISABLE;
  if (HAL_TIM_Base_Init(&htim4) != HAL_OK)
  {
    Error_Handler();
  }
  sSlaveConfig.SlaveMode = TIM_SLAVEMODE_DISABLE;
  sSlaveConfig.InputTrigger = TIM_TS_ITR0;
  if (HAL_TIM_SlaveConfigSynchronization(&htim4, &sSlaveConfig) != HAL_OK)
  {
    Error_Handler();
  }
  sMasterConfig.MasterOutputTrigger = TIM_TRGO_RESET;
  sMasterConfig.MasterSlaveMode = TIM_MASTERSLAVEMODE_DISABLE;
  if (HAL_TIMEx_MasterConfigSynchronization(&htim4, &sMasterConfig) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN TIM4_Init 2 */

  /* USER CODE END TIM4_Init 2 */

}

/** 
  * Enable DMA controller clock
  */
static void MX_DMA_Init(void) 
{
  /* DMA controller clock enable */
  __HAL_RCC_DMA1_CLK_ENABLE();

  /* DMA interrupt init */
  /* DMA1_Channel2_IRQn interrupt configuration */
  HAL_NVIC_SetPriority(DMA1_Channel2_IRQn, 0, 0);
  HAL_NVIC_EnableIRQ(DMA1_Channel2_IRQn);
  /* DMA1_Channel5_IRQn interrupt configuration */
  HAL_NVIC_SetPriority(DMA1_Channel5_IRQn, 0, 0);
  HAL_NVIC_EnableIRQ(DMA1_Channel5_IRQn);

}

/**
  * @brief GPIO Initialization Function
  * @param None
  * @retval None
  */
static void MX_GPIO_Init(void)
{
  GPIO_InitTypeDef GPIO_InitStruct = {0};

  /* GPIO Ports Clock Enable */
  __HAL_RCC_GPIOD_CLK_ENABLE();
  __HAL_RCC_GPIOA_CLK_ENABLE();
  __HAL_RCC_GPIOB_CLK_ENABLE();

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(HV_EN_GPIO_Port, HV_EN_Pin, GPIO_PIN_SET);
		
  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(GPIOA, Control_anode_5_Pin|Control_anode_4_Pin|Control_anode_2_Pin|Control_anode_6_Pin 
                          |Control_anode_3_Pin|Control_anode_1_Pin, GPIO_PIN_RESET);

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(GPIOB, SPI2_LE_Pin, GPIO_PIN_SET);
	
  /*Configure DS3231_RST_Pin Output Level */
  HAL_GPIO_WritePin(DS3231_RST_GPIO_Port, DS3231_RST_Pin, GPIO_PIN_SET);
	
  /*Configure GPIO pin : HV_EN_Pin */
  GPIO_InitStruct.Pin = HV_EN_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_PULLUP;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(HV_EN_GPIO_Port, &GPIO_InitStruct);
	
  /*Configure GPIO pins : Button_1_Pin Button_2_Pin */
  GPIO_InitStruct.Pin = Button_1_Pin|Button_2_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_INPUT;
  GPIO_InitStruct.Pull = GPIO_PULLUP;
  HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);

  /*Configure GPIO pins : Control_anode_5_Pin Control_anode_4_Pin Control_anode_2_Pin Control_anode_6_Pin 
                           Control_anode_3_Pin Control_anode_1_Pin */
  GPIO_InitStruct.Pin = Control_anode_5_Pin|Control_anode_4_Pin|Control_anode_2_Pin|Control_anode_6_Pin 
                          |Control_anode_3_Pin|Control_anode_1_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_PULLDOWN;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);


  /*Configure GPIO pin : SPI2_LE_Pin */
  GPIO_InitStruct.Pin = SPI2_LE_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_PULLDOWN;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_MEDIUM;
  HAL_GPIO_Init(SPI2_LE_GPIO_Port, &GPIO_InitStruct);

  /*Configure GPIO pin : DS3231_RST_Pin */
  /*GPIO_InitStruct.Pin = DS3231_RST_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_INPUT;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  HAL_GPIO_Init(DS3231_RST_GPIO_Port, &GPIO_InitStruct);
	*/
	
  /*Configure GPIO pin : DS3231_RST_Pin */
  GPIO_InitStruct.Pin = DS3231_RST_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_PULLUP;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(DS3231_RST_GPIO_Port, &GPIO_InitStruct);
}

/* USER CODE BEGIN 4 */
/*
void Temp_Test(void){
	//Если температура печатной платы не превышает OVERHEAT градусов Цельсия - разрешаем работу преобразователя
	//Приступаем к проверке только в том случае, если не производится калибровка
	if((~DS3231.control_status & DS3231_FLAG_BSY) && (~DS3231.control_status & DS3231_FLAG_OSF)) {
		//if(DS3231.MSB_temp >= OVERHEAT)	{
			//Дополнительная проверка
			//DS3231_Get_Data();
			//Если данные всё-таки валидны - действуем
			if((DS3231.MSB_temp >= OVERHEAT))	{
				HV(DS3231.MSB_temp < OVERHEAT ? 1 : 0);
				//Если температура превышена - воспроизводим сигнал тревоги и ждем снижения температуры
				if (DS3231.MSB_temp >= OVERHEAT) Play_Music(PLAY_MELODY, OVERHEAT_MELODY, 3, 2);
				while (DS3231.MSB_temp >= OVERHEAT) {
					//Chg_BRG_All(0);
					led_hsv[0].h = 0;
					led_hsv[0].s = 1;
					led_hsv[0].v = 0;
					led_rgb[0] = hsv2rgb(led_hsv[0]);
					setWHOLEcolor(led_rgb[0].r*255, led_rgb[0].g*255, led_rgb[0].b*255);
					ws2812_update();
					//HAL_Delay(2);
					DS3231_Get_Data();
					if (rtttl_check() != PLAY_MELODY) Play_Music(PLAY_MELODY, OVERHEAT_MELODY, 3, 2);
					
					//Если температура снизилась прерываем текущее воспроизведение и устанавливаем коротку паузу
					if (DS3231.MSB_temp < OVERHEAT) {
						Play_Music(PLAY_PAUSE, 1, 0, 0);
						//Перед выходом запускаем плавное включение светодиодов
						hsv_v_increase = 0.0;
					}
					
					HV(DS3231.MSB_temp < OVERHEAT ? 1 : 0);
				}
			} else HV(DS3231.MSB_temp < OVERHEAT ? 1 : 0);
		}
	//}
}
*/
void Chg_BRG_All(uint8_t brg){
	//Проверка валидности яркости
	brg = brg < BRG_MIN ? BRG_MIN : brg;

	for (uint8_t i = 0; i<LAMPS_NUMBER; i++)	{
		
		if (D.Lamp[i].Model == NEON_DOT) {
			D.Lamp[i].BRG = brg > BRG_MAX*2/3 ? BRG_MAX*2/3 : (brg < 2 ? 2 : brg);
			
		} else {
			
			//Если находимся не в меню настройки яркости
			if (D.menu != SETS9 || i == 1)	{
				D.Lamp[i].BRG = brg;
				
			//Если находимся в меню настройки яркости	
			} else {
				D.Lamp[4].BRG = BRG_max;
				D.Lamp[3].BRG = BRG_min;
			}
		}
	}
}

void Chg_Effect_All(uint8_t effect){
	for (uint8_t i = 1; i<LAMPS_NUMBER; i++) 	{
		D.Lamp[i].Num_Prew = D.Lamp[i].Num;
		D.Lamp[i].E_Type = effect;
	}
}
//Запрос эффекта смены цифр
void Effect_Request(void){

	D.Lamp[1].Change = 1;
	D.Lamp[2].Change = ((D.menu>=A0_MELODY && D.menu<=A0_INTERVAL) || (D.menu>=A1_MELODY && D.menu<=A1_INTERVAL) || (D.menu>=SETS1 && D.menu<=SETS9)) ? 0 : 1;
	D.Lamp[3].Change = (D.menu==A0_VOLUME || D.menu==A1_VOLUME || (D.menu>=SETS2 && D.menu<=SETS7 && D.menu!=SETS5)) ? 0 : 1;
	D.Lamp[4].Change = 1;
}

//================================================		ЭФФЕКТ ШУМА		================================================//
//Шум изображает естественные сбои старых газоразрядных часов: лампа «барахлит» и мерцает,
//просаживается питание (лампы, точки и подсветка притухают и плавно восстанавливаются),
//«подвисает» преобразователь 170 В (лампы гаснут и разгораются заново) или сами часы
//(точки на секунду-другую перестают мигать), в лампе слабо просвечивает соседний катод,
//неуверенно зажигаются точки, моргает подсветка, яркость одной лампы медленно «плывёт».
//Раньше шум каждую миллисекунду заново засевал генератор временем и выбирал новые случайные
//значения: случайные цифры и дёрганая яркость выглядели как цифровая помеха, а не как лампа.
//
//Частота эпизодов — настройка S.noise: 1 — в среднем раз в 4 минуты, 9 — раз в 2–3 с
//(промежуточные уровни — геометрическая прогрессия). Каждая пауза случайна: от 0,4 до 1,6
//средней. После сбоя с вероятностью 13–37% (больше на высоких уровнях) бывает «отголосок» —
//тот же сбой той же лампы через 0,15–1,5 с, как у настоящего плохого контакта.
//
//Effect_Noise() вызывается раз в 1 мс из Display_Effects_1ms() (SysTick) сразу после
//Lamps_BRG_Normal(), которая каждую миллисекунду возвращает лампам обычную яркость. Поэтому
//сбой каждую миллисекунду заново рисуется поверх обычного вида из своего состояния nz, а по
//окончании ничего не нужно восстанавливать, кроме Num2, Ghost, v_noise и noise_freeze.
//Всё, что здесь пишется, — на стороне прерывания (см. Display_TypeDef в main.h).

#define NUM_BLANK		10		//«Цифра» без катода: на горящих тиках с ней лампа тёмная (Set_HV509)

enum { NZ_NONE, NZ_FLICKER, NZ_GHOST, NZ_SAG, NZ_DRIFT, NZ_DOTS, NZ_LED, NZ_HICCUP, NZ_FREEZE };

//Средняя пауза между эпизодами шума, десятые доли секунды, для уровней 1..9: от 4 минут до 1 с,
//геометрическая прогрессия (каждый уровень примерно вдвое чаще предыдущего). С учётом длительности
//самих сбоев и отголосков эпизод начинается в среднем раз в 4 мин на уровне 1 и раз в 2,4 с на 9
static const uint16_t noise_period_ds[10] = {0, 2400, 1210, 610, 307, 155, 78, 39, 20, 10};

//То же в меню настройки шума (SETS3, Effect_Noise_Demo): там шумит только цифра значения
//и намного чаще, чтобы разницу уровней было видно сразу: уровень 1 — сбой раз в ~6 с,
//9 — почти непрерывно
static const uint16_t noise_demo_period_ds[10] = {0, 60, 42, 30, 21, 15, 10, 7, 5, 3};

//Катоды ИН-14 в стопке спереди назад: просвечивает соседний по стопке, а не по счёту
static const uint8_t in14_stack[10] = {1, 6, 2, 7, 5, 0, 4, 9, 8, 3};

static struct {
	uint32_t rng;				//Состояние генератора xorshift32 (засевается один раз)
	uint32_t wait;				//мс до следующего сбоя
	uint32_t f16;				//Множитель яркости с повышенной точностью (просадка), 0..65536
	uint16_t t, dur;			//Сколько мс прошло и сколько длится сбой
	uint16_t hold;				//мс до следующего случайного шага (мерцание)
	uint16_t f;					//Текущий множитель яркости, 0..256
	uint16_t depth;				//Параметр сбоя: глубина провала, сила призрака, длительность темноты
	uint8_t level;				//Уровень шума, под который рассчитано ожидание (0 — шум не идёт)
	uint8_t type;				//Текущий сбой, NZ_NONE — нет
	uint8_t lamp;				//Лампа 1..4 для сбоев одной лампы
	uint8_t aux;				//Цифра-призрак, второй провал, фаза моргания
	uint8_t next_type, next_lamp;	//«Отголосок»: какой сбой повторить
	uint8_t echoes;				//Сколько отголосков уже было подряд
	uint8_t demo;				//1 — показ в меню настройки шума (только лампа 4, чаще)
} nz;

static uint32_t nz_rand(void){
	uint32_t x = nz.rng;
	x ^= x << 13;
	x ^= x >> 17;
	x ^= x << 5;
	nz.rng = x;
	return x;
}

static uint32_t nz_range(uint32_t lo, uint32_t hi){
	return lo + nz_rand() % (hi - lo + 1);
}

//Пауза до следующего эпизода, мс: среднее для уровня * (0,4..1,6)
static uint32_t nz_next_wait(uint8_t level){
	const uint16_t *period = nz.demo ? noise_demo_period_ds : noise_period_ds;
	return (uint32_t)period[level] * nz_range(400, 1600) / 10;
}

//Яркость лампы i (0 — точки) умножить на f / 256
static void nz_dim(uint8_t i, uint16_t f){
	D.Lamp[i].BRG = (uint8_t)(((uint32_t)D.Lamp[i].BRG * f) >> 8);
}

//Погасить лампу целиком: на всех её горящих тиках — «цифра» без катода
static void nz_blank(uint8_t i){
	D.Lamp[i].Num2 = NUM_BLANK;
	D.Lamp[i].Ghost = 0xFF;
}

//Вернуть обычный вид (яркость ламп возвращает Lamps_BRG_Normal)
static void nz_clear(void){
	for (uint8_t i = 1; i < LAMPS_NUMBER; i++) {
		D.Lamp[i].Num2 = X;
		D.Lamp[i].Ghost = 0;
	}
	D.v_noise = 1.0f;
	D.noise_freeze = 0;
}

//Какой сбой случится: чаще мелкие сбои одной лампы, реже — всей индикации
static uint8_t nz_pick(void){
	uint32_t r = nz_rand() % 100;
	if (r < 24) return NZ_FLICKER;
	if (r < 38) return NZ_GHOST;
	if (r < 51) return NZ_SAG;
	if (r < 64) return NZ_DRIFT;
	if (r < 75) return NZ_DOTS;
	if (r < 84) return NZ_LED;
	if (r < 91) return NZ_HICCUP;
	return NZ_FREEZE;
}

//То же в меню настройки шума: только сбои одной лампы — она и шумит
static uint8_t nz_pick_demo(void){
	uint32_t r = nz_rand() % 100;
	if (r < 50) return NZ_FLICKER;
	if (r < 80) return NZ_GHOST;
	return NZ_DRIFT;
}

static void nz_start(uint8_t type, uint8_t lamp){
	//Подвисание заметно только по мигающим точкам, сбой точек — только по горящим
	if (type == NZ_FREEZE && S.effect_dots != 1 && S.effect_dots != 2) type = NZ_FLICKER;
	if (type == NZ_DOTS && S.effect_dots == 0) type = NZ_FLICKER;

	nz.type = type;
	nz.lamp = lamp ? lamp : (uint8_t)nz_range(1, LAMPS_NUMBER - 1);
	nz.t = 0;
	nz.hold = 0;
	nz.f = 256;
	nz.aux = 0;

	switch (type) {
		case NZ_FLICKER:
			nz.dur = nz_range(200, 900);
			break;

		case NZ_GHOST: {
			nz.dur = nz_range(150, 600);
			nz.depth = nz_range(26, 46);			//На пике призрак берёт 10–18% горящих тиков
			uint8_t num = D.Lamp[nz.lamp].Num, p = 0;
			if (num > 9) num = (uint8_t)nz_range(0, 9);
			while (p < 9 && in14_stack[p] != num) p++;
			if (p == 0) p = 1;
			else if (p == 9) p = 8;
			else if (nz_rand() & 1) p++;
			else p--;
			nz.aux = in14_stack[p];
		} break;

		case NZ_SAG:
			nz.dur = nz_range(500, 1300);
			nz.depth = nz_range(90, 150);			//В самом провале остаётся 35–60% яркости
			nz.aux = (nz_rand() % 3 == 0);			//Иногда вдогонку второй, меньший провал
			nz.f16 = 65536;
			break;

		case NZ_DRIFT:
			nz.dur = nz_range(1500, 3500);
			nz.depth = nz_range(50, 115);			//Лампа притухает на 20–45%
			break;

		case NZ_DOTS:
			nz.dur = nz_range(300, 1000);
			break;

		case NZ_LED:
			nz.dur = nz_range(90, 320);
			break;

		case NZ_HICCUP:
			nz.dur = nz_range(300, 650);
			nz.depth = nz_range(40, 160);			//Сколько мс лампы совсем тёмные
			break;

		case NZ_FREEZE:
			nz.dur = nz_range(1200, 2800);
			break;
	}
}

//Нарисовать текущую миллисекунду сбоя
static void nz_update(void){
	uint16_t t = nz.t, dur = nz.dur;

	nz_clear();

	switch (nz.type) {
		case NZ_FLICKER:
			//Плохой контакт: лампа неровно притухает и иногда пропадает на десятки миллисекунд.
			//Уровни держатся случайное время — без ровного ритма, как у настоящего сбоя
			if (nz.hold == 0) {
				uint32_t r = nz_rand() % 100;
				if (r < 22)      { nz.f = 0;                          nz.hold = nz_range(8, 35); }
				else if (r < 70) { nz.f = (uint16_t)nz_range(60, 200); nz.hold = nz_range(15, 70); }
				else             { nz.f = 256;                        nz.hold = nz_range(20, 90); }
			} else nz.hold--;
			if (nz.f == 0) nz_blank(nz.lamp);
			else nz_dim(nz.lamp, nz.f);
			break;

		case NZ_GHOST: {
			//Слабо просвечивает соседний катод: призрак плавно проступает и уходит (треугольник)
			uint32_t tri = (t < dur / 2) ? t : (uint32_t)(dur - t);
			uint32_t g = ((uint32_t)(D.Lamp[nz.lamp].BRG + 1) * nz.depth * tri * 2 / dur) >> 8;
			if (g && D.Lamp[nz.lamp].Num <= 9) {
				D.Lamp[nz.lamp].Num2 = nz.aux;
				D.Lamp[nz.lamp].Ghost = (uint8_t)g;
			}
		} break;

		case NZ_SAG: {
			//Просадка питания: провал за 25 мс, затем восстановление по экспоненте
			uint32_t bottom = (uint32_t)nz.depth << 8;
			if (t < 25) {
				nz.f16 = 65536 - (65536 - bottom) * (t + 1) / 25;
			} else {
				nz.f16 += (65536 - nz.f16) / ((uint32_t)(dur - 25) / 3 + 1);
				if (nz.aux && t == dur / 3) {
					uint32_t second = (bottom + 65536) / 2;
					if (nz.f16 > second) nz.f16 = second;
				}
			}
			uint16_t f = (uint16_t)(nz.f16 >> 8);
			for (uint8_t i = 0; i < LAMPS_NUMBER; i++) nz_dim(i, f);
			D.v_noise = 1.0f - (float)(256 - f) * (0.5f / 256.0f);		//Подсветка проседает вдвое слабее
		} break;

		case NZ_DRIFT: {
			//Яркость одной лампы плавно «плывёт» вниз и возвращается: 4x(1 - x), x = t / dur
			uint32_t bump = (uint32_t)t * (dur - t) * 1024u / ((uint32_t)dur * dur);	//0..256
			nz_dim(nz.lamp, (uint16_t)(256 - nz.depth * bump / 256));
		} break;

		case NZ_DOTS:
			//Неон разделительных точек зажигается неуверенно
			if (nz.hold == 0) {
				uint32_t r = nz_rand() % 100;
				if (r < 30)      { nz.f = 0;                          nz.hold = nz_range(15, 60); }
				else if (r < 70) { nz.f = (uint16_t)nz_range(60, 180); nz.hold = nz_range(20, 80); }
				else             { nz.f = 256;                        nz.hold = nz_range(30, 100); }
			} else nz.hold--;
			nz_dim(0, nz.f);
			break;

		case NZ_LED:
			//Подсветка моргает, как при плохом контакте: короткие провалы через неровные паузы
			if (nz.hold == 0) {
				nz.aux ^= 1;
				nz.f = nz.aux ? (uint16_t)nz_range(64, 190) : 256;
				nz.hold = nz.aux ? nz_range(15, 50) : nz_range(25, 80);
			} else nz.hold--;
			D.v_noise = nz.f * (1.0f / 256.0f);
			break;

		case NZ_HICCUP:
			//«Подвис» преобразователь 170 В: лампы и точки гаснут, затем разгораются заново,
			//пока заряжается конденсатор. Подсветка от другого питания и горит как горела
			if (t < nz.depth) {
				for (uint8_t i = 1; i < LAMPS_NUMBER; i++) nz_blank(i);
				nz_dim(0, 0);
			} else {
				uint16_t f = (uint16_t)(26 + 230u * (t - nz.depth) / (dur - nz.depth));
				for (uint8_t i = 0; i < LAMPS_NUMBER; i++) nz_dim(i, f);
			}
			break;

		case NZ_FREEZE:
			//Часы «задумались»: разделительные точки перестают мигать (их держит Set_Dots)
			D.noise_freeze = 1;
			break;
	}

	if (++nz.t >= nz.dur) {
		uint8_t type = nz.type, lamp = nz.lamp;
		nz_clear();
		nz.type = NZ_NONE;
		//Отголосок — тот же сбой той же лампы чуть позже; плавным сбоям он ни к чему
		if (type != NZ_DRIFT && type != NZ_HICCUP && type != NZ_FREEZE &&
				nz.echoes < 2 && nz_rand() % 100 < 10u + 3u * nz.level) {
			nz.echoes++;
			nz.next_type = type;
			nz.next_lamp = lamp;
			nz.wait = nz_range(150, 1500);
		} else {
			nz.echoes = 0;
			nz.next_type = NZ_NONE;
			nz.next_lamp = 0;
			nz.wait = nz_next_wait(nz.level);
		}
	}
}

//Ход шума: на часах (demo = 0) или показ в меню настройки шума (demo = 1, Effect_Noise_Demo)
static void Noise_Run(uint8_t level, uint8_t demo){
	if (level > 9) level = 0;

	if (level == 0) {
		if (nz.type != NZ_NONE) nz_clear();
		nz.type = NZ_NONE;
		nz.level = 0;
		return;
	}

	//Генератор засеваем один раз: время с запуска и текущее значение счётчика SysTick
	if (nz.rng == 0) nz.rng = (HAL_GetTick() * 2654435761u) ^ SysTick->VAL ^ 0x6D2B79F5u;
	if (nz.rng == 0) nz.rng = 1;

	//Шум только что включился, сменился уровень или режим — ожидание отсчитываем заново.
	//В меню первый сбой — почти сразу, чтобы выбранный уровень было видно без ожидания
	if (nz.level != level || nz.demo != demo) {
		nz_clear();
		nz.level = level;
		nz.demo = demo;
		nz.type = NZ_NONE;
		nz.next_type = NZ_NONE;
		nz.next_lamp = 0;
		nz.echoes = 0;
		nz.wait = demo ? nz_range(300, 800) : nz_next_wait(level);
		return;
	}

	//Идущий сбой доигрываем
	if (nz.type != NZ_NONE) {
		nz_update();
		return;
	}

	//Сразу после нажатий кнопок новых сбоев не начинаем — кроме меню, где кнопки жмут всё время
	if (!demo && A.any_action_counter != TIME_OUT) return;
	if (nz.wait) {
		nz.wait--;
		return;
	}

	if (demo) nz_start(nz.next_type != NZ_NONE ? nz.next_type : nz_pick_demo(), 4);
	else nz_start(nz.next_type != NZ_NONE ? nz.next_type : nz_pick(), nz.next_lamp);
	nz.next_type = NZ_NONE;
	nz.next_lamp = 0;
	nz_update();
}

//Эффект шума на индикаторах (только в просмотре времени, см. Display_Effects_1ms)
void Effect_Noise(void){
	Noise_Run(S.noise, 0);
}

//Меню настройки шума (SETS3): цифра значения (лампа 4) шумит с выбранной силой — чем выше
//значение, тем чаще сбои. В режиме настройки S.noise меняется сразу, и шум следует за ним
static void Effect_Noise_Demo(void){
	//Эффект смены цифр ставим лампам так же, как Effect_Noise_Off(), который здесь не вызывается
	for (uint8_t i = 1; i < LAMPS_NUMBER; i++) D.Lamp[i].E_Type = S.effect_change;
	Noise_Run(S.noise, 1);
}

void Effect_Noise_Off (void) {
	//Возвращаем исходные параметры дисплея
	for(uint8_t i=1; i<LAMPS_NUMBER;i++) {
		D.Lamp[i].Num2 = X;
		D.Lamp[i].Ghost = 0;
		//D.Lamp[i].Num_Set = D.Lamp[i].Num;
		//Эффект смены цифр. В меню таймера Show_TIMER() просит выключить его у части ламп
		//через effect_off_mask (раньше она писала E_Type сама, наперегонки с прерыванием)
		D.Lamp[i].E_Type = (D.menu == TIMER && (D.effect_off_mask & (1u << i))) ? E_OFF : S.effect_change;
		//D.Lamp[i].BRG_Subtraction = 0;
		//Яркость выставляет Lamps_BRG_Normal() в начале каждого тика
	}
	D.v_noise = 1.0f;		//Подсветка без приглушения шумом
	D.noise_freeze = 0;		//Точки снова мигают
	//Сбой обрывается; когда шум снова заработает, ожидание следующего начнётся заново
	nz.type = NZ_NONE;
	nz.level = 0;
}

//Обычная яркость всех ламп по общей яркости D.brg_all (её считает основной цикл по
//освещённости). Прерывание вызывает это в начале каждого тика, а эффект шума и мигание
//курсора в настройках затем меняют яркость поверх. Так яркостью ламп владеет только
//прерывание: раньше основной цикл тоже писал её (Chg_BRG_All) и сбивал эти эффекты.
void Lamps_BRG_Normal(void) {
	uint8_t brg = D.brg_all < BRG_MIN ? BRG_MIN : D.brg_all;
	D.Lamp[0].BRG = brg > BRG_MAX*2/3 ? BRG_MAX*2/3 : brg;		//Разделительные точки, как в Chg_BRG_All()
	for (uint8_t i = 1; i < LAMPS_NUMBER; i++)
		//В меню настройки яркости лампы 3 и 4 показывают минимальную и максимальную яркость
		D.Lamp[i].BRG = (D.menu==SETS9 ? (i==3 ? BRG_min : (i==4 ? BRG_max : brg)) : brg);
}

//Смена меню и режима вместе с запросом эффекта смены цифр — одной операцией.
//Если прерывание TIM4 выполнится между этими записями, в режиме настройки оно успеет
//сбросить запрос эффекта у текущей лампы, и одна цифра сменится без эффекта.
//Effect_Request(), как и раньше, смотрит на текущее (прежнее) меню.
void Display_Switch(uint8_t menu, uint8_t state) {
	uint32_t primask = __get_PRIMASK();
	__disable_irq();
	Effect_Request();
	D.menu = menu;
	D.state = state;
	__set_PRIMASK(primask);
}

void Display_Init(void) {
	D.brg_all = BRG_START;
	D.id = 1;			//Цикл индикации — только цифры 1..4 (точки отдельно, Dots_Tick)
	D.v_noise = 1.0f;			//Подсветка без приглушения шумом
	D.effect_off_mask = 0;

	D.Lamp[0].Model = NEON_DOT;
	D.Lamp[0].BRG = BRG_START;
	D.Lamp[0].Num = 10;
	D.Lamp[0].Num_Set = 10;
	D.Lamp[0].Num2 = 11;
	D.Lamp[0].Num_Prew = 10;	
//	D.Lamp[0].Dot1_State = 0;
//	D.Lamp[0].Dot2_State = 0;
	D.Lamp[0].E_Type = E_OFF;
	
	//инициализация основных ламп
	for (uint8_t i = 1; i<LAMPS_NUMBER; i++) {
		D.Lamp[i].Model = IN14;
		D.Lamp[i].BRG = BRG_START;
		D.Lamp[i].BRG_Subtraction = 0;//(S.effect_change == E_SMOOTH ? BRG_START/5 : 0);
		D.Lamp[i].Num = 10;
		D.Lamp[i].Num_Set = 10;
		D.Lamp[i].Num2 = 11;
		D.Lamp[i].Num_Prew = 10;
//		D.Lamp[i].Dot1_State = 0;
//		D.Lamp[i].Dot2_State = 0;
		D.Lamp[i].E_Type = S.effect_change;
	}
	//Верхняя и нижняя точки PA4 - верхняя, PA5 - нижняя
	D.Lamp[0].A_Port = GPIOA;
	D.Lamp[0].A_Pin = GPIO_PIN_4|GPIO_PIN_5;

	//Lamp 1
	D.Lamp[1].A_Port = Control_anode_1_GPIO_Port;
	D.Lamp[1].A_Pin = Control_anode_1_Pin;

	//Lamp 2
	D.Lamp[2].A_Port = Control_anode_3_GPIO_Port;
	D.Lamp[2].A_Pin = Control_anode_3_Pin;

	//Lamp 3
	D.Lamp[3].A_Port = Control_anode_4_GPIO_Port;
	D.Lamp[3].A_Pin = Control_anode_4_Pin;

	//Lamp 4
	D.Lamp[4].A_Port = Control_anode_5_GPIO_Port;
	D.Lamp[4].A_Pin = Control_anode_5_Pin;
}


/**
  * @brief This function handles TIM4 global interrupt.
  */
void TIM4_IRQHandler(void){
  /* USER CODE BEGIN TIM4_IRQn 0 */
	static volatile uint32_t counter_hue = 0;
  /* USER CODE END TIM4_IRQn 0 */
	//Сбрасываем флаг прерывания напрямую (UIF сбрасывается записью нуля). Раньше здесь был
	//HAL_TIM_IRQHandler: он проверял все флаги таймера и вызывал пустые обработчики
	TIM4->SR = ~TIM_SR_UIF;
  /* USER CODE BEGIN TIM4_IRQn 1 */

	//Счетчики на случай фонового воспроизведения мелодии (симуляция таймера для rtttl)
	if(Alarm[0].fake_play_counter) Alarm[0].fake_play_counter--;
	if(Alarm[1].fake_play_counter) Alarm[1].fake_play_counter--;

	//Системный счетчик миллисекунд
	if(DS3231.seconds_prew != DS3231.seconds){
		DS3231.seconds_prew = DS3231.seconds;
		DS3231.mseconds_counter = takts4mc*1000 - 10;//(D.counter_1s == 0 ? takts4mc*1000-10 : D.counter_1s-1);
	} else if (DS3231.mseconds_counter != 0) DS3231.mseconds_counter--;
	
	DS3231.mseconds = DS3231.mseconds_counter/takts4mc;
	
	//Счетчик общего назначения, переполнение раз в 1 секунду
	D.counter_1s = (D.counter_1s == 0 ? takts4mc*1000 : D.counter_1s-1);

	//Опрос кнопок и счётчик A.any_action_counter перенесены в Tick_1ms()

	//инкрментируем значение hue, если S.rainbow_period не ноль (настраиваем период)
	if(S.rainbow_period != 0)	{
		if(counter_hue < delay_hue_user)	counter_hue++;
		else {
			counter_hue = 0;
			D.h_all = D.h_all < 359 ? D.h_all + 1 : 0;
		}
	}
	
	//Счетчик плавного нарастания яркости — в Tick_1ms()

	Dynamic_Indication();


//	Display_Change();

  /* USER CODE END TIM4_IRQn 1 */
}

//================================================		РАБОТА РАЗ В 1 МС		================================================//
//Раньше всё это выполнялось в прерывании TIM4 в каждом тике — 14 тысяч раз в секунду, хотя
//кнопкам и эффектам хватает 1 кГц. Теперь Tick_1ms() вызывается из SysTick_Handler раз в
//миллисекунду, а прерывание TIM4 только выводит лампы. У SysTick и TIM4 одинаковый приоритет,
//они не прерывают друг друга, поэтому для основного цикла это по-прежнему «сторона
//прерывания» (владение полями — см. Display_TypeDef в main.h).

//Беда с часами реального времени, о которой говорят мигающие цифры (см. Display_Effects_1ms)
enum { RTC_OK, RTC_TIME_LOST, RTC_NO_LINK };
static uint8_t RTC_Alert(void){
	//DS3231 давно не отвечает: время на лампах застыло
	if (HAL_GetTick() - DS3231_last_ok > RTC_NO_LINK_MS) return RTC_NO_LINK;
	//Генератор DS3231 останавливался (села батарейка, пропадало питание): время неверное.
	//Флаг держится, пока время не выставят заново (DS3231_Clear_OSF)
	if (DS3231.control_status & DS3231_FLAG_OSF) return RTC_TIME_LOST;
	return RTC_OK;
}

//Яркость ламп, эффект шума и мигание курсора в настройках
static void Display_Effects_1ms(void){
	//Обычная яркость ламп; шум и мигание курсора ниже меняют её поверх
	Lamps_BRG_Normal();

	uint8_t rtc_alert = (D.state == BROWSING && D.menu == TIME) ? RTC_Alert() : RTC_OK;

	if (rtc_alert != RTC_OK) {
		//Цифры времени мигают: раз в секунду — время сбилось, его надо выставить заново;
		//четыре раза в секунду — нет связи с DS3231. Мигание идёт от своего счётчика, а не
		//от секунд DS3231: при остановленном генераторе оно всё равно должно работать
		Effect_Noise_Off();
		uint32_t ms = (D.counter_1s / takts4mc) % 1000;
		bool dark = (rtc_alert == RTC_NO_LINK) ? (ms % 250 < 125) : (ms < 500);
		if (dark) for (uint8_t i = 1; i < LAMPS_NUMBER; i++) nz_blank(i);
	} else if (D.state == BROWSING) {
		//Применяем эффект шума, если нужно. В меню настройки шума шумит цифра значения
		if (D.menu == SETS3) Effect_Noise_Demo();
		else if(Alarm[0].state < 3 && Alarm[1].state < 3 && D.menu == TIME && hsv_v_increase > 0.9f) Effect_Noise();
		else Effect_Noise_Off();
	//Если в режиме настройки - мигаем курсором
	} else if (D.state == SETTINGS) {
		if (D.menu != SETS3) Effect_Noise_Off();
		//В этом случае все лампы горят на полную яркость
		if((D.counter_1s/takts4mc)%500 > 200)
			Chg_BRG_All(D.brg_all);
		else {
			//В этих случаях притухают две лампы (значение). В меню эффекта смены цифр и шума
			//эффект и шум цифры значения видны поверх этого мигания
			if ((D.menu>=SETS1 && D.menu<=SETS9) || (D.menu>=A0_MELODY && D.menu<=A0_INTERVAL) || (D.menu>=A1_MELODY && D.menu<=A1_INTERVAL)){
				D.Lamp[1].BRG = D.brg_all;
				//D.Lamp[2].BRG = D.brg_all*2/3;
				D.Lamp[3].BRG = D.menu==SETS9 ? BRG_min/2 : D.brg_all/2;
				D.Lamp[4].BRG = D.menu==SETS9 ? BRG_max/2 : D.brg_all/2;
			//В этих случаях притухают все лампы
			}	else Chg_BRG_All(D.brg_all/2);
		}
		//Шум цифры значения при настройке шума — поверх мигания курсора
		if (D.menu == SETS3) Effect_Noise_Demo();
	} else {
		Effect_Noise_Off();
	}
}

static volatile uint8_t tick_1ms_enabled = 0;		//Включается вместе с индикацией, см. main()

void Tick_1ms(void){
	if (!tick_1ms_enabled) return;

	Buttons_Check();

	//Счётчик времени с последнего действия, мс
	if(A.any_action_counter) A.any_action_counter--;

	//Плавное нарастание яркости подсветки (раньше по 0.000025 в каждом тике TIM4, в double)
	if(hsv_v_increase < hsv_value_max) hsv_v_increase += hsv_v_step;

	Display_Effects_1ms();
}

void Tick_1ms_Enable(void){
	tick_1ms_enabled = 1;
}


//================================================		ЭФФЕКТЫ СМЕНЫ ЦИФР		================================================//
//Ход эффекта считается от времени с начала смены (E_Delay, тики окна лампы: E_DELAY — 0,7 с),
//а вид в каждый момент задаёт кривая. Раньше каждый эффект шёл своими счётчиками, и было
//несколько ошибок: «плавная смена» не гасила лампу полностью (оставался 1 тик из 32, и цифра
//подменялась, ещё светясь) и, если её прерывали (в таймере эффект у части ламп выключается),
//оставляла лампу притушенной; «перебор» шёл 9→1 и прыгал на нужную цифру.
//
//Состояние лампы (всё пишет прерывание, кроме Num и запроса Change = 1):
//  Num       — какая цифра должна быть (пишет основной цикл);
//  E_From    — с какой цифры идёт смена; Num_Prew — к какой (Num в начале смены);
//  Num_Set   — основная цифра окна лампы; в первых BRG_Prew тиках окна вместо неё горит
//              Num_Prew (наложение), последние BRG_Subtraction горящих тиков лампа тёмная;
//  Change    — 1: основной цикл просит эффект без смены цифры (смена меню), 2: эффект идёт;
//  E_Delay   — сколько тиков окна лампы эффект уже идёт.

//Плавная S-кривая (smoothstep) 3x^2 - 2x^3 на отрезке 0..256: медленно в начале и в конце
static inline uint32_t Ease_S(uint32_t x){
	return (x * x * (768 - 2 * x)) >> 16;
}

static void Lamp_Effect(volatile Lamp_TypeDef *L){
	uint8_t type = L->E_Type;

	//Новая смена: цифра изменилась или основной цикл попросил эффект. Если смена пришла
	//посреди эффекта, она начинается с той цифры, что сейчас видна ярче
	if (L->Num != L->Num_Prew || L->Change == 1) {
		L->E_From = (L->Change == 2 && L->BRG_Prew * 2 > L->BRG + 1) ? L->Num_Prew : L->Num_Set;
		L->Num_Prew = L->Num;
		L->E_Delay = 0;
		L->Change = 2;
	}

	//Эффекта нет или он закончился: лампа просто показывает цифру. Здесь же сбрасывается
	//всё, что мог оставить прерванный эффект
	if (L->Change != 2 || type == E_OFF || L->E_Delay >= E_DELAY) {
		L->Num_Set = L->Num_Prew = L->Num;
		L->BRG_Prew = 0;
		L->BRG_Subtraction = 0;
		L->Change = 0;
		return;
	}

	uint32_t t = ++L->E_Delay;
	uint32_t lit = L->BRG + 1u;				//Горящих тиков в окне при обычной яркости
	uint8_t from = L->E_From, to = L->Num_Prew;

	switch (type) {
		case E_OVERLAY: {
			//Наложение: новая цифра занимает всё больше горящих тиков окна, старая — всё
			//меньше, общая яркость не меняется. Доля новой растёт по S-кривой: слабый
			//«призрак» новой цифры проступает постепенно, старая так же постепенно уходит
			L->Num_Set = from;
			L->BRG_Prew = (uint8_t)((lit * Ease_S(t * 256 / E_DELAY) + 128) >> 8);
			L->BRG_Subtraction = 0;
		} break;

		case E_SMOOTH: {
			//Плавная смена: старая цифра гаснет, в полной темноте сменяется, новая разгорается.
			//Яркость (доля горящих тиков) меняется по квадрату — равномерно на глаз
			uint32_t half = E_DELAY / 2, x;
			if (t < half) {
				L->Num_Set = from;
				x = 256 - t * 256 / half;
			} else {
				L->Num_Set = to;
				x = (t - half) * 256 / (E_DELAY - half);
			}
			uint32_t on = (lit * x * x + 32768) >> 16;		//Горящих тиков сейчас, 0..lit
			L->BRG_Prew = 0;
			L->BRG_Subtraction = (uint8_t)(lit - on);		//lit — лампа тёмная целиком
		} break;

		case E_POISONING: {
			//Перебор: цифры бегут по кругу через все десять катодов и, замедляясь, как барабан
			//игрового автомата, останавливаются точно на новой. Заодно прожигаются катоды,
			//которые в часах почти не горят. Шагов — 10 и ещё сколько нужно до новой цифры
			//Замедление мягкое: пройдено n * (1,5x - 0,5x^2) шагов — первые цифры по ~30 мс,
			//последние по ~90 мс (при полном (1 - x)^2 предпоследняя держалась ~190 мс и
			//выглядела как неверное показание)
			uint8_t start = (from <= 9) ? from : ((to <= 9) ? to : 0);
			uint32_t n = 10 + ((to <= 9) ? (uint32_t)(to + 10 - start) % 10 : 0);
			uint32_t x = t * 256 / E_DELAY;
			uint32_t k = (n * ((x * (768 - x)) >> 1)) >> 16;
			L->Num_Set = (k >= n) ? to : (uint8_t)((start + k) % 10);
			L->BRG_Prew = 0;
			L->BRG_Subtraction = 0;
		} break;

		default: break;
	}
}

void Dynamic_Indication(void){

	//Яркость ламп, шум и мигание курсора считает Tick_1ms() раз в миллисекунду;
	//здесь, в каждом тике, — только анимация эффектов текущей лампы и вывод

	//Разделительные точки — независимо от цифр, см. Dots_Tick()
	Dots_Tick();

	volatile Lamp_TypeDef *L = &D.Lamp[D.id];

	//В меню эффекта смены цифр (SETS2) лампа значения показывает эффект и во время настройки
	if (D.state == BROWSING || (D.menu == SETS2 && D.id == 4)) {
		Lamp_Effect(L);
	} else {
		//В режиме настройки эффектов нет (мигание курсора — в Display_Effects_1ms())
		L->Change = 0;
		L->Num_Prew = L->Num;
		L->Num_Set = L->Num;
		L->BRG_Prew = 0;
		L->BRG_Subtraction = 0;
	}

	Anode_Reset();
	
	if(L->BRG_Counter <= (L->BRG - L->BRG_Subtraction))	{
		//Наложение: в первых BRG_Prew тиках окна — новая цифра
		uint8_t n = (L->BRG_Counter < L->BRG_Prew) ? L->Num_Prew : L->Num_Set;
		if (Anode_Set(n)) {
			Catode_Set(n, L->Num2);
		} else {
			//Пустое место (Num = 10): анод выключаем явно. Раньше он оставался включённым
			//с прошлого тика вместе с катодом, и при наложении из пустоты новая цифра сразу
			//горела в полную силу
			((GPIO_TypeDef *)(L->A_Port))->BRR = L->A_Pin;
			HV509_Clear();
		}
	}	else {
		//Прямая запись в регистры вместо HAL_GPIO_WritePin: этот код выполняется 14 тысяч раз в секунду
		((GPIO_TypeDef *)(L->A_Port))->BRR = L->A_Pin;

		//(Разделительные точки здесь больше не гасятся: они работают сами по себе, см. Dots_Tick)

		HV509_Clear();
	}
	
	if (D.Lamp[D.id].BRG_Counter > BRG_MAX)	{
		//Визуальный эффект шума при настройке
		//if(D.Lamp[4].Num < 10 && D.menu==SETS3) D.Lamp[4].Num2 = (S.noise == 0 ? 11 : rand()%(45 - S.noise*4));
		D.Lamp[D.id].BRG_Counter = 0;
		D.id++;
		if(D.id >= LAMPS_NUMBER) D.id = 1;		//Только цифры 1..4; точки (0) — в Dots_Tick()
	} else D.Lamp[D.id].BRG_Counter++;
}

//Разделительные точки (неоновая лампа Ne1). Их транзисторы VT5/VT6 (PA5 — нижняя точка,
//PA4 — верхняя) не связаны ни с анодами цифр, ни с HV509, а неон светится от импульсов
//через конденсаторы при каждом переключении вывода. Поэтому точки выводятся независимо:
//первые (BRG + 1) тиков из каждых DOTS_PERIOD вывод переключается в каждом тике, остальное
//время держится в нуле — та же форма сигнала, что раньше в отдельной пятой позиции.
//Период равен кадру цифр (4 × 32 тика), поэтому точки, как и цифры, стали ярче на 25%.
#define DOTS_PERIOD		(DIGIT_LAMPS * (BRG_MAX + 2))
void Dots_Tick(void){
	static uint8_t dot_counter = 0;
	if (dot_counter <= D.Lamp[0].BRG) {
		if (D.Lamp[0].Dot1_State) Pin_Toggle(GPIOA, GPIO_PIN_5); else GPIOA->BRR = GPIO_PIN_5;
		if (D.Lamp[0].Dot2_State) Pin_Toggle(GPIOA, GPIO_PIN_4); else GPIOA->BRR = GPIO_PIN_4;
	} else {
		GPIOA->BRR = GPIO_PIN_5 | GPIO_PIN_4;
	}
	if (++dot_counter >= DOTS_PERIOD) dot_counter = 0;
}


//Переключить вывод одной записью в BSRR. HAL_GPIO_TogglePin в этой версии HAL делает
//ODR ^= pin (чтение-изменение-запись) и к тому же вызывается как функция в каждом тике
static inline void Pin_Toggle(GPIO_TypeDef *port, uint16_t pin){
	uint32_t odr = port->ODR;
	port->BSRR = ((odr & pin) << 16) | (~odr & pin);
}

uint8_t Anode_Set(uint8_t num){
	//Если обрабатываем точки
	if (D.Lamp[D.id].Model==NEON_DOT)	{

		//Нижняя точка
		//HAL_GPIO_TogglePin(GPIOA, GPIO_PIN_5);
		if(D.Lamp[D.id].Dot1_State)	Pin_Toggle(GPIOA, GPIO_PIN_5);
		//else HAL_GPIO_WritePin(GPIOA, GPIO_PIN_5,GPIO_PIN_RESET);
		//Верхняя точка
		//HAL_GPIO_TogglePin(GPIOA, GPIO_PIN_4);
		if(D.Lamp[D.id].Dot2_State)	Pin_Toggle(GPIOA, GPIO_PIN_4);//	HAL_GPIO_WritePin(GPIOA, GPIO_PIN_4, !HAL_GPIO_ReadPin(GPIOA, GPIO_PIN_5));
		//else HAL_GPIO_WritePin(GPIOA, GPIO_PIN_4,GPIO_PIN_RESET);
		
		//Нижняя точка
		/*if((!D.Lamp[D.id].Dot1_State && D.Lamp[D.id].BRG_Counter < D.Lamp[D.id].BRG/2) || 
			(!D.Lamp[D.id].Dot2_State && D.Lamp[D.id].BRG_Counter >= D.Lamp[D.id].BRG/2) || 
			(!D.Lamp[D.id].Dot1_State && !D.Lamp[D.id].Dot2_State)) {
			HAL_GPIO_WritePin((GPIO_TypeDef *)(D.Lamp[D.id].A_Port), D.Lamp[D.id].A_Pin, GPIO_PIN_RESET);
			return 0;
		}*/
		return 0;
	} 
	//Если обрабатываем цифровые лампы
	if ((D.Lamp[D.id].Model != NEON_DOT) && (D.Lamp[D.id].Dot1_State == 0) && (D.Lamp[D.id].Dot2_State == 0) && (num > 9))
	{	
		//HAL_GPIO_WritePin(GPIOA, GPIO_PIN_5,GPIO_PIN_RESET);
		//HAL_GPIO_WritePin(GPIOA, GPIO_PIN_4,GPIO_PIN_RESET);
		return 0;
	}

	((GPIO_TypeDef *)(D.Lamp[D.id].A_Port))->BSRR = D.Lamp[D.id].A_Pin;		//Анод включён
	return 1;
}

void Anode_Reset(void){
	//Только цифровые лампы 1..4: выводы точек (лампа 0) ведёт Dots_Tick()
	for(uint8_t i = 1; i < LAMPS_NUMBER; i++)	{
		if (i != D.id) ((GPIO_TypeDef *)(D.Lamp[i].A_Port))->BRR = D.Lamp[i].A_Pin;		//Анод выключен (без HAL)
		
		//Выключили точки
		//HAL_GPIO_WritePin(GPIOA, GPIO_PIN_5,GPIO_PIN_RESET);
		//HAL_GPIO_WritePin(GPIOA, GPIO_PIN_4,GPIO_PIN_RESET);
	}
		//DOTS
	//HAL_GPIO_WritePin(Control_anode_2_GPIO_Port, Control_anode_2_Pin, GPIO_PIN_RESET);
	//HAL_GPIO_WritePin(Control_anode_6_GPIO_Port, Control_anode_6_Pin, GPIO_PIN_RESET);
}

void Catode_Set(uint8_t Num, uint8_t Num2)	{
	uint16_t HV509_Buf = 0xFFFF;
	if(D.Lamp[D.id].Model == IN14){
		//Set_HV509(Num);
		//Фоновая цифра Num2 (эффект шума) — на последних Ghost тиках из горящих: слабый
		//«призрак» соседнего катода, а Num2 = 10 при Ghost = 255 гасит лампу целиком.
		//Раньше Num2 всегда занимала половину горящего времени, и подмена была очень заметной
		int16_t top = (int16_t)D.Lamp[D.id].BRG - D.Lamp[D.id].BRG_Subtraction;
		if (Num2 <= 10 && (int16_t)D.Lamp[D.id].BRG_Counter + D.Lamp[D.id].Ghost > top) Set_HV509(Num2);
		else Set_HV509(Num);
	} else if(D.Lamp[D.id].Model == NEON_DOT) {
					//DOTS
//	HAL_GPIO_TogglePin(Control_anode_2_GPIO_Port, Control_anode_2_Pin);
//	HAL_GPIO_TogglePin(Control_anode_6_GPIO_Port, Control_anode_6_Pin);
		//Нижняя точка
		//if(D.Lamp[D.id].Dot1_State && (D.Lamp[D.id].BRG_Counter < D.Lamp[D.id].BRG/2))
			//HV509_Buf &= 0xFBFF;
		//Верхняя точка
		//if(D.Lamp[D.id].Dot2_State && (D.Lamp[D.id].BRG_Counter >= D.Lamp[D.id].BRG/2))
			//HV509_Buf &= 0xFFEF;
		
		//HV509_Transmit(HV509_Buf);		//Transmit data			
	}
}
//#define IN8 1
void Set_HV509(uint8_t Num){
	uint16_t HV509_Buf = 0xFFFF;

	//Если все лампы ИН-8
#ifdef IN8
	if (D.Lamp[D.id].Model == IN14){
		//Левая точка
		if(D.Lamp[D.id].Dot1_State) HV509_Buf &= 0xFDFF;
		//Правая точка (её нет, поэтому тоже левая)
		if(D.Lamp[D.id].Dot2_State) HV509_Buf &= 0xFDFF;
		switch (Num)
		{
			case 0: HV509_Buf &= 0xEFFF; break;
			case 1: HV509_Buf &= 0xFFFB; break;
			case 2: HV509_Buf &= 0xFFF7; break;
			case 3: HV509_Buf &= 0xFFEF; break;
			case 4: HV509_Buf &= 0xFFDF; break;
			case 5: HV509_Buf &= 0xFFBF; break;
			case 6: HV509_Buf &= 0xFF7F; break;
			case 7: HV509_Buf &= 0xFEFF; break;
			case 8: HV509_Buf &= 0xFBFF; break;
			case 9: HV509_Buf &= 0xF7FF; break;
			default: HV509_Buf &= 0xFFFF; break;
		}
			HV509_Transmit(HV509_Buf);		//Transmit data
	}
	//(по умолчанию) Если все лампы ИН-14
#else
	if (D.Lamp[D.id].Model == IN14){
		//Левая точка
		if(D.Lamp[D.id].Dot1_State) HV509_Buf &= 0xDFFF;
		//Правая точка
		if(D.Lamp[D.id].Dot2_State) HV509_Buf &= 0xEFFF;
		switch (Num)
		{
			case 0: HV509_Buf &= 0xF7FF; break;
			case 1: HV509_Buf &= 0xFFBF; break;
			case 2: HV509_Buf &= 0xFFFB; break;
			case 3: HV509_Buf &= 0xFFF7; break;
			case 4: HV509_Buf &= 0xFFEF; break;
			case 5: HV509_Buf &= 0xFFDF; break;
			case 6: HV509_Buf &= 0xFF7F; break;
			case 7: HV509_Buf &= 0xFEFF; break;
			case 8: HV509_Buf &= 0xFDFF; break;
			case 9: HV509_Buf &= 0xFBFF; break;
			default: HV509_Buf &= 0xFFFF; break;
		}
			HV509_Transmit(HV509_Buf);		//Transmit data
	}	
#endif	
}

void BCD_to_Display(uint8_t data1, uint8_t data2){
	//if(D.state != PROCESS){
	//Выводим требуемые значения на дисплей, если он свободен (не находится в обработке)
    D.Lamp[1].Num = (data1 >> 4);                        //вывели старший разряд Xx:xx
    D.Lamp[2].Num = (data1 & 0x0F);                    //вывели младший разряд xX:xx
    D.Lamp[3].Num = (data2 >> 4);                        //вывели старший разряд xx:Xx
    D.Lamp[4].Num  = (data2 & 0x0F);                    //вывели младший разряд xx:xX

	//BACKGROUND NUMBERS!
/*    D.Lamp[1].Num2 = (data1 >> 4);                        //вывели старший разряд Xx:xx
    D.Lamp[2].Num2 = (data1 & 0x0F);                    //вывели младший разряд xX:xx
    D.Lamp[3].Num2 = (data2 >> 4);                        //вывели старший разряд xx:Xx
    D.Lamp[4].Num2  = (data2 & 0x0F);                    //вывели младший разряд xx:xX
		*/
	//}
}
//================================================		КАЛЕНДАРЬ		================================================//
//Год хранится в двух местах: последние две цифры — в DS3231 (00..99), век — в настройках
//S.centuary (20..99). Вместе это годы 2000..9999 — столько помещается на четыре лампы.

//Високосный ли год по григорианскому календарю: кратен 4, но не 100, либо кратен 400
//(2000 и 2400 — високосные, 2100, 2200, 2300 — нет)
bool Is_Leap_Year(uint16_t year){
	return (year % 4 == 0 && year % 100 != 0) || (year % 400 == 0);
}

//Число дней в месяце (1..12)
uint8_t Days_In_Month(uint8_t month, uint16_t year){
	if (month == 2) return Is_Leap_Year(year) ? 29 : 28;
	return ((month < 8 ? month : month + 1) % 2) ? 31 : 30;
}

//Текущий год целиком: век из настроек + две цифры из DS3231
uint16_t Current_Year(void){
	return S.centuary * 100 + BCD_to_Dec(DS3231.year);
}

uint8_t BCD_to_Dec(uint8_t data){
	return ((data >> 4) * 10 + (data & 0x0F));
}

uint8_t Dec_to_BCD(uint8_t data){
	return ((data/10 << 4) | (data%10));
}
/*
void Display_Request(uint8_t chg_menu, uint32_t chg_delay, uint8_t chg_dir){
	D.chg_menu = chg_menu;
	D.chg_delay = chg_delay;
	D.chg_direction = chg_dir;
	D.state = PROCESS;
}

void Display_Change(void){
	if(D.state == PROCESS){
		//Turn off all effects
		Chg_Effect_All(E_OFF);
		//encoder press disable when display change isn't complete
		//A.Button[0].state = NO_PRESS;
		//сдвиг влево
		if(D.chg_direction == LEFT) {
			if (D.chg_counter == D.chg_delay/8){
				D.Lamp[1].Num = D.Lamp[2].Num;
				D.Lamp[2].Num = D.Lamp[3].Num;
				D.Lamp[3].Num = D.Lamp[4].Num;
				D.Lamp[4].Num = 10;		
			} else if (D.chg_counter == D.chg_delay*2/8){
				D.Lamp[1].Num = D.Lamp[2].Num;
				D.Lamp[2].Num = D.Lamp[3].Num;
				D.Lamp[3].Num = 10;		
				D.Lamp[4].Num = 10;		
			} else if (D.chg_counter == D.chg_delay*3/8){
				D.Lamp[1].Num = D.Lamp[2].Num;
				D.Lamp[2].Num = 10;		
				D.Lamp[3].Num = 10;	
				D.Lamp[4].Num = 10;
			} else if (D.chg_counter == D.chg_delay*4/8){
				D.Lamp[1].Num = 10;
				D.Lamp[2].Num = 10;
				D.Lamp[3].Num = 10;
				D.Lamp[4].Num = (D.data1 >> 4);
			} else if (D.chg_counter == D.chg_delay*5/8){
				D.Lamp[1].Num = 10;
				D.Lamp[2].Num = 10;
				D.Lamp[3].Num = (D.data1 >> 4);
				D.Lamp[4].Num = (D.data1 & 0x0F);
			} else if (D.chg_counter == D.chg_delay*6/8){
				D.Lamp[1].Num = 10;
				D.Lamp[2].Num = (D.data1 >> 4);
				D.Lamp[3].Num = (D.data1 & 0x0F);
				D.Lamp[4].Num = (D.data2 >> 4);
			} else if (D.chg_counter == D.chg_delay*7/8){
				D.Lamp[1].Num = (D.data1 >> 4);
				D.Lamp[2].Num = (D.data1 & 0x0F);
				D.Lamp[3].Num = (D.data2 >> 4);
				D.Lamp[4].Num = (D.data2 & 0x0F);
			}
		//сдвиг вправо
		} else if(D.chg_direction == RIGHT) {
				if (D.chg_counter == D.chg_delay/8){
				D.Lamp[4].Num = D.Lamp[3].Num;
				D.Lamp[3].Num = D.Lamp[2].Num;		
				D.Lamp[2].Num = D.Lamp[1].Num;
				D.Lamp[1].Num = 10;								
			} else if (D.chg_counter == D.chg_delay*2/8){
				D.Lamp[4].Num = D.Lamp[3].Num;		
				D.Lamp[3].Num = D.Lamp[2].Num;	
				D.Lamp[2].Num = 10;
				D.Lamp[1].Num = 10;
			} else if (D.chg_counter == D.chg_delay*3/8){
				D.Lamp[4].Num = D.Lamp[3].Num;
				D.Lamp[3].Num = 10;
				D.Lamp[2].Num = 10;		
				D.Lamp[1].Num = 10;	
			} else if (D.chg_counter == D.chg_delay*4/8){
				D.Lamp[4].Num = 10;
				D.Lamp[3].Num = 10;
				D.Lamp[2].Num = 10;
				D.Lamp[1].Num = (D.data2 & 0x0F);
			} else if (D.chg_counter == D.chg_delay*5/8){
				D.Lamp[4].Num = 10;
				D.Lamp[3].Num = 10;
				D.Lamp[2].Num = (D.data2 & 0x0F);
				D.Lamp[1].Num = (D.data2 >> 4);
			} else if (D.chg_counter == D.chg_delay*6/8){
				D.Lamp[4].Num = 10;
				D.Lamp[3].Num = (D.data2 & 0x0F);
				D.Lamp[2].Num = (D.data2 >> 4);
				D.Lamp[1].Num = (D.data1 & 0x0F);
			} else if (D.chg_counter == D.chg_delay*7/8){
				D.Lamp[4].Num = (D.data2 & 0x0F);
				D.Lamp[3].Num = (D.data2 >> 4);
				D.Lamp[2].Num = (D.data1 & 0x0F);
				D.Lamp[1].Num = (D.data1 >> 4);
			}
		}
	
		if (D.chg_counter < D.chg_delay)
			D.chg_counter++;
		else {
			//Восстановить эффект
			Chg_Effect_All(S.effect_change);

			D.chg_counter = 0;
			D.state = BROWSING; 		//Вернули режим просмотра
		}
	}
}
*/

//Меню эффекта смены цифр (SETS2): какую цифру показать на лампе значения. Почти всё время
//это само значение, но раз в EFFECT_DEMO_PERIOD оно на EFFECT_DEMO_HOLD сменяется «пробной»
//цифрой (значение + 5) и обратно — выбранным эффектом, так что видно, как он выглядит.
//Пробная цифра 5..8 не совпадает ни с одним значением настройки (0..3).
//Отсчёт начинается заново при входе в меню и при каждом изменении значения: первый показ —
//через EFFECT_DEMO_START, а новое значение сразу появляется с новым эффектом
#define EFFECT_DEMO_START		1500	//мс
#define EFFECT_DEMO_PERIOD	4000	//мс
#define EFFECT_DEMO_HOLD		1100	//мс, вместе с самим эффектом (0,7 с)
uint8_t Effect_Demo_Digit(uint8_t value){
	static uint32_t start, last_call;
	static uint8_t last_value = 0xFF;
	uint32_t now = HAL_GetTick();
	//Функцию давно не вызывали — значит, только что вошли в меню
	if (now - last_call > 100 || value != last_value) {
		start = now;
		last_value = value;
	}
	last_call = now;

	uint32_t t = now - start;
	if (t < EFFECT_DEMO_START) return value;
	t = (t - EFFECT_DEMO_START) % EFFECT_DEMO_PERIOD;
	return (t < EFFECT_DEMO_HOLD) ? (uint8_t)((value + 5) % 10) : value;
}

void Show_Menu(int8_t dir){

	if (dir != 0) {
		//Получаем новый статус
		uint8_t new_menu = D.menu + dir;
		if(D.menu >= TIME && D.menu <= SETS9) new_menu = new_menu < TIME ? SETS9 : (new_menu > SETS9 ? TIME : new_menu);
		else if(D.menu >= A0_TIME && D.menu <= A0_INTERVAL) new_menu = new_menu < A0_TIME ? A0_INTERVAL : (new_menu > A0_INTERVAL ? A0_TIME : new_menu);
		else if(D.menu >= A1_TIME && D.menu <= A1_INTERVAL) new_menu = new_menu < A1_TIME ? A1_INTERVAL : (new_menu > A1_INTERVAL ? A1_TIME : new_menu);

		//Читаем данные из FLASH
		FLASH_ReadSettings();
		
		//Устанавливаем новый статус
		D.menu = new_menu;
	}
	
	uint8_t Alarm_Number = 0;
	
	//Обновляем дисплей
	switch (D.menu){

		case TIMER:
			Show_TIMER();
			break;
		
		case TIME:
			Show_TIME();
			break;
		
		case DATE:
			BCD_to_Display(DS3231.date, DS3231.month);
			break;
		
		case YEAR:
			Show_Year();
			break;

		case SETS1:
			D.Lamp[1].Num = 1;		//Уровень меню
			D.Lamp[2].Num = 10;		//Гасим
			D.Lamp[3].Num = S.Timer.melody/10;	//номер мелодии
			D.Lamp[4].Num = S.Timer.melody%10;	//номер мелодии					
			break;
		
		case SETS2:
			D.Lamp[1].Num = 2;		//Уровень меню
			D.Lamp[2].Num = 10;		//Гасим
			D.Lamp[3].Num = 10;		//Гасим
			//Эффект смены цифр: цифра раз в несколько секунд сменяется этим эффектом
			D.Lamp[4].Num = Effect_Demo_Digit(S.effect_change);
			break;

		case SETS3:
			D.Lamp[1].Num = 3;		//Уровень меню
			D.Lamp[2].Num = 10;		//Гасим
			D.Lamp[3].Num = 10;		//Гасим
			D.Lamp[4].Num = S.noise;	//Эффект шума: цифра шумит с этой силой (Effect_Noise_Demo)
			break;

		case SETS4:
			D.Lamp[1].Num = 4;		//Уровень меню
			D.Lamp[2].Num = 10;		//Гасим
			D.Lamp[3].Num = 10;		//Гасим
			D.Lamp[4].Num = S.effect_dots;	//Эффект для точек: разделительные точки ведут себя так же (Set_Dots)
			break;
		
		case SETS5:
			D.Lamp[1].Num = 5;		//Уровень меню
			D.Lamp[2].Num = 10;		//Гасим
			D.Lamp[3].Num = (S.time_format == 0 ? 2 : 1); //0 - 24 часа, 1 - 12 часов
			D.Lamp[4].Num = (S.time_format == 0 ? 4 : 2);	//0 - 24 часа, 1 - 12 часов
			break;
		
		case SETS6:
			delay_hue_user = RAINBOW_PERIOD(S.rainbow_period);
			D.Lamp[1].Num = 6;		//Уровень меню
			D.Lamp[2].Num = 10;		//Гасим
			D.Lamp[3].Num = 10;		//Гасим
			D.Lamp[4].Num = S.volume_menu;	//Громкость меню	
			break;
		
		case SETS7:
			D.Lamp[1].Num = 7;		//Уровень меню
			D.Lamp[2].Num = 10;		//Гасим
			D.Lamp[3].Num = 10;		//Гасим
			D.Lamp[4].Num = S.rainbow_period;		 //Период радуги
			break;
		
		case SETS8:
			delay_hue_user = RAINBOW_PERIOD(S.rainbow_period);
			D.Lamp[1].Num = 8;		//Уровень меню
			D.Lamp[2].Num = 10;		//Гасим
			D.Lamp[3].Num = S.leds_min;
			D.Lamp[4].Num = S.leds_max;			
			break;
		
		case SETS9:
			D.Lamp[1].Num = 9;		//Уровень меню
			D.Lamp[2].Num = 10;		//Гасим
			D.Lamp[3].Num = S.brg_min;
			D.Lamp[4].Num = S.brg_max;			
			break;
		
		case A0_TIME:
		case A1_TIME:
			//Set_Dots();			
			Show_Alarm_Time(D.menu);
			break;
		
		case A1_MELODY:
			Alarm_Number = 1;
		case A0_MELODY:
			D.Lamp[1].Num = 1;		//Уровень меню 1
			D.Lamp[2].Num = 10;		//Гасим
			D.Lamp[3].Num = S.Alarm[Alarm_Number].melody/10;	//номер мелодии
			D.Lamp[4].Num = S.Alarm[Alarm_Number].melody%10;	//номер мелодии					
			break;
		
		case A1_VOLUME:
			Alarm_Number = 1;
		case A0_VOLUME:	
			D.Lamp[1].Num = 2;		//Уровень меню
			D.Lamp[2].Num = 10;		//Гасим
			D.Lamp[3].Num = 10;		//Гасим
			D.Lamp[4].Num = S.Alarm[Alarm_Number].volume;
			break;
		
		case A1_DURATION:
			Alarm_Number = 1;
		case A0_DURATION:
			D.Lamp[1].Num = 3;		//Уровень меню
			D.Lamp[2].Num = 10;		//Гасим
			D.Lamp[3].Num = S.Alarm[Alarm_Number].duration/10;
			D.Lamp[4].Num = S.Alarm[Alarm_Number].duration%10;
			break;
		
		case A1_REPEATS:
			Alarm_Number = 1;
		case A0_REPEATS:
			D.Lamp[1].Num = 4;		//Уровень меню
			D.Lamp[2].Num = 10;		//Гасим
			D.Lamp[3].Num = S.Alarm[Alarm_Number].repeats/10;
			D.Lamp[4].Num = S.Alarm[Alarm_Number].repeats%10;
			break;
		
		case A1_INTERVAL:
			Alarm_Number = 1;
		case A0_INTERVAL:
			D.Lamp[1].Num = 5;		//Уровень меню
			D.Lamp[2].Num = 10;		//Гасим
			D.Lamp[3].Num = S.Alarm[Alarm_Number].interval/10;
			D.Lamp[4].Num = S.Alarm[Alarm_Number].interval%10;
			break;
		
		default: break;
	}
}


//Автоповтор при удержании кнопки i (j — другая кнопка). Вызывается раз в 1 мс, пока кнопка
//нажата после антидребезга. Возвращает true, если удержание стало автоповтором: тогда счётчик
//длительного нажатия не растёт, и длительное нажатие не наступает.
//Автоповтор — только в режиме настройки (в просмотре длительное нажатие включает будильники)
//и только пока вторая кнопка отпущена: обе кнопки вместе — это сохранение или выход
static bool Button_Repeat_Tick(uint8_t i, uint8_t j){
	volatile Button_TypeDef *b = &A.Button[i];
	bool other_pressed = HAL_GPIO_ReadPin(GPIOA, (j==0 ? Button_1_Pin : Button_2_Pin)) == GPIO_PIN_RESET;

	if (b->repeat_count == 0) {
		if (D.state != SETTINGS || other_pressed || b->buttoncounter < REPEAT_DELAY) return false;
		//Первый шаг
		b->repeat_count = 1;
		b->repeat_pending++;
		b->repeat_interval = REPEAT_FIRST;
		b->repeat_timer = REPEAT_FIRST;
		return true;
	}

	//Вторую кнопку нажали посреди автоповтора — шаги приостанавливаются
	if (other_pressed) return true;

	if (--b->repeat_timer == 0) {
		if (b->repeat_pending < 255) b->repeat_pending++;
		if (b->repeat_count < 255) b->repeat_count++;
		b->repeat_interval = (b->repeat_interval > REPEAT_MIN + REPEAT_ACCEL) ? b->repeat_interval - REPEAT_ACCEL : REPEAT_MIN;
		b->repeat_timer = b->repeat_interval;
	}
	return true;
}

void Buttons_Check(void) {

	//Начинаем опрос кнопок только после выхода подсветки на режим
	if(hsv_v_increase > 0.3f){
		
		for(uint8_t i = 0; i < 2; i++){
			
			uint8_t j = (i==0 ? 1 : 0);			//номер соседней кнопки

		//Определение скорости кликов		
		//for(uint8_t i = 0; i < 2; i++){
			if (A.Button[i].state == SHORT_PRESS){
				//if turbo speed
				if (A.Button[i].click_speed == STOP){
					if (A.Button[i].click_counter > CLICK_TURBO) A.Button[i].click_speed = TURBO;
					//if high speed
					else if (A.Button[i].click_counter > CLICK_FAST) A.Button[i].click_speed = FAST;
					//if low speed
					else A.Button[i].click_speed = SLOW;
				}
				A.Button[i].click_counter = CLICK_PERIOD;
			}		
	//	}
			//Определение скорости кликов
			//Уменьшаем значение счетчика
			if(A.Button[i].click_counter) A.Button[i].click_counter--;
			
			//Если кнопка обрабатывается и двойное нажатие не зафиксировано
			if (A.Button[i].state == PROCESS_PRESS && A.both_press == NO_PRESS) {
				//Проверяем на дребезг контактов
				if (A.Button[i].buttoncounter < RATTLING) {
					if (HAL_GPIO_ReadPin(GPIOA, (i==0 ? Button_1_Pin : Button_2_Pin)) == GPIO_PIN_RESET){
						A.Button[i].buttoncounter++; //увеличить значение счетчика
						A.Button[i].release_counter = 0;		//Новое нажатие: отпускание отсчитывается заново
					} else {
						//это всего лишь дребезг
						A.Button[i].state = NO_PRESS;
						//сбрасываем значение счетчика
						A.Button[i].buttoncounter = 0;
						//Кнопка отпущена: следующее удержание начнёт автоповтор заново, с паузой
						A.Button[i].repeat_count = 0;
					}
					//Проверяем короткое нажатие
				} else if ((A.Button[i].buttoncounter >= RATTLING) && (A.Button[i].buttoncounter < LONG_PRESS_DELAY)) {
					if (HAL_GPIO_ReadPin(GPIOA, (i==0 ? Button_1_Pin : Button_2_Pin)) == GPIO_PIN_RESET) {
						A.Button[i].release_counter = 0;
						//Пока идёт автоповтор, счётчик стоит
						if (!Button_Repeat_Tick(i, j)) A.Button[i].buttoncounter++; //увеличить значение счетчика
					//Если кнопку отпустили возможно несколько вариантов:
					} else {
						//Отпускание засчитывается, когда кнопка отпущена RELEASE_DEBOUNCE мс подряд:
						//до этого это может быть отскок контакта посреди нажатия
						if (A.Button[i].release_counter < RELEASE_DEBOUNCE) A.Button[i].release_counter++;
						if (A.Button[i].release_counter >= RELEASE_DEBOUNCE) {
							//Отпустили после автоповтора: шаги уже сделаны, короткого нажатия нет.
							//А если автоповтор идёт у другой кнопки, это нажатие — случайное касание:
							//иначе после её отпускания сработало бы двойное нажатие (сохранение и выход)
							if (A.Button[i].repeat_count || A.Button[j].repeat_count) {
								A.Button[i].repeat_count = 0;
								A.Button[i].state = NO_PRESS;
								A.Button[i].buttoncounter = 0;
							//Если другая кнопка отпущена
							} else if (HAL_GPIO_ReadPin(GPIOA, (j==0 ? Button_1_Pin : Button_2_Pin)) == GPIO_PIN_SET){
								//Если другая кнопка до этого тоже была нажата - устанавливаем флаг короткого двойного нажатия
								if (A.Button[j].buttoncounter > 0 && A.Button[j].buttoncounter < LONG_PRESS_DELAY) {
									A.both_press = SHORT_PRESS;
									A.Button[i].buttoncounter = RATTLING;
									A.Button[j].buttoncounter = RATTLING;
									A.Button[i].state = NO_PRESS;
									A.Button[j].state = NO_PRESS;
								//Если другая кнопка до этого не была нажата - устанавливаем флаг короткого нажатия кнопки
								} else {
									//Сбросили счетчик скорости кликов
									A.Button[i].click_speed = STOP;
									//регистрация короткого нажатия
									A.Button[i].state = SHORT_PRESS;
									//сбрасываем значение счетчика
									A.Button[i].buttoncounter = 0;
								}
							}
							//запускаем обратный отсчет для нахождения в меню
							A.any_action_counter = TIME_SETS;
						}
					}
				}	else {
					//Сбросили счетчик скорости кликов
					A.Button[i].click_speed = STOP;
					//Если счеткик обеих кнопок перевалил за длительное нажатие - устанавливаем флаг длительного двойного нажатия
					if (A.Button[j].buttoncounter >= RATTLING/* && HAL_GPIO_ReadPin(GPIOA, (j==0 ? Button_1_Pin : Button_2_Pin)) == GPIO_PIN_RESET*/) {
						A.both_press = LONG_PRESS;
						A.Button[i].buttoncounter = LONG_PRESS_DELAY;
						A.Button[j].buttoncounter = LONG_PRESS_DELAY;
						A.Button[i].state = NO_PRESS;
						A.Button[j].state = NO_PRESS;
					}
					//регистрация длительного нажатия
					else 	A.Button[i].state = LONG_PRESS;
					
					//запускаем обратный отсчет для нахождения в меню
					A.any_action_counter = TIME_SETS;
				}
			//Если кнопка не обрабатывается и двойное нажатие не зафиксировано
			} else if (A.Button[i].state == NO_PRESS && A.both_press == NO_PRESS) {
				//если счетчик не сброшен, но состояние кнопки обработано
				if (A.Button[i].buttoncounter >= LONG_PRESS_DELAY)	{
					//ждем отжатия кнопки
					//обнуляем счетчик только когда кнопку отожмут наконец
					if (HAL_GPIO_ReadPin(GPIOA, (i==0 ? Button_1_Pin : Button_2_Pin)) == GPIO_PIN_SET) {
						A.Button[i].buttoncounter = 0;
						//Если зарегистрировано двойное нажатие, то обнуляем счетчик соседней кнопки тоже
						//if (A.both_press != NO_PRESS) A.Button[j].buttoncounter = 0;
					}
					if (A.Button[i].buttoncounter == 0) A.Button[i].state = PROCESS_PRESS; //запускаем обработку нажатия
				} else {
					A.Button[i].buttoncounter = 0;
					A.Button[i].state = PROCESS_PRESS;
				}
			}
		}
	}
}

void Buttons_Reset(void) {
	//Три поля сбрасываются одной операцией: иначе прерывание (Buttons_Check) может
	//выполниться посередине и увидеть одну кнопку сброшенной, а двойное нажатие — нет
	uint32_t primask = __get_PRIMASK();
	__disable_irq();
	A.Button[0].state = NO_PRESS;
	A.Button[1].state = NO_PRESS;
	A.both_press = NO_PRESS;
	//Шаги автоповтора, не забранные до сброса, к следующему действию не относятся
	A.Button[0].repeat_pending = 0;
	A.Button[1].repeat_pending = 0;
	__set_PRIMASK(primask);
}

//Есть ли шаг для настройки: короткое нажатие или шаг автоповтора при удержании
bool Buttons_Step_Pending(void){
	return A.Button[R_BUTTON].state == SHORT_PRESS || A.Button[L_BUTTON].state == SHORT_PRESS ||
	       A.Button[R_BUTTON].repeat_pending != 0 || A.Button[L_BUTTON].repeat_pending != 0;
}

//Функция возвращает дифференциальное значение в зависимости от скорости кликов
int8_t Get_Click_Diff(uint8_t diff_slow, uint8_t diff_fast, uint8_t diff_turbo){
	
	//Воспроизводим звук
	if ((A.Button[R_BUTTON].state == SHORT_PRESS || A.Button[L_BUTTON].state == SHORT_PRESS) && 
		(D.menu != A0_MELODY && D.menu != A1_MELODY && D.menu != SETS1 &&	\
		D.menu != A0_VOLUME && D.menu != A1_VOLUME &&	\
		Alarm[0].state < 2 && Alarm[1].state < 2))
		//Правая кнопка (+) — интонация вверх, левая (-) — вниз
		Play_Music(PLAY_SYSTEM, A.Button[R_BUTTON].state == SHORT_PRESS ? SONG_TAP : SONG_TAP_DOWN, S.volume_menu, SYS_OCTAVE);
		
	//Определяем направление изменения + или -
	int8_t diff = (A.Button[R_BUTTON].state == SHORT_PRESS ? diff_slow : (A.Button[L_BUTTON].state == SHORT_PRESS ? -diff_slow : 0));
	
	if (diff > 0){
		if (A.Button[R_BUTTON].click_speed == FAST) diff *= diff_fast;	
		else if (A.Button[R_BUTTON].click_speed == TURBO) diff *= diff_turbo;
	} else if (diff < 0){
		if (A.Button[L_BUTTON].click_speed == FAST) diff *= diff_fast;	
		else if (A.Button[L_BUTTON].click_speed == TURBO) diff *= diff_turbo;
	}
	
	//Удержание кнопки: шаги автоповтора отсчитывает Buttons_Check() по времени (первый через
	//REPEAT_DELAY, дальше всё чаще). Раньше значение менялось на каждом круге основного цикла,
	//и скорость зависела от длительности круга. Шаг растёт с длительностью удержания: сначала
	//diff_slow, затем в diff_fast и в diff_turbo раз крупнее — как при быстрых кликах
	if (diff == 0) {
		for (uint8_t i = 0; i < 2; i++) {
			uint32_t primask = __get_PRIMASK();
			__disable_irq();
			uint8_t pending = A.Button[i].repeat_pending;
			uint8_t count = A.Button[i].repeat_count;
			A.Button[i].repeat_pending = 0;
			__set_PRIMASK(primask);
			if (pending == 0) continue;
			//Если шагов накопилось несколько (круг цикла затянулся, например на записи во флеш),
			//делаем один: значение не прыгает
			int8_t step = diff_slow * (count > REPEAT_TURBO_AFTER ? diff_turbo : (count > REPEAT_FAST_AFTER ? diff_fast : 1));
			diff = (i == R_BUTTON) ? step : -step;
		}
	}
	//ОСтаемся в меню настройки 
	if (diff != 0) A.any_action_counter = TIME_SETS;
	
	if(A.Button[L_BUTTON].state == LONG_PRESS && HAL_GPIO_ReadPin(GPIOA, Button_1_Pin) == GPIO_PIN_SET) A.Button[L_BUTTON].state = NO_PRESS;
	
	if(A.Button[R_BUTTON].state == LONG_PRESS && HAL_GPIO_ReadPin(GPIOA, Button_2_Pin) == GPIO_PIN_SET) A.Button[R_BUTTON].state = NO_PRESS;

	//if(A.Button[L_BUTTON].state == SHORT_PRESS) A.Button[L_BUTTON].click_speed = STOP;		//Вернули состояние остановки
	//if(A.Button[R_BUTTON].state == SHORT_PRESS) A.Button[R_BUTTON].click_speed = STOP;		//Вернули состояние остановки
		
	return diff;
}

//Номер мелодии будильника i. В режиме «новая мелодия каждый день» (S.Alarm[i].melody == 0)
//он хранится в регистре даты будильника DS3231, который основной цикл уже прочитал.
//Раньше здесь на каждом круге вызывался DS3231_Get_Melody() со своим чтением DS3231 —
//два лишних чтения за круг. Неверный номер исправляют при запуске (Check_All_Data) и
//после звонка (DS3231_Set_Melody), здесь вместо него просто играет первая мелодия
static uint8_t Alarm_Melody(uint8_t i){
	if (S.Alarm[i].melody != 0) return S.Alarm[i].melody;
	uint8_t melody = DS3231.A[i].date;
	return (melody == 0 || melody > SONG_LAST) ? 1 : melody;
}

void Check_Alarms(void){
	//БУДИЛЬНИК 0 ИМЕЕТ БОЛЕЕ ВЫСОКИЙ ПРИОРИТЕТ и обрабатывается первым
	static uint32_t repeats_counter[2];

	//Проверяем оба будильника
	for(uint8_t i = 0; i < 2; i++){

		//Получаем номер мелодии
		uint8_t melody = Alarm_Melody(i);

		//если будильник разрешен и принят в обработку
		if (DS3231_A_I[i] == 1 && (DS3231.control_status & (i==0 ? DS3231_FLAG_A1F : DS3231_FLAG_A2F)) && (DS3231.control & (i==0 ? DS3231_FLAG_A1IE : DS3231_FLAG_A2IE))) {

			//повторная проверка — только по свежим данным: если DS3231 не ответил, флаг
			//в памяти мог остаться от прошлого чтения
			if (DS3231_Get_Data() &&
			    DS3231_A_I[i] == 1 && (DS3231.control_status & (i==0 ? DS3231_FLAG_A1F : DS3231_FLAG_A2F)) && (DS3231.control & (i==0 ? DS3231_FLAG_A1IE : DS3231_FLAG_A2IE))) {
				DS3231_Write_Byte(DS3231_CONTROL_STAT, DS3231.control_status & (i==0 ? (~DS3231_FLAG_A1F) : (~DS3231_FLAG_A2F)));        //сбросить прерывание будильника
				
				//Проверяем, как настроен будильник, раз в минуту (A1M2 и A1M3 и A1M4 единицы) или нет
				//Alarm when seconds match
				if ((DS3231.A[i]._minutes & DS3231_FLAG_A1M2) && (DS3231.A[i]._hours & DS3231_FLAG_A1M3) && (DS3231.A[i]._date & DS3231_FLAG_A1M4)){
					//Если при повторных входах состояние нулевое (что является ошибкой), обнуляем все счетчики и выходим
					if(Alarm[i].state == 0) Reset_Alarm(i);

					if (Alarm[i].repeats_counter != 0) {
						Alarm[i].repeats_counter--;
						//значит первый повтор состоялся и это один из следующих повторов
						if(Alarm[i].state != 0 && Alarm[i].repeats_counter < repeats_counter[i]) {
							//Проверяем, делать ли повтор
							if(Alarm[i].state != 0 && (Alarm[i].repeats_counter % (S.Alarm[i].interval + S.Alarm[i].duration) == 0)){
								
								Alarm_Play(i, melody);
							}
						}
					}
					//Если счетчик повторов равен 0 и мелодия не проигрывается - отключаем будильник
					if(Alarm[i].repeats_counter == 0 && Alarm[i].state != 3 && Alarm[i].state != 2) Alarm_Finish(i);

				//Первая обработка, Alarm when hours, minutes, and seconds match
				} else 	if ((~DS3231.A[i]._minutes & DS3231_FLAG_A1M2) && (~DS3231.A[i]._hours & DS3231_FLAG_A1M3) && (DS3231.A[i]._date & DS3231_FLAG_A1M4)){
					Reset_Alarm(i);
				
					//Выставили счетчик повторов
					Alarm[i].repeats_counter = (S.Alarm[i].duration + S.Alarm[i].interval) * S.Alarm[i].repeats;
					//Проверяем, не превышает ли счетчик 1400 минут (23 часа и 20 минут), 40 минут отводится на погрешность системного таймера в сутки
					if(Alarm[i].repeats_counter > 1400){
						uint16_t over_r = 0;		//over_repeats
						//Считаем количество лишних повторов
						for (over_r = 1; (S.Alarm[i].duration + S.Alarm[i].interval)*over_r < (Alarm[i].repeats_counter - 1400); over_r++) {};
						//Вычитаем лишние повторы
						Alarm[i].repeats_counter = Alarm[i].repeats_counter - (S.Alarm[i].duration + S.Alarm[i].interval) * over_r;
					}
					//Скопировали значение счетчика в статический массив
					repeats_counter[i] = Alarm[i].repeats_counter;
					
					Alarm_Play(i, melody);
					//Разрешаем будильник раз в минуту
					DS3231_Alarm_Every_Min(i);
					//ОШИБКА! Может возникнуть при считывании неверных параметров с RTC
				} else {
					Reset_Alarm(i);
					//Если воспроизведение не занятно другим будильником - останавливаем ошибочное воспроизведение
					if ((i==1 && Alarm[0].state != 3) || (i==0 && Alarm[1].state != 3))	Play_Music(PLAY_PAUSE, 1, 0, 0);
					DS3231_Alarm_Every_Time(i, DS3231_A_I[i]);	
				}
			}
		}
		//Выполняем дальнейший проигрыш мелодии только в том случае, если будильник разрешен!
		if(DS3231_A_I[i] == 1 && (DS3231.control & (i==0 ? DS3231_FLAG_A1IE : DS3231_FLAG_A2IE))){
			//Играем мелодию с паузами С ПОМОЩЬЮ ФОНОВОГО СЧЕТЧИКА
			if (Alarm[i].state == 2){
				//Если время фонового воспроизведение истекло
				if (Alarm[i].fake_play_counter == 0){
					
					if(Alarm[i].melody_counter != 0) {
						//Если воспроизведение не занятно - выводим воспроизведение из фона
						if ((i==1 && Alarm[0].state != 3) || (i==0 && Alarm[1].state != 3)) {
							Alarm_Show();
							//Состояние будильника - мелодия
							Alarm[i].state = 3;
							//Воспроизводим паузу
							if (Alarm[i].melody_counter % 2 == 0){
								Play_Music(PLAY_PAUSE, 0, 0, 0);
							//Воспроизводим мелодию: первая слышимая — с нарастанием громкости
							} else {
								Alarm_Melody_Play(i, melody);
							}
						} else {
							//Состояние будильника - ожидает в очереди
							Alarm[i].state = 2;
							//Воспроизводим паузу в фоне
							if (Alarm[i].melody_counter % 2 == 0){
								//Получаем длительность паузы и возводим счетчик
								uint32_t song_duration = rtttl_duration(pause_sys[0], 0);
								Alarm[i].fake_play_counter = takts4mc*song_duration;// + (song_duration*takts4mc/50);
								//test2=S.Alarm[i].fake_play_counter;
							//Воспроизводим мелодию в фоне
							} else {
								uint32_t song_duration = rtttl_duration(song[melody], Get_Octave(melody));
								Alarm[i].fake_play_counter = song_duration*takts4mc;// + (song_duration*takts4mc/50);
								//test1 = S.Alarm[i].fake_play_counter;
							}
						}
						//Уменьшаем счетчик повторов мелодии
						Alarm[i].melody_counter--;
						//Если повторы закончились
					} else {
						//Состояние будильника - обрабатывается в фоне
						if (Alarm[i].repeats_counter != 0)	Alarm[i].state = 1;
						//Состояние будильника - обработан
						else Alarm_Finish(i);
					}
				}
			}
			//Играем мелодию с паузами
			if (Alarm[i].state == 3){
				uint8_t rtttl_state = rtttl_check();
				if (rtttl_state != PLAY_MELODY && rtttl_state != PLAY_PAUSE){
					
					if(Alarm[i].melody_counter != 0) {
						Alarm_Show();
						//Состояние будильника - мелодия
						Alarm[i].state = 3;
						//Воспроизводим паузу
						if (Alarm[i].melody_counter % 2 == 0){
							Play_Music(PLAY_PAUSE, 0, 0, 0);
						//Воспроизводим мелодию
						} else {
							Alarm_Melody_Play(i, melody);
						}
						//Уменьшаем счетчик повторов мелодии
						Alarm[i].melody_counter--;
						//Если повторы закончились
					} else {
						//Состояние будильника - обрабатывается
						if (Alarm[i].repeats_counter != 0)	Alarm[i].state = 1;
						//Состояние будильника - обработан
						else Alarm_Finish(i);
					}
				}
			}
		} else Reset_Alarm(i);
	}
	
	//Если необходимо, играем мелодию таймера с паузами
	uint8_t rtttl_state = rtttl_check();
	if (rtttl_state != PLAY_MELODY && rtttl_state != PLAY_PAUSE && D.menu == TIMER && D.state == SETTINGS && Timer.melody_counter > TIMER_START){
		if(Timer.melody_counter > 0) {

			if (Timer.melody_counter % 2 == 0){
				//Воспроизводим паузу
				Play_Music(PLAY_PAUSE, 1, 0, 0);
		
			} else {
				//Получаем номер мелодии
				uint8_t melody_timer = (S.Timer.melody == 0 ? Timer.melody_00 : S.Timer.melody);
				//Воспроизводим мелодию (повтор — сразу на полной громкости, без нарастания)
				Play_Music(PLAY_MELODY, melody_timer, VOLUME_MAX, Get_Octave(melody_timer));
			}
			//Уменьшаем счетчик повторов мелодии
			Timer.melody_counter--;
			//Если повторы закончились
		} else {
			//Переходим к отображению времени
			//D.menu = TIME;
			//D.state = BROWSING;
			Timer.melody_counter = TIMER_STOP;
			//Сохраняем новый номер мелодии
			//Если в настройках выбран режим новой мелодии каждый день, то инкрементируем номер
			if(S.Timer.melody == 0) Timer.melody_00 = Timer.melody_00+1 > SONG_LAST ? 1 : Timer.melody_00+1;
		}
	}
}

void Alarm_Play (uint8_t i, uint8_t melody){
	//Получаем длительность мелодии
	uint32_t song_duration = rtttl_duration(song[melody], Get_Octave(melody));
	//test4 = song_duration;
	//Получаем количество повторов мелодии вместе с паузой для нужной длительности воспроизведения
	uint32_t repeats = rtttl_get_repeats(S.Alarm[i].duration*(60000-100), 5000, song_duration);
	//Получаем истинное количество повторов мелодии вместе с паузой, умножая количество повторов на 2, т.к. нужны еще и паузы
	
	//!! УБРАНО //!!!!!!!!!!!!!!! ДОБАВЛЕНО УСЛОВИЕ if (Alarm[i].repeats_counter != 0 && Alarm[i].melody_counter == 0)    !!!!!!!!!!!!!!!!!!!!!!!!!!!!!
	Alarm[i].melody_counter = (repeats > 0 ? (repeats - 1) : 0)*2;
	
	//Начало звонка: первая слышимая мелодия — тихо, за 5 с до громкости будильника
	Alarm[i].quiet = 1;
	//Воспроизводим мелодию, если в этот момент другой будильник не воспроизводит мелодию
	if ((i==1 && Alarm[0].state != 3) || (i==0 && Alarm[1].state != 3)) {
		Alarm_Show();
		//Состояние будильника - мелодия
		Alarm[i].state = 3;
		Alarm_Melody_Play(i, melody);
	} else {
		//Состояние будильника - ожидание своей очереди
		Alarm[i].state = 2;
		//Возводим фейковый счетчик для фонового воспроизведения мелодии (симуляция таймера для rtttl) с добавлением погрешности в 2%
		Alarm[i].fake_play_counter = song_duration*takts4mc;// + (song_duration*takts4mc/50);
		//test1 = S.Alarm[i].fake_play_counter;
	}
	Alarm[i].melody_duration = song_duration;		//Длительность мелодии в мс
}

void Reset_Alarm(uint8_t Alarm_Number) {
	Alarm[Alarm_Number].state = 0;							//Сброс состояния будильника
	Alarm[Alarm_Number].melody_counter = 0;     //счетчик повторов мелодий 0
	Alarm[Alarm_Number].repeats_counter = 0;    //счетчик повторов будильника 0
	Alarm[Alarm_Number].fake_play_counter = 0;  //фоновый счетчик будильника
	Alarm[Alarm_Number].quiet = 0;
}

//Звонок будильника i закончился или его выключили: повторы отменяются, в режиме «новая
//мелодия каждый день» на завтра берётся следующая, DS3231 снова будит раз в сутки.
//Раньше это было написано в четырёх местах, и при откладывании последнего звонка смена
//мелодии терялась
void Alarm_Finish(uint8_t i){
	uint8_t melody = Alarm_Melody(i);
	Reset_Alarm(i);
	DS3231_Set_Melody(i, S.Alarm[i].melody == 0 ? (melody + 1 > SONG_LAST ? 1 : melody + 1) : melody);
	DS3231_Alarm_Every_Time(i, DS3231_A_I[i]);
}

//Отложить звонок будильника i (короткое нажатие). Следующий звонок — не раньше чем через
//интервал I = S.Alarm[i].interval минут: на (I + 1)-й смене минуты после нажатия, то есть через
//I..I+1 минут (при интервале 0 — на следующей минуте). Дальше повторы идут как обычно, и их
//число не меняется. Возвращает true, если это был последний звонок: тогда будильник отработал
//(Alarm_Finish).
//
//Счётчик repeats_counter уменьшается раз в минуту, звонок начинается, когда он кратен
//P = длительность + интервал, и длится «длительность» минут. Поэтому начало текущего звонка —
//ближайшее сверху кратное P, а следующий начнётся через I + 1 смен минуты, если счётчик станет
//«начало - P + I + 1». Раньше из счётчика вычиталась оставшаяся длина звонка по числу
//недоигранных мелодий, без текущей и с округлением вниз до минут: следующий звонок приходил
//на 1–2 минуты позже интервала
bool Alarm_Snooze(uint8_t i){
	uint16_t P = S.Alarm[i].duration + S.Alarm[i].interval;
	uint16_t c = Alarm[i].repeats_counter;

	Alarm[i].melody_counter = 0;
	Alarm[i].fake_play_counter = 0;
	if (c == 0) {
		Alarm_Finish(i);
		return true;
	}
	Alarm[i].state = 1;
	uint16_t start = (c + P - 1) / P * P;
	uint16_t next = start - P + S.Alarm[i].interval + 1;		//Не больше c: c > start - длительность
	if (next < c) Alarm[i].repeats_counter = next;
	return false;
}

//Будильник зазвучал: показываем время. Если шёл таймер, он остаётся на экране и продолжает
//отсчёт: раньше будильник переключал на время, отсчёт таймера (он идёт только на его экране)
//замирал и терялся. Если шла настройка, несохранённые изменения отменяются, как при выходе
//без сохранения: раньше они оставались в силе до следующего чтения настроек из флеша
static void Alarm_Show(void){
	A.any_action_counter = 0;
	if (D.menu == TIMER && D.state == BROWSING) return;
	if (D.state == SETTINGS) {
		FLASH_ReadSettings();
		delay_hue_user = RAINBOW_PERIOD(S.rainbow_period);
	}
	D.menu = TIME;
	D.state = BROWSING;
}

//Мелодия звонка. Первая слышимая мелодия звонка — с нарастанием громкости (в том числе
//когда будильник шёл в фоне и зазвучал, только когда другой замолчал), остальные — сразу
static void Alarm_Melody_Play(uint8_t i, uint8_t melody){
	if (Alarm[i].quiet) Play_Music_Ramp(melody, S.Alarm[i].volume, Get_Octave(melody));
	else Play_Music(PLAY_MELODY, melody, S.Alarm[i].volume, Get_Octave(melody));
	Alarm[i].quiet = 0;
}

void DS3231_Set_Melody(uint8_t alarm_number, uint8_t melody_number){
	if (alarm_number == 0 || alarm_number == 1){
		DS3231_Get_Data();		//get fresh data
		if (melody_number < 100 && melody_number != 0){
			DS3231_Write_Byte((alarm_number == 0 ? DS3231_A1_DATE : DS3231_A2_DATE), (melody_number | (alarm_number == 0 ? DS3231_FLAG_A1M4 : DS3231_FLAG_A2M4)));
		}
	}
}

uint8_t DS3231_Get_Melody(uint8_t alarm_number){
	if (alarm_number == 0 || alarm_number == 1){
		
		DS3231_Get_Data();		//get fresh data
		
		uint8_t melody = (DS3231.A[alarm_number].date);
		
		//Если получили невалидную мелодию - установили первую
		if (melody > SONG_LAST || melody == 0) {
			melody = 1;
			DS3231_Set_Melody(alarm_number, melody);
		}
		return melody;
	} else return 1;
}

void DotState(bool *d){
	//0 - нижняя разд. точка, 1 - верхняя разд. точка, 2-9 - точки в лампах
	//0 - точка погашена, 1 - точка зажжена, любое другое значение - состояние точки не меняется
	for(uint8_t i = 0; i < 10; i++){
		if(i%2 == 0) D.Lamp[i/2].Dot1_State = d[i];	//Зажечь / погасить точку
		else D.Lamp[i/2].Dot2_State = d[i];					//Зажечь / погасить точку
	}
}

//Разделительные точки по эффекту S.effect_dots: 0 — не горят, 1 — секунду горят, секунду нет,
//2 — мигают раз в секунду, 3 — горят. В 12-часовом формате горит одна точка: AM — нижняя,
//PM — верхняя
static void Separator_Dots(bool *d, uint8_t seconds){
	if ((S.effect_dots==1 && seconds%2==0) || (S.effect_dots==2 && DS3231.mseconds<500) || S.effect_dots>=3) {
		//Если формат времени 24 часовой
		if (DS3231_FLAG_1224 & ~DS3231._hours) d[0]=d[1] = 1;
		//Если формат времени 12 часовой
		else {
			if (DS3231._hours & DS3231_FLAG_AMPM) d[1] = 1;//PM - верхняя точка
			else d[0] = 1; //AM - нижняя точка
		}
	}
}

void Set_Dots(void){
	
	//Номер будильника по умолчанию 0
	uint8_t Alarm_Number = 0;
	
	//состояние точек по умолчанию - отключены
	bool d[10] = {0};
	//Разделительные точки на момент начала «подвисания» (эффект шума, D.noise_freeze)
	static bool frozen_d0, frozen_d1;

	//Секунды в десятичном виде
	uint8_t seconds = BCD_to_Dec(DS3231.seconds);
	
	for (uint8_t i = 0; i < 2; i++){
		
		uint8_t state = Alarm[i].state;
		if (DS3231_A_I[i] == 1){
			if ((state==0 && (DS3231.control & (i==0 ? DS3231_FLAG_A1IE : DS3231_FLAG_A2IE))) || \
			(state==1 && seconds%2==0) || (state==2 && (D.counter_1s/takts4mc)%125<30) || \
			(state==3 && (D.counter_1s/takts4mc)%250>125)) d[i==0 ? 2 : 9] = 1;
		}
	}

	switch (D.menu){
		case TIME:
			if(D.state==BROWSING){
				//Скрытый эффект «бегущих секунд»: точки в лампах за минуту заполняются слева направо,
				//по одной каждые ~7,5 с. Включается и выключается, если при подаче питания зажать обе
				//кнопки. Работает, только когда оба будильника выключены: крайние точки (1-й и 4-й
				//ламп) иначе показывают состояние будильников.
				if(DS3231_A_I[0] == 0 && DS3231_A_I[1] == 0 && S.effect_seconds && (~DS3231.control & DS3231_FLAG_A1IE) &&
					(~DS3231.control & DS3231_FLAG_A2IE) && Alarm[0].state==0 && Alarm[1].state==0) {

					if(seconds < 7) d[2] = 1;
					else if(seconds < 15) d[2]=d[3] = 1;
					else if(seconds < 22) d[2]=d[3]=d[4] = 1;
					else if(seconds < 30) d[2]=d[3]=d[4]=d[5] = 1;
					else if(seconds < 37) d[2]=d[3]=d[4]=d[5]=d[6] = 1;
					else if(seconds < 45) d[2]=d[3]=d[4]=d[5]=d[6]=d[7] = 1;	//Было 48 — опечатка, шаг 7,5 с
					else if(seconds < 52) d[2]=d[3]=d[4]=d[5]=d[6]=d[7]=d[8] = 1;
					else d[2]=d[3]=d[4]=d[5]=d[6]=d[7]=d[8]=d[9] = 1;
				}

				//Эффекты разделительных точек
				Separator_Dots(d, seconds);

				//Эффект шума «подвисание»: пока он идёт, разделительные точки не мигают и
				//остаются такими, какими были в его начале (D.noise_freeze пишет прерывание)
				if (D.noise_freeze) {
					d[0] = frozen_d0;
					d[1] = frozen_d1;
				} else {
					frozen_d0 = d[0];
					frozen_d1 = d[1];
				}
			}
			break;

		case A1_TIME:
		Alarm_Number = 1;
		case A0_TIME:
			if(D.state==BROWSING){
				//Если формат времени 24 часовой
				if (DS3231_FLAG_1224 & ~DS3231.A[Alarm_Number]._hours) d[0]=d[1] = 1;	//if alarm is enable light dots
				//Если формат времени 12 часовой
				else {
					if (DS3231.A[Alarm_Number]._hours & DS3231_FLAG_AMPM) d[1] = 1; //PM - верхняя точка
					else d[0] = 1; //AM - нижняя точка	
				}
			}
			break;
			
		case TIMER:
			d[0]=d[1] = 1;
			break;

		//Меню эффекта точек: разделительные точки ведут себя так, как выбрано, — и при
		//просмотре меню, и пока значение меняется (S.effect_dots меняется сразу)
		case SETS4:
			Separator_Dots(d, seconds);
			break;
		
		default: break;
	}
	
	//Устанавливаем состояние точек только после выхода подсветки на режим
	if(hsv_v_increase < 0.3f) d[2]=d[3]=d[4]=d[5]=d[6]=d[7]=d[8]=d[9] = 0;
	
	if (D.state == BROWSING || D.menu == TIMER || D.menu == SETS4) DotState(d);
}

void Show_TIME(void){
	//Если формат времени 24 часовой
	if (DS3231_FLAG_1224 & ~DS3231._hours) {
		//Show time
		BCD_to_Display(DS3231.hours, DS3231.minutes);
	//Если формат времени 12 часовой
	}	else {
		//Show time mask ampm flag
		BCD_to_Display(DS3231.hours & ~(DS3231_FLAG_AMPM | DS3231_FLAG_1224), DS3231.minutes);
	}
}

void Show_TIMER(void){

	static int8_t seconds = -1;
	
	//Если остается более одной минуты или зашли в режим настройки
	if(Timer.minutes > 0 || D.state == SETTINGS){
		
		if(D.state == BROWSING && seconds != DS3231.seconds){
			seconds = DS3231.seconds;
			Timer.minutes = (Timer.seconds-1 < 0 ? (Timer.minutes-1 < 0 ? 0 : Timer.minutes-1) : Timer.minutes);
			Timer.seconds = Timer.seconds-1 < 0 ? 59 : Timer.seconds-1;
		}

		//Если зажата какая-то кнопка - отменяем эффект смены цифр на всех лампах.
		//Сам E_Type (и яркость) выставляет прерывание по маске, см. Effect_Noise_Off()
		if(HAL_GPIO_ReadPin(GPIOA, Button_1_Pin) == GPIO_PIN_RESET || HAL_GPIO_ReadPin(GPIOA, Button_2_Pin) == GPIO_PIN_RESET)
			D.effect_off_mask = (1u << 1) | (1u << 2) | (1u << 3) | (1u << 4);
		else
			D.effect_off_mask = 0;

		D.Lamp[1].Num = Timer.minutes/10;
		D.Lamp[2].Num = Timer.minutes%10;
		D.Lamp[3].Num = Timer.seconds/10;
		D.Lamp[4].Num = Timer.seconds%10;
		
	//Если остается менее одной минуты
	} else {
		if(D.state == BROWSING && seconds != DS3231.seconds && Timer.seconds != 0){
			seconds = DS3231.seconds;
			Timer.seconds = Timer.seconds-1 < 0 ? 0 : Timer.seconds-1;
		}
		
		//Выводим мс без эффекта на первые две лампы
		if(seconds != -2 && D.state == BROWSING && seconds == DS3231.seconds){
			D.effect_off_mask = (1u << 1) | (1u << 2);		//Лампы 1 и 2 без эффекта
			D.Lamp[1].Num = DS3231.mseconds/100;
			D.Lamp[2].Num = (DS3231.mseconds/10)%10;
		//Выводим 00 + возвращаем эффект
		} else {
			D.effect_off_mask = 0;

			D.Lamp[1].Num = 0;
			D.Lamp[2].Num = 0;
		}

		D.Lamp[3].Num = Timer.seconds/10;
		D.Lamp[4].Num = Timer.seconds%10;

		//Если время обратного отсчёта вышло, и последняя секунда истекла
		if(Timer.seconds == 0 && seconds != DS3231.seconds && seconds != -2) {

			seconds = -2;
			
			//Получаем номер мелодии
			uint8_t melody_timer = (S.Timer.melody == 0 ? Timer.melody_00 : S.Timer.melody);
			
			//Получаем длительность мелодии
			//(раньше здесь мелодия ещё и раскладывалась в буфер, но Play_Music() ниже всё равно делала это заново)
			uint32_t timer_duration = rtttl_duration(song[melody_timer], Get_Octave(melody_timer));
			
			//Получаем количество повторов мелодии вместе с паузой для нужной длительности воспроизведения
			uint16_t timer_repeats = rtttl_get_repeats(70000, 135, timer_duration);
			
			//Получаем истинное количество повторов мелодии вместе с паузой, умножая количество повторов на 2, т.к. нужны еще и паузы
			Timer.melody_counter = (timer_repeats > 0 ? (timer_repeats-1) : 0)*2;
			
			//Воспроизводим мелодию: тихо, за 5 с — до полной громкости
			Play_Music_Ramp(melody_timer, VOLUME_MAX, Get_Octave(melody_timer));

			D.state = SETTINGS;
		}
	}
}

void Show_Alarm_Time(uint8_t a_number){
	
	uint8_t Alarm_Number = (a_number == A0_TIME ? 0 : 1);
	
	//Если формат времени 24 часовой
	if (DS3231_FLAG_1224 & ~DS3231.A[Alarm_Number]._hours) {
		//Show time
		BCD_to_Display(DS3231.A[Alarm_Number].hours, DS3231.A[Alarm_Number].minutes);
	//Если формат времени 12 часовой
	}	else {
		//Show time mask ampm flag
		BCD_to_Display(DS3231.A[Alarm_Number].hours & ~(DS3231_FLAG_AMPM | DS3231_FLAG_1224), DS3231.A[Alarm_Number].minutes);
	}
}
void Show_Year(void){
	D.Lamp[4].Num = DS3231.year & 0x0F;
	D.Lamp[3].Num = DS3231.year >> 4;
	//Show century
	D.Lamp[2].Num = S.centuary % 10;
	D.Lamp[1].Num = S.centuary / 10;		
}
void Set_Default(void){
	//Время для DS3231: от OpenOCD, если он его передал, иначе время сборки main.c.
	//Метку стираем сразу: следующий программный сброс не должен выставить это время снова.
	uint32_t date = BUILD_DATE_BCD, time = BUILD_TIME_BCD;
	if (prog_time.magic == PROG_TIME_MAGIC && prog_time.check == (PROG_TIME_MAGIC ^ prog_time.date ^ prog_time.time)) {
		date = prog_time.date;
		time = prog_time.time;
	}
	prog_time.magic = 0;

	//Set Time, Date, Year if it's Software reset.
	if (reset_flags & RCC_CSR_SFTRSTF)	{	//Флаги прочитаны и очищены в начале main()

		DS3231_Set_Time(date, time);

		//Время будильников по умолчанию (раньше оставалось 00:00). Формат 24 часа, как и у
		//времени; биты A1M1..A1M3 и A2M2, A2M3 = 0 — срабатывание по часам и минутам.
		//Регистры даты будильников не трогаем: в них номер мелодии (DS3231_Set_Melody ниже).
		DS3231_Write_Byte(DS3231_A1_SECONDS, 0x00);
		DS3231_Write_Byte(DS3231_A1_MINUTES, Dec_to_BCD(A0_DEFAULT_MINUTES));
		DS3231_Write_Byte(DS3231_A1_HOURS, Dec_to_BCD(A0_DEFAULT_HOURS));
		DS3231_Write_Byte(DS3231_A2_MINUTES, Dec_to_BCD(A1_DEFAULT_MINUTES));
		DS3231_Write_Byte(DS3231_A2_HOURS, Dec_to_BCD(A1_DEFAULT_HOURS));

		//Будильники после прошивки выключены: раньше включённый будильник оставался включённым
		//и со временем по умолчанию мог неожиданно зазвонить. Сбрасываем разрешения A1IE/A2IE
		//в регистре управления (по ним DS3231_Init() решит, что будильники выключены) и флаги
		//срабатывания A1F/A2F. Регистр управления читаем заново, чтобы не задеть другие биты
		DS3231_Get_Data();
		DS3231_Write_Byte(DS3231_CONTROL, DS3231.control & ~(DS3231_FLAG_A1IE | DS3231_FLAG_A2IE));
		DS3231_Write_Byte(DS3231_CONTROL_STAT, DS3231.control_status & ~(DS3231_FLAG_A1F | DS3231_FLAG_A2F));

		S.centuary = BCD_to_Dec(date >> 24);	//Век: DS3231 хранит только две цифры года
		S.time_format = 0;						//24 format by default
		S.effect_dots = 1;//////1						//DotState are flashing 1Hz
		S.volume_menu = 2;    				//По умолчанию громкость меню 2
		S.noise = 0;		   						//По умолчанию шум отключен
		S.rainbow_period = 4;					//Average rainbow period (0 - static color)
		S.effect_change = E_OVERLAY;		//Effect by default
		
		S.leds_hue = 200;							//По умолчанию цвет 200	
		S.leds_max = 8;								//По умолчанию яркость максимальная
		S.leds_min = 4;////////4								//По умолчанию яркость минимальная
		S.brg_max = 9;								//По умолчанию яркость ламп максимальная
		S.brg_min = 9;/////////9								//По умолчанию яркость ламп минимальная
		
		S.effect_seconds = 0;
		S.ADC_max = ADC_MAX;
		S.ADC_min = ADC_MIN;	
			
		S.Timer.minutes = 15;    			//По умолчанию таймер на 15 минут 0 секунд
		S.Timer.seconds = 0;    			//По умолчанию таймер на 15 минут 0 секунд
		S.Timer.melody = TIMER_DEFAULT_MELODY;	//По умолчанию «Миссия невыполнима»

		DS3231_Get_Data();

		for(uint8_t i=0; i<2; i++) {
			
			DS3231_Set_Melody(i, ((DS3231.seconds*(2+i)) % (SONG_LAST-1) + 2));  //Устанавливаем рандомную мелодию 2..SONG_LAST (исключая первую)
			
			S.Alarm[i].melody = 0;      //По умолчанию режим новой мелодии
			S.Alarm[i].volume = 9;      //По умолчанию громкость будильника 9
			S.Alarm[i].duration = 3;    //По умолчанию длительность мелодии 5 минут
			S.Alarm[i].repeats = 2;    //По умолчанию количество повторов будильника 10
			S.Alarm[i].interval = 5;    //По умолчанию задержка перед повторами будильника 1 минута
		}
		
		//Устанавливаем заводские октавы
		Set_Default_Octave();
		
		FLASH_WriteSettings();		//Write fresh settings to FLASH	
		HAL_Delay(5);
		Play_Music(PLAY_SYSTEM, SONG_FIRST_START, VOLUME_MAX, SYS_OCTAVE);	//Было 1 — почти не слышно
	//Если это включение не после Reset - запускаем проверку
	}
}

//Проверка настроек из флеша: только сравнения, без DS3231 и без пауз, поэтому выполняется
//ещё до включения ламп. Неверные значения заменяются заводскими. Возвращает true, если
//что-то пришлось исправить — тогда Check_All_Data() сохранит настройки и подаст сигнал.
bool Check_Settings(void){
//================================================		ПРОВЕРКА ВСЕХ ПАРАМЕТРОВ	================================================//
	//get fresh data
	FLASH_ReadSettings();
	bool mistake_flag = 0;

	if(S.centuary > 99 || S.centuary < 20) {		//Годы 2000..9999
		S.centuary = 20;
		mistake_flag = 1;
	}
	if(S.time_format > 1) {
		S.time_format = 0;
		mistake_flag = 1;
	}
	if(S.effect_dots > 3) {
		S.effect_dots = 1;
		mistake_flag = 1;
	}
	if(S.effect_seconds > 1) {
		S.effect_seconds = 0;
		mistake_flag = 1;
	}
	if(S.rainbow_period > 9) {
		S.rainbow_period = 4;
		mistake_flag = 1;
	}
	if(S.effect_change > E_SMOOTH) {
		S.effect_change = E_OVERLAY;
		mistake_flag = 1;
	}
	if(S.noise > 9) {
		S.noise = 0;
		mistake_flag = 1;
	}
	if(S.volume_menu > 9) {
		S.volume_menu = 2;
		mistake_flag = 1;
	}
	if(S.leds_hue > 360) {
		S.leds_hue = 200;
		mistake_flag = 1;
	}	
	if(S.leds_max > 9) {
		S.leds_max = 8;
		mistake_flag = 1;
	}
	if(S.leds_min > 9 || S.leds_min > S.leds_max) {
		S.leds_min = 4;
		mistake_flag = 1;
	}
	if(S.brg_max > 9) {
		S.brg_max = 9;
		mistake_flag = 1;
	}
	if(S.brg_min > 9 || S.brg_min > S.brg_max) {
		S.brg_min = 9;
		mistake_flag = 1;
	}
	if(S.ADC_max > 24000) {
		S.ADC_max = ADC_MAX;
		mistake_flag = 1;
	}
	if(S.ADC_min > 24000) {
		S.ADC_min = ADC_MIN;
		mistake_flag = 1;
	}
	if(S.Timer.minutes > 99) {
		S.Timer.minutes = 15;
		mistake_flag = 1;
	}
	if(S.Timer.seconds > 59) {
		S.Timer.seconds = 0;
		mistake_flag = 1;
	}
	if(S.Timer.melody > SONG_LAST) {
		S.Timer.melody = TIMER_DEFAULT_MELODY;	//Миссия невыполнима
		mistake_flag = 1;
	}

	for(uint8_t i=0; i<2; i++) {
		if(S.Alarm[i].melody > SONG_LAST){
			S.Alarm[i].melody = 0;
			mistake_flag = 1;
		}
		if(S.Alarm[i].volume > 9 || S.Alarm[i].volume == 0){
			S.Alarm[i].volume = 9;
			mistake_flag = 1;
		}
		if(S.Alarm[i].duration > 20 || S.Alarm[i].duration == 0){
			S.Alarm[i].duration = 3;
			mistake_flag = 1;
		}
		if(S.Alarm[i].repeats > 30){
			S.Alarm[i].repeats = 2;
			mistake_flag = 1;
		}
		if(S.Alarm[i].interval > 60){
			S.Alarm[i].interval = 5;
			mistake_flag = 1;
		}
	}
	return mistake_flag;
}

//Вторая часть проверки при старте — уже при горящих лампах: калибровка датчика света
//кнопками, будильники в DS3231 (медленно: после каждой записи пауза 5 мс), сохранение
//исправленных настроек и формат времени. mistake_flag — результат Check_Settings().
void Check_All_Data(bool mistake_flag){
	Timer.melody_counter = TIMER_STOP;

	Timer.melody_00 = (S.Timer.melody == 0 ? TIMER_DEFAULT_MELODY : S.Timer.melody);

	//Отфильтрованное значение освещенности уже подготовил Light_Init() — раньше здесь
	//было 50 замеров через HAL_Delay(2), около 125 мс

	//Если при включении зажаты обе кнопки - включаем эффект секунд
	if (HAL_GPIO_ReadPin(GPIOA, Button_1_Pin) == GPIO_PIN_RESET && HAL_GPIO_ReadPin(GPIOA, Button_2_Pin) == GPIO_PIN_RESET){
		//Разрешаем эффект бегущих секунд
		if (S.effect_seconds) S.effect_seconds = 0;
		//Запрещаем эффект бегущих секунд
		else S.effect_seconds = 1;
		
		mistake_flag = 1;
	} else {
		//Если при включении зажата кнопка (+) (правая) - устанавливаем максимальный предел освещености
		if (HAL_GPIO_ReadPin(GPIOA, Button_2_Pin) == GPIO_PIN_RESET){
			//устанавливаем максимальный предел освещености
			S.ADC_max = (uint16_t)adc_value;
			
			mistake_flag = 1;
		//Если при включении зажата кнопка (-) (левая) - устанавливаем минимальный предел освещености
		}	else 	if (HAL_GPIO_ReadPin(GPIOA, Button_1_Pin) == GPIO_PIN_RESET){
			//устанавливаем минимальный предел освещености
			S.ADC_min = (uint16_t)adc_value;
			
			mistake_flag = 1;
		}
	}
	
	for(uint8_t i=0; i<2; i++) {
		//Устанавливаем срабатывание будильника по времени.
		DS3231_Alarm_Every_Time(i, DS3231_A_I[i]);

		//(Проверка S.Alarm[i] перенесена в Check_Settings())

		//Проверяем истинность значения мелодии
		DS3231_Get_Melody(i);	
		Reset_Alarm(i);
		
		Alarm[i].pause_duration = rtttl_duration(pause_sys[0], 0);
	}
	
	if(mistake_flag){
		
		//Устанавливаем заводские октавы
		Set_Default_Octave();
		
		//В случае обнаружения сбоя в памяти - играем страшную музыку
		HAL_Delay(2);
		FLASH_WriteSettings();		//Write fresh settings to FLASH
		HAL_Delay(2);
		Play_Music(PLAY_SYSTEM, SONG_ERROR, S.volume_menu, SYS_OCTAVE);
	}
	
	//Проверяем формат времени
	//Должен быть 24 часовой
	if(S.time_format == 0) Set_Time_Format(0,0,0);
	//Должен быть 12 часовой
	else Set_Time_Format(1,1,1);
}

void Set_Time_Format(bool hours_format, bool a1_hours_format, bool a2_hours_format){
	//get fresh data
	DS3231_Get_Data();
	
	//ВРЕМЯ 24 ---> 12
	if ((DS3231_FLAG_1224 & ~DS3231._hours) && hours_format){
		if(BCD_to_Dec(DS3231.hours) > 11){
			//12 ..... 23
			if (BCD_to_Dec(DS3231.hours) != 12) DS3231.hours = Dec_to_BCD(BCD_to_Dec(DS3231.hours) - 12);
			//12 --> 12PM; 13 --> 01PM ..... 23 --> 11PM
			DS3231_Write_Byte(DS3231_HOURS, DS3231.hours | DS3231_FLAG_1224 | DS3231_FLAG_AMPM);
		} else {
			//00 ..... 11
			if (BCD_to_Dec(DS3231.hours) == 0) DS3231.hours = 0x12;	//00 --> 12AM
			//00 --> 12AM; 01 --> 01AM ..... 11 --> 11PM
			DS3231_Write_Byte(DS3231_HOURS, (DS3231.hours | DS3231_FLAG_1224) & ~DS3231_FLAG_AMPM);
		}
	}
	//ВРЕМЯ 12 ---> 24
	else if ((DS3231._hours & DS3231_FLAG_1224) && !hours_format){
		if((BCD_to_Dec(DS3231.hours & ~DS3231_FLAG_AMPM) <= 12) &&
				(BCD_to_Dec(DS3231.hours & ~DS3231_FLAG_AMPM) >= 1)) {
			//01PM ..... 12PM --> 24h
			if(DS3231._hours & DS3231_FLAG_AMPM) {
				if (BCD_to_Dec(DS3231.hours & ~DS3231_FLAG_AMPM) != 12)
					DS3231.hours = Dec_to_BCD(BCD_to_Dec(DS3231.hours & ~DS3231_FLAG_AMPM) + 12);
				//12PM ---> 12; 01PM --> 13 ..... 11PM --> 23
				DS3231_Write_Byte(DS3231_HOURS, DS3231.hours & ~(DS3231_FLAG_1224 | DS3231_FLAG_AMPM));
			} else {
				//12AM ..... 11AM --> 24h
				if (BCD_to_Dec(DS3231.hours & ~DS3231_FLAG_AMPM) == 12) DS3231.hours = 0x00;
				//12AM ---> 00; 01AM --> 01 ..... 11AM --> 11
				DS3231_Write_Byte(DS3231_HOURS, DS3231.hours & ~DS3231_FLAG_1224);
			}
			//Если диапазон 12 часового формата не соблюдается - авария - устанавливаем 00:00
		} else DS3231_Write_Byte(DS3231_HOURS, 0x00 & ~DS3231_FLAG_1224);
	}
	

	for (uint8_t i=0;i<2;i++) {
		uint8_t DS3231_A_HOURS = (i==0 ? DS3231_A1_HOURS : DS3231_A2_HOURS);
		uint8_t a_hours_format = (i==0 ? a1_hours_format : a2_hours_format);
		
		//БУДИЛЬНИКИ  24 ---> 12
		if ((DS3231_FLAG_1224 & ~DS3231.A[i]._hours) && a_hours_format){
			if(BCD_to_Dec(DS3231.A[i].hours) > 11){
				//12 ..... 23
				if (BCD_to_Dec(DS3231.A[i].hours) != 12) DS3231.A[i].hours = Dec_to_BCD(BCD_to_Dec(DS3231.A[i].hours) - 12);
				//12 --> 12PM; 13 --> 01PM ..... 23 --> 11PM
				DS3231_Write_Byte(DS3231_A_HOURS, DS3231.A[i].hours | DS3231_FLAG_1224 | DS3231_FLAG_AMPM);
			} else {
				//00 ..... 11
				if (BCD_to_Dec(DS3231.A[i].hours) == 0) DS3231.A[i].hours = 0x12;	//00 --> 12AM
				//00 --> 12AM; 01 --> 01AM ..... 11 --> 11PM
				DS3231_Write_Byte(DS3231_A_HOURS, (DS3231.A[i].hours | DS3231_FLAG_1224) & ~DS3231_FLAG_AMPM);
			}
		}
		//БУДИЛЬНИКИ 12 ---> 24
		else if ((DS3231.A[i]._hours & DS3231_FLAG_1224) && !a_hours_format){
			if((BCD_to_Dec(DS3231.A[i].hours & ~DS3231_FLAG_AMPM) <= 12) && 
					(BCD_to_Dec(DS3231.A[i].hours & ~DS3231_FLAG_AMPM) >= 1)) {
				//01PM ..... 12PM --> 24h
				if(DS3231.A[i]._hours & DS3231_FLAG_AMPM) {
					if (BCD_to_Dec(DS3231.A[i].hours & ~DS3231_FLAG_AMPM) != 12) 
						DS3231.A[i].hours = Dec_to_BCD(BCD_to_Dec(DS3231.A[i].hours & ~DS3231_FLAG_AMPM) + 12);
					//12PM ---> 12; 01PM --> 13 ..... 11PM --> 23
					DS3231_Write_Byte(DS3231_A_HOURS, DS3231.A[i].hours & ~(DS3231_FLAG_1224 | DS3231_FLAG_AMPM));
				} else {
					//12AM ..... 11AM --> 24h
					if (BCD_to_Dec(DS3231.A[i].hours & ~DS3231_FLAG_AMPM) == 12) DS3231.A[i].hours = 0x00;
					//12AM ---> 00; 01AM --> 01 ..... 11AM --> 11
					DS3231_Write_Byte(DS3231_A_HOURS, DS3231.A[i].hours & ~DS3231_FLAG_1224);
				}
				//Если диапазон 12 часового формата не соблюдается - авария - устанавливаем 00:00
			} else DS3231_Write_Byte(DS3231_A_HOURS, 0x00 & ~DS3231_FLAG_1224);
		}	//else ERROR;
	}
}

void Set_Alarm(uint8_t Alarm_Number){
	
	//Проверяем, разрешен ли будильник
	uint8_t state = (((DS3231.control & (Alarm_Number==0 ? DS3231_FLAG_A1IE : DS3231_FLAG_A2IE)) && DS3231_A_I[Alarm_Number] == 1) ? 1 : 0);
	
	uint8_t DS3231_A_MINUTES = (Alarm_Number==0 ? DS3231_A1_MINUTES : DS3231_A2_MINUTES);
	uint8_t DS3231_A_HOURS = (Alarm_Number==0 ? DS3231_A1_HOURS : DS3231_A2_HOURS);
	
	if (Alarm_Number == 0) DS3231_Write_Byte(DS3231_A1_SECONDS, 0x00); 	//обнуляем секунды для 1 будильника
	
	DS3231_Write_Byte(DS3231_A_MINUTES,(D.Lamp[3].Num<<4 | D.Lamp[4].Num));
	//если 24 часовой формат 
	if (~DS3231.A[Alarm_Number]._hours & DS3231_FLAG_1224)
		DS3231_Write_Byte(DS3231_A_HOURS,(D.Lamp[1].Num<<4 | D.Lamp[2].Num) & ~DS3231_FLAG_1224);
	//если 12 часовой формат 
	else {
		//PM горит верхняя точка
		if(D.Lamp[0].Dot2_State != 0 && D.Lamp[0].Dot1_State == 0)
			DS3231_Write_Byte(DS3231_A_HOURS,D.Lamp[1].Num<<4 | D.Lamp[2].Num | DS3231_FLAG_1224 | DS3231_FLAG_AMPM);
		//AM горит нижняя точка
		else if(D.Lamp[0].Dot2_State == 0 && D.Lamp[0].Dot1_State != 0)
			DS3231_Write_Byte(DS3231_A_HOURS,(D.Lamp[1].Num<<4 | D.Lamp[2].Num | DS3231_FLAG_1224) & ~DS3231_FLAG_AMPM);
	}
	//Активируем будильник
	DS3231_Alarm_Every_Time(Alarm_Number, state);
}

void Set_Time(void){
	DS3231_Write_Byte(DS3231_SECONDS, 0x00); 	
	DS3231_Write_Byte(DS3231_MINUTES,D.Lamp[3].Num<<4 | D.Lamp[4].Num);
	//если 24 часовой формат 
	if (~DS3231._hours & DS3231_FLAG_1224)
		DS3231_Write_Byte(DS3231_HOURS,(D.Lamp[1].Num<<4 | D.Lamp[2].Num) & ~DS3231_FLAG_1224);
	//если 12 часовой формат 
	else {
		//PM горит верхняя точка
		if(D.Lamp[0].Dot2_State != 0 && D.Lamp[0].Dot1_State == 0)
			DS3231_Write_Byte(DS3231_HOURS,D.Lamp[1].Num<<4 | D.Lamp[2].Num | DS3231_FLAG_1224 | DS3231_FLAG_AMPM);
		//AM горит нижняя точка
		else if(D.Lamp[0].Dot2_State == 0 && D.Lamp[0].Dot1_State != 0)
			DS3231_Write_Byte(DS3231_HOURS,(D.Lamp[1].Num<<4 | D.Lamp[2].Num | DS3231_FLAG_1224) & ~DS3231_FLAG_AMPM);
		//Обе точки в одном состоянии: AM/PM не понятен, сохраняем прежний из DS3231.
		//Раньше в этом случае часы не записывались вовсе, и изменение часов терялось.
		else
			DS3231_Write_Byte(DS3231_HOURS,((D.Lamp[1].Num<<4 | D.Lamp[2].Num | DS3231_FLAG_1224) & ~DS3231_FLAG_AMPM) | (DS3231._hours & DS3231_FLAG_AMPM));
	}
	//Время выставлено — если оно сбивалось (флаг OSF), мигание прекращается
	DS3231_Clear_OSF();
}

void Set_Date(void){
	//День и месяц одной записью (бит века сохраняется внутри DS3231_Write_Date)
	DS3231_Write_Date(D.Lamp[1].Num<<4 | D.Lamp[2].Num, D.Lamp[3].Num<<4 | D.Lamp[4].Num);
}

void Set_Year(void){
	//Rewrite century to setting structure
	S.centuary = (D.Lamp[1].Num*10 + D.Lamp[2].Num);
	//HV(0);
	FLASH_WriteSettings();
	HAL_Delay(2);
	FLASH_ReadSettings();    //Read fresh data from FLASH
	//HV(1);
	DS3231_Write_Byte(DS3231_YEAR, (D.Lamp[3].Num<<4) | D.Lamp[4].Num);	//Write year
	//reset centuary flag
	DS3231_Write_Byte(DS3231_MONTH, DS3231._month & ~DS3231_FLAG_CENTURY);
	//Если сейчас 29 февраля, а новый год не високосный — такой даты нет, переносим на 28-е
	uint16_t year = D.Lamp[1].Num*1000 + D.Lamp[2].Num*100 + D.Lamp[3].Num*10 + D.Lamp[4].Num;
	if (DS3231.month == 0x02 && DS3231.date == 0x29 && !Is_Leap_Year(year))
		DS3231_Write_Byte(DS3231_DATE, 0x28);
}

void Set_LEDs(void){
	//Цвет считает hsv_to_rgb() в целых числах (раньше — hsv2rgb() на double), константы
	//яркости с суффиксом f: без него сравнение float с 0.1 шло через double
	uint8_t r, g, b;

	//Если находимся в режиме настройки параметров
	if ((D.menu >= SETS1 && D.menu <= SETS9)	||
			(D.menu >= A0_MELODY && D.menu <= A0_INTERVAL)	||
			(D.menu >= A1_MELODY && D.menu <= A1_INTERVAL))
	{
		uint16_t color = (D.menu >= SETS1 && D.menu <= SETS9) ? (uint16_t)D.h_all :
		((D.menu >= A0_MELODY && D.menu <= A0_INTERVAL) ? COLOR_A0 : COLOR_A1);

		//Яркость первой и четвёртой ламп (в меню не меньше 0.1)
		float v_main = (D.v_all < 0.1f ? ((D.menu > SETS9 || (D.state == SETTINGS && D.menu == SETS7)) ? 0.1f : D.v_all) : D.v_all);			//ЯРКОСТЬ!!!

		//Устанавливаем цвет подсветки первой лампы
		hsv_to_rgb(color, v_main, &r, &g, &b);
		setLEDcolor(0, r, g, b);

		//Гасим подсветку второй лампы
		setLEDcolor(1, 0, 0, 0);

		//Уточняем,  в каких случаях нужна подсветка 3 лампы
		float value2 = ((D.menu != A0_VOLUME && D.menu >= A0_MELODY && D.menu <= A0_INTERVAL) ||
			(D.menu != A1_VOLUME && D.menu >= A1_MELODY && D.menu <= A1_INTERVAL) ||
			D.menu == SETS1 || D.menu == SETS5 || D.menu == SETS8 || D.menu == SETS9) ? (D.v_all < 0.1f ? (D.menu > SETS9 ? 0.1f : D.v_all) : D.v_all) : 0.0f;

		//Устанавливаем цвет подсветки третьей лампы
		hsv_to_rgb(color, (D.menu==SETS8) ? D.LEDS_min : value2, &r, &g, &b);		//ЯРКОСТЬ!!!
		setLEDcolor(2, r, g, b);

		//Устанавливаем цвет подсветки четвертой лампы
		hsv_to_rgb((D.menu==SETS6) ? (uint16_t)D.h_all : color, (D.menu==SETS8) ? D.LEDS_max : v_main, &r, &g, &b);		//ЯРКОСТЬ!!!
		setLEDcolor(3, r, g, b);

	} else {
		//Устанавливаем цвет и яркость одинаковые для всех ламп
		uint16_t h = (D.menu == A0_TIME) ? COLOR_A0 : ((D.menu == A1_TIME) ? COLOR_A1 : (D.menu == TIMER ? COLOR_TIMER : (uint16_t)D.h_all));
		float v = (D.menu > SETS9 ? (D.v_all < 0.1f ? 0.1f : D.v_all) : D.v_all);	//ЯРКОСТЬ не меньше 0.1!!!
		hsv_to_rgb(h, v, &r, &g, &b);
		setWHOLEcolor(r, g, b);
	}
	//Обновляем светодиоды
	ws2812_update();
}

//Громкость play_volume — 0..9 (0 — тишина), размах пропорционален уровню (см. VOLUME_LEVELS в rtttl.h).
//ramp — начать тихо и за VOLUME_RAMP_MS выйти на громкость (будильник, таймер)
static void Play_Music_Ex(uint8_t play_type, uint8_t play_number, uint8_t play_volume, uint8_t play_octave, bool ramp){
	rtttl_stop();
	//Номер за пределами таблицы прочитал бы память за её концом (так мелодия 99
	//играла щелчок SONG_TAP). Неверный номер мелодии заменяем первой, как в
	//DS3231_Get_Melody(); неверный системный звук просто не играем.
	if (play_type == PLAY_MELODY && play_number > SONG_LAST) play_number = 1;
	if (play_type == PLAY_SYSTEM && play_number >= SONG_SYS_COUNT) return;
	if (play_type == PLAY_PAUSE && play_number >= PAUSE_SYS_COUNT) return;
	if (play_type == PLAY_SYSTEM) dlit = rtttl_load(song_sys[play_number], play_octave);
	else if (play_type == PLAY_MELODY) dlit = rtttl_load(song[play_number], play_octave);
	else if (play_type == PLAY_PAUSE) dlit = rtttl_load(pause_sys[play_number], play_octave);
	rtttl_play_simple(play_type, play_volume, ramp);
}

void Play_Music(uint8_t play_type, uint8_t play_number, uint8_t play_volume, uint8_t play_octave){
	Play_Music_Ex(play_type, play_number, play_volume, play_octave, false);
}

//Начало звонка будильника или таймера: мелодия начинается тихо и за VOLUME_RAMP_MS (5 с)
//выходит на заданную громкость. Повторы мелодии в том же звонке идут сразу на ней
void Play_Music_Ramp(uint8_t play_number, uint8_t play_volume, uint8_t play_octave){
	Play_Music_Ex(PLAY_MELODY, play_number, play_volume, play_octave, true);
}

//Октавы хранятся по 2 бита на мелодию в S.oct[]. Сдвиги беззнаковые (1u): для 16-й мелодии
//в слове сдвиг доходит до 31, а 1 << 31 для знакового int — неопределённое поведение.
uint8_t Get_Octave(uint8_t melody_number){
	uint8_t octave = 0;
	if (melody_number < 32*4)
		octave = ((S.oct[melody_number/16] & (1u << ((melody_number%16)*2))) ? 0x01 : 0x00) | ((S.oct[melody_number/16] & (1u << ((melody_number%16)*2+1))) ? 0x02 : 0x00);
	return octave;
}

void Set_Octave(uint8_t melody_number, uint8_t melody_octave){
	if (melody_number < 16*8){
		if (melody_octave==0) {
			S.oct[melody_number/16] &= ~(1u << ((melody_number%16)*2));
			S.oct[melody_number/16] &= ~(1u << ((melody_number%16)*2+1));
		} else if (melody_octave==1) {
			S.oct[melody_number/16] |= (1u << ((melody_number%16)*2));
			S.oct[melody_number/16] &= ~(1u << ((melody_number%16)*2+1));
		} else if (melody_octave==2) {
			S.oct[melody_number/16] &= ~(1u << ((melody_number%16)*2));
			S.oct[melody_number/16] |= (1u << ((melody_number%16)*2+1));
		} else if (melody_octave==3) {
			S.oct[melody_number/16] |= (1u << ((melody_number%16)*2));
			S.oct[melody_number/16] |= (1u << ((melody_number%16)*2+1));
		}
	}
}
void Set_Default_Octave(void){
//Set default octave as 1
	for(uint8_t i = 0; i<16*8; i++)		Set_Octave(i,1);
	//Set Special octave as 0
//	Set_Octave(10,0);
	Set_Octave(12,0);
	Set_Octave(13,0);
//	Set_Octave(19,0);
	Set_Octave(21,0);
	Set_Octave(22,0);
//	Set_Octave(25,0);
	Set_Octave(26,0);
	Set_Octave(28,0);
	Set_Octave(40,0);
	Set_Octave(41,0);
	Set_Octave(45,0);
	Set_Octave(68,0);
	Set_Octave(80,0);
	Set_Octave(82,0);
	Set_Octave(87,0);
	Set_Octave(93,0);
	Set_Octave(94,0);
	Set_Octave(99,0);
	//Set Special octave as 2
	//	Set_Octave(1,2);
	Set_Octave(9,2);
	Set_Octave(30,2);
	Set_Octave(37,2);
	Set_Octave(48,2);
//	Set_Octave(50,2);
	Set_Octave(51,2);
	Set_Octave(56,2);
	Set_Octave(69,2);
	Set_Octave(80,2);
}

//Яркость ламп (D.brg_all, BRG_min, BRG_max) и подсветки (D.v_all) по освещённости adc_value.
//Вынесено из основного цикла, чтобы посчитать яркость ещё при запуске, до включения ламп.
//Ограничение значения делается на копии: сам adc_value остаётся как есть, по нему
//калибруют датчик кнопками при включении (Check_All_Data).
//
//Освещённость переводится в шкалу 0..1 по логарифму: глаз оценивает свет по отношению,
//а не по разности, и в полутьме важны десятки единиц АЦП, а на свету — сотни. Раньше шкала
//была линейной, и почти весь диапазон яркости приходился на светлую комнату.
//
//Гистерезис: освещённость меняется, только когда сдвинулась больше чем на LIGHT_HYST шкалы.
//Раньше на границе двух уровней шум датчика заставлял лампы и подсветку подрагивать.
//
//Между минимумом и максимумом из настроек яркость идёт равномерно на глаз (гамма 2):
//интерполируется корень из яркости, а результат возводится в квадрат. Края (минимум и
//максимум) остаются прежними, но в темноте шаги мельче. Яркость подсветки к тому же плавно
//догоняет новое значение, без скачков.
#define LIGHT_HYST		0.03f		//Порог гистерезиса, доля шкалы освещённости
#define LEDS_SMOOTH		0.15f		//Доля пути к новой яркости подсветки за вызов (LIGHT_POLL_MS): ~0,3 с

//Логарифм и корень — свои, без libm: logf из libm сообщает об ошибках через errno, а errno
//тянет за собой структуры stdio newlib — около 400 байт ОЗУ ради двух вычислений.
//log2(x) для x >= 1: целая часть — номер старшего бита (инструкция CLZ), дробная —
//log2(1 + m) ≈ m + 0,3466 m (1 - m) на отрезке [0, 1). Погрешность меньше 0,01
static float log2_approx(uint32_t x){
	uint32_t e = 31 - __CLZ(x);
	float m = (float)x / (float)(1UL << e) - 1.0f;
	return (float)e + m + 0.3466f * m * (1.0f - m);
}

//Квадратный корень методом Ньютона. Начальное приближение не меньше корня, поэтому
//итерации сходятся монотонно; 12 итераций хватает для x от 0,001 до 30 (здесь только края
//диапазонов яркости)
static float sqrt_approx(float x){
	if (!(x > 0.0f)) return 0.0f;
	float g = (x > 1.0f) ? x : 1.0f;
	for (uint8_t i = 0; i < 12; i++) g = 0.5f * (g + x / g);
	return g;
}

void Light_Update(void){
	static float light_held = -1.0f;	//Освещённость с гистерезисом; меньше нуля — ещё не считалась
	static float leds_level = -1.0f;	//Яркость подсветки по освещённости, плавно догоняет цель

	//Освещённость по логарифмической шкале
	uint32_t adc_lo = S.ADC_min ? S.ADC_min : 1;
	uint32_t adc_hi = S.ADC_max;
	float l = 0.0f;
	if (adc_hi > adc_lo) {
		uint32_t adc = adc_value;
		if (adc > adc_hi) adc = adc_hi;
		if (adc < adc_lo) adc = adc_lo;
		float log_lo = log2_approx(adc_lo);
		l = (log2_approx(adc) - log_lo) / (log2_approx(adc_hi) - log_lo);
		if (adc >= adc_hi) l = 1.0f;
		if (adc <= adc_lo) l = 0.0f;
	}
	//Гистерезис. Края шкалы (0 и 1) достигаются всегда, иначе в темноте или на ярком
	//свету яркость могла бы застрять в шаге от минимума или максимума
	if (light_held < 0.0f || l > light_held + LIGHT_HYST || l < light_held - LIGHT_HYST ||
	    ((l == 0.0f || l == 1.0f) && l != light_held))
		light_held = l;
	light = light_held;

	//Подсветка. Минимум и максимум — как раньше: 0.99 / (10 - настройка)
	D.LEDS_max = S.leds_max == 0 ? 0.0f : 0.99f/(10-S.leds_max);
	D.LEDS_min = S.leds_min == 0 ? 0.0f : 0.99f/(10-S.leds_min);
	float q_min = sqrt_approx(D.LEDS_min), q_max = sqrt_approx(D.LEDS_max);
	float q = q_min + (q_max - q_min) * light;
	float leds_target = q * q;
	if (leds_level < 0.0f) leds_level = leds_target;
	else leds_level += (leds_target - leds_level) * LEDS_SMOOTH;

	//Плавное включение подсветки после старта (hsv_v_increase растёт до hsv_value_max за 2,7 с) —
	//тоже равномерно на глаз: по квадрату, к той же конечной яркости, что и раньше.
	//v_noise — приглушение подсветки эффектом шума (его задаёт прерывание, 1 — без шума).
	//Раньше шум писал прямо в D.v_all, и эта строка тут же затирала его значение.
	float ramp = hsv_v_increase / hsv_value_max;
	if (ramp > 1.0f) ramp = 1.0f;
	D.v_all = hsv_value_max * ramp * ramp * leds_level * D.v_noise;

	//Лампы. Минимум и максимум в целых числах (раньше (BRG_MAX-BRG_MIN)*(x/10.0 + 0.1) в double):
	//для настроек 0..9 результат тот же
	BRG_max = (BRG_MAX - BRG_MIN)*(S.brg_max + 1)/10 + BRG_MIN;
	BRG_min = (BRG_MAX - BRG_MIN)*(S.brg_min + 1)/10 + BRG_MIN;
	float p_min = sqrt_approx(BRG_min), p_max = sqrt_approx(BRG_max);
	float p = p_min + (p_max - p_min) * light;

	//Общая яркость ламп. Сами лампы по ней выставляет прерывание (Lamps_BRG_Normal) —
	//раньше здесь стоял Chg_BRG_All(), который каждый круг сбивал мигание курсора
	//в настройках и яркость эффекта шума, выставленные прерыванием.
	D.brg_all = (uint8_t)(p * p + 0.5f);
}

//Освещённость при старте: 16 замеров подряд (АЦП работает непрерывно, ~42 мкс на замер,
//всего меньше 1 мс) вместо прежних 50 замеров через 2 мс (~125 мс). Их средним заполняется
//фильтр, поэтому яркость ламп верна уже в первом кадре, без вспышки на полную яркость.
void Light_Init(void){
	uint32_t sum = 0;
	for (uint8_t i = 0; i < 16; i++) {
		HAL_ADC_PollForConversion(&hadc1, 2);
		sum += HAL_ADC_GetValue(&hadc1);
	}
	for (uint8_t i = 0; i < ADC_BUF; i++) adc_value = ADC_filter((uint16_t)(sum / 16));
	Light_Update();
}

uint16_t ADC_filter (uint16_t adc_v) {
	static uint16_t adc[ADC_BUF];
	
	static uint8_t ras = 0;
	//Кольцевой буфер: записываем отсчёт, затем переходим к следующей ячейке.
	//Раньше при переполнении индекс обнулялся без записи, и терялся каждый 51-й отсчёт.
	adc[ras] = (uint16_t)adc_v;
	ras = (ras + 1) % ADC_BUF;
	
	uint32_t adc_full = 0;
	for (uint8_t i=0; i<ADC_BUF; i++) adc_full += adc[i];
	
	return (uint16_t)(adc_full / ADC_BUF);
}

//About FLASH https://www.smartmode.info/stm32/13-stm32-flash
void FLASH_Init(void) {
	__HAL_FLASH_PREFETCH_BUFFER_ENABLE();
	__HAL_FLASH_SET_LATENCY(FLASH_LATENCY_2);
}

void FLASH_ReadSettings(void) {
	//Запоминаем значение последней сохраненной мелодии таймера
//	uint8_t timer_melody_00 = S.timer_melody_00;
	int8_t timer_sec = S.Timer.seconds;
	int8_t timer_min = S.Timer.minutes;
	
	//Read settings
	uint32_t *source_addr = (uint32_t *)MY_FLASH_PAGE_ADDR;
	uint32_t *dest_addr = (void *) & S;
	for (uint16_t i=0; i<SETTINGS_WORDS; i++) {
			*dest_addr = *(__IO uint32_t*)source_addr;
			source_addr++;
			dest_addr++;
	}
	if(timer_sec != 0 || timer_min != 0){
		if(timer_sec != S.Timer.seconds) S.Timer.seconds = timer_sec;
		if(timer_min != S.Timer.minutes) S.Timer.minutes = timer_min;
	}
}

void FLASH_WriteSettings(void) {
	
	uint32_t index;
	uint32_t error;
	FLASH_EraseInitTypeDef erase;

	erase.TypeErase = FLASH_TYPEERASE_PAGES;
	erase.PageAddress = MY_FLASH_PAGE_ADDR;
	erase.NbPages = 1;	//Настройки занимают одну страницу (1 КБ). Вторая, 0x08010000, лежит уже за 64 КБ флеша

	//Пока страница стирается (20–40 мс), процессор не может читать флеш и прерывание TIM4
	//стоит. Лампа, горевшая в этот момент, светила бы всё это время постоянным током —
	//яркая вспышка одной цифры. Поэтому на время записи индикация останавливается и гаснет
	//целиком: короткое затемнение всех ламп заметно гораздо меньше.
	//Состояние прерывания восстанавливаем как было: при запуске (Set_Default) индикация
	//ещё не включена
	uint32_t tim4_enabled = NVIC->ISER[(uint32_t)TIM4_IRQn >> 5] & (1UL << ((uint32_t)TIM4_IRQn & 0x1FUL));
	NVIC_DisableIRQ(TIM4_IRQn);
	__DSB();
	__ISB();
	GPIOA->BRR = Control_anode_1_Pin | Control_anode_2_Pin | Control_anode_3_Pin
	           | Control_anode_4_Pin | Control_anode_5_Pin | Control_anode_6_Pin;	//Аноды цифр и точки
	HV509_Clear();		//Катоды

	HAL_FLASH_Unlock();
	HAL_FLASHEx_Erase(&erase,&error);

	for(index = 0; index < sizeof(S); index += 4)
		HAL_FLASH_Program(FLASH_TYPEPROGRAM_WORD,MY_FLASH_PAGE_ADDR+index,*((int*)((int)&S+index)));

	HAL_FLASH_Lock();

	if (tim4_enabled) NVIC_EnableIRQ(TIM4_IRQn);
}
/*
static void MX_PVD_Init(void) {
	pwr_pvd.PVDLevel = PWR_PVDLEVEL_7;	//PWR_CR_PLS_2V9
	pwr_pvd.Mode = PWR_PVD_MODE_IT_RISING;	//External Interrupt Mode with Rising/Falling edge trigger detection
	HAL_PWR_ConfigPVD(&pwr_pvd);
	
	HAL_PWR_EnablePVD();
}
*/
/**
  * @brief This function handles PVD interrupt through EXTI line 16.
  */
void PVD_IRQHandler(void) {
  /* USER CODE BEGIN PVD_IRQn 0 */
	//HV(0);
  /* USER CODE END PVD_IRQn 0 */
  //HAL_PWR_PVD_IRQHandler();
  /* USER CODE BEGIN PVD_IRQn 1 */

  /* USER CODE END PVD_IRQn 1 */
}


//================================================		СТОРОЖЕВОЙ ТАЙМЕР И АВАРИЙНОЕ ОТКЛЮЧЕНИЕ		================================================//
static volatile uint8_t watchdog_started = 0;

//Запуск сторожевого таймера IWDG. Если основной цикл зависнет и перестанет вызывать
//Watchdog_Refresh(), через ~4 с микроконтроллер перезагрузится. IWDG работает от своего
//генератора LSI и не зависит ни от прерываний, ни от тактирования. Остановить его
//программно нельзя, только сбросом.
void Watchdog_Start(void) {
	__HAL_DBGMCU_FREEZE_IWDG();		//Пока отладчик держит ядро на точке останова, сторож тоже стоит
	IWDG->KR = 0xCCCC;						//Запуск; LSI (~40 кГц) включается автоматически
	IWDG->KR = 0x5555;						//Разрешаем запись PR и RLR
	IWDG->PR = IWDG_PR_PR_2;			//Делитель 64: 40 кГц / 64 = 625 Гц
	IWDG->RLR = 2500 - 1;					//2500 тиков ≈ 4 с (LSI бывает 30–60 кГц, то есть 2,7–5,3 с)
	for (uint32_t i = 0; i < 100000 && IWDG->SR; i++) {}	//Ждём, пока PR и RLR применятся
	IWDG->KR = 0xAAAA;						//Перезагружаем счётчик
	watchdog_started = 1;
}

//Сброс счётчика сторожа. До Watchdog_Start() ничего не делает.
void Watchdog_Refresh(void) {
	if (watchdog_started) IWDG->KR = 0xAAAA;
}

//Аварийное отключение: гасит преобразователь 170 В, аноды и пищалку.
//Вызывается из обработчиков сбоев (HardFault и др.) и из Error_Handler(), поэтому
//пишет прямо в регистры, без HAL. Без этого при сбое прерывание TIM4 останавливается,
//и одна лампа продолжает гореть постоянным током вместо 1/5 времени.
void Emergency_Shutdown(void) {
	__disable_irq();								//Прерывание TIM4 больше не зажжёт аноды
	HV_EN_GPIO_Port->BSRR = HV_EN_Pin;		//SHDN MAX1771 = 1: преобразователь 170 В выключен, как HV(0)
	GPIOA->BRR = Control_anode_1_Pin | Control_anode_2_Pin | Control_anode_3_Pin
	           | Control_anode_4_Pin | Control_anode_5_Pin | Control_anode_6_Pin;	//Все аноды и точки закрыты
	//Пищалка: TIM2 и его DMA работают без процессора и иначе продолжили бы
	//тянуть одну ноту или оставили бы транзистор VT12 открытым
	TIM2->CR1 &= ~TIM_CR1_CEN;
	TIM2->CCER = 0;
	DMA1_Channel5->CCR &= ~DMA_CCR_EN;
	Buzzer_GPIO_Port->BRR = Buzzer_Pin;
	GPIOA->CRH = (GPIOA->CRH & ~(0xFUL << 28)) | (0x2UL << 28);	//PA15 (Buzzer): обычный выход с нулём вместо TIM2
	//Сторож перезагрузит часы через ~4 с, и они сами вернутся в работу.
	//Если сбой случился ещё до его запуска, запускаем здесь.
	if (!watchdog_started) Watchdog_Start();
}

/* USER CODE END 4 */

/**
  * @brief  This function is executed in case of error occurrence.
  * @retval None
  */
void Error_Handler(void)
{
  /* USER CODE BEGIN Error_Handler_Debug */
	//Сюда попадаем, если не настроилась периферия: тактирование, таймеры, АЦП, SPI, I2C.
	//Раньше функция была пустой, и часы продолжали работать с ненастроенным железом.
	//Теперь гасим высокое напряжение и ждём перезагрузки сторожевым таймером.
	Emergency_Shutdown();
	while (1) {}
  /* USER CODE END Error_Handler_Debug */
}

#ifdef  USE_FULL_ASSERT
/**
  * @brief  Reports the name of the source file and the source line number
  *         where the assert_param error has occurred.
  * @param  file: pointer to the source file name
  * @param  line: assert_param error line source number
  * @retval None
  */
void assert_failed(uint8_t *file, uint32_t line)
{ 
  /* USER CODE BEGIN 6 */
  /* User can add his own implementation to report the file name and line number,
     tex: printf("Wrong parameters value: file %s on line %d\r\n", file, line) */
  /* USER CODE END 6 */
}
#endif /* USE_FULL_ASSERT */

/************************ (C) COPYRIGHT STMicroelectronics *****END OF FILE****/
