/**
@file
@brief Internal definitions and parameters. All application specific functions should be declared here.
@author Takuya
*/

#ifndef MS_DEFINITIONS_H_
#define MS_DEFINITIONS_H_

#include <atmel_start.h>
#include <utils.h>

#include "MS_config.h"
#include "MS_version.h"

// Peripheral address
#define EWL_I2C_ADDR					0x23  //7 bit address!

// ------ OTHER STUFF ------------------------
#define MS_SUCCESS						1
#define MS_ERROR						0
// -------------------------------------------

// ---------- Device State Definitions -------
#define DEVICE_STATE_IDLE				1<<1
#define DEVICE_STATE_START_RECORDING	1<<2
#define DEVICE_STATE_RECORDING			1<<3
#define DEVICE_STATE_STOP_RECORDING		1<<4
#define DEVICE_STATE_CHARGING			1<<5
#define DEVICE_STATE_CONFIG_LOADED		1<<6
#define DEVICE_STATE_ERROR				1<<7
#define DEVICE_STATE_LOW_VOLTAGE		1<<8
#define DEVICE_STATE_START_RECORDING_WAITING	1<<9
#define DEVICE_STATE_SDCARD_WRITE_ERROR			1<<10
#define DEVICE_STATE_SDCARD_INIT_WRITE_ERROR	1<<11
// -------------------------------------------

// ----------- Buffer Definitions ------------
#define PCC_BLOCK_SIZE_IN_WORDS		128
#ifdef SDO_32BIT_ENABLE
#define SDO_BLOCK_SIZE_IN_WORDS		128 // (512 bytes) / (4 byte word size)
#endif
#ifdef SDO_8BIT_ENABLE
#define SDO_BLOCK_SIZE_IN_WORDS		512 // (512 bytes) / (1 byte word size)
#endif

// Buffer Header position definitions
// HEADER_PROTOBUF_ENABLE: word 0 is the preamble, then HEADER_PB_AREA_BYTES holding one framed
// wlms.BufferHeader message (proto/wlms_header.proto, framing in MS_header_frame.h); the word
// positions below only apply to the legacy word layout. The area must keep the pixel payload at
// least 5000 bytes so a 200x200 frame still fills exactly 8 buffers with the last one partial.
#if defined(PYTHON480_SENSOR_ENABLE) && !defined(HEADER_PROTOBUF_ENABLE)
#error "PYTHON480_SENSOR_ENABLE reports in the protobuf header and needs HEADER_PROTOBUF_ENABLE"
#endif
#if defined(HEADER_PROTOBUF_ENABLE)
#define HEADER_PB_AREA_BYTES					72
#define HEADER_PB_AREA_WORDS					(HEADER_PB_AREA_BYTES / 4)
#define BUFFER_HEADER_LENGTH					(1 + HEADER_PB_AREA_WORDS) // preamble word + protobuf area
#else
#define BUFFER_HEADER_LENGTH					12
#endif
#define BUFFER_HEADER_HEADER_LENGTH_POS			0
#define BUFFER_HEADER_MCU_TEMP_POS				1
#define BUFFER_HEADER_FRAME_NUM_POS				2
#define BUFFER_HEADER_BUFFER_COUNT_POS			3
#define BUFFER_HEADER_FRAME_BUFFER_COUNT_POS	4
#define BUFFER_HEADER_WRITE_BUFFER_COUNT_POS	5
#define BUFFER_HEADER_DROPPED_BUFFER_COUNT_POS	6
#define BUFFER_HEADER_TIMESTAMP_POS				7
#define BUFFER_HEADER_DATA_LENGTH_POS			8
#define BUFFER_HEADER_WRITE_TIMESTAMP_POS		9
#define BUFFER_HEADER_BATTERY_VOLTAGE_POS		10
#define BUFFER_HEADER_WPT_VOLTAGE_POS			11

// -------------------------------------------

// ------------ Config Block Definitions -----
#define CONFIG_BLOCK_WIDTH_POS					0
#define CONFIG_BLOCK_HEIGHT_POS					1
#define CONFIG_BLOCK_FRAME_RATE_POS				2
#define CONFIG_BLOCK_BUFFER_SIZE_POS			3
#define CONFIG_BLOCK_NUM_BUFFERS_RECORDED_POS	4
#define CONFIG_BLOCK_NUM_BUFFERS_DROPPED_POS	5
// -------------------------------------------

// ------------ ADC channel Definitions -----
#define ADC_CHANNEL_BATTERY						0
#define ADC_CHANNEL_POWERBUS					2
// -------------------------------------------

// ------------ MCU temperature -------------
#define MCU_TEMP_INVALID						0x7FFFFFFF // Written to the header when the NVM calibration row is unusable
#define MCU_TEMP_READ_PERIOD_TICKS				4 // Temperature is read every N checkBattVoltage_cb ticks (500 ms each): 4 -> 2 s
// -------------------------------------------

// ------------ PYTHON480 black reference and die temperature (PYTHON480_SENSOR_ENABLE) ----
// Sent as sensor_temp_raw and black_ref in the protobuf header (proto/wlms_header.proto).
// The sensor sends one reference line (reg 207) at the start of each frame, filled with the black
// average of each kernel column (reg 129[14] ref_mode) and passed to the PCC (reg 130[3]). The PCC DMA
// captures it into blackRefLine[] ahead of the ring buffer, so the image keeps its full size.
#ifdef PYTHON480_SENSOR_ENABLE
#ifndef PYTHON480_200PX_NOSUBSAMPLE
#error "PYTHON480_SENSOR_ENABLE is only sized for PYTHON480_200PX_NOSUBSAMPLE"
#endif
#define BLACKREF_LINE_PIXELS					808			// one full-width line: 404 kernels x 2 px
#define BLACKREF_LINE_WORDS						(BLACKREF_LINE_PIXELS / 4)
#define PYTHON480_REG129						0xC001		// ref_bcal_enable | ref_mode | auto_blackcal_enable
#define PYTHON480_REG130						0x001D		// 0x0015 plus ref_line_valid_enable
#define PYTHON480_REF_LINES						1
#else
#define PYTHON480_REG129						0x8001		// ref_bcal_enable | auto_blackcal_enable
#define PYTHON480_REG130						0x0015
#define PYTHON480_REF_LINES						0x0014		// generated but gated from line_valid
#endif
#define PYTHON480_REG_TEMP_CONFIG				96			// [0] enable the die temperature sensor
#define PYTHON480_REG_TEMP						97			// [7:0] die temperature, ~0.75 degC/LSB
// -------------------------------------------

// ------------ RTC timestamp ----------------
// With RTC_TIMESTAMP_ENABLE, getCurrentTimeMS() derives the header timestamps from the RTC counting the
// 32.768 kHz crystal instead of the TC1 tick on the open-loop DFLL. timestamp_source in the
// protobuf header says which one is in use.
#define RTC_XOSC32K_READY_TIMEOUT_US			500000	// XOSC32K start-up is ~62 ms (STARTUP 0); give up after 0.5 s and keep the TC1 tick
#define RTC_XOSC32K_POLL_US						100
// -------------------------------------------

// -------------------------------------------
// -------------- SD Definitions -------------
#define STARTING_BLOCK				1024
// This is only used in non-DMA operation
#define NB_BUFFER_WRITES_PER_CHUNK	20 // Can be edited by user to optimize speed

//#define HEADER_BLOCK				STARTING_BLOCK - 2  //1022
#define HEADER_BLOCK				1022  //1022
#define CONFIG_BLOCK				STARTING_BLOCK - 1  //1023

#define SD_BLOCK_SIZE					512 //Number of bytes in a single block (sector)

#define SD_DESCRIPTOR_ATT_VALID			1
#define SD_DESCRIPTOR_ATT_END			1<<1
#define SD_DESCRIPTOR_ATT_Int			1<<2
#define SD_DESCRIPTOR_LENGTH(val)		(val<<16)
#define SD_DESCRIPTOR_ATT_TRANSFER		(1<<5)
#define SD_DESCRIPTOR_ATT_LINK			(3<<4)

// Write Key Protection Values
#define WRITE_KEY0					0x0D7CBA17
#define WRITE_KEY1					0x0D7CBA17
#define WRITE_KEY2					0x0D7CBA17
#define WRITE_KEY3					0x0D7CBA17

// SD Header Definitions
#define HEADER_GAIN_POS				4
#define HEADER_LED_POS				5
#define HEADER_EWL_POS				6
#define HEADER_RECORD_LENGTH_POS	7
#define HEADER_FRAME_RATE_POS		8
#define HEADER_DELAY_START_POS		9
#define HEADER_BATT_CUTOFF_POS		10

#define HEADER_EWL_SCAN_ENABLE_POS 	11
#define HEADER_EWL_START_POS 		12
#define HEADER_EWL_STOP_POS 		13
#define HEADER_EWL_STEP_POS 		14
#define HEADER_EWL_STEP_TIME_POS 	15
// -------------------------------------------

// ADC Level Definition
#define ADC_BATTERY_LOW		186 // 4.0 V (x5 attenuation, 8-bit)
//#define ADC_BATTERY_LOW		177 // 3.8 V (x5 attenuation, 8-bit)
#define ADC_BATTERY_HIGH	191 // 4.1 V (x5 attenuation, 8-bit)
#define ADC_WPT_LOW			89 // 4.2 V (x11 attenuation, 8-bit)
#define ADC_WPT_HIGH		169 // 8 V (x11 attenuation, 8-bit)

// ------- Image Sensor Definitions ----------
// This should be defined from SD card header. Temporary
// for ROI with subsampling
#ifndef TEST_PRBS_BUFFER_ENABLE
#ifdef defined(FRAMERATE_20FPS) && (defined(PYTHON480_608PX_SUBSAMPLE) || defined(PYTHON480_304PX_NOSUBSAMPLE)) 
#define FRAME_RATE					20 // 1, 5, 10, 20, 0: 0.5 FPS
#define SPI_BAUD_MS					0 // f_baud = f_ref / (2*(BAUD + 1))
#elif defined(FRAMERATE_10FPS) && (defined(PYTHON480_608PX_SUBSAMPLE) || defined(PYTHON480_304PX_NOSUBSAMPLE))
#define FRAME_RATE					10 // 1, 5, 10, 20, 0: 0.5 FPS
#define SPI_BAUD_MS					1 // f_baud = f_ref / (2*(BAUD + 1)) @48MHz MCU = 12 MHz
#elif defined(FRAMERATE_5FPS) && (defined(PYTHON480_608PX_SUBSAMPLE) || defined(PYTHON480_304PX_NOSUBSAMPLE))
#define FRAME_RATE					5 // 1, 5, 10, 20, 0: 0.5 FPS
#define SPI_BAUD_MS					3 // f_baud = f_ref / (2*(BAUD + 1)) @48MHz MCU = 6 MHz
#elif defined(FRAMERATE_1FPS) && (defined(PYTHON480_608PX_SUBSAMPLE) || defined(PYTHON480_304PX_NOSUBSAMPLE))
#define FRAME_RATE					1 // 1, 5, 10, 20, 0: 0.5 FPS
#define SPI_BAUD_MS					19//inital value 19 // f_baud = f_ref / (2*(BAUD + 1)) @48MHz MCU = 1.2 MHz
#elif defined(FRAMERATE_20FPS) && (defined(PYTHON480_152PX_NOSUBSAMPLE) || defined(PYTHON480_304PX_SUBSAMPLE)) 
#define FRAME_RATE					20 // 1, 5, 10, 20, 0: 0.5 FPS
#define SPI_BAUD_MS					3 // f_baud = f_ref / (2*(BAUD + 1)) @48MHz MCU = 6 MHz
#elif defined(FRAMERATE_20FPS) && (defined(PYTHON480_200PX_NOSUBSAMPLE) || defined(PYTHON480_400PX_SUBSAMPLE))
#define FRAME_RATE					20 // 1, 5, 10, 20, 0: 0.5 FPS
#define SPI_BAUD_MS					2 // f_baud = f_ref / (2*(BAUD + 1)) @48MHz MCU = 8 MHz
#elif defined(FRAMERATE_20FPS) && (defined(PYTHON480_160PX_NOSUBSAMPLE) || defined(PYTHON480_320PX_SUBSAMPLE))
#define FRAME_RATE					20 // 1, 5, 10, 20, 0: 0.5 FPS
#define SPI_BAUD_MS					3 // f_baud = f_ref / (2*(BAUD + 1)) @48MHz MCU = 8 MHz
#elif defined(FRAMERATE_10FPS) && (defined(PYTHON480_152PX_NOSUBSAMPLE) || defined(PYTHON480_304PX_SUBSAMPLE)) 
#define FRAME_RATE					10 // 1, 5, 10, 20, 0: 0.5 FPS
#define SPI_BAUD_MS					7 // f_baud = f_ref / (2*(BAUD + 1)) @48MHz MCU = 3 MHz
#elif defined(FRAMERATE_5FPS) && (defined(PYTHON480_152PX_NOSUBSAMPLE) || defined(PYTHON480_304PX_SUBSAMPLE)) 
#define FRAME_RATE					5 // 1, 5, 10, 20, 0: 0.5 FPS
#define SPI_BAUD_MS					15 // f_baud = f_ref / (2*(BAUD + 1)) @48MHz MCU = 1.5 MHz
#elif defined(FRAMERATE_1FPS) && (defined(PYTHON480_152PX_NOSUBSAMPLE) || defined(PYTHON480_304PX_SUBSAMPLE))
#define FRAME_RATE					1 // 1, 5, 10, 20, 0: 0.5 FPS
#define SPI_BAUD_MS					79//inital value 19 // f_baud = f_ref / (2*(BAUD + 1)) @48MHz MCU = 0.3 MHz
#endif
#else
#define FRAME_RATE					1 // 1, 5, 10, 20, 0: 0.5 FPS
#define SPI_BAUD_MS					2
#endif

// SPI
#define SPI_ICSPACE_MS				0 //was 1 initially // Clock cycle between word

// USART
#define USART_ICSPACE_MS				1 // Clock cycle between word
#define USART_BAUD_MS					23 // f_baud = f_ref / (2*(BAUD + 1))


// ----------- GLOBAL VARIABLES -----------

extern volatile uint32_t dataBuffer[][BUFFER_BLOCK_LENGTH * PCC_BLOCK_SIZE_IN_WORDS]; //Allocate memory for DMA image buffers
extern volatile DmacDescriptor PCCLinkedList[];
extern volatile DmacDescriptor TXLinkedList[];

/**
@var sercom_sdo
@brief This stores SERCOM hardware pointer used for data transmission (memory -> SERCOM)
*/
extern Sercom *sercom_sdo;
extern Sercom *sercom_ir;

extern volatile uint8_t headerBlock[]; // Will hold the 512 bytes from the header block of sd card
extern volatile uint8_t configBlock[]; // Will hold the device config information to be written to the starting block
extern volatile uint32_t currentBlock;
extern volatile uint32_t initBlocksRemaining;

extern volatile uint32_t deviceState;
extern volatile uint16_t battVolt;
extern volatile uint8_t wptVolt;
extern volatile int32_t mcuTempCentiC; // MCU die temperature in 0.01 degC, updated by checkBattVoltage_cb
#ifdef PYTHON480_SENSOR_ENABLE
extern volatile uint8_t sensorTempRaw; // PYTHON480 die temperature (reg 97), updated by checkBattVoltage_cb
extern volatile uint32_t blackRefLine[BLACKREF_LINE_WORDS]; // reference line of the current frame, written by the PCC DMA
#endif
extern volatile uint32_t startTimeMS;
extern volatile uint32_t endTimeMS;
extern volatile uint32_t timeMS;
extern volatile uint32_t frameBufferCount;
extern volatile uint32_t frameNum;
extern volatile uint32_t bufferCount;
extern volatile uint32_t frameBufferCount;

// used for tracking recording and inc. DMA buffers
extern volatile uint32_t writeFrameNum;
extern volatile uint32_t writeBufferCount;
extern volatile uint32_t sdoOverrunCount;
extern volatile uint32_t sdoUnsentMask;
#if NUM_BUFFERS > 32
#error "sdoUnsentMask holds one bit per ring slot, so NUM_BUFFERS must be <= 32"
#endif
extern volatile uint32_t droppedBufferCount;
extern volatile uint32_t droppedFrameCount;
extern volatile uint32_t framesToDrop;
extern volatile uint32_t *bufferToWrite;
extern volatile uint32_t numBlocks;

/*!
@brief Not actual number of buffers per frame.
@note It's confusing so it might be better to change name
*/
extern volatile uint32_t numBuffersPerFrame;

// Debugging and checking stuff
extern volatile uint16_t chip_id; // Reads the chip id from Python480 to make sure we can talk to it
extern volatile uint32_t ewlvalue;
extern volatile uint32_t batteryvalue;
extern volatile uint32_t ledvalue;
extern volatile uint32_t frameratevalue;
extern volatile uint32_t delayvalue;
extern volatile uint32_t reclengthvalue;
extern volatile uint32_t sdo_dma_cb_calls;
extern volatile uint32_t pcc_dma_cb_calls;

extern volatile uint32_t ewlScanEnable;
extern volatile uint32_t ewlStart;
extern volatile uint32_t ewlStop;
extern volatile uint32_t ewlStep;
extern volatile uint32_t ewlStepTime;
extern volatile uint32_t ewlCount;

extern volatile uint16_t regValue[];
extern volatile uint32_t tempPCC[];
extern volatile uint32_t tempHeader[][4];
extern volatile uint32_t tempCount;
extern volatile uint32_t tempTimestamp[];
extern volatile uint8_t timerIndex;

extern volatile uint8_t headerBlock[]; // Will hold the 512 bytes from the header block of sd card
extern volatile uint8_t configBlock[]; // Will hold the device config information to be written to the starting block

extern volatile uint16_t roi_x_shift;
extern volatile uint16_t roi_y_shift;
extern volatile uint8_t	subsampleEnable;
extern volatile uint16_t image_width;
extern volatile uint16_t image_height;
extern volatile uint32_t num_pixels;
// ----------- FUNCTIONS ----------------

/**
@brief Calculate the number of buffers needed to store one image frame and store it into numBuffersPerFrame (extern).
*/
void getBuffersPerFrame(void);

void peripheralInit(void);

/**
@brief Store SERCOM hardware data register in global variables
@note This is a temporary turnaround for avoiding "initializer element is not constant" error.
*/
void set_sdo_data_reg(void);
void timerInit(void);
void irqInit(void);
uint8_t loadSDCardHeader(void);
uint32_t getPropFromHeader(uint8_t headerPos);
void setConfigBlockProp(uint8_t position, uint32_t value);
void setBufferHeader(uint32_t dataWordLength);

void setSDDescriptor(uint32_t *address, uint16_t length, uint8_t attribute);
volatile uint64_t SDTransferDescriptor; // I think we will only use 1 of these for now. Each descriptor is 64bits long


void imageSensorInit(void);
void SDCardInit(void);
void dmaEnable(void);
void setPCCCurrentLinkedListPosition(uint8_t pos);
void debugHeaderProp(void);

void setExcitationLED(uint32_t value, bool enable);
int32_t readMCUTemperature(void);
void setBufferHeaderProtobuf(volatile uint32_t *areaWords, uint32_t dataBytes);
extern volatile uint32_t headerEncodeFailures;  // headers that did not fit HEADER_PB_AREA_BYTES
void rtcInit(void);
bool rtcIsRunning(void);
uint32_t rtcTimeMS(void);
void setEWL(uint32_t value);
void setStatusLED(bool value);

void startRecording(void);
void stopRecording(void);
void recording_cb(const struct timer_task *const timer_task);
uint32_t getCurrentTimeMS(void);
void resetGlobalVar(void);

// callbacks
void millisecondTimer_cb(const struct timer_task *const timer_task);
void checkBattVoltage_cb(const struct timer_task *const timer_task);
void sdo_dma_transfer_complete_cb(void);
void battCharging_cb(void);
void irReceive_cb(void);
void pushButton_cb(void);
void frameValid_cb(void);
void pcc_dma_cb(struct camera_async_descriptor *const descr, uint32_t ch);
void usart_rx_cb(void);
// --------------------------------------

// DMA
#define SDO_DMA_CHANNEL 0x1
#define NE_DMA_CHANNEL 0x0 // HS CHECK DMA Channel settings (ATMEL Start)

extern volatile DmacDescriptor PCCLinkedList[];
extern volatile DmacDescriptor TXLinkedList[];

extern void sdo_dma_transfer_trigger(void);
extern void sdo_dma_transfer_resume(void);
extern void sdo_dma_transfer_suspend(void);
extern void sdo_dma_irq_setup(void);
void setTXLinkedListPosition(uint8_t pos);
void setPCCLinkedListPosition(uint8_t pos);
void TXLinkedListInit(void);
void PCCLinkedListInit(void);
void sdo_dma_transfer_control(bool callback_flag);
void txSetImageLength(uint32_t slot, uint32_t dataWordLength); // before bufferCount++ for that slot
void sdmmc_dma_transfer_control(void);
void sdo_dma_setup(void);
void DataBufferInit(void);

#endif /* MS_DEFINITIONS_H_ */