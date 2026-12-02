#include "ac97.h"
#include "audio.h"
#include "kernel.h"
static void barrier(void) { __atomic_thread_fence(__ATOMIC_SEQ_CST); }
static int codec(Ac97 *s, unsigned reg, uint16_t value, int write,
                 uint16_t *result) {
  for (unsigned i = 0; i < 100000; ++i)
    if (!(s->io.read8(s->io.context, s->nabm + 0x34) & 1)) {
      if (write)
        s->io.write16(s->io.context, (uint16_t)(s->nam + reg), value);
      else
        *result = s->io.read16(s->io.context, (uint16_t)(s->nam + reg));
      return 1;
    }
  s->error = AC97_CODEC_BUSY;
  return 0;
}
int ac97_prepare(Ac97 *s, const Ac97IO *io, uint16_t nam, uint16_t nabm,
                 Ac97Descriptor *ring, uint32_t ring_phys, int16_t *buffers[4],
                 const uint32_t phys[4], AudioFill fill, void *context) {
  if (!s)
    return 0;
  memset(s, 0, sizeof(*s));
  s->error = AC97_BAD_ARGUMENT;
  if (!io || !io->read8 || !io->read16 || !io->read32 || !io->write8 ||
      !io->write16 || !io->write32 || !ring || !buffers || !phys || !fill ||
      nam < 0x100 || nam > 0xff00 || nabm < 0x100 || nabm > 0xff00 ||
      !ring_phys || (ring_phys & 4095) || ((uintptr_t)ring & 15))
    return 0;
  for (unsigned i = 0; i < 4; ++i)
    if (!buffers[i] || !phys[i] || (phys[i] & 4095) ||
        ((uintptr_t)buffers[i] & 1))
      return 0;
  s->io = *io;
  s->nam = nam;
  s->nabm = nabm;
  s->ring = ring;
  s->ring_phys = ring_phys;
  s->fill = fill;
  s->context = context;
  for (unsigned i = 0; i < 4; ++i) {
    s->buffers[i] = buffers[i];
    s->buffer_phys[i] = phys[i];
  }
  s->io.write8(s->io.context, nabm + 0x1b, 0); // Выключаем только PCM out.
  s->io.write8(s->io.context, nabm + 0x0b, 0); // Не разрешаем PCM capture.
  s->io.write8(s->io.context, nabm + 0x2b,
               0); // Не разрешаем microphone capture.
  s->io.write32(
      s->io.context, nabm + 0x2c,
      (s->io.read32(s->io.context, nabm + 0x2c) | 2u) &
          ~((15u << 20) | 0x7du)); // Stereo PCM16, без resume IRQ/warm reset.
  unsigned wait = 0;
  for (; wait < 100000; ++wait)
    if (s->io.read32(s->io.context, nabm + 0x30) & 0x100)
      break;
  if (wait == 100000) {
    s->error = AC97_NO_CODEC;
    return 0;
  }
  uint16_t value;
  if (!codec(s, 0, 0, 1, 0) || !codec(s, 0x26, 0, 1, 0) ||
      !codec(s, 0x2a, 0, 0, &value))
    return 0;
  /* VRA выключена: фиксированные PCM16 stereo 48 кГц на основном DAC. */
  if (!codec(s, 0x2a, (uint16_t)(value & ~3u), 1, 0) ||
      !codec(s, 0x02, 0x8000, 1, 0) || !codec(s, 0x18, 0x8000, 1, 0))
    return 0;
  for (wait = 0; wait < 100000; ++wait) {
    if (!codec(s, 0x26, 0, 0, &value))
      return 0;
    if ((value & 15) == 15)
      break;
  }
  if (wait == 100000) {
    s->error = AC97_NO_CODEC;
    return 0;
  }
  s->ready = 1;
  s->error = AC97_OK;
  return 1;
}
int ac97_mute(Ac97 *s, int muted) {
  if (!s || !s->ready)
    return 0;
  uint16_t value = muted ? 0x8000 : 0;
  return codec(s, 0x02, value, 1, 0) && codec(s, 0x18, value, 1, 0);
}
void ac97_stop(Ac97 *s) {
  if (!s || !s->ready)
    return;
  s->io.write8(s->io.context, s->nabm + 0x1b, 0);
  s->running = 0;
  (void)ac97_mute(s, 1);
  /* Не освобождаем и не переиспользуем DMA-память после stop. */
}
static void fill(Ac97 *s, unsigned index) {
  unsigned buffer = index % 4;
  memset(s->buffers[buffer], 0, 4096);
  size_t consumed = s->fill(s->context, s->buffers[buffer], AUDIO_BLOCK_FRAMES);
  s->silent = consumed ? 0 : s->silent + 1;
  s->ring[index].address = s->buffer_phys[buffer];
  s->ring[index].control =
      AUDIO_BLOCK_FRAMES * 2; // Количество 16-битных samples, не байтов.
}
int ac97_start(Ac97 *s) {
  if (!s || !s->ready || s->running)
    return 0;
  s->error = 0;
  s->silent = 0;
  s->consumer = 0;
  s->last = 3;
  s->io.write8(s->io.context, s->nabm + 0x1b, 2);
  unsigned wait = 0;
  for (; wait < 100000; ++wait)
    if (!(s->io.read8(s->io.context, s->nabm + 0x1b) & 2))
      break;
  if (wait == 100000) {
    s->error = AC97_RESET_TIMEOUT;
    return 0;
  }
  memset(s->ring, 0, 32 * sizeof(*s->ring));
  for (unsigned i = 0; i < 4; ++i)
    fill(s, i);
  if (s->silent == 4)
    return 0;
  barrier();
  s->io.write32(s->io.context, s->nabm + 0x10, s->ring_phys);
  s->io.write16(s->io.context, s->nabm + 0x16, 0x1c);
  s->io.write8(s->io.context, s->nabm + 0x15, 3);
  s->running = 1;
  s->io.write8(s->io.context, s->nabm + 0x1b, 1);
  return 1;
}
void ac97_poll(Ac97 *s) {
  if (!s || !s->running)
    return;
  uint16_t status = s->io.read16(s->io.context, s->nabm + 0x16);
  if (status & 0x10) {
    s->error = AC97_FIFO_ERROR;
    ac97_stop(s);
    return;
  }
  /* Не продолжаем проигрывать старую память после underrun. */
  if ((status & 3) == 3) {
    s->error = AC97_UNDERRUN;
    ac97_stop(s);
    return;
  }
  unsigned current = s->io.read8(s->io.context, s->nabm + 0x14) & 31;
  unsigned completed = (current - s->consumer) & 31;
  if (completed > 4) {
    s->error = AC97_UNDERRUN;
    ac97_stop(s);
    return;
  }
  for (unsigned i = 0; i < completed; ++i) {
    s->last = (s->last + 1) & 31;
    fill(s, s->last);
    if (s->silent >= 4) {
      ac97_stop(s);
      return;
    }
    barrier();
    s->io.write8(s->io.context, s->nabm + 0x15, (uint8_t)s->last);
    s->consumer = (s->consumer + 1) & 31;
  }
  s->io.write16(s->io.context, s->nabm + 0x16, 0x1c);
}
