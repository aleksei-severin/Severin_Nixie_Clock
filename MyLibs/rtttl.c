#include "rtttl.h"			//LIB FOR PLAYING RTTTL
#include "melody.h"			//Мелодии в двоичном формате

/* Variables -----------------------------------------------*/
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

volatile uint8_t volume;		//Громкость: синтез — настройка 0..9; прежний плеер — ширина импульса 0..13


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

uint8_t rtttl_check(void)
{
	return song_execution;
}

//Только длительность мелодии в мс. Заменяет прежний rtttl_convert(..., 0).
uint32_t rtttl_duration(const uint8_t *melody, uint8_t octave_offset)
{
	return melody_duration(melody, octave_offset);
}

#if SOUND_SINE
/* =====================================================================================
 * Синтез синуса
 *
 * TIM2 работает как ШИМ с постоянной частотой 72 МГц / 2048 = 35,16 кГц — выше слуха.
 * На каждом периоде ШИМ DMA (канал 5, запрос CC1 по событию обновления, бит CCDS)
 * кладёт в CCR1 очередной отсчёт из буфера sine_buf, и скважность плавно меняется
 * по синусоиде с частотой ноты. Катушка пищалки сглаживает импульсы 35 кГц, и звучит
 * сама синусоида: чистый тон без призвуков. Громкость задаёт размах синусоиды,
 * а не ширину импульса, поэтому тембр от громкости не меняется.
 *
 * Буфер кольцевой, из двух половин по SINE_HALF отсчётов. Когда DMA доходит до
 * середины или конца буфера, прерывание заполняет только что отыгранную половину
 * (раз в 1,8 мс). Отсчёты считает прямой цифровой синтез: фаза — 32-битный счётчик,
 * за отсчёт к ней прибавляется приращение, пропорциональное частоте ноты; старшие
 * 8 бит фазы выбирают точку из таблицы sine_tab.
 *
 * Форма волны — «приподнятый косинус» (1 - cos)/2: от 0 до размаха и обратно.
 * Транзистор умеет только включать пищалку, поэтому скважность не может быть
 * отрицательной, и синусоида идёт поверх постоянной составляющей. Волна начинается
 * и кончается в нуле, а амплитуда плавно нарастает и спадает (огибающая), поэтому
 * ни начало, ни конец звука не щёлкают. Фаза при смене ноты не сбрасывается —
 * переход между нотами тоже без щелчков.
 *
 * Мягкий импульс (SINE_PULSE_US > 0). Пищалка BZ1 электромагнитная, с резонансом
 * около 2–3 кГц, и чистый синус низких нот она почти не излучает. Поэтому тот же
 * горб (1 - cos)/2 сжимается до SINE_PULSE_US мкс в начале каждого периода ноты,
 * а остаток периода — ноль. Энергия такого импульса ложится в резонанс пищалки
 * (громкость как у прежнего плеера), но у него нет острых краёв прямоугольного
 * импульса, которые давали писк и шипение выше 4 кГц. Ширина импульса в единицах
 * фазы — s_pw; точка таблицы — фаза * 256 / s_pw (через обратную величину s_recip).
 * Новая ширина вступает в силу с начала следующего периода, чтобы горб не прыгал
 * посреди звучания.
 *
 * Длительность каждой ноты — та же, что у прежнего плеера: periods периодов по
 * 4 * tone мкс (см. melody_get_note()), поэтому длительности мелодий, повторы
 * будильника и таймера не меняются.
 * ===================================================================================== */

#define SINE_ARR			2047						//Период ШИМ: 2048 тиков 72 МГц = 35,16 кГц
#define SINE_FS_X100		3515625UL					//Частота отсчётов, сотые доли Гц
#define SINE_HALF			64							//Отсчётов в половине буфера (1,8 мс)
#define SINE_AMP_MAX		((SINE_ARR + 1) * SINE_DEPTH / 100)	//Размах на громкости 9, тики ШИМ
#define SINE_ATTACK_N		(SINE_ATTACK_MS * SINE_FS_X100 / 100000)	//Нарастание, отсчётов
#define SINE_RELEASE_N		(SINE_RELEASE_MS * SINE_FS_X100 / 100000)	//Затухание, отсчётов
//Приращение фазы = частота * 2^32 / Fs, частота ноты = 250 000 / tone Гц (период 4 * tone мкс).
//Отсюда приращение = SINE_K / tone; константа хранится сдвинутой на 8 бит, чтобы влезть в 32 бита
#define SINE_K_SHR8			((uint32_t)((250000ULL * (SINE_ARR + 1) << 24) / 72000000UL))

//Нарастание громкости (VOLUME_RAMP_MS, VOLUME_RAMP_DB в rtttl.h). Множитель размаха s_ramp
//в Q24 растёт с 1/10 (-20 дБ) до 1 одинаковыми долями за каждое заполнение половины буфера
//(раз в 1,82 мс): s_ramp += s_ramp * RAMP_K / 2^16. За RAMP_FILLS заполнений он вырастает
//в e^(RAMP_K * RAMP_FILLS / 2^16) = 10 раз. 150902 = ln(10) * 2^16
#define RAMP_ONE			(1UL << 24)
#define RAMP_FILLS			((uint32_t)((uint64_t)VOLUME_RAMP_MS * SINE_FS_X100 / (SINE_HALF * 100000ULL)))
#define RAMP_K				((150902UL * VOLUME_RAMP_DB / 20 + RAMP_FILLS / 2) / RAMP_FILLS)
#define RAMP_START			((uint32_t)(RAMP_ONE / 10))		//-20 дБ
_Static_assert(VOLUME_RAMP_DB == 20, "RAMP_START рассчитан на 20 дБ: поменяйте его вместе с VOLUME_RAMP_DB");
_Static_assert(RAMP_K > 0 && RAMP_K < 2000, "VOLUME_RAMP_MS: слишком быстрое или медленное нарастание");

//Размах для громкости 0..9 в долях от полного, Q16: шаги по 2,75 дБ от -22 дБ до 0 дБ
static const uint16_t volume_q16[VOLUME_LEVELS + 1] = {
	0, 5206, 7145, 9806, 13458, 18470, 25350, 34792, 47750, 65535
};

_Static_assert(SINE_ARR + 1 == 2048, "число отсчётов ноты считается как periods * tone * 9 / 64");
_Static_assert(SINE_DEPTH > 0 && SINE_DEPTH <= 100, "SINE_DEPTH: от 1 до 100 %");
_Static_assert(SINE_PULSE_US == 0 || (SINE_PULSE_US >= 50 && SINE_PULSE_US <= 2000),
               "SINE_PULSE_US: 0 (чистый синус) или 50..2000 мкс");
_Static_assert(SINE_ATTACK_N > 0 && SINE_RELEASE_N > 0, "SINE_ATTACK_MS и SINE_RELEASE_MS больше нуля");

//Один период (1 - cos)/2, 0..65535
static const uint16_t sine_tab[256] = {
	    0,    10,    39,    89,   158,   246,   355,   482,   630,   796,   982,  1187,  1411,  1654,  1915,  2196,
	 2494,  2811,  3146,  3499,  3869,  4257,  4662,  5084,  5522,  5977,  6448,  6935,  7438,  7956,  8488,  9036,
	 9597, 10173, 10762, 11365, 11980, 12608, 13248, 13900, 14563, 15237, 15922, 16616, 17321, 18035, 18758, 19489,
	20228, 20975, 21728, 22489, 23256, 24028, 24806, 25588, 26375, 27166, 27960, 28756, 29556, 30357, 31160, 31963,
	32767, 33572, 34375, 35178, 35979, 36779, 37575, 38369, 39160, 39947, 40729, 41507, 42279, 43046, 43807, 44560,
	45307, 46046, 46777, 47500, 48214, 48919, 49613, 50298, 50972, 51635, 52287, 52927, 53555, 54170, 54773, 55362,
	55938, 56499, 57047, 57579, 58097, 58600, 59087, 59558, 60013, 60451, 60873, 61278, 61666, 62036, 62389, 62724,
	63041, 63339, 63620, 63881, 64124, 64348, 64553, 64739, 64905, 65053, 65180, 65289, 65377, 65446, 65496, 65525,
	65535, 65525, 65496, 65446, 65377, 65289, 65180, 65053, 64905, 64739, 64553, 64348, 64124, 63881, 63620, 63339,
	63041, 62724, 62389, 62036, 61666, 61278, 60873, 60451, 60013, 59558, 59087, 58600, 58097, 57579, 57047, 56499,
	55938, 55362, 54773, 54170, 53555, 52927, 52287, 51635, 50972, 50298, 49613, 48919, 48214, 47500, 46777, 46046,
	45307, 44560, 43807, 43046, 42279, 41507, 40729, 39947, 39160, 38369, 37575, 36779, 35979, 35178, 34375, 33572,
	32768, 31963, 31160, 30357, 29556, 28756, 27960, 27166, 26375, 25588, 24806, 24028, 23256, 22489, 21728, 20975,
	20228, 19489, 18758, 18035, 17321, 16616, 15922, 15237, 14563, 13900, 13248, 12608, 11980, 11365, 10762, 10173,
	 9597,  9036,  8488,  7956,  7438,  6935,  6448,  5977,  5522,  5084,  4662,  4257,  3869,  3499,  3146,  2811,
	 2494,  2196,  1915,  1654,  1411,  1187,   982,   796,   630,   482,   355,   246,   158,    89,    39,    10,
};

static uint16_t sine_buf[2 * SINE_HALF];		//Кольцевой буфер отсчётов для DMA (значения CCR1)

//Состояние синтеза. Меняет прерывание DMA; основной цикл трогает его только при
//запрещённых прерываниях (rtttl_stop, rtttl_load, rtttl_play_simple)
static uint32_t s_phase;			//Фаза, полный круг = 2^32
static uint32_t s_inc;				//Приращение фазы за отсчёт (частота ноты)
static uint32_t s_pw = 0xFFFFFFFFu;	//Ширина горба в единицах фазы (весь период — чистый синус)
static uint32_t s_recip = 256;		//2^40 / s_pw: точка таблицы = фаза * s_recip >> 32
static uint32_t s_pw_next, s_recip_next;	//Ширина для новой ноты — с начала следующего периода
static uint8_t s_shape_pending;		//Есть новая ширина, ждёт начала периода
static uint32_t s_left;				//Сколько отсчётов осталось до конца ноты
static uint32_t s_release;			//За сколько отсчётов до конца ноты начинать затухание
static uint32_t s_amp;				//Размах на этой громкости, тики ШИМ * 256
static uint32_t s_ramp = RAMP_ONE;	//Множитель нарастания громкости, Q24 (RAMP_ONE — нарастание закончено)
static uint32_t s_amp_now;			//Размах с учётом нарастания: s_amp * s_ramp, тики ШИМ * 256
static uint32_t s_cur;				//Текущий размах с учётом огибающей, тики ШИМ * 256
static uint32_t s_up, s_down;		//Шаг огибающей за отсчёт: нарастание и затухание
static uint8_t s_silent;			//Текущая нота — пауза
static uint8_t s_finished;			//Нот больше нет: доигрываем затухание и останавливаемся
static uint8_t s_idle;				//Сколько половин буфера подряд заполнено тишиной
static volatile uint8_t s_running;	//TIM2 и DMA работают

//Шаги огибающей. Нарастание — до громкости текущего звука за SINE_ATTACK_MS.
//Затухание — от того, что звучит сейчас: если поверх громкой мелодии включили
//тихий звук или паузу, шаг от новой громкости гасил бы прежний звук секундами
static void sine_slopes(void)
{
	uint32_t ref = (s_cur > s_amp) ? s_cur : s_amp;
	s_up = s_amp / SINE_ATTACK_N + 1;
	s_down = ref / SINE_RELEASE_N + 1;
}

//Выключить синтез: DMA стоп, на выходе постоянный ноль (транзистор закрыт)
static void sine_engine_off(void)
{
	DMA1_Channel5->CCR &= ~DMA_CCR_EN;
	DMA1->IFCR = DMA_IFCR_CGIF5;
	TIM2->CCR1 = 0;
	TIM2->EGR = TIM_EGR_UG;			//Перенести ноль из предзагрузки в рабочий регистр
	TIM2->CR1 &= ~TIM_CR1_CEN;		//Счётчик в нуле, CCR1 = 0: выход в нуле
	s_running = 0;
}

//Следующая нота: частота, длительность в отсчётах, где начинать затухание
static void sine_next_note(void)
{
	if (ii >= cur_length) {
		//Мелодия кончилась: плеер свободен, огибающая доведёт звук до нуля
		s_finished = 1;
		s_silent = 1;
		ii = 0;
		song_execution = PLAY_ENABLE;
		return;
	}

	uint16_t tone, periods;
	melody_get_note(cur_melody, (uint16_t)ii, cur_octave, &tone, &periods);
	ii++;

	//periods периодов по 4 * tone мкс, в отсчётах 35 156,25 Гц: periods * tone * 9 / 64
	s_left = ((uint32_t)periods * tone * 9u) >> 6;
	if (s_left == 0) s_left = 1;

	s_silent = (tone == MELODY_PAUSE_TONE);
	if (!s_silent) {
		s_inc = (SINE_K_SHR8 / tone) << 8;	//Фаза не сбрасывается: переход без щелчка

#if SINE_PULSE_US > 0
		//Ширина горба в единицах фазы: s_inc за отсчёт, SINE_PULSE_US мкс = 9 * SINE_PULSE_US / 256
		//отсчётов (35 156,25 Гц * 256 / 10^6 = 9). Если горб длиннее периода — чистый синус
		uint64_t pw = ((uint64_t)s_inc * (9u * SINE_PULSE_US)) >> 8;
		if (pw >= 0x100000000ULL) {
			s_pw_next = 0xFFFFFFFFu;
			s_recip_next = 256;
		} else {
			s_pw_next = (uint32_t)pw;
			//~2^40 / pw через 32-битное деление (64-битное тянет из библиотеки ~1 КБ кода).
			//pw > 2^27 даже для самой низкой ноты, так что pw >> 8 почти не теряет точности.
			//+1 в делителе: (pw >> 8) + 1 > pw / 256, поэтому при фазе < pw точка таблицы < 256
			s_recip_next = 0xFFFFFFFFu / ((s_pw_next >> 8) + 1);
		}
		//Пока звука нет, ширину можно менять сразу; иначе — с начала следующего периода
		if (s_cur == 0) {
			s_pw = s_pw_next;
			s_recip = s_recip_next;
			s_shape_pending = 0;
		} else {
			s_shape_pending = 1;
		}
#endif
	}

	//Затухание в конце ноты, если дальше пауза, конец мелодии или та же нота
	//(иначе повторы одной ноты слились бы в одну длинную). Между разными нотами
	//звук не прерывается — легато, как у голоса или флейты
	uint8_t release = 1;
	if (!s_silent && ii < cur_length) {
		uint16_t next_tone, next_periods;
		melody_get_note(cur_melody, (uint16_t)ii, cur_octave, &next_tone, &next_periods);
		release = (next_tone == MELODY_PAUSE_TONE) || (next_tone == tone);
	}
	s_release = release ? (s_left / 2 < SINE_RELEASE_N ? s_left / 2 : SINE_RELEASE_N) : 0;
	sine_slopes();
}

//Размах с учётом нарастания громкости
static void sine_amp_update(void)
{
	s_amp_now = (s_ramp >= RAMP_ONE) ? s_amp : (uint32_t)(((uint64_t)s_amp * s_ramp) >> 24);
}

//Заполнить половину буфера отсчётами
static void sine_fill(uint16_t *dst)
{
	//Нарастание громкости: один шаг на половину буфера
	if (s_ramp < RAMP_ONE) {
		s_ramp += ((s_ramp >> 8) * RAMP_K) >> 8;
		if (s_ramp > RAMP_ONE) s_ramp = RAMP_ONE;
		sine_amp_update();
	}

	for (uint32_t k = 0; k < SINE_HALF; k++) {
		if (s_left == 0 && !s_finished) sine_next_note();
		if (s_left) s_left--;

		//Огибающая: размах плавно идёт к цели — громкости ноты или нулю
		uint32_t target = (s_silent || s_finished || s_left < s_release) ? 0 : s_amp_now;
		if (s_cur < target) {
			s_cur += s_up;
			if (s_cur > target) s_cur = target;
		} else if (s_cur > target) {
			s_cur = (s_cur - target > s_down) ? s_cur - s_down : target;
		}

		uint32_t prev = s_phase;
		s_phase += s_inc;
		if (s_phase < prev && s_shape_pending) {		//Начался новый период: новая ширина горба
			s_pw = s_pw_next;
			s_recip = s_recip_next;
			s_shape_pending = 0;
		}
		//Горб в начале периода, дальше ноль. При s_pw = 2^32 - 1 это просто синус: phase >> 24
		uint32_t w = (s_phase < s_pw) ? sine_tab[(uint32_t)(((uint64_t)s_phase * s_recip) >> 32)] : 0;
		dst[k] = (uint16_t)((w * (s_cur >> 8)) >> 16);
	}

	//Звук закончился и затух: после двух половин тишины (весь буфер — нули) выключаемся
	if (s_finished && s_cur == 0) {
		if (++s_idle >= 2) sine_engine_off();
	} else {
		s_idle = 0;
	}
}

//Настройка TIM2 и DMA под синтез. Вызывается один раз после MX_TIM2_Init().
//HAL-настройки DMA из stm32f1xx_hal_msp.c (под прежний плеер) здесь заменяются.
void rtttl_init(void)
{
	sine_engine_off();

	TIM2->PSC = 0;
	TIM2->ARR = SINE_ARR;
	TIM2->CCR1 = 0;
	TIM2->CCMR1 |= TIM_CCMR1_OC1PE;			//CCR1 с предзагрузкой: новый отсчёт — с нового периода
	TIM2->CR2 |= TIM_CR2_CCDS;				//Запрос DMA канала 1 — по событию обновления
	TIM2->DIER |= TIM_DIER_CC1DE;
	TIM2->EGR = TIM_EGR_UG;
	TIM2->CCER |= TIM_CCER_CC1E;			//Выход включён всегда; при CCR1 = 0 он в нуле

	DMA1_Channel5->CCR = 0;
	DMA1_Channel5->CPAR = (uint32_t)&TIM2->CCR1;
	DMA1_Channel5->CMAR = (uint32_t)sine_buf;
	DMA1_Channel5->CCR = DMA_CCR_DIR | DMA_CCR_MINC | DMA_CCR_CIRC |
	                     DMA_CCR_PSIZE_0 | DMA_CCR_MSIZE_0 | DMA_CCR_PL_0 |
	                     DMA_CCR_HTIE | DMA_CCR_TCIE;

	//Заполнение буфера занимает ~40 мкс раз в 1,8 мс и может подождать: приоритет ниже,
	//чем у TIM4 (лампы) и SysTick, чтобы не сбивать их по времени
	HAL_NVIC_SetPriority(DMA1_Channel5_IRQn, 1, 0);
}

void rtttl_play_simple(uint8_t play_type, uint8_t v, bool ramp)
{
	uint32_t primask = __get_PRIMASK();
	__disable_irq();

	if (v > VOLUME_LEVELS) v = VOLUME_LEVELS;
	volume = v;
	song_execution = play_type;

	//Размах этой громкости (логарифмическая шкала) и шаги огибающей под него.
	//SINE_AMP_MAX * 65535 >> 8 — это SINE_AMP_MAX << 8 без последней доли
	s_amp = ((uint32_t)SINE_AMP_MAX * volume_q16[v]) >> 8;
	//Нарастание начинается заново или отменяется: следующий звук после будильника
	//(пауза, повтор мелодии) идёт сразу на своей громкости
	s_ramp = ramp ? RAMP_START : RAMP_ONE;
	sine_amp_update();
	sine_slopes();

	ii = 0;
	s_left = 0;
	s_release = 0;
	s_silent = 1;
	s_finished = 0;
	s_idle = 0;

	if (!s_running) {
		//Запуск с нуля: размах и фаза с нуля, буфер заполняем заранее
		s_cur = 0;
		s_phase = 0;
		sine_fill(&sine_buf[0]);
		sine_fill(&sine_buf[SINE_HALF]);
		DMA1_Channel5->CCR &= ~DMA_CCR_EN;
		DMA1->IFCR = DMA_IFCR_CGIF5;
		DMA1_Channel5->CNDTR = 2 * SINE_HALF;
		DMA1_Channel5->CCR |= DMA_CCR_EN;
		TIM2->CNT = 0;
		TIM2->CR1 |= TIM_CR1_CEN;
		s_running = 1;
	}
	//Если синтез ещё работает (доигрывает затухание прошлого звука), новый звук
	//подхватывается с текущих фазы и размаха — без щелчка между звуками

	__set_PRIMASK(primask);
}

void rtttl_stop(void)
{
	uint32_t primask = __get_PRIMASK();
	__disable_irq();
	//Не обрываем звук, а плавно гасим: огибающая сведёт размах к нулю за SINE_RELEASE_MS
	s_finished = 1;
	s_left = 0;
	sine_slopes();
	ii = 0;
	song_repeats = 0;
	song_execution = PLAY_ENABLE;
	__set_PRIMASK(primask);
}

//Подготовить мелодию к воспроизведению (затем rtttl_play_simple()).
//Возвращает её длительность в мс. Заменяет прежний rtttl_convert(..., 1).
uint32_t rtttl_load(const uint8_t *melody, uint8_t octave_offset)
{
	uint32_t primask = __get_PRIMASK();
	__disable_irq();
	s_finished = 1;					//Пока мелодия меняется, прерывание не берёт новых нот
	s_left = 0;
	cur_melody = melody;
	cur_octave = octave_offset;
	cur_length = melody_length(melody);
	__set_PRIMASK(primask);
	return melody_duration(melody, octave_offset);
}

/**
  * @brief This function handles DMA1 channel5 global interrupt.
  */
void DMA1_Channel5_IRQHandler(void)
{
	uint32_t isr = DMA1->ISR;
	//Половина буфера отыграна — заполняем её, пока DMA читает вторую
	if (isr & DMA_ISR_HTIF5) {
		DMA1->IFCR = DMA_IFCR_CHTIF5;
		if (s_running) sine_fill(&sine_buf[0]);
	}
	if (isr & DMA_ISR_TCIF5) {
		DMA1->IFCR = DMA_IFCR_CTCIF5;
		if (s_running) sine_fill(&sine_buf[SINE_HALF]);
	}
}

#else
/* =====================================================================================
 * Прежний плеер: узкие импульсы на частоте ноты
 *
 * Период ШИМ равен периоду ноты, ширина импульса — громкости. DMA на каждом
 * периоде копирует скважность в CCR1 (по одной переменной, без сдвига адреса).
 * ===================================================================================== */

//Скважность текущей ноты для TIM2->CCR1: громкость или 0 для паузы.
//DMA на каждом периоде ноты копирует её в CCR1, не сдвигая адрес в памяти
//(MemInc = DMA_MINC_DISABLE в stm32f1xx_hal_msp.c). Раньше здесь был буфер
//RTTTL_buffer[5000], заполненный одним и тем же числом: 10 000 байт ОЗУ.
static volatile uint16_t rtttl_duty = 0;

extern TIM_HandleTypeDef htim2;
extern DMA_HandleTypeDef hdma_tim2_ch1;

//Прежнему плееру хватает настроек TIM2 и DMA из CubeMX
void rtttl_init(void)
{
}

//Громкость здесь — ширина импульса в тиках TIM2, как и раньше: настройка 0..9 * 3/2.
//Логарифмической шкалы и нарастания у прежнего плеера нет (ramp не используется)
void rtttl_play_simple(uint8_t play_type, uint8_t v, bool ramp) {
	(void)ramp;

	//Установить громкость воспроизведения
	if (v > VOLUME_LEVELS) v = VOLUME_LEVELS;
	volume = v * 3 / 2;

	song_execution = play_type;
	//Один беззвучный период только запускает цепочку: по окончании DMA
	//прерывание DMA1_Channel5_IRQHandler() начнёт первую ноту
	rtttl_duty = 0;
	HAL_TIM_PWM_Start_DMA(&htim2, TIM_CHANNEL_1, (uint32_t*)&rtttl_duty, 1);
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
#endif
