#include "../../src/platform/windows/remoteidd/DisplayBinding.h"
#include <cassert>
#include <iostream>
using namespace osms::ridd;

int main()
{
    const auto binding = ParseDisplayBinding("89abcdef01234567:00000000:fedcba9876543210");
    assert(binding && binding->TargetAdapter == 0x89abcdef01234567ULL && binding->TargetId == 0 &&
        binding->RenderAdapter == 0xfedcba9876543210ULL);
    assert(!ParseDisplayBinding("0000000000000000:00000000:fedcba9876543210"));
    assert(!ParseDisplayBinding("89abcdef01234567:00000000:0000000000000000"));
    assert(!ParseDisplayBinding("89ABCDEF01234567:00000000:fedcba9876543210"));
    assert(!ParseDisplayBinding("89abcdef01234567:00000000:fedcba9876543210x"));
    assert(!ParseDisplayBinding("89abcdef01234567-00000000:fedcba9876543210"));
    assert(!ParseDisplayBinding("89abcdef01234567:0000000g:fedcba9876543210"));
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
    std::cout << "Display binding contract passed\n";
}
