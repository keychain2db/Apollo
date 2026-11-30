// Launch-scoped display and render identity. Kept independent of Windows for testing.
#pragma once
#include <cstdint>
#include <cstddef>
#include <optional>
#include <string_view>
#include <vector>

namespace osms::ridd
{
    struct DisplayBinding
    {
        uint64_t TargetAdapter = 0;
        uint32_t TargetId = 0;
        uint64_t RenderAdapter = 0;
    };

    inline std::optional<DisplayBinding> ParseDisplayBinding(std::string_view text) noexcept
    {
        if (text.size() != 42 || text[16] != ':' || text[25] != ':') return {};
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
            !parse(text.substr(26), binding.RenderAdapter) || !binding.RenderAdapter) return {};
        binding.TargetId = static_cast<uint32_t>(target);
        return binding;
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
}
