/**
@file
@brief Variable-length packets on the optical link, sent when no image buffer is waiting.
Words: TX_PACKET_LEADIN_WORDS dummy words, TX_PACKET_SYNC, length (15:0) | type (23:16) | sequence
(31:24), payload zero padded to a word, CRC-32 (as zlib.crc32) over the length word and payload.
Hosts that do not know packets skip them like dummy words.
@author Takuya
*/

#ifndef MS_TX_PACKET_H_
#define MS_TX_PACKET_H_

#include <stdbool.h>
#include <stdint.h>

#define TX_PACKET_SYNC				0xF8552ED8UL	// >= 9 bits from the preamble and dummy words at any bit offset
#define TX_PACKET_LEADIN_WORD		0xFF00CCCCUL	// DUMMY_WORD
#ifndef TX_PACKET_LEADIN_WORDS
#define TX_PACKET_LEADIN_WORDS		10				// as in an image buffer (DUMMY_WORD_LENGTH); with 2, ~20% of back-to-back packets were lost
#endif
#define TX_PACKET_OVERHEAD_BYTES	(4 * TX_PACKET_LEADIN_WORDS + 12)	// lead-in, sync, length/type/sequence, CRC
#define TX_PACKET_TYPE_TEST			0xF0			// TX_TEST_PACKET_ENABLE

#ifndef TX_PACKET_MAX_PAYLOAD
#define TX_PACKET_MAX_PAYLOAD		500				// bytes
#endif
#ifndef TX_PACKET_SLOTS
#define TX_PACKET_SLOTS				8				// packets queued or in flight
#endif
#define TX_PACKET_SLOT_WORDS		((TX_PACKET_OVERHEAD_BYTES + TX_PACKET_MAX_PAYLOAD + 3) / 4)

/** CRC-32 (IEEE 802.3, reflected 0xEDB88320, the same as zlib.crc32) over @p length bytes. */
uint32_t txPacketCRC32(const uint8_t *bytes, uint32_t length);

/**
@brief Frame one packet into @p dst (@p dstWords words).
@return words written (TX_PACKET_OVERHEAD_BYTES / 4 + payload words), 0 if it does not fit.
*/
uint32_t txPacketFrame(uint32_t *dst, uint32_t dstWords, uint8_t type, uint8_t seq,
                       const uint8_t *payload, uint16_t length);

#ifndef TX_PACKET_HOST_TEST
/**
@brief Copy one packet into the send queue and wake the transmitter. Safe from interrupts.
@return false if the queue is full or @p length exceeds TX_PACKET_MAX_PAYLOAD (counted in txPacketsDropped).
*/
bool txPacketQueue(uint8_t type, const uint8_t *payload, uint16_t length);

// For the transmitter (MS_dma.c), called with interrupts disabled
bool txPacketNext(const volatile uint32_t **start, uint32_t *words); // oldest packet not yet started
void txPacketStarted(void); // the packet from txPacketNext() was handed to the DMAC
void txPacketDone(void);    // the oldest started packet has been read by the DMAC; its slot is free
void txPacketReset(void);

extern volatile uint32_t txPacketsQueued;
extern volatile uint32_t txPacketsSent;
extern volatile uint32_t txPacketsDropped;

#ifdef TX_TEST_PACKET_ENABLE
void txTestPacket(void);
#endif
#endif // TX_PACKET_HOST_TEST

#endif /* MS_TX_PACKET_H_ */
