/**
@file
@brief DMA functions missing in the Atmel START driver. Kept here so the generated hpl_dmac.c and
hpl_dma.h stay unmodified and START can regenerate them.
@author DAharoni, Takuya
*/

#include <atmel_start.h>
#include <hpl_dma.h>
#include "MS_config.h"
#include "MS_definitions.h"
#include "dma_custom_driver.h"

// Defined (not static) in the generated hpl_dmac.c
extern DmacDescriptor _descriptor_section[DMAC_CH_NUM];
extern DmacDescriptor _write_back_section[DMAC_CH_NUM];

int32_t _dma_set_BTCTRL(const uint8_t channel, uint32_t src)
{
	DMAC_CRITICAL_SECTION_ENTER();
	_descriptor_section[channel].BTCTRL.reg = src;
	DMAC_CRITICAL_SECTION_LEAVE();
	return ERR_NONE;
}

int32_t _dma_set_DESCADDR(const uint8_t channel, uint32_t src)
{
	DMAC_CRITICAL_SECTION_ENTER();
	_descriptor_section[channel].DESCADDR.reg = src;
	DMAC_CRITICAL_SECTION_LEAVE();
	return ERR_NONE;
}

uint32_t _dma_get_DESCADDR(const uint8_t channel)
{
	return _write_back_section[channel].DESCADDR.reg;
}

uint16_t _dma_get_WRB_data(uint8_t channel)
{
	return _write_back_section[channel].BTCNT.reg;
}

void dmac_register_callback(uint32_t ch, dmac_cb_t cb)
{
	struct _dma_resource *resource;

	_dma_get_channel_resource(&resource, ch);
	resource->dma_cb.transfer_done = (void (*)(struct _dma_resource *))cb; // cb ignores the argument

	// Hard coded so should be fixed. Also not sure why this is really needed.
	#ifdef DMA_TO_SPI_ENABLE
	resource->back = &SPI_0;
	#endif
	#ifdef DMA_TO_USART_ENABLE
	resource->back = &USART_0;
	#endif
}
