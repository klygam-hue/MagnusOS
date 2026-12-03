#include "audio.h"
#include "kernel.h"
/* Integer mixer for four voices and 48 kHz stereo PCM16, without FPU or SIMD. */
static uint16_t le16(const uint8_t *p) {
  return (uint16_t)(p[0] | (unsigned)p[1] << 8);
}
static uint32_t le32(const uint8_t *p) {
  return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 |
         (uint32_t)p[3] << 24;
}
static void put16(uint8_t *p, uint16_t n) {
  p[0] = (uint8_t)n;
  p[1] = (uint8_t)(n >> 8);
}
static void put32(uint8_t *p, uint32_t n) {
  for (unsigned i = 0; i < 4; ++i)
    p[i] = (uint8_t)(n >> (8 * i));
}
size_t audio_demo_wav(void *out, size_t capacity) {
  if (!out || capacity < 2044)
    return 0;
  uint8_t *p = out;
  memset(p, 0, 2044);
  memcpy(p, "RIFF", 4);
  put32(p + 4, 2036);
  memcpy(p + 8, "WAVEfmt ", 8);
  put32(p + 16, 16);
  put16(p + 20, 1);
  put16(p + 22, 1);
  put32(p + 24, 8000);
  put32(p + 28, 16000);
  put16(p + 32, 2);
  put16(p + 34, 16);
  memcpy(p + 36, "data", 4);
  put32(p + 40, 2000);
  for (unsigned i = 0; i < 1000; ++i) {
    unsigned fade = i < 80 ? i : 80;
    if (fade > 1000 - i)
      fade = 1000 - i;
    int n = ((i * 440u / 4000) & 1 ? -8000 : 8000) * (int)fade / 80;
    put16(p + 44 + i * 2, (uint16_t)n);
  }
  return 2044;
}
int audio_wav_open(const void *data, size_t n, AudioWav *out) {
  if (!out)
    return 0;
  *out = (AudioWav){0};
  const uint8_t *p = data;
  if (!p || n < 12 || n > 16u * 1024u * 1024u || memcmp(p, "RIFF", 4) ||
      memcmp(p + 8, "WAVE", 4))
    return 0;
  uint32_t riff = le32(p + 4);
  if (riff < 4 || riff > n - 8)
    return 0;
  size_t end = (size_t)riff + 8;
  AudioWav wav = {0};
  unsigned fmt = 0, found = 0;
  size_t data_size = 0;
  for (size_t pos = 12; pos < end;) {
    if (end - pos < 8)
      return 0;
    uint32_t size = le32(p + pos + 4);
    const uint8_t *chunk = p + pos + 8;
    if (size > end - pos - 8)
      return 0;
    if (!memcmp(p + pos, "fmt ", 4)) {
      if (fmt++ || size < 16 || le16(chunk) != 1)
        return 0;
      wav.channels = le16(chunk + 2);
      wav.rate = le32(chunk + 4);
      wav.bits = le16(chunk + 14);
      if ((wav.channels != 1 && wav.channels != 2) ||
          (wav.bits != 8 && wav.bits != 16) || wav.rate < 8000 ||
          wav.rate > AUDIO_RATE)
        return 0;
      unsigned align = wav.channels * (wav.bits / 8);
      if (le16(chunk + 12) != align || le32(chunk + 8) != wav.rate * align)
        return 0;
    } else if (!memcmp(p + pos, "data", 4)) {
      if (found++ || !size)
        return 0;
      wav.data = chunk;
      data_size = size;
    }
    pos += 8 + (size_t)size;
    if (size & 1) {
      if (pos == end)
        return 0;
      ++pos;
    }
  }
  if (fmt != 1 || found != 1)
    return 0;
  unsigned align = wav.channels * (wav.bits / 8);
  if (data_size % align)
    return 0;
  wav.frames = (uint32_t)(data_size / align);
  if (!wav.frames)
    return 0;
  *out = wav;
  return 1;
}
void audio_mixer_init(AudioMixer *m) {
  if (m) {
    memset(m, 0, sizeof(*m));
    m->volume = 25;
  }
}
int audio_mixer_volume(AudioMixer *m, unsigned volume) {
  if (!m || volume > 100)
    return 0;
  m->volume = (uint8_t)volume;
  return 1;
}
int audio_mixer_mute(AudioMixer *m, unsigned muted) {
  if (!m || muted > 1)
    return 0;
  m->muted = (uint8_t)muted;
  return 1;
}
static AudioVoice *slot(AudioMixer *m) {
  if (!m)
    return 0;
  for (unsigned i = 0; i < AUDIO_VOICES; ++i)
    if (!m->voices[i].kind)
      return &m->voices[i];
  return 0;
}
int audio_mixer_tone(AudioMixer *m, unsigned hz, unsigned ms, unsigned volume) {
  if (hz < 20 || hz > 12000 || !ms || ms > 5000 || volume > 100)
    return 0;
  AudioVoice *v = slot(m);
  if (!v)
    return 0;
  *v = (AudioVoice){0};
  v->kind = 1;
  v->volume = (uint8_t)volume;
  v->duration = ms * (AUDIO_RATE / 1000);
  v->increment = (uint32_t)(((uint64_t)hz << 32) / AUDIO_RATE);
  return 1;
}
int audio_mixer_wav(AudioMixer *m, const AudioWav *wav, unsigned volume) {
  if (!wav || !wav->data || !wav->frames || volume > 100 || wav->rate < 8000 ||
      wav->rate > AUDIO_RATE || (wav->channels != 1 && wav->channels != 2) ||
      (wav->bits != 8 && wav->bits != 16))
    return 0;
  AudioVoice *v = slot(m);
  if (!v)
    return 0;
  *v = (AudioVoice){0};
  v->kind = 2;
  v->volume = (uint8_t)volume;
  v->wav = *wav;
  v->step = ((uint64_t)wav->rate << 32) / AUDIO_RATE;
  return 1;
}
static int sample(const AudioWav *w, uint32_t frame, unsigned channel) {
  if (w->channels == 1)
    channel = 0;
  const uint8_t *p =
      w->data + ((size_t)frame * w->channels + channel) * (w->bits / 8);
  if (w->bits == 8)
    return ((int)*p - 128) * 256;
  unsigned value = le16(p);
  return value >= 32768 ? (int)value - 65536 : (int)value;
}
size_t audio_mixer_render(AudioMixer *m, int16_t *out, size_t frames) {
  if (!m || !out || frames > 2048)
    return 0;
  size_t consumed = 0;
  for (size_t f = 0; f < frames; ++f) {
    int32_t mixed[2] = {0, 0};
    unsigned active = 0;
    for (unsigned i = 0; i < AUDIO_VOICES; ++i) {
      AudioVoice *v = &m->voices[i];
      if (!v->kind)
        continue;
      int32_t values[2];
      if (v->kind == 1) {
        unsigned remaining = v->duration - v->elapsed;
        unsigned envelope = v->elapsed < 240 ? v->elapsed : 240;
        if (envelope > remaining)
          envelope = remaining;
        values[0] = values[1] =
            (v->phase & 0x80000000u ? -16000 : 16000) * (int)envelope / 240;
        v->phase += v->increment;
        if (++v->elapsed == v->duration)
          v->kind = 0;
      } else {
        uint32_t index = (uint32_t)(v->position >> 32);
        if (index >= v->wav.frames) {
          v->kind = 0;
          continue;
        }
        uint32_t next = index + 1 < v->wav.frames ? index + 1 : index;
        for (unsigned ch = 0; ch < 2; ++ch) {
          int first = sample(&v->wav, index, ch),
              second = sample(&v->wav, next, ch);
          values[ch] =
              first + (int)(((int64_t)second - first) *
                            (int64_t)(uint32_t)v->position / 4294967296ll);
        }
        v->position += v->step;
        if ((v->position >> 32) >= v->wav.frames)
          v->kind = 0;
      }
      active = 1;
      for (unsigned ch = 0; ch < 2; ++ch)
        mixed[ch] += values[ch] * v->volume / 100;
    }
    if (active)
      ++consumed;
    for (unsigned ch = 0; ch < 2; ++ch) {
      int32_t n = m->muted ? 0 : mixed[ch] * m->volume / 100;
      if (n > 32767)
        n = 32767;
      if (n < -32768)
        n = -32768;
      out[f * 2 + ch] = (int16_t)n;
    }
  }
  return consumed;
}
int audio_mixer_active(const AudioMixer *m) {
  if (!m)
    return 0;
  for (unsigned i = 0; i < AUDIO_VOICES; ++i)
    if (m->voices[i].kind)
      return 1;
  return 0;
}
void audio_mixer_stop(AudioMixer *m) {
  if (m)
    memset(m->voices, 0, sizeof(m->voices));
}
