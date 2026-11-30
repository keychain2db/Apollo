// Launch-scoped display and render identity. Kept independent of Windows for testing.
#pragma once
#include <cstdint>
#include <cstddef>
#include <optional>
#include <string_view>
#include <vector>
#include <array>
#include <string>

namespace osms::ridd
{
    using MonitorContainer = std::array<uint8_t, 16>;

    inline bool ValidContainer(const MonitorContainer& id) noexcept
    {
        for (auto byte : id) if (byte) return true;
        return false;
    }

    struct DisplayBinding
    {
        uint64_t TargetAdapter = 0;
        uint32_t TargetId = 0;
        uint64_t RenderAdapter = 0;
        MonitorContainer Container{};
    };

    inline std::optional<DisplayBinding> ParseDisplayBinding(std::string_view text) noexcept
    {
        if (text.size() != 75 || text[16] != ':' || text[25] != ':' || text[42] != ':') return {};
        auto parse = [](std::string_view value, uint64_t& result) {
            result = 0;
            for (char c : value)
            {
                if (c >= '0' && c <= '9') result = (result << 4) | uint64_t(c - '0');
                else if (c >= 'a' && c <= 'f') result = (result << 4) | uint64_t(c - 'a' + 10);
                else return false;
            }
            return true;
        };
        DisplayBinding binding;
        uint64_t target = 0;
        if (!parse(text.substr(0, 16), binding.TargetAdapter) || !binding.TargetAdapter ||
            !parse(text.substr(17, 8), target) ||
            !parse(text.substr(26, 16), binding.RenderAdapter) || !binding.RenderAdapter) return {};
        binding.TargetId = static_cast<uint32_t>(target);
        for (size_t i = 0; i < binding.Container.size(); ++i)
        {
            uint64_t byte = 0;
            if (!parse(text.substr(43 + i * 2, 2), byte)) return {};
            binding.Container[i] = static_cast<uint8_t>(byte);
        }
        if (!ValidContainer(binding.Container)) return {};
        return binding;
    }

    // Geometry used for the capture image and absolute input mapping. Use
    // widened arithmetic so malformed coordinates cannot overflow comparisons.
    struct DisplayGeometry
    {
        int32_t Left, Top, Right, Bottom;
        int32_t VirtualLeft, VirtualTop, VirtualWidth, VirtualHeight;
    };

    inline bool MatchesDisplayGeometry(const DisplayGeometry& current, int32_t width, int32_t height,
                                       int32_t offsetX, int32_t offsetY, int32_t envWidth, int32_t envHeight) noexcept
    {
        return width > 0 && height > 0 && envWidth > 0 && envHeight > 0 &&
            offsetX >= 0 && offsetY >= 0 && int64_t(offsetX) + width <= envWidth && int64_t(offsetY) + height <= envHeight &&
            int64_t(current.Right) - current.Left == width && int64_t(current.Bottom) - current.Top == height &&
            int64_t(current.Left) - current.VirtualLeft == offsetX && int64_t(current.Top) - current.VirtualTop == offsetY &&
            current.VirtualWidth == envWidth && current.VirtualHeight == envHeight;
    }

    struct DisplayPath
    {
        uint64_t TargetAdapter = 0;
        uint32_t TargetId = 0;
        uint64_t SourceAdapter = 0;
        uint32_t SourceId = 0;
        bool Active = false;
        bool Available = false;
    };

    // An extended desktop requires one active target per source, not a clone.
    // Return the selected path's index, never a similar name or connector number.
    inline std::optional<size_t> SelectUniqueDisplayPath(const std::vector<DisplayPath>& paths,
                                                         const DisplayBinding& binding) noexcept
    {
        if (!binding.TargetAdapter || !binding.RenderAdapter) return {};
        std::optional<size_t> match;
        for (size_t i = 0; i < paths.size(); ++i)
        {
            const auto& p = paths[i];
            if (!p.Active || p.TargetAdapter != binding.TargetAdapter || p.TargetId != binding.TargetId) continue;
            if (match || !p.Available || !p.SourceAdapter) return {};
            match = i;
        }
        if (!match) return {};
        const auto& selected = paths[*match];
        for (size_t i = 0; i < paths.size(); ++i)
            if (i != *match && paths[i].Active && paths[i].SourceAdapter == selected.SourceAdapter &&
                paths[i].SourceId == selected.SourceId) return {};
        return match;
    }

    struct SessionMonitor
    {
        std::wstring Source;
        MonitorContainer Container{};
    };

    // These records must come from active, attached monitor interfaces in the
    // consumer's own session. No name similarity, geometry, or ordinal guess.
    inline std::optional<size_t> SelectUniqueContainerSource(const std::vector<SessionMonitor>& monitors,
                                                              const MonitorContainer& expected) noexcept
    {
        if (!ValidContainer(expected)) return {};
        std::optional<size_t> match;
        for (size_t i = 0; i < monitors.size(); ++i)
        {
            if (monitors[i].Source.empty() || !ValidContainer(monitors[i].Container)) return {};
            if (monitors[i].Container != expected) continue;
            if (match) return {};
            match = i;
        }
        if (!match) return {};
        for (size_t i = 0; i < monitors.size(); ++i)
            if (i != *match && monitors[i].Source == monitors[*match].Source) return {};
        return match;
    }

}
