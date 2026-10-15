#ifndef FACTORY_FRONT_LOADER_REGS_H
#define FACTORY_FRONT_LOADER_REGS_H

#include "../handmade/src/types.h"

#define XREG8(address) (*(__xdata volatile uint8_t *)(address))

#define FLASH_BUF                    ((__xdata volatile uint8_t *)0x7000)
#define FLASH_BUFFER_SIZE            0x1000u
#define FLASH_READ_CHUNK_SIZE        (FLASH_BUFFER_SIZE - 1u)

#define REG_FLASH_CON                XREG8(0xC89F)
#define REG_FLASH_ADDR_LO            XREG8(0xC8A1)
#define REG_FLASH_ADDR_MD            XREG8(0xC8A2)
#define REG_FLASH_DATA_LEN_HI        XREG8(0xC8A3)
#define REG_FLASH_DATA_LEN_LO        XREG8(0xC8A4)
#define REG_FLASH_DIV                XREG8(0xC8A6)
#define REG_FLASH_CSR                XREG8(0xC8A9)
#define REG_FLASH_CMD                XREG8(0xC8AA)
#define REG_FLASH_ADDR_HI            XREG8(0xC8AB)
#define REG_FLASH_ADDR_LEN           XREG8(0xC8AC)
#define REG_FLASH_MODE               XREG8(0xC8AD)
#define REG_FLASH_BUF_OFFSET_LO      XREG8(0xC8AE)
#define REG_FLASH_BUF_OFFSET_HI      XREG8(0xC8AF)

#define REG_DMA_CHAN_CTRL2           XREG8(0xC8B6)
#define REG_DMA_TRIGGER              XREG8(0xC8B8)
#define REG_DMA_CONFIG               XREG8(0xC8D4)
#define REG_DMA_STATUS               XREG8(0xC8D6)
#define REG_DMA_STATUS2              XREG8(0xC8D8)

#define REG_CPU_EXEC_STATUS_2        XREG8(0xCA81)
#define REG_INT_AUX_STATUS           XREG8(0xC805)
#define REG_CPU_RESET                XREG8(0xCC31)

#define DMA_CHAN_CTRL2_ACTIVE        0x80u
#define DMA_TRIGGER_START            0x01u
#define DMA_STATUS_DONE              0x04u
#define DMA_STATUS_ERROR             0x08u
#define DMA_STATUS2_TRIGGER          0x01u
#define DMA_CONFIG_DISABLE           0x00u
#define FLASH_ADDR_LEN_MASK          0xFCu
#define FLASH_ADDR_LEN_3BYTE         0x03u
#define FLASH_MODE_ENABLE            0x01u
#define FLASH_CMD_READ               0x03u
#define CPU_RESET_TRIGGER            0x01u

#endif /* FACTORY_FRONT_LOADER_REGS_H */
