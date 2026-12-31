/*
 * aacmf_inc.cxx
 *
 * AAC-LC media format constants shared by the plugin.
 *
 * Open Phone Abstraction Library
 *
 * Copyright (c) 2026 Vox Lucida
 *
 * The contents of this file are subject to the Mozilla Public License
 * Version 1.0 (the "License"); you may not use this file except in
 * compliance with the License. You may obtain a copy of the License at
 * http://www.mozilla.org/MPL/
 *
 * Software distributed under the License is distributed on an "AS IS"
 * basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See
 * the License for the specific language governing rights and limitations
 * under the License.
 *
 * The Original Code is Open Phone Abstraction Library
 *
 * The Initial Developer of the Original Code is Vox Lucida
 *
 * Contributor(s): ______________________________________.
 */

#include <codec/opalplugin.h>
#include <codec/known.h>


///////////////////////////////////////////////////////////////////////////////

#define AAC_SAMPLE_RATE       48000
#define AAC_CHANNELS          2
#define AAC_FRAME_SAMPLES     1024   // AAC-LC access unit
#define AAC_BIT_RATE          128000
#define AAC_MAX_FRAME_BYTES   2048

// PCM-16S-48kHz is framed at 1 ms. 32 ms is an integer number of those
// frames, and the resulting PCM buffer (6144 bytes) holds one decoded
// AAC access unit (1024 stereo samples, 4096 bytes). The codec still
// encodes 1024-sample frames and buffers the difference.
#define AAC_OPAL_FRAME_US     32000
#define AAC_OPAL_SAMPLES      (AAC_SAMPLE_RATE * AAC_OPAL_FRAME_US / 1000000)

// AudioSpecificConfig for AAC-LC, 48 kHz, stereo: object type 2,
// frequency index 3, channel config 2.
#define AAC_ASC_BYTE0         0x11
#define AAC_ASC_BYTE1         0x90

// RTP payload format, RFC 6416 MP4A-LATM, rtpmap "MP4A-LATM/48000/2".
// The configuration is carried out of band (cpresent=0), so every RTP
// payload is one or more AudioMuxElement(0), each being PayloadLengthInfo
// (bytes of 255 then a terminating byte < 255) followed by one access unit.
#define AAC_RTP_ENCODING_NAME "MP4A-LATM"
#define AAC_PROFILE_LEVEL_ID  41     // AAC Profile, Level 2 (48 kHz, 2 channels)
#define AAC_OBJECT_TYPE       2      // AAC-LC

// StreamMuxConfig, hex for the SDP "config" parameter:
//   audioMuxVersion=0, allStreamsSameTimeFraming=1, numSubFrames=0,
//   numProgram=0, numLayer=0, AudioSpecificConfig (as above, plus
//   GASpecificConfig all zero), frameLengthType=0, latmBufferFullness=0xFF,
//   otherDataPresent=0, crcCheckPresent=0.
#define AAC_STREAM_MUX_CONFIG "400023203fc0"

// RFC 6416 SDP parameters, the codec only does one configuration, so the
// parameters that describe the bit stream must match exactly.
static const char AAC_ProfileLevel_OptionName[]    = "Profile Level";
static const char AAC_ProfileLevel_FMTPName[]      = "profile-level-id";
static const char AAC_ProfileLevel_FMTPDefault[]   = "30"; // RFC 6416
static const char AAC_ObjectType_OptionName[]      = "Object Type";
static const char AAC_ObjectType_FMTPName[]        = "object";
static const char AAC_ConfigPresent_OptionName[]   = "Config Present";
static const char AAC_ConfigPresent_FMTPName[]     = "cpresent";
static const char AAC_ConfigPresent_FMTPDefault[]  = "1";  // RFC 6416
static const char AAC_StreamMuxConfig_OptionName[] = "Stream Mux Config";
static const char AAC_StreamMuxConfig_FMTPName[]   = "config";

// Flash/RTMP payload format, media format OPAL_AAC48S_Flash. A frame of
// 32 ms holds one or two access units, and an RTMP audio message holds
// exactly one, so each payload is one or more complete FLV audio tags.
// These are self delimiting, and the payload may be sent as is in an RTMP
// Aggregate message (type 22), or split into individual audio messages.
//   FLV tag: TagType(8)=8, DataSize(24), Timestamp(24), TimestampExtended(8),
//            StreamID(24)=0, AudioTagBody[DataSize], PreviousTagSize(32)
//   AudioTagBody: SoundFormat/Rate/Size/Type byte, AACPacketType, data
// The first tag is the sequence header (AACPacketType 0, data is the
// AudioSpecificConfig), then each access unit (AACPacketType 1).
#define AAC_FLV_ENCODING_NAME     "AACF"
#define AAC_FLV_TAG_TYPE_AUDIO    8
#define AAC_FLV_TAG_HEADER_SIZE   11
#define AAC_FLV_TAG_TRAILER_SIZE  4      // PreviousTagSize
#define AAC_FLV_SOUND_HEADER      0xAF   // AAC, 44 kHz (always for AAC), 16 bit, stereo
#define AAC_FLV_SEQUENCE_HEADER   0
#define AAC_FLV_RAW               1
#define AAC_FLV_BODY_HEADER_SIZE  2      // Sound header and AACPacketType
#define AAC_FLV_OVERHEAD          (AAC_FLV_TAG_HEADER_SIZE+AAC_FLV_BODY_HEADER_SIZE+AAC_FLV_TAG_TRAILER_SIZE)


// End of File ///////////////////////////////////////////////////////////////
