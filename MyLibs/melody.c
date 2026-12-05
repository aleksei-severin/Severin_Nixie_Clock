#include "melody.h"
#include "notes.h"

//Частоты нот, Гц. Индекс — полутон: 1 = C4 ... 48 = B7, затем ещё октава удвоенных
//частот 7-й октавы. Таблица перенесена из rtttl.c без изменений.
static const uint16_t notes[] =
{	0,
	NOTE_C4, NOTE_CS4, NOTE_D4, NOTE_DS4, NOTE_E4, NOTE_F4, NOTE_FS4, NOTE_G4, NOTE_GS4, NOTE_A4, NOTE_AS4, NOTE_B4,
	NOTE_C5, NOTE_CS5, NOTE_D5, NOTE_DS5, NOTE_E5, NOTE_F5, NOTE_FS5, NOTE_G5, NOTE_GS5, NOTE_A5, NOTE_AS5, NOTE_B5,
	NOTE_C6, NOTE_CS6, NOTE_D6, NOTE_DS6, NOTE_E6, NOTE_F6, NOTE_FS6, NOTE_G6, NOTE_GS6, NOTE_A6, NOTE_AS6, NOTE_B6,
	NOTE_C7, NOTE_CS7, NOTE_D7, NOTE_DS7, NOTE_E7, NOTE_F7, NOTE_FS7, NOTE_G7, NOTE_GS7, NOTE_A7, NOTE_AS7, NOTE_B7,
	2*NOTE_C7, 2*NOTE_CS7, 2*NOTE_D7, 2*NOTE_DS7, 2*NOTE_E7, 2*NOTE_F7,
	2*NOTE_FS7, 2*NOTE_G7, 2*NOTE_GS7, 2*NOTE_A7, 2*NOTE_AS7, 2*NOTE_B7,
	0
};

uint16_t melody_length(const uint8_t *m)
{
	return (uint16_t)(m[3] | (m[4] << 8));
}

void melody_get_note(const uint8_t *m, uint16_t i, uint8_t octave_offset,
                     uint16_t *tone, uint16_t *periods)
{
	const uint8_t *durs = m + 5;				//Таблица длительностей
	const uint8_t *data = durs + 2 * m[2];		//Ноты
	uint32_t hb = m[0] & 0x0F, db = m[0] >> 4;	//Бит на высоту и на номер длительности
	uint32_t nb = hb + db;						//Бит на ноту, не больше 16

	//Поле ноты — с бита i * nb. Байтов читаем ровно столько, сколько оно занимает
	//(не больше трёх): лишний байт за концом мелодии читать нельзя, это уже другая мелодия
	uint32_t pos = (uint32_t)i * nb;
	const uint8_t *p = data + (pos >> 3);
	uint32_t shift = pos & 7, v = 0;
	if (nb) {
		v = p[0];
		if (shift + nb > 8) v |= (uint32_t)p[1] << 8;
		if (shift + nb > 16) v |= (uint32_t)p[2] << 16;
		v >>= shift;
	}
	uint8_t h = (uint8_t)(v & ((1u << hb) - 1));
	uint8_t d = (uint8_t)((v >> hb) & ((1u << db) - 1));
	uint32_t duration = durs[2 * d] | ((uint32_t)durs[2 * d + 1] << 8);	//мс

	uint16_t t;
	if (h == 0) {
		t = MELODY_PAUSE_TONE;
	} else {
		//Полутон с учётом сдвига октавы. Как и в прежнем rtttl_convert(), индекс
		//считается без знака: выход за таблицу (в том числе «отрицательный» при o=3)
		//заменяется самой высокой нотой
		uint32_t idx = (uint32_t)((int8_t)m[1] + h - 1 + 12 * (octave_offset > 2 ? 2 : octave_offset));
		//Период ноты в тиках TIM2 — та же формула, что в rtttl_convert()
		t =(uint16_t)(1000000L / (idx > 60 ? 2*NOTE_B7 : notes[idx]));
	}
	*tone = t;
	*periods = (uint16_t)((duration * 1000L) / t);
}

uint32_t melody_duration(const uint8_t *m, uint8_t octave_offset)
{
	uint32_t full = 0;
	uint16_t n = melody_length(m);
	for (uint16_t i = 0; i < n; i++) {
		uint16_t tone, periods;
		melody_get_note(m, i, octave_offset, &tone, &periods);
		full += ((uint32_t)periods * 4 * tone) / 1000;
	}
	return full;
}
