// Resolve the admitted OS display target in the consumer's own Windows session.
// CCD may be unavailable in RDP sessions; denial must never select another display.
#pragma once
#include <windows.h>
#include <setupapi.h>
#include <devpropdef.h>
#include <cstring>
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

    inline std::optional<MonitorContainer> ReadMonitorContainer(const std::wstring& path);

    inline std::optional<std::wstring> ResolveCcdSource(const DisplayBinding& binding, bool& denied)
    {
        denied = false;
        constexpr UINT32 flags = QDC_ONLY_ACTIVE_PATHS | QDC_VIRTUAL_MODE_AWARE;
        for (int attempt = 0; attempt < 3; ++attempt)
        {
            UINT32 pathCount = 0, modeCount = 0;
            const LONG sizes = GetDisplayConfigBufferSizes(flags, &pathCount, &modeCount);
            if (sizes == ERROR_ACCESS_DENIED) { denied = true; return {}; }
            if (sizes != ERROR_SUCCESS || !pathCount || pathCount > 256 || modeCount > 1024) return {};
            std::vector<DISPLAYCONFIG_PATH_INFO> paths(pathCount);
            std::vector<DISPLAYCONFIG_MODE_INFO> modes(modeCount);
            const LONG result = QueryDisplayConfig(flags, &pathCount, paths.data(), &modeCount, modes.data(), nullptr);
            if (result == ERROR_INSUFFICIENT_BUFFER) continue;
            if (result == ERROR_ACCESS_DENIED) { denied = true; return {}; }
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
            // Target IDs can be reused after monitor departure. Confirm the
            // per-arrival container on the CCD path too, not just on denial.
            DISPLAYCONFIG_TARGET_DEVICE_NAME target{};
            target.header.type = DISPLAYCONFIG_DEVICE_INFO_GET_TARGET_NAME;
            target.header.size = sizeof(target);
            target.header.adapterId = paths[*index].targetInfo.adapterId;
            target.header.id = paths[*index].targetInfo.id;
            const LONG targetResult = DisplayConfigGetDeviceInfo(&target.header);
            if (targetResult == ERROR_ACCESS_DENIED) { denied = true; return {}; }
            if (targetResult != ERROR_SUCCESS) return {};
            const auto pathEnd = std::find(std::begin(target.monitorDevicePath), std::end(target.monitorDevicePath), L'\0');
            if (pathEnd == std::begin(target.monitorDevicePath) || pathEnd == std::end(target.monitorDevicePath)) return {};
            const auto container = ReadMonitorContainer(std::wstring(std::begin(target.monitorDevicePath), pathEnd));
            if (!container || *container != binding.Container) return {};
            DISPLAYCONFIG_SOURCE_DEVICE_NAME source{};
            source.header.type = DISPLAYCONFIG_DEVICE_INFO_GET_SOURCE_NAME;
            source.header.size = sizeof(source);
            source.header.adapterId = paths[*index].sourceInfo.adapterId;
            source.header.id = paths[*index].sourceInfo.id;
            const LONG nameResult = DisplayConfigGetDeviceInfo(&source.header);
            if (nameResult == ERROR_ACCESS_DENIED) { denied = true; return {}; }
            if (nameResult != ERROR_SUCCESS) return {};
            const auto end = std::find(std::begin(source.viewGdiDeviceName), std::end(source.viewGdiDeviceName), L'\0');
            if (end == std::begin(source.viewGdiDeviceName) || end == std::end(source.viewGdiDeviceName)) return {};
            return std::wstring(std::begin(source.viewGdiDeviceName), end);
        }
        return {};
    }

    template<size_t N>
    inline std::optional<std::wstring> BoundedDeviceName(const wchar_t (&name)[N])
    {
        const auto end = std::find(std::begin(name), std::end(name), L'\0');
        if (end == std::begin(name) || end == std::end(name)) return {};
        return std::wstring(std::begin(name), end);
    }

    // Query only the per-monitor interface returned by session-local GDI, never
    // enumerate the physical console's displays or guess from a friendly name.
    inline std::optional<MonitorContainer> ReadMonitorContainer(const std::wstring& path)
    {
        struct DeviceSet
        {
            HDEVINFO Value = SetupDiCreateDeviceInfoList(nullptr, nullptr);
            ~DeviceSet() { if (Value != INVALID_HANDLE_VALUE) SetupDiDestroyDeviceInfoList(Value); }
        } devices;
        if (devices.Value == INVALID_HANDLE_VALUE) return {};
        SP_DEVICE_INTERFACE_DATA iface{}; iface.cbSize = sizeof(iface);
        if (!SetupDiOpenDeviceInterfaceW(devices.Value, path.c_str(), 0, &iface) || !(iface.Flags & SPINT_ACTIVE)) return {};
        constexpr GUID monitorInterface{0xe6f07b5f, 0xee97, 0x4a90, {0xb0, 0x76, 0x33, 0xf5, 0x7b, 0xf4, 0xea, 0xa7}};
        if (std::memcmp(&iface.InterfaceClassGuid, &monitorInterface, sizeof(GUID))) return {};
        DWORD bytes = 0;
        if (SetupDiGetDeviceInterfaceDetailW(devices.Value, &iface, nullptr, 0, &bytes, nullptr) ||
            GetLastError() != ERROR_INSUFFICIENT_BUFFER || bytes < sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_W) || bytes > 65536) return {};
        std::vector<BYTE> buffer(bytes);
        auto detail = reinterpret_cast<SP_DEVICE_INTERFACE_DETAIL_DATA_W*>(buffer.data());
        detail->cbSize = sizeof(*detail);
        SP_DEVINFO_DATA dev{}; dev.cbSize = sizeof(dev);
        if (!SetupDiGetDeviceInterfaceDetailW(devices.Value, &iface, detail, bytes, nullptr, &dev)) return {};
        // DEVPKEY_Device_ContainerId (SDK devpkey.h); local constant avoids a
        // second translation-unit definition via INITGUID.
        constexpr DEVPROPKEY containerKey{{0x8c7ed206, 0x3f8a, 0x4827, {0xb3, 0xab, 0xae, 0x9e, 0x1f, 0xae, 0xfc, 0x6c}}, 2};
        MonitorContainer container{};
        DEVPROPTYPE type = 0; DWORD returned = 0;
        if (!SetupDiGetDevicePropertyW(devices.Value, &dev, &containerKey, &type, container.data(),
            static_cast<DWORD>(container.size()), &returned, 0) || type != DEVPROP_TYPE_GUID || returned != container.size() || !ValidContainer(container)) return {};
        return container;
    }

    inline std::optional<std::wstring> ResolveContainerSource(const MonitorContainer& expected)
    {
        std::vector<SessionMonitor> monitors;
        // Bound enumeration; an incomplete active topology is not a unique match.
        for (DWORD a = 0; a <= 256; ++a)
        {
            DISPLAY_DEVICEW source{}; source.cb = sizeof(source);
            if (!EnumDisplayDevicesW(nullptr, a, &source, 0))
            {
                const auto match = SelectUniqueContainerSource(monitors, expected);
                return match ? std::optional<std::wstring>(monitors[*match].Source) : std::nullopt;
            }
            if (a == 256) return {};
            if (!(source.StateFlags & DISPLAY_DEVICE_ATTACHED_TO_DESKTOP)) continue;
            const auto sourceName = BoundedDeviceName(source.DeviceName);
            if (!sourceName || (source.StateFlags & DISPLAY_DEVICE_MIRRORING_DRIVER)) return {};
            bool anyActive = false;
            for (DWORD m = 0; m <= 256; ++m)
            {
                DISPLAY_DEVICEW monitor{}; monitor.cb = sizeof(monitor);
                if (!EnumDisplayDevicesW(sourceName->c_str(), m, &monitor, EDD_GET_DEVICE_INTERFACE_NAME)) break;
                if (m == 256) return {};
                if (!(monitor.StateFlags & DISPLAY_DEVICE_ACTIVE)) continue;
                anyActive = true;
                const auto path = BoundedDeviceName(monitor.DeviceID);
                if (!path) return {};
                const auto id = ReadMonitorContainer(*path);
                if (!id || monitors.size() >= 256) return {};
                monitors.push_back({*sourceName, *id});
            }
            if (!anyActive) return {};
        }
        return {};
    }

    inline std::optional<std::wstring> ResolveDisplaySource(const DisplayBinding& binding)
    {
        bool denied = false;
        auto source = ResolveCcdSource(binding, denied);
        // Only documented access denial permits an alternative. A successful
        // CCD query with a missing/ambiguous/cloned target must remain a failure.
        return denied ? ResolveContainerSource(binding.Container) : source;
    }

}
