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

#include "rfc2190.h"

#include <iostream>
#include <string.h>
#ifdef HAVE_MALLOC_H
#include <malloc.h>
#endif


const unsigned char PSC[3]      = { 0x00, 0x00, 0x80 };
const unsigned char PSC_Mask[3] = { 0xff, 0xff, 0xfc };

static size_t FindByteAlignedCode(const unsigned char * base, size_t len, const unsigned char * code, const unsigned char * mask, size_t codeLen)
{
  const unsigned char * ptr = base;
  while (len > codeLen) {
    size_t i;
    for (i = 0; i < codeLen; ++i) {
      if ((ptr[i] & mask[i]) != code[i])
        break;
    }
    if (i == codeLen)
      return ptr - base;
    ++ptr;
    --len;
  }
  return len;
}


static size_t FindPSC(const unsigned char * base, size_t len)
{
  return (int)FindByteAlignedCode(base, len, PSC, PSC_Mask, sizeof(PSC));
}

#if 0

static int FindGBSC(const unsigned char * base, int len, int & sbit)
{
  // a GBSC is the following bit sequence:
  //
  //               0000 0000 0000 0000 1
  //
  // as it may not be byte aligned, we look for byte aligned zero byte and then examine the bytes around it
  // to see if it is a GOB header
  // first check to see if we are already pointing to a GBSC
  if ((base[0] == 0x00) && (base[1] == 0x00) && ((base[2] & 0x80) != 0x80))
    return 0;

  const unsigned char * ptr = base + 1;
  while (len > 5) {
    if (ptr[0] == 0x00) {
      int offs = (int)(ptr - base - 1);
      sbit = 0;
      if (                                   (ptr[1]         == 0x00) && ((ptr[2] & 0x80) == 0x80) ) return offs+1;
      ++sbit;
      if (    ((ptr[-1] & 0x01) == 0x00) &&  (ptr[1]         == 0x01)                              ) return offs;
      ++sbit;
      if (    ((ptr[-1] & 0x03) == 0x00) && ((ptr[1] & 0xfe) == 0x02)                              ) return offs;
      ++sbit;
      if (    ((ptr[-1] & 0x07) == 0x00) && ((ptr[1] & 0xfc) == 0x04)                              ) return offs;
      ++sbit;
      if (    ((ptr[-1] & 0x0f) == 0x00) && ((ptr[1] & 0xf8) == 0x08)                              ) return offs;
      ++sbit;
      if (    ((ptr[-1] & 0x1f) == 0x00) && ((ptr[1] & 0xf0) == 0x10)                              ) return offs;
      ++sbit;
      if (    ((ptr[-1] & 0x3f) == 0x00) && ((ptr[1] & 0xe0) == 0x20)                              ) return offs;
      ++sbit;
      if (    ((ptr[-1] & 0x7f) == 0x00) && ((ptr[1] & 0xc0) == 0x40)                              ) return offs;
    }
    ++ptr;
    --len;
  }

  return -1;
}

#endif

///////////////////////////////////////////////////////////////////////////////////////3Y

RFC2190EncodedFrame::RFC2190EncodedFrame()
  : m_isIFrame(false)
{
}


bool RFC2190EncodedFrame::IsIntraFrame() const
{
  return m_isIFrame;
}


///////////////////////////////////////////////////////////////////////////////////////3Y

RFC2190Packetizer::RFC2190Packetizer()
  : TR(0)
  , m_frameSize(0)
  , annexD(0)
  , annexE(0)
  , annexF(0)
  , annexG(0)
  , pQuant(0)
  , cpm(0)
  , currFrag(0)
{
}


void RFC2190Packetizer::SetMaxPayloadSize(size_t size)
{
  m_maxPayloadSize = size - 8; // Allow for Mode B header
}


bool RFC2190Packetizer::Reset(size_t len)
{
  if (!OpalPluginFrame::Reset(len))
    return false;

  fragments.clear();
  currFrag = 0;

  // make sure data is at least long enough to contain PSC, TR & minimum PTYPE, PQUANT and CPM
  if (len < 7)
    return false;

  // ensure data starts with PSC
  //     0         1         2
  // 0000 0000 0000 0000 1000 00..
  if (FindPSC(m_buffer, len) != 0)
    return false;

  // get TR
  //     2         3    
  // .... ..XX XXXX XX..
  TR = ((m_buffer[2] << 6) & 0xfc) | (m_buffer[3] >> 2);
      
  // make sure mandatory part of PTYPE is present
  //     3    
  // .... ..10
  if ((m_buffer[3] & 0x03) != 2)
    return false;

  // we don't do split screen, document indicator, full picture freeze
  //     4    
  // XXX. ....
  if ((m_buffer[4] & 0xe0) != 0)
    return false;

  // get image size
  //     4
  // ...X XX..
  m_frameSize = (m_buffer[4] >> 2) & 0x7;
  if (m_frameSize < 1 || m_frameSize > 5) // Only sub-QCIF to 16CIF
    return false;

  // get I-frame flag
  //     4
  // .... ..X.
  m_isIFrame = (m_buffer[4] & 2) == 0;

  // get annex bits:
  //   Annex D - unrestricted motion vector mode
  //   Annex E - syntax-based arithmetic coding mode
  //   Annex F - advanced prediction mode
  //   Annex G - PB-frames mode
  //
  //     4         5
  // .... ...X XXX. ....
  annexD = m_buffer[4] & 0x01;
  annexE = m_buffer[5] & 0x80;
  annexF = m_buffer[5] & 0x40;
  annexG = m_buffer[5] & 0x20;

  // annex G not supported 
  if (annexG)
    return false;

  // get PQUANT
  //     5
  // ...X XXXX
  pQuant = m_buffer[5] & 0x1f;

  // get CPM
  //     6
  // X... ....
  cpm = (m_buffer[6] & 0x80) != 0;

  // ensure PEI is always 0
  //     6
  // .X.. ....
  if ((m_buffer[6] & 0x40) != 0) 
    return false;

PTRACE(5, "RFC2190", "size=" << len
       << ",I=" << m_isIFrame
       << ",TR=" << TR
       << ",D=" << annexD
       << ",E=" << annexE
       << ",F=" << annexF
       << ",G=" << annexG
       << ",PQUANT=" << pQuant);

  return true;
}


bool RFC2190Packetizer::AddPacket(const PluginCodec_RTP &, unsigned &)
{
  return false;
}


static bool IsStartCode(const unsigned char * ptr, size_t len)
{
  // Picture or GOB start code: 16 zero bits followed by a one
  return len >= 3 && ptr[0] == 0x00 && ptr[1] == 0x00 && (ptr[2] & 0x80) != 0;
}


static unsigned MBInfoBitOffset(const uint8_t * info)
{
  return info[0] | (info[1] << 8) | (info[2] << 16) | ((unsigned)info[3] << 24);
}


bool RFC2190Packetizer::FinishEncoding(const uint8_t * mbInfo, size_t mbInfoSize)
{
  if (!Reset(m_length))
    return false;

  size_t infoCount = mbInfo != NULL ? mbInfoSize/12 : 0;
  size_t infoIndex = 0;

  fragment frag;
  memset(&frag, 0, sizeof(frag));
  frag.quant = pQuant;

  while (frag.offset < m_length) {
    size_t remaining = m_length - frag.offset;
    frag.modeA = frag.sBit == 0 && IsStartCode(m_buffer + frag.offset, remaining);
    frag.length = remaining;
    frag.eBit = 0;

    fragment next = frag;

    if (remaining > m_maxPayloadSize) {
      // Prefer to split just before the last start code that fits.
      size_t split = 0;
      for (size_t i = m_maxPayloadSize; i > 2; --i) {
        if (IsStartCode(m_buffer + frag.offset + i, remaining - i)) {
          split = i;
          break;
        }
      }

      if (split > 0) {
        frag.length = split;
        next.sBit = 0;
      }
      else {
        // Otherwise split at the last macroblock boundary that fits.
        const uint8_t * chosen = NULL;
        while (infoIndex < infoCount) {
          const uint8_t * info = mbInfo + infoIndex*12;
          size_t bit = MBInfoBitOffset(info);
          if ((bit + 7)/8 > frag.offset + m_maxPayloadSize)
            break;
          if (bit/8 > frag.offset)
            chosen = info;
          ++infoIndex;
        }

        if (chosen != NULL) {
          size_t bit = MBInfoBitOffset(chosen);
          frag.length = (bit + 7)/8 - frag.offset;
          next.sBit = bit & 7;
          frag.eBit = next.sBit != 0 ? 8 - next.sBit : 0;
          next.quant = chosen[4] & 0x1f;
          next.gobn = chosen[5] & 0x1f;
          next.mba = (chosen[6] | (chosen[7] << 8)) & 0x1ff;
          memcpy(next.mv, chosen + 8, sizeof(next.mv));
        }
        else {
          PTRACE(3, "RFC2190", "No macroblock boundary available, splitting arbitrarily");
          frag.length = m_maxPayloadSize;
          next.sBit = 0;
        }
      }
    }

    fragments.push_back(frag);

    // A byte shared across a bit boundary goes in both packets
    next.offset = frag.offset + frag.length - (frag.eBit != 0 ? 1 : 0);
    frag = next;
  }

  PTRACE(5, "RFC2190", "Total fragments: " << fragments.size());
  return true;
}


bool RFC2190Packetizer::GetPacket(PluginCodec_RTP & outputFrame, unsigned int & flags)
{
  outputFrame.SetPayloadSize(0);
  if (currFrag >= fragments.size())
    return false;

  const fragment & frag = fragments[currFrag++];

  // offset of the data
  size_t headerSize = frag.modeA ? 4 : 8;

  // make sure RTP storage is sufficient
  size_t payloadRequired = headerSize + frag.length;
  size_t length = frag.length;
  if (!outputFrame.SetPayloadSize(payloadRequired)) {
    size_t payloadRemaining = outputFrame.GetMaxSize() - outputFrame.GetHeaderSize();
    PTRACE(2, "RFC2190", "Possible truncation of packet: " << payloadRequired << " > " << payloadRemaining);
    outputFrame.SetPayloadSize(payloadRemaining);
    length = payloadRemaining - headerSize;
  }

  // get ptr to payload that is about to be created
  unsigned char * ptr = outputFrame.GetPayloadPtr();

  unsigned char bits = (unsigned char)(((frag.sBit & 7) << 3) | (frag.eBit & 7));
  if (frag.modeA) {
    ptr[0] = bits;
    ptr[1] = (unsigned char)((m_frameSize << 5) | (m_isIFrame ? 0 : 0x10) | (annexD ? 0x08 : 0) | (annexE ? 0x04 : 0) | (annexF ? 0x02 : 0));
    ptr[2] = 0;
    ptr[3] = (unsigned char)TR;
  }
  else
  {
    // create the Mode B header
    ptr[0] = (unsigned char)(0x80 | bits);
    ptr[1] = (unsigned char)((m_frameSize << 5) | frag.quant);
    ptr[2] = (unsigned char)(((frag.gobn << 3) & 0xf8) | ((frag.mba >> 6) & 0x7));
    ptr[3] = (unsigned char)((frag.mba << 2) & 0xfc);
    unsigned mv = ((frag.mv[0] & 0x7f) << 21) | ((frag.mv[1] & 0x7f) << 14) |
                  ((frag.mv[2] & 0x7f) << 7)  |  (frag.mv[3] & 0x7f);
    ptr[4] = (unsigned char)((m_isIFrame ? 0 : 0x80) | (annexD ? 0x40 : 0) | (annexE ? 0x20 : 0) | (annexF ? 0x10 : 0) | (mv >> 24));
    ptr[5] = (unsigned char)(mv >> 16);
    ptr[6] = (unsigned char)(mv >> 8);
    ptr[7] = (unsigned char)mv;
  }

  // copy the data
  memcpy(ptr + headerSize, m_buffer + frag.offset, length);

  // Clear the ignored bits of bytes shared with neighbouring packets
  if (frag.sBit != 0)
    ptr[headerSize] &= 0xff >> frag.sBit;
  if (frag.eBit != 0)
    ptr[headerSize + length - 1] &= (0xff << frag.eBit) & 0xff;

  // set marker bit
  if (currFrag == fragments.size()) {
    flags |= PluginCodec_ReturnCoderLastFrame;
    outputFrame.SetMarker(1);
  }

  return true;
}


///////////////////////////////////////////////////////////////////////////////////////3Y

RFC2190Depacketizer::RFC2190Depacketizer()
{
  Reset();
}

bool RFC2190Depacketizer::Reset(size_t len)
{
  m_first               = true;
  m_skipUntilEndOfFrame = false;
  m_lastEbit            = 8;
  m_isIFrame            = false;
  return RFC2190EncodedFrame::Reset(len);
}


bool RFC2190Depacketizer::GetPacket(PluginCodec_RTP &, unsigned &)
{
  return false;
}


bool RFC2190Depacketizer::LostSync(unsigned & flags)
{
  m_skipUntilEndOfFrame = true;
  flags |= PluginCodec_ReturnCoderRequestIFrame;
  PTRACE(2, GetName(), "Error in received packet, resynchronising.");
  return true;
}


bool RFC2190Depacketizer::AddPacket(const PluginCodec_RTP & packet, unsigned & flags)
{
  // ignore packets if required
  if (m_skipUntilEndOfFrame) {
    if (packet.GetMarker()) 
      Reset();
    return true;
  }

  size_t payloadLen = packet.GetPayloadSize();

  // payload must be at least as long as mode A header + 1 byte
  if (payloadLen < 5)
    return LostSync(flags);

  unsigned char * payload = packet.GetPayloadPtr();
  unsigned int sbit = (payload[0] >> 3) & 0x07;
  unsigned hdrLen;

  // handle mode A frames
  if ((payload[0] & 0x80) == 0) {
    m_isIFrame = (payload[1] & 0x10) == 0;
    hdrLen = 4;
  }

  // handle mode B frames
  else if ((payload[0] & 0x40) == 0) {
    if (payloadLen < 9)
      return LostSync(flags);
    m_isIFrame = (payload[4] & 0x80) == 0;
    hdrLen = 8;
  }

  // handle mode C frames
  else {
    if (payloadLen < 13)
      return LostSync(flags);
    m_isIFrame = (payload[4] & 0x80) == 0;
    hdrLen = 12;
  }

  // if ebit and sbit do not add up, then we have lost sync
  if (((sbit + m_lastEbit) & 0x7) != 0)
    return LostSync(flags);

  unsigned char * src = payload + hdrLen;
  size_t cpyLen = payloadLen - hdrLen;

  // handle first partial byte
  if ((sbit != 0) && m_length > 0) {
    
    static unsigned char smasks[7] = { 0x7f, 0x3f, 0x1f, 0x0f, 0x07, 0x03, 0x01 };
    unsigned smask = smasks[sbit-1];
    m_buffer[m_length-1] |= (*src & smask);
    --cpyLen;
    ++src;
  }

  // keep ebit for next time
  m_lastEbit = payload[0] & 0x07;

  // copy whole bytes
  if (cpyLen > 0)
    return Append(src,cpyLen);

  // return 0 if no frame yet, return 1 if frame is available
  return true;
}

