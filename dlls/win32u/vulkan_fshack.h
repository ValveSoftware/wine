/*
 * Fullscreen Vulkan presentation helpers
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2.1 of the License, or (at your option) any later version.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Lesser General Public License for more details.
 */

static inline BOOL fs_hack_queue_eligible( const VkSwapchainCreateInfoKHR *info, uint32_t family, VkQueueFlags flags )
{
    if (!(flags & (VK_QUEUE_GRAPHICS_BIT | VK_QUEUE_COMPUTE_BIT))) return FALSE;
    if (info->imageSharingMode != VK_SHARING_MODE_CONCURRENT) return TRUE;
    for (uint32_t i = 0; i < info->queueFamilyIndexCount; ++i)
        if (info->pQueueFamilyIndices[i] == family) return TRUE;
    return FALSE;
}

static inline VkImageUsageFlags fs_hack_choose_usage( VkImageUsageFlags supported, VkFormatFeatureFlags2 format,
                                                      VkQueueFlags common, VkQueueFlags any )
{
    /* Every eligible queue must support graphics before replacing the legacy
     * blit. In mixed families, retain the original compute-capable queues. */
    if (any && (common & VK_QUEUE_GRAPHICS_BIT) &&
        (supported & VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT) && (format & VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT))
        return VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
    /* BGRA8 is outside the legacy formatless-storage list. Require the
     * per-format write capability in addition to storage usage. */
    if ((any & VK_QUEUE_COMPUTE_BIT) && (supported & VK_IMAGE_USAGE_STORAGE_BIT) &&
        (format & VK_FORMAT_FEATURE_2_STORAGE_IMAGE_BIT) && (format & VK_FORMAT_FEATURE_2_STORAGE_WRITE_WITHOUT_FORMAT_BIT))
        return VK_IMAGE_USAGE_STORAGE_BIT;
    return 0;
}

static inline BOOL fs_hack_has_native_extent( const VkSurfaceCapabilitiesKHR *caps )
{
    return caps->currentExtent.width != UINT32_MAX && caps->currentExtent.height != UINT32_MAX;
}

static inline BOOL fs_hack_geometry_extent_supported( const SIZE *extent, const VkSurfaceCapabilitiesKHR *caps )
{
    uint32_t width = extent->cx, height = extent->cy;

    return width >= caps->minImageExtent.width && width <= caps->maxImageExtent.width &&
           height >= caps->minImageExtent.height && height <= caps->maxImageExtent.height &&
           caps->currentExtent.width == width && caps->currentExtent.height == height;
}

static inline BOOL fs_hack_geometry_matches( const SIZE *size, const RECT *dst, const VkExtent2D *extent, const RECT *old_dst )
{
    return size->cx == extent->width && size->cy == extent->height &&
           dst->left == old_dst->left && dst->top == old_dst->top &&
           dst->right == old_dst->right && dst->bottom == old_dst->bottom;
}

static inline void fs_hack_clip_rect( const RECT *dst, const VkExtent2D *extent, RECT *clip )
{
    LONG width = extent->width, height = extent->height;

    clip->left = min( max( dst->left, 0 ), width );
    clip->top = min( max( dst->top, 0 ), height );
    clip->right = min( max( dst->right, clip->left ), width );
    clip->bottom = min( max( dst->bottom, clip->top ), height );
}
