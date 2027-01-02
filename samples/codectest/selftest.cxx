/*
 * selftest.cxx
 *
 * Automated pass/fail test of OPAL codecs for codectest.
 *
 * Each codec encodes and decodes a synthetic signal held in memory, using
 * the same transcoder loop as the interactive mode. The decoded signal is
 * then compared with the original.
 *
 * Copyright (c) 2027 Vox Lucida Pty Ltd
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
 *
 */

#include "precompile.h"
#include "main.h"

#include <codec/known.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <iomanip>
#include <sstream>
#include <string>
#include <vector>


namespace {

const double Pi = 3.14159265358979323846;

// Pass criteria
const double AudioSeconds        = 3.0;
const double MaxAudioDelay       = 0.25;   // seconds of codec delay searched for
const double MaxMissingAudio     = 0.20;   // seconds of audio a codec may hold back
const double MaxLevelError       = 6.0;    // dB
const double MinEnvelopeMatch    = 0.70;   // correlation, -1..1
const double MinSpectrumMatch    = 0.50;   // correlation, -1..1
const double MinG711SNR          = 30.0;   // dB, G.711 is normally about 38 dB

const unsigned VideoFrames       = 30;
const unsigned VideoWidth        = 352;
const unsigned VideoHeight       = 288;
const unsigned VideoRate         = 25;
const unsigned VideoBitRate      = 768000;
const double   MinVideoFrames    = 0.8;    // fraction of input frames decoded
const double   MinVideoPSNR      = 25.0;   // dB


std::string Fmt(const char * format, double a, double b = 0, double c = 0)
{
  char buf[256];
  snprintf(buf, sizeof(buf), format, a, b, c);
  return buf;
}


bool HasPrefix(const std::string & str, const char * prefix)
{
  return str.compare(0, strlen(prefix), prefix) == 0;
}


double ToDecibels(double ratio)
{
  return 10*log10(std::max(ratio, 1e-12));
}


double Correlation(const std::vector<double> & a, const std::vector<double> & b)
{
  size_t n = std::min(a.size(), b.size());
  if (n == 0)
    return 0;

  double meanA = 0, meanB = 0;
  for (size_t i = 0; i < n; ++i) {
    meanA += a[i];
    meanB += b[i];
  }
  meanA /= n;
  meanB /= n;

  double ab = 0, aa = 0, bb = 0;
  for (size_t i = 0; i < n; ++i) {
    double x = a[i] - meanA, y = b[i] - meanB;
    ab += x*y;
    aa += x*x;
    bb += y*y;
  }
  return aa > 0 && bb > 0 ? ab/sqrt(aa*bb) : 0;
}


bool Contains(const OpalMediaFormatList & list, const OpalMediaFormat & format)
{
  for (OpalMediaFormatList::const_iterator it = list.begin(); it != list.end(); ++it) {
    if (it->GetName() == format.GetName())
      return true;
  }
  return false;
}


bool IsRawFormat(const OpalMediaFormat & format)
{
  std::string name = format.GetName().c_str();
  if (format.GetMediaType() == OpalMediaType::Audio())
    return HasPrefix(name, OPAL_PCM16);
  return name == OPAL_YUV420P || name == OPAL_RGB24;
}


/* Find a raw format that can both feed the encoder and come out of the
   decoder. Prefer one that matches the codec's own rate and channels. */
OpalMediaFormat FindRawFormat(const OpalMediaFormat & format)
{
  OpalMediaFormatList sources = OpalTranscoder::GetSourceFormats(format);
  OpalMediaFormatList destinations = OpalTranscoder::GetDestinationFormats(format);

  OpalMediaFormat best;
  int bestScore = -1;
  for (OpalMediaFormatList::const_iterator it = sources.begin(); it != sources.end(); ++it) {
    if (!IsRawFormat(*it) || !Contains(destinations, *it))
      continue;

    int score = 0;
    if (format.GetMediaType() == OpalMediaType::Audio()) {
      if (it->GetOptionInteger(OpalAudioFormat::ChannelsOption(), 1) ==
          format.GetOptionInteger(OpalAudioFormat::ChannelsOption(), 1))
        score += 2;
      if (it->GetClockRate() == format.GetClockRate())
        score += 1;
    }
    else if (it->GetName() == OPAL_YUV420P)
      score += 1;

    if (score > bestScore) {
      best = *it;
      bestScore = score;
    }
  }
  return best;
}


bool IsAudioOrVideo(const OpalMediaFormat & format)
{
  if (format.GetMediaType() == OpalMediaType::Audio())
    return true;
#if OPAL_VIDEO
  if (format.GetMediaType() == OpalMediaType::Video())
    return true;
#endif
  return false;
}


///////////////////////////////////////////////////////////////////////////////

class SelfTest : public TranscoderThread
{
  public:
    SelfTest(const OpalMediaFormat & format)
      : TranscoderThread(0, "SelfTest")
      , m_format(format)
    {
      m_formatName = format.GetName();
    }

    OpalMediaFormat SelectRawFormat(const OpalMediaFormat & format) override
    {
      return FindRawFormat(format);
    }

    void Stop() override { }

    PDECLARE_NOTIFIER(OpalMediaCommand, SelfTest, OnCommand);

    /// Set up, run and evaluate. Returns true on a pass.
    bool Run(PArgList & args)
    {
      if (InitialiseCodec(args, m_format.GetMediaType(), m_mediaFormat, m_rawFormat) >= 0 ||
          !m_encoder || !m_decoder) {
        Fail("could not create encoder and decoder");
        return false;
      }
      m_calcSNR = false;   // The interactive SNR code only handles VideoThread

      if (Setup(args)) {
        m_encoder->SetCommandNotifier(PCREATE_NOTIFIER(OnCommand));
        m_decoder->SetCommandNotifier(PCREATE_NOTIFIER(OnCommand));
        m_running = true;
        Start();
        WaitForTermination();
        m_running = false;

        if (m_encodeErrors > 0)
          Fail(Fmt("encoder failed on %.0f frames", (double)m_encodeErrors));
        if (m_decodeErrors > 0)
          Fail(Fmt("decoder failed on %.0f packets", (double)m_decodeErrors));

        if (m_encodedPackets == 0 || m_encodedBytes == 0)
          Fail("encoder produced no data");
        else if (m_outputFrames == 0)
          Fail("decoder produced no data");
        else
          Evaluate();
      }

      // Release the codecs here so that a crash on teardown is attributed too
      m_encoder.reset();
      m_encoder2.reset();
      m_decoder.reset();
      m_decoder2.reset();

      return m_failures.empty();
    }

    std::string m_summary;
    std::vector<std::string> m_failures;

  protected:
    virtual bool Setup(PArgList & args) = 0;
    virtual void Evaluate() = 0;

    void Fail(const std::string & reason) { m_failures.push_back(reason); }

    double BitRate(double seconds) const
    {
      return seconds > 0 ? m_encodedBytes*8.0/seconds/1000 : 0;
    }

    OpalMediaFormat m_format;
    OpalMediaFormat m_mediaFormat;
    OpalMediaFormat m_rawFormat;
};


void SelfTest::OnCommand(OpalMediaCommand & cmd, P_INT_PTR)
{
#if !OPAL_VIDEO
  (void)cmd;
#else
  if (PIsDescendant(&cmd, OpalVideoUpdatePicture) && m_encoder) {
    cout << "Decoder requested an I-frame" << endl;
    m_encoder->ExecuteCommand(cmd);
  }
#endif
}


///////////////////////////////////////////////////////////////////////////////

typedef std::vector<double> Signal;

/* A voiced, speech-like signal: syllables of differing length, pitch and
   vowel colour, separated by short gaps. Speech codecs handle this far
   better than a steady tone, and the irregular rhythm makes the codec delay
   unambiguous. Each channel gets its own sequence. */
Signal MakeSpeech(unsigned rate, unsigned channel)
{
  static const double lengths[] = { 0.22, 0.14, 0.30, 0.18, 0.26, 0.12, 0.20, 0.34 };
  static const double gaps[]    = { 0.06, 0.10, 0.05, 0.14, 0.08, 0.05, 0.12, 0.07 };
  static const double pitches[] = { 140, 190, 160, 230, 120, 210, 175, 250 };
  static const double formants[][2] = { { 700, 1200 }, { 350, 2200 }, { 500, 1700 },
                                        { 400, 900 }, { 600, 1900 }, { 300, 1400 } };
  static const double levels[]  = { 1.0, 0.6, 0.85, 0.5, 0.95, 0.7, 0.55, 0.8 };

  Signal signal((size_t)(AudioSeconds*rate), 0.0);
  size_t pos = rate/10;
  unsigned n = channel*3;
  double phase = 0;

  while (pos < signal.size()) {
    size_t len = (size_t)(lengths[n%8]*rate);
    double pitch = pitches[(n+channel)%8];
    const double * formant = formants[(n*5+channel)%6];

    std::vector<double> gains;
    double total = 0;
    for (int h = 1; h*pitch*1.1 < 3400; ++h) {
      double f = h*pitch;
      double g = 0.05;
      for (int k = 0; k < 2; ++k) {
        double d = (f - formant[k])/150;
        g += 1/(1 + d*d);
      }
      gains.push_back(g);
      total += g*g;
    }
    double scale = 5000*levels[n%8]/sqrt(total/2);

    for (size_t i = 0; i < len && pos < signal.size(); ++i, ++pos) {
      double t = (double)i/len;
      double envelope = sin(Pi*t);
      envelope = std::min(1.0, envelope*1.5);
      phase += 2*Pi*pitch*(1.05 - 0.1*t)/rate;
      double s = 0;
      for (size_t h = 0; h < gains.size(); ++h)
        s += gains[h]*sin(phase*(h+1));
      signal[pos] = s*scale*envelope;
    }
    pos += (size_t)(gaps[n%8]*rate);
    ++n;
  }
  return signal;
}


/// Reduce to roughly 8 kHz for analysis. The test signal stays below 3.4 kHz.
Signal Decimate(const Signal & in, unsigned factor)
{
  Signal out(in.size()/factor);
  for (size_t i = 0; i < out.size(); ++i) {
    double sum = 0;
    for (unsigned j = 0; j < factor; ++j)
      sum += in[i*factor + j];
    out[i] = sum/factor;
  }
  return out;
}


double Energy(const Signal & s, size_t start, size_t len)
{
  double sum = 0;
  for (size_t i = start; i < start+len && i < s.size(); ++i)
    sum += s[i]*s[i];
  return sum;
}


std::vector<double> Envelope(const Signal & s, size_t start, size_t hop, size_t count)
{
  std::vector<double> env(count);
  for (size_t i = 0; i < count; ++i)
    env[i] = sqrt(Energy(s, start + i*hop, hop)/hop);
  return env;
}


/* Compare the spectral shape of the input and output over the windows in
   which the input is active. Each window's mean level is removed, so this
   measures whether pitch and vowel survived. Noise, or audio at the wrong
   sample rate, scores low even when its loudness follows the input. */
double SpectrumMatch(const Signal & in, const Signal & out, size_t delay, unsigned rate, size_t len)
{
  const int Bands = 12;
  const int Bins = 6;
  size_t window = rate/25;

  std::vector<double> hann(window);
  for (size_t i = 0; i < window; ++i)
    hann[i] = 0.5 - 0.5*cos(2*Pi*i/window);

  double coeff[Bands*Bins];
  for (int k = 0; k < Bands*Bins; ++k)
    coeff[k] = 2*cos(2*Pi*150*pow(3000.0/150, (k + 0.5)/(Bands*Bins))/rate);

  std::vector<double> frame(window);
  auto shape = [&](const Signal & s, size_t start, std::vector<double> & result) {
    for (size_t i = 0; i < window; ++i)
      frame[i] = s[start+i]*hann[i];
    double bands[Bands];
    double mean = 0;
    for (int b = 0; b < Bands; ++b) {
      double energy = 0;
      for (int k = 0; k < Bins; ++k) {
        double c = coeff[b*Bins + k];
        double s1 = 0, s2 = 0;
        for (size_t i = 0; i < window; ++i) {
          double s0 = frame[i] + c*s1 - s2;
          s2 = s1;
          s1 = s0;
        }
        energy += s1*s1 + s2*s2 - c*s1*s2;
      }
      bands[b] = ToDecibels(energy/(window*window) + 10);
      mean += bands[b]/Bands;
    }
    for (int b = 0; b < Bands; ++b)
      result.push_back(bands[b] - mean);
  };

  std::vector<double> a, b;
  for (size_t start = 0; start + window <= len; start += window) {
    if (Energy(in, start, window)/window < 500.0*500.0)
      continue;
    shape(in, start, a);
    shape(out, start + delay, b);
  }
  return Correlation(a, b);
}


/// Find the delay, in samples, that best lines up the output with the input.
size_t FindDelay(const Signal & in, const Signal & out, size_t maxDelay, size_t len)
{
  // Coarse search on the envelope, then refine on the waveform.
  const size_t hop = 16;
  size_t count = len/hop;
  std::vector<double> ref = Envelope(in, 0, hop, count);
  size_t coarse = 0;
  double best = -2;
  for (size_t d = 0; d <= maxDelay; d += hop) {
    double c = Correlation(ref, Envelope(out, d, hop, count));
    if (c > best) {
      best = c;
      coarse = d;
    }
  }

  size_t lo = coarse > 4*hop ? coarse - 4*hop : 0;
  size_t hi = std::min(maxDelay, coarse + 4*hop);
  size_t fine = coarse;
  best = -1;
  for (size_t d = lo; d <= hi; ++d) {
    double ab = 0;
    for (size_t i = 0; i < len; ++i)
      ab += in[i]*out[d+i];
    if (fabs(ab) > best) {
      best = fabs(ab);
      fine = d;
    }
  }
  return fine;
}


class AudioSelfTest : public SelfTest
{
  public:
    AudioSelfTest(const OpalMediaFormat & format)
      : SelfTest(format), m_rate(0), m_channels(0), m_frameBytes(0), m_pos(0) { }

  protected:
    bool Setup(PArgList & args) override
    {
      m_rate = m_rawFormat.GetClockRate();
      m_channels = m_rawFormat.GetOptionInteger(OpalAudioFormat::ChannelsOption(), 1);
      m_frameBytes = m_encoder->GetOptimalDataFrameSize(true);
      if (m_rate == 0 || m_channels == 0 || m_frameBytes <= 0 || m_frameBytes % (2*m_channels) != 0) {
        Fail("invalid audio frame size");
        return false;
      }

      for (unsigned c = 0; c < m_channels; ++c)
        m_input.push_back(MakeSpeech(m_rate, c));
      m_output.resize(m_channels);

      size_t frameSamples = m_frameBytes/(2*m_channels);
      if (!args.HasOption("count"))
        m_framesToTranscode = (int)((m_input[0].size() + frameSamples - 1)/frameSamples);
      m_frameTime = (int)(frameSamples*m_mediaFormat.GetClockRate()/m_rate);
      return true;
    }

    bool Read(RTP_DataFrame & frame) override
    {
      m_timestamp += m_frameTime;
      frame.SetPayloadSize(m_frameBytes);
      short * pcm = (short *)frame.GetPayloadPtr();
      size_t samples = m_frameBytes/(2*m_channels);
      for (size_t i = 0; i < samples; ++i, ++m_pos) {
        for (unsigned c = 0; c < m_channels; ++c) {
          const Signal & in = m_input[c];
          *pcm++ = (short)lrint(in[m_pos % in.size()]);
        }
      }
      return true;
    }

    bool Write(const RTP_DataFrame & frame) override
    {
      const short * pcm = (const short *)frame.GetPayloadPtr();
      size_t samples = frame.GetPayloadSize()/(2*m_channels);
      for (size_t i = 0; i < samples; ++i) {
        for (unsigned c = 0; c < m_channels; ++c)
          m_output[c].push_back(*pcm++);
      }
      return true;
    }

    void Evaluate() override
    {
      double inSeconds = (double)m_pos/m_rate;
      double outSeconds = (double)m_output[0].size()/m_rate;
      m_summary = Fmt("%2.0f kHz", m_rate/1000.0) + (m_channels > 1 ? " stereo" : " mono  ") +
                  Fmt(" %8.1f kb/s", BitRate(inSeconds));

      if (fabs(inSeconds - outSeconds) > MaxMissingAudio)
        Fail(Fmt("decoded %.2f s of audio from %.2f s", outSeconds, inSeconds));

      unsigned factor = std::max(1u, m_rate/8000);
      unsigned rate = m_rate/factor;
      size_t maxDelay = (size_t)(MaxAudioDelay*rate);
      size_t available = std::min(m_input[0].size(), std::min(m_pos, m_output[0].size()))/factor;
      if (available < maxDelay + rate) {
        Fail("too little audio to analyse");
        return;
      }
      size_t len = available - maxDelay;

      double worstLevel = 0, worstEnvelope = 1, worstSpectrum = 1, worstSNR = 100;
      for (unsigned c = 0; c < m_channels; ++c) {
        Signal in = Decimate(m_input[c], factor);
        Signal out = Decimate(m_output[c], factor);
        out.resize(std::max(out.size(), len + maxDelay), 0.0);

        size_t delay = FindDelay(in, out, maxDelay, len);

        double inEnergy = Energy(in, 0, len);
        double outEnergy = Energy(out, delay, len);
        double level = ToDecibels(outEnergy/inEnergy);
        if (fabs(level) > fabs(worstLevel))
          worstLevel = level;

        size_t hop = rate/50;
        worstEnvelope = std::min(worstEnvelope,
            Correlation(Envelope(in, 0, hop, len/hop), Envelope(out, delay, hop, len/hop)));

        worstSpectrum = std::min(worstSpectrum, SpectrumMatch(in, out, delay, rate, len));

        // Waveform SNR at the full sample rate
        double noise = 0, signal = 0;
        for (size_t i = 0; i < len*factor; ++i) {
          double d = m_input[c][i] - m_output[c][i + delay*factor];
          noise += d*d;
          signal += m_input[c][i]*m_input[c][i];
        }
        worstSNR = std::min(worstSNR, noise > 0 ? ToDecibels(signal/noise) : 100.0);
      }

      if (fabs(worstLevel) < 0.05)
        worstLevel = 0;
      m_summary += Fmt("  level %+5.1f dB  envelope %.2f  spectrum %.2f", worstLevel, worstEnvelope, worstSpectrum);
      m_summary += Fmt("  SNR %5.1f dB", worstSNR);

      if (fabs(worstLevel) > MaxLevelError)
        Fail(Fmt("level changed by %+.1f dB (limit %.0f dB)", worstLevel, MaxLevelError));
      if (worstEnvelope < MinEnvelopeMatch)
        Fail(Fmt("envelope match %.2f (minimum %.2f)", worstEnvelope, MinEnvelopeMatch));
      if (worstSpectrum < MinSpectrumMatch)
        Fail(Fmt("spectrum match %.2f (minimum %.2f)", worstSpectrum, MinSpectrumMatch));
      if (HasPrefix(m_format.GetName().c_str(), "G.711") && worstSNR < MinG711SNR)
        Fail(Fmt("SNR %.1f dB (minimum %.0f dB)", worstSNR, MinG711SNR));
    }

  private:
    unsigned m_rate;
    unsigned m_channels;
    PINDEX   m_frameBytes;
    size_t   m_pos;
    std::vector<Signal> m_input;
    std::vector<Signal> m_output;
};


///////////////////////////////////////////////////////////////////////////////

#if OPAL_VIDEO

typedef std::vector<BYTE> Picture;

class VideoSelfTest : public SelfTest
{
  public:
    VideoSelfTest(const OpalMediaFormat & format)
      : SelfTest(format), m_width(0), m_height(0), m_rgb(false), m_next(0), m_badSize(0), m_compared(0), m_sumPSNR(0), m_sawIntra(false) { }

  protected:
    bool Setup(PArgList & args) override
    {
      m_rgb = m_rawFormat.GetName() == OPAL_RGB24;

      unsigned width = VideoWidth, height = VideoHeight;
      if (args.HasOption("frame-size") && !PVideoFrameInfo::ParseSize(args.GetOptionString("frame-size"), width, height)) {
        Fail("invalid frame size");
        return false;
      }
      unsigned rate = args.HasOption("frame-rate") ? args.GetOptionString("frame-rate").AsUnsigned() : VideoRate;
      if (rate == 0) {
        Fail("invalid frame rate");
        return false;
      }
      m_frameTime = m_mediaFormat.GetClockRate()/rate;

      m_mediaFormat.SetOptionInteger(OpalVideoFormat::FrameWidthOption(), width);
      m_mediaFormat.SetOptionInteger(OpalVideoFormat::FrameHeightOption(), height);
      m_mediaFormat.SetOptionInteger(OpalVideoFormat::MaxRxFrameWidthOption(), width);
      m_mediaFormat.SetOptionInteger(OpalVideoFormat::MaxRxFrameHeightOption(), height);
      m_mediaFormat.SetOptionInteger(OpalVideoFormat::FrameTimeOption(), m_frameTime);
      // Leave uncompressed formats at their own rate.
      if (!args.HasOption("bit-rate") && !HasPrefix(m_format.GetName().c_str(), "RFC4175"))
        m_mediaFormat.SetOptionInteger(OpalMediaFormat::TargetBitRateOption(), VideoBitRate);
      if (args.HasOption('p')) {
        unsigned bytes = args.GetOptionString('p').AsUnsigned();
        m_encoder->SetMaxOutputSize(bytes);
        m_mediaFormat.SetOptionInteger(OpalMediaFormat::MaxTxPacketSizeOption(), bytes);
      }

      m_encoder->UpdateMediaFormats(OpalMediaFormat(), m_mediaFormat);
      m_mediaFormat = m_encoder->GetOutputFormat();
      m_width = m_mediaFormat.GetOptionInteger(OpalVideoFormat::FrameWidthOption());
      m_height = m_mediaFormat.GetOptionInteger(OpalVideoFormat::FrameHeightOption());
      if (m_width < 16 || m_height < 16 || (m_width & 1) || (m_height & 1)) {
        Fail("invalid video frame size");
        return false;
      }

      if (!args.HasOption("count"))
        m_framesToTranscode = VideoFrames;
      return true;
    }

    size_t PictureSize() const
    {
      return m_rgb ? (size_t)m_width*m_height*3 : OpalDataSizeYUV420P(m_width, m_height);
    }

    /// A shaded background with a box moving across it.
    Picture MakePicture(unsigned n) const
    {
      Picture pic(PictureSize());
      unsigned boxW = m_width/4, boxH = m_height/4;
      unsigned boxX = (n*6) % (m_width - boxW), boxY = (n*4) % (m_height - boxH);
      size_t lumaSize = (size_t)m_width*m_height;

      for (unsigned y = 0; y < m_height; ++y) {
        for (unsigned x = 0; x < m_width; ++x) {
          bool inBox = x >= boxX && x < boxX+boxW && y >= boxY && y < boxY+boxH;
          BYTE luma = inBox ? 220 : (BYTE)(40 + 120*x/m_width + 40*y/m_height);
          BYTE cb = inBox ? 90 : (BYTE)(100 + 56*y/m_height);
          BYTE cr = inBox ? 170 : (BYTE)(156 - 56*x/m_width);
          size_t i = (size_t)y*m_width + x;
          if (m_rgb) {
            pic[i*3] = luma;
            pic[i*3+1] = cb;
            pic[i*3+2] = cr;
          }
          else {
            pic[i] = luma;
            if ((x & 1) == 0 && (y & 1) == 0) {
              size_t j = (size_t)(y/2)*(m_width/2) + x/2;
              pic[lumaSize + j] = cb;
              pic[lumaSize + lumaSize/4 + j] = cr;
            }
          }
        }
      }
      return pic;
    }

    void CheckIntra()
    {
      OpalVideoTranscoder * encoder = dynamic_cast<OpalVideoTranscoder *>(m_encoder.get());
      if (encoder != NULL && encoder->WasLastFrameIFrame())
        m_sawIntra = true;
    }

    bool Read(RTP_DataFrame & frame) override
    {
      CheckIntra();
      m_timestamp += m_frameTime;
      frame.SetPayloadSize(sizeof(PluginCodec_Video_FrameHeader) + PictureSize());
      frame.SetMarker(true);
      PluginCodec_Video_FrameHeader * hdr = (PluginCodec_Video_FrameHeader *)frame.GetPayloadPtr();
      hdr->x = hdr->y = 0;
      hdr->width = m_width;
      hdr->height = m_height;
      m_input.push_back(MakePicture((unsigned)m_input.size()));
      m_timestamps.push_back(m_timestamp);
      memcpy(OpalVideoFrameDataPtr(hdr), m_input.back().data(), PictureSize());
      return true;
    }

    double PSNR(const Picture & ref, const BYTE * out) const
    {
      double sum = 0;
      for (size_t i = 0; i < ref.size(); ++i) {
        int d = (int)ref[i] - (int)out[i];
        sum += d*d;
      }
      return sum > 0 ? std::min(100.0, ToDecibels(255.0*255.0*ref.size()/sum)) : 100.0;
    }

    bool Write(const RTP_DataFrame & frame) override
    {
      if (frame.GetPayloadSize() < (PINDEX)(sizeof(PluginCodec_Video_FrameHeader) + PictureSize())) {
        ++m_badSize;
        return true;
      }
      const PluginCodec_Video_FrameHeader * hdr = (const PluginCodec_Video_FrameHeader *)frame.GetPayloadPtr();
      if (hdr->width != m_width || hdr->height != m_height) {
        ++m_badSize;
        return true;
      }
      const BYTE * out = OpalVideoFrameDataPtr(hdr);

      /* Match on timestamp. Some codecs rewrite timestamps, so otherwise
         take the closest of the frames still waiting to come out. */
      size_t match = m_input.size();
      double psnr = 0;
      for (size_t i = m_next; i < m_input.size(); ++i) {
        if (m_timestamps[i] == frame.GetTimestamp()) {
          match = i;
          psnr = PSNR(m_input[i], out);
          break;
        }
      }
      if (match == m_input.size()) {
        psnr = -1;
        for (size_t i = m_next; i < m_input.size(); ++i) {
          double p = PSNR(m_input[i], out);
          if (p > psnr) {
            psnr = p;
            match = i;
          }
        }
        if (match == m_input.size())
          return true;
      }

      m_next = match + 1;
      m_sumPSNR += psnr;
      ++m_compared;
      return true;
    }

    void Evaluate() override
    {
      CheckIntra();
      double seconds = (double)m_inputFrames*m_frameTime/m_mediaFormat.GetClockRate();
      double psnr = m_compared > 0 ? m_sumPSNR/m_compared : 0;
      std::string size = Fmt("%.0fx%.0f", m_width, m_height);
      size.resize(std::max<size_t>(size.size(), 13), ' ');
      m_summary = size + Fmt(" %8.1f kb/s", BitRate(seconds)) +
                  Fmt("  frames %.0f/%.0f  PSNR %5.1f dB", (double)m_compared, (double)m_inputFrames, psnr);

      // Without this OPAL keeps requesting I-frames for the whole call
      std::string name = m_format.GetName().c_str();
      if (HasPrefix(name, "ff"))
        name.erase(0, 2);
      if (!m_sawIntra && (HasPrefix(name, "H.26") || HasPrefix(name, "VP") || HasPrefix(name, "MPEG4")))
        Fail("encoder never reported an I-frame");
      if (m_badSize > 0)
        Fail(Fmt("%.0f decoded frames had the wrong size", (double)m_badSize));
      if (m_compared < MinVideoFrames*m_inputFrames)
        Fail(Fmt("decoded %.0f of %.0f frames", (double)m_compared, (double)m_inputFrames));
      if (m_compared > 0 && psnr < MinVideoPSNR)
        Fail(Fmt("PSNR %.1f dB (minimum %.0f dB)", psnr, MinVideoPSNR));
    }

  private:
    unsigned m_width, m_height;
    bool m_rgb;
    std::vector<Picture> m_input;
    std::vector<DWORD> m_timestamps;
    size_t m_next;
    unsigned m_badSize;
    unsigned m_compared;
    double m_sumPSNR;
    bool m_sawIntra;
};

#endif // OPAL_VIDEO


/// Divert cout and cerr while a test runs.
class CapturedOutput
{
  public:
    CapturedOutput()
      : m_out(cout.rdbuf(m_log.rdbuf()))
      , m_err(cerr.rdbuf(m_log.rdbuf()))
      , m_flags(cout.flags())
      , m_precision(cout.precision())
    { }

    ~CapturedOutput()
    {
      cout.rdbuf(m_out);
      cerr.rdbuf(m_err);
      cout.flags(m_flags);
      cout.precision(m_precision);
    }

    std::string Log() const { return m_log.str(); }

  private:
    std::ostringstream m_log;
    std::streambuf * m_out;
    std::streambuf * m_err;
    std::ios::fmtflags m_flags;
    std::streamsize m_precision;
};

} // namespace


int RunCodecSelfTest(PArgList & args)
{
  std::vector<OpalMediaFormat> formats;
  std::vector<std::string> skipped;
  unsigned failed = 0;

  if (args.GetCount() > 0) {
    for (PINDEX i = 0; i < args.GetCount(); ++i) {
      OpalMediaFormat format(args[i]);
      if (!format.IsValid() || !IsAudioOrVideo(format) || FindRawFormat(format).IsEmpty()) {
        cout << "FAIL  " << args[i] << ": not a codec with both an encoder and a decoder" << endl;
        ++failed;
      }
      else
        formats.push_back(format);
    }
  }
  else {
    OpalMediaFormatList all = OpalMediaFormat::GetAllRegisteredMediaFormats();
    for (int pass = 0; pass < 2; ++pass) {
      for (OpalMediaFormatList::iterator it = all.begin(); it != all.end(); ++it) {
        bool audio = it->GetMediaType() == OpalMediaType::Audio();
        if (audio != (pass == 0) || !it->IsTransportable() || !IsAudioOrVideo(*it))
          continue;
        if (FindRawFormat(*it).IsEmpty())
          skipped.push_back(it->GetName().c_str());
        else
          formats.push_back(*it);
      }
    }
  }

  // With --list, only name the codecs that would be tested.
  if (args.HasOption("list")) {
    for (size_t i = 0; i < formats.size(); ++i)
      cout << "codec: " << formats[i].GetName() << '\n';
    for (size_t i = 0; i < skipped.size(); ++i)
      cout << "skip: " << skipped[i] << '\n';
    cout << flush;
    return failed > 0 ? 1 : 0;
  }

  for (size_t i = 0; i < skipped.size(); ++i)
    cout << "SKIP  " << skipped[i] << ": needs both an encoder and a decoder" << endl;

  unsigned passed = 0;
  for (size_t i = 0; i < formats.size(); ++i) {
    std::string name = formats[i].GetName().c_str();
    std::unique_ptr<SelfTest> test;
#if OPAL_VIDEO
    if (formats[i].GetMediaType() == OpalMediaType::Video())
      test.reset(new VideoSelfTest(formats[i]));
    else
#endif
      test.reset(new AudioSelfTest(formats[i]));

    bool ok;
    std::string log;
    {
      CapturedOutput capture;
      ok = test->Run(args);
      log = capture.Log();
    }

    std::ostringstream line;
    line << (ok ? "PASS  " : "FAIL  ") << std::left << std::setw(22) << name << ' ' << test->m_summary;
    cout << line.str() << endl;
    for (size_t f = 0; f < test->m_failures.size(); ++f)
      cout << "      " << test->m_failures[f] << endl;

    if (!ok || args.HasOption('i')) {
      std::istringstream lines(log);
      std::string text;
      while (std::getline(lines, text))
        cout << "      | " << text << '\n';
      cout << flush;
    }

    if (ok)
      ++passed;
    else
      ++failed;
  }

  if (args.GetCount() != 1)
    cout << passed << " passed, " << failed << " failed, " << skipped.size() << " skipped" << endl;

  if (passed == 0 && failed == 0) {
    cout << "No codecs found to test" << endl;
    return 1;
  }
  return failed > 0 ? 1 : 0;
}


// End of File ///////////////////////////////////////////////////////////////
