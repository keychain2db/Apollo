#include "../../src/platform/windows/remoteidd/DisplayBinding.h"
#ifdef NDEBUG
#error "RemoteIdd contract tests require assertions"
#endif
#include <cassert>
#include <iostream>
using namespace osms::ridd;

int main()
{
    const auto binding = ParseDisplayBinding("89abcdef01234567:00000000:fedcba9876543210:785634123412674589abcdef01234567");
    assert(binding && binding->TargetAdapter == 0x89abcdef01234567ULL && binding->TargetId == 0 &&
        binding->RenderAdapter == 0xfedcba9876543210ULL && binding->Container[0] == 0x78 && binding->Container[15] == 0x67);
    assert(!ParseDisplayBinding("0000000000000000:00000000:fedcba9876543210:785634123412674589abcdef01234567"));
    assert(!ParseDisplayBinding("89abcdef01234567:00000000:0000000000000000:785634123412674589abcdef01234567"));
    assert(!ParseDisplayBinding("89ABCDEF01234567:00000000:fedcba9876543210:785634123412674589abcdef01234567"));
    assert(!ParseDisplayBinding("89abcdef01234567:00000000:fedcba9876543210:785634123412674589abcdef01234567x"));
    assert(!ParseDisplayBinding("89abcdef01234567-00000000:fedcba9876543210:785634123412674589abcdef01234567"));
    assert(!ParseDisplayBinding("89abcdef01234567:0000000g:fedcba9876543210:785634123412674589abcdef01234567"));
    const DisplayPath selected{binding->TargetAdapter, 0, 77, 4, true, true};
    const DisplayPath other{binding->TargetAdapter, 1, 77, 5, true, true};
    const DisplayPath sameIdOtherAdapter{12, 0, 77, 6, true, true};
    assert(SelectUniqueDisplayPath({other, selected, sameIdOtherAdapter}, *binding) == 1);
    assert(!SelectUniqueDisplayPath({other, sameIdOtherAdapter}, *binding));
    assert(!SelectUniqueDisplayPath({selected, selected}, *binding));
    auto clone = other; clone.SourceId = selected.SourceId;
    assert(!SelectUniqueDisplayPath({selected, clone}, *binding));
    clone.Active = false;
    assert(SelectUniqueDisplayPath({selected, clone}, *binding) == 0);
    auto unavailable = selected; unavailable.Available = false;
    assert(!SelectUniqueDisplayPath({unavailable}, *binding));
    auto inactive = selected; inactive.Active = false;
    assert(!SelectUniqueDisplayPath({inactive}, *binding));
    auto missingSource = selected; missingSource.SourceAdapter = 0;
    assert(!SelectUniqueDisplayPath({missingSource}, *binding));
    assert(!ParseDisplayBinding("89abcdef01234567:00000000:fedcba9876543210"));
    assert(!ParseDisplayBinding("89abcdef01234567:00000000:fedcba9876543210:00000000000000000000000000000000"));
    assert(!ParseDisplayBinding("89abcdef01234567:00000000:fedcba9876543210:785634123412674589abcdef0123456g"));
    const SessionMonitor monitor{L"DISPLAY1", binding->Container};
    const SessionMonitor secondary{L"DISPLAY2", {1}};
    assert(SelectUniqueContainerSource({secondary, monitor}, binding->Container) == 1);
    assert(!SelectUniqueContainerSource({secondary}, binding->Container));
    assert(!SelectUniqueContainerSource({monitor, monitor}, binding->Container));
    auto duplicate = monitor; duplicate.Source = L"DISPLAY3";
    assert(!SelectUniqueContainerSource({monitor, duplicate}, binding->Container));
    auto cloned = secondary; cloned.Source = monitor.Source;
    assert(!SelectUniqueContainerSource({monitor, cloned}, binding->Container));
    auto unknown = secondary; unknown.Container = {};
    assert(!SelectUniqueContainerSource({monitor, unknown}, binding->Container));
    assert(!SelectUniqueContainerSource({monitor}, {}));
    const DisplayGeometry geom{-1920, 0, 0, 1080, -1920, 0, 4480, 1440};
    assert(MatchesDisplayGeometry(geom, 1920, 1080, 0, 0, 4480, 1440));
    auto moved = geom; moved.Left += 100; moved.Right += 100;
    assert(!MatchesDisplayGeometry(moved, 1920, 1080, 0, 0, 4480, 1440));
    moved = geom; moved.VirtualLeft -= 100;
    assert(!MatchesDisplayGeometry(moved, 1920, 1080, 0, 0, 4480, 1440));
    moved = geom; moved.VirtualWidth += 100;
    assert(!MatchesDisplayGeometry(moved, 1920, 1080, 0, 0, 4480, 1440));
    assert(!MatchesDisplayGeometry(geom, 1920, 1080, -1, 0, 4480, 1440));
    assert(!MatchesDisplayGeometry(geom, 1920, 1080, INT32_MAX, 0, INT32_MAX, 1440));
    std::cout << "Display binding contract passed\n";
}
