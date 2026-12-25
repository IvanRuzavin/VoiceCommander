"""
Record your voice for training: record_voice.py COM4 <folder> [name]
Goes through all commands. For each one, repeat the word with a short pause (about 1 s)
for as long as the blue LED is on (20 s), then wait about a minute for the transfer.
"""
import os, sys, time
import numpy as np, serial
from words import COMMANDS

sys.stdout.reconfigure(encoding='utf8'); port, folder = sys.argv[1:3]; who = sys.argv[3] if len(sys.argv) > 3 else 'me'
os.makedirs(folder, exist_ok=True)
with serial.Serial(port, 115200, timeout=1) as s:
    for k, (name, texts) in enumerate(COMMANDS.items()):
        input(f'\n[{k + 1}/{len(COMMANDS)}] Press Enter, then repeat "{texts[0]}" while the blue LED is on. Vary distance and loudness. ')
        s.reset_input_buffer(); s.write(b'r'); print('SPEAK', flush=True); line = b''; end = time.time() + 40
        while not line.startswith(b'record'):
            line = s.readline()
            if time.time() > end: sys.exit('no answer from the board')
        size = int(line.split()[1]); data = b''
        while len(data) < size:
            part = s.read(8192)
            if not part: sys.exit('transfer stopped')
            data += part; print(f'\rtransfer {100 * len(data) // size}%', end='', flush=True)
        x = np.frombuffer(data, np.int16); np.save(f'{folder}/{name}-{who}{int(time.time())}.npy', x)
        print(f'\nsaved, peak {np.abs(x).max()}' + ('  TOO LOUD, step back a little' if np.abs(x).max() > 32000 else ''))
print('Done. Rebuild the set with dataset.py --own', folder)
