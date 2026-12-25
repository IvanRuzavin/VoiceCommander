"""Record 20 s of background noise from the board's microphone: record_noise.py COM4 noise.npy
Keep quiet while it runs. Pass the file to train.py with --noise."""
import sys, time
import numpy as np, serial

with serial.Serial(sys.argv[1], 115200, timeout=1) as s:
    s.reset_input_buffer(); s.write(b'r'); print('recording 20 s, then about 1 minute of transfer', flush=True)
    end = time.time() + 40; line = b''
    while not line.startswith(b'record'):
        line = s.readline()
        if time.time() > end: sys.exit('no answer from the board')
    size = int(line.split()[1]); data = b''
    while len(data) < size:
        part = s.read(4096)
        if not part: sys.exit(f'transfer stopped at {len(data)} of {size} bytes')
        data += part
x = np.frombuffer(data, np.int16); np.save(sys.argv[2], x)
print(f'{len(x) / 16000:.0f} s, mean {x.mean():.1f}, rms {x.std():.1f}, peak {np.abs(x - x.mean()).max():.0f}')
