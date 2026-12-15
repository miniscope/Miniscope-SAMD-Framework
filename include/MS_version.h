/**
@file
@brief Firmware version announced in the buffer header (fw_version, see proto/wlms_header.proto).
Bump FW_VERSION_* whenever the stream format or the acquisition behaviour changes, so that
miniscope-io can check that firmware, mio version and FPGA bitfile belong together.
*/

#ifndef MS_VERSION_H_
#define MS_VERSION_H_

// Semantic version, the next after release tag v0.3.1; 0.4.0 adds the 13-word header with CRC word;
// 0.5.0 adds the black reference word and the PYTHON480 temperature (header layout 4, 14 words);
// 0.6.0 replaces the word layout with a protobuf header (HEADER_PROTOBUF_ENABLE, proto/wlms_header.proto);
// 0.7.0 drops tx_diag, timestamp_source and sensor_temp_raw and sends black_ref as one value.
#define FW_VERSION_MAJOR	0
#define FW_VERSION_MINOR	7
#define FW_VERSION_PATCH	0
// Decode key in the buffer header (fw_version_major/minor/patch): a header change bumps at least FW_VERSION_MINOR.

#endif /* MS_VERSION_H_ */
