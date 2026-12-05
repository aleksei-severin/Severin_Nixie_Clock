/* Includes ------------------------------------------------------------------*/
#include "HV509.h"
#include <stdbool.h>

extern SPI_HandleTypeDef hspi2;

//Слово, защёлкнутое сейчас на выходах HV509. Выходы держат его сами, поэтому то же
//слово повторно не отправляется. Раньше передача шла в каждом тике TIM4 (14 тысяч раз
//в секунду, ~14 мкс ожидания из 71 мкс тика), хотя за время показа одной лампы
//(~32 тика) слово катодов меняется всего 2–4 раза: цифра, гашение, фоновая цифра шума.
static uint16_t hv509_latched;
static bool hv509_latched_valid = false;		//false — состояние выходов неизвестно, отправить обязательно

//Сколько раз опрашивать флаги SPI. 16 бит на 562 кГц — около 28 мкс, это примерно
//300–400 опросов; запас нужен только на случай сбоя SPI. Раньше HAL_SPI_Transmit ждал по
//HAL_GetTick(), а внутри прерывания TIM4 тот не растёт: при сбое прерывание зависло бы.
#define HV509_SPI_WAIT	2000

//Работа с HV509 по даташиту (Supertex DSFP-HV509 A091908):
//  - данные защёлкиваются в регистр сдвига по фронту CLK (SPI режим 0), такт не выше 500 кГц,
//    высокий и низкий уровень CLK не короче 1 мкс. SPI2 работает на 562 кГц (36 МГц / 64):
//    чуть выше предела, но в 2 раза ближе к норме, чем прежние 1,125 МГц;
//  - вход LE инверсный: при низком уровне защёлка прозрачна (выходы повторяют регистр
//    сдвига), при высоком хранит данные. Поэтому LE в покое держится в единице
//    (см. MX_GPIO_Init), а после передачи даётся импульс вниз не короче 100 нс (t_WLE).
//    Раньше было наоборот: LE в покое в нуле, и во время каждой передачи на катоды
//    проходили промежуточные сдвинутые комбинации.

static void HV509_Send(uint16_t data)
{
	if (hv509_latched_valid && data == hv509_latched) return;

	SPI_TypeDef *spi = hspi2.Instance;
	//SPI2 работает по одной линии (только передача): включаем направление «на выход»
	//и сам SPI, как это делал HAL_SPI_Transmit при первой передаче
	if ((spi->CR1 & (SPI_CR1_BIDIOE | SPI_CR1_SPE)) != (SPI_CR1_BIDIOE | SPI_CR1_SPE)) {
		spi->CR1 |= SPI_CR1_BIDIOE;
		spi->CR1 |= SPI_CR1_SPE;
	}

	spi->DR = data;
	//Конец передачи: сначала буфер передачи пуст (TXE), затем SPI не занят (BSY)
	uint32_t n = HV509_SPI_WAIT;
	while (!(spi->SR & SPI_SR_TXE)) if (--n == 0) break;
	while (n && (spi->SR & SPI_SR_BSY)) if (--n == 0) break;
	if (n == 0) {
		hv509_latched_valid = false;		//Слово не ушло целиком — в следующий раз отправим заново
		return;
	}

	//Импульс LE вниз: слово из регистра сдвига переходит на выходы. Цикл задержки
	//держит импульс ~0,3–0,5 мкс при 72 МГц, с запасом больше 100 нс по даташиту
	HAL_GPIO_WritePin(SPI2_LE_GPIO_Port, SPI2_LE_Pin, GPIO_PIN_RESET);
	for (volatile uint8_t d = 0; d < 4; d++) {}
	HAL_GPIO_WritePin(SPI2_LE_GPIO_Port, SPI2_LE_Pin, GPIO_PIN_SET);

	hv509_latched = data;
	hv509_latched_valid = true;
}

/**
  * @brief SPI transmit data to HV509
  * @param  data: H-in --> H-out, your data about what catodes must be pull-up or pull-down
  * @retval None
  */
void HV509_Transmit(uint16_t data)
{
	HV509_Send(data);
}

/**
  * @brief Clear output state of HV509
  * @param  None
  * @retval None
  */
void HV509_Clear()
{
	HV509_Send(0x3FFC);//0xFFFF;
}
