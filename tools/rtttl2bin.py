#!/usr/bin/env python3
"""Переводит мелодии часов из текстового RTTTL в компактный двоичный формат.

    python tools/rtttl2bin.py melodies/melodies.txt MyLibs/notes.h Src/melodies.c Inc/melodies.h

Запускается автоматически при сборке (см. CMakeLists.txt), так что после правки
melodies/melodies.txt достаточно пересобрать проект.

Формат описан в MyLibs/melody.h: заголовок, таблица длительностей мелодии и по
одному байту на ноту (3 бита длительности и 5 бит высоты). Мелодии, которым не
хватает 8 длительностей или 31 полутона, хранятся по 2 байта на ноту.

Разбор строки RTTTL в точности повторяет прежнюю функцию rtttl_convert() из
прошивки, вместе с её особенностями (неизвестная буква ноты — пауза, «#» после
паузы даёт ноту до, октавы 0–3 означают 4–7 и т. д.). Поэтому мелодии звучат
так же, как раньше, вплоть до периода таймера и числа периодов каждой ноты.
"""
import re
import sys

SECTIONS = ('song', 'song_sys', 'pause_sys')
PREFIX = {'song': 'song', 'song_sys': 'sys', 'pause_sys': 'pause'}
COUNT_MACRO = {'song': 'SONG_COUNT', 'song_sys': 'SONG_SYS_COUNT', 'pause_sys': 'PAUSE_SYS_COUNT'}
SONG_MAX = 100              # номер мелодии выводится двумя лампами: 0..99
SYS_OCTAVE = 2              # сдвиг октавы системных звуков, как SYS_OCTAVE в Inc/main.h
# С какими сдвигами октавы проверять ноты: у мелодий будильника октаву выбирают в меню,
# системные звуки играются только с SYS_OCTAVE, паузы — со сдвигом 0
CHECK_OCTAVES = {'song': (0, 1, 2), 'song_sys': (SYS_OCTAVE,), 'pause_sys': (0,)}
OLD_PLAYER_MAX_NOTES = 499  # в старом плеере массивы были на 500 элементов (с меткой конца)

U32 = 0xFFFFFFFF
U16 = 0xFFFF
PAUSE_TONE = 3777           # так старый плеер помечал паузу (MELODY_PAUSE_TONE)
FLAG_WIDE = 0x01            # 2 байта на ноту (MELODY_FLAG_WIDE)
NOTE_LETTERS = {ord('c'): 1, ord('d'): 3, ord('e'): 5, ord('f'): 6,
                ord('g'): 8, ord('a'): 10, ord('b'): 12}


class MelodyError(Exception):
    pass


class Melody:
    def __init__(self, text, title, line):
        self.text, self.title, self.line = text, title, line
        self.notes = []     # (note, scale, duration_ms), как в rtttl_convert()
        self.blob = b''
        self.wide = False


# ---------------------------------------------------------------------------
# Чтение melodies.txt
# ---------------------------------------------------------------------------
def looks_like_rtttl(comment):
    return comment.startswith('"') or re.search(r':[dob]=', comment) is not None


def read_melodies(path):
    tables = {name: [] for name in SECTIONS}
    current, comments = None, []
    # utf-8-sig: Блокнот Windows может сохранить файл с меткой BOM в начале
    with open(path, encoding='utf-8-sig') as f:
        for lineno, raw in enumerate(f, 1):
            line = raw.strip()
            if not line:
                continue
            if line.startswith('#'):
                comments.append(line[1:].strip())
                continue
            m = re.fullmatch(r'\[(\w+)\]', line)
            if m:
                current = m.group(1)
                if current not in tables:
                    raise MelodyError(f'{path}:{lineno}: неизвестный раздел [{current}], '
                                      f'допустимы: {", ".join(SECTIONS)}')
                comments = []
                continue
            if current is None:
                raise MelodyError(f'{path}:{lineno}: мелодия до первого раздела [song]')
            if any(ord(c) < 32 or ord(c) > 126 for c in line):
                raise MelodyError(f'{path}:{lineno}: в мелодии допустимы только латинские '
                                  f'буквы, цифры и знаки ASCII')
            titles = [c for c in comments if c and not looks_like_rtttl(c)]
            tables[current].append(Melody(line, titles[-1] if titles else '', lineno))
            comments = []
    return tables


# ---------------------------------------------------------------------------
# Разбор RTTTL — построчная копия rtttl_convert() из старой прошивки
# ---------------------------------------------------------------------------
def isdigit(c):
    return 48 <= c <= 57


def parse_rtttl(text):
    """Возвращает ноты (note, scale, duration_ms): note 0 — пауза, 1..13 — нота
    (c = 1 ... b = 12, b# = 13), scale — октава без сдвига, duration — мс."""
    b = text.encode('ascii')
    size = len(b)

    def rd(i):                  # за концом строки в C лежит нулевой байт
        return b[i] if i < size else 0

    if b':' not in b:
        raise MelodyError('нет двоеточия после имени мелодии')
    p = 0
    while rd(p) != ord(':'):
        p += 1
    p += 1

    default_dur, default_oct, bpm = 4, 6, 63
    if rd(p) == ord('d'):
        p += 2
        num = 0
        while isdigit(rd(p)):
            num = (num * 10 + rd(p) - 48) & U32
            p += 1
        if num > 0:
            default_dur = num & 0xFF        # uint8_t default_dur
        p += 1
    if rd(p) == ord('o'):
        p += 2
        num = (rd(p) - 48) & U32
        p += 1
        if 3 <= num <= 7:
            default_oct = num
        p += 1
    if rd(p) == ord('b'):
        p += 2
        num = 0
        while isdigit(rd(p)):
            num = (num * 10 + rd(p) - 48) & U32
            p += 1
        bpm = num
        p += 1
    if bpm == 0:
        raise MelodyError('темп b=0')
    wholenote = 60000 // bpm

    notes = []
    while p < size:
        if rd(p) == ord(' '):
            p += 1
        num = 0
        while isdigit(rd(p)):
            num = (num * 10 + rd(p) - 48) & U32
            p += 1
        div = num if num else default_dur
        if div == 0:
            raise MelodyError('длительность ноты 0')
        duration = wholenote // div

        note = NOTE_LETTERS.get(rd(p), 0)
        p += 1
        if rd(p) == ord('_'):
            p += 1
        if rd(p) == ord('#'):
            note += 1
            p += 1
        if rd(p) == ord('.'):
            duration += duration // 2
            p += 1
        if rd(p) == ord(';'):
            duration += duration
            p += 1
        if rd(p) == ord('&'):
            duration += duration + duration // 2
            p += 1
        duration &= U32

        if isdigit(rd(p)):
            scale = rd(p) - 48
            if scale < 4:
                scale += 4
            p += 1
        else:
            scale = default_oct
        if rd(p) == ord(','):
            p += 1
        notes.append((note, scale, duration))
    return notes


# ---------------------------------------------------------------------------
# Как плеер считает период и число периодов ноты (MyLibs/melody.c)
# ---------------------------------------------------------------------------
def load_note_table(notes_h):
    with open(notes_h, encoding='utf-8', errors='replace') as f:
        values = dict(re.findall(r'#define\s+NOTE_(\w+)\s+(\d+)', f.read()))
    names = ('C', 'CS', 'D', 'DS', 'E', 'F', 'FS', 'G', 'GS', 'A', 'AS', 'B')
    table = [0]
    for octave in (4, 5, 6, 7):
        table += [int(values[f'{n}{octave}']) for n in names]
    table += [2 * int(values[f'{n}7']) for n in names]
    table.append(0)
    return table                        # как notes[] в MyLibs/melody.c


def note_timing(pitch, duration, octave, table):
    """(период, число периодов) или None при делении на ноль."""
    if pitch is None:
        tone = PAUSE_TONE
    else:
        idx = (pitch + 12 * min(octave, 2)) & U32
        div = table[60] if idx > 60 else table[idx]
        if div == 0:
            return None
        tone = (1000000 // div) & U16
    if tone == 0:
        return None
    return tone, (((duration * 1000) & U32) // tone) & U16


# ---------------------------------------------------------------------------
# Двоичный формат (описание — MyLibs/melody.h)
# ---------------------------------------------------------------------------
def to_pitches(notes):
    return [(None if note == 0 else (scale - 4) * 12 + note, dur) for note, scale, dur in notes]


def encode(seq):
    pitches = [p for p, _ in seq if p is not None]
    base = min(pitches) if pitches else 0
    span = max(pitches) - base + 1 if pitches else 0
    durs = sorted({d for _, d in seq})
    if durs and durs[-1] > U16:
        raise MelodyError(f'нота длиннее {U16} мс')
    if len(durs) > 255 or span > 255 or not -128 <= base <= 127 or len(seq) > U16:
        raise MelodyError('мелодия не помещается в формат (слишком много длительностей, '
                          'высот или нот)')
    wide = span > 31 or len(durs) > 8
    out = bytearray((FLAG_WIDE if wide else 0, base & 0xFF, len(durs),
                     len(seq) & 0xFF, len(seq) >> 8))
    for d in durs:
        out += bytes((d & 0xFF, d >> 8))
    index = {d: i for i, d in enumerate(durs)}
    for p, d in seq:
        h = 0 if p is None else p - base + 1
        if wide:
            out += bytes((h, index[d]))
        else:
            out.append(index[d] << 5 | h)
    return bytes(out), wide


def decode(blob):
    """Python-копия чтения нот в MyLibs/melody.c — для самопроверки."""
    flags, ndur = blob[0], blob[2]
    base = blob[1] - 256 if blob[1] > 127 else blob[1]
    n = blob[3] | blob[4] << 8
    durs = [blob[5 + 2 * i] | blob[6 + 2 * i] << 8 for i in range(ndur)]
    data = blob[5 + 2 * ndur:]
    if len(data) != n * (2 if flags & FLAG_WIDE else 1):
        raise MelodyError('самопроверка: неверная длина данных')
    seq = []
    for i in range(n):
        if flags & FLAG_WIDE:
            h, d = data[2 * i], data[2 * i + 1]
        else:
            h, d = data[i] & 0x1F, data[i] >> 5
        seq.append((None if h == 0 else base + h - 1, durs[d]))
    return seq


# ---------------------------------------------------------------------------
# Вывод
# ---------------------------------------------------------------------------
def c_comment(s):
    return s.replace('*/', '* /')


def write_c(path, header_name, tables):
    out = ['/*',
           ' * Мелодии в двоичном формате (см. MyLibs/melody.h).',
           ' * Файл создан tools/rtttl2bin.py из melodies/melodies.txt — не редактируйте его:',
           ' * правьте melodies.txt и пересоберите проект.',
           ' */',
           f'#include "{header_name}"',
           '']
    for name in SECTIONS:
        out.append(f'/* ---- [{name}] ---- */')
        for i, m in enumerate(tables[name]):
            var = f'{PREFIX[name]}_{i:02d}'
            fmt = ', 2 байта на ноту' if m.wide else ''
            title = f' {c_comment(m.title)}' if m.title else ''
            out.append(f'/* №{i}{title} (нот: {len(m.notes)}{fmt}) */')
            out.append(f'static const uint8_t {var}[{len(m.blob)}] = {{')
            for k in range(0, len(m.blob), 16):
                out.append('\t' + ', '.join(f'0x{b:02X}' for b in m.blob[k:k + 16]) + ',')
            out.append('};')
        out.append('')
    for name in SECTIONS:
        items = [f'{PREFIX[name]}_{i:02d}' for i in range(len(tables[name]))]
        out.append(f'const uint8_t * const {name}[{COUNT_MACRO[name]}] = {{')
        for k in range(0, len(items), 8):
            out.append('\t' + ', '.join(items[k:k + 8]) + ',')
        out.append('};')
        out.append('')
    with open(path, 'w', encoding='utf-8', newline='\n') as f:
        f.write('\n'.join(out))


def write_h(path, tables):
    out = ['/*',
           ' * Таблицы мелодий. Файл создан tools/rtttl2bin.py из melodies/melodies.txt —',
           ' * не редактируйте его: правьте melodies.txt и пересоберите проект.',
           ' */',
           '#ifndef MELODIES_H',
           '#define MELODIES_H',
           '',
           '#include <stdint.h>',
           '']
    for name in SECTIONS:
        out.append(f'#define {COUNT_MACRO[name]:<16}{len(tables[name])}')
    out.append('')
    for name in SECTIONS:
        out.append(f'extern const uint8_t * const {name}[{COUNT_MACRO[name]}];')
    out += ['', '#endif', '']
    with open(path, 'w', encoding='utf-8', newline='\n') as f:
        f.write('\n'.join(out))


def main(argv):
    # Сообщения генератора — по-русски. Без этого Python пишет их в кодировке системы
    # (на этом компьютере cp1252, в ней нет кириллицы), и при сборке из VS Code генератор
    # падал на первом же сообщении и останавливал всю сборку
    for stream in (sys.stdout, sys.stderr):
        stream.reconfigure(encoding='utf-8', errors='replace')
    if len(argv) != 5:
        print(__doc__.strip().split('\n\n')[1], file=sys.stderr)
        return 2
    src, notes_h, out_c, out_h = argv[1:]
    table = load_note_table(notes_h)
    try:
        tables = read_melodies(src)
    except MelodyError as e:
        print(f'{e}'.replace(': ', ': error: ', 1), file=sys.stderr)
        return 1

    errors = 0
    if len(tables['song']) > SONG_MAX:
        print(f'{src}:1: error: в разделе [song] {len(tables["song"])} мелодий, '
              f'а номер выводится двумя лампами: не больше {SONG_MAX}', file=sys.stderr)
        errors += 1

    for name in SECTIONS:
        for i, m in enumerate(tables[name]):
            where = f'{src}:{m.line}'
            try:
                m.notes = parse_rtttl(m.text)
                seq = to_pitches(m.notes)
                m.blob, m.wide = encode(seq)
                if decode(m.blob) != seq:
                    raise MelodyError('самопроверка: раскодированные ноты не совпали')
            except MelodyError as e:
                print(f'{where}: error: [{name}] №{i}: {e}', file=sys.stderr)
                errors += 1
                continue
            # Номер в комментарии («12 GolubojVagon») должен совпадать с настоящим:
            # именно такой сдвиг когда-то оставил часы без мелодии № 99
            num = re.match(r'(\d+)', m.title)
            if num and int(num.group(1)) != i:
                print(f'{where}: warning: [{name}] в комментарии указан №{num.group(1)}, '
                      f'а это мелодия №{i}', file=sys.stderr)
            if num:
                m.title = m.title[num.end():].lstrip(' -–—.')
            # Предупреждения о том, что плохо звучало бы и раньше. Системные звуки проверяем
            # только с их сдвигом октавы: со сдвигом 0 нот третьей октавы просто нет в таблице,
            # и раньше это давало ложные предупреждения
            problems = set()
            for octave in CHECK_OCTAVES[name]:
                for p, d in seq:
                    t = note_timing(p, d, octave, table)
                    if t is None:
                        problems.add('деление на ноль при расчёте ноты (o=3 и нота b без октавы?)')
                    elif t[1] == 0:
                        problems.add('нота короче одного периода: воспроизведение остановится')
            if len(seq) > OLD_PLAYER_MAX_NOTES:
                problems.add(f'{len(seq)} нот: старый плеер вмещал {OLD_PLAYER_MAX_NOTES}, '
                             f'новый играет все')
            for text in sorted(problems):
                print(f'{where}: warning: [{name}] №{i}: {text}', file=sys.stderr)
    if errors:
        return 1

    write_c(out_c, 'melodies.h', tables)
    write_h(out_h, tables)

    total = sum(len(m.blob) for name in SECTIONS for m in tables[name])
    text = sum(len(m.text) + 1 for name in SECTIONS for m in tables[name])
    wide = sum(m.wide for name in SECTIONS for m in tables[name])
    counts = ', '.join(f'{name} {len(tables[name])}' for name in SECTIONS)
    print(f'Мелодии: {counts}; {total} байт вместо {text} байт текста RTTTL '
          f'(по 2 байта на ноту: {wide})')
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv))
