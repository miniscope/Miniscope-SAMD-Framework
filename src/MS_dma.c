/**
@file
@brief DMA related functions
@author Takuya
*/

#include "MS_config.h"
#include "MS_definitions.h"
#include "dma_custom_driver.h"

#include <hpl_dmac_config.h>
#ifdef PYTHON480_ENABLE
#include <hpl_pcc_config.h>
#endif 
#include <hpl_dma.h>

COMPILER_ALIGNED(16)
volatile DmacDescriptor TXLinkedList[NUM_BUFFERS];

#if defined(DMA_TO_SPI_ENABLE) || defined(DMA_TO_USART_ENABLE)
#include "MS_tx_packet.h"

#ifdef SDO_32BIT_ENABLE
#define SDO_BEAT_BYTES		4
#endif
#ifdef SDO_8BIT_ENABLE
#define SDO_BEAT_BYTES		1
#endif
#define SDO_BUFFER_BEATS	(BUFFER_BLOCK_LENGTH * SDO_BLOCK_SIZE_IN_WORDS)

// The TX descriptor ring is fixed, but each descriptor is bound right before its block starts
// (the DMAC suspends after every block): image buffers in order, packets when no buffer waits.
enum { TX_BLOCK_NONE, TX_BLOCK_IMAGE, TX_BLOCK_PACKET };
static volatile uint32_t txBlocksStarted = 0;		// since TXLinkedListInit; TXLinkedList[txBlocksStarted % NUM_BUFFERS] goes next
static volatile uint32_t txBlocksDone = 0;			// blocks the DMAC has finished (txCountDone)
static volatile uint8_t  txBlockKind[NUM_BUFFERS];	// what each descriptor carried
static volatile uint16_t txImageBeats[NUM_BUFFERS];	// beats to send from each ring slot

// IR light also reaches the optical receiver, so the transmitter pauses at the next block boundary
// while IR bytes arrive. Buffers wait in the ring; the pause ends early before the ring fills up.
#define IR_TX_HOLD_MIN_MS	85		// from the first byte
#define IR_TX_HOLD_MS		20		// after each further IR byte
#define IR_TX_HOLD_MAX_MS	100		// per hold, and the minimum time between two holds
#define IR_TX_HOLD_MAX_BACKLOG	(NUM_BUFFERS - NUM_BUFFERS / 4)	// buffers waiting: resume
static volatile bool txHold = false;
static volatile uint32_t txHoldStartMS = 0;
static volatile uint32_t txHoldUntilMS = 0;
static volatile uint32_t txHoldEndedMS = 0;
#endif

#ifdef NANEYE_ENABLE
COMPILER_ALIGNED(16) // not sure if necessary
volatile DmacDescriptor NE_LinkedList[NUM_BUFFERS];// naneye linked list
#endif

#ifdef PYTHON480_ENABLE
COMPILER_ALIGNED(16)
volatile DmacDescriptor PCCLinkedList[NUM_BUFFERS];
#endif

#ifdef PYTHON480_SENSOR_ENABLE
volatile uint32_t blackRefLine[BLACKREF_LINE_WORDS];
#endif

#ifdef TEST_PRBS_BUFFER_ENABLE
// PRBS-15 generator (x^15 + x^14 + 1), period 32767
static uint16_t prbs15_state;

#define DMAC_SINK_MAX_BEATS (BUFFER_BLOCK_LENGTH * PCC_BLOCK_SIZE_IN_WORDS - (BUFFER_HEADER_LENGTH + DUMMY_WORD_LENGTH))
static uint32_t dmac_sink_buf[DMAC_SINK_MAX_BEATS];


// Reset to a fixed test seed. Using 0 here is fine; we map to 1.
static inline void prbs15_reset_default(void) {
	prbs15_state = 1u;  // change here if you want a different phase
}

// Reset using a caller-supplied seed (e.g. buffer index). 15-bit; 0 maps to 1.
static inline void prbs15_reset_seed(uint16_t seed) {
	prbs15_state = (uint16_t)(seed & 0x7FFFu);
	if (prbs15_state == 0) prbs15_state = 1u;
}

// Return 32 PRBS bits packed MSB-first into a 32-bit word.
static inline uint32_t prbs15_next_word(void) {
	uint32_t w = 0;
	for (int k = 0; k < 32; ++k) {
		uint16_t newbit = ((prbs15_state >> 14) ^ (prbs15_state >> 13)) & 1u; // taps 15,14
		prbs15_state = (uint16_t)(((prbs15_state << 1) | newbit) & 0x7FFFu);  // keep 15 bits
		if (prbs15_state == 0) prbs15_state = 1u;                              // avoid all-zero lockup
		w = (w << 1) | (prbs15_state & 1u);
	}
	return w;
}
#endif

void dmaEnable(void){
	#ifdef PYTHON480_ENABLE
	// Enables DMA Transfer complete interrupt. Should be put in better place
	DMAC->Channel[CONF_PCC_DMA_CHANNEL].CHINTENSET.reg = DMAC_CHINTENSET_TCMPL;
	
	// Sets the callback for when each DMA buffer is full
	camera_async_register_callback(&CAMERA_0, pcc_dma_cb);

	// This should already be done in init but trying here as well
	PCC->MR.reg = PCC_MR_CID(0x3) | PCC_MR_ISIZE(CONF_PCC_ISIZE) | CONF_PCC_FRSTS << PCC_MR_FRSTS_Pos
	| CONF_PCC_HALFS << PCC_MR_HALFS_Pos | CONF_PCC_ALWYS << PCC_MR_ALWYS_Pos
	| CONF_PCC_SCALE << PCC_MR_SCALE_Pos | PCC_MR_DSIZE(CONF_PCC_DSIZE);
	#endif

	#if defined(DMA_TO_SPI_ENABLE) || defined(DMA_TO_USART_ENABLE)
	//NVIC_SetPriority(DMAC_1_IRQn, 0);    // Set the Nested Vector Interrupt Controller (NVIC) priority for DMAC Channel 1
	//NVIC_EnableIRQ(DMAC_1_IRQn);         // Connect DMAC Channel 1 to Nested Vector Interrupt Controller (NVIC)
	DMAC->Channel[SDO_DMA_CHANNEL].CHINTENSET.reg = DMAC_CHINTENSET_TCMPL;
	//DMAC->Channel[SDO_DMA_CHANNEL].CHINTENSET.reg = DMAC_CHINTENSET_SUSP;
	//DMAC->Channel[SDO_DMA_CHANNEL].CHINTENSET.reg = DMAC_CHINTENSET_TERR;
	//DMAC->Channel[SDO_DMA_CHANNEL].CHINTENCLR.reg = 0;                    // Activate the transfer complete (TCMPL) interrupt on DMAC channel 0
	//DMAC->Channel[SDO_DMA_CHANNEL].CHPRILVL.reg = DMAC_CHPRILVL_PRILVL_LVL0;
	dmac_register_callback(SDO_DMA_CHANNEL, sdo_dma_transfer_complete_cb);
	#endif
	// registering the callbacks after DMA transfer, if transfer is completed
	// call the SDO_DMA transfer function
	#if 0 // HS CHECK should be #ifdef NANEYE_ENABLE
	DMAC->Channel[NE_DMA_CHANNEL].CHINTENSET.reg = DMAC_CHINTENSET_TCMPL;
	dmac_register_callback(NE_DMA_CHANNEL, sdo_dma_transfer_complete_cb);// HS CHECK, registers call back function for NanEYE camera
	#endif
	// goes into controlling function, if < 2 buffers, stops
}
// initiating TX linked list
#if defined(DMA_TO_SPI_ENABLE) || defined(DMA_TO_USART_ENABLE)
void TXLinkedListInit(void)
{
	// Start from a disabled channel, so the first block is loaded by setTXLinkedListPosition()
	if (DMAC->Channel[SDO_DMA_CHANNEL].CHCTRLA.bit.ENABLE) {
		DMAC->Channel[SDO_DMA_CHANNEL].CHCTRLA.bit.ENABLE = 0;
		while (DMAC->Channel[SDO_DMA_CHANNEL].CHCTRLA.bit.ENABLE)
		;
	}
	DMAC->Channel[SDO_DMA_CHANNEL].CHINTFLAG.reg = DMAC_CHINTFLAG_SUSP;

	// transfer linked list
	for (uint8_t i = 0; i < NUM_BUFFERS; i++) {
		if (i == (NUM_BUFFERS - 1)) TXLinkedList[i].DESCADDR.reg = (uint32_t)&TXLinkedList[0];
		// Last buffer in list. Need to loop back
		else TXLinkedList[i].DESCADDR.reg = (uint32_t)&TXLinkedList[i + 1];
		
		// Source and length are bound when the block starts (txBindNext)
		TXLinkedList[i].BTCNT.reg = 0;
		TXLinkedList[i].SRCADDR.reg = 0;
		txImageBeats[i] = SDO_BUFFER_BEATS;

		// We aren't actually using the STEPSIZE part of incrementing the source address.
		TXLinkedList[i].BTCTRL.reg = DMAC_BTCTRL_STEPSIZE(0) | (CONF_DMAC_STEPSEL_1 << DMAC_BTCTRL_STEPSEL_Pos)\
		| (CONF_DMAC_DSTINC_1 << DMAC_BTCTRL_DSTINC_Pos) | (CONF_DMAC_SRCINC_1 << DMAC_BTCTRL_SRCINC_Pos)\
		| DMAC_BTCTRL_BEATSIZE(CONF_DMAC_BEATSIZE_1) | DMAC_BTCTRL_BLOCKACT(CONF_DMAC_BLOCKACT_1 | 0x01)\
		| DMAC_BTCTRL_EVOSEL(CONF_DMAC_EVOSEL_1) | DMAC_BTCTRL_VALID;
		
		// SDO_DATA_REG address should be SERCOM data register. This is defined in MS_definition.h
		//TXLinkedList[i].DSTADDR.reg = (uint32_t) &sercom_sdo->SPI.DATA.reg;
		#ifdef DMA_TO_SPI_ENABLE
		TXLinkedList[i].DSTADDR.reg = (uint32_t) &sercom_sdo->SPI.DATA.reg;
		#elif defined(DMA_TO_USART_ENABLE)
		TXLinkedList[i].DSTADDR.reg = (uint32_t) &sercom_sdo->USART.DATA.reg;
		#endif
	}
	txBlocksStarted = 0;
	txBlocksDone = 0;
	txPacketReset();
}

#ifdef NANEYE_ENABLE

void NELinkedListInit(void)
{
	for (uint8_t i = 0; i < NUM_BUFFERS; i++) {
		if (i == (NUM_BUFFERS - 1)) NE_LinkedList[i].DESCADDR.reg = (uint32_t)&TXLinkedList[0];
		// Last buffer in list. Need to loop back
		else NE_LinkedList[i].DESCADDR.reg = (uint32_t)&NE_LinkedList[i + 1];
		
		// Daniel definition of linked list
		NE_LinkedList[i].BTCNT.reg = BUFFER_BLOCK_LENGTH * SDO_BLOCK_SIZE_IN_WORDS;

		// We aren't actually using the STEPSIZE part of incrementing the source address.
		NE_LinkedList[i].BTCTRL.reg = DMAC_BTCTRL_STEPSIZE(0) | (CONF_DMAC_STEPSEL_1 << DMAC_BTCTRL_STEPSEL_Pos)\
		| (CONF_DMAC_DSTINC_1 << DMAC_BTCTRL_DSTINC_Pos) | (CONF_DMAC_SRCINC_1 << DMAC_BTCTRL_SRCINC_Pos)\
		| DMAC_BTCTRL_BEATSIZE(CONF_DMAC_BEATSIZE_1) | DMAC_BTCTRL_BLOCKACT(CONF_DMAC_BLOCKACT_1 | 0x01)\
		| DMAC_BTCTRL_EVOSEL(CONF_DMAC_EVOSEL_1) | DMAC_BTCTRL_VALID;
		
		// For sending out data
		// DANIEL I think this is where the linked list get sent to a particular address
		#ifdef SDO_32BIT_ENABLE
		NE_LinkedList[i].DSTADDR.reg = (uint32_t)(&dataBuffer[i][0]) + NE_LinkedList[i].BTCNT.reg * 4;
		#endif
		#ifdef SDO_8BIT_ENABLE
		NE_LinkedList[i].DSTADDR.reg = (uint32_t)(&dataBuffer[i][0]) + NE_LinkedList[i].BTCNT.reg;
		#endif
		// Destination address when incrementing address needs to be the end address and not the start address.
		// I think the last scale multiplication needs to be either 3 or 5 but _dma_set_data_amount() uses a 4.
		
		NE_LinkedList[i].SRCADDR.reg = (uint32_t) &SERCOM4->SPI.DATA.reg; // SERCOM for NE Camera HS CHECK
// make sure to associate this SERCOM number in ATMEL Start
	}
	setNELinkedListPosition(0);
}

void setNELinkedListPosition(uint8_t pos)
{
	_dma_set_destination_address(NE_DMA_CHANNEL, (void *)NE_LinkedList[pos].DSTADDR.reg);
	_dma_set_data_amount(NE_DMA_CHANNEL, NE_LinkedList[pos].BTCNT.reg);
	_dma_set_BTCTRL(NE_DMA_CHANNEL, (void *)NE_LinkedList[pos].BTCTRL.reg); //block transfer control
	_dma_set_DESCADDR(NE_DMA_CHANNEL, NE_LinkedList[pos].DESCADDR.reg);
	_dma_set_source_address(NE_DMA_CHANNEL, (void *)NE_LinkedList[pos].SRCADDR.reg); // Overwrite source address since set_data_amount function modifies this
}

#endif

void setTXLinkedListPosition(uint8_t pos)
{
	_dma_set_destination_address(SDO_DMA_CHANNEL, (void *)TXLinkedList[pos].DSTADDR.reg);
	_dma_set_data_amount(SDO_DMA_CHANNEL, TXLinkedList[pos].BTCNT.reg);
	_dma_set_BTCTRL(SDO_DMA_CHANNEL, (void *)TXLinkedList[pos].BTCTRL.reg); //block transfer control
	_dma_set_DESCADDR(SDO_DMA_CHANNEL, TXLinkedList[pos].DESCADDR.reg);
	_dma_set_source_address(SDO_DMA_CHANNEL, (void *)TXLinkedList[pos].SRCADDR.reg); // Overwrite source address since set_data_amount function modifies this
}


void sdo_dma_transfer_trigger(void)
{
	DMAC->SWTRIGCTRL.reg = 0x2;
}

void sdo_dma_transfer_complete_cb(void)
{
	// call count for debug
	sdo_dma_cb_calls++;
	
	//increment if appropriate
	sdo_dma_transfer_control(true);
}
// Send only the dummy words, header and pixels of a slot; the last buffer of a frame is partial
void txSetImageLength(uint32_t slot, uint32_t dataWordLength)
{
	uint32_t beats = (DUMMY_WORD_LENGTH + BUFFER_HEADER_LENGTH + dataWordLength) * 4 / SDO_BEAT_BYTES;
	txImageBeats[slot % NUM_BUFFERS] = (uint16_t)(beats < SDO_BUFFER_BEATS ? beats : SDO_BUFFER_BEATS);
}

static void txBind(uint32_t desc, const volatile void *start, uint32_t beats)
{
	TXLinkedList[desc].BTCNT.reg = (uint16_t)beats;
	// Source address increments, so SRCADDR holds the end address
	TXLinkedList[desc].SRCADDR.reg = (uint32_t)start + beats * SDO_BEAT_BYTES;
}

void txHoldForIR(void)
{
	CRITICAL_SECTION_ENTER()
	uint32_t now = getCurrentTimeMS();
	if (txHold) {
		uint32_t until = now + IR_TX_HOLD_MS;
		uint32_t cap = txHoldStartMS + IR_TX_HOLD_MAX_MS;
		if ((int32_t)(until - cap) > 0) until = cap;
		if ((int32_t)(until - txHoldUntilMS) > 0) txHoldUntilMS = until;
	}
	else if (now - txHoldEndedMS >= IR_TX_HOLD_MAX_MS) {
		txHold = true;
		txHoldStartMS = now;
		txHoldUntilMS = now + IR_TX_HOLD_MIN_MS;
	}
	CRITICAL_SECTION_LEAVE()
}

static bool txHeld(void)
{
	if (!txHold) {
		return false;
	}
	uint32_t now = getCurrentTimeMS();
	uint32_t accounted = writeBufferCount + droppedBufferCount;
	uint32_t backlog = (bufferCount > accounted) ? bufferCount - accounted : 0;
	if ((int32_t)(now - txHoldUntilMS) >= 0 || backlog >= IR_TX_HOLD_MAX_BACKLOG) {
		txHold = false;
		txHoldEndedMS = now;
		return false;
	}
	return true;
}

// Bind the next block: an image buffer if one waits, else a queued packet.
static uint8_t txBindNext(uint32_t desc)
{
	if (txHeld()) {
		return TX_BLOCK_NONE; // the next producer after the hold resumes
	}
	uint32_t accounted = writeBufferCount + droppedBufferCount;
	const volatile uint32_t *packet;
	uint32_t packetWords;

	if (bufferCount > accounted) {
		uint32_t slot = accounted % NUM_BUFFERS;
		txBind(desc, &dataBuffer[slot][0], txImageBeats[slot]);
		return TX_BLOCK_IMAGE;
	}
	if (txPacketNext(&packet, &packetWords)) {
		txBind(desc, packet, packetWords * 4 / SDO_BEAT_BYTES);
		return TX_BLOCK_PACKET;
	}
	return TX_BLOCK_NONE;
}

// Bookkeeping for the block that is about to start
static void txStarted(uint8_t kind)
{
	if (kind == TX_BLOCK_IMAGE) {
		// this block sends ring slot writeBufferCount % NUM_BUFFERS (droppedBufferCount stays 0 on this path)
		sdoUnsentMask &= ~(1UL << (writeBufferCount % NUM_BUFFERS));
		writeBufferCount++;
	}
	else if (kind == TX_BLOCK_PACKET) {
		txPacketStarted();
	}
	txBlockKind[txBlocksStarted % NUM_BUFFERS] = kind;
	txBlocksStarted++;
}

// Count the blocks the DMAC has finished: all started ones while it is suspended, else all but the
// one in flight. A producer can start the next block before the TX-complete callback runs.
static void txCountDone(void)
{
	uint32_t done = txBlocksStarted;
	if (DMAC->Channel[SDO_DMA_CHANNEL].CHINTFLAG.bit.SUSP == 0 && done != txBlocksDone) {
		done--;
	}
	while (txBlocksDone != done) {
		if (txBlockKind[txBlocksDone % NUM_BUFFERS] == TX_BLOCK_PACKET) {
			txPacketDone();
		}
		txBlocksDone++;
	}
}

// HS CHECK with naneye camera here
// Called by producers (a buffer or packet is ready) and by the TX-complete callback.
void sdo_dma_transfer_control(bool callback_flag) // flag if called via callback
{
	CRITICAL_SECTION_ENTER()
	txCountDone();
	// for first call; if not enabled
	if (DMAC->Channel[SDO_DMA_CHANNEL].CHCTRLA.bit.ENABLE == 0)
	{
		uint8_t kind = txBindNext(0);
		if (kind != TX_BLOCK_NONE) {
			setTXLinkedListPosition(0);
			txStarted(kind);
			_dma_enable_transaction(SDO_DMA_CHANNEL, false);
		}
	}
	else {
		// guarded: an unsigned underflow would read as a huge backlog
		uint32_t accounted = writeBufferCount + droppedBufferCount;
		uint32_t backlog   = (bufferCount > accounted) ? (bufferCount - accounted) : 0;
		if (backlog > sdoMaxBacklog) sdoMaxBacklog = backlog;

		// A producer resumes a suspended channel (trigger pending), mid-block the TX-complete
		// callback starts the next block
		if (DMAC->Channel[SDO_DMA_CHANNEL].CHSTATUS.bit.PEND == 1) {
			sdo_dma_transfer_resume();
		}
		else if (DMAC->Channel[SDO_DMA_CHANNEL].CHSTATUS.bit.BUSY == 0 && callback_flag) {
			sdo_dma_transfer_resume();
		}
	}
	CRITICAL_SECTION_LEAVE()
}
// Telemetry: descriptor the hardware fetches next (write-back DESCADDR) minus the one software just
// bound (txBlocksStarted), mod NUM_BUFFERS. Must stay 0.
static void sdo_measure_tx_phase(void)
{
	uint32_t nextDesc = _dma_get_DESCADDR(SDO_DMA_CHANNEL);
	uint32_t hwSlot   = (nextDesc - (uint32_t)&TXLinkedList[0]) / sizeof(TXLinkedList[0]);
	if (hwSlot >= NUM_BUFFERS) return; // write-back not valid before the first block

	uint32_t err = (hwSlot + NUM_BUFFERS - (txBlocksStarted % NUM_BUFFERS)) % NUM_BUFFERS;
	if (err != sdoPhaseErr) sdoSlipCount++;
	sdoPhaseErr = err;
}

// Resume only after the previous block has finished: SUSP is set once per block and cleared here.
// A resume issued mid-block is ignored by the DMAC (and would skip the next suspend, sending a
// descriptor that was not bound yet), so it is never issued then.
void sdo_dma_transfer_resume(void)
{
	if (DMAC->Channel[SDO_DMA_CHANNEL].CHINTFLAG.bit.SUSP == 0) {
		sdoSkippedResume++; // still in flight; the TX-complete callback will resume
		return;
	}
	uint8_t kind = txBindNext(txBlocksStarted % NUM_BUFFERS);
	if (kind == TX_BLOCK_NONE) {
		// Nothing waiting: stay suspended with SUSP set, so the next producer resumes
		return;
	}
	DMAC->Channel[SDO_DMA_CHANNEL].CHINTFLAG.reg = DMAC_CHINTFLAG_SUSP;
	sdo_measure_tx_phase();
	txStarted(kind);
	__DMB(); // descriptor written before the DMAC fetches it
	DMAC->Channel[SDO_DMA_CHANNEL].CHCTRLB.reg = 0x2;
	//sdo_dma_transfer_trigger(); // SERCOM 5 is triggering so not necessary
}

void sdo_dma_transfer_suspend(void)
{
	DMAC->Channel[SDO_DMA_CHANNEL].CHCTRLB.reg = 0x1;
}
#endif

void DataBufferInit(void)
{
	for (uint32_t i = 0; i<NUM_BUFFERS; i++)
	{
		dataBuffer[i][0] = PREAMBLE_WORD;
		#ifdef TEST_PRBS_BUFFER_ENABLE
		// Seed PRBS with buffer index so each buffer has a distinct, reproducible pattern.
		prbs15_reset_seed((uint16_t)i);
		#endif
		for (uint32_t j = 1; j<BUFFER_BLOCK_LENGTH * PCC_BLOCK_SIZE_IN_WORDS; j++)
		{
            #ifdef TEST_PRBS_BUFFER_ENABLE
            if (j >= (BUFFER_HEADER_LENGTH + DUMMY_WORD_LENGTH)) {
	            dataBuffer[i][j] = prbs15_next_word();
	            } else {
	            dataBuffer[i][j] = 0;
            }
            #else
            dataBuffer[i][j] = 0;
            #endif
		}
	}
}
#ifdef PYTHON480_ENABLE
void PCCLinkedListInit(void)
{
	for (uint8_t i = 0; i < NUM_BUFFERS; i++) {
		if (i == (NUM_BUFFERS - 1))
		// Last buffer in list. Need to loop back
		PCCLinkedList[i].DESCADDR.reg = (uint32_t)&PCCLinkedList[0];
		else
		PCCLinkedList[i].DESCADDR.reg = (uint32_t)&PCCLinkedList[i + 1];
		
		PCCLinkedList[i].BTCNT.reg = (BUFFER_BLOCK_LENGTH * PCC_BLOCK_SIZE_IN_WORDS - (BUFFER_HEADER_LENGTH + DUMMY_WORD_LENGTH));
		// We aren't actually using the STEPSIZE part of incrementing the destination address.
		PCCLinkedList[i].BTCTRL.reg = DMAC_BTCTRL_STEPSIZE(0) | (CONF_DMAC_STEPSEL_0 << DMAC_BTCTRL_STEPSEL_Pos)\
		| (CONF_DMAC_DSTINC_0 << DMAC_BTCTRL_DSTINC_Pos) | (CONF_DMAC_SRCINC_0 << DMAC_BTCTRL_SRCINC_Pos)\
		| DMAC_BTCTRL_BEATSIZE(CONF_DMAC_BEATSIZE_0) | DMAC_BTCTRL_BLOCKACT(CONF_DMAC_BLOCKACT_0 | 0x01)\
		| DMAC_BTCTRL_EVOSEL(CONF_DMAC_EVOSEL_0) | DMAC_BTCTRL_VALID;
		
		PCCLinkedList[i].SRCADDR.reg = (uint32_t)(&PCC->RHR.reg); //(void *)&(((Pcc *)device->hw)->RHR.reg)
		
		
		#ifdef TEST_PRBS_BUFFER_ENABLE
		uint32_t beats = PCCLinkedList[i].BTCNT.reg;   // number of 32-bit words
		PCCLinkedList[i].DSTADDR.reg = (uint32_t)(dmac_sink_buf + beats);
		#else
		// Destination address when incrementing address needs to be the end address and not the start address.
		// I think the last scale multiplication needs to be either 3 or 5 but _dma_set_data_amount() uses a 4.
		PCCLinkedList[i].DSTADDR.reg = (uint32_t)(&dataBuffer[i][BUFFER_HEADER_LENGTH + DUMMY_WORD_LENGTH]) + PCCLinkedList[i].BTCNT.reg * 4;
		#endif
	}
	setPCCLinkedListPosition(0);
}

void setPCCLinkedListPosition(uint8_t pos)
{
	#ifdef PYTHON480_SENSOR_ENABLE
	// Every frame starts with the black reference line. The first block captures it into blackRefLine[]
	// without an interrupt (BLOCKACT NOACT), then the DMA follows DESCADDR into ring buffer pos.
	_dma_set_source_address(CONF_PCC_DMA_CHANNEL, (void *)PCCLinkedList[pos].SRCADDR.reg);
	_dma_set_data_amount(CONF_PCC_DMA_CHANNEL, BLACKREF_LINE_WORDS);
	_dma_set_BTCTRL(CONF_PCC_DMA_CHANNEL, (PCCLinkedList[pos].BTCTRL.reg & ~DMAC_BTCTRL_BLOCKACT_Msk) | DMAC_BTCTRL_BLOCKACT_NOACT);
	_dma_set_destination_address(CONF_PCC_DMA_CHANNEL, (void *)((uint32_t)blackRefLine + BLACKREF_LINE_WORDS * 4)); // end address, as below
	_dma_set_DESCADDR(CONF_PCC_DMA_CHANNEL, (uint32_t)&PCCLinkedList[pos]);
	return;
	#endif

	// Set up initial DMA descriptor for DMA channel handling PCC. BTCNT is already setup in DMA init step
	_dma_set_source_address(CONF_PCC_DMA_CHANNEL, (void *)PCCLinkedList[pos].SRCADDR.reg);
	//_dma_set_destination_address(CONF_PCC_DMA_CHANNEL, (void *)PCCLinkedList[pos].DSTADDR.reg);
	_dma_set_data_amount(CONF_PCC_DMA_CHANNEL, (void *)PCCLinkedList[pos].BTCNT.reg);
	_dma_set_BTCTRL(CONF_PCC_DMA_CHANNEL, (void *)PCCLinkedList[pos].BTCTRL.reg);
	_dma_set_destination_address(CONF_PCC_DMA_CHANNEL, (void *)PCCLinkedList[pos].DSTADDR.reg); // Overwrite destination address since set_data_amount function modifies this

	_dma_set_DESCADDR(CONF_PCC_DMA_CHANNEL, PCCLinkedList[pos].DESCADDR.reg);
}
#endif
