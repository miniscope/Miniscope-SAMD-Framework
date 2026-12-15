/**
@file
@brief Fills the protobuf buffer header (HEADER_PROTOBUF_ENABLE) from the device state.
The header area after the preamble word holds one wlms.BufferHeader message, framed by
MS_header_frame.c (length byte, message, zero padding, CRC-32). Schema: proto/wlms_header.proto.
@author Marcel
*/

#include <atmel_start.h>
#include "MS_config.h"
#include "MS_definitions.h"

#ifdef HEADER_PROTOBUF_ENABLE

#include "MS_header_frame.h"

volatile uint32_t headerEncodeFailures = 0; // messages that did not fit the header area

void setBufferHeaderProtobuf(volatile uint32_t *areaWords, uint32_t dataBytes)
{
	wlms_BufferHeader h = wlms_BufferHeader_init_zero;

	// has_fw_version set: encoded even for version 0.0.0, so the version always leads the message
	h.has_fw_version   = true;
	h.fw_version.major = FW_VERSION_MAJOR;
	h.fw_version.minor = FW_VERSION_MINOR;
	h.fw_version.patch = FW_VERSION_PATCH;
	h.packet_type = wlms_PacketType_PACKET_TYPE_IMAGE;
	h.device_id   = DEVICE_ID;
	h.timestamp_source = wlms_TimestampSource_TIMESTAMP_SOURCE_TC1;
	#ifdef RTC_TIMESTAMP_ENABLE
	if (rtcIsRunning()) h.timestamp_source = wlms_TimestampSource_TIMESTAMP_SOURCE_RTC;
	#endif

	h.frame_number    = frameNum;
	h.buffer_count    = bufferCount;
	h.buffer_in_frame = frameBufferCount;
	h.tx_backlog      = (bufferCount >= writeBufferCount) ? bufferCount - writeBufferCount : 0;
	#if defined(DMA_TO_SPI_ENABLE) || defined(DMA_TO_USART_ENABLE)
	// The SD write path is compiled out on the optical link, so droppedBufferCount never
	// moves there; sdoOverrunCount carries the losses that path can actually suffer.
	h.buffers_lost = droppedBufferCount + sdoOverrunCount;
	#else
	h.buffers_lost = droppedBufferCount;
	#endif
	h.timestamp_ms = getCurrentTimeMS() - startTimeMS;
	h.pixel_bytes  = dataBytes;

	h.battery_voltage_raw = battVolt;
	h.input_voltage_raw   = wptVolt;
	if (mcuTempCentiC != MCU_TEMP_INVALID) {
		h.has_mcu_temp_centi_c = true;
		h.mcu_temp_centi_c     = mcuTempCentiC;
	}
	#ifdef PYTHON480_SENSOR_ENABLE
	h.sensor_temp_raw = sensorTempRaw;
	// Reference line captured at the start of this frame: it repeats 4 values (pixel index % 4) that
	// differ by at most 1 count, so send their rounded average
	uint32_t ref = blackRefLine[0];
	h.black_ref = ((ref & 0xFF) + ((ref >> 8) & 0xFF) + ((ref >> 16) & 0xFF) + (ref >> 24) + 2) / 4;
	#endif

	// The header area is CPU-owned until the transmitter picks the buffer up, so nanopb may write
	// it through a plain pointer.
	if (!headerFrameEncode((uint8_t *)areaWords, HEADER_PB_AREA_BYTES, &h)) {
		headerEncodeFailures++;
	}
}

#endif // HEADER_PROTOBUF_ENABLE
