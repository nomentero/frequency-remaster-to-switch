#include "ezmpeg/disp.h"

#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>

#include <eekernel.h>
#include <eeregs.h>
#include <ezmpeg.h>
#include <libdma.h>
#include <libgifpk.h>
#include <libgraph.h>
#include <malloc.h>

#include "app/cutscene.h"
#include "ezmpeg/videodec.h"
#include "ezmpeg/vobuf.h"

enum {
    kPacketAlign = 0x10,
    kPacketBufferSize = 0x60,
    kPhysicalAddressMask = 0x0fffffff,
    kUncachedSegment = UNCACHED_SEG_BASE,
    kHalfOffset = 0x800,
    kImageBlockSize = 0x400,
    kImageQuadwords = 0x40,
    kReserveWords = 4,
    kFirstFieldOffset = 0x40,
#ifdef VIDEO_STANDARD_PAL
    kSecondFieldOffset = 0x26740,
#else
    kSecondFieldOffset = 0x20240,
#endif
    kTagDecoded = 2,
    kTagFirstFieldShown = 1,
    kTagEmpty = 0,
};

// One 16-byte packet header, copied verbatim into display packets.
typedef struct {
    unsigned long long mLow;
    unsigned long long mHigh;
} PacketHeader;

// The two GIF tag templates, each one address and data register per loop. The first ends the
// packet and heads the display setup, and the second heads each transfer's registers. The loop
// count is filled in when the tag closes.
// NTSC-U/C: 0x00835e78, PAL: 0x00878b08
static const PacketHeader g_packetHeaders[2] = {
    {0x1000000000008000ULL, 0xeULL},
    {0x1000000000000000ULL, 0xeULL},
};

// NTSC-U/C: 0x0077b128, PAL: 0x007beef4
// Set while the display runs. The endimage handler leaves quietly outside that window.
static int g_isDisplaying;

// NTSC-U/C: 0x0077b12c, PAL: 0x007beef8
// Counts the endimage interrupts handled since the display started.
static int g_endimageCount;

// NTSC-U/C: 0x0077b130, PAL: 0x007beefc
// Holds the shown tag state until the vertical blank handler releases the entry.
static int g_frameShown;

// NTSC-U/C: 0x0077b134, PAL: 0x007bef00
// The field the last endimage interrupt observed.
static int g_currentField;

// NTSC-U/C: 0x0077b138, PAL: 0x007bef04
// The outcome of the last path synchronisation in the endimage handler.
static int g_syncResult;

// NTSC-U/C: 0x0070ce8c, PAL: 0x00750d7c
// Counts the endimage interrupts that found no filled tag entry.
static int g_emptyCount;

static const unsigned long long kImageTagHeader = 0x0800000000000040ULL;
#ifdef VIDEO_STANDARD_PAL
// The 576-line frame buffers end higher in local memory. The texture follows them there.
static const unsigned long long kTextureBase = 0xaa8031b00ULL;
static const unsigned long long kClearCorner = 0xb4002d00ULL;
static const unsigned long long kSourceBufferWord = 0xc1b0ULL << 36;
// The sprite's top edge and height, in sixteenths of a pixel.
static const unsigned long long kSpriteTop = 0x7800ULL;
static const unsigned long long kSpriteHeight = 0x1000ULL;
#else
static const unsigned long long kTextureBase = 0xaa8031800ULL;
static const unsigned long long kClearCorner = 0x96002d00ULL;
static const unsigned long long kSourceBufferWord = 0xc180ULL << 36;
// The sprite's top edge and height, in sixteenths of a pixel.
static const unsigned long long kSpriteTop = 0x7880ULL;
static const unsigned long long kSpriteHeight = 0xf00ULL;
#endif
static const unsigned long long kTransferSizeWord = (0x10ULL << 32) | 0x10ULL;

// A cached address becomes an uncached address by keeping the low 28 bits and setting bit 29.
static unsigned char *ToUncachedAddress(const void *pAddress) {
    const uintptr_t nAddress = (uintptr_t)pAddress;
    return (unsigned char *)((nAddress & kPhysicalAddressMask) | kUncachedSegment);
}

void clearGsMem(int nRed, int nGreen, int nBlue, int nWidth, int nHeight) {
    void *pBuffer = memalign(kPacketAlign, kPacketBufferSize);
    sceDmaChan *pChannel = sceDmaGetChan(SCE_DMA_GIF);

    // Zero the tag first, then read its words back. The loads observe zero, so the stored tag
    // below is constant.
    db.giftag0.mWords[0] = 0ULL;
    db.giftag0.mWords[1] = 0ULL;
    unsigned long long tagWord0 = db.giftag0.mWords[0];
    unsigned long long tagWord1 = db.giftag0.mWords[1];
    tagWord0 = (((tagWord0 & 0xffffffffffff8000ULL) | 0x8008ULL) & 0x0fffffffffffffffULL) |
               0x1000000000000000ULL;
    tagWord1 = (tagWord1 & 0xfffffffffffffff0ULL) | 0xeULL;
    db.giftag0.mWords[0] = tagWord0;
    db.giftag0.mWords[1] = tagWord1;

    // Halve the height, then round both heights up to 32-pixel units and combine them into the
    // draw height.
    const int halfHeight = nHeight / 2;
    const int heightRound = nHeight + 31;
    const int heightStep = (heightRound >= 0 ? heightRound : nHeight + 62) >> 5;
    const int halfRound = halfHeight + 31;
    const int halfStep = (halfRound >= 0 ? halfRound : halfHeight + 62) >> 5;
    const int drawHeight = (halfStep + heightStep) << 6;
    const short drawWidth = (short)nWidth;

    sceGsSetDefDrawEnv(&db.draw0, 0, drawWidth, drawHeight, 0, 0);
    db.draw0.xyoffset1 = 0ULL;
    FlushCache(0);
    sceGsSyncPath(0, 0);
    sceGsPutDrawEnv(&db.giftag0);

    // The clear packet draws one sprite in the clear colour across the buffer.
    sceGifPkData packet;
    sceGifPkInit(&packet, pBuffer);
    sceGifPkReset(&packet);
    sceGifPkEnd(&packet, 0, 0, 0);
    sceGifPkOpenGsAD(&packet, &g_packetHeaders[0]);
    const unsigned long long clearColour =
        (unsigned long long)((long long)nRed | ((long long)nGreen << 8) | ((long long)nBlue << 16));
    sceGifPkAddGsAD(&packet, 0, 6);
    sceGifPkAddGsAD(&packet, 1, clearColour);
    sceGifPkAddGsAD(&packet, 5, 0);
    sceGifPkAddGsAD(&packet, 5, kClearCorner);
    sceGifPkCloseGifTag(&packet);
    sceGifPkTerminate(&packet);
    FlushCache(0);
    sceGsSyncPath(0, 0);
    sceDmaSend(pChannel, packet.mBase);
    sceGsSyncPath(0, 0);
    free(pBuffer);
}

void setImageTag(void *pTag, void *pImage, int nField, int nWidth, int nHeight) {
    sceGifPkData packet;
    unsigned char *image = (unsigned char *)pImage;
    void *packetBase = ToUncachedAddress(pTag);

    sceGifPkInit(&packet, packetBase);
    sceGifPkReset(&packet);
    if (nField == 0) {
        // The image uploads in 16-pixel blocks, each with its own transfer registers and
        // image data.
        sceGifPkCnt(&packet, 0, 0, 0);
        sceGifPkOpenGsAD(&packet, &g_packetHeaders[1]);
        sceGifPkAddGsAD(&packet, 0x50, kSourceBufferWord);
        sceGifPkAddGsAD(&packet, 0x52, kTransferSizeWord);
        sceGifPkCloseGifTag(&packet);

        const int columns = nWidth >> 4;
        const int rows = nHeight >> 4;
        for (int column = 0; column < columns; ++column) {
            if (rows <= 0) {
                continue;
            }
            for (int row = 0; row < rows; ++row) {
                sceGifPkCnt(&packet, 0, 0, 0);
                sceGifPkOpenGsAD(&packet, &g_packetHeaders[1]);
                const unsigned long long position = ((unsigned long long)(column * 16) << 32) |
                                                    ((unsigned long long)(row * 16) << 48);
                sceGifPkAddGsAD(&packet, 0x51, position);
                // The transfer always runs from the host to local memory.
                sceGifPkAddGsAD(&packet, 0x53, 0);
                sceGifPkCloseGifTag(&packet);
                unsigned long long *imageTag = sceGifPkReserve(&packet, kReserveWords);
                imageTag[0] = kImageTagHeader;
                imageTag[1] = 0ULL;
                const uintptr_t imageAddress = (uintptr_t)image;
                sceGifPkRef(&packet,
                            (void *)(imageAddress & kPhysicalAddressMask),
                            kImageQuadwords,
                            0,
                            0,
                            0);
                image += kImageBlockSize;
            }
        }
    }

    // The display setup draws the uploaded image as a textured sprite.
    sceGifPkEnd(&packet, 0, 0, 0);
    sceGifPkOpenGsAD(&packet, &g_packetHeaders[0]);
    sceGifPkAddGsAD(&packet, 0x3f, 0);
    sceGifPkAddGsAD(&packet, 0x14, 0x60);
    sceGifPkAddGsAD(&packet, 6, kTextureBase);
    sceGifPkAddGsAD(&packet, 0, 0x116);
    const unsigned long long firstColour = 8ULL | (8ULL << 16);
    const unsigned long long firstCorner = 0x6c00ULL | (kSpriteTop << 16);
    const unsigned long long secondColour = (8ULL + (unsigned long long)(nWidth * 16)) |
                                            ((8ULL + (unsigned long long)(nHeight * 16)) << 16);
    const unsigned long long secondCorner =
        (0x6c00ULL + 0x2800ULL) | ((kSpriteTop + kSpriteHeight) << 16);
    sceGifPkAddGsAD(&packet, 3, firstColour);
    sceGifPkAddGsAD(&packet, 5, firstCorner);
    sceGifPkAddGsAD(&packet, 3, secondColour);
    sceGifPkAddGsAD(&packet, 5, secondCorner);
    sceGifPkCloseGifTag(&packet);
    sceGifPkTerminate(&packet);
}

int vblankHandler(int nCause) {
    (void)nCause;
    sceDmaChan *pChannel = sceDmaGetChan(SCE_DMA_GIF);

    // The field bit sits at bit 13 of the graphics status register.
    const int field = (int)((*GS_CSR >> 13) & 1);
    g_currentField = field;
    if (g_isDisplaying == 0) {
        ExitHandler();
        return 0;
    }
    ++g_endimageCount;
    g_syncResult = sceGsSyncPath(1, 0);
    if (g_syncResult != 0) {
        ExitHandler();
        return 0;
    }
    void *pTag = voBufGetTag(&voBuf);
    if (pTag == NULL) {
        ++g_emptyCount;
        ExitHandler();
        return 0;
    }
    unsigned char *pDraw;
    if ((g_currentField & 1) != 0) {
        pDraw = ToUncachedAddress(&db.draw1);
    } else {
        pDraw = ToUncachedAddress(&db.draw0);
    }
    // Centre the half pixel offset on the shown field.
    sceGsSetHalfOffset(pDraw, kHalfOffset, kHalfOffset, g_currentField ^ 1);
    int *pTagState = (int *)pTag;
    const int tagState = *pTagState;
    if (field == 0) {
        if (tagState == kTagDecoded) {
            sceGsSwapDBuff(&db, 0);
            sceGsSyncPath(0, 0);
            sceDmaSend(pChannel, (unsigned char *)pTag + kFirstFieldOffset);
            *pTagState = kTagFirstFieldShown;
        }
    } else if (field == 1 && tagState == kTagFirstFieldShown) {
        sceGsSwapDBuff(&db, 1);
        sceGsSyncPath(0, 0);
        sceDmaSend(pChannel, (unsigned char *)pTag + kSecondFieldOffset);
        *pTagState = kTagEmpty;
        g_frameShown = tagState;
    }
    ExitHandler();
    return 0;
}

void startDisplay(int nWaitField) {
    // Wait for the field to move off the requested one, so playback starts on its complement.
    while (sceGsSyncV(0) == nWaitField) {
    }
    g_emptyCount = 0;
    g_isDisplaying = 1;
    g_endimageCount = 0;
}

void endDisplay(void) {
    g_isDisplaying = 0;
    g_emptyCount = 0;
}

int handler_endimage(int nCause) {
    (void)nCause;
    if (g_frameShown != 0) {
        voBufDecCount(&voBuf);
        g_frameShown = 0;
    }
    ExitHandler();
    return 0;
}

int videoCallback(sceMpeg *pMpeg, void *pCallbackData, void *pData) {
    (void)pMpeg;
    sceMpegCbDataStr *packet = (sceMpegCbDataStr *)pCallbackData;
    ReadBuf *readBuffer = (ReadBuf *)pData;

    // The bytes up to the ring end move first, and the rest wraps to the ring base.
    unsigned char *ringEnd = readBuffer->data + readBuffer->size;
    int contiguous = (int)(ringEnd - packet->data);
    if (packet->len < (unsigned int)contiguous) {
        contiguous = (int)packet->len;
    }
    int remaining = (int)packet->len - contiguous;
    unsigned char *putA;
    int sizeA;
    unsigned char *putB;
    int sizeB;
    videoDecBeginPut(&videoDec, &putA, &sizeA, &putB, &sizeB);
    int copied = cpy2area(ToUncachedAddress(putA),
                          sizeA,
                          ToUncachedAddress(putB),
                          sizeB,
                          packet->data,
                          contiguous,
                          readBuffer->data,
                          remaining);
    if (copied > 0) {
        if (videoDecPutTs(&videoDec, packet->pts, packet->dts, putA, copied) == 0) {
            ErrMessage("pts buffer overflow\n");
        }
    }
    videoDecEndPut(&videoDec, copied);
    return copied > 0 ? 1 : 0;
}

// NTSC-U/C: 0x00567920, PAL: 0x005a7de8
// Compute the two staging spans for one audio packet. Inferred.
static void AudioPutSpans(
    AudioDec *pAudioDec, int *pFirstSpan, int *pFirstSize, int *pSecondSpan, int *pSecondSize) {
    if (pAudioDec->state == 0) {
        *pFirstSpan = (int)(uintptr_t)((unsigned char *)pAudioDec + pAudioDec->headerCount + 4);
        *pFirstSize = 0x28 - pAudioDec->headerCount;
        *pSecondSpan = (int)(uintptr_t)pAudioDec->buffer;
        *pSecondSize = pAudioDec->bufferSize;
        return;
    }
    {
        int nAvail = pAudioDec->bufferSize - pAudioDec->put;
        int nRemaining = pAudioDec->bufferSize - pAudioDec->count;

        *pFirstSpan = (int)(uintptr_t)(pAudioDec->buffer + pAudioDec->put);
        if (nAvail >= nRemaining) {
            *pFirstSize = nRemaining;
            *pSecondSpan = 0;
            *pSecondSize = 0;
            return;
        }
        *pFirstSize = nAvail;
        *pSecondSpan = (int)(uintptr_t)pAudioDec->buffer;
        *pSecondSize = pAudioDec->put - pAudioDec->count;
    }
}

// NTSC-U/C: 0x005679d0, PAL: 0x005a7e98
// Commit copied bytes into the staging counts. Inferred.
static void AudioCommitCopied(AudioDec *pAudioDec, int nCopied) {
    if (pAudioDec->state == 0) {
        int nTake = 0x28 - pAudioDec->headerCount;
        int nSum;

        if ((unsigned int)nTake > (unsigned int)nCopied) {
            nTake = nCopied;
        }
        nSum = pAudioDec->headerCount + nTake;
        pAudioDec->headerCount = nSum;
        if ((unsigned int)nSum >= 0x28U) {
            pAudioDec->state = 1;
        }
        nCopied -= nTake;
    }
    pAudioDec->count += nCopied;
    pAudioDec->totalBytes += nCopied;
    pAudioDec->put = (pAudioDec->put + nCopied) % pAudioDec->bufferSize;
}

int pcmCallback(sceMpeg *pMpeg, void *pCallbackData, void *pData) {
    sceMpegCbDataStr *packet = (sceMpegCbDataStr *)pCallbackData;
    ReadBuf *readBuffer = (ReadBuf *)pData;

    // Pulse code modulation packets carry a four-byte header, which the copy skips.
    unsigned char *source = packet->data + 4;
    int total = (int)packet->len - 4;
    unsigned char *ringEnd = readBuffer->data + readBuffer->size;
    int contiguous;
    int remaining;
    int staged[4];
    int copied;

    (void)pMpeg;
    if (source >= ringEnd) {
        source -= readBuffer->size;
    }
    contiguous = (int)(ringEnd - source);
    if (total < contiguous) {
        contiguous = total;
    }
    remaining = total - contiguous;
    AudioPutSpans(&audioDec, &staged[0], &staged[1], &staged[2], &staged[3]);
    copied = cpy2area((unsigned char *)(uintptr_t)staged[0],
                      staged[1],
                      (unsigned char *)(uintptr_t)staged[2],
                      staged[3],
                      source,
                      contiguous,
                      readBuffer->data,
                      remaining);
    AudioCommitCopied(&audioDec, copied);
    return copied > 0 ? 1 : 0;
}
