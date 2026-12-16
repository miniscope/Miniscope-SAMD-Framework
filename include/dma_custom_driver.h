/**
@file
@brief Custom driver functions that the generated ASF driver does not have (dma_custom_driver.c).
@author Takuya
*/

#ifndef MS_CUSTOM_DRIVER_H_
#define MS_CUSTOM_DRIVER_H_

#include <utils.h>

/**
@brief Driver function for setting the BTCTRL register.
@param channel DMA channel number
@param src value of the BTCTRL register.
@return 0 (ERR_NONE)
*/
int32_t _dma_set_BTCTRL(const uint8_t channel, uint32_t src);


/**
@brief Next descriptor address of a running channel, from its write-back descriptor.
@param channel DMA channel number
@return DESCADDR.reg value of the specified DMA channel
*/
uint32_t _dma_get_DESCADDR(const uint8_t channel);

/**
@brief Set the next descriptor address (DESCADDR) of a channel.
@param channel DMA channel number
@param src address of the next descriptor
@return 0 (ERR_NONE)
*/
int32_t _dma_set_DESCADDR(const uint8_t channel, uint32_t src);

/**
@brief Beats left in the current block, from the write-back descriptor. Read after disabling the channel.
@param channel DMA channel number
*/
uint16_t _dma_get_WRB_data(uint8_t channel);

typedef void (*dmac_cb_t)(void);

/**
@brief Set the transfer-complete callback of a DMA channel.
*/
void dmac_register_callback(uint32_t ch, dmac_cb_t cb);

#endif /* MS_CUSTOM_DRIVER_H_ */
