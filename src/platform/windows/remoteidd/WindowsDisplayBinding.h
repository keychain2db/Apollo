// Resolve the admitted OS display target in the consumer's own Windows session.
// CCD may be unavailable in RDP sessions; denial must never select another display.
#pragma once
#include <windows.h>
#include <algorithm>
#include <iterator>
#include <string>
#include "DisplayBinding.h"

namespace osms::ridd
{
    inline uint64_t LuidBits(LUID luid) noexcept
    {
        return (uint64_t(static_cast<uint32_t>(luid.HighPart)) << 32) | luid.LowPart;
    }

    inline std::optional<std::wstring> ResolveDisplaySource(const DisplayBinding& binding)
    {
        constexpr UINT32 flags = QDC_ONLY_ACTIVE_PATHS | QDC_VIRTUAL_MODE_AWARE;
        for (int attempt = 0; attempt < 3; ++attempt)
        {
            UINT32 pathCount = 0, modeCount = 0;
            if (GetDisplayConfigBufferSizes(flags, &pathCount, &modeCount) != ERROR_SUCCESS ||
                !pathCount || pathCount > 256 || modeCount > 1024) return {};
            std::vector<DISPLAYCONFIG_PATH_INFO> paths(pathCount);
            std::vector<DISPLAYCONFIG_MODE_INFO> modes(modeCount);
            const LONG result = QueryDisplayConfig(flags, &pathCount, paths.data(), &modeCount, modes.data(), nullptr);
            if (result == ERROR_INSUFFICIENT_BUFFER) continue;
            if (result != ERROR_SUCCESS || pathCount > paths.size() || modeCount > modes.size()) return {};
            std::vector<DisplayPath> identities;
            identities.reserve(pathCount);
            for (UINT32 i = 0; i < pathCount; ++i)
            {
                const auto& p = paths[i];
                identities.push_back({LuidBits(p.targetInfo.adapterId), p.targetInfo.id,
                    LuidBits(p.sourceInfo.adapterId), p.sourceInfo.id,
                    (p.flags & DISPLAYCONFIG_PATH_ACTIVE) != 0, p.targetInfo.targetAvailable != FALSE});
            }
            const auto index = SelectUniqueDisplayPath(identities, binding);
            if (!index) return {};
            DISPLAYCONFIG_SOURCE_DEVICE_NAME source{};
            source.header.type = DISPLAYCONFIG_DEVICE_INFO_GET_SOURCE_NAME;
            source.header.size = sizeof(source);
            source.header.adapterId = paths[*index].sourceInfo.adapterId;
            source.header.id = paths[*index].sourceInfo.id;
            if (DisplayConfigGetDeviceInfo(&source.header) != ERROR_SUCCESS) return {};
            const auto end = std::find(std::begin(source.viewGdiDeviceName), std::end(source.viewGdiDeviceName), L'\0');
            if (end == std::begin(source.viewGdiDeviceName) || end == std::end(source.viewGdiDeviceName)) return {};
            return std::wstring(std::begin(source.viewGdiDeviceName), end);
        }
        return {};
    }
}
