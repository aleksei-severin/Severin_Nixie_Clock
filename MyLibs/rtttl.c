#include "rtttl.h"			//LIB FOR PLAYING RTTTL

/* Variables -----------------------------------------------*/
uint16_t RTTTL_buffer[TONE_MAX_SIZE];

volatile uint32_t ii = 0;	
//static uint16_t c = 1;										//main counter for pwm handler
//static uint8_t song_effect = 0;						//0-no effect, 1-AM-modulation

volatile uint32_t song_repeats;					//song repeats
volatile uint32_t song_play_time = 0;
volatile uint32_t song_pause_time = 0;

//static uint8_t play_stop_flag = 0;				//flag for soft play stop

volatile uint8_t song_execution = PLAY_ENABLE;
static uint16_t song_tone[SONG_MAX_SIZE] = {0};
static uint16_t song_duration[SONG_MAX_SIZE];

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
	HAL_TIM_PWM_Start_DMA(&htim2, TIM_CHANNEL_1, (uint32_t*)&RTTTL_buffer, 1);		
}

void rtttl_system_play(uint8_t play_type, uint16_t *buffer) {
	song_execution = play_type;
	HAL_TIM_PWM_Start_DMA(&htim2, TIM_CHANNEL_1, (uint32_t*)&buffer, 1);
}


inline char read_byte(const char *p)
{
	return *p;
}

const uint16_t notes[] =
{	0, //
	NOTE_C4, \
	NOTE_CS4, \
	NOTE_D4, \
	NOTE_DS4, //
	NOTE_E4, //
	NOTE_F4, //
	NOTE_FS4, //
	NOTE_G4, //
	NOTE_GS4, //
	NOTE_A4, //
	NOTE_AS4, //
	NOTE_B4, //

	NOTE_C5, //
	NOTE_CS5, //
	NOTE_D5, //
	NOTE_DS5, //
	NOTE_E5, //
	NOTE_F5, //
	NOTE_FS5, //
	NOTE_G5, //
	NOTE_GS5, //
	NOTE_A5, //
	NOTE_AS5, //
	NOTE_B5, //

	NOTE_C6, //
	NOTE_CS6, //
	NOTE_D6, //
	NOTE_DS6, //
	NOTE_E6, //
	NOTE_F6, //
	NOTE_FS6, //
	NOTE_G6, //
	NOTE_GS6, //
	NOTE_A6, //
	NOTE_AS6, //
	NOTE_B6, //

	NOTE_C7, //
	NOTE_CS7, //
	NOTE_D7, //
	NOTE_DS7, //
	NOTE_E7, //
	NOTE_F7, //
	NOTE_FS7, //
	NOTE_G7, //
	NOTE_GS7, //
	NOTE_A7, //
	NOTE_AS7, //
	NOTE_B7, //

	2*NOTE_C7, //
	2*NOTE_CS7, //
	2*NOTE_D7, //
	2*NOTE_DS7, //
	2*NOTE_E7, //
	2*NOTE_F7, //
	2*NOTE_FS7, //
	2*NOTE_G7, //
	2*NOTE_GS7, //
	2*NOTE_A7, //
	2*NOTE_AS7, //
	2*NOTE_B7, //
	0
};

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
/*
uint8_t play_stop_hard(void)
{
	if (play_check() == PLAY_BUSY)
	{
	//	nrf_drv_pwm_stop(&m_pwm0, 0);
	//	HAL_GPIO_WritePin(Buzzer_GPIO_Port, Buzzer_Pin, GPIO_PIN_RESET);

		c = 1;
		song_repeats = 0;
		
	//	play_check() == PLAY_ENABLE;	
	}
	return play_check();
}
*/

//Если convert != 0, тогда вся мелодия помещается в буфер и может быть воспоизведена
//Если convert = 0, тогда только расчитывается длительность мелодии 
uint32_t rtttl_convert(const char *p, const uint16_t size, uint8_t octave_offset, bool convert)
{
	// Absolutely no error checking in here

	//song duration in mS
	uint32_t song_full_duration = 0;
	
	const char *start_p = p;
	uint32_t counter = 0;
	
	uint8_t default_dur = 4;
	uint8_t default_oct = 6;
	uint32_t bpm = 63;
	uint32_t num;
	uint32_t wholenote;
	uint32_t duration;
	uint32_t note;
	uint32_t scale;

	// format: d=N,o=N,b=NNN:
	// find the start (skip name, etc)

	while (read_byte(p) != ':')p++; // ignore name
	p++; 														// skip ':'

	// get default duration
	if (read_byte(p) == 'd')
	{
		p++;
		p++; // skip "d="
		num = 0;
		while (isdigit(read_byte(p)))
		{
			num = (num * 10) + (read_byte(p) - '0');
			p++;
		}
		if (num > 0) default_dur = num;
		p++; // skip comma
	}

	// get default octave
	if (read_byte(p) == 'o')
	{
		p++;
		p++; // skip "o="
		num = read_byte(p) - '0';
		p++;
		if (num >= 3 && num <= 7)
			default_oct = num;
		p++; // skip comma
	}

	// get BPM
	if (read_byte(p) == 'b')
	{
		p++;
		p++; // skip "b="
		num = 0;
		while (isdigit(read_byte(p)))
		{
			num = (num * 10) + (read_byte(p) - '0');
			p++;
		}
		bpm = num;
		p++; // skip colon
	}


	// BPM usually expresses the number of quarter notes per minute
	wholenote = (60 * 1000L / bpm); // this is the time for whole note (in milliseconds)

	// now begin note loop
	while (p - start_p < size)//(read_byte(p))//
	{
		if (read_byte(p) == ' ') 
			p++;//ignore space
		// first, get note duration, if available
		num = 0;
		while (isdigit(read_byte(p)))
		{
			num = (num * 10) + (read_byte(p) - '0');
			p++;
		}
		if (num)
			duration = wholenote / num;
		else
			duration = wholenote / default_dur; 
		// we will need to check if we are a dotted note after

		// now get the note
		note = 0;

		switch (read_byte(p))
		{
		case 'c':
		//case 241:
			note = 1;
			break;
		case 'd':
			note = 3;
			break;
		case 'e':
		//case 229:
			note = 5;
			break;
		case 'f':
			note = 6;
			break;
		case 'g':
			note = 8;
			break;
		case 'a':
	//	case 224:
			note = 10;
			break;
		case 'b':
			note = 12;
			break;
		case 'p':
		//case 240:
		default:
			note = 0;
		}
		p++;
		
		// now, delete '_' or ' '
		if (read_byte(p) == '_') p++;

		// now, get optional '#' sharp
		if (read_byte(p) == '#')
		{
			note++;
			p++;
		}

		// now, get optional '.' dotted note
		if (read_byte(p) == '.')
		{
			duration += duration / 2;
			p++;
		}
		// now, get optional ';' dotted note
		if (read_byte(p) == ';')
		{
			duration += duration;
			p++;
		}
		// now, get optional '&' dotted note 
		if (read_byte(p) == '&')
		{
			duration += duration + duration / 2;
			p++;
		}

		// now, get scale
		if (isdigit(read_byte(p)))
		{
			scale = read_byte(p) - '0';
			if(scale < 4) 
				scale = scale+4;
			p++;
		}
		else
		{
			scale = default_oct;
		}

		scale += (octave_offset > 2 ? 2 : octave_offset);	//impossible more than 2

		if (read_byte(p) == ',')
			p++; // skip comma for next note (or we may be at the end)
	
		if(convert){
			// now write notes and durations	
			if(note)
			{
				//Get period for timer
				//get counter top value  72 MHz / 72 = 1 MHz.
				song_tone[counter] = (1000000L) / (((scale - 4) * 12 + note)>60 ? 2*NOTE_B7 : (notes[(scale - 4) * 12 + note]));		
				song_duration[counter] = (duration * 1000L)/song_tone[counter];
			}
			else
			{
				song_tone[counter] = 3777;
				song_duration[counter] = (duration * 1000L)/song_tone[counter];
			}
			
			song_full_duration += (song_duration[counter]*4*song_tone[counter])/1000;
			counter++;
			
		} else {
			// now get duration only
			uint16_t _tone = 0;
			uint16_t _duration = 0;
			if(note)
			{
				//Get period for timer
				//get counter top value  72 MHz / 72 = 1 MHz.
				_tone = (1000000L) / (((scale - 4) * 12 + note)>60 ? 2*NOTE_B7 : (notes[(scale - 4) * 12 + note]));		
				_duration = (duration * 1000L)/_tone;
			}
			else 
			{
				_tone = 3777;
				_duration = (duration * 1000L)/_tone;
			}
			
			song_full_duration += (_duration*4*_tone)/1000;
			counter++;
		}
	}
	if(convert) song_duration[counter] = 0xffff;		//end of song
	return song_full_duration;
}

/**
  * @brief This function handles DMA1 channel5 global interrupt.
  */
void DMA1_Channel5_IRQHandler(void)
{
	HAL_TIM_PWM_Stop_DMA(&htim2, TIM_CHANNEL_1);
	
  HAL_DMA_IRQHandler(&hdma_tim2_ch1);
	
	//If it's not the end of song
	if((song_duration[ii] != 0xffff) && (song_execution != PLAY_STOP)){

		//Set volume
		if (song_tone[ii] == 3777)
			for(uint32_t k = 0; k < song_duration[ii]; k++) RTTTL_buffer[k] = 0;
		else	
			for(uint32_t k = 0; k < song_duration[ii]; k++) RTTTL_buffer[k] = volume;
			
		TIM2->ARR = song_tone[ii];
		HAL_TIM_PWM_Start_DMA(&htim2, TIM_CHANNEL_1, (uint32_t*)&RTTTL_buffer, song_duration[ii]);		
		ii++;
	}
	else {
		ii = 0;
		song_execution = PLAY_ENABLE;
	}	
}

/*
static void song_play_handler(nrf_drv_pwm_evt_type_t event_type)
{
    if (event_type == NRF_DRV_PWM_EVT_FINISHED)
    {

		if(song_duration[c]!=0xffff)
		{
			if(song_tone[c] != 250)		//play tone
			{
				if (song_effect == 0)	//no effect
				{
					nrf_pwm_values_common_t seq_values[1];
				
					seq_values[0] = song_tone[c]/2;

					nrf_pwm_sequence_t const seq =
					{
						.values.p_common = seq_values,
						.length          = NRF_PWM_VALUES_LENGTH(seq_values),
						.repeats         = song_duration[c]*2,
						.end_delay       = 0
					};
					
					NRF_PWM0->COUNTERTOP = song_tone[c];
					nrf_drv_pwm_simple_playback(&m_pwm0, &seq, 2, NRFX_PWM_FLAG_LOOP);	
				}
				else					//AM
				{
					nrf_pwm_values_common_t seq_values[3];
				
					seq_values[0] = song_tone[c]/4;
					seq_values[1] = song_tone[c]/2;
					seq_values[2] = song_tone[c]/4;

					nrf_pwm_sequence_t const seq =
					{
						.values.p_common = seq_values,
						.length          = NRF_PWM_VALUES_LENGTH(seq_values),
						.repeats         = 1,
						.end_delay       = 0
					};
					
					NRF_PWM0->COUNTERTOP = song_tone[c];
					nrf_drv_pwm_simple_playback(&m_pwm0, &seq, song_duration[c]/3, NRFX_PWM_FLAG_LOOP);				
				}

			} else						//pause
			{
				static nrf_pwm_values_common_t seq_values_p[1];
				seq_values_p[0] = 0;
			
				nrf_pwm_sequence_t const seq =
				{
					.values.p_common = seq_values_p,
					.length          = NRF_PWM_VALUES_LENGTH(seq_values_p),
					.repeats         = song_duration[c]*2,
					.end_delay       = 0
				};
				
				NRF_PWM0->COUNTERTOP = song_tone[c];
				nrf_drv_pwm_simple_playback(&m_pwm0, &seq, 2, NRFX_PWM_FLAG_LOOP);
			}
			c++;		//if it isn't end of song
		} 
		else 
		{
			c=1;
			nrf_drv_pwm_stop(&m_pwm0, 0);
			nrf_gpio_pin_write(SPEAKER_PIN, 0);
			nrf_drv_pwm_uninit(&m_pwm0);			
			
			//play repeats if soft stop flag disable
			if (song_repeats && !play_stop_flag)	
				song_play(song_effect, (uint32_t)(song_play_time - song_full_duration));
			else 
			{
				song_repeats = 0;
				play_stop_flag = 0;
				song_execution = PLAY_ENABLE;
			}
		}
    }
}

//effect 0-no, 1-AM
//play_time in mSeconds, 0 - single play
void song_play(uint8_t effect, uint32_t play_time)
{
	song_execution = PLAY_BUSY;
	
	uint32_t err_code;
	
	song_effect = effect;
	song_play_time = play_time;
	c = 1;
	
	if (play_time>song_full_duration)
	{
		//get repeats
		song_repeats = play_time/song_full_duration;
	}
	else song_repeats = 0;		//just single play
	
	nrf_drv_pwm_config_t const config0 =
	{
		.output_pins =
		{
			SPEAKER_PIN | NRF_DRV_PWM_PIN_INVERTED, 	// channel 0
			NRF_DRV_PWM_PIN_NOT_USED,             		// channel 1
			NRF_DRV_PWM_PIN_NOT_USED,             		// channel 2
			NRF_DRV_PWM_PIN_NOT_USED,             		// channel 3
		},
		.irq_priority = APP_IRQ_PRIORITY_LOW,
		.base_clock   = NRF_PWM_CLK_250kHz,			 	//16 MHz / 64 = 250 kHz.
		.count_mode   = NRF_PWM_MODE_UP_AND_DOWN,
		.top_value    = song_tone[0],					//set 0 tone
		.load_mode    = NRF_PWM_LOAD_COMMON,
		.step_mode    = NRF_PWM_STEP_AUTO
	};
	
	err_code = nrf_drv_pwm_init(&m_pwm0, &config0, song_play_handler);
	if (err_code != NRF_SUCCESS)
	{
		// Initialization failed. Take recovery action.
	}

	if (song_effect == 0)		//no effect
	{
		static nrf_pwm_values_common_t seq_values[1];
		seq_values[0] = song_tone[0]/2;
		
		nrf_pwm_sequence_t const seq =
		{
			.values.p_common = seq_values,
			.length          = NRF_PWM_VALUES_LENGTH(seq_values),
			.repeats         = song_duration[0]*2,
			.end_delay       = 0
		};
		
		nrf_drv_pwm_simple_playback(&m_pwm0, &seq, 2, NRFX_PWM_FLAG_LOOP);
	}
	else						//AM
	{
		nrf_pwm_values_common_t seq_values[3];
	
		seq_values[0] = song_tone[0]/4;
		seq_values[1] = song_tone[0]/2;
		seq_values[2] = song_tone[0]/4;
		
		nrf_pwm_sequence_t const seq =
		{
			.values.p_common = seq_values,
			.length          = NRF_PWM_VALUES_LENGTH(seq_values),
			.repeats         = 1,
			.end_delay       = 0
		};
		
		nrf_drv_pwm_simple_playback(&m_pwm0, &seq, song_duration[0]/3, NRFX_PWM_FLAG_LOOP);
	}
}
*/
