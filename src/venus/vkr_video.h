/*
 * SPDX-License-Identifier: MIT
 */

#ifndef VKR_VIDEO_H
#define VKR_VIDEO_H

#include "vkr_common.h"

struct vkr_video_session {
   struct vkr_object base;
};
VKR_DEFINE_OBJECT_CAST(video_session, VK_OBJECT_TYPE_VIDEO_SESSION_KHR, VkVideoSessionKHR)

struct vkr_video_session_parameters {
   struct vkr_object base;
};
VKR_DEFINE_OBJECT_CAST(video_session_parameters,
                       VK_OBJECT_TYPE_VIDEO_SESSION_PARAMETERS_KHR,
                       VkVideoSessionParametersKHR)

void
vkr_context_init_video_dispatch(struct vkr_context *ctx);

#endif /* VKR_VIDEO_H */
