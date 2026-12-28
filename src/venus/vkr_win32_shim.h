/*
 * Copyright 2026 Google LLC
 * SPDX-License-Identifier: MIT
 *
 * Helpers for Windows hosts.
 */

#ifndef VKR_WIN32_SHIM_H
#define VKR_WIN32_SHIM_H

#ifdef _WIN32

#include "vkr_common.h"

/*
 * Add extensions that the guest needs and the driver does not have to the driver's list.
 * vkr translates their structs and commands. Returns false if the driver lacks something
 * that vkr needs for that.
 */
bool
vkr_win32_add_extensions(VkExtensionProperties **exts, uint32_t *count);

/*
 * Replace the extensions from vkr_win32_add_extensions by those of the driver, and request
 * all queue families, the guest's first. Returns memory that info points into, to be freed
 * after use, or NULL.
 */
const char **
vkr_win32_fix_device_create_info(const struct vkr_physical_device *physical_dev,
                                 VkDeviceCreateInfo *info);

/*
 * Give the CPU away until *addr changes from value, for at most 40000 TSC ticks (10 to
 * 20us). Returns early at times, so callers must loop. Even a high-resolution timer
 * sleeps about 500us, longer than a whole frame, so this never sleeps on one.
 */
void
vkr_win32_relax(const volatile atomic_uint *addr, uint32_t value);

#endif /* _WIN32 */

#endif /* VKR_WIN32_SHIM_H */
