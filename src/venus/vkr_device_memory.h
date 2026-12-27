/*
 * Copyright 2020 Google LLC
 * SPDX-License-Identifier: MIT
 */

#ifndef VKR_DEVICE_MEMORY_H
#define VKR_DEVICE_MEMORY_H

#include "vkr_common.h"

struct gbm_bo;
struct vkr_shm;

struct vkr_device_memory {
   struct vkr_object base;

   struct vkr_device *device;

   bool might_export_to_share;

   uint32_t property_flags;
   uint32_t valid_fd_types;

   /* gbm bo backing non-external mappable memory */
   struct gbm_bo *gbm_bo;

   /* udmabuf backing non-external mappable memory */
   int udmabuf_fd;

#ifdef _WIN32
   /* pool memory behind this allocation, NULL if the driver allocated it */
   struct wk_block *block;
   /* the ID3D12Resource behind this allocation, for the memory of a scanout image */
   void *texture;
#endif

   /* shm imported as host memory when the host cannot export an fd */
   struct vkr_shm *shm;

   /* Android AHB backing unmappable WSI shared memory */
   struct AHardwareBuffer *ahb;

   uint64_t allocation_size;
   uint32_t memory_type_index;

   bool exported;
};
VKR_DEFINE_OBJECT_CAST(device_memory, VK_OBJECT_TYPE_DEVICE_MEMORY, VkDeviceMemory)

void
vkr_context_init_device_memory_dispatch(struct vkr_context *ctx);

void
vkr_device_memory_release(struct vkr_device_memory *mem);

bool
vkr_device_memory_export_blob(struct vkr_device_memory *mem,
                              uint64_t blob_size,
                              uint32_t blob_flags,
#ifdef _WIN32
                              uint32_t res_id,
#endif
                              struct virgl_context_blob *out_blob);

#endif /* VKR_DEVICE_MEMORY_H */
