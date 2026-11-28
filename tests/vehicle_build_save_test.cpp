#include "../enations_latest/src/vehicle_build_save.h"
#include "../enations_latest/src/version.h"

using namespace VehicleBuildSave;

static_assert(DecodeOrder(NoOrder, VER_RELEASE) == NoOrder, "idle factory");
static_assert(DecodeOrder(0, VER_RELEASE) == 0, "queued crane");
static_assert(DecodeOrder(0, 9) == NoOrder, "legacy zero remains idle");
static_assert(DecodeOrder(17, 7) == 17, "legacy nonzero vehicle order");
static_assert(DecodeOrder(17, VER_RELEASE) == 17, "current nonzero vehicle order");

int main() {}
