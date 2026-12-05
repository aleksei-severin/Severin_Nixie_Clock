# Перезапуск часов с передачей точного текущего времени (для OpenOCD).
#
# Подключается через -f и добавляет команду nixie_reset_with_time: программный
# сброс с остановкой, запись местного времени компьютера в первые 16 байт ОЗУ
# (prog_time в main.c), запуск часов. На программный сброс прошивка записывает
# это время в DS3231 (Set_Default() в main.c). Пример — задачи «Прошить: ST-Link
# (OpenOCD)» и «Перезапустить часы (ST-Link)» в .vscode/tasks.json.
#
# Ядро запускается с таким расчётом, чтобы прошивка дошла до записи секунд в
# DS3231 ровно в начале секунды: в DS3231 попадает целая секунда, без отставания
# на её долю и на время сборки и прошивки.

# Сколько миллисекунд проходит от запуска ядра до записи секунд в DS3231:
# запуск кварца, три HAL_Delay(10) при сбросе I2C1 и остальная инициализация
# в main() до Set_Default(). Оценка по коду. Если сразу после прошивки часы
# спешат, уменьшите; если отстают, увеличьте.
set NIXIE_START_MS 40

# Адрес prog_time (секция .prog_time в STM32F103C8Tx_FLASH.ld) и метка "TIME"
set NIXIE_PROG_TIME 0x20000000
set NIXIE_MAGIC     0x54494D45

# Регистр DEMCR ядра Cortex-M3, бит VC_CORERESET — остановка на векторе сброса
set NIXIE_DEMCR        0xE000EDFC
set NIXIE_VC_CORERESET 0x00000001

proc nixie_reset_with_time {} {
	global NIXIE_START_MS NIXIE_PROG_TIME NIXIE_MAGIC NIXIE_DEMCR NIXIE_VC_CORERESET

	# Программный сброс (флаг SFTRSTF) с остановкой на первой команде:
	# стартовый код ещё не выполнялся, ОЗУ можно заполнить спокойно.
	reset halt

	# Секунда, которую запишем, и момент запуска ядра под неё
	# (не раньше чем через 100 мс: запас на запись в ОЗУ через ST-Link).
	set now   [clock milliseconds]
	set sec   [expr {($now + $NIXIE_START_MS + 100) / 1000 + 1}]
	set start [expr {$sec * 1000 - $NIXIE_START_MS}]

	# Местное время в BCD: 0xYYYYMMDD и 0x00HHMMSS (цифры десятичные, запись шестнадцатеричная)
	set date  [clock format $sec -format {0x%Y%m%d}]
	set time  [clock format $sec -format {0x%H%M%S}]
	set check [expr {$NIXIE_MAGIC ^ $date ^ $time}]

	mww [expr {$NIXIE_PROG_TIME + 4}]  $date
	mww [expr {$NIXIE_PROG_TIME + 8}]  $time
	mww [expr {$NIXIE_PROG_TIME + 12}] $check
	mww $NIXIE_PROG_TIME $NIXIE_MAGIC

	# reset halt включил остановку на векторе сброса. Этот бит переживает любой
	# сброс, кроме отключения питания: оставленный, он остановил бы ядро при
	# следующем сбросе (сторожевым таймером, кнопкой), пока ST-Link подключён.
	mww $NIXIE_DEMCR [expr {[mrw $NIXIE_DEMCR] & ~$NIXIE_VC_CORERESET}]

	# sleep в Windows промахивается на 10–15 мс: спим с запасом, остаток выжидаем в цикле
	set left [expr {$start - [clock milliseconds] - 25}]
	if {$left > 0} { sleep $left }
	while {[clock milliseconds] < $start} {}

	resume
	echo "Nixie: clock started, time [clock format $sec -format {%d.%m.%Y %H:%M:%S}]"
}
