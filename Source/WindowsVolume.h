#pragma once

// Volume de Windows (Core Audio). A inclure en dernier dans Main.cpp, apres <windows.h> : ses macros genent le reste du code.

#include "SystemVolume.h"
#if JUCE_WINDOWS
#include <mmdeviceapi.h>
#include <endpointvolume.h>
#include <wrl/client.h>

namespace pb
{
class WindowsVolume : public VolumeBackend
{
public:
    WindowsVolume() : ready (SUCCEEDED (::CoInitializeEx (nullptr, COINIT_MULTITHREADED)))
    {
        ::CoCreateInstance (__uuidof (MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS (devices.GetAddressOf()));
    }

    ~WindowsVolume() override
    {
        close();
        devices.Reset();
        if (ready)
            ::CoUninitialize();
    }

    bool open (const juce::String& name) override
    {
        close();
        if (devices == nullptr)
            return false;
        const auto device = name.isEmpty() ? defaultDevice() : find (name);
        if (device == nullptr
            || FAILED (device->Activate (__uuidof (IAudioEndpointVolume), CLSCTX_ALL, nullptr, reinterpret_cast<void**> (control.GetAddressOf()))))
        {
            close();
            return false;
        }
        device->Activate (__uuidof (IAudioMeterInformation), CLSCTX_ALL, nullptr, reinterpret_cast<void**> (meter.GetAddressOf()));
        openedId = idOf (device.Get());
        return true;
    }

    bool read (VolumeState& s) override
    {
        BOOL off = FALSE;
        if (control == nullptr || FAILED (control->GetMasterVolumeLevelScalar (&s.volume)) || FAILED (control->GetMute (&off)))
            return false;
        s.muted = off != FALSE;

        UINT channels = 0;
        float peaks[32] {};
        if (meter != nullptr && SUCCEEDED (meter->GetMeteringChannelCount (&channels)) && channels > 0 && channels <= 32
            && SUCCEEDED (meter->GetChannelsPeakValues (channels, peaks)))
            for (UINT c = 0; c < channels; ++c)                // au-dela de la stereo : canaux impairs a gauche, pairs a droite
            {
                s.level[c % 2] = juce::jmax (s.level[c % 2], peaks[c]);
                if (channels == 1)
                    s.level[1] = peaks[0];
            }
        return true;
    }

    void setVolume (float v) override { if (control != nullptr) control->SetMasterVolumeLevelScalar (juce::jlimit (0.0f, 1.0f, v), nullptr); }
    void setMuted (bool m) override   { if (control != nullptr) control->SetMute (m ? TRUE : FALSE, nullptr); }

    bool defaultChanged() override
    {
        const auto d = defaultDevice();
        return d != nullptr && idOf (d.Get()) != openedId;
    }

private:
    template <typename T> using Ptr = Microsoft::WRL::ComPtr<T>;

    void close() { control.Reset(); meter.Reset(); openedId = {}; }

    Ptr<IMMDevice> defaultDevice()
    {
        Ptr<IMMDevice> d;
        if (devices != nullptr)
            devices->GetDefaultAudioEndpoint (eRender, eMultimedia, d.GetAddressOf());
        return d;
    }

    Ptr<IMMDevice> find (const juce::String& name)
    {
        Ptr<IMMDeviceCollection> all;
        UINT n = 0;
        if (FAILED (devices->EnumAudioEndpoints (eRender, DEVICE_STATE_ACTIVE, all.GetAddressOf())) || FAILED (all->GetCount (&n)))
            return {};
        // meme ordre et memes numeros que la liste des appareils de JUCE : celui par defaut d'abord, puis " (2)" pour un nom en double
        const auto main = defaultDevice();
        const auto mainId = main != nullptr ? idOf (main.Get()) : juce::String();
        juce::StringArray names;
        std::vector<Ptr<IMMDevice>> found;
        for (UINT i = 0; i < n; ++i)
        {
            Ptr<IMMDevice> d;
            if (FAILED (all->Item (i, d.GetAddressOf())))
                continue;
            const int at = idOf (d.Get()) == mainId ? 0 : (int) found.size();
            names.insert (at, nameOf (d.Get()));
            found.insert (found.begin() + at, d);
        }
        names.appendNumbersToDuplicates (false, false);
        const int at = names.indexOf (name);
        return at >= 0 ? found[(size_t) at] : Ptr<IMMDevice>();
    }

    static juce::String idOf (IMMDevice* d)
    {
        LPWSTR text = nullptr;
        juce::String s;
        if (SUCCEEDED (d->GetId (&text)) && text != nullptr)
        {
            s = juce::String (text);
            ::CoTaskMemFree (text);
        }
        return s;
    }

    static juce::String nameOf (IMMDevice* d)
    {
        static const PROPERTYKEY friendlyName { { 0xa45c254e, 0xdf1c, 0x4efd, { 0x80, 0x20, 0x67, 0xd1, 0x46, 0xa8, 0x50, 0xe0 } }, 14 };
        Ptr<IPropertyStore> store;
        juce::String s;
        if (FAILED (d->OpenPropertyStore (STGM_READ, store.GetAddressOf())))
            return s;
        PROPVARIANT v;
        ::PropVariantInit (&v);
        if (SUCCEEDED (store->GetValue (friendlyName, &v)) && v.vt == VT_LPWSTR && v.pwszVal != nullptr)
            s = juce::String (v.pwszVal);
        ::PropVariantClear (&v);
        return s;
    }

    const bool ready;
    Ptr<IMMDeviceEnumerator> devices;
    Ptr<IAudioEndpointVolume> control;
    Ptr<IAudioMeterInformation> meter;
    juce::String openedId;
};
} // namespace pb
#endif
