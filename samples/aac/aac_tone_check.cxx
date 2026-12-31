/*
 * Encode a 440 Hz tone to AAC-48S and AAC-48S-F and decode it.
 * The tone has to be present in the decoded PCM. No socket is opened.
 */

#include <ptlib.h>
#include <ptlib/pprocess.h>

#include <codec/opalplugin.h>
#include <codec/known.h>

#include <cmath>
#include <cstdio>
#include <vector>

#include "../../src/codec/aacmf_inc.cxx"

extern "C" struct PluginCodec_Definition * OpalCodecPlugin_GetCodecs(unsigned * count, unsigned version);
extern PluginCodec_LogFunction PluginCodec_LogFunctionInstance;


static int LogToStderr(unsigned level,
                       const char * /*file*/,
                       unsigned /*line*/,
                       const char * section,
                       const char * log)
{
  if (log != NULL && level <= 2)
    fprintf(stderr, "%s: %s\n", section != NULL ? section : "AAC", log);
  return 1;
}


static double Goertzel(const int16_t * samples, unsigned count, unsigned stride, double frequency)
{
  double omega = 2.0 * 3.14159265358979323846 * frequency / AAC_SAMPLE_RATE;
  double coeff = 2.0 * cos(omega);
  double s0 = 0;
  double s1 = 0;
  double s2 = 0;
  for (unsigned i = 0; i < count; ++i) {
    s0 = samples[i * stride] + coeff * s1 - s2;
    s2 = s1;
    s1 = s0;
  }
  return s1 * s1 + s2 * s2 - coeff * s1 * s2;
}


static bool IsAdts(const uint8_t * frame, unsigned size)
{
  return size >= 2 && frame[0] == 0xff && (frame[1] & 0xf0) == 0xf0;
}


// Check the packet is exactly one RFC 6416 AudioMuxElement(0): LATM
// PayloadLengthInfo followed by a raw access unit (not ADTS).
static bool IsLatm(const uint8_t * data, unsigned size)
{
  unsigned headerLen = 0;
  unsigned frameLen = 0;
  uint8_t lengthByte;
  do {
    if (headerLen >= size)
      return false;
    lengthByte = data[headerLen++];
    frameLen += lengthByte;
  } while (lengthByte == 255);

  return headerLen + frameLen == size && frameLen >= 2 && !IsAdts(data + headerLen, frameLen);
}


// Check the packet is one or more complete FLV AAC audio tags, ending in a
// raw access unit (not ADTS). The first packet must start with the sequence
// header carrying the AudioSpecificConfig.
static bool IsFlv(const uint8_t * data, unsigned size, bool first)
{
  unsigned offset = 0;
  unsigned tags = 0;
  unsigned lastType = 0;
  while (offset < size) {
    if (size - offset < AAC_FLV_TAG_HEADER_SIZE + AAC_FLV_BODY_HEADER_SIZE + AAC_FLV_TAG_TRAILER_SIZE)
      return false;

    const uint8_t * tag = data + offset;
    unsigned bodyLen = (tag[1] << 16) | (tag[2] << 8) | tag[3];
    unsigned tagLen = AAC_FLV_TAG_HEADER_SIZE + bodyLen;
    if (tag[0] != AAC_FLV_TAG_TYPE_AUDIO || bodyLen < AAC_FLV_BODY_HEADER_SIZE ||
        tagLen + AAC_FLV_TAG_TRAILER_SIZE > size - offset)
      return false;

    const uint8_t * body = tag + AAC_FLV_TAG_HEADER_SIZE;
    const uint8_t * trailer = body + bodyLen;
    if (body[0] != AAC_FLV_SOUND_HEADER ||
        ((unsigned)trailer[0] << 24 | trailer[1] << 16 | trailer[2] << 8 | trailer[3]) != tagLen)
      return false;

    lastType = body[1];
    const uint8_t * payload = body + AAC_FLV_BODY_HEADER_SIZE;
    unsigned payloadLen = bodyLen - AAC_FLV_BODY_HEADER_SIZE;
    if (tags == 0 && first &&
        (lastType != AAC_FLV_SEQUENCE_HEADER || payloadLen < 2 || payload[0] != AAC_ASC_BYTE0 || payload[1] != AAC_ASC_BYTE1))
      return false;
    if (lastType == AAC_FLV_RAW && IsAdts(payload, payloadLen))
      return false;

    offset += tagLen + AAC_FLV_TAG_TRAILER_SIZE;
    ++tags;
  }

  return lastType == AAC_FLV_RAW;
}


class AACToneCheck : public PProcess
{
  PCLASSINFO(AACToneCheck, PProcess);

  public:
    AACToneCheck()
      : PProcess("OPAL", "AAC tone check", 1, 0, ReleaseCode, 1)
    {
    }

    virtual void Main() override;

  protected:
    bool CheckFormat(const PluginCodec_Definition * codecs, unsigned count, const char * format, bool flash);
};


PCREATE_PROCESS(AACToneCheck);


void AACToneCheck::Main()
{
  PluginCodec_LogFunctionInstance = LogToStderr;

  unsigned count = 0;
  const PluginCodec_Definition * codecs = OpalCodecPlugin_GetCodecs(&count, PLUGIN_CODEC_VERSION);

  bool ok = CheckFormat(codecs, count, OPAL_AAC48S, false);
  ok = CheckFormat(codecs, count, OPAL_AAC48S_Flash, true) && ok;
  SetTerminationValue(ok ? 0 : 1);
}


bool AACToneCheck::CheckFormat(const PluginCodec_Definition * codecs, unsigned count, const char * format, bool flash)
{
  const PluginCodec_Definition * encoderDefn = NULL;
  const PluginCodec_Definition * decoderDefn = NULL;
  for (unsigned i = 0; i < count; ++i) {
    if (strcmp(codecs[i].sourceFormat, OPAL_PCM16S_48KHZ) == 0 &&
        strcmp(codecs[i].destFormat, format) == 0)
      encoderDefn = &codecs[i];
    if (strcmp(codecs[i].sourceFormat, format) == 0 &&
        strcmp(codecs[i].destFormat, OPAL_PCM16S_48KHZ) == 0)
      decoderDefn = &codecs[i];
  }

  if (encoderDefn == NULL || decoderDefn == NULL) {
    cerr << format << " encoder or decoder was not registered\n";
    return false;
  }

  void * encoder = encoderDefn->createCodec(encoderDefn);
  void * decoder = decoderDefn->createCodec(decoderDefn);
  if (encoder == NULL || decoder == NULL) {
    cerr << "Failed to create the " << format << " codec\n";
    if (encoder != NULL)
      encoderDefn->destroyCodec(encoderDefn, encoder);
    if (decoder != NULL)
      decoderDefn->destroyCodec(decoderDefn, decoder);
    return false;
  }

  const unsigned frameSamples = AAC_FRAME_SAMPLES * AAC_CHANNELS;
  const unsigned frames = 8; // about 170 ms
  std::vector<int16_t> pcm(frameSamples);
  std::vector<uint8_t> encoded(AAC_MAX_FRAME_BYTES);
  std::vector<int16_t> decoded;
  unsigned packets = 0;
  bool failed = false;

  for (unsigned frame = 0; frame < frames && !failed; ++frame) {
    for (unsigned n = 0; n < AAC_FRAME_SAMPLES; ++n) {
      double t = (frame * AAC_FRAME_SAMPLES + n) / (double)AAC_SAMPLE_RATE;
      int16_t sample = (int16_t)(12000.0 * sin(2.0 * 3.14159265358979323846 * 440.0 * t));
      pcm[n * 2] = sample;
      pcm[n * 2 + 1] = sample;
    }

    unsigned fromLen = (unsigned)(pcm.size() * sizeof(int16_t));
    unsigned toLen = (unsigned)encoded.size();
    unsigned flags = 0;
    if (encoderDefn->codecFunction(encoderDefn, encoder, pcm.data(), &fromLen, encoded.data(), &toLen, &flags) == 0 ||
        fromLen != pcm.size() * sizeof(int16_t)) {
      cerr << format << " encoder rejected frame " << frame << "\n";
      failed = true;
      break;
    }
    if (toLen == 0)
      continue;

    if (flash ? !IsFlv(encoded.data(), toLen, packets == 0) : !IsLatm(encoded.data(), toLen)) {
      cerr << format << " encoder did not emit " << (flash ? "FLV tag" : "RFC 6416 LATM") << " framed AAC\n";
      failed = true;
      break;
    }

    // The decoder consumes one access unit (or FLV tag) per call
    ++packets;
    unsigned offset = 0;
    while (offset < toLen) {
      std::vector<int16_t> pcmOut(frameSamples * 2);
      unsigned decodedLen = (unsigned)(pcmOut.size() * sizeof(int16_t));
      unsigned packetLen = toLen - offset;
      flags = 0;
      if (decoderDefn->codecFunction(decoderDefn, decoder, encoded.data() + offset, &packetLen, pcmOut.data(), &decodedLen, &flags) == 0) {
        cerr << format << " decoder rejected packet " << packets << "\n";
        failed = true;
        break;
      }
      if (packetLen == 0 || packetLen > toLen - offset) {
        cerr << format << " decoder consumed " << packetLen << " of " << (toLen - offset) << " bytes\n";
        failed = true;
        break;
      }
      if ((decodedLen % sizeof(int16_t)) != 0) {
        cerr << format << " decoder returned a partial sample\n";
        failed = true;
        break;
      }
      offset += packetLen;
      decoded.insert(decoded.end(), pcmOut.begin(), pcmOut.begin() + decodedLen / sizeof(int16_t));
    }
  }

  encoderDefn->destroyCodec(encoderDefn, encoder);
  decoderDefn->destroyCodec(decoderDefn, decoder);

  if (!failed && packets == 0) {
    cerr << format << " encoder produced no AAC frames\n";
    failed = true;
  }

  const unsigned window = AAC_FRAME_SAMPLES * 2;
  double bestRatio = 0;
  double bestRms = 0;
  if (!failed) {
    if (decoded.size() < window * AAC_CHANNELS) {
      cerr << format << " decoder produced " << decoded.size() / AAC_CHANNELS << " samples, need at least " << window << "\n";
      failed = true;
    }
    else {
      unsigned starts[] = { 0, AAC_FRAME_SAMPLES, AAC_FRAME_SAMPLES * 2, AAC_FRAME_SAMPLES * 3 };
      for (unsigned s = 0; s < sizeof(starts) / sizeof(starts[0]); ++s) {
        unsigned offset = starts[s] * AAC_CHANNELS;
        if (offset + window * AAC_CHANNELS > decoded.size())
          continue;
        const int16_t * samples = decoded.data() + offset;
        double tone = Goertzel(samples, window, AAC_CHANNELS, 440.0);
        double other = Goertzel(samples, window, AAC_CHANNELS, 1000.0);
        double energy = 0;
        for (unsigned i = 0; i < window; ++i) {
          double value = samples[i * AAC_CHANNELS];
          energy += value * value;
        }
        double rms = sqrt(energy / window);
        double ratio = tone / (other + 1.0);
        if (ratio > bestRatio) {
          bestRatio = ratio;
          bestRms = rms;
        }
      }

      // AAC priming shifts the tone. Any window that is clearly a 440 Hz
      // sine, and loud enough not to be the priming silence, is a pass.
      if (bestRatio < 20.0 || bestRms < 2000.0) {
        cerr << format << " decoded audio is not the 440 Hz tone (ratio " << bestRatio << ", rms " << bestRms << ")\n";
        failed = true;
      }
    }
  }

  if (failed)
    return false;

  cout << format << " tone check passed: " << packets << (flash ? " FLV" : " LATM") << " packets, 440 Hz ratio " << bestRatio << "\n";
  return true;
}
