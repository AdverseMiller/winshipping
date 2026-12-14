#include "math/Finite.hpp"

#include <cassert>
#include <cstdint>
#include <cstring>
#include <iostream>

int main() {
    volatile std::uint32_t floatBits = UINT32_C(0x7fc00001);
    volatile std::uint64_t doubleBits = UINT64_C(0x7ff8000000000001);
    std::uint32_t floatRaw = floatBits;
    std::uint64_t doubleRaw = doubleBits;
    float floatNan;
    double doubleNan;
    std::memcpy(&floatNan, &floatRaw, sizeof(floatNan));
    std::memcpy(&doubleNan, &doubleRaw, sizeof(doubleNan));
    assert(!Winshipping::Math::isFinite(floatNan));
    assert(!Winshipping::Math::isFinite(doubleNan));
    floatRaw = UINT32_C(0x7f800000);
    doubleRaw = UINT64_C(0xfff0000000000000);
    std::memcpy(&floatNan, &floatRaw, sizeof(floatNan));
    std::memcpy(&doubleNan, &doubleRaw, sizeof(doubleNan));
    assert(!Winshipping::Math::isFinite(floatNan));
    assert(!Winshipping::Math::isFinite(doubleNan));
    assert(Winshipping::Math::isFinite(0.0F));
    assert(Winshipping::Math::isFinite(-0.0));
    assert(Winshipping::Math::isFinite(1.0e100));
    std::cout << "finite checks passed under fast math\n";
}
