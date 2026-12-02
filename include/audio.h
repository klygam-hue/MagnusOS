#ifndef MAGNUS_AUDIO_H
#define MAGNUS_AUDIO_H
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
#define AUDIO_RATE 48000u
#define AUDIO_VOICES 4u
#define AUDIO_BLOCK_FRAMES 1024u
/* PCM WAV: view ссылается на буфер вызывающего кода. Движок не владеет view. */
typedef struct {
  const uint8_t *data;
  uint32_t frames, rate;
  uint16_t channels, bits;
} AudioWav;
typedef struct {
  AudioWav wav;
  uint64_t position, step;
  uint32_t phase, increment, elapsed, duration;
  uint8_t kind, volume;
} AudioVoice;
typedef struct {
  AudioVoice voices[AUDIO_VOICES];
  uint8_t volume, muted;
} AudioMixer;
int audio_wav_open(const void *data, size_t bytes, AudioWav *out);
size_t audio_demo_wav(void *out, size_t capacity);
void audio_mixer_init(AudioMixer *m);
int audio_mixer_volume(AudioMixer *m, unsigned volume);
int audio_mixer_mute(AudioMixer *m, unsigned muted);
int audio_mixer_tone(AudioMixer *m, unsigned hz, unsigned ms, unsigned volume);
int audio_mixer_wav(AudioMixer *m, const AudioWav *wav, unsigned volume);
size_t audio_mixer_render(AudioMixer *m, int16_t *stereo, size_t frames);
int audio_mixer_active(const AudioMixer *m);
void audio_mixer_stop(AudioMixer *m);
/* Обёртка ядра копирует WAV в собственную память до возврата. */
void audio_init(void);
void audio_poll(void);
void audio_stop(void);
void audio_emergency_stop(void);
int audio_play_wav(const void *data, size_t size);
void audio_command(unsigned argc, char **argv);
#ifdef __cplusplus
}
#endif
#endif
