/* GStreamer
 * Copyright (C) 2017 YouView TV Ltd
 *  Author: George Kiagiadakis <george.Kiagiadakis@collabora.com>
 *
 * Copyright (c) 2024, NVIDIA CORPORATION. All rights reserved.
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Library General Public
 * License as published by the Free Software Foundation; either
 * version 2 of the License, or (at your option) any later version.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Library General Public License for more details.
 *
 * You should have received a copy of the GNU Library General Public
 * License along with this library; if not, write to the
 * Free Software Foundation, Inc., 51 Franklin Street, Suite 500,
 * Boston, MA 02110-1335, USA.
 */

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "gstipcpipelineelements.h"

#ifdef HAVE_IPC_TARGET_NV
/* Name of package */
#define PACKAGE "gstreamer-nvipcpipeline-plugin"
/* Define to the full name of this package. */
#define PACKAGE_NAME "GStreamer nvipcpipeline Plugin"
/* Define to the full name and version of this package. */
#define PACKAGE_STRING "GStreamer nvipcpipeline"
/* Information about the purpose of the plugin. */
#define PACKAGE_DESCRIPTION "Nvidia IPC sink & IPC source"
/* Define to the home page for this package. */
#define GST_PACKAGE_ORIGIN "http://nvidia.com/"
/* Define under which licence the package has been released */
#define PACKAGE_LICENSE "Proprietary"
/* Version number of package */
#define VERSION "0.0.1"
#endif

static gboolean
plugin_init (GstPlugin * plugin)
{
  GST_ELEMENT_REGISTER (ipcpipelinesrc, plugin);
  GST_ELEMENT_REGISTER (ipcpipelinesink, plugin);
  GST_ELEMENT_REGISTER (ipcslavepipeline, plugin);

  return TRUE;
}

GST_PLUGIN_DEFINE (GST_VERSION_MAJOR,
    GST_VERSION_MINOR,
#ifdef HAVE_IPC_TARGET_NV
    nvipcpipeline,
#else
    ipcpipeline,
#endif
    "plugin for inter-process pipeline communication",
    plugin_init, VERSION, "LGPL", PACKAGE_NAME, GST_PACKAGE_ORIGIN)
