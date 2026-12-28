/*
 * Copyright 2026 Google LLC
 * SPDX-License-Identifier: MIT
 */

#ifdef _WIN32

#include "vkr_win32_shim.h"

#include <windows.h>
#include <immintrin.h>
#include <vulkan/vulkan_win32.h>

#include "vkr_device.h"
#include "vkr_physical_device.h"

__attribute__((target("waitpkg"))) static void
umwait(const volatile atomic_uint *addr, uint32_t value)
{
   _umonitor((void *)addr);
   if (atomic_load_explicit(addr, memory_order_acquire) == value)
      _umwait(0, __rdtsc() + 40000);
}

void
vkr_win32_relax(const volatile atomic_uint *addr, uint32_t value)
{
   if (__builtin_cpu_supports("waitpkg"))
      umwait(addr, value);
   thrd_yield();
}

static const struct {
   const char *guest;
   const char *host; /* used to implement it */
} vkr_win32_extensions[] = {
   { "VK_KHR_external_memory_fd", "VK_KHR_external_memory_win32" },
   { "VK_EXT_external_memory_dma_buf", "VK_EXT_external_memory_host" },
   { "VK_EXT_image_drm_format_modifier", "VK_EXT_external_memory_host" },
   { "VK_EXT_queue_family_foreign", "VK_EXT_external_memory_host" },
};

static bool
vkr_win32_find_extension(const VkExtensionProperties *exts, uint32_t count, const char *name)
{
   for (uint32_t i = 0; i < count; i++) {
      if (!strcmp(exts[i].extensionName, name))
         return true;
   }
   return false;
}

bool
vkr_win32_add_extensions(VkExtensionProperties **exts, uint32_t *count)
{
   const uint32_t host_count = *count;
   if (!vkr_win32_find_extension(*exts, host_count, "VK_KHR_external_memory_win32") ||
       !vkr_win32_find_extension(*exts, host_count, "VK_EXT_external_memory_host")) {
      vkr_log("the driver lacks VK_KHR_external_memory_win32 or "
              "VK_EXT_external_memory_host, both are needed");
      return false;
   }

   VkExtensionProperties *new_exts = realloc(
      *exts, (host_count + ARRAY_SIZE(vkr_win32_extensions)) * sizeof(*new_exts));
   if (!new_exts)
      return false;
   *exts = new_exts;

   for (uint32_t i = 0; i < ARRAY_SIZE(vkr_win32_extensions); i++) {
      const char *guest = vkr_win32_extensions[i].guest;
      if (vkr_win32_find_extension(new_exts, host_count, guest) ||
          !vkr_win32_find_extension(new_exts, host_count, vkr_win32_extensions[i].host))
         continue;
      /* the caller lowers the version to the one of the protocol */
      VkExtensionProperties *ext = &new_exts[(*count)++];
      *ext = (VkExtensionProperties){ .specVersion = UINT32_MAX };
      strcpy(ext->extensionName, guest);
   }
   return true;
}

static bool
vkr_win32_is_translated(const char *name)
{
   for (uint32_t i = 0; i < ARRAY_SIZE(vkr_win32_extensions); i++) {
      if (!strcmp(vkr_win32_extensions[i].guest, name))
         return true;
   }
   return false;
}

const char **
vkr_win32_fix_device_create_info(const struct vkr_physical_device *physical_dev,
                                 VkDeviceCreateInfo *info)
{
   static const float priority = 1.0f;
   const uint32_t family_count = physical_dev->queue_family_property_count;
   const uint32_t max_exts =
      info->enabledExtensionCount + ARRAY_SIZE(vkr_win32_extensions);
   const uint32_t max_queues = info->queueCreateInfoCount + family_count;

   /* one allocation for both arrays */
   const char **exts = malloc(max_exts * sizeof(*exts) +
                              max_queues * sizeof(*info->pQueueCreateInfos));
   if (!exts)
      return NULL;

   uint32_t ext_count = 0;
   for (uint32_t i = 0; i < info->enabledExtensionCount; i++) {
      const char *name = info->ppEnabledExtensionNames[i];
      /* Mesa does not remove the extensions for presenting, which it implements itself, if
       * the program did not enable VK_KHR_swapchain as well. ANGLE does that.
       */
      if (!vkr_win32_is_translated(name) &&
          vkr_win32_find_extension(physical_dev->extensions, physical_dev->extension_count,
                                   name))
         exts[ext_count++] = name;
   }
   for (uint32_t i = 0; i < ARRAY_SIZE(vkr_win32_extensions); i++) {
      const char *host = vkr_win32_extensions[i].host;
      bool found = !vkr_win32_find_extension(physical_dev->extensions,
                                             physical_dev->extension_count,
                                             vkr_win32_extensions[i].guest);
      for (uint32_t j = 0; j < ext_count && !found; j++)
         found = !strcmp(exts[j], host);
      if (!found)
         exts[ext_count++] = host;
   }

   /* The guest may create command pools for families that it has not requested. Intel's
    * driver does not tolerate that.
    */
   VkDeviceQueueCreateInfo *queues = (VkDeviceQueueCreateInfo *)(exts + max_exts);
   uint32_t queue_count = info->queueCreateInfoCount;
   memcpy(queues, info->pQueueCreateInfos, queue_count * sizeof(*queues));
   for (uint32_t family = 0; family < family_count; family++) {
      bool found = false;
      for (uint32_t i = 0; i < info->queueCreateInfoCount && !found; i++)
         found = queues[i].queueFamilyIndex == family;
      if (!found) {
         queues[queue_count++] = (VkDeviceQueueCreateInfo){
            .sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO,
            .queueFamilyIndex = family,
            .queueCount = 1,
            .pQueuePriorities = &priority,
         };
      }
   }

   info->ppEnabledExtensionNames = exts;
   info->enabledExtensionCount = ext_count;
   info->pQueueCreateInfos = queues;
   info->queueCreateInfoCount = queue_count;
   return exts;
}

#endif /* _WIN32 */
