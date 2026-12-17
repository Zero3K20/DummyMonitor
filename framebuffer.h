#ifndef DUMMYMONITOR_FRAMEBUFFER_H
#define DUMMYMONITOR_FRAMEBUFFER_H

void *DmAllocateFrameBuffer(unsigned long Size, unsigned __int64 *PhysicalAddress);
void DmLog(const char *Message, unsigned long Value);

#endif
