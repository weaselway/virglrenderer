/*
 * SPDX-License-Identifier: MIT
 */

#include "vkr_video.h"

#include "util/u_atomic.h"
#include "vn_protocol_renderer_device.h"

#include "vkr_physical_device.h"
#include "vkr_video_gen.h"

static void
vkr_dispatch_vkGetPhysicalDeviceVideoCapabilitiesKHR(
   UNUSED struct vn_dispatch_context *dispatch,
   struct vn_command_vkGetPhysicalDeviceVideoCapabilitiesKHR *args)
{
   struct vkr_physical_device *physical_dev =
      vkr_physical_device_from_handle(args->physicalDevice);
   struct vn_physical_device_proc_table *vk = &physical_dev->proc_table;

   vn_replace_vkGetPhysicalDeviceVideoCapabilitiesKHR_args_handle(args);
   args->ret = vk->GetPhysicalDeviceVideoCapabilitiesKHR(
      args->physicalDevice, args->pVideoProfile, args->pCapabilities);
}

static void
vkr_dispatch_vkGetPhysicalDeviceVideoFormatPropertiesKHR(
   UNUSED struct vn_dispatch_context *dispatch,
   struct vn_command_vkGetPhysicalDeviceVideoFormatPropertiesKHR *args)
{
   struct vkr_physical_device *physical_dev =
      vkr_physical_device_from_handle(args->physicalDevice);
   struct vn_physical_device_proc_table *vk = &physical_dev->proc_table;

   vn_replace_vkGetPhysicalDeviceVideoFormatPropertiesKHR_args_handle(args);

   VkVideoFormatPropertiesKHR *props = args->pVideoFormatProperties;
   const uint32_t count = props ? *args->pVideoFormatPropertyCount : 0;
   for (uint32_t i = 0; i < count; i++) {
      props[i].componentMapping = (VkComponentMapping){ 0 };
      props[i].imageCreateFlags = VK_IMAGE_CREATE_FLAG_BITS_MAX_ENUM;
   }

   args->ret = vk->GetPhysicalDeviceVideoFormatPropertiesKHR(
      args->physicalDevice, args->pVideoFormatInfo, args->pVideoFormatPropertyCount,
      props);

   for (uint32_t i = 0; i < count; i++) {
      if (props[i].imageCreateFlags != VK_IMAGE_CREATE_FLAG_BITS_MAX_ENUM)
         continue;
      props[i].imageCreateFlags = 0;
      if (args->ret < 0 || i >= *args->pVideoFormatPropertyCount)
         continue;

      /* Intel's Windows driver does not fill in imageCreateFlags and
       * componentMapping. Ask for the flags that views of a single plane need.
       */
      const VkPhysicalDeviceImageFormatInfo2 info = {
         .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_IMAGE_FORMAT_INFO_2,
         .pNext = args->pVideoFormatInfo->pNext,
         .format = props[i].format,
         .type = props[i].imageType,
         .tiling = props[i].imageTiling,
         .usage = props[i].imageUsageFlags,
         .flags = VK_IMAGE_CREATE_MUTABLE_FORMAT_BIT | VK_IMAGE_CREATE_EXTENDED_USAGE_BIT,
      };
      VkImageFormatProperties2 image_props = {
         .sType = VK_STRUCTURE_TYPE_IMAGE_FORMAT_PROPERTIES_2,
      };
      if (vk->GetPhysicalDeviceImageFormatProperties2(args->physicalDevice, &info,
                                                      &image_props) == VK_SUCCESS)
         props[i].imageCreateFlags = info.flags;
   }
}

void
vkr_video_session_unref(struct vkr_device *dev,
                        struct vkr_video_session_ref *ref,
                        bool destroy_vk)
{
   if (!p_atomic_dec_zero(&ref->refs))
      return;

   if (destroy_vk)
      dev->proc_table.DestroyVideoSessionKHR(dev->base.handle.device, ref->handle, NULL);
   free(ref);
}

static void
vkr_dispatch_vkCreateVideoSessionKHR(struct vn_dispatch_context *dispatch,
                                     struct vn_command_vkCreateVideoSessionKHR *args)
{
   struct vkr_video_session_ref *ref = malloc(sizeof(*ref));
   if (!ref) {
      args->ret = VK_ERROR_OUT_OF_HOST_MEMORY;
      return;
   }

   struct vkr_video_session *session =
      vkr_video_session_create_and_add(dispatch->data, args);
   if (!session) {
      free(ref);
      return;
   }

   ref->refs = 1;
   ref->handle = session->base.handle.video_session;
   session->ref = ref;
}

static void
vkr_dispatch_vkDestroyVideoSessionKHR(struct vn_dispatch_context *dispatch,
                                      struct vn_command_vkDestroyVideoSessionKHR *args)
{
   struct vkr_device *dev = vkr_device_from_handle(args->device);
   struct vkr_video_session *session = vkr_video_session_from_handle(args->videoSession);
   if (!session)
      return;

   vkr_video_session_unref(dev, session->ref, true);
   vkr_device_remove_object(dispatch->data, dev, &session->base);
}

static void
vkr_dispatch_vkGetVideoSessionMemoryRequirementsKHR(
   UNUSED struct vn_dispatch_context *dispatch,
   struct vn_command_vkGetVideoSessionMemoryRequirementsKHR *args)
{
   struct vkr_device *dev = vkr_device_from_handle(args->device);
   struct vn_device_proc_table *vk = &dev->proc_table;

   vn_replace_vkGetVideoSessionMemoryRequirementsKHR_args_handle(args);
   args->ret = vk->GetVideoSessionMemoryRequirementsKHR(args->device, args->videoSession,
                                                        args->pMemoryRequirementsCount,
                                                        args->pMemoryRequirements);
   if (args->ret < 0 || !args->pMemoryRequirements)
      return;

   for (uint32_t i = 0; i < *args->pMemoryRequirementsCount; i++) {
      vkr_physical_device_mem_type_spoof(
         dev->physical_device,
         &args->pMemoryRequirements[i].memoryRequirements.memoryTypeBits);
   }
}

static void
vkr_dispatch_vkBindVideoSessionMemoryKHR(
   UNUSED struct vn_dispatch_context *dispatch,
   struct vn_command_vkBindVideoSessionMemoryKHR *args)
{
   struct vkr_device *dev = vkr_device_from_handle(args->device);
   struct vn_device_proc_table *vk = &dev->proc_table;

   vn_replace_vkBindVideoSessionMemoryKHR_args_handle(args);
   args->ret = vk->BindVideoSessionMemoryKHR(args->device, args->videoSession,
                                             args->bindSessionMemoryInfoCount,
                                             args->pBindSessionMemoryInfos);
}

/* Intel's Windows driver copies the parameter sets, but not what they point
 * to: it reads the scaling lists again when it records a decode command. Keep
 * a copy of all of it for as long as the parameters object exists.
 */
static bool
vkr_video_params_data_add(struct vkr_video_params_data **list,
                          const void **ptr,
                          size_t size)
{
   if (!*ptr)
      return true;

   struct vkr_video_params_data *data = malloc(sizeof(*data) + size);
   if (!data)
      return false;

   memcpy(data->data, *ptr, size);
   *ptr = data->data;
   data->refs = 1;
   data->next = *list;
   *list = data;
   return true;
}

void
vkr_video_params_data_release(struct vkr_video_params_data *data)
{
   while (data && p_atomic_dec_zero(&data->refs)) {
      struct vkr_video_params_data *next = data->next;
      free(data);
      data = next;
   }
}

#define KEEP_ARRAY(ptr, count)                                                           \
   vkr_video_params_data_add(list, (const void **)&(ptr), sizeof(*(ptr)) * (count))
#define KEEP(ptr) KEEP_ARRAY(ptr, 1)

/* The parameter sets are in the decoder's temp memory, so they can be changed. */
static bool
vkr_video_params_data_add_h264(struct vkr_video_params_data **list,
                               const VkVideoDecodeH264SessionParametersAddInfoKHR *info)
{
   if (!info)
      return true;

   for (uint32_t i = 0; i < info->stdSPSCount; i++) {
      StdVideoH264SequenceParameterSet *sps =
         (StdVideoH264SequenceParameterSet *)&info->pStdSPSs[i];
      if (!KEEP_ARRAY(sps->pOffsetForRefFrame,
                      sps->num_ref_frames_in_pic_order_cnt_cycle) ||
          !KEEP(sps->pScalingLists) || !KEEP(sps->pSequenceParameterSetVui))
         return false;

      StdVideoH264SequenceParameterSetVui *vui =
         (StdVideoH264SequenceParameterSetVui *)sps->pSequenceParameterSetVui;
      if (vui && !KEEP(vui->pHrdParameters))
         return false;
   }

   for (uint32_t i = 0; i < info->stdPPSCount; i++) {
      StdVideoH264PictureParameterSet *pps =
         (StdVideoH264PictureParameterSet *)&info->pStdPPSs[i];
      if (!KEEP(pps->pScalingLists))
         return false;
   }

   return true;
}

/* pHrdParameters is always NULL here, see venus-protocol */
static bool
vkr_video_params_data_add_h265(struct vkr_video_params_data **list,
                               const VkVideoDecodeH265SessionParametersAddInfoKHR *info)
{
   if (!info)
      return true;

   for (uint32_t i = 0; i < info->stdVPSCount; i++) {
      StdVideoH265VideoParameterSet *vps =
         (StdVideoH265VideoParameterSet *)&info->pStdVPSs[i];
      if (!KEEP(vps->pDecPicBufMgr) || !KEEP(vps->pProfileTierLevel))
         return false;
   }

   for (uint32_t i = 0; i < info->stdSPSCount; i++) {
      StdVideoH265SequenceParameterSet *sps =
         (StdVideoH265SequenceParameterSet *)&info->pStdSPSs[i];
      if (!KEEP(sps->pProfileTierLevel) || !KEEP(sps->pDecPicBufMgr) ||
          !KEEP(sps->pScalingLists) ||
          !KEEP_ARRAY(sps->pShortTermRefPicSet, sps->num_short_term_ref_pic_sets) ||
          !KEEP(sps->pLongTermRefPicsSps) || !KEEP(sps->pSequenceParameterSetVui) ||
          !KEEP(sps->pPredictorPaletteEntries))
         return false;
   }

   for (uint32_t i = 0; i < info->stdPPSCount; i++) {
      StdVideoH265PictureParameterSet *pps =
         (StdVideoH265PictureParameterSet *)&info->pStdPPSs[i];
      if (!KEEP(pps->pScalingLists) || !KEEP(pps->pPredictorPaletteEntries))
         return false;
   }

   return true;
}

static void
vkr_dispatch_vkCreateVideoSessionParametersKHR(
   struct vn_dispatch_context *dispatch,
   struct vn_command_vkCreateVideoSessionParametersKHR *args)
{
   struct vkr_video_params_data *data = NULL;

   if (args->pCreateInfo->videoSessionParametersTemplate) {
      data = vkr_video_session_parameters_from_handle(
                args->pCreateInfo->videoSessionParametersTemplate)
                ->data;
      if (data)
         p_atomic_inc(&data->refs);
   }

   const VkVideoDecodeH264SessionParametersCreateInfoKHR *h264 = vkr_find_struct(
      args->pCreateInfo->pNext,
      VK_STRUCTURE_TYPE_VIDEO_DECODE_H264_SESSION_PARAMETERS_CREATE_INFO_KHR);
   const VkVideoDecodeH265SessionParametersCreateInfoKHR *h265 = vkr_find_struct(
      args->pCreateInfo->pNext,
      VK_STRUCTURE_TYPE_VIDEO_DECODE_H265_SESSION_PARAMETERS_CREATE_INFO_KHR);
   if ((h264 && !vkr_video_params_data_add_h264(&data, h264->pParametersAddInfo)) ||
       (h265 && !vkr_video_params_data_add_h265(&data, h265->pParametersAddInfo))) {
      vkr_video_params_data_release(data);
      args->ret = VK_ERROR_OUT_OF_HOST_MEMORY;
      return;
   }

   struct vkr_video_session_ref *session =
      vkr_video_session_from_handle(args->pCreateInfo->videoSession)->ref;
   struct vkr_video_session_parameters *params =
      vkr_video_session_parameters_create_and_add(dispatch->data, args);
   if (!params) {
      vkr_video_params_data_release(data);
      return;
   }
   p_atomic_inc(&session->refs);
   params->session = session;
   params->data = data;
}

static void
vkr_dispatch_vkUpdateVideoSessionParametersKHR(
   UNUSED struct vn_dispatch_context *dispatch,
   struct vn_command_vkUpdateVideoSessionParametersKHR *args)
{
   struct vkr_device *dev = vkr_device_from_handle(args->device);
   struct vn_device_proc_table *vk = &dev->proc_table;
   struct vkr_video_session_parameters *params =
      vkr_video_session_parameters_from_handle(args->videoSessionParameters);

   if (!vkr_video_params_data_add_h264(
          &params->data,
          vkr_find_struct(
             args->pUpdateInfo->pNext,
             VK_STRUCTURE_TYPE_VIDEO_DECODE_H264_SESSION_PARAMETERS_ADD_INFO_KHR)) ||
       !vkr_video_params_data_add_h265(
          &params->data,
          vkr_find_struct(
             args->pUpdateInfo->pNext,
             VK_STRUCTURE_TYPE_VIDEO_DECODE_H265_SESSION_PARAMETERS_ADD_INFO_KHR))) {
      args->ret = VK_ERROR_OUT_OF_HOST_MEMORY;
      return;
   }

   vn_replace_vkUpdateVideoSessionParametersKHR_args_handle(args);
   args->ret = vk->UpdateVideoSessionParametersKHR(
      args->device, args->videoSessionParameters, args->pUpdateInfo);
}

static void
vkr_dispatch_vkDestroyVideoSessionParametersKHR(
   struct vn_dispatch_context *dispatch,
   struct vn_command_vkDestroyVideoSessionParametersKHR *args)
{
   struct vkr_device *dev = vkr_device_from_handle(args->device);
   struct vkr_video_session_parameters *params =
      vkr_video_session_parameters_from_handle(args->videoSessionParameters);
   if (!params)
      return;
   struct vkr_video_session_ref *session = params->session;
   struct vkr_video_params_data *data = params->data;

   vkr_video_session_parameters_destroy_and_remove(dispatch->data, args);
   vkr_video_params_data_release(data);
   vkr_video_session_unref(dev, session, true);
}

void
vkr_context_init_video_dispatch(struct vkr_context *ctx)
{
   struct vn_dispatch_context *dispatch = &ctx->dispatch;

   dispatch->dispatch_vkGetPhysicalDeviceVideoCapabilitiesKHR =
      vkr_dispatch_vkGetPhysicalDeviceVideoCapabilitiesKHR;
   dispatch->dispatch_vkGetPhysicalDeviceVideoFormatPropertiesKHR =
      vkr_dispatch_vkGetPhysicalDeviceVideoFormatPropertiesKHR;
   dispatch->dispatch_vkCreateVideoSessionKHR = vkr_dispatch_vkCreateVideoSessionKHR;
   dispatch->dispatch_vkDestroyVideoSessionKHR = vkr_dispatch_vkDestroyVideoSessionKHR;
   dispatch->dispatch_vkGetVideoSessionMemoryRequirementsKHR =
      vkr_dispatch_vkGetVideoSessionMemoryRequirementsKHR;
   dispatch->dispatch_vkBindVideoSessionMemoryKHR =
      vkr_dispatch_vkBindVideoSessionMemoryKHR;
   dispatch->dispatch_vkCreateVideoSessionParametersKHR =
      vkr_dispatch_vkCreateVideoSessionParametersKHR;
   dispatch->dispatch_vkUpdateVideoSessionParametersKHR =
      vkr_dispatch_vkUpdateVideoSessionParametersKHR;
   dispatch->dispatch_vkDestroyVideoSessionParametersKHR =
      vkr_dispatch_vkDestroyVideoSessionParametersKHR;
}
