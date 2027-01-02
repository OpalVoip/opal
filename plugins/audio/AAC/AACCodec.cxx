/*
 * AAC-LC plugin codec for OPAL
 *
 * Uses libavcodec's native "aac" encoder and decoder. Packets use the
 * RFC 6416 MP4A-LATM RTP payload format with out of band configuration
 * (cpresent=0): each access unit is preceded by its LATM PayloadLengthInfo.
 * The decoder is primed with the fixed AudioSpecificConfig for AAC-LC at
 * 48 kHz stereo, which is what the SDP "config" parameter describes.
 *
 * A second media format, AAC-48S-F, carries the same bit stream as complete
 * FLV audio tags for use over RTMP, see aacmf_inc.cxx for details.
 *
 * Copyright (C) 2026 Vox Lucida Pty Ltd, All Rights Reserved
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
 * The Original Code is OPAL Library.
 *
 * The Initial Developer of the Original Code is Vox Lucida Pty Ltd
 *
 * Contributor(s): ______________________________________.
 */

#include <codec/opalplugin.hpp>
#include <codec/known.h>

#ifndef PLUGIN_CODEC_DLL_EXPORTS
#include "plugin_config.h"
#endif

#include "../../../src/codec/aacmf_inc.cxx"

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavcodec/defs.h>
#include <libavutil/channel_layout.h>
#include <libavutil/error.h>
}

#include <vector>


#define MY_CODEC AAC
#define MY_CODEC_LOG STRINGIZE(MY_CODEC)
class MY_CODEC { };

PLUGINCODEC_CONTROL_LOG_FUNCTION_DEF


static const char AACEncodingName[] = AAC_RTP_ENCODING_NAME;
static const char MyDescription[] = "AAC-LC Audio Codec (libavcodec)";

PLUGINCODEC_LICENSE(
  "Vox Lucida Pty.Ltd.",
  "1.0",
  "",
  "",
  "Copyright (C) 2026 by Vox Lucida Pty.Ltd., All Rights Reserved",
  "MPL 1.0",
  PluginCodec_License_MPL,

  MyDescription,
  "FFmpeg",
  "",
  "",
  "https://ffmpeg.org",
  "Native AAC encoder and decoder, LGPL",
  "libavcodec native AAC, LGPL 2.1 or later",
  PluginCodec_License_LGPL
);


///////////////////////////////////////////////////////////////////////////////

static std::string AvError(int errnum)
{
  char buffer[AV_ERROR_MAX_STRING_SIZE];
  if (av_strerror(errnum, buffer, sizeof(buffer)) != 0)
    return "unknown libavcodec error";
  return buffer;
}


// RFC 6416 SDP parameters, see aacmf_inc.cxx

static struct PluginCodec_Option const ProfileLevelId =
{
  PluginCodec_IntegerOption,          // Option type
  AAC_ProfileLevel_OptionName,        // User visible name
  true,                               // User Read/Only flag
  PluginCodec_NoMerge,                // Merge mode
  STRINGIZE(AAC_PROFILE_LEVEL_ID),    // Initial value
  AAC_ProfileLevel_FMTPName,          // FMTP option name
  AAC_ProfileLevel_FMTPDefault,       // FMTP default value
  0,                                  // H.245 generic capability code and bit mask
  "0",                                // Minimum value
  "255"                               // Maximum value
};

static struct PluginCodec_Option const ObjectType =
{
  PluginCodec_IntegerOption,          // Option type
  AAC_ObjectType_OptionName,          // User visible name
  true,                               // User Read/Only flag
  PluginCodec_EqualMerge,             // Merge mode
  STRINGIZE(AAC_OBJECT_TYPE),         // Initial value
  AAC_ObjectType_FMTPName,            // FMTP option name
  NULL,                               // FMTP default value
  0,                                  // H.245 generic capability code and bit mask
  "0",                                // Minimum value
  "255"                               // Maximum value
};

static struct PluginCodec_Option const ConfigPresent =
{
  PluginCodec_BoolOption,             // Option type
  AAC_ConfigPresent_OptionName,       // User visible name
  true,                               // User Read/Only flag
  PluginCodec_EqualMerge,             // Merge mode
  "0",                                // Initial value
  AAC_ConfigPresent_FMTPName,         // FMTP option name
  AAC_ConfigPresent_FMTPDefault       // FMTP default value
};

static struct PluginCodec_Option const StreamMuxConfig =
{
  PluginCodec_StringOption,           // Option type
  AAC_StreamMuxConfig_OptionName,     // User visible name
  true,                               // User Read/Only flag
  PluginCodec_EqualMerge,             // Merge mode
  AAC_STREAM_MUX_CONFIG,              // Initial value
  AAC_StreamMuxConfig_FMTPName        // FMTP option name
};

static struct PluginCodec_Option const * const MyOptions[] = {
  &ProfileLevelId,
  &ObjectType,
  &ConfigPresent,
  &StreamMuxConfig,
  NULL
};

static struct PluginCodec_Option const * const MyFlashOptions[] = {
  NULL
};


class AACPluginMediaFormat : public PluginCodec_AudioFormat<MY_CODEC>
{
  public:
    bool m_flash;

    AACPluginMediaFormat(const char * formatName, const char * encodingName, OptionsTable options, bool flash)
      : PluginCodec_AudioFormat<MY_CODEC>(formatName, encodingName, MyDescription,
                                           AAC_OPAL_SAMPLES,
                                           AAC_MAX_FRAME_BYTES,
                                           AAC_SAMPLE_RATE,
                                           options)
      , m_flash(flash)
    {
      m_rawFormat = OPAL_PCM16S_48KHZ;
      m_recommendedFramesPerPacket = 1;
      m_maxFramesPerPacket = 1;
      m_maxBandwidth = AAC_BIT_RATE;
      m_flags |= PluginCodec_SetChannels(AAC_CHANNELS);
    }

    virtual bool IsValidForProtocol(const char * protocol) const
    {
      if (protocol == NULL || protocol[0] == '\0')
        return true;

      // There is no H.245 capability for either format
      if (strcasecmp(protocol, PLUGINCODEC_OPTION_PROTOCOL_H323) == 0 || strcasecmp(protocol, "h.323") == 0)
        return false;

      // RFC 6416 gives an SDP mapping, FLV tags are not an RTP payload, so
      // only other users, e.g. an RTMP endpoint, can select it by name.
      return !m_flash || strcasecmp(protocol, PLUGINCODEC_OPTION_PROTOCOL_SIP) != 0;
    }

    virtual bool ToNormalised(OptionMap & original, OptionMap & changed) const
    {
      if (m_flash)
        return true;

      // The config is hex, compare case insensitively by normalising to lower case
      std::string config = original[StreamMuxConfig.m_name];
      bool adjusted = false;
      for (std::string::iterator it = config.begin(); it != config.end(); ++it) {
        if (*it >= 'A' && *it <= 'F') {
          *it = (char)(*it - 'A' + 'a');
          adjusted = true;
        }
      }
      if (adjusted)
        changed[StreamMuxConfig.m_name] = config;
      return true;
    }

    virtual bool ToCustomised(OptionMap & /*original*/, OptionMap & /*changed*/) const
    {
      return true;
    }
};

static AACPluginMediaFormat const MyMediaFormat(OPAL_AAC48S, AACEncodingName, MyOptions, false);
static AACPluginMediaFormat const MyFlashMediaFormat(OPAL_AAC48S_Flash, AAC_FLV_ENCODING_NAME, MyFlashOptions, true);


///////////////////////////////////////////////////////////////////////////////

static int16_t ClampSample(float value)
{
  if (value > 1.0f)
    value = 1.0f;
  else if (value < -1.0f)
    value = -1.0f;
  return (int16_t)(value * 32767.0f);
}


class AACPluginCodec : public PluginCodec<MY_CODEC>
{
  protected:
    AVCodecContext * m_context;
    AVFrame *        m_frame;
    AVPacket *       m_packet;
    int64_t          m_pts;
    bool             m_flash;

  public:
    AACPluginCodec(const PluginCodec_Definition * defn)
      : PluginCodec<MY_CODEC>(defn)
      , m_context(NULL)
      , m_frame(NULL)
      , m_packet(NULL)
      , m_pts(0)
      , m_flash(((const AACPluginMediaFormat *)defn->userData)->m_flash)
    {
    }

    ~AACPluginCodec()
    {
      av_packet_free(&m_packet);
      av_frame_free(&m_frame);
      avcodec_free_context(&m_context);
    }

    virtual size_t GetOutputDataSize()
    {
      return AAC_FRAME_SAMPLES * AAC_CHANNELS * sizeof(int16_t);
    }

  protected:
    bool OpenCodec(const AVCodec * codec, bool encoder)
    {
      if (codec == NULL) {
        PTRACE(1, MY_CODEC_LOG, "libavcodec has no native \"aac\" codec");
        return false;
      }

      m_context = avcodec_alloc_context3(codec);
      m_packet = av_packet_alloc();
      m_frame = av_frame_alloc();
      if (m_context == NULL || m_packet == NULL || m_frame == NULL) {
        PTRACE(1, MY_CODEC_LOG, "Failed to allocate libavcodec objects");
        return false;
      }

      m_context->sample_rate = AAC_SAMPLE_RATE;
      m_context->profile = AV_PROFILE_AAC_LOW;
      (void)av_channel_layout_default(&m_context->ch_layout, AAC_CHANNELS);
      m_context->time_base.num = 1;
      m_context->time_base.den = AAC_SAMPLE_RATE;

      if (encoder) {
        m_context->sample_fmt = AV_SAMPLE_FMT_FLTP;
        m_context->bit_rate = AAC_BIT_RATE;
        m_context->flags |= AV_CODEC_FLAG_GLOBAL_HEADER;
      }
      else {
        m_context->request_sample_fmt = AV_SAMPLE_FMT_FLTP;
        m_context->extradata_size = 2;
        m_context->extradata = (uint8_t *)av_mallocz(m_context->extradata_size + AV_INPUT_BUFFER_PADDING_SIZE);
        if (m_context->extradata == NULL)
          return false;
        m_context->extradata[0] = AAC_ASC_BYTE0;
        m_context->extradata[1] = AAC_ASC_BYTE1;
      }

      int err = avcodec_open2(m_context, codec, NULL);
      if (err < 0) {
        PTRACE(1, MY_CODEC_LOG, "Failed to open " << codec->name << ": " << AvError(err));
        return false;
      }

      if (encoder) {
        if (m_context->frame_size != AAC_FRAME_SAMPLES) {
          PTRACE(1, MY_CODEC_LOG, "Unexpected AAC frame size " << m_context->frame_size);
          return false;
        }

        m_frame->format = m_context->sample_fmt;
        m_frame->nb_samples = m_context->frame_size;
        m_frame->sample_rate = AAC_SAMPLE_RATE;
        if (av_channel_layout_copy(&m_frame->ch_layout, &m_context->ch_layout) < 0)
          return false;
        err = av_frame_get_buffer(m_frame, 0);
        if (err < 0) {
          PTRACE(1, MY_CODEC_LOG, "Failed to allocate encoder frame: " << AvError(err));
          return false;
        }
      }

      PTRACE(4, MY_CODEC_LOG, (encoder ? "Encoder" : "Decoder") << " opened: " << codec->long_name);
      return true;
    }
};


///////////////////////////////////////////////////////////////////////////////

class AACPluginEncoder : public AACPluginCodec
{
  protected:
    std::vector<int16_t> m_pending;
    bool                 m_sentSequenceHeader;

  public:
    AACPluginEncoder(const PluginCodec_Definition * defn)
      : AACPluginCodec(defn)
      , m_sentSequenceHeader(false)
    {
      PTRACE(4, MY_CODEC_LOG, "Encoder created");
    }

    virtual bool Construct()
    {
      return OpenCodec(avcodec_find_encoder_by_name("aac"), true);
    }

    virtual bool Transcode(const void * fromPtr,
                             unsigned & fromLen,
                                 void * toPtr,
                             unsigned & toLen,
                             unsigned & /*flags*/)
    {
      const unsigned frameSamples = AAC_FRAME_SAMPLES * AAC_CHANNELS;

      if (fromLen == 0) {
        if (m_pending.empty())
          m_pending.assign(frameSamples, 0);
        else if (m_pending.size() < frameSamples)
          m_pending.resize(frameSamples, 0);
      }
      else {
        if ((fromLen % (AAC_CHANNELS * sizeof(int16_t))) != 0) {
          PTRACE(1, MY_CODEC_LOG, "Encoder input is not a whole number of stereo samples");
          return false;
        }

        const int16_t * input = (const int16_t *)fromPtr;
        unsigned inputSamples = fromLen / sizeof(int16_t);
        unsigned missing = frameSamples > m_pending.size() ? frameSamples - (unsigned)m_pending.size() : 0;
        unsigned take = inputSamples < missing ? inputSamples : missing;
        m_pending.insert(m_pending.end(), input, input + take);
        fromLen = take * sizeof(int16_t);
      }

      if (m_pending.size() < frameSamples) {
        toLen = 0;
        return true;
      }

      return EncodeFrame(toPtr, toLen);
    }

  protected:
    bool EncodeFrame(void * toPtr, unsigned & toLen)
    {
      const unsigned frameSamples = AAC_FRAME_SAMPLES * AAC_CHANNELS;
      int err = av_frame_make_writable(m_frame);
      if (err < 0) {
        PTRACE(1, MY_CODEC_LOG, "Encoder frame is not writable: " << AvError(err));
        return false;
      }

      float * left = (float *)m_frame->data[0];
      float * right = (float *)m_frame->data[1];
      for (unsigned i = 0; i < AAC_FRAME_SAMPLES; ++i) {
        left[i] = m_pending[i * 2] / 32768.0f;
        right[i] = m_pending[i * 2 + 1] / 32768.0f;
      }
      m_frame->nb_samples = AAC_FRAME_SAMPLES;
      m_frame->pts = m_pts;
      m_pts += AAC_FRAME_SAMPLES;

      err = avcodec_send_frame(m_context, m_frame);
      if (err < 0) {
        PTRACE(1, MY_CODEC_LOG, "Encoder send failed: " << AvError(err));
        return false;
      }

      m_pending.erase(m_pending.begin(), m_pending.begin() + frameSamples);

      err = avcodec_receive_packet(m_context, m_packet);
      if (err == AVERROR(EAGAIN) || err == AVERROR_EOF) {
        toLen = 0;
        return true;
      }
      if (err < 0) {
        PTRACE(1, MY_CODEC_LOG, "Encoder receive failed: " << AvError(err));
        return false;
      }

      bool ok = m_flash ? WriteFlv((uint8_t *)toPtr, toLen) : WriteLatm((uint8_t *)toPtr, toLen);
      av_packet_unref(m_packet);
      return ok;
    }


    bool WriteLatm(uint8_t * output, unsigned & toLen)
    {
      // AudioMuxElement(0): PayloadLengthInfo then PayloadMux, RFC 6416
      unsigned frameLen = (unsigned)m_packet->size;
      unsigned headerLen = frameLen / 255 + 1;
      if (headerLen + frameLen > toLen) {
        PTRACE(1, MY_CODEC_LOG, "Encoded frame of " << frameLen << " bytes does not fit in " << toLen);
        return false;
      }

      memset(output, 255, headerLen - 1);
      output[headerLen - 1] = (uint8_t)(frameLen % 255);
      memcpy(output + headerLen, m_packet->data, frameLen);
      toLen = headerLen + frameLen;
      return true;
    }


    bool WriteFlv(uint8_t * output, unsigned & toLen)
    {
      // FLV timestamps are milliseconds, encoder priming makes the first ones negative
      uint32_t timestamp = m_packet->pts > 0 ? (uint32_t)(m_packet->pts * 1000 / AAC_SAMPLE_RATE) : 0;
      unsigned length = 0;

      if (!m_sentSequenceHeader) {
        static const uint8_t DefaultConfig[] = { AAC_ASC_BYTE0, AAC_ASC_BYTE1 };
        const uint8_t * config = DefaultConfig;
        unsigned configLen = sizeof(DefaultConfig);
        if (m_context->extradata != NULL && m_context->extradata_size > 0) {
          config = m_context->extradata;
          configLen = (unsigned)m_context->extradata_size;
        }
        if (!WriteFlvTag(output, toLen, length, timestamp, AAC_FLV_SEQUENCE_HEADER, config, configLen))
          return false;
        m_sentSequenceHeader = true;
      }

      if (!WriteFlvTag(output, toLen, length, timestamp, AAC_FLV_RAW, m_packet->data, (unsigned)m_packet->size))
        return false;

      toLen = length;
      return true;
    }


    static bool WriteFlvTag(uint8_t * output,
                            unsigned maxLen,
                            unsigned & length,
                            uint32_t timestamp,
                            uint8_t packetType,
                            const uint8_t * data,
                            unsigned dataLen)
    {
      unsigned bodyLen = AAC_FLV_BODY_HEADER_SIZE + dataLen;
      unsigned tagLen = AAC_FLV_TAG_HEADER_SIZE + bodyLen;
      if (length + tagLen + AAC_FLV_TAG_TRAILER_SIZE > maxLen) {
        PTRACE(1, MY_CODEC_LOG, "FLV tag of " << tagLen << " bytes does not fit in " << (maxLen - length));
        return false;
      }

      uint8_t * ptr = output + length;
      *ptr++ = AAC_FLV_TAG_TYPE_AUDIO;
      *ptr++ = (uint8_t)(bodyLen >> 16);
      *ptr++ = (uint8_t)(bodyLen >> 8);
      *ptr++ = (uint8_t) bodyLen;
      *ptr++ = (uint8_t)(timestamp >> 16);
      *ptr++ = (uint8_t)(timestamp >> 8);
      *ptr++ = (uint8_t) timestamp;
      *ptr++ = (uint8_t)(timestamp >> 24); // TimestampExtended
      *ptr++ = 0;                          // StreamID, always zero
      *ptr++ = 0;
      *ptr++ = 0;
      *ptr++ = AAC_FLV_SOUND_HEADER;
      *ptr++ = packetType;
      memcpy(ptr, data, dataLen);
      ptr += dataLen;
      *ptr++ = (uint8_t)(tagLen >> 24);    // PreviousTagSize
      *ptr++ = (uint8_t)(tagLen >> 16);
      *ptr++ = (uint8_t)(tagLen >> 8);
      *ptr++ = (uint8_t) tagLen;

      length += tagLen + AAC_FLV_TAG_TRAILER_SIZE;
      return true;
    }
};


///////////////////////////////////////////////////////////////////////////////

class AACPluginDecoder : public AACPluginCodec
{
  public:
    AACPluginDecoder(const PluginCodec_Definition * defn)
      : AACPluginCodec(defn)
    {
      PTRACE(4, MY_CODEC_LOG, "Decoder created");
    }

    virtual bool Construct()
    {
      return OpenCodec(avcodec_find_decoder_by_name("aac"), false);
    }

    virtual bool Transcode(const void * fromPtr,
                             unsigned & fromLen,
                                 void * toPtr,
                             unsigned & toLen,
                             unsigned & /*flags*/)
    {
      unsigned outputLen = toLen;
      toLen = 0;
      if (fromLen == 0)
        return true;

      /* A payload may hold several access units, consume one at a time, the
         caller calls again for the rest. If the framing is broken, all of
         fromLen is consumed and nothing is output, discarding the payload. */
      const uint8_t * frame = NULL;
      unsigned frameLen = 0;
      if (!(m_flash ? ExtractFlv((const uint8_t *)fromPtr, fromLen, frame, frameLen)
                    : ExtractLatm((const uint8_t *)fromPtr, fromLen, frame, frameLen)))
        return true;

      if (frameLen == 0)
        return true;

      toLen = outputLen;
      return DecodeFrame(frame, frameLen, toPtr, toLen);
    }

  protected:
    static bool ExtractLatm(const uint8_t * payload, unsigned & fromLen, const uint8_t * & frame, unsigned & frameLen)
    {
      // AudioMuxElement(0): PayloadLengthInfo followed by the access unit, RFC 6416
      unsigned headerLen = 0;
      uint8_t lengthByte;
      do {
        if (headerLen >= fromLen) {
          PTRACE(2, MY_CODEC_LOG, "Truncated LATM PayloadLengthInfo in " << fromLen << " byte payload");
          return false;
        }
        lengthByte = payload[headerLen++];
        frameLen += lengthByte;
      } while (lengthByte == 255);

      if (frameLen > fromLen - headerLen) {
        PTRACE(2, MY_CODEC_LOG, "LATM frame of " << frameLen << " bytes exceeds remaining payload of " << (fromLen - headerLen));
        return false;
      }

      frame = payload + headerLen;
      fromLen = headerLen + frameLen;
      return true;
    }


    static bool ExtractFlv(const uint8_t * payload, unsigned & fromLen, const uint8_t * & frame, unsigned & frameLen)
    {
      // One complete FLV tag, see aacmf_inc.cxx
      if (fromLen < AAC_FLV_TAG_HEADER_SIZE + AAC_FLV_TAG_TRAILER_SIZE) {
        PTRACE(2, MY_CODEC_LOG, "Truncated FLV tag in " << fromLen << " byte payload");
        return false;
      }

      unsigned bodyLen = (payload[1] << 16) | (payload[2] << 8) | payload[3];
      unsigned tagLen = AAC_FLV_TAG_HEADER_SIZE + bodyLen + AAC_FLV_TAG_TRAILER_SIZE;
      if (tagLen > fromLen) {
        PTRACE(2, MY_CODEC_LOG, "FLV tag of " << tagLen << " bytes exceeds remaining payload of " << fromLen);
        return false;
      }
      fromLen = tagLen;

      const uint8_t * body = payload + AAC_FLV_TAG_HEADER_SIZE;
      if ((payload[0] & 0x1f) != AAC_FLV_TAG_TYPE_AUDIO || bodyLen < AAC_FLV_BODY_HEADER_SIZE || (body[0] >> 4) != 10) {
        PTRACE(4, MY_CODEC_LOG, "Ignoring FLV tag type " << (payload[0] & 0x1f) << " of " << bodyLen << " bytes");
        return true;
      }

      const uint8_t * data = body + AAC_FLV_BODY_HEADER_SIZE;
      unsigned dataLen = bodyLen - AAC_FLV_BODY_HEADER_SIZE;
      switch (body[1]) {
        case AAC_FLV_SEQUENCE_HEADER :
          // The decoder is fixed to AAC-LC 48 kHz stereo, the output PCM format depends on it
          if (dataLen < 2 || data[0] != AAC_ASC_BYTE0 || data[1] != AAC_ASC_BYTE1)
            PTRACE(2, MY_CODEC_LOG, "Unsupported FLV AudioSpecificConfig, only AAC-LC 48 kHz stereo is decoded");
          else
            PTRACE(4, MY_CODEC_LOG, "FLV AAC sequence header received");
          return true;

        case AAC_FLV_RAW :
          frame = data;
          frameLen = dataLen;
          return true;
      }

      PTRACE(2, MY_CODEC_LOG, "Unknown FLV AACPacketType " << (unsigned)body[1]);
      return true;
    }


    bool DecodeFrame(const uint8_t * frame, unsigned frameLen, void * toPtr, unsigned & toLen)
    {
      int err = av_new_packet(m_packet, frameLen);
      if (err < 0) {
        PTRACE(1, MY_CODEC_LOG, "Decoder packet allocation failed: " << AvError(err));
        return false;
      }
      memcpy(m_packet->data, frame, frameLen);
      m_packet->pts = m_pts;
      m_pts += AAC_FRAME_SAMPLES;

      err = avcodec_send_packet(m_context, m_packet);
      av_packet_unref(m_packet);
      if (err < 0) {
        PTRACE(1, MY_CODEC_LOG, "Decoder send failed: " << AvError(err));
        return false;
      }

      err = avcodec_receive_frame(m_context, m_frame);
      if (err == AVERROR(EAGAIN) || err == AVERROR_EOF) {
        toLen = 0;
        return true;
      }
      if (err < 0) {
        PTRACE(1, MY_CODEC_LOG, "Decoder receive failed: " << AvError(err));
        return false;
      }

      bool ok = WritePcm(toPtr, toLen);
      av_frame_unref(m_frame);
      return ok;
    }


    bool WritePcm(void * toPtr, unsigned & toLen)
    {
      if (m_frame->format != AV_SAMPLE_FMT_FLTP || m_frame->ch_layout.nb_channels < 2) {
        PTRACE(1, MY_CODEC_LOG, "Decoder produced unexpected sample format " << m_frame->format);
        return false;
      }

      unsigned samples = (unsigned)m_frame->nb_samples;
      unsigned bytes = samples * AAC_CHANNELS * sizeof(int16_t);
      if (bytes > toLen) {
        PTRACE(1, MY_CODEC_LOG, "Decoded frame of " << bytes << " bytes does not fit in " << toLen);
        return false;
      }

      const float * left = (const float *)m_frame->data[0];
      const float * right = (const float *)m_frame->data[1];
      int16_t * output = (int16_t *)toPtr;
      for (unsigned i = 0; i < samples; ++i) {
        output[i * 2] = ClampSample(left[i]);
        output[i * 2 + 1] = ClampSample(right[i]);
      }

      toLen = bytes;
      return true;
    }
};


///////////////////////////////////////////////////////////////////////////////

static struct PluginCodec_Definition MyCodecDefinition[] =
{
  PLUGINCODEC_AUDIO_CODEC_CXX(MyMediaFormat, AACPluginEncoder, AACPluginDecoder),
  PLUGINCODEC_AUDIO_CODEC_CXX(MyFlashMediaFormat, AACPluginEncoder, AACPluginDecoder)
};

PLUGIN_CODEC_IMPLEMENT_CXX(MY_CODEC, MyCodecDefinition);


/////////////////////////////////////////////////////////////////////////////
