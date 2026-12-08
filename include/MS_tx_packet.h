/**
@file
@brief Variable-length packets on the optical link, sent when no image buffer is waiting.
Words: DUMMY_WORD_LENGTH dummy words, TX_PACKET_PREAMBLE, data_bytes (15:0) | message_id (31:16), data
zero padded to a word, CRC-32 (as zlib.crc32) over the data_bytes/message_id word and data.
message_id 1 is an image buffer, not a packet. Hosts that do not know packets skip them like dummy words.
@author Takuya
*/

#ifndef MS_TX_PACKET_H_
#define MS_TX_PACKET_H_

#include <stdbool.h>
#include <stdint.h>
#include "MS_config.h"

#define TX_PACKET_PREAMBLE			0xF8552ED8UL	// not PREAMBLE_WORD: >= 9 bits from it and the dummy words at any bit offset
#define TX_PACKET_OVERHEAD_BYTES	(4 * DUMMY_WORD_LENGTH + 12)	// dummy words, preamble, data_bytes/message_id, CRC
// message_id values (1 is the image buffer in wlms.PacketType, #40)
#define TX_MESSAGE_ID_DEVICE_INFO	0x02			// reply to TX_QUERY_DEVICE_INFO
#define TX_MESSAGE_ID_STATUS		0x03			// reply to TX_QUERY_STATUS
#define TX_MESSAGE_ID_CONFIG		0x04			// reply to TX_QUERY_CONFIG
#define TX_MESSAGE_ID_QUERY_UNKNOWN	0x05			// reply to a query kind this firmware does not know
#define TX_MESSAGE_ID_CMD_ACK		0x06			// answer to every IR command v2 frame (MS_callback.c)
#define TX_MESSAGE_ID_TEST			0xF0			// TX_TEST_PACKET_ENABLE

// IR query (command target 10): value bits 3:0 kind, 11:4 tag. Replies start with tag and kind.
#define TX_QUERY_DEVICE_INFO		0
#define TX_QUERY_STATUS				1
#define TX_QUERY_CONFIG				2
#define TX_QUERY_REPEAT_MS			250				// the same query again within this time is a repeat

#define TX_PACKET_MAX_DATA_BYTES	500				// bytes
#define TX_PACKET_SLOTS				8				// packets queued or in flight
#define TX_PACKET_SLOT_WORDS		((TX_PACKET_OVERHEAD_BYTES + TX_PACKET_MAX_DATA_BYTES + 3) / 4)
#define TX_PACKET_RESERVED_SLOTS	3				// test packets leave these free for answers and replies

/** CRC-32 (IEEE 802.3, reflected 0xEDB88320, the same as zlib.crc32) over @p length bytes. */
uint32_t txPacketCRC32(const uint8_t *bytes, uint32_t length);

/**
@brief Check value of an IR command v2 frame (MS_callback.c): CRC-16/CCITT-FALSE (poly 0x1021, init
0xFFFF, no reflection) over the 6-bit payloads of the ID, target, LSB, MSB and sequence bytes, low 12 bits.
*/
uint16_t irCommandCRC12(const uint8_t *payloads, uint32_t length);

/**
@brief Frame one packet into @p dst (@p dstWords words).
@return words written (TX_PACKET_OVERHEAD_BYTES / 4 + data words), 0 if it does not fit.
*/
uint32_t txPacketFrame(uint32_t *dst, uint32_t dstWords, uint16_t messageId, const uint8_t *data,
                       uint16_t dataBytes);

/**
@brief Copy one packet into the send queue and wake the transmitter. Safe from interrupts.
@return false if the queue is full or @p dataBytes exceeds TX_PACKET_MAX_DATA_BYTES (counted in txPacketsDropped).
*/
bool txPacketQueue(uint16_t messageId, const uint8_t *data, uint16_t dataBytes);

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

// IR command v2 answer: seq, status, target, value, CRC received, CRC computed (le16 each)
#define IR_ACK_OK					0	// applied
#define IR_ACK_BAD_CRC				1	// frame complete but the check failed: not applied
#define IR_ACK_INCOMPLETE			2	// frame broke off after the value: not applied (seq unknown: 0xFF)
#define IR_ACK_UNKNOWN_TARGET		3	// valid frame, target this firmware does not have
#define IR_ACK_DUPLICATE			4	// same frame again (a retry after a lost answer): not applied again
void txCommandAck(uint8_t seq, uint8_t status, uint8_t target, uint16_t value, uint16_t crcReceived,
                  uint16_t crcComputed);

void txQueryRespond(uint16_t value);                    // from the IR command handler
extern volatile uint32_t txQueriesAnswered;

#endif /* MS_TX_PACKET_H_ */
