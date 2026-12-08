/**
@file
@brief Variable-length packets on the optical link: framing and send queue, see MS_tx_packet.h.
@author Takuya
*/

#include <atmel_start.h>
#include "MS_definitions.h"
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

uint16_t irCommandCRC12(const uint8_t *payloads, uint32_t length)
{
	uint16_t crc = 0xFFFF;

	for (uint32_t i = 0; i < length; i++) {
		crc ^= (uint16_t)payloads[i] << 8;
		for (int k = 0; k < 8; k++) {
			crc = (crc & 0x8000) ? (uint16_t)((crc << 1) ^ 0x1021) : (uint16_t)(crc << 1);
		}
	}
	return crc & 0x0FFF;
}

uint32_t txPacketFrame(uint32_t *dst, uint32_t dstWords, uint16_t messageId, const uint8_t *data,
                       uint16_t dataBytes)
{
	const uint32_t dataWords = ((uint32_t)dataBytes + 3) / 4;
	const uint32_t words = TX_PACKET_OVERHEAD_BYTES / 4 + dataWords;

	if (words > dstWords) {
		return 0;
	}

	// the dummy words of an image buffer (2 were too few for back-to-back packets)
	for (uint32_t i = 0; i < DUMMY_WORD_LENGTH; i++) {
		*dst++ = DUMMY_WORD;
	}
	dst[0] = TX_PACKET_PREAMBLE;
	dst[1] = (uint32_t)dataBytes | ((uint32_t)messageId << 16);
	dst[1 + dataWords] = 0; // last data word: zero padding behind the data
	uint8_t *bytes = (uint8_t *)&dst[2];
	for (uint32_t i = 0; i < dataBytes; i++) {
		bytes[i] = data[i];
	}
	// The MCU and the host both see the words little endian, so the CRC covers memory order.
	dst[2 + dataWords] = txPacketCRC32((const uint8_t *)&dst[1], 4 * (1 + dataWords));

	return words;
}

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

bool txPacketQueue(uint16_t messageId, const uint8_t *data, uint16_t dataBytes)
{
	bool queued = false;
	// test packets leave TX_PACKET_RESERVED_SLOTS free for answers and replies
	uint32_t slots = messageId == TX_MESSAGE_ID_TEST ? TX_PACKET_SLOTS - TX_PACKET_RESERVED_SLOTS : TX_PACKET_SLOTS;

	CRITICAL_SECTION_ENTER()
	if (pktHead - pktDone < slots && dataBytes <= TX_PACKET_MAX_DATA_BYTES) {
		uint32_t slot = pktHead % TX_PACKET_SLOTS;
		txPacketWords[slot] = (uint16_t)txPacketFrame(txPacketPool[slot], TX_PACKET_SLOT_WORDS, messageId,
		                                              data, dataBytes);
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
data byte i = 31 * i; from 12 bytes on, the first ones are frameNum, bufferCount, timestamp.
*/
void txTestPacket(void)
{
	static uint8_t data[TX_TEST_PACKET_MAX_LENGTH];
	static uint32_t n = 0;

	for (uint32_t k = 0; k < TX_TEST_PACKETS_PER_FRAME; k++, n++) {
		uint16_t dataBytes = (uint16_t)(1 + (n * TX_TEST_PACKET_LENGTH_STEP) % TX_TEST_PACKET_MAX_LENGTH);

		for (uint32_t i = 0; i < dataBytes; i++) {
			data[i] = (uint8_t)(31 * i);
		}
		if (dataBytes >= 12) {
			uint32_t fields[3] = {frameNum, bufferCount, getCurrentTimeMS() - startTimeMS};
			for (uint32_t i = 0; i < 12; i++) {
				data[i] = (uint8_t)(fields[i / 4] >> (8 * (i % 4)));
			}
		}
		txPacketQueue(TX_MESSAGE_ID_TEST, data, dataBytes);
	}
}
#endif // TX_TEST_PACKET_ENABLE

// ---- IR command v2 answers ----

void txCommandAck(uint8_t seq, uint8_t status, uint8_t target, uint16_t value, uint16_t crcReceived,
                  uint16_t crcComputed)
{
	uint8_t p[9] = {seq, status, target,
	                (uint8_t)value, (uint8_t)(value >> 8),
	                (uint8_t)crcReceived, (uint8_t)(crcReceived >> 8),
	                (uint8_t)crcComputed, (uint8_t)(crcComputed >> 8)};
	txPacketQueue(TX_MESSAGE_ID_CMD_ACK, p, sizeof(p));
}

// ---- IR queries: the reply goes into the stream as a packet, in the next idle time ----

volatile uint32_t txQueriesAnswered = 0;

typedef struct {
	uint8_t  bytes[TX_PACKET_MAX_DATA_BYTES];
	uint16_t length;
} txReply;

static void put8(txReply *r, uint32_t v)
{
	if (r->length < TX_PACKET_MAX_DATA_BYTES) r->bytes[r->length++] = (uint8_t)v;
}
static void put16(txReply *r, uint32_t v) { put8(r, v); put8(r, v >> 8); }
static void put32(txReply *r, uint32_t v) { put16(r, v); put16(r, v >> 16); }
static void putText(txReply *r, const char *text)
{
	while (*text) put8(r, (uint8_t)*text++);
}
static void putDecimal(txReply *r, uint32_t v)
{
	char digits[10];
	int n = 0;
	do { digits[n++] = (char)('0' + v % 10); v /= 10; } while (v && n < 10);
	while (n) put8(r, (uint8_t)digits[--n]);
}
static void putHex(txReply *r, uint32_t v, int nibbles)
{
	while (nibbles--) put8(r, (uint8_t)"0123456789abcdef"[(v >> (4 * nibbles)) & 0xF]);
}

/**
@brief Answer an IR query with one packet: DEVICE_INFO (version record and text), STATUS
(counters, voltages, temperatures) or CONFIG (image and ring settings), fields as written below.
*/
void txQueryRespond(uint16_t value)
{
	static txReply r; // replies come from the IR interrupt only, one at a time
	static uint16_t lastValue = 0xFFFF;
	static uint32_t lastMS = 0;
	uint8_t kind = value & 0x0F;
	uint8_t tag  = (value >> 4) & 0xFF;
	uint16_t messageId;

	// v1 hosts send each command twice in a burst: answer once
	uint32_t now = getCurrentTimeMS();
	if (value == lastValue && now - lastMS < TX_QUERY_REPEAT_MS) {
		return;
	}
	lastValue = value;
	lastMS = now;

	r.length = 0;
	put8(&r, tag);
	put8(&r, kind);

	switch (kind) {
		case TX_QUERY_DEVICE_INFO:
		messageId = TX_MESSAGE_ID_DEVICE_INFO;
		#ifdef VERSION_SIDEBAND_ENABLE
		for (uint32_t i = 0; i < VERSION_RECORD_LENGTH; i++) put8(&r, versionRecordByte(i));
		#else
		for (uint32_t i = 0; i < 32; i++) put8(&r, 0);
		#endif
		putText(&r, "Miniscope-SAMD-Framework fw ");
		putDecimal(&r, FW_VERSION_MAJOR); put8(&r, '.');
		putDecimal(&r, FW_VERSION_MINOR); put8(&r, '.');
		putDecimal(&r, FW_VERSION_PATCH);
		putText(&r, " git ");
		putHex(&r, FW_GIT_HASH, 8);
		if (FW_GIT_DIRTY) putText(&r, "-dirty");
		putText(&r, " dev ");
		putDecimal(&r, DEVICE_ID);
		break;

		case TX_QUERY_STATUS:
		messageId = TX_MESSAGE_ID_STATUS;
		put32(&r, getCurrentTimeMS());
		put32(&r, getCurrentTimeMS() - startTimeMS);
		put32(&r, frameNum);
		put32(&r, bufferCount);
		put32(&r, writeBufferCount);
		put32(&r, droppedBufferCount + sdoOverrunCount);
		put32(&r, txPacketsQueued);
		put32(&r, txPacketsSent);
		put32(&r, txPacketsDropped);
		put32(&r, ((sdoMaxBacklog & 0xFF) << 24) | ((sdoSkippedResume & 0xFF) << 16)
		          | ((sdoPhaseErr & 0xFF) << 8) | (sdoSlipCount & 0xFF));
		put32(&r, txQueriesAnswered);
		put16(&r, battVolt);
		put16(&r, wptVolt);
		put32(&r, (uint32_t)mcuTempCentiC);
		#ifdef PYTHON480_SENSOR_ENABLE
		put8(&r, sensorTempRaw);
		put32(&r, blackRefLine[0]);
		#else
		put8(&r, 0);
		put32(&r, 0);
		#endif
		break;

		case TX_QUERY_CONFIG:
		messageId = TX_MESSAGE_ID_CONFIG;
		put16(&r, image_width);
		put16(&r, image_height);
		put16(&r, roi_x_shift);
		put16(&r, roi_y_shift);
		put8(&r, subsampleEnable);
		put8(&r, FRAME_RATE);
		put8(&r, NUM_BUFFERS);
		put8(&r, BUFFER_BLOCK_LENGTH);
		put8(&r, BUFFER_HEADER_LENGTH);
		put8(&r, BUFFER_HEADER_LAYOUT_VERSION);
		put8(&r, DEVICE_ID);
		#ifdef PRESET_HEADER_ENABLE
		put16(&r, EXCITATION_LED_VALUE); // what startRecording() sets with preset headers
		put16(&r, 1);
		#else
		put16(&r, getPropFromHeader(HEADER_LED_POS));
		put16(&r, getPropFromHeader(HEADER_GAIN_POS));
		#endif
		put16(&r, ledSetByIR);
		put16(&r, gainSetByIR);
		break;

		default:
		messageId = TX_MESSAGE_ID_QUERY_UNKNOWN;
		break;
	}

	if (txPacketQueue(messageId, r.bytes, r.length)) {
		txQueriesAnswered++;
	}
}

#endif // DMA_TO_SPI_ENABLE || DMA_TO_USART_ENABLE
