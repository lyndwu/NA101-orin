/*
 * SPDX-FileCopyrightText: Copyright (c) 2024-2025 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
 * SPDX-License-Identifier: MIT
 *
 * Permission is hereby granted, free of charge, to any person obtaining a
 * copy of this software and associated documentation files (the "Software"),
 * to deal in the Software without restriction, including without limitation
 * the rights to use, copy, modify, merge, publish, distribute, sublicense,
 * and/or sell copies of the Software, and to permit persons to whom the
 * Software is furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in
 * all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL
 * THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING
 * FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER
 * DEALINGS IN THE SOFTWARE.
 */

#pragma once

#include <dlfcn.h>
#include "logger.h"
#include "nvbufsurface.h"
#include "nvbufsurftransform.h"
#include "common_video/include/video_frame_buffer.h"
#include "api/video/video_frame_buffer.h"
#include "api/video/i420_buffer.h"
#include "modules/video_coding/codecs/nvidia/NvVideoFrameBuffer.h"

#define DL_ERROR_EXIT  { char *dlsym_error = dlerror(); \
                            if (dlsym_error) { \
                            LOG(error) << "Cannot load symbol " <<  dlsym_error << endl; \
                            goto close_dl; } }

typedef int (*NvBufSurfaceCopy_t) (NvBufSurface *, NvBufSurface *);
typedef int (*NvBufSurfaceCreate_t) (NvBufSurface **, uint32_t, NvBufSurfaceCreateParams *);
typedef int (*NvBufSurfaceDestroy_t) (NvBufSurface *);
typedef int (*NvBufSurfaceFromFd_t) (int, void**);
typedef int (*NvBufSurfaceAllocate_t) (NvBufSurface **, uint32_t, NvBufSurfaceAllocateParams *);

typedef int (*NvBufSurfaceMap_t) (NvBufSurface *, int, int,  NvBufSurfaceMemMapFlags);
typedef int (*NvBufSurfaceSyncForCpu_t) (NvBufSurface *, int, int);
typedef int (*NvBufSurfaceUnMap_t) (NvBufSurface *, int, int);

typedef NvBufSurfTransform_Error (*NvBufSurfTransform_t) (NvBufSurface *, NvBufSurface *, NvBufSurfTransformParams);

class NvBufWrapper
{
    public:
        static NvBufWrapper* getInstance()
        {
            static NvBufWrapper _instance;
            return &_instance;
        }

        NvBufWrapper()
            : handle_nvbufsurface_utils (nullptr)
            , handle_nvbufsurfacetransform_utils (nullptr)
            , NvBufSurfaceCopy (nullptr)
            , NvBufSurfaceCreate (nullptr)
            , NvBufSurfaceDestroy (nullptr)
            , NvBufSurfaceFromFd (nullptr)
            , NvBufSurfaceAllocate(nullptr)
            , NvBufSurfaceMap(nullptr)
            , NvBufSurfaceSyncForCpu(nullptr)
            , NvBufSurfaceUnMap(nullptr)
            , NvBufSurfTransform (nullptr)
        {
            LOG(info) << __func__ << endl;
            handle_nvbufsurface_utils = dlopen("/usr/lib/aarch64-linux-gnu/tegra/libnvbufsurface.so", RTLD_LAZY);
            handle_nvbufsurfacetransform_utils = dlopen("/usr/lib/aarch64-linux-gnu/tegra/libnvbufsurftransform.so", RTLD_LAZY);
            if (handle_nvbufsurface_utils && handle_nvbufsurfacetransform_utils)
            {
                /* Surface core library functions */
                dlerror();
                NvBufSurfaceCopy = (NvBufSurfaceCopy_t) dlsym(handle_nvbufsurface_utils, "NvBufSurfaceCopy");
                DL_ERROR_EXIT
                NvBufSurfaceCreate = (NvBufSurfaceCreate_t) dlsym(handle_nvbufsurface_utils, "NvBufSurfaceCreate");
                DL_ERROR_EXIT
                NvBufSurfaceDestroy = (NvBufSurfaceDestroy_t) dlsym(handle_nvbufsurface_utils, "NvBufSurfaceDestroy");
                DL_ERROR_EXIT
                NvBufSurfaceFromFd = (NvBufSurfaceFromFd_t)  dlsym(handle_nvbufsurface_utils, "NvBufSurfaceFromFd");
                DL_ERROR_EXIT
                if (!(dlsym(handle_nvbufsurface_utils, "NvBufSurfaceAllocate")))
                {
                    NvBufSurfaceAllocate = (NvBufSurfaceAllocate_t)  dlsym(handle_nvbufsurface_utils, "NvBufSurfaceCreate");
                    DL_ERROR_EXIT
                }
                else
                {
                    NvBufSurfaceAllocate = (NvBufSurfaceAllocate_t)  dlsym(handle_nvbufsurface_utils, "NvBufSurfaceAllocate");
                    DL_ERROR_EXIT
                }

                NvBufSurfaceMap = (NvBufSurfaceMap_t)  dlsym(handle_nvbufsurface_utils, "NvBufSurfaceMap");
                DL_ERROR_EXIT
                NvBufSurfaceSyncForCpu = (NvBufSurfaceSyncForCpu_t)  dlsym(handle_nvbufsurface_utils, "NvBufSurfaceSyncForCpu");
                DL_ERROR_EXIT
                NvBufSurfaceUnMap = (NvBufSurfaceUnMap_t)  dlsym(handle_nvbufsurface_utils, "NvBufSurfaceUnMap");
                DL_ERROR_EXIT

                /* Surface transform library functions */
                dlerror();
                NvBufSurfTransform = (NvBufSurfTransform_t) dlsym(handle_nvbufsurfacetransform_utils, "NvBufSurfTransform");
                DL_ERROR_EXIT
            }
            LOG(info) << __func__ << "complete " << endl;
            return;

        close_dl:
                LOG(error) << "Error loading the plugins" << endl;
                if (handle_nvbufsurface_utils)  dlclose(handle_nvbufsurface_utils);
                if (handle_nvbufsurfacetransform_utils)  dlclose(handle_nvbufsurfacetransform_utils);
        }

        ~NvBufWrapper()
        {
            LOG(info) << "Destructor NvBufWrapper::~NvBufWrapper" << endl;
            if (handle_nvbufsurface_utils)  dlclose(handle_nvbufsurface_utils);
            if (handle_nvbufsurfacetransform_utils)  dlclose(handle_nvbufsurfacetransform_utils);
        }

        int createWebrtcBuffer(unsigned char *buffer, uint32_t sourceWidth, uint32_t sourceHeight,
                                uint32_t targetWidth, uint32_t targetHeight,
                                bool software_mode = false, int* fd = nullptr, bool *ret_transform = NULL)
        {
            int ret = 0;
            bool is_transformed_needed = false;
            is_transformed_needed = (targetWidth * targetHeight) < (sourceWidth * sourceHeight);

            if (ret_transform && *ret_transform == true)
            {
                is_transformed_needed = true;
            }
            if (is_transformed_needed)
            {
                NvBufSurfTransformRect *src_rect          = NULL;
                NvBufSurfTransformRect *dst_rect          = NULL;
                NvBufSurfaceCreateParams buf_params       = {0};
                NvBufSurfTransformParams transform_params = {0};
                NvBufSurface *op_surf                     = NULL;

                if (fd && *fd == -1)
                {
                    buf_params.width       = targetWidth;
                    buf_params.height      = targetHeight;
                    buf_params.memType     = NVBUF_MEM_DEFAULT;
                    buf_params.colorFormat = NVBUF_COLOR_FORMAT_NV12;
                    int status = NvBufSurfaceCreate(&op_surf, 1, &buf_params);
                    if (status < 0)
                    {
                        LOG(error) << "Failed to create surface" << endl;
                        ret = -1;
                        return ret;
                    }
                }
                else
                {
                    int status = -1;
                    if (fd)
                    {
                        status = NvBufSurfaceFromFd (*fd, (void**)(&op_surf));
                        if (status < 0)
                        {
                            LOG(error) << "Failed to get surface from fd =" << *fd << endl;
                            ret = -1;
                            return ret;
                        }
                    }
                }
                src_rect = (NvBufSurfTransformRect*)calloc (1, sizeof(NvBufSurfTransformRect));
                dst_rect = (NvBufSurfTransformRect*)calloc (1, sizeof(NvBufSurfTransformRect));

                src_rect->top    = 0;
                src_rect->left   = 0;
                src_rect->width  = sourceWidth;
                src_rect->height = sourceHeight;
                dst_rect->top    = 0;
                dst_rect->left   = 0;
                dst_rect->width  = targetWidth;
                dst_rect->height = targetHeight;

                transform_params.src_rect = src_rect;
                transform_params.dst_rect = dst_rect;

                transform_params.transform_flag   = NVBUFSURF_TRANSFORM_FILTER;
                transform_params.transform_flip   = NvBufSurfTransform_None;
                transform_params.transform_filter = NvBufSurfTransformInter_Default;

                NvBufSurfTransform_Error transform_error = NvBufSurfTransform ((NvBufSurface*)buffer, op_surf, transform_params);
                if (transform_error != NvBufSurfTransformError_Success)
                {
                    LOG(error) << "Failed to Transform" << endl;
                    int status = NvBufSurfaceDestroy(op_surf);
                    if (status < 0)
                    {
                        LOG(error) << "Failed to destroy surface" << endl;
                    }
                    free (src_rect);
                    free (dst_rect);
                    ret = -1;
                    return ret;
                }
                if (fd && *fd)
                {
                    *fd = op_surf->surfaceList->bufferDesc;
                }
                if (ret_transform)
                {
                    *ret_transform = is_transformed_needed;
                }
                free (src_rect);
                free (dst_rect);
            }
            else
            {
                if (fd)
                {
                    *fd = ((NvBufSurface*)buffer)->surfaceList->bufferDesc;
                }
                if (ret_transform)
                {
                    *ret_transform = is_transformed_needed;
                }
            }
            return ret;
        }

        void destroyFd(int fd)
        {
            NvBufSurface *nvbuf_surf = 0;
            int status = -1;
            status = NvBufSurfaceFromFd (fd, (void**)(&nvbuf_surf));
            if (status < 0)
            {
                LOG(error) << "Failed to get surface from fd =" << fd << endl;
            }
            else
            {
                status = NvBufSurfaceDestroy(nvbuf_surf);
                if (status < 0)
                {
                    LOG(error) << "Failed to destroy surface" << endl;
                }
            }
        }

        int mapSurface(int fd, NvBufSurfaceMemMapFlags flags)
        {
            NvBufSurface *nvbuf_surf = NULL;
            int status = 0;
            uint32_t i = 0;

            status = NvBufSurfaceFromFd(fd, (void**)(&nvbuf_surf));
            if (status < 0)
            {
                LOG(error) << "Failed to map surface" << endl;
                return -1;
            }
            if (nvbuf_surf->memType != NVBUF_MEM_CUDA_DEVICE)
            {
                for (i = 0; i <  nvbuf_surf->surfaceList[0].planeParams.num_planes; i++)
                {
                    status = NvBufSurfaceMap(nvbuf_surf, 0, i, flags);
                    if (status < 0)
                    {
                        LOG(error) << "Failed to map surface" << endl;
                        return -1;
                    }
                }
            }
            return 0;
        }

        void *getMappedAddr(int fd, uint32_t plane)
        {
            NvBufSurface *nvbuf_surf = NULL;
            int status = 0;
            status = NvBufSurfaceFromFd(fd, (void**)(&nvbuf_surf));
            if (status < 0)
            {
                LOG(error) << "Failed to get surface from fd =" << fd << endl;
                return NULL;
            }
            return nvbuf_surf->surfaceList[0].mappedAddr.addr[plane];
        }

        int createSurface (NvBufSurface **surf, uint32_t batchSize, NvBufSurfaceCreateParams *params)
        {
            int status = NvBufSurfaceCreate(surf, 1, params);
            if (status < 0)
            {
                LOG(error) << "Failed to create surface" << endl;
                return -1;
            }
            return 0;
        }

    private:
        void* handle_nvbufsurface_utils;
        void* handle_nvbufsurfacetransform_utils;

        NvBufSurfaceCopy_t NvBufSurfaceCopy;
        NvBufSurfaceCreate_t NvBufSurfaceCreate;
        NvBufSurfaceDestroy_t NvBufSurfaceDestroy;
        NvBufSurfaceFromFd_t NvBufSurfaceFromFd;
        NvBufSurfaceAllocate_t NvBufSurfaceAllocate;

        NvBufSurfaceMap_t NvBufSurfaceMap;
        NvBufSurfaceSyncForCpu_t NvBufSurfaceSyncForCpu;
        NvBufSurfaceUnMap_t NvBufSurfaceUnMap;

        NvBufSurfTransform_t NvBufSurfTransform;
};
