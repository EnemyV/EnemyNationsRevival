#pragma once

namespace VehicleBuildSave
{
    constexpr int NoOrder = -1;

    // Through release 9, type zero encoded both an idle factory and a crane.
    constexpr int DecodeOrder(int storedType, unsigned release)
    {
        return storedType == 0 && release < 10 ? NoOrder : storedType;
    }
}
