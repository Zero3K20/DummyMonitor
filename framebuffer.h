#ifndef DUMMYMONITOR_FRAMEBUFFER_H
#define DUMMYMONITOR_FRAMEBUFFER_H

void *DmAllocateFrameBuffer(unsigned long Size, unsigned __int64 *PhysicalAddress);
void DmFreeFrameBuffer(void *Buffer);
void *DmCreateFrameBufferMdl(void *Buffer, unsigned long Size);
void *DmMapFrameBuffer(void *Mdl, void *RequestedAddress);
void DmUnmapFrameBuffer(void *Mdl, void *MappedAddress);

#endif
