#ifndef _DMA_REG_H_
#define _DMA_REG_H_

/*
 * AXI DMA Register Map (the same for MM2S and S2MM with offset)
 * Base offset: 0x00 for MM2S, 0x30 for S2MM
 */


// Common offset
#define MM2S_DMACR       0x00  // MM2S DMA Control Reg
#define MM2S_DMASR       0x04  // MM2S DMA Status Reg
#define MM2S_SRCADDR     0x18  // Source Address (Lower 32 bits of address)
#define MM2S_LENGTH      0x28  // Transfer Length [25:0]

#define S2MM_DMACR       0x30  // S2MM DMA Control Reg
#define S2MM_DMASR       0x34  // S2MM DMA Status Reg
#define S2MM_DSTADDR     0x48  // Destination Address	(Lower 32 bits of address)
#define S2MM_LENGTH      0x58  // Transfer Length


// Control bits
#define DMA_CR_RUN              (1 << 0)  // Run/Stop bit for DMA
#define DMA_CR_HALT             (0 << 0)  // Halt(Stop) DMA
#define DMA_CR_RESET     	    (1 << 2)  // Reset DMA
#define DMA_CR_IOC_IRQEN        (1 << 12)
#define DMA_CR_DLY_IRQEN        (1 << 13)
#define DMA_CR_ERR_IRQEN        (1 << 14)



// Status bits
/**
 * <<DMA_SR_IDLE>>
 * - For Direct Register Mode 	--> The current transfer has completed
 * - For S/G Mode				--> SG Engine has reached the tail pointer for associated channel and all queued desciptors has processed
 * */
#define DMA_SR_HALTED    (1 << 0)
#define DMA_SR_IDLE      (1 << 1)
#define DMA_SR_IOC_IRQ   (1 << 12)
#define DMA_SR_ERR_IRQ   (1 << 14)

// Helper macros
#define DMA_IS_HALTED(v) ((v) & DMA_SR_HALTED)
#define DMA_IS_IDLE(v)   ((v) & DMA_SR_IDLE)

// Functions to operate DMA registers (inline helpers)
static inline void dma_reg_write(void __iomem *base, u32 offset, u32 val)
{
    iowrite32(val, base + offset);
}

static inline u32 dma_reg_read(void __iomem *base, u32 offset)
{
    return ioread32(base + offset);
}

void print_hexdump(const void *data, size_t len);

#endif