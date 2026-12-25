"""
Speak the replies and convert them to src/replies.h: python make_replies.py <voice.onnx>
Default voice: ru_RU-natasha-medium (huggingface.co/rhasspy/piper-voices; SOVA TTS data, CC BY 4.0).
Edit the texts, run this script, rebuild.
"""
import os, sys, tempfile, wave
import numpy as np, soxr
from piper_tts.config import SynthesisConfig
from piper_tts.voice import PiperVoice
import pack_replies

REPLIES = {
    'ready': 'Привет! Я готова. Скажи: Эй, Сова!', 'yes': 'Слушаю.', 'light_on': 'Включаю.', 'light_off': 'Выключаю.',
    'brighter': 'Делаю ярче.', 'dimmer': 'Делаю тускнее.', 'okay': 'Отменяю.', 'sorry': 'Я не поняла.',
    'clock': 'Показываю часы.', 'weather': 'Показываю погоду.', 'air': 'Показываю воздух.', 'heart': 'Показываю сердце.',
    'picture': 'Меняю картинку.', 'offline': 'Нет связи с рамкой.',
    'help': 'Сначала скажи: рамка. А потом: включить, выключить, ярче, тускнее, часы, погода, воздух, сердце, или следующая картинка. '
            'Например: рамка, часы. Чтобы отменить, скажи: отмена.',
}
voice = PiperVoice.load(sys.argv[1]); folder = tempfile.mkdtemp()
for name, text in REPLIES.items():
    a = np.concatenate([np.asarray(c.audio_float_array).ravel() for c in voice.synthesize(text, SynthesisConfig(length_scale=1.05))])
    a = soxr.resample(a.astype(np.float32), voice.config.sample_rate, 16000)
    with wave.open(f'{folder}/{name}.wav', 'wb') as w:
        w.setnchannels(1); w.setsampwidth(2); w.setframerate(16000); w.writeframes((a / np.abs(a).max() * 30000).astype(np.int16).tobytes())
pack_replies.pack(folder, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'src', 'replies.h'), list(REPLIES))
