# VoiceCommander

An offline Russian voice assistant for the Renesas RA8M1. Say **«Эй, Сова»**, then a command: the board
recognizes it on its own, answers aloud through your speakers and controls the
[SoVa DigiFrame](https://github.com/IvanRuzavin/SoVa_DigiFrame) over Wi-Fi.

Speech never leaves the board. Only the resulting command (for example "show the weather") goes out.

## Commands

Start with **«Эй, Сова»** and wait for «Слушаю» (blue LED on). Then:

| Say | Answer | Effect |
|---|---|---|
| Рамка, включить / Рамка, выключить | Включаю. / Выключаю. | DigiFrame on / dark |
| Рамка, ярче / Рамка, тускнее | Делаю ярче. / Делаю тускнее. | brightness ±25% |
| Рамка, часы | Показываю часы. | clock |
| Рамка, погода | Показываю погоду. | weather |
| Рамка, воздух | Показываю воздух. | air quality |
| Рамка, сердце | Показываю сердце. | heart |
| Рамка, следующая картинка | Меняю картинку. | next picture |
| Помощь | says all commands | keeps listening |
| Отмена | Отменяю. | cancel |

Everything for the DigiFrame starts with «Рамка», so other devices can get names of their own later. A pause
after it is fine. Without any command it gives up after 5 s.

Button S1 does the same as the wake phrase. The board does not listen while it speaks. The green LED
follows on / off and brightness, so everything can be tried without a DigiFrame.

## How it works

```
2 microphones -> DA7218 codec -> I2S, 16 kHz -> log-mel spectrogram -> small CNN, every 60 ms -> command
                                                                                                  |-> spoken reply -> codec -> LINE OUT
                                                                                                  '-> WiFi ESP Click -> Firestore -> DigiFrame
```

- The network is a small temporal-convolution CNN that looks at the last 1.3 s of sound. It is plain C
  ([src/kws.c](src/kws.c)), vectorized by the compiler for the Cortex-M85's Helium unit.
- Replies are synthesized on the PC and stored in flash as 8-bit mu-law.
- HTTPS runs on the ESP module (AT firmware). It encrypts the connection but does not check the server's certificate.

## Hardware

- [VK-RA8M1](https://www.renesas.com/vk-ra8m1) voice kit: main board with the MIC board in J7
- Speakers or an amplifier on the kit's audio output
- Optional: MikroE WiFi ESP Click (ESP8266, AT firmware 2.x) on the PMOD connector J5:

| WiFi ESP Click | J5 pin | MCU |
|---|---|---|
| TX | 3 | P408 (RXD) |
| RX | 2 | P409 (TXD) |
| GND | 5 | |
| 3.3V | 6 | |
| RST | 8 | |
| CS (module enable) | 9 | |

J5 pins 1 to 6 are one row and 7 to 12 the other. The click is powered with **3.3 V**.

## Build

The project uses the **Mikrobus Embedded** VS Code extension.

1. Open the folder and apply the setup *RA8M1 Voice User Demonstration Kit - R7FA8M1AHECBD*. It adds the
   mikroSDK and startup code, which are not part of this repository.
2. Check that `VALUE_SYSTEM_PLLCCR` in `mikroe/config/core_header.h` is still `0x4F01`. This board has a
   24 MHz crystal; the setup's default `0x5F01` is for 20 MHz and would run the chip at 576 MHz instead of 480.
3. Copy `src/secrets.example.h` to `src/secrets.h` and fill in your Wi-Fi.
4. Build and flash. The log is on the kit's USB serial port, 115200 baud.

`src/secrets.h` is git-ignored, but its contents end up in the firmware: do not share your `.elf` or `.hex`.

### DigiFrame account

The board writes the same Firestore document as the SoVa app, with an account of its own:

1. Firebase console, Authentication: add an e-mail/password user for the board.
2. Allow that user to write `digiframe/control` in the app's `firestore.rules`, and publish the rules.
3. Put the project id, API key, e-mail and password in `src/secrets.h`.

With an empty e-mail the DigiFrame part is off and everything else works.

## Training your own words

The words are in [tools/words.py](tools/words.py). The tools need Python with `numpy`, `torch`, `soundfile`,
`soxr`, `onnxruntime`, `piper-tts` and `pyserial`. Each script explains its arguments and downloads at the top.

| Script | Does |
|---|---|
| `synthesize.py` | speaks the vocabulary with several hundred synthetic voices |
| `record_voice.py` | optional: records your own voice through the board |
| `record_noise.py` | records the background noise of your room through the board |
| `dataset.py` | combines these with real speech from public datasets |
| `train.py` | trains the network and writes `src/kws_model.h` |
| `make_replies.py` | speaks the replies and writes `src/replies.h` |

## Credits

- [Multilingual Spoken Words Corpus](https://mlcommons.org/datasets/multilingual-spoken-words/) (CC BY 4.0) and
  [Google Speech Commands](https://arxiv.org/abs/1804.03209) (CC BY 4.0): training data
- [Piper](https://github.com/rhasspy/piper) and its [voices](https://huggingface.co/rhasspy/piper-voices): synthetic
  training speech. The replies use the *natasha* voice, made from SOVA TTS data (CC BY 4.0)
