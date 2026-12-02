#include "i18n.h"
#include "audio.h"
#include "ac97.h"
#include "kernel.h"
#include "process_manager.h"
namespace {
enum class Output { Off, Speaker, Ac97 };
Output output = Output::Off;
AudioMixer mixer;
void *wave_copy;
uint64_t speaker_until, watchdog_tick;
bool speaker_active;
bool watchdog_expired;
void line(const char *s) {
  console_message(s);
  console_putc('\n');
}
void speaker_gate(bool enabled) {
  uint8_t value = inb(0x61);
  outb(0x61, enabled ? uint8_t(value | 3) : uint8_t(value & ~3u));
}
void speaker_update() {
  speaker_gate(speaker_active && !mixer.muted && mixer.volume);
}
bool number(const char *s, unsigned *out) {
  if (!s || !*s)
    return false;
  unsigned value = 0;
  for (unsigned i = 0; s[i]; ++i) {
    if (i >= 6 || s[i] < '0' || s[i] > '9')
      return false;
    value = value * 10 + unsigned(s[i] - '0');
  }
  *out = value;
  return true;
}
size_t render(void *, int16_t *buffer, size_t frames) {
  return audio_mixer_render(&mixer, buffer, frames);
}
bool begin() {
  watchdog_expired = false;
  if (!audio_hw_start()) {
    audio_mixer_stop(&mixer);
    return false;
  }
  if (!audio_hw_mute(mixer.muted || !mixer.volume)) {
    audio_mixer_stop(&mixer);
    return false;
  }
  watchdog_tick = timer_ticks();
  return true;
}
bool tone(unsigned hz, unsigned ms) {
  if (hz < 20 || hz > 12000 || !ms || ms > 5000)
    return false;
  if (output == Output::Off)
    return false;
  audio_stop();
  if (output == Output::Speaker) {
    /* PIT channel 2 не меняет channel 0, который обслуживает таймер ядра. */
    uint16_t divisor = uint16_t(1193182u / hz);
    outb(0x43, 0xb6);
    outb(0x42, uint8_t(divisor));
    outb(0x42, uint8_t(divisor >> 8));
    speaker_active = true;
    speaker_until = timer_ticks() + (ms + 9) / 10;
    speaker_update();
    return true;
  }
  if (!audio_mixer_tone(&mixer, hz, ms, 100))
    return false;
  return begin();
}
} // namespace
extern "C" int audio_service_active() { return speaker_active || audio_hw_running(); }
extern "C" void audio_init() {
  audio_mixer_init(&mixer);
  audio_hw_probe();
}
extern "C" void audio_stop() {
  watchdog_expired = false;
  if (speaker_active) {
    speaker_active = false;
    speaker_gate(false);
  }
  audio_hw_stop();
  audio_mixer_stop(&mixer);
  if (wave_copy) {
    kfree(wave_copy);
    wave_copy = nullptr;
  }
}
extern "C" void audio_emergency_stop() {
  if (speaker_active) {
    speaker_active = false;
    speaker_gate(false);
  }
  audio_hw_emergency_stop(); // Без работы с кучей и ожидания codec semaphore.
}
extern "C" void audio_poll() {
  if (speaker_active && timer_ticks() >= speaker_until) {
    speaker_active = false;
    speaker_gate(false);
  }
  if (output != Output::Ac97)
    return;
  audio_hw_poll();
  if (audio_hw_running()) {
    /* Ограничение времени DMA даже при сломанном или не двигающемся CIV. */
    if (timer_ticks() - watchdog_tick > 1000) {
      audio_stop();
      watchdog_expired = true;
      return;
    }
  } else if (wave_copy || audio_mixer_active(&mixer)) {
    audio_mixer_stop(&mixer);
    if (wave_copy) {
      kfree(wave_copy);
      wave_copy = nullptr;
    }
  }
}
extern "C" int audio_play_wav(const void *data, size_t size) {
  if (output != Output::Ac97 || !data || size > 65536)
    return 0;
  AudioWav view{};
  if (!audio_wav_open(data, size, &view))
    return 0;
  void *copy = kmalloc(size);
  if (!copy)
    return 0;
  memcpy(copy, data, size);
  audio_stop();
  wave_copy = copy;
  if (!audio_wav_open(copy, size, &view) ||
      !audio_mixer_wav(&mixer, &view, 100) || !begin()) {
    audio_stop();
    return 0;
  }
  return 1;
}
extern "C" void audio_command(unsigned argc, char **argv) {
  if (!argc || !argv)
    return;
  const char *op = argc > 1 ? argv[1] : "status";
  if (!strcmp(op, "status") || !strcmp(op, "devices")) {
    line(output == Output::Ac97 ? "Audio output: AC'97 PCM16 stereo 48000 Hz"
         : output == Output::Speaker
             ? "Audio output: PC Speaker (tone only, no variable loudness)"
             : "Audio output: off");
    console_message("Master volume: ");
    console_uint(mixer.volume, 10);
    line(mixer.muted ? "%, muted" : "%, unmuted");
    line((speaker_active || audio_hw_running()) ? "Playback: active"
                                                : "Playback: stopped");
    if (watchdog_expired)
      line("Playback watchdog: forced stop after 10 s");
    line(audio_hw_present()
             ? "Intel ICH AC'97: detected, hardware support is unverified"
             : "Intel ICH AC'97: no supported controller with I/O BARs");
    console_message("HDA controllers detected (driver unavailable): ");
    console_uint(audio_hw_hda_count(), 10);
    console_message("\nAC'97 last error: ");
    console_uint(unsigned(audio_hw_error()), 10);
    console_putc('\n');
    line("USB/HDMI/DisplayPort/Bluetooth and microphone capture are "
         "unsupported");
  } else if (!strcmp(op, "use") && argc == 3) {
    if (!strcmp(argv[2], "off")) {
      audio_stop();
      output = Output::Off;
      line("Audio output off");
    } else if (!strcmp(argv[2], "speaker")) {
      audio_stop();
      output = Output::Speaker;
      line("PC Speaker selected; mute supported; volume is on/off only");
    } else if (!strcmp(argv[2], "ac97")) {
      audio_stop();
      output = Output::Off;
      if (audio_hw_open(render, nullptr)) {
        output = Output::Ac97;
        line("AC'97 selected and muted until explicit playback; hardware "
             "unverified");
      } else
        line("error: AC'97 not available or codec initialization failed; "
             "output remains off");
    } else
      line("error: output must be off, speaker or ac97");
  } else if (!strcmp(op, "volume") && argc == 3) {
    unsigned value;
    if (!number(argv[2], &value) || !audio_mixer_volume(&mixer, value)) {
      line("error: volume must be 0..100");
      return;
    }
    if (output == Output::Speaker && speaker_active)
      speaker_update();
    if (output == Output::Ac97 && audio_hw_running())
      audio_hw_mute(mixer.muted || !mixer.volume);
    line(output == Output::Speaker
             ? "Speaker: zero means off; other levels have the same loudness"
             : "Master volume updated (PCM buffers may add up to 85 ms "
               "latency)");
  } else if (!strcmp(op, "mute") && argc == 3) {
    if (strcmp(argv[2], "on") && strcmp(argv[2], "off")) {
      line("usage: audio mute on|off");
      return;
    }
    audio_mixer_mute(&mixer, !strcmp(argv[2], "on"));
    if (output == Output::Speaker && speaker_active)
      speaker_update();
    if (output == Output::Ac97 && audio_hw_running())
      audio_hw_mute(mixer.muted || !mixer.volume);
    line(mixer.muted ? "Audio muted" : "Audio unmuted");
  } else if (!strcmp(op, "tone") && argc == 4) {
    unsigned hz, ms;
    if (!number(argv[2], &hz) || !number(argv[3], &ms) || !tone(hz, ms))
      line("error: select output, use 20..12000 Hz and 1..5000 ms; check "
           "driver state");
    else
      line("Test tone started");
  } else if (!strcmp(op, "stop") && argc == 2) {
    audio_stop();
    line("Audio stopped");
  } else
    line("audio status | devices | use off|speaker|ac97 | volume 0..100 | mute "
         "on|off | tone <Hz> <ms> | play <file.wav> | stop");
}
