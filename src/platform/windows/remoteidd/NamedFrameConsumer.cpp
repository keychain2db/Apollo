#include "NamedFrameConsumer.h"
#include <dxgi1_2.h>
#include <aclapi.h>
#include <utility>

using namespace Microsoft::WRL;
namespace osms::ridd
{
    NamedFrameConsumer::NamedFrameConsumer(ComPtr<ID3D11Device> device, uint32_t session,
        std::string channelId, const wchar_t* ns)
        : m_session(session), m_id(std::move(channelId)), m_ns(ns ? ns : L"")
    { device.As(&m_device); }
    NamedFrameConsumer::~NamedFrameConsumer() { Close(); }

    // The production Global namespace is reserved for trusted service/driver
    // producers. Local is only used by the same-logon GPU laboratory tests.
    static bool TrustedChannelOwner(HANDLE handle)
    {
        PSID owner = nullptr;
        PSECURITY_DESCRIPTOR sd = nullptr;
        const DWORD result = GetSecurityInfo(handle, SE_KERNEL_OBJECT, OWNER_SECURITY_INFORMATION,
                                             &owner, nullptr, nullptr, nullptr, &sd);
        const bool trusted = result == ERROR_SUCCESS && owner && IsValidSid(owner) &&
            (IsWellKnownSid(owner, WinLocalSystemSid) || IsWellKnownSid(owner, WinLocalServiceSid));
        if (sd) LocalFree(sd);
        return trusted;
    }

    bool NamedFrameConsumer::Open()
    {
        if (m_slot) return true;
        if (!m_device || !m_session) return false;
        const auto slotName = ChannelObjectName(m_ns, m_id, false);
        const auto readyName = ChannelObjectName(m_ns, m_id, true);
        if (slotName.empty() || readyName.empty()) return false;
        m_map = OpenFileMappingW(FILE_MAP_READ | READ_CONTROL, FALSE, slotName.c_str());
        if (!m_map) return false;
        if (m_ns == L"Global\\" && !TrustedChannelOwner(m_map)) { Close(); return false; }
        m_slot = static_cast<const NamedFrameSlot*>(MapViewOfFile(m_map, FILE_MAP_READ, 0, 0, sizeof(NamedFrameSlot)));
        m_ready = OpenEventW(SYNCHRONIZE | READ_CONTROL, FALSE, readyName.c_str());
        if (!m_slot || !m_ready || (m_ns == L"Global\\" && !TrustedChannelOwner(m_ready)) || m_slot->Version != kNamedFrameVersion ||
            m_slot->SessionId != m_session || m_slot->MonitorIndex != kPrimaryCaptureConnector || m_slot->Reserved)
        { Close(); return false; }
        return true;
    }

    void NamedFrameConsumer::Close()
    {
        Release();
        m_mutex.Reset(); m_texture.Reset(); m_textureName.clear();
        m_lastAcquiredFrame = 0;
        if (m_slot) { UnmapViewOfFile(m_slot); m_slot = nullptr; }
        if (m_map) { CloseHandle(m_map); m_map = nullptr; }
        if (m_ready) { CloseHandle(m_ready); m_ready = nullptr; }
    }

    bool NamedFrameConsumer::Read(NamedFrameInfo& frame) const
    {
        return m_slot && m_slot->Version == kNamedFrameVersion && m_slot->SessionId == m_session &&
            m_slot->MonitorIndex == m_monitor && !m_slot->Reserved && ReadNamedFrame(m_slot, frame) &&
            ValidNamedFrame(frame, m_ns);
    }

    NamedFrameConsumer::Wait NamedFrameConsumer::WaitFrame(DWORD timeout)
    {
        if (!m_ready) return Wait::Error;
        // The auto-reset event is a wakeup hint, not the authority for frame
        // availability. The first frame can already be present at consumer open,
        // and a previous wait can consume the event before a busy mutex is acquired.
        NamedFrameInfo latest{};
        if (Read(latest) && IsNewNamedFrame(latest, m_lastAcquiredFrame)) return Wait::Frame;
        switch (WaitForSingleObject(m_ready, timeout))
        {
        case WAIT_OBJECT_0:
            if (!Read(latest)) return Wait::Error;
            return IsNewNamedFrame(latest, m_lastAcquiredFrame) ? Wait::Frame : Wait::Timeout;
        case WAIT_TIMEOUT:
            return Read(latest) && IsNewNamedFrame(latest, m_lastAcquiredFrame) ? Wait::Frame : Wait::Timeout;
        default: return Wait::Error;
        }
    }

    bool NamedFrameConsumer::OpenTexture(const NamedFrameInfo& frame)
    {
        const auto name = FrameTextureNameView(frame, m_ns);
        if (name.empty()) return false;
        if (m_texture && name == std::string_view(m_textureName)) return true;
        m_mutex.Reset(); m_texture.Reset(); m_textureName.clear();
        ComPtr<ID3D11Texture2D> tex;
        ComPtr<IDXGIKeyedMutex> mutex;
        if (FAILED(m_device->OpenSharedResourceByName(std::wstring(name.begin(), name.end()).c_str(), DXGI_SHARED_RESOURCE_READ, IID_PPV_ARGS(&tex))) ||
            FAILED(tex.As(&mutex))) return false;
        m_texture = tex; m_mutex = mutex; m_textureName.assign(name.data(), name.size());
        return true;
    }

    bool NamedFrameConsumer::Acquire(DWORD timeout, ID3D11Texture2D** texture, NamedFrameInfo* info, bool consume)
    {
        if (!texture || !info || m_held) return false;
        *texture = nullptr;
        NamedFrameInfo before{}, now{};
        if (!Read(before) || !IsNewNamedFrame(before, m_lastAcquiredFrame) || !OpenTexture(before)) return false;
        const HRESULT hr = m_mutex->AcquireSync(0, timeout);
        if (hr == static_cast<HRESULT>(WAIT_ABANDONED))
        { m_mutex.Reset(); m_texture.Reset(); m_textureName.clear(); return false; }
        if (hr != S_OK) return false;
        m_held = true;
        if (!Read(now) || !IsNewNamedFrame(now, m_lastAcquiredFrame) || !SameNamedTexture(before, now, m_ns)) { Release(); return false; }
        D3D11_TEXTURE2D_DESC desc{};
        m_texture->GetDesc(&desc);
        LARGE_INTEGER qpc{};
        if (!QueryPerformanceCounter(&qpc) || now.QpcPresent > static_cast<uint64_t>(qpc.QuadPart) ||
            desc.Width != now.Width || desc.Height != now.Height || desc.Format != now.DxgiFormat ||
            desc.MipLevels != 1 || desc.ArraySize != 1 || desc.SampleDesc.Count != 1)
        { Release(); return false; }
        *texture = m_texture.Get(); (*texture)->AddRef(); *info = now;
        if (consume) m_lastAcquiredFrame = now.FrameId;
        return true;
    }

    void NamedFrameConsumer::Release()
    {
        if (!m_held) return;
        m_held = false;
        if (FAILED(m_mutex->ReleaseSync(0)))
        { m_mutex.Reset(); m_texture.Reset(); m_textureName.clear(); }
    }
}
