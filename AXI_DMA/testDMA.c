/*
* Copyright (C) 2013 - 2016  Xilinx, Inc.  All rights reserved.
*
* Permission is hereby granted, free of charge, to any person
* obtaining a copy of this software and associated documentation
* files (the "Software"), to deal in the Software without restriction,
* including without limitation the rights to use, copy, modify, merge,
* publish, distribute, sublicense, and/or sell copies of the Software,
* and to permit persons to whom the Software is furnished to do so,
* subject to the following conditions:
*
* The above copyright notice and this permission notice shall be included
* in all copies or substantial portions of the Software.
*
* THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
* IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
* FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT.
* IN NO EVENT SHALL XILINX  BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY,
* WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN
* CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
*
* Except as contained in this notice, the name of the Xilinx shall not be used
* in advertising or otherwise to promote the sale, use or other dealings in this
* Software without prior written authorization from Xilinx.
*
*/

#include <linux/module.h>
#include <linux/init.h>
#include <linux/dma-mapping.h>
#include <linux/of.h>
#include <linux/platform_device.h>
#include <linux/of_device.h>
#include <linux/io.h>
#include <linux/slab.h>
#include <linux/printk.h>
#include <linux/kernel.h>
#include <linux/types.h>
#include <linux/delay.h>


#include "dma_reg.h"					//>> DMA Register Map


#define DMA_BUFFER_SIZE 4096			// 4KB

struct dma_dev {
	void __iomem *regs;
	dma_addr_t dma_handle_tx;
	dma_addr_t dma_handle_rx;
	void *cpu_addr_tx;
	void *cpu_addr_rx;
	size_t dma_buf_size;
	resource_size_t start;
	resource_size_t size;
	struct device *dev;
};



void print_hexdump(const void *data, size_t len)
{
    const u8 *p = data;
    size_t i, j;

    for (i = 0; i < len; i += 16) {
        char line[80];
        int pos = 0;

        pos += snprintf(line + pos, sizeof(line) - pos, "%04zx: ", i);
        for (j = 0; j < 16 && i + j < len; j++)
            pos += snprintf(line + pos, sizeof(line) - pos, "%02x ", p[i + j]);
        for (; j < 16; j++)
            pos += snprintf(line + pos, sizeof(line) - pos, "   ");

        pos += snprintf(line + pos, sizeof(line) - pos, " |");
        for (j = 0; j < 16 && i + j < len; j++) {
            unsigned char c = p[i + j];
            pos += snprintf(line + pos, sizeof(line) - pos, "%c",
                            (c >= 32 && c < 127) ? c : '.');
        }
        snprintf(line + pos, sizeof(line) - pos, "|\n");

        pr_info("%s", line);
    }
}


static void dma_reset(struct dma_dev *priv){
	pr_info("\nRESET DMA\n");
	/* Reset channel and wait until reset bit clears */
	dma_reg_write(priv->regs, S2MM_DMACR, DMA_CR_RESET);
    dma_reg_write(priv->regs, MM2S_DMACR, DMA_CR_RESET);
}

static void dma_halt(struct dma_dev *priv){

	pr_info("\nHALT DMA\n");
	/* Halt the DMA */
	dma_reg_write(priv->regs, S2MM_DMACR, DMA_CR_HALT);
    dma_reg_write(priv->regs, MM2S_DMACR, DMA_CR_HALT);
}

static void dma_irq(struct dma_dev *priv){
	pr_info("\nENABLE IRQ\n");
	/* Enable IRQ */
	u32 val =  DMA_CR_IOC_IRQEN | DMA_CR_ERR_IRQEN;
	dma_reg_write(priv->regs, S2MM_DMACR, val);
	dev_info(priv->dev, "RX_CR=0x%08x\n", dma_reg_read(priv->regs, S2MM_DMACR));
	
    dma_reg_write(priv->regs, MM2S_DMACR, val);
    dev_info(priv->dev, "TX_CR=0x%08x\n", dma_reg_read(priv->regs, S2MM_DMACR));
}

static void dma_setaddress(struct dma_dev *priv, int offset){
	pr_info("\nSET SRC/DST ADDRESS\n");
	/* Write source address  */
    dma_reg_write(priv->regs, MM2S_SRCADDR, priv->dma_handle_tx);
    
    /* Write destination addr  */
    dma_reg_write(priv->regs, S2MM_DSTADDR, (priv->dma_handle_rx) + offset  );
}


static void dma_run(struct dma_dev *priv){
	pr_info("\n RUN DMA\n");
	/* Enable run DMA */
    dma_reg_write(priv->regs, MM2S_DMACR, DMA_CR_RUN);
    dma_reg_write(priv->regs, S2MM_DMACR, DMA_CR_RUN);
}

static void dma_setlength(struct dma_dev *priv, int len){
	/* Set length */
	dev_info(priv->dev, "Start TX len=%zu\n", len);
    dma_reg_write(priv->regs, MM2S_LENGTH, len);
    
    dev_info(priv->dev, "Start RX len=%zu\n", len);
    dma_reg_write(priv->regs, S2MM_LENGTH, len);
}

static void dma_wait_done(struct dma_dev *priv){
	u32 status_tx = dma_reg_read(priv->regs, MM2S_DMASR);
	u32 status_rx = dma_reg_read(priv->regs, S2MM_DMASR);
	
	dev_info(priv->dev, "Waiting for TX done ...\n");
	while(!(status_tx & DMA_SR_IDLE) || !(status_tx & DMA_SR_IOC_IRQ)){
		status_tx = dma_reg_read(priv->regs, MM2S_DMASR);
	}
	
	dev_info(priv->dev, "Waiting for RX done ...\n");
	while(!(status_rx & DMA_SR_IDLE) || !(status_rx & DMA_SR_IOC_IRQ)){
		status_rx = dma_reg_read(priv->regs, S2MM_DMASR);
	}
}


/*----------------------------------------*/
static void random_data_tx_buffer(struct dma_dev  *priv, int bytes_total){
	/* 1 Block = 4 Bytes = 32 bits */
	int no_blocks = bytes_total / 4;	 		
	int i;
	const u32 data = 0x12345678;
	for(i = 0; i < no_blocks ; i++){
		((u32 *)priv->cpu_addr_tx)[i]= data | i;
	}
}


/**
 * DMA Probe
 * */

static int dma_probe(struct platform_device *pdev){
	struct resource *res;
	struct dma_dev *priv;
	
	int total_bytes = 0;
	int times;

	dev_info(&pdev->dev, "DMA probe start !\n");

	// Allocate mem for struct dma_dev
	priv = devm_kzalloc(&pdev->dev, sizeof(*priv), GFP_KERNEL);
	if(!priv){
		return -ENOMEM;
	}

	priv->dev = &pdev->dev;


	// Take resource from Device Tree
	res = platform_get_resource(pdev, IORESOURCE_MEM, 0);
	if(!res){
		dev_err(&pdev->dev, "Error resource MEM\n");
		return -ENODEV;
	}

	priv->start = res->start;
	priv->size = resource_size(res);

	// ioremap to access DMA regs
	priv->regs = devm_ioremap_resource(&pdev->dev, res);
	if(IS_ERR(priv->regs)){
		dev_err(&pdev->dev, "Error ioremap DMA regs\n");
		return PTR_ERR(priv->regs);
	}

	dev_info(&pdev->dev, "Resource DMA regs at %p (phys: 0x%lx)\n", priv->regs, (unsigned long)priv->start);

	// Save struct into pdev
	platform_set_drvdata(pdev, priv);



	// Allocate share DMA buffer coherent for CPU and DMA Engine
	priv->dma_buf_size = DMA_BUFFER_SIZE;

	priv->cpu_addr_tx = dma_alloc_coherent(&pdev->dev, priv->dma_buf_size, &priv->dma_handle_tx, GFP_KERNEL);
	if(!priv->cpu_addr_tx){
		dev_err(&pdev->dev, "Error alloc DMA buffer TX\n");
		return -ENOMEM;
	}

	priv->cpu_addr_rx = dma_alloc_coherent(&pdev->dev, priv->dma_buf_size, &priv->dma_handle_rx, GFP_KERNEL);
	if(!priv->cpu_addr_rx){
		dev_err(&pdev->dev, "Error alloc DMA buffer RX\n");
		return -ENOMEM;
	}
	
	/*((u32 *)priv->cpu_addr_tx)[0]= 0xEFBEADDE;
	((u32 *)priv->cpu_addr_tx)[1]= 0x11223344;
	((u32 *)priv->cpu_addr_tx)[2]= 0xABABABAB;
	((u32 *)priv->cpu_addr_tx)[3]= 0xCDCDCDCD;
	((u32 *)priv->cpu_addr_tx)[4]= 0x00001111;
	((u32 *)priv->cpu_addr_tx)[5]= 0x22223333;
	((u32 *)priv->cpu_addr_tx)[6]= 0x44445555;
	((u32 *)priv->cpu_addr_tx)[7]= 0x66667777;*/
	
	random_data_tx_buffer(priv, 64);	/* Total bytes in TX Buffer = 64 bytes */
	
	pr_info("\nTX BUFFER\n");
	print_hexdump(priv->cpu_addr_tx, 64); // Print 32 bytes of TX buffer

	
	pr_info("Clearing the destination register block...\n");
	memset(priv->cpu_addr_rx, 0, priv->dma_buf_size);

	pr_info("TX CPU=%p DMA=0x%pad\n", priv->cpu_addr_tx, &priv->dma_handle_tx);
	pr_info("RX CPU=%p DMA=0x%pad\n", priv->cpu_addr_rx, &priv->dma_handle_rx);
	
	
	/* Setup */
	dma_reset(priv);
	dma_halt(priv);
	dma_irq(priv);

	
	for(times = 0; times < 20 ;times++ ){
		total_bytes += 64;
		dma_setaddress(priv,times * 64);	/* Increase offset for RX address of DMA handle */
		dma_run(priv);
		dma_setlength(priv,64);
		dma_wait_done(priv);
	}
	
	/* Print information */
	pr_info("\nRX BUFFER\n");
	print_hexdump(priv->cpu_addr_rx, 4096); // Print 4096 bytes of RX buffer
	
	pr_info("TX STATUS REG =0x%08x\n", dma_reg_read(priv->regs, MM2S_DMASR));
	pr_info("RX STATUS REG =0x%08x\n", dma_reg_read(priv->regs, S2MM_DMASR));
	
	pr_info("Total Bytes DMA Transfer %d\n", total_bytes);

	return 0;
}

/**
 * DMA Remove
 * */
static int dma_remove(struct platform_device *pdev){
	struct dma_dev *priv = platform_get_drvdata(pdev);

	dev_info(&pdev->dev, "dma_fifo_driver remove !");

	if(priv->cpu_addr_rx && priv->cpu_addr_tx){
		dma_free_coherent(&pdev->dev, priv->dma_buf_size, priv->cpu_addr_rx, priv->dma_handle_rx);
		dma_free_coherent(&pdev->dev, priv->dma_buf_size, priv->cpu_addr_tx, priv->dma_handle_tx);
	}

	return 0;
}

static const struct of_device_id dma_of_ids[] = {
	{.compatible = "xlnx,axi-dma-1.00.a"},
	{}
};

static struct platform_driver dma_driver = {
	.driver = {
		.name = "axi_dma_driver",
		.owner = THIS_MODULE,
		.of_match_table = dma_of_ids,
	},
	.probe = dma_probe,
	.remove = dma_remove,
};


module_platform_driver(dma_driver);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("vinhtd11");
MODULE_DESCRIPTION("Simple AXI DMA driver");
