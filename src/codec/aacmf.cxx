/*
 * aacmf.cxx
 *
 * AAC Media Format descriptions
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

#include <ptlib.h>

#include "aacmf_inc.cxx"

#include <opal/mediafmt.h>
#include <codec/opalplugin.h>


class OpalAACFormatInternal : public OpalAudioFormatInternal
{
  protected:
    bool m_flash;

  public:
    OpalAACFormatInternal(const char * formatName, const char * encodingName, bool flash)
      : OpalAudioFormatInternal(formatName,
                                RTP_DataFrame::DynamicBase,
                                encodingName,
                                AAC_MAX_FRAME_BYTES,
                                AAC_OPAL_SAMPLES,
                                1, 1, 1,
                                AAC_SAMPLE_RATE, 0, AAC_CHANNELS)
      , m_flash(flash)
    {
      // Bit rate calculated from AAC_MAX_FRAME_BYTES is a worst case, not the encoder rate
      SetOptionInteger(OpalMediaFormat::MaxBitRateOption(), AAC_BIT_RATE);
      SetOptionInteger(OpalMediaFormat::TargetBitRateOption(), AAC_BIT_RATE);

#if OPAL_SDP
      if (!flash) {
        OpalMediaOption * option;

        // Same option types as the plugin manager creates from the plugin
        option = new OpalMediaOptionUnsigned(AAC_ProfileLevel_OptionName, true, OpalMediaOption::NoMerge, AAC_PROFILE_LEVEL_ID, 0, 255);
        option->SetFMTP(AAC_ProfileLevel_FMTPName, AAC_ProfileLevel_FMTPDefault);
        AddOption(option);

        option = new OpalMediaOptionUnsigned(AAC_ObjectType_OptionName, true, OpalMediaOption::EqualMerge, AAC_OBJECT_TYPE, 0, 255);
        option->SetFMTP(AAC_ObjectType_FMTPName, NULL);
        AddOption(option);

        option = new OpalMediaOptionBoolean(AAC_ConfigPresent_OptionName, true, OpalMediaOption::EqualMerge, false);
        option->SetFMTP(AAC_ConfigPresent_FMTPName, AAC_ConfigPresent_FMTPDefault);
        AddOption(option);

        option = new OpalMediaOptionString(AAC_StreamMuxConfig_OptionName, true, AAC_STREAM_MUX_CONFIG);
        option->SetMerge(OpalMediaOption::EqualMerge);
        option->SetFMTP(AAC_StreamMuxConfig_FMTPName, NULL);
        AddOption(option);
      }
#endif
    }


    virtual PObject * Clone() const override
    {
      return new OpalAACFormatInternal(*this);
    }


    virtual bool IsValidForProtocol(const PString & protocol) const override
    {
      // There is no H.245 capability for either format
      if (protocol *= PLUGINCODEC_OPTION_PROTOCOL_H323)
        return false;

      // FLV tags are not an RTP payload, so only other users, e.g. an RTMP endpoint
      if (m_flash && (protocol *= PLUGINCODEC_OPTION_PROTOCOL_SIP))
        return false;

      return OpalAudioFormatInternal::IsValidForProtocol(protocol);
    }


    virtual bool ToNormalisedOptions() override
    {
#if OPAL_SDP
      // The config is hex, compare case insensitively by normalising to lower case
      if (!m_flash) {
        PString config = GetOptionString(AAC_StreamMuxConfig_OptionName, PString::Empty());
        PString lower = config.ToLower();
        if (lower != config)
          SetOptionString(AAC_StreamMuxConfig_OptionName, lower);
      }
#endif
      return OpalAudioFormatInternal::ToNormalisedOptions();
    }
};


const OpalAudioFormat & GetOpalAAC48S()
{
  static OpalMediaFormatStatic<OpalAudioFormat> format(new OpalAACFormatInternal(OPAL_AAC48S, AAC_RTP_ENCODING_NAME, false));
  return format;
}


const OpalAudioFormat & GetOpalAAC48S_Flash()
{
  static OpalMediaFormatStatic<OpalAudioFormat> format(new OpalAACFormatInternal(OPAL_AAC48S_Flash, AAC_FLV_ENCODING_NAME, true));
  return format;
}


// End of File ///////////////////////////////////////////////////////////////
