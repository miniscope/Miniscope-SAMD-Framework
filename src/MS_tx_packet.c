/**
@file
@brief Variable-length packets on the optical link: framing and send queue, see MS_tx_packet.h.
@author Takuya
*/

#include "MS_tx_packet.h"

// CRC-32, reflected polynomial 0xEDB88320, one nibble per lookup (16 entries instead of 256).
static const uint32_t txCrc32NibbleTable[16] = {
	0x00000000, 0x1DB71064, 0x3B6E20C8, 0x26D930AC, 0x76DC4190, 0x6B6B51F4, 0x4DB26158, 0x5005713C,
	0xEDB88320, 0xF00F9344, 0xD6D6A3E8, 0xCB61B38C, 0x9B64C2B0, 0x86D3D2D4, 0xA00AE278, 0xBDBDF21C
};

uint32_t txPacketCRC32(const uint8_t *bytes, uint32_t length)
{
	uint32_t crc = 0xFFFFFFFFUL;

	for (uint32_t i = 0; i < length; i++) {
		crc = txCrc32NibbleTable[(crc ^ bytes[i]) & 0x0F] ^ (crc >> 4);
		crc = txCrc32NibbleTable[(crc ^ (bytes[i] >> 4)) & 0x0F] ^ (crc >> 4);
	}

	return crc ^ 0xFFFFFFFFUL;
}

uint32_t txPacketFrame(uint32_t *dst, uint32_t dstWords, uint8_t type, uint8_t seq,
                       const uint8_t *payload, uint16_t length)
{
	const uint32_t payloadWords = ((uint32_t)length + 3) / 4;
	const uint32_t words = TX_PACKET_OVERHEAD_BYTES / 4 + payloadWords;

	if (words > dstWords) {
		return 0;
	}

	for (uint32_t i = 0; i < TX_PACKET_LEADIN_WORDS; i++) {
		*dst++ = TX_PACKET_LEADIN_WORD;
	}
	dst[0] = TX_PACKET_SYNC;
	dst[1] = (uint32_t)length | ((uint32_t)type << 16) | ((uint32_t)seq << 24);
	dst[1 + payloadWords] = 0; // last payload word: zero padding behind the payload
	uint8_t *bytes = (uint8_t *)&dst[2];
	for (uint32_t i = 0; i < length; i++) {
		bytes[i] = payload[i];
	}
	// The MCU and the host both see the words little endian, so the CRC covers memory order.
	dst[2 + payloadWords] = txPacketCRC32((const uint8_t *)&dst[1], 4 * (1 + payloadWords));

	return words;
}

#ifndef TX_PACKET_HOST_TEST

#include <atmel_start.h>
#include "MS_config.h"
#include "MS_definitions.h"

#if defined(DMA_TO_SPI_ENABLE) || defined(DMA_TO_USART_ENABLE)

// Fixed slots, used in order. Indices count up forever; slot = index % TX_PACKET_SLOTS.
// queued: [pktStart, pktHead), in flight: [pktDone, pktStart)
static uint32_t txPacketPool[TX_PACKET_SLOTS][TX_PACKET_SLOT_WORDS];
static uint16_t txPacketWords[TX_PACKET_SLOTS];
static volatile uint32_t pktHead  = 0;
static volatile uint32_t pktStart = 0;
static volatile uint32_t pktDone  = 0;

volatile uint32_t txPacketsQueued  = 0;
volatile uint32_t txPacketsSent    = 0;
volatile uint32_t txPacketsDropped = 0;

bool txPacketQueue(uint8_t type, const uint8_t *payload, uint16_t length)
{
	bool queued = false;

	CRITICAL_SECTION_ENTER()
	if (pktHead - pktDone < TX_PACKET_SLOTS && length <= TX_PACKET_MAX_PAYLOAD) {
		uint32_t slot = pktHead % TX_PACKET_SLOTS;
		txPacketWords[slot] = (uint16_t)txPacketFrame(txPacketPool[slot], TX_PACKET_SLOT_WORDS, type,
		                                              (uint8_t)txPacketsQueued, payload, length);
		txPacketsQueued++;
		pktHead++;
		queued = true;
	}
	else {
		txPacketsDropped++;
	}
	CRITICAL_SECTION_LEAVE()

	if (queued) {
		sdo_dma_transfer_control(false);
	}
	return queued;
}

bool txPacketNext(const volatile uint32_t **start, uint32_t *words)
{
	if (pktStart == pktHead) {
		return false;
	}
	uint32_t slot = pktStart % TX_PACKET_SLOTS;
	*start = txPacketPool[slot];
	*words = txPacketWords[slot];
	return true;
}

void txPacketStarted(void)
{
	pktStart++;
}

void txPacketDone(void)
{
	if (pktDone != pktStart) {
		pktDone++;
		txPacketsSent++;
	}
}

void txPacketReset(void)
{
	pktHead = pktStart = pktDone = 0;
}

#ifdef TX_TEST_PACKET_ENABLE
#ifndef TX_TEST_PACKET_MAX_LENGTH
#define TX_TEST_PACKET_MAX_LENGTH	400		// lengths step through 1..this; keep the step below coprime with it
#endif
#ifndef TX_TEST_PACKETS_PER_FRAME
#define TX_TEST_PACKETS_PER_FRAME	1
#endif
#define TX_TEST_PACKET_LENGTH_STEP	37

/**
@brief Debug: TX_TEST_PACKETS_PER_FRAME test packets per frame, lengths 1..TX_TEST_PACKET_MAX_LENGTH,
payload byte i = 31 * i + seq; from 12 bytes on, the first ones are frameNum, bufferCount, timestamp.
*/
void txTestPacket(void)
{
	static uint8_t payload[TX_TEST_PACKET_MAX_LENGTH];
	static uint32_t n = 0;

	for (uint32_t k = 0; k < TX_TEST_PACKETS_PER_FRAME; k++, n++) {
		uint16_t length = (uint16_t)(1 + (n * TX_TEST_PACKET_LENGTH_STEP) % TX_TEST_PACKET_MAX_LENGTH);
		uint8_t seq = (uint8_t)txPacketsQueued; // the sequence number txPacketQueue will give it

		for (uint32_t i = 0; i < length; i++) {
			payload[i] = (uint8_t)(31 * i + seq);
		}
		if (length >= 12) {
			uint32_t fields[3] = {frameNum, bufferCount, getCurrentTimeMS() - startTimeMS};
			for (uint32_t i = 0; i < 12; i++) {
				payload[i] = (uint8_t)(fields[i / 4] >> (8 * (i % 4)));
			}
		}
		txPacketQueue(TX_PACKET_TYPE_TEST, payload, length);
	}
}
#endif // TX_TEST_PACKET_ENABLE

#endif // DMA_TO_SPI_ENABLE || DMA_TO_USART_ENABLE
#endif // TX_PACKET_HOST_TEST
