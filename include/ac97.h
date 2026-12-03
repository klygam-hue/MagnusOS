#ifndef MAGNUS_AC97_H
#define MAGNUS_AC97_H
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
/* Port I/O is separate from the algorithm so host tests can run without privileged
 * instructions. */
typedef struct {
  void *context;
  uint8_t (*read8)(void *, uint16_t);
  uint16_t (*read16)(void *, uint16_t);
  uint32_t (*read32)(void *, uint16_t);
  void (*write8)(void *, uint16_t, uint8_t);
  void (*write16)(void *, uint16_t, uint16_t);
  void (*write32)(void *, uint16_t, uint32_t);
} Ac97IO;
typedef struct {
  uint32_t address, control;
} Ac97Descriptor;
typedef size_t (*AudioFill)(void *, int16_t *, size_t);
typedef struct {
  Ac97IO io;
  uint16_t nam, nabm;
  Ac97Descriptor *ring;
  uint32_t ring_phys;
  int16_t *buffers[4];
  uint32_t buffer_phys[4];
  AudioFill fill;
  void *context;
  unsigned consumer, last, silent;
  int ready, running, error;
} Ac97;
enum {
  AC97_OK = 0,
  AC97_BAD_ARGUMENT = 1,
  AC97_NO_CODEC = 2,
  AC97_CODEC_BUSY = 3,
  AC97_RESET_TIMEOUT = 4,
  AC97_UNDERRUN = 5,
  AC97_FIFO_ERROR = 6
};
int ac97_prepare(Ac97 *s, const Ac97IO *io, uint16_t nam, uint16_t nabm,
                 Ac97Descriptor *ring, uint32_t ring_phys, int16_t *buffers[4],
                 const uint32_t phys[4], AudioFill fill, void *context);
int ac97_start(Ac97 *s);
void ac97_poll(Ac97 *s);
void ac97_stop(Ac97 *s);
int ac97_mute(Ac97 *s, int muted);
/* Kernel integration for PCI discovery and DMA below 4 GiB. */
void audio_hw_probe(void);
int audio_hw_present(void);
unsigned audio_hw_hda_count(void);
int audio_hw_open(AudioFill fill, void *context);
int audio_hw_start(void);
void audio_hw_poll(void);
void audio_hw_stop(void);
void audio_hw_emergency_stop(void);
int audio_hw_running(void);
int audio_hw_mute(int muted);
int audio_hw_error(void);
#ifdef __cplusplus
}
#endif
#endif
