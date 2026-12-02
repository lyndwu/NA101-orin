/*
 * SPDX-FileCopyrightText: Copyright (c) 2025-2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
 * SPDX-License-Identifier: BSD-3-Clause
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions are met:
 *
 * 1. Redistributions of source code must retain the above copyright notice, this
 * list of conditions and the following disclaimer.
 *
 * 2. Redistributions in binary form must reproduce the above copyright notice,
 * this list of conditions and the following disclaimer in the documentation
 * and/or other materials provided with the distribution.
 *
 * 3. Neither the name of the copyright holder nor the names of its
 * contributors may be used to endorse or promote products derived from
 * this software without specific prior written permission.
 *
 * THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
 * AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
 * DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR
 * SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER
 * CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY,
 * OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
 * OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 */

#include <iostream>
#include <cstring>

#include "NvNvSciBufHelper.h"
#include "nvbufsurface_nvscibuf.h"
#include "nvscibuf.h"
#include "nvbufsurface.h"

/* Currently only 709_ER Color Space is supported */

struct NvBufNvSciColorCtx {
    /* NvBufSurface color format from nvbufsurface.h */
    NvBufSurfaceColorFormat pixfmt;
    /* Surface count */
    uint32_t surfaceCount;
    /* NvSci Color standard from nvscibuf.h */
    NvSciBufAttrValColorStd sciColorStd;
    /* NvSci Sample type from nvscibuf.h */
    NvSciBufSurfSampleType sciSampleType;
    NvSciBufSurfBPC sciSurfBPC;
};

static NvBufNvSciColorCtx nvmmColorFormats[] = {

    {NVBUF_COLOR_FORMAT_YUV420_709_ER, 3, NvSciColorStd_REC709_ER, NvSciSurfSampleType_420, NvSciSurfBPC_8},
    {NVBUF_COLOR_FORMAT_NV12_709_ER, 2, NvSciColorStd_REC709_ER, NvSciSurfSampleType_420, NvSciSurfBPC_8},
};

typedef struct
{
    NvSciBufType bufType;
    uint64_t size;
    uint32_t planeCount;
    NvSciBufAttrValImageLayoutType layout;
    uint32_t widthBase;
    uint32_t heightBase;
    uint32_t planeWidths[3];
    uint32_t planeHeights[3];
    uint32_t planePitches[3];
    uint32_t planeBitsPerPixels[3];
    uint32_t planeAlignedHeights[3];
    uint64_t planeAlignedSizes[3];
    uint8_t planeChannelCounts[3];
    uint64_t planeOffsets[3];
    uint32_t topPadding[3];
    uint32_t bottomPadding[3];
    bool needSwCacheCoherency;
    NvSciBufAttrValColorFmt planeColorFormats[3];
    NvSciBufAttrValColorStd sciColorStd;
    NvSciBufSurfSampleType sciSampleType;
    NvSciBufSurfBPC sciSurfBPC;
} BufferAttrs;

/**
 * Maps NvSci color information to corresponding NvBufSurfaceColorFormat
 * @param coe_bufAttrs Buffer attributes containing NvSci color information
 * @param colorFormat Output parameter for the mapped NvBufSurfaceColorFormat
 * @return NvSciError_Success on success, NvSciError_BadParameter if no match found
 */
static NvSciError MapNvSciToNvBufColorFormat(const BufferAttrs &coe_bufAttrs, NvBufSurfaceColorFormat &colorFormat)
{
    const uint32_t numFormats = sizeof(nvmmColorFormats) / sizeof(nvmmColorFormats[0]);

    for (uint32_t i = 0; i < numFormats; i++)
    {
        const NvBufNvSciColorCtx &format = nvmmColorFormats[i];

        // Check if surface count matches
        if (format.surfaceCount != coe_bufAttrs.planeCount)
        {
            continue;
        }

        // Check if color standard, sample type, and BPC match
        if (format.sciColorStd != coe_bufAttrs.sciColorStd ||
            format.sciSampleType != coe_bufAttrs.sciSampleType ||
            format.sciSurfBPC != coe_bufAttrs.sciSurfBPC)
        {
            continue;
        }

        // Found a match based on surface count, color standard, sample type, and BPC
        colorFormat = format.pixfmt;
        return NvSciError_Success;
    }

    printf("%s: No matching color format found\n", __func__);
    printf("%s: Available formats in lookup table:\n", __func__);
    for (uint32_t i = 0; i < numFormats; i++)
    {
        printf("%s:   [%u] pixfmt: %d, surfaces: %u, colorStd: %d, sampleType: %d, BPC: %d\n",
               __func__, i, nvmmColorFormats[i].pixfmt, nvmmColorFormats[i].surfaceCount,
               nvmmColorFormats[i].sciColorStd, nvmmColorFormats[i].sciSampleType,
               nvmmColorFormats[i].sciSurfBPC);
    }
    return NvSciError_BadParameter;
}

#ifdef ENABLE_DUMP_ISP_BUFFER

static NvSciError PopulateBufAttr(const NvSciBufObj &sciBufObj, BufferAttrs &bufAttrs);

static NvSciError GetISPBuffParams(BufferAttrs &bufAttrs,
                            float **xScale, float **yScale,
                            uint32_t **bytesPerPixel, uint32_t *numSurfaces,
                            bool *isPackedYUV);

#endif

NvSciError SetNvBufNvSciBufAttributes(NvSciBufAttrList *attrList, NvSciBufAttrList coeAttrList)
{
    NvSciError sciErr = NvSciError_Success;
    BufferAttrs coe_bufAttrs;
    memset(&coe_bufAttrs, 0, sizeof(coe_bufAttrs));

    NvSciBufAttrKeyValuePair imgAttrs[] = {
        {NvSciBufImageAttrKey_SurfWidthBase, NULL, 0}, //0
        {NvSciBufImageAttrKey_SurfHeightBase, NULL, 0}, //1
        {NvSciBufImageAttrKey_SurfSampleType, NULL, 0}, //2
        {NvSciBufImageAttrKey_SurfColorStd, NULL, 0}, //3
        {NvSciBufImageAttrKey_SurfMemLayout, NULL, 0}, //4
        {NvSciBufImageAttrKey_SurfBPC, NULL, 0}, //5
        {NvSciBufImageAttrKey_Layout, NULL, 0}, //6
    };

    sciErr = NvSciBufAttrListGetAttrs(coeAttrList, imgAttrs, sizeof(imgAttrs) / sizeof(imgAttrs[0]));
    if (sciErr != NvSciError_Success)
    {
        printf("%s: NvSciBufAttrListGetAttrs failed\n", __func__);
        return sciErr;
    }

    coe_bufAttrs.widthBase = *(static_cast<const uint32_t *>(imgAttrs[0].value));
    coe_bufAttrs.heightBase = *(static_cast<const uint32_t *>(imgAttrs[1].value));
    coe_bufAttrs.sciSampleType = *(NvSciBufSurfSampleType *)imgAttrs[2].value;
    coe_bufAttrs.sciColorStd = *(NvSciBufAttrValColorStd *)imgAttrs[3].value;
    NvSciBufSurfMemLayout memLayout = *(NvSciBufSurfMemLayout*)imgAttrs[4].value;
    if (memLayout == NvSciSurfMemLayout_SemiPlanar)
        coe_bufAttrs.planeCount = 2;
    else if (memLayout == NvSciSurfMemLayout_Planar)
        coe_bufAttrs.planeCount = 3;
    else
        coe_bufAttrs.planeCount = 0;

    coe_bufAttrs.sciSurfBPC = *(NvSciBufSurfBPC*)imgAttrs[5].value;
    coe_bufAttrs.layout = *(NvSciBufAttrValImageLayoutType*)imgAttrs[6].value;

    NvmmImageParams nvm_img_params = {0};
    nvm_img_params.gpuId = 0;
    nvm_img_params.width = coe_bufAttrs.widthBase;
    nvm_img_params.height = coe_bufAttrs.heightBase;
    // Map NvSci color information to NvBuf color format
    NvBufSurfaceColorFormat mappedColorFormat;
    sciErr = MapNvSciToNvBufColorFormat(coe_bufAttrs, mappedColorFormat);
    if (sciErr != NvSciError_Success)
    {
        printf("%s: MapNvSciToNvBufColorFormat failed Error: %d\n", __func__, sciErr);
        return sciErr;
    }
    nvm_img_params.colorFormat = mappedColorFormat;
    if (coe_bufAttrs.layout == NvSciBufImage_PitchLinearType)
    {
        nvm_img_params.layout = NVBUF_LAYOUT_PITCH;
    }
    else
    {
        nvm_img_params.layout =  NVBUF_LAYOUT_BLOCK_LINEAR;
    }
    nvm_img_params.displayscanformat = NVBUF_DISPLAYSCANFORMAT_PROGRESSIVE;
    nvm_img_params.isProtected = false;

    int ret = NvmmImageFillNvSciBufAttrList(&nvm_img_params, *attrList);
    if (ret != 0)
    {
        printf("%s: NvmmImageFillNvSciBufAttrList failed Error: %d\n", __func__, ret);
        return NvSciError_BadParameter;
    }
    return sciErr;
}

NvSciError SetNvSciBufAttributes(NvSciBufAttrList *attrList, bool bl_output)
{
    NvSciError sciErr = NvSciError_Success;
    NvSciBufType bufType = NvSciBufType_Image;
    NvSciBufAttrValAccessPerm accessPerm = NvSciBufAccessPerm_ReadWrite;
    bool isCpuAcccessReq = true;
    bool isCpuCacheEnabled = true;
    uint32_t count = 0U;

    NvSciBufSurfMemLayout memLayout = NvSciSurfMemLayout_SemiPlanar;
    NvSciBufAttrValImageLayoutType layoutType = NvSciBufImage_BlockLinearType;
    if (bl_output == false)
    {
        layoutType = NvSciBufImage_PitchLinearType;
    }

    NvSciBufSurfType surfType = NvSciSurfType_YUV;
    NvSciBufSurfSampleType sampleType = NvSciSurfSampleType_420;
    NvSciBufSurfBPC surfBPC = NvSciSurfBPC_8;
    NvSciBufSurfComponentOrder compOrder = NvSciSurfComponentOrder_YUV;
    NvSciBufAttrValColorStd surfColorStd[] = {NvSciColorStd_REC709_ER};

    NvSciBufAttrKeyValuePair attrKvp[] = {
        {NvSciBufGeneralAttrKey_Types, &bufType, sizeof(bufType)},
        {NvSciBufGeneralAttrKey_RequiredPerm, &accessPerm, sizeof(accessPerm)},
        {NvSciBufGeneralAttrKey_NeedCpuAccess, &isCpuAcccessReq, sizeof(isCpuAcccessReq)},
        {NvSciBufGeneralAttrKey_EnableCpuCache, &isCpuCacheEnabled, sizeof(isCpuCacheEnabled)},
        {NvSciBufImageAttrKey_Layout, &layoutType, sizeof(layoutType)},
        {NvSciBufImageAttrKey_SurfType, &surfType, sizeof(surfType)},
        {NvSciBufImageAttrKey_SurfMemLayout, &memLayout, sizeof(memLayout)},
        {NvSciBufImageAttrKey_SurfSampleType, &sampleType, sizeof(sampleType)},
        {NvSciBufImageAttrKey_SurfBPC, &surfBPC, sizeof(surfBPC)},
        {NvSciBufImageAttrKey_SurfComponentOrder, &compOrder, sizeof(compOrder)},
        {NvSciBufImageAttrKey_SurfColorStd, &surfColorStd, sizeof(surfColorStd)},
    };

    count = sizeof(attrKvp) / sizeof(attrKvp[0]);
    sciErr = NvSciBufAttrListSetAttrs(*attrList, attrKvp, count);
    if (sciErr != NvSciError_Success)
    {
        printf("%s: NvSciBufAttrListSetAttrs failed Error: %d\n", __func__, sciErr);
        return sciErr;
    }
    return sciErr;
}

#ifdef ENABLE_DUMP_ISP_BUFFER

/* Write ISP buffer in I420 format to file */
NvSciError WriteISPBufferToFile(NvSciBufObj bufPtr, uint32_t frameNum)
{
    NvSciError status = NvSciError_Success;
    NvSciError sciErr = NvSciError_Success;
    BufferAttrs bufAttrs;
    status = PopulateBufAttr(bufPtr, bufAttrs);
    if (status != NvSciError_Success)
    {
        std::cerr << "ERROR: [WRITE_ISP_FILE] → PopulateBufAttr failed" << std::endl;
        return NvSciError_BadParameter;
    }
    // **STEP 3: Get buffer parameters**
    uint32_t numSurfaces = 0U;
    float *xScalePtr = nullptr, *yScalePtr = nullptr;
    uint32_t *bytesPerPixelPtr = nullptr;
    bool isPackedYUV = false;
    status = GetISPBuffParams(bufAttrs,
                              &xScalePtr,
                              &yScalePtr,
                              &bytesPerPixelPtr,
                              &numSurfaces,
                              &isPackedYUV);
    if (status != NvSciError_Success)
    {
        std::cerr << "ERROR: [WRITE_ISP_FILE] → GetISPBuffParams failed" << std::endl;
        return status;
    }
    // **STEP 4: Prepare pixel extraction**
    uint32_t pBuffPitches[3] = {0U};
    uint8_t *pBuff[3] = {0U};
    uint32_t size[3] = {0U};
    uint32_t imageSize = 0U;
    uint32_t height = bufAttrs.planeHeights[0];
    uint32_t width = bufAttrs.planeWidths[0];
    for (uint32_t i = 0U; i < numSurfaces; i++)
    {
        size[i] = (width * xScalePtr[i] * height * yScalePtr[i] * bytesPerPixelPtr[i]);
        imageSize += size[i];
        pBuffPitches[i] = (uint32_t)((float)width * xScalePtr[i]) * bytesPerPixelPtr[i];
    }
    // **STEP 5: Allocate temporary buffer for pixel data**
    uint8_t *pImageBuff = new (std::nothrow) uint8_t[imageSize];
    if (pImageBuff == nullptr)
    {
        std::cerr << "ERROR: [WRITE_ISP_FILE] → Out of memory" << std::endl;
        return NvSciError_InsufficientMemory;
    }
    std::fill(pImageBuff, pImageBuff + imageSize, 0x00);
    uint8_t *buffIter = pImageBuff;
    for (uint32_t i = 0U; i < numSurfaces; i++)
    {
        pBuff[i] = buffIter;
        buffIter += (uint32_t)(height * yScalePtr[i] * pBuffPitches[i]);
    }
    // **STEP 6: Extract pixels**
    sciErr = NvSciBufObjGetPixels(bufPtr, nullptr, (void **)pBuff, size, pBuffPitches);
    if (sciErr != NvSciError_Success)
    {
        std::cerr << "ERROR: [WRITE_ISP_FILE] → NvSciBufObjGetPixels failed: " << sciErr << std::endl;
        delete[] pImageBuff;
        return NvSciError_BadParameter;
    }
    // **STEP 7: Write to file**
    char filename[128];
    snprintf(filename, sizeof(filename), "/tmp/isp0_frame_%u.yuv", frameNum);
    FILE *pOutFile = fopen(filename, "wb");
    if (pOutFile == nullptr)
    {
        std::cerr << "ERROR: [WRITE_ISP_FILE] → Failed to create output file: " << filename << std::endl;
        delete[] pImageBuff;
        return NvSciError_InvalidState;
    }
    for (uint32_t i = 0U; i < numSurfaces; i++)
    {
        if (fwrite(pBuff[i], size[i], 1U, pOutFile) != 1U)
        {
            std::cerr << "ERROR: [WRITE_ISP_FILE] → File write failed for surface " << i << std::endl;
            fclose(pOutFile);
            delete[] pImageBuff;
            return NvSciError_InvalidState;
        }
    }
    fclose(pOutFile);
    delete[] pImageBuff;
    std::cout << "SUCCESS: [WRITE_ISP_FILE] → Frame " << frameNum << " written to " << filename
              << " (" << imageSize << " bytes)" << std::endl;
    return NvSciError_Success;
}

/* Populate buffer attributes */
NvSciError PopulateBufAttr(const NvSciBufObj &sciBufObj, BufferAttrs &bufAttrs)
{
    NvSciError err = NvSciError_Success;
    NvSciBufAttrList bufAttrList;
    // **COMPREHENSIVE: Get all buffer attributes needed for ISP analysis**
    NvSciBufAttrKeyValuePair imgAttrs[] = {
        {NvSciBufImageAttrKey_Size, NULL, 0},                      // 0
        {NvSciBufImageAttrKey_PlaneCount, NULL, 0},                // 1
        {NvSciBufImageAttrKey_PlanePitch, NULL, 0},                // 2
        {NvSciBufImageAttrKey_PlaneWidth, NULL, 0},                // 3
        {NvSciBufImageAttrKey_PlaneHeight, NULL, 0},               // 4
        {NvSciBufImageAttrKey_PlaneBitsPerPixel, NULL, 0},         // 5
        {NvSciBufImageAttrKey_PlaneAlignedHeight, NULL, 0},        // 6
        {NvSciBufImageAttrKey_PlaneAlignedSize, NULL, 0},          // 7
        {NvSciBufImageAttrKey_PlaneChannelCount, NULL, 0},         // 8
        {NvSciBufImageAttrKey_PlaneOffset, NULL, 0},               // 9
        {NvSciBufImageAttrKey_PlaneColorFormat, NULL, 0},          // 10
        {NvSciBufImageAttrKey_TopPadding, NULL, 0},                // 11
        {NvSciBufImageAttrKey_BottomPadding, NULL, 0},             // 12
        {NvSciBufGeneralAttrKey_CpuNeedSwCacheCoherency, NULL, 0}, // 13
    };
    err = NvSciBufObjGetAttrList(sciBufObj, &bufAttrList);
    if (err != NvSciError_Success)
    {
        std::cerr << "ERROR: [POPULATE_ATTR] → NvSciBufObjGetAttrList failed: " << err << std::endl;
        return err;
    }
    err = NvSciBufAttrListGetAttrs(bufAttrList, imgAttrs, sizeof(imgAttrs) / sizeof(imgAttrs[0]));
    if (err != NvSciError_Success)
    {
        std::cerr << "ERROR: [POPULATE_ATTR] → NvSciBufAttrListGetAttrs failed: " << err << std::endl;
        return err;
    }
    // **POPULATE: Basic buffer attributes**
    if (imgAttrs[0].len != 0)
    {
        bufAttrs.size = *(static_cast<const uint64_t *>(imgAttrs[0].value));
    }
    else
    {
        bufAttrs.size = 0;
    }
    if (imgAttrs[1].len != 0)
    {
        bufAttrs.planeCount = *(static_cast<const uint32_t *>(imgAttrs[1].value));
    }
    else
    {
        bufAttrs.planeCount = 1;
    }
    // **POPULATE: Plane attributes (iterate through all planes)**
    uint32_t maxPlanes = (bufAttrs.planeCount > 3) ? 3 : bufAttrs.planeCount;
    // Plane pitches
    if (imgAttrs[2].len != 0)
    {
        memcpy(bufAttrs.planePitches,
               static_cast<const uint32_t *>(imgAttrs[2].value),
               maxPlanes * sizeof(bufAttrs.planePitches[0]));
    }
    else
    {
        memset(bufAttrs.planePitches, 0, sizeof(bufAttrs.planePitches));
    }
    // Plane dimensions
    if (imgAttrs[3].len != 0)
    {
        memcpy(bufAttrs.planeWidths,
               static_cast<const uint32_t *>(imgAttrs[3].value),
               maxPlanes * sizeof(bufAttrs.planeWidths[0]));
    }
    else
    {
        memset(bufAttrs.planeWidths, 0, sizeof(bufAttrs.planeWidths));
    }
    if (imgAttrs[4].len != 0)
    {
        memcpy(bufAttrs.planeHeights,
               static_cast<const uint32_t *>(imgAttrs[4].value),
               maxPlanes * sizeof(bufAttrs.planeHeights[0]));
    }
    else
    {
        memset(bufAttrs.planeHeights, 0, sizeof(bufAttrs.planeHeights));
    }
    // Bits per pixel
    if (imgAttrs[5].len != 0)
    {
        memcpy(bufAttrs.planeBitsPerPixels,
               static_cast<const uint32_t *>(imgAttrs[5].value),
               maxPlanes * sizeof(bufAttrs.planeBitsPerPixels[0]));
    }
    else
    {
        memset(bufAttrs.planeBitsPerPixels, 0, sizeof(bufAttrs.planeBitsPerPixels));
    }
    // Additional attributes for comprehensive format support
    if (imgAttrs[6].len != 0)
    {
        memcpy(bufAttrs.planeAlignedHeights,
               static_cast<const uint32_t *>(imgAttrs[6].value),
               maxPlanes * sizeof(bufAttrs.planeAlignedHeights[0]));
    }
    if (imgAttrs[7].len != 0)
    {
        memcpy(bufAttrs.planeAlignedSizes,
               static_cast<const uint64_t *>(imgAttrs[7].value),
               maxPlanes * sizeof(bufAttrs.planeAlignedSizes[0]));
    }
    if (imgAttrs[8].len != 0)
    {
        memcpy(bufAttrs.planeChannelCounts,
               static_cast<const uint8_t *>(imgAttrs[8].value),
               maxPlanes * sizeof(bufAttrs.planeChannelCounts[0]));
    }
    if (imgAttrs[9].len != 0)
    {
        memcpy(bufAttrs.planeOffsets,
               static_cast<const uint64_t *>(imgAttrs[9].value),
               maxPlanes * sizeof(bufAttrs.planeOffsets[0]));
    }
    if (imgAttrs[10].len != 0)
    {
        memcpy(bufAttrs.planeColorFormats,
               static_cast<const NvSciBufAttrValColorFmt *>(imgAttrs[10].value),
               maxPlanes * sizeof(bufAttrs.planeColorFormats[0]));
    }
    if (imgAttrs[11].len != 0)
    {
        memcpy(bufAttrs.topPadding,
               static_cast<const uint32_t *>(imgAttrs[11].value),
               maxPlanes * sizeof(bufAttrs.topPadding[0]));
    }
    if (imgAttrs[12].len != 0)
    {
        memcpy(bufAttrs.bottomPadding,
               static_cast<const uint32_t *>(imgAttrs[12].value),
               maxPlanes * sizeof(bufAttrs.bottomPadding[0]));
    }
    if (imgAttrs[13].len != 0)
    {
        bufAttrs.needSwCacheCoherency = *(static_cast<const bool *>(imgAttrs[13].value));
    }
    else
    {
        bufAttrs.needSwCacheCoherency = false;
    }
    return NvSciError_Success;
}

/* Get ISP buffer parameters */
NvSciError GetISPBuffParams(BufferAttrs &bufAttrs,
                            float **xScale, float **yScale,
                            uint32_t **bytesPerPixel, uint32_t *numSurfaces,
                            bool *isPackedYUV)
{
    // **STATIC: Surface parameter tables for different formats**
    typedef struct
    {
        float heightFactor[3];
        float widthFactor[3];
        uint32_t numSurfaces;
    } BufUtilSurfParams;
    static BufUtilSurfParams BufSurfParamsTable_Default = {
        .heightFactor = {1.0f, 0.0f, 0.0f},
        .widthFactor = {1.0f, 0.0f, 0.0f},
        .numSurfaces = 1,
    };
    static BufUtilSurfParams BufSurfParamsTable_YUV[2] = {
        /* YUV 420 */
        {
            .heightFactor = {1.0f, 0.5f, 0.5f},
            .widthFactor = {1.0f, 0.5f, 0.5f},
            .numSurfaces = 3,
        },
        /* YUV 444 */
        {
            .heightFactor = {1.0f, 1.0f, 1.0f},
            .widthFactor = {1.0f, 1.0f, 1.0f},
            .numSurfaces = 3,
        },
    };
    static uint32_t bytesPerPixelTable[6] = {1U, 0U, 0U, 0U, 0U, 0U};
    uint32_t subSamplingType;
    float *xScalePtr = nullptr, *yScalePtr = nullptr;
    uint32_t *bytesPerPixelPtr = nullptr;
    *numSurfaces = 1U;
    *isPackedYUV = false;
    std::cout << "INFO: [GET_PARAMS] → Analyzing buffer format..." << std::endl;
    std::cout << "INFO: [GET_PARAMS] →   - Plane count: " << bufAttrs.planeCount << std::endl;
    std::cout << "INFO: [GET_PARAMS] →   - Bits per pixel[0]: " << bufAttrs.planeBitsPerPixels[0] << std::endl;
    std::cout << "INFO: [GET_PARAMS] →   - Color format[0]: " << static_cast<uint32_t>(bufAttrs.planeColorFormats[0]) << std::endl;
    if ((bufAttrs.planeColorFormats[0] >= NvSciColor_A8Y8U8V8) &&
        (bufAttrs.planeColorFormats[0] <= NvSciColor_A16Y16U16V16))
    {
        // **YUV PACKED FORMAT**
        std::cout << "INFO: [GET_PARAMS] → Detected YUV PACKED format" << std::endl;
        switch (bufAttrs.planeBitsPerPixels[0])
        {
        case 8:
            bytesPerPixelTable[0] = 1U;
            break;
        case 10:
        case 12:
        case 14:
        case 16:
            bytesPerPixelTable[0] = 2U;
            break;
        case 20:
            bytesPerPixelTable[0] = 3U;
            break;
        case 32:
            bytesPerPixelTable[0] = 4U;
            break;
        case 64:
            bytesPerPixelTable[0] = 8U;
            break;
        default:
            std::cerr << "ERROR: [GET_PARAMS] → Unsupported bits per pixel for YUV packed: " << bufAttrs.planeBitsPerPixels[0] << std::endl;
            return NvSciError_NotSupported;
        }
        bytesPerPixelPtr = &bytesPerPixelTable[0];
        xScalePtr = &BufSurfParamsTable_Default.widthFactor[0];
        yScalePtr = &BufSurfParamsTable_Default.heightFactor[0];
        *numSurfaces = BufSurfParamsTable_Default.numSurfaces;
        *isPackedYUV = true;
    }
    else if ((1U == bufAttrs.planeCount) &&
             (bufAttrs.planeColorFormats[0] == NvSciColor_Y16))
    {
        // **LUMA16 FORMAT**
        std::cout << "INFO: [GET_PARAMS] → Detected LUMA16 format" << std::endl;
        bytesPerPixelTable[0] = 2U;
        xScalePtr = &BufSurfParamsTable_Default.widthFactor[0];
        yScalePtr = &BufSurfParamsTable_Default.heightFactor[0];
        *numSurfaces = BufSurfParamsTable_Default.numSurfaces;
        bytesPerPixelPtr = &bytesPerPixelTable[0];
    }
    else if ((1U == bufAttrs.planeCount) &&
             ((bufAttrs.planeColorFormats[0] == NvSciColor_Float_A16B16G16R16) ||
              ((bufAttrs.planeColorFormats[0] >= NvSciColor_B8G8R8A8) &&
               (bufAttrs.planeColorFormats[0] <= NvSciColor_A8B8G8R8))))
    {
        // **RGBA FORMAT**
        std::cout << "INFO: [GET_PARAMS] → Detected RGBA format" << std::endl;
        xScalePtr = &BufSurfParamsTable_Default.widthFactor[0];
        yScalePtr = &BufSurfParamsTable_Default.heightFactor[0];
        *numSurfaces = BufSurfParamsTable_Default.numSurfaces;
        if (bufAttrs.planeColorFormats[0] == NvSciColor_Float_A16B16G16R16)
        {
            bytesPerPixelTable[0] = 8U;
        }
        else
        {
            bytesPerPixelTable[0] = 4U;
        }
        bytesPerPixelPtr = &bytesPerPixelTable[0];
    }
    else if ((1U == bufAttrs.planeCount) &&
             ((bufAttrs.planeColorFormats[0] < NvSciColor_U8V8) ||
              (bufAttrs.planeColorFormats[0] == NvSciColor_X4Bayer12RGGB_RJ)))
    {
        // **RAW FORMAT**
        std::cout << "INFO: [GET_PARAMS] → Detected RAW format" << std::endl;
        switch (bufAttrs.planeBitsPerPixels[0])
        {
        case 8:
            bytesPerPixelTable[0] = 1U;
            break;
        case 10:
        case 12:
        case 14:
        case 16:
            bytesPerPixelTable[0] = 2U;
            break;
        case 32:
            bytesPerPixelTable[0] = 4U;
            break;
        case 64:
            bytesPerPixelTable[0] = 8U;
            break;
        default:
            std::cerr << "ERROR: [GET_PARAMS] → Unsupported bits per pixel for RAW: " << bufAttrs.planeBitsPerPixels[0] << std::endl;
            return NvSciError_NotSupported;
        }
        bytesPerPixelPtr = &bytesPerPixelTable[0];
        xScalePtr = &BufSurfParamsTable_Default.widthFactor[0];
        yScalePtr = &BufSurfParamsTable_Default.heightFactor[0];
        *numSurfaces = BufSurfParamsTable_Default.numSurfaces;
    }
    else if ((2U == bufAttrs.planeCount) &&
             ((NvSciColor_Y8 == bufAttrs.planeColorFormats[0]) ||
              (NvSciColor_Y10 == bufAttrs.planeColorFormats[0]) ||
              (NvSciColor_Y12 == bufAttrs.planeColorFormats[0]) ||
              (NvSciColor_Y16 == bufAttrs.planeColorFormats[0])))
    {
        // **YUV SEMI PLANAR FORMAT (most common ISP output)**
        std::cout << "INFO: [GET_PARAMS] → Detected YUV SEMI PLANAR format" << std::endl;
        if ((bufAttrs.planeHeights[0] == bufAttrs.planeHeights[1]) &&
            (bufAttrs.planeWidths[0] == bufAttrs.planeWidths[1]))
        {
            subSamplingType = 1; // YUV444
            std::cout << "INFO: [GET_PARAMS] →   - Subsampling: YUV444" << std::endl;
        }
        else if ((bufAttrs.planeHeights[0] == (2U * bufAttrs.planeHeights[1])) &&
                 (bufAttrs.planeWidths[0] == (2U * bufAttrs.planeWidths[1])))
        {
            subSamplingType = 0; // YUV420
            std::cout << "INFO: [GET_PARAMS] →   - Subsampling: YUV420" << std::endl;
        }
        else
        {
            std::cerr << "ERROR: [GET_PARAMS] → Unsupported YUV channel count/dimensions" << std::endl;
            std::cerr << "ERROR: [GET_PARAMS] →   - Plane 0: " << bufAttrs.planeWidths[0] << "x" << bufAttrs.planeHeights[0] << std::endl;
            std::cerr << "ERROR: [GET_PARAMS] →   - Plane 1: " << bufAttrs.planeWidths[1] << "x" << bufAttrs.planeHeights[1] << std::endl;
            return NvSciError_NotSupported;
        }
        xScalePtr = &BufSurfParamsTable_YUV[subSamplingType].widthFactor[0];
        yScalePtr = &BufSurfParamsTable_YUV[subSamplingType].heightFactor[0];
        *numSurfaces = BufSurfParamsTable_YUV[subSamplingType].numSurfaces;
        switch (bufAttrs.planeBitsPerPixels[0])
        {
        case 8:
            bytesPerPixelTable[0] = 1U;
            break;
        case 10:
        case 12:
        case 14:
        case 16:
            bytesPerPixelTable[0] = 2U;
            break;
        case 32:
            bytesPerPixelTable[0] = 4U;
            break;
        case 64:
            bytesPerPixelTable[0] = 8U;
            break;
        default:
            std::cerr << "ERROR: [GET_PARAMS] → Unsupported bits per pixel for YUV semi-planar: " << bufAttrs.planeBitsPerPixels[0] << std::endl;
            return NvSciError_NotSupported;
        }
        bytesPerPixelTable[1] = bytesPerPixelTable[0];
        bytesPerPixelTable[2] = bytesPerPixelTable[0];
        bytesPerPixelPtr = &bytesPerPixelTable[0];
    }
    else
    {
        std::cerr << "ERROR: [GET_PARAMS] → Unsupported plane format" << std::endl;
        std::cerr << "ERROR: [GET_PARAMS] →   - Plane count: " << bufAttrs.planeCount << std::endl;
        std::cerr << "ERROR: [GET_PARAMS] →   - Color format[0]: " << static_cast<uint32_t>(bufAttrs.planeColorFormats[0]) << std::endl;
        return NvSciError_NotSupported;
    }
    // **ASSIGN OUTPUT PARAMETERS**
    if (xScale)
    {
        *xScale = xScalePtr;
    }
    if (yScale)
    {
        *yScale = yScalePtr;
    }
    if (bytesPerPixel)
    {
        *bytesPerPixel = bytesPerPixelPtr;
    }
    std::cout << "SUCCESS: [GET_PARAMS] → Buffer parameters calculated:" << std::endl;
    std::cout << "SUCCESS: [GET_PARAMS] →   - Number of surfaces: " << *numSurfaces << std::endl;
    std::cout << "SUCCESS: [GET_PARAMS] →   - Packed YUV: " << (*isPackedYUV ? "YES" : "NO") << std::endl;
    std::cout << "SUCCESS: [GET_PARAMS] →   - Bytes per pixel[0]: " << bytesPerPixelPtr[0] << std::endl;
    return NvSciError_Success;
}

#endif
