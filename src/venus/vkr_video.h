/*
 * SPDX-License-Identifier: MIT
 */

#ifndef VKR_VIDEO_H
#define VKR_VIDEO_H

#include "vkr_common.h"

/* Intel's Windows driver crashes when session parameters are destroyed after
 * their session, so the parameters keep the driver's session alive.
 */
struct vkr_video_session_ref {
   int refs;
   VkVideoSessionKHR handle;
};

struct vkr_video_session {
   struct vkr_object base;

   struct vkr_video_session_ref *ref;
};
VKR_DEFINE_OBJECT_CAST(video_session, VK_OBJECT_TYPE_VIDEO_SESSION_KHR, VkVideoSessionKHR)

/* a copy of data that the driver may still point to */
struct vkr_video_params_data {
   int refs;
   struct vkr_video_params_data *next;
   uint64_t data[];
};

struct vkr_video_session_parameters {
   struct vkr_object base;

   struct vkr_video_session_ref *session;
   struct vkr_video_params_data *data;
};
VKR_DEFINE_OBJECT_CAST(video_session_parameters,
                       VK_OBJECT_TYPE_VIDEO_SESSION_PARAMETERS_KHR,
                       VkVideoSessionParametersKHR)

void
vkr_video_session_unref(struct vkr_device *dev,
                        struct vkr_video_session_ref *ref,
                        bool destroy_vk);

void
vkr_video_params_data_release(struct vkr_video_params_data *data);

void
vkr_context_init_video_dispatch(struct vkr_context *ctx);

#endif /* VKR_VIDEO_H */
