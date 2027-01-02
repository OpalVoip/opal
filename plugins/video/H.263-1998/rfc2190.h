/*
 * RFC 2190 packetiser and unpacketiser 
 *
 * Copyright (C) 2008 Post Increment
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
 * The Original Code is Opal
 *
 * Contributor(s): Craig Southeren <craigs@postincrement.com>
 *
 */

#ifndef _RFC2190_H_
#define _RFC2190_H_

#include "../common/ffmpeg.h"

#include <vector>


class PluginCodec_RTP;


class RFC2190EncodedFrame : public OpalPluginFrame
{
  public:
    RFC2190EncodedFrame();
    virtual const char * GetName() const override { return "RFC2190"; }
    virtual bool IsIntraFrame() const override;
  protected:
    bool m_isIFrame;
};


class RFC2190Packetizer : public RFC2190EncodedFrame
{
  public:
    RFC2190Packetizer();

    virtual void SetMaxPayloadSize(size_t size) override;
    virtual bool Reset(size_t len = 0) override;

    virtual bool GetPacket(PluginCodec_RTP & rtp, unsigned & flags) override;
    virtual bool AddPacket(const PluginCodec_RTP & rtp, unsigned & flags) override;

    virtual bool FinishEncoding(const uint8_t * mbInfo, size_t mbInfoSize) override;

  private:
    unsigned int TR;
    size_t m_frameSize;
    int annexD, annexE, annexF, annexG, pQuant, cpm;

    struct fragment {
      size_t offset;      // First byte in m_buffer
      size_t length;      // Bytes, including any shared partial bytes
      unsigned sBit;      // Unused bits at the start of the first byte
      unsigned eBit;      // Unused bits at the end of the last byte
      bool modeA;
      unsigned quant;
      unsigned gobn;
      unsigned mba;
      unsigned char mv[4];
    };

    std::vector<fragment> fragments;
    size_t currFrag;
};


class RFC2190Depacketizer : public RFC2190EncodedFrame
{
  public:
    RFC2190Depacketizer();

    virtual bool Reset(size_t len = 0) override;
    virtual bool GetPacket(PluginCodec_RTP & rtp, unsigned & flags) override;
    virtual bool AddPacket(const PluginCodec_RTP & rtp, unsigned & flags) override;

  protected:
    bool LostSync(unsigned & flags);

    bool     m_first;
    bool     m_skipUntilEndOfFrame;
    unsigned m_lastEbit;
};

#endif // _RFC2190_H_

