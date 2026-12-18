#include <ntddk.h>

#include "framebuffer.h"

void *
DmAllocateFrameBuffer(unsigned long Size, unsigned __int64 *PhysicalAddress)
{
    PHYSICAL_ADDRESS LowestAddress;
    PHYSICAL_ADDRESS HighestAddress;
    PHYSICAL_ADDRESS BoundaryAddress;
    void *Buffer;

    LowestAddress.QuadPart = 0;
    HighestAddress.QuadPart = MAXLONGLONG;
    BoundaryAddress.QuadPart = 0;

    Buffer = MmAllocateContiguousMemorySpecifyCache(
        Size, LowestAddress, HighestAddress, BoundaryAddress, MmWriteCombined);
    if (Buffer != NULL) {
        *PhysicalAddress = MmGetPhysicalAddress(Buffer).QuadPart;
    }

    return Buffer;
}
