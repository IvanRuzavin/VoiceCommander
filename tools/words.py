"""The vocabulary. Edit here, then run synthesize.py, dataset.py, train.py and make_replies.py."""
# class name in the firmware -> what people say
COMMANDS = {
    'ey_sova':    ['эй, сова', 'эй сова', 'эй! сова!'],
    'vklyuchit':  ['включить', 'включи'],
    'vyklyuchit': ['выключить', 'выключи'],
    'yarche':     ['ярче'],
    'tusknee':    ['тускнее'],
    'otmena':     ['отмена'],
    'chasy':      ['часы'],
    'pogoda':     ['погода'],
    'vozdukh':    ['воздух'],
    'kartinka':   ['картинка', 'следующая картинка'],
    'serdtse':    ['сердце'],
    'ramka':      ['рамка'],
    'pomoshch':   ['помощь'],
}
# Commands for the DigiFrame are said as "рамка, <word>". Fluent phrases are training material for the word.
LEAD = 'рамка'
FRAME = ['vklyuchit', 'vyklyuchit', 'yarche', 'tusknee', 'chasy', 'pogoda', 'vozdukh', 'kartinka', 'serdtse']
PHRASES = [(c, f'{LEAD}, {t}') for c in FRAME for t in COMMANDS[c][::-1][:1 if c == 'kartinka' else 2]]
# Sound similar and must be ignored.
LOOKALIKES = ['сова', 'эй', 'слова', 'эй, слова', 'снова', 'эй, снова', 'эй, собака', 'совет', 'эй, слава', 'готова',
              'здорова', 'а слова', 'не слова', 'ключи', 'ключ', 'исключить', 'получить', 'выучить', 'включил', 'выключатель',
              'ярко', 'ярость', 'арка', 'яркий', 'тускло', 'тусклый', 'вкуснее', 'яснее', 'смена', 'измена', 'замена',
              'отмечено', 'перемена', 'эй, саша', 'эй, слушай', 'эй, алиса', 'привет', 'хорошо', 'час', 'часто', 'весы', 'усы', 'погоди', 'природа', 'порода', 'отдых', 'возраст', 'карта',
              'корзинка', 'картина', 'солнце', 'сердито', 'середина', 'новая', 'всё равно',
              'рама', 'лампа', 'мамка', 'ранка', 'марка', 'ярмарка', 'помочь', 'полночь', 'помощник', 'мощь', 'следующая', 'следующий', 'команда']
CLASSES = list(COMMANDS) + ['_other', '_silence']
