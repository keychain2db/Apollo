// Version 3 capture transport: no process IDs or process-local handles cross the boundary.
// Channel IDs are provisioned by a trusted producer, not discovered by session number.
#pragma once
#include <cstdint>
#include <string>
#include <string_view>
#include "NamedTextureName.h"

namespace osms::ridd
{
    constexpr uint32_t kNamedFrameVersion = 3;
    constexpr uint32_t kPrimaryCaptureConnector = 0;
    constexpr size_t kResourceNameCapacity = 64;

    inline bool ValidChannelId(std::string_view id) noexcept
    {
        if (id.size() != 32) return false;
        bool nonzero = false;
        for (char c : id)
        {
            if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return false;
            nonzero |= c != '0';
        }
        return nonzero;
    }

    inline std::wstring ChannelObjectName(std::wstring_view ns, std::string_view id, bool ready)
    {
        if ((ns != L"Global\\" && ns != L"Local\\") || !ValidChannelId(id)) return {};
        std::wstring name(ns);
        name += L"OsmsRiddChannel-";
        name.append(id.begin(), id.end());
        name += ready ? L"-Ready" : L"-Slot";
        return name;
    }

    struct NamedFrameInfo
    {
        uint64_t FrameId = 0;
        uint64_t QpcPresent = 0;
        uint32_t Width = 0, Height = 0;
        uint32_t RefreshNumer = 0, RefreshDenom = 0;
        uint32_t DxgiFormat = 0;
        uint32_t Reserved = 0;
        char TextureName[kResourceNameCapacity] = {};
    };
    static_assert(sizeof(NamedFrameInfo) == 104, "Named frame ABI changed");

    inline std::wstring FrameTextureName(const NamedFrameInfo& frame, std::wstring_view ns)
    {
        std::wstring name;
        for (char c : frame.TextureName)
        {
            if (!c) return IsTextureName(name, ns) ? name : std::wstring{};
            if (static_cast<unsigned char>(c) > 127) return {};
            name += static_cast<wchar_t>(c);
        }
        return {}; // no terminator within the wire field
    }

    inline bool ValidNamedFrame(const NamedFrameInfo& frame, std::wstring_view ns)
    {
        // The initial Apollo adapter supports SDR BGRA8 only (DXGI format 87).
        return frame.FrameId && frame.QpcPresent && frame.Width && frame.Height &&
            frame.Width <= 16384 && frame.Height <= 16384 && frame.DxgiFormat == 87 &&
            !frame.Reserved && frame.RefreshNumer && frame.RefreshDenom &&
            frame.RefreshNumer >= frame.RefreshDenom &&
            uint64_t(frame.RefreshNumer) <= uint64_t(frame.RefreshDenom) * 1000 &&
            !FrameTextureName(frame, ns).empty();
    }

    inline bool SameNamedTexture(const NamedFrameInfo& a, const NamedFrameInfo& b,
                                 std::wstring_view ns)
    {
        const auto name = FrameTextureName(a, ns);
        return !name.empty() && name == FrameTextureName(b, ns);
    }
}
