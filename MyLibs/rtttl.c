#include "rtttl.h"			//LIB FOR PLAYING RTTTL
#include "melody.h"			//Мелодии в двоичном формате

/* Variables -----------------------------------------------*/
//Скважность текущей ноты для TIM2->CCR1: громкость или 0 для паузы.
//DMA на каждом периоде ноты копирует её в CCR1, не сдвигая адрес в памяти
//(MemInc = DMA_MINC_DISABLE в stm32f1xx_hal_msp.c). Раньше здесь был буфер
//RTTTL_buffer[5000], заполненный одним и тем же числом: 10 000 байт ОЗУ.
static volatile uint16_t rtttl_duty = 0;

volatile uint32_t ii = 0;								//Номер следующей ноты

volatile uint32_t song_repeats;					//song repeats
volatile uint32_t song_play_time = 0;
volatile uint32_t song_pause_time = 0;

volatile uint8_t song_execution = PLAY_ENABLE;

//Мелодия, которую играет плеер (двоичный формат, см. melody.h). Ноты читаются
//прямо из флеша, поэтому прежние массивы song_tone[500] и song_duration[500]
//(2 000 байт ОЗУ) и текстовый разбор rtttl_convert() больше не нужны.
//volatile: пишет основной цикл (rtttl_load), читает прерывание DMA
static const uint8_t * volatile cur_melody = 0;
static volatile uint8_t cur_octave = 0;
static volatile uint16_t cur_length = 0;

extern TIM_HandleTypeDef htim2;
extern DMA_HandleTypeDef hdma_tim2_ch1;
volatile uint8_t volume;		//volume level of song (0-9)


//play_time - time in mS for full play with repeats N*(ringtone -> pause), N - number of repeats
//If play_time = 0 - play only one times
//pause_time - time in mS between repeats

uint32_t rtttl_get_repeats(uint32_t play_time, uint32_t pause_time, uint32_t song_time_full) {

	song_play_time = play_time;
	song_pause_time = pause_time;

	if (play_time <= song_time_full) song_repeats = 0;
	else	song_repeats = play_time/(pause_time + song_time_full);		//Get number of repetitions

	//rtttl_play_simple();
	return song_repeats;
}

void rtttl_play_simple(uint8_t play_type, uint8_t v) {

	//Установить громкость воспроизведения
	volume = v;

	song_execution = play_type;
	//Один беззвучный период только запускает цепочку: по окончании DMA
	//прерывание DMA1_Channel5_IRQHandler() начнёт первую ноту
	rtttl_duty = 0;
	HAL_TIM_PWM_Start_DMA(&htim2, TIM_CHANNEL_1, (uint32_t*)&rtttl_duty, 1);
}

uint8_t rtttl_check(void)
{
	return song_execution;
}

void rtttl_stop(void)
{
	if (rtttl_check() != PLAY_ENABLE)
	{
		HAL_TIM_PWM_Stop_DMA(&htim2, TIM_CHANNEL_1);
		HAL_DMA_IRQHandler(&hdma_tim2_ch1);
		ii = 0;
		song_repeats = 0;
		song_execution = PLAY_ENABLE;
	}
}

//Подготовить мелодию к воспроизведению (затем rtttl_play_simple()).
//Возвращает её длительность в мс. Заменяет прежний rtttl_convert(..., 1).
uint32_t rtttl_load(const uint8_t *melody, uint8_t octave_offset)
{
	cur_melody = melody;
	cur_octave = octave_offset;
	cur_length = melody_length(melody);
	return melody_duration(melody, octave_offset);
}

//Только длительность мелодии в мс. Заменяет прежний rtttl_convert(..., 0).
uint32_t rtttl_duration(const uint8_t *melody, uint8_t octave_offset)
{
	return melody_duration(melody, octave_offset);
}

/**
  * @brief This function handles DMA1 channel5 global interrupt.
  */
void DMA1_Channel5_IRQHandler(void)
{
	HAL_TIM_PWM_Stop_DMA(&htim2, TIM_CHANNEL_1);

  HAL_DMA_IRQHandler(&hdma_tim2_ch1);

	//If it's not the end of song
	if((ii < cur_length) && (song_execution != PLAY_STOP)){
		uint16_t tone, periods;
		melody_get_note(cur_melody, (uint16_t)ii, cur_octave, &tone, &periods);

		//Скважность ноты: громкость или 0 для паузы. DMA повторит её periods раз,
		//по одному разу на период таймера
		rtttl_duty = (tone == MELODY_PAUSE_TONE) ? 0 : volume;

		//Период таймера — ARR + 1 тиков, поэтому ARR = tone - 1 (раньше ARR = tone,
		//и каждая нота звучала на один тик длиннее и чуть ниже)
		TIM2->ARR = tone - 1;
		HAL_TIM_PWM_Start_DMA(&htim2, TIM_CHANNEL_1, (uint32_t*)&rtttl_duty, periods);
		ii++;
	}
	else {
		ii = 0;
		song_execution = PLAY_ENABLE;
	}
}
