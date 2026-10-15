/* Factory-front, isolated RAW chainloader research build.
 *
 * Runtime SPI access is deliberately read-only: the only command byte this
 * translation unit can issue is 0x03. Persistent installation is performed
 * by a separate host-side, board-bound tool only after all offline gates.
 */

#include "../handmade/src/types.h"
#include "../handmade/src/factory_front_handoff.h"
#include "loader_regs.h"

#ifdef FACTORY_FRONT_A31
#ifndef FACTORY_FRONT_EMBEDDED_RAW
#error A31 integrity checks require the embedded RAW loader
#endif
#ifndef FACTORY_FRONT_A31_CONFIG_HEADER
#error A31 needs its generated RAW and factory integrity configuration
#endif
#include FACTORY_FRONT_A31_CONFIG_HEADER
#endif

__sfr __at(0x81) LOADER_SP;
__sfr __at(0x87) PCON;
__sfr __at(0x93) DPX;
__sfr __at(0x96) CODE_BANK;
__sfr __at(0xA8) IE;

#if !defined(FACTORY_FRONT_EMBEDDED_RAW) && \
    !defined(FACTORY_FRONT_CONDITIONAL_RESEARCH_SLOT)
#error Persistent RAW slot ownership is unresolved; build only the explicit NOFLASH research target
#endif
#ifndef FACTORY_FRONT_EMBEDDED_RAW
#ifndef RAW_SLOT_BASE
#error RAW_SLOT_BASE must be a build-time constant from the slot-ownership audit
#endif
#define RAW_SLOT_END                  (RAW_SLOT_BASE + 0x4000UL)
#define RAW_HEADER_SIZE               0x40u
#define RAW_HEADER_CRC_LEN            0x20u
#endif
#define RAW_CODE_BASE                 0x2400u
#define LOADER_CODE_BASE              0x6F1Fu
#define RAW_BODY_MAX                  (LOADER_CODE_BASE - RAW_CODE_BASE)
#ifdef FACTORY_FRONT_A31
#define EXPECTED_RAW_BODY_LEN         A31_RAW_BODY_LEN
#define EXPECTED_RAW_CRC              A31_RAW_HEADER_CRC32
#define EXPECTED_RAW_BODY_CRC         A31_RAW_BODY_CRC32
#else
#define EXPECTED_RAW_BODY_LEN         13078UL
#define EXPECTED_RAW_CRC              0x3CAFCB56UL
#define EXPECTED_RAW_BODY_CRC         0x94AD78D7UL
#endif
#define FACTORY_WRAPPER_BODY_BASE     0x000104UL
#define FACTORY_RESTORE_END           LOADER_CODE_BASE
#define FLASH_TIMEOUT                 0xFFFFu

#ifdef FACTORY_FRONT_EMBEDDED_RAW
#define EMBEDDED_HEADER_BASE          0xD9E5u
#define EMBEDDED_HEADER_SIZE          12u
#define EMBEDDED_STREAM_BASE          (EMBEDDED_HEADER_BASE + EMBEDDED_HEADER_SIZE)
#ifdef FACTORY_FRONT_A31
#define EMBEDDED_STREAM_LEN           A31_EMBEDDED_STREAM_LEN
#else
#define EMBEDDED_STREAM_LEN           8232u
#endif
#define EMBEDDED_STREAM_END           (EMBEDDED_STREAM_BASE + EMBEDDED_STREAM_LEN)
#endif

#ifdef FACTORY_FRONT_A31
_Static_assert(EXPECTED_RAW_BODY_LEN > 0 && EXPECTED_RAW_BODY_LEN <= RAW_BODY_MAX,
               "A31 RAW must fit below the loader island");
_Static_assert(EMBEDDED_STREAM_LEN > 0 &&
               EMBEDDED_STREAM_LEN <= 0xFF6Bu - EMBEDDED_STREAM_BASE,
               "A31 compressed RAW must fit in the qualified bank0 tail");
#endif

#ifndef FACTORY_FRONT_EMBEDDED_RAW
typedef struct {
  uint8_t magic[4];
  uint8_t version[24];
  uint32_t body_len;
  uint32_t crc;
  uint8_t reserved[28];
} raw_header_t;

_Static_assert(sizeof(raw_header_t) == RAW_HEADER_SIZE,
               "A24F header layout changed");
#endif

__xdata __at(0x5C00) static uint8_t scratch[256];
#ifndef FACTORY_FRONT_EMBEDDED_RAW
__xdata __at(0x5D00) static raw_header_t raw_header;
#endif

static void halt_fail_closed(void) {
  IE = 0;
  while (1) { }
}

static uint8_t code_read(uint16_t address) {
  __code const uint8_t *source = (__code const uint8_t *)address;
  return *source;
}

static bool code_write(uint16_t address, uint8_t value) {
  uint8_t old = PCON;
  PCON = old | 0x10u;
  *(__xdata volatile uint8_t *)address = value;
  PCON = old;
  return code_read(address) == value;
}

static bool flash_poll_busy(void) {
  uint16_t timeout = FLASH_TIMEOUT;
  do {
    if (!(REG_FLASH_CSR & 0x01u)) return true;
  } while (--timeout);
  return false;
}

static bool flash_poll_dma_idle(void) {
  uint16_t timeout = FLASH_TIMEOUT;
  do {
    if (!(REG_DMA_TRIGGER & DMA_TRIGGER_START) &&
        !(REG_DMA_CHAN_CTRL2 & DMA_CHAN_CTRL2_ACTIVE)) return true;
  } while (--timeout);
  return false;
}

static void flash_clear_dma_status(void) {
  uint8_t value = REG_DMA_CHAN_CTRL2;
  REG_DMA_CHAN_CTRL2 = value & (uint8_t)~DMA_CHAN_CTRL2_ACTIVE;
  value = REG_DMA_STATUS;
  REG_DMA_STATUS = value & (uint8_t)~(DMA_STATUS_DONE | DMA_STATUS_ERROR);
  value = REG_DMA_STATUS2;
  REG_DMA_STATUS2 = value & (uint8_t)~DMA_STATUS2_TRIGGER;
}

static void flash_init_read_only(void) {
  REG_DMA_CONFIG = DMA_CONFIG_DISABLE;
  REG_CPU_EXEC_STATUS_2 = 0x04u;
  REG_INT_AUX_STATUS = 0x02u;
  REG_FLASH_DIV = 0x04u;
  REG_FLASH_CON = 0;
  REG_FLASH_CSR = 0;
  REG_FLASH_MODE = 0;
  REG_FLASH_ADDR_LEN = 0;
  REG_FLASH_BUF_OFFSET_LO = 0;
  REG_FLASH_BUF_OFFSET_HI = 0;
  REG_DMA_TRIGGER = 0;
  flash_clear_dma_status();
}

/* The opcode is not a parameter: memory corruption cannot turn this helper
 * into WREN, erase, page-program or status-register write. */
static bool flash_read_command(uint32_t address, uint16_t length) {
  bool ok;
  if (!length || length > FLASH_BUFFER_SIZE) return false;
  if (!flash_poll_busy() || !flash_poll_dma_idle()) return false;
  flash_clear_dma_status();
  REG_FLASH_CON = 0;
  REG_FLASH_MODE &= (uint8_t)~FLASH_MODE_ENABLE;
  REG_FLASH_BUF_OFFSET_LO = 0;
  REG_FLASH_BUF_OFFSET_HI = 0;
  REG_FLASH_CMD = FLASH_CMD_READ;
  REG_FLASH_ADDR_LEN =
    (REG_FLASH_ADDR_LEN & FLASH_ADDR_LEN_MASK) | FLASH_ADDR_LEN_3BYTE;
  REG_FLASH_ADDR_LO = (uint8_t)address;
  REG_FLASH_ADDR_MD = (uint8_t)(address >> 8);
  REG_FLASH_ADDR_HI = (uint8_t)(address >> 16);
  REG_FLASH_DATA_LEN_HI = (uint8_t)(length >> 8);
  REG_FLASH_DATA_LEN_LO = (uint8_t)length;
  REG_FLASH_CSR = 0x01u;
  ok = flash_poll_busy();
  if (ok) ok = flash_poll_dma_idle();
#ifdef FACTORY_FRONT_A31
  /* Idle alone is not success. Preserve the error status on failure, rather
   * than clearing it and trusting potentially stale FLASH_BUF contents. */
  if (REG_DMA_STATUS & DMA_STATUS_ERROR) ok = false;
#endif
  REG_FLASH_MODE &= (uint8_t)~FLASH_MODE_ENABLE;
  if (ok) flash_clear_dma_status();
  return ok;
}

/* ASM2464 hardware reads from FLASH_BUF[0] were unstable in the qualified
 * bootstub. Read addr-1 and discard slot zero for every nonzero address. */
static bool flash_read(uint32_t address, __xdata uint8_t *destination,
                       uint16_t length) {
  while (length) {
    uint16_t take = length > 256u ? 256u : length;
    uint16_t index;
    if (!address || !flash_read_command(address - 1u, take + 1u)) return false;
    for (index = 0; index < take; index++) destination[index] = FLASH_BUF[index + 1u];
    destination += take;
    address += take;
    length -= take;
  }
  return true;
}

#ifdef FACTORY_FRONT_EMBEDDED_RAW
static __code const uint32_t crc32_nibble_table[16] = {
  0x00000000UL, 0x1DB71064UL, 0x3B6E20C8UL, 0x26D930ACUL,
  0x76DC4190UL, 0x6B6B51F4UL, 0x4DB26158UL, 0x5005713CUL,
  0xEDB88320UL, 0xF00F9344UL, 0xD6D6A3E8UL, 0xCB61B38CUL,
  0x9B64C2B0UL, 0x86D3D2D4UL, 0xA00AE278UL, 0xBDBDF21CUL,
};

static void crc32_step(uint32_t *value, uint8_t byte) {
  uint32_t crc = *value ^ byte;
  crc = (crc >> 4) ^ crc32_nibble_table[crc & 0x0Fu];
  crc = (crc >> 4) ^ crc32_nibble_table[crc & 0x0Fu];
  *value = crc;
}
#else
static void crc32_step(uint32_t *value, uint8_t byte) {
  uint8_t index;
  uint32_t crc = *value ^ byte;
  for (index = 0; index < 8u; index++)
    crc = (crc >> 1) ^ ((crc & 1u) ? 0xEDB88320UL : 0);
  *value = crc;
}
#endif

#ifndef FACTORY_FRONT_EMBEDDED_RAW
static bool version_matches(void) {
  static __code const uint8_t expected[] = "ffraw-front-v1";
  uint8_t index;
  for (index = 0; index < sizeof(expected) - 1u; index++)
    if (raw_header.version[index] != expected[index]) return false;
  return raw_header.version[sizeof(expected) - 1u] == 0;
}

static bool header_matches(void) {
  uint32_t end;
  if (raw_header.magic[0] != 'A' || raw_header.magic[1] != '2' ||
      raw_header.magic[2] != '4' || raw_header.magic[3] != 'F') return false;
  if (!version_matches()) return false;
  if (raw_header.body_len != EXPECTED_RAW_BODY_LEN ||
      raw_header.body_len > RAW_BODY_MAX) return false;
  if (raw_header.crc != EXPECTED_RAW_CRC) return false;
  end = RAW_SLOT_BASE + RAW_HEADER_SIZE + raw_header.body_len;
  if (end < RAW_SLOT_BASE || end > RAW_SLOT_END) return false;
  return true;
}

static bool raw_vectors_match(void) {
  static __code const uint8_t offsets[] = {0x00, 0x03, 0x0B, 0x13};
#ifdef FACTORY_FRONT_A31
  static __code const uint8_t targets_hi[] = A31_RAW_VECTOR_TARGETS_HI;
  static __code const uint8_t targets_lo[] = A31_RAW_VECTOR_TARGETS_LO;
#else
  static __code const uint8_t targets_hi[] = {0x24, 0x52, 0x52, 0x52};
  static __code const uint8_t targets_lo[] = {0x30, 0x3E, 0xB6, 0xB6};
#endif
  uint8_t index;
  if (!flash_read(RAW_SLOT_BASE + RAW_HEADER_SIZE, scratch, 0x2Cu)) return false;
  for (index = 0; index < sizeof(offsets); index++) {
    uint8_t offset = offsets[index];
    if (scratch[offset] != 0x02u || scratch[offset + 1u] != targets_hi[index] ||
        scratch[offset + 2u] != targets_lo[index]) return false;
  }
  return scratch[0x1B] == 0x32u && scratch[0x23] == 0x32u &&
         scratch[0x2B] == 0x32u;
}

static bool verify_raw_crc(void) {
  uint32_t crc = 0xFFFFFFFFUL;
  uint32_t address = RAW_SLOT_BASE + RAW_HEADER_SIZE;
  uint32_t remaining = raw_header.body_len;
  uint16_t index;
  __xdata const uint8_t *header_bytes =
    (__xdata const uint8_t *)&raw_header;
  for (index = 0; index < RAW_HEADER_CRC_LEN; index++)
    crc32_step(&crc, header_bytes[index]);
  while (remaining) {
    uint16_t take = remaining > sizeof(scratch) ? sizeof(scratch) :
                    (uint16_t)remaining;
    if (!flash_read(address, scratch, take)) return false;
    for (index = 0; index < take; index++) crc32_step(&crc, scratch[index]);
    address += take;
    remaining -= take;
  }
  return ~crc == raw_header.crc;
}
#else
static bool embedded_header_matches(void) {
#ifdef FACTORY_FRONT_A31
  static __code const uint8_t expected[EMBEDDED_HEADER_SIZE] = A31_EMBEDDED_HEADER_BYTES;
#else
  static __code const uint8_t expected[EMBEDDED_HEADER_SIZE] = {
    0x46u, 0x52u, 0x53u, 0x34u, 0x16u, 0x33u, 0x28u, 0x20u,
    0xD7u, 0x78u, 0xADu, 0x94u,
  };
#endif
  uint8_t index;
  for (index = 0; index < EMBEDDED_HEADER_SIZE; index++)
    if (code_read(EMBEDDED_HEADER_BASE + index) != expected[index])
      return false;
  return true;
}

static bool raw_vectors_match_code(void) {
  static __code const uint8_t offsets[] = {0x00, 0x03, 0x0B, 0x13};
#ifdef FACTORY_FRONT_A31
  static __code const uint8_t targets_hi[] = A31_RAW_VECTOR_TARGETS_HI;
  static __code const uint8_t targets_lo[] = A31_RAW_VECTOR_TARGETS_LO;
#else
  static __code const uint8_t targets_hi[] = {0x24, 0x52, 0x52, 0x52};
  static __code const uint8_t targets_lo[] = {0x30, 0x3E, 0xB6, 0xB6};
#endif
  uint8_t index;
  for (index = 0; index < sizeof(offsets); index++) {
    uint16_t address = RAW_CODE_BASE + offsets[index];
    if (code_read(address) != 0x02u ||
        code_read(address + 1u) != targets_hi[index] ||
        code_read(address + 2u) != targets_lo[index]) return false;
  }
  return code_read(RAW_CODE_BASE + 0x1Bu) == 0x32u &&
         code_read(RAW_CODE_BASE + 0x23u) == 0x32u &&
         code_read(RAW_CODE_BASE + 0x2Bu) == 0x32u;
}

static bool decompress_embedded_raw(void) {
  uint32_t crc = 0xFFFFFFFFUL;
  uint16_t source = EMBEDDED_STREAM_BASE;
  uint16_t output = RAW_CODE_BASE;
  uint16_t output_end = RAW_CODE_BASE + (uint16_t)EXPECTED_RAW_BODY_LEN;
  uint8_t flags = 0;
  uint8_t tokens = 0;

  while (output < output_end) {
    uint8_t value;
    if (!tokens) {
      if (source >= EMBEDDED_STREAM_END) return false;
      flags = code_read(source++);
      tokens = 8u;
    }
    if (flags & 1u) {
      if (source >= EMBEDDED_STREAM_END) return false;
      value = code_read(source++);
      if (!code_write(output++, value)) return false;
      crc32_step(&crc, value);
    } else {
      uint16_t token;
      uint16_t distance;
      uint8_t length;
      if (source > EMBEDDED_STREAM_END - 2u) return false;
      token = code_read(source++);
      token |= (uint16_t)code_read(source++) << 8;
      distance = (token >> 4) + 1u;
      length = (uint8_t)(token & 0x0Fu) + 3u;
      if (distance > output - RAW_CODE_BASE ||
          length > output_end - output) return false;
      while (length--) {
        value = code_read(output - distance);
        if (!code_write(output++, value)) return false;
        crc32_step(&crc, value);
      }
    }
    flags >>= 1;
    tokens--;
  }
  return source == EMBEDDED_STREAM_END &&
         ~crc == EXPECTED_RAW_BODY_CRC && raw_vectors_match_code();
}
#endif

static bool copy_flash_to_code(uint32_t flash_address, uint16_t code_address,
                               uint32_t length) {
#ifdef FACTORY_FRONT_A31
  /* In the embedded A31 loader this helper is restore-only. Bind what is
   * copied to the expected factory common region, not merely its SPI read.
   * RESET[0:3] and the loader island are deliberately excluded: neither is
   * rewritten, and the expected CRC cannot refer to itself. */
  uint32_t crc = 0xFFFFFFFFUL;
#endif
  while (length) {
    uint16_t take = length > sizeof(scratch) ? sizeof(scratch) :
                    (uint16_t)length;
    uint16_t index;
    if (!flash_read(flash_address, scratch, take)) return false;
    for (index = 0; index < take; index++) {
      if (!code_write(code_address + index, scratch[index])) return false;
#ifdef FACTORY_FRONT_A31
      crc32_step(&crc, scratch[index]);
#endif
    }
    flash_address += take;
    code_address += take;
    length -= take;
  }
#ifdef FACTORY_FRONT_A31
  return ~crc == A31_FACTORY_COMMON_CRC32;
#else
  return true;
#endif
}

static bool patch_vector(uint16_t vector, uint16_t target) {
  return code_write(vector, 0x02u) &&
         code_write(vector + 1u, (uint8_t)(target >> 8)) &&
         code_write(vector + 2u, (uint8_t)target);
}

static bool restore_factory_common(void) {
  /* RESET permanently targets the stable dispatcher at 0x6f1f. Restore all
   * other common factory CODE, but never rewrite the three-byte reset vector
   * at runtime. This removes both forward and reverse torn-vector windows. */
  return copy_flash_to_code(FACTORY_WRAPPER_BODY_BASE + 3u, 3u,
                            FACTORY_RESTORE_END - 3u);
}

static void reset_into_factory(factory_front_stage_t final_stage) {
  FACTORY_FRONT_CANDIDATE = 0;
  factory_front_state_commit(final_stage);
  REG_CPU_RESET = CPU_RESET_TRIGGER;
  halt_fail_closed();
}

static void restore_factory_or_halt(factory_front_stage_t final_stage) {
  factory_front_state_commit(FACTORY_FRONT_STAGE_RESTORING_FACTORY);
  flash_init_read_only();
  if (!restore_factory_common()) halt_fail_closed();
  reset_into_factory(final_stage);
}

void factory_front_reset_entry_c(void) {
  factory_front_stage_t final_stage = FACTORY_FRONT_STAGE_FAILBACK_LATCH;
  if (factory_front_state_valid() &&
      FACTORY_FRONT_STATE.stage == FACTORY_FRONT_STAGE_RAW_TO_FACTORY)
    final_stage = FACTORY_FRONT_STAGE_FACTORY_PENDING;
  restore_factory_or_halt(final_stage);
}

void factory_front_load_raw_c(void) {
  factory_front_state_commit(FACTORY_FRONT_STAGE_VALIDATING);
#ifdef FACTORY_FRONT_EMBEDDED_RAW
  if (!embedded_header_matches()) {
    /* The lower factory CODE is still intact. Do not initialize or consume
     * Flash DMA merely because an in-CODE container is malformed. */
    reset_into_factory(FACTORY_FRONT_STAGE_FAILBACK_LATCH);
  }

  factory_front_state_commit(FACTORY_FRONT_STAGE_PREPARED);
  factory_front_state_commit(FACTORY_FRONT_STAGE_COPYING_RAW);
  if (!decompress_embedded_raw())
    restore_factory_or_halt(FACTORY_FRONT_STAGE_FAILBACK_LATCH);
#else
  flash_init_read_only();
  if (!flash_read(RAW_SLOT_BASE, (__xdata uint8_t *)&raw_header,
                  sizeof(raw_header)) ||
      !header_matches() || !raw_vectors_match() || !verify_raw_crc()) {
    /* No factory CODE has been changed yet; CC31 still follows the original
     * factory reset vector. Latch failure to prevent same-power retry. */
    reset_into_factory(FACTORY_FRONT_STAGE_FAILBACK_LATCH);
  }

  factory_front_state_commit(FACTORY_FRONT_STAGE_PREPARED);
  factory_front_state_commit(FACTORY_FRONT_STAGE_COPYING_RAW);
  if (!copy_flash_to_code(RAW_SLOT_BASE + RAW_HEADER_SIZE, RAW_CODE_BASE,
                          raw_header.body_len))
    restore_factory_or_halt(FACTORY_FRONT_STAGE_FAILBACK_LATCH);
#endif

  if (!patch_vector(0x0003u, 0x2403u) ||
      !patch_vector(0x000Bu, 0x240Bu) ||
      !patch_vector(0x0013u, 0x2413u) ||
      !patch_vector(0x001Bu, 0x241Bu) ||
      !patch_vector(0x0023u, 0x2423u) ||
      !patch_vector(0x002Bu, 0x242Bu))
    restore_factory_or_halt(FACTORY_FRONT_STAGE_FAILBACK_LATCH);
  FACTORY_FRONT_CANDIDATE = FACTORY_FRONT_CANDIDATE_MAGIC;
  factory_front_state_commit(FACTORY_FRONT_STAGE_RAW_READY);
  /* A second CC31 makes RAW startup a true reset epoch. The persistent reset
   * dispatcher validates RAW_READY+cookie and only then jumps to 0x2400. */
  REG_CPU_RESET = CPU_RESET_TRIGGER;
  halt_fail_closed();
}
