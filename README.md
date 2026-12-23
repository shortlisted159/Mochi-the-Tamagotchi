# Mochi

A small, cute desk pet that lives on an **M5Stack CoreS3 / CoreS3 Lite**. Mochi has big expressive eyes, talks in a baby-robot voice, understands spoken commands (offline, on the cube itself), takes baths, eats snacks, dances, plays internet radio with its headphones on, and keeps your timers, alarms, to-dos and birthdays. A phone app on your home Wi-Fi lets you look after it from your phone.

| Bath time | Snack time | Music time |
| :---: | :---: | :---: |
| ![Bath time](media/bath-time.gif) | ![Snack time](media/snack-time.gif) | ![Music time](media/music-time.gif) |

**Faces:** kitten (left) and bun (right). Pick one in the phone app under Look > Face.

![Mochi's faces](media/faces.gif)

## What Mochi does

**On the cube**
- Stroke the screen for love and a purr. Tap to boop (3+ taps make it giggle, 7+ and it says "hey, stop poking me!").
- Shake it and it gets dizzy. Tilt it and the eyes slide.
- Hold a finger on the screen for 1 second to open the menu: needs (hunger, energy, happy, clean), volume, brightness, Feed, Clean, Nap, Play, Clock, To-do, Focus, Talk, and Phone app / Set up Wi-Fi.
- Dark room or late night: it falls asleep. Left alone for a while: a calm clock face.
- Feed it for a snack scene (rice ball or cookie, with bites and crumbs). Clean it for a bath scene (shower, bubbles, a shake).
- Play: rock-paper-scissors, a reflex game, a magic 8-ball, and Music (your own songs or internet radio, with headphones and a little dance).
- Timers, a 25 + 5 focus timer, a daily alarm, water and stretch reminders, birthday reminders.
- Nearly 30 emotions, from happy and shy to smug, dizzy and crying.

**Little habits**
- Pass your hand quickly over the sensor under the screen: that's a pat, and it purrs. Hold your hand there and it listens instead.
- Turn it upside down and it complains until you turn it back. Then it says thank you.
- After a night's sleep it says good morning once, when light comes into the room. A dark bedroom stays quiet until 11.
- Left alone for two hours in the daytime it calls out, three times a day at most (`LONELY_MS` in `mochi.ino`).
- On clear days, now and then, sunglasses.

**Voice commands** (hold your hand in front of Mochi's chin, or menu > Talk, and wait for "yes?")

| Say | Mochi |
| --- | --- |
| "time to eat", "have a snack" | snack scene |
| "take a bath", "bath time" | bath scene |
| "go to sleep", "good night" / "wake up", "good morning" | sleeps / wakes |
| "play my songs", "play the radio", "next song", "stop the music" | songs from the SD card, internet radio |
| "dance", "show me your moves" | dances |
| "what time is it", "how is the weather" | clock, weather |
| "set a timer for ten minutes" (1, 3, 5, 10, 15, 20, 30), "cancel the timer" | timer |
| "start focus", "help me focus" | 25-minute focus timer |
| "play a game", "rock paper scissors", "magic eight ball", "reflex game" | games |
| "show my list" | to-do list |
| "love you", "good job", "you are cute", "how are you", "hello mochi" | chats back |
| "wink at me", "tickle tickle" | wink, giggles |
| "volume up", "be quiet", "never mind" | volume, cancel |

Recognition uses Espressif's ESP-SR (WakeNet9 + MultiNet7 English) and runs entirely on the cube: no internet, no account, nothing sent anywhere. Speak clearly from about an arm's length away.

**AI chat**: with Wi-Fi and a Groq key (see AI keys below), say anything that isn't a command, like "I had such a long day". Mochi thinks for a moment ("hmm, let me think"), then answers out loud in character, with a feeling in its voice, natural pauses and stretched words ("Hmmmm... how was your day??"). Its mood and needs change with the conversation, it remembers the last few things you said, and if you ask it to eat, bathe, nap, dance, play music or set a timer, it does. A tap stops it. Free Groq accounts allow about 100 replies a day; after that Mochi says it's all talked out.

**Things to ask in your own words** (AI chat has to be on):

| Say | Mochi |
| --- | --- |
| "add milk and eggs to my list", "tick off the milk", "what's on my list?" | to-do list, read out by the cube itself |
| "add gym to my list at 6 pm", "remind me about the gym at 7", "make it an alarm" | a to-do with a time: a reminder, or an alarm that rings until you tap |
| "remind me at 5 to call mom", "every day at 9, vitamins", "in 20 minutes, check the oven" | reminders, shown and spoken; one that came while Mochi was off is told later |
| "set a timer for 7 minutes", "wake me at 6:45 tomorrow", "alarm at 5 to leave for the airport", "wake me at 7 every day" | timers of any length, one-time and daily alarms |
| "remember that my sister is called Mia", "forget that", "what do you know about me?" | notes about you |
| "play Clair de Lune", "next", "stop the music" | your songs, by name |
| "who won the match today?", "any news about ISRO?" | looks it up on the web and tells you |
| "ask me about studying at 10 every evening", "I finished session 5", "I'm starting now" | a study check-in that keeps count |

Chores get a quick answer in Mochi's own recorded voice (under a second after your words are understood) and don't use up a spoken reply. After a reply Mochi listens again, so you can just keep talking; say nothing, or "bye", and it stops. In the morning it says the weather and what's on your list. Both can be turned off in the phone app under Memory.

**Your own songs**: put a microSD card (FAT32, up to 32 GB) in the cube. Then add `.mp3` files from your phone (phone app > Songs), from a direct link, or by copying them into the card's `songs` folder on a computer. Songs from Spotify, Apple Music or YouTube Music are locked and won't play. `extras/songs/` has three little music-box tunes to start with. Without a card the radio still works.

**No making things up:** the AI never gets to say what is on your list (the cube reads it out), and when it answers a question about the world from memory, or says it looked something up when it didn't, Mochi throws that away and really looks.

**Live questions** use the web search built into Groq's GPT-OSS models. If that isn't available or is used up for now, Mochi reads the headlines of Google News (no key needed) and answers from those. `NEWS_COUNTRY` in `mochi.ino` says whose news to look at first. An answer from the web can never make Mochi do anything, only say it.

**Night study check-in** (off until you turn it on, in the phone app under Memory or by asking): once an evening Mochi asks how studying is going and listens. It asks once more half an hour later if there's no answer, then lets it go. Say you're about to start and it asks again in an hour. A night counts until 7 in the morning, and the whole log is kept on the card in `mochi/study.csv`.

**What Mochi remembers** is plain text on the card (`mochi/memory.txt`, one thing per line), or inside the cube when there is no card. See, add and remove notes in the phone app under Memory. They are sent to Groq with your question when you chat. Mochi only notes things you ask it to.

**Wi-Fi, with no typing into code**: the first time, Mochi opens its own Wi-Fi called `Mochi-setup` and shows a code on its screen. Scan the code with your phone camera to join it, a page opens, pick your home Wi-Fi and type its password there. Mochi remembers it. To change it later: menu > Phone app > Change Wi-Fi. If Mochi can't reach its Wi-Fi for 25 seconds, it opens `Mochi-setup` again by itself.

**AI keys**: on the same setup page (or the phone app's "Wi-Fi and AI keys" link), paste a free [Groq key](https://console.groq.com/keys) for voice and chat and a free [Gemini key](https://aistudio.google.com/apikey) for the camera. Mochi keeps them, checks that they work, and the page only ever shows their last 4 characters.

**Phone app**: hold the screen for the menu and tap **Phone app** (top right). Mochi shows a code to scan and its address, like `http://192.168.1.23` (or try `http://mochi.local`). Your phone has to be on the same Wi-Fi. From the app: feed, clean, nap, play, music, emotions, timers, alarm, reminders, to-dos, birthdays, eye colour and shape, and sending Mochi a message.

## Folders

| Folder | What is in it |
| --- | --- |
| `firmware/mochi/` | The Mochi sketch: `mochi.ino`, its faces (`mochi_face.h`), AI chat (`mochi_chat.h`), the SD card and songs (`mochi_card.h`), what it remembers (`mochi_memory.h`), its Wi-Fi and AI keys page (`mochi_setup_page.h`), its four voices (`src/voices/`), the radio audio output, and `partitions.csv` |
| `firmware/mochi_ears_setup/` | A one-time sketch that puts the speech models on the cube |
| `voice/` | How Mochi's voice was made: neural text-to-speech reshaped into a baby-robot voice |
| `simulator/` | A desktop simulator that runs the firmware without the cube, with scripted checks |
| `extras/mochi-voice-picker.html` | A page to compare the four voices |
| `extras/mochi-sound-board.html` | A page that plays every Mochi sound, to listen to them all |
| `extras/songs/` | Three public-domain tunes as a little music box, made for Mochi |
| `media/` | GIFs and screenshots from the simulator |

## Put Mochi on the cube

You need an M5Stack CoreS3 or CoreS3 Lite and a USB-C cable. No soldering.

1. **Arduino IDE 2** (tested with 2.3.11). In **Settings**, add this to *Additional boards manager URLs*:
   `https://espressif.github.io/arduino-esp32/package_esp32_index.json`
2. **Boards Manager**: install **esp32 by Espressif Systems** (tested with 3.3.12).
3. **Library Manager**: install **M5Unified** (pulls in **M5GFX**; tested with 0.3.1) and **ESP8266Audio by Earle F. Philhower** (tested with 2.4.3).
4. **Tools > Board > esp32 > M5CoreS3**, and pick the cube's port under **Tools > Port**.
5. **Once only, the speech models** ("Mochi's ears"): open `firmware/mochi_ears_setup`, set **Tools > Partition Scheme > ESP SR 16M (3MB APP/6MB SPIFFS/3.9MB MODEL)**, and upload. The screen says "Mochi's ears are ready!". You never need this again unless the cube's flash is fully erased.
6. **Mochi**: open `firmware/mochi/mochi.ino`, set **Tools > Partition Scheme > Custom** (it uses `partitions.csv` next to the sketch), and upload. Keep "Custom" for every later upload.

**Your settings** are at the top of `mochi.ino`:
- `WIFI_NAME`, `WIFI_PASS`: optional. Leave them empty and set up Wi-Fi from your phone instead (see above). The ESP32-S3 only sees 2.4 GHz Wi-Fi.
- `TIMEZONE`, `WEATHER_LAT`, `WEATHER_LON`: your time zone and city, for the clock and weather.
- `MOCHI_VOICE`: 0 classic, 1 toddler, 2 soft, 3 bouncy.
- `OWNER_NAME`: your name, so Mochi can use it when it chats.
- `CHAT_VOICE`, `CHAT_PITCH`: the Groq voice for chat replies (`autumn`, `diana`, `hannah`, `austin`, `daniel`, `troy`) and how much smaller and higher Mochi makes it (1.3 by default; 1.0 leaves it as it is).
- `S`: face size.
- `STATIONS`: radio stations (any `http://` MP3 stream).

Do not commit your Wi-Fi password if you fork this repo.

## Simulator

```
cd simulator
make          # builds the firmware against stand-in libraries and runs the checks
make night    # an overnight run: sleep, alarm, reminders
```

It needs only `g++` (C++17). The checks cover taps, the menu, games, sounds, the bath, snack and music scenes, the voice-command flow, Wi-Fi setup (hotspot, setup page, wrong and right passwords, the phone app screen), the AI keys, and AI chat against a pretend Groq (commands vs chat, thinking, speaking, moods, daily limits, a wrong key, the voice effect).

**Serial monitor** (115200 baud) shows what Mochi is doing: `[wifi] ...` lines say which network it is joining, why a join failed, and the phone app's address; `[ears] ...` says whether voice commands are ready; `[keys] ...` says whether the AI keys work.

## Voice

Mochi has four voices. Compare them in `extras/mochi-voice-picker.html` (download it and open it in a browser), then change `MOCHI_VOICE` at the top of `mochi.ino` and upload.

| Number | Voice | Sounds like |
| --- | --- | --- |
| 0 | classic | The original baby robot |
| 1 | toddler | Softer and rounder, little-kid words, no robot sounds |
| 2 | soft | The lowest and breathiest |
| 3 | bouncy | Bright and playful, a hint of robot |

## How AI chat works

`firmware/mochi/mochi_chat.h`, all on the cube, no helper computer:

1. While Mochi listens, the offline recognizer looks for a command and the same audio is kept in memory. A command runs at once. Otherwise Mochi waits until you stop talking.
2. The recording goes to Groq's Whisper (`whisper-large-v3-turbo`) to become text.
3. `openai/gpt-oss-120b` (or `gpt-oss-20b` when the first is used up for the day) writes one short spoken line as JSON: the line, a mood, changes to Mochi's needs and an optional action. The prompt carries Mochi's needs, the time, the weather and the last few lines, and asks for a feeling in brackets, fillers, stretched words, `...` pauses and `??`.
   Things to do come back as a small list in the same JSON (`{"a": "todo_add", "what": "buy milk"}`), and the cube does them itself and says so if it can't.
4. The line is tidied for the voice (feeling first, at most two `?` or `!`, under 200 characters) and spoken by Groq's Orpheus voice.
5. The cube stretches the audio 1.3x longer without changing its pitch (WSOLA), then plays it 1.3x faster: the voice comes out smaller and higher, and every pause and stretch keeps its length. The mouth follows the loudness.

Keys: `groqKey()` and `geminiKey()` return the keys pasted on the setup page. For development you can instead put `#define GROQ_API_KEY "gsk_..."` and `#define GEMINI_API_KEY "AIza..."` in `firmware/mochi/secrets.h`; keys pasted on the phone win. Git ignores `secrets.h`, so keys stay off GitHub. The serial monitor shows `[chat] heard: ...` and `[chat] says: ...` for each reply.

**Testing without speaking:** in the serial monitor type `say how was your day` and Mochi answers as if it had heard you. `net` shows the Wi-Fi signal and free memory. Groq's voice needs its terms accepted once at https://console.groq.com/playground?model=canopylabs/orpheus-v1-english (Mochi's screen says so if they are missing).

Also `card`, `songs [name]`, `next`, `stop`, `get <link to an .mp3>`, `notes`, `note one | two`, `forget one`, `music`, `lists`, `brief`, `study now` and `look news` / `look web`.

**Speed:** one secure connection is opened while you are still talking and kept for all three steps. That took a typed test from about 6 seconds to about 2 or 3 before Mochi speaks.

**One set of wires:** the SD card and the screen share their wires inside the CoreS3, so everything that draws or touches the card takes `WireLock` first.

**Memory:** secure connections need about 45 KB each, which does not fit next to the speech recognizer in the fast memory, so `tlsMemInit()` puts their buffers in PSRAM.

## How the voice was made

See [`voice/README.md`](voice/README.md). In short: [Kokoro-82M](https://huggingface.co/hexgrad/Kokoro-82M) speaks each line, the [WORLD vocoder](https://github.com/mmorise/World) (via `pyworld`) makes it smaller, rounder and bouncier, and the result is stored in the firmware as 16 kHz 8-bit mu-law clips.

## Credits

- [M5Unified and M5GFX](https://github.com/m5stack/M5Unified) by M5Stack (MIT). `firmware/mochi/AudioOutputM5Speaker.h` is copied from the M5Unified examples, with its license.
- [ESP8266Audio](https://github.com/earlephilhower/ESP8266Audio) by Earle F. Philhower (GPL-3.0), installed from the Library Manager, not included here.
- Chat runs on [Groq](https://groq.com): Whisper, GPT-OSS and Canopy Labs' Orpheus voice.
- [ESP-SR](https://github.com/espressif/esp-sr) and the [Arduino core for ESP32](https://github.com/espressif/arduino-esp32) by Espressif.
- Mochi's voice was generated with [Kokoro-82M](https://huggingface.co/hexgrad/Kokoro-82M) (Apache-2.0) through [kokoro-onnx](https://github.com/thewh1teagle/kokoro-onnx), and reshaped with [WORLD](https://github.com/mmorise/World).
- Radio streams by [SomaFM](https://somafm.com), [Radio Paradise](https://radioparadise.com), [181.fm](https://181.fm) and [FIP](https://www.radiofrance.fr/fip). Weather from [Open-Meteo](https://open-meteo.com).
