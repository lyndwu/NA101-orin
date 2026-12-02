/*
 * GStreamer Android Video Platform Wrapper
 * Copyright (C) 2012 Collabora Ltd.
 *   @author: Reynaldo H. Verdejo Pinochet <reynaldo@collabora.com>
 * Copyright (c) 2014-2024, NVIDIA CORPORATION.  All rights reserved.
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
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING
 * FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER
 * DEALINGS IN THE SOFTWARE.
 */

#ifdef HAVE_CONFIG_H
#  include <config.h>
#endif

#if defined (USE_EGL_RPI) && defined(__GNUC__)
#ifndef __VCCOREVER__
#define __VCCOREVER__ 0x04000000
#endif

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wredundant-decls"
#pragma GCC optimize ("gnu89-inline")
#endif

#define EGL_EGLEXT_PROTOTYPES
#define GL_GLEXT_PROTOTYPES
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES2/gl2.h>
#include <GLES2/gl2ext.h>

#if defined (USE_EGL_RPI) && defined(__GNUC__)
#pragma GCC reset_options
#pragma GCC diagnostic pop
#endif

#include <string.h>

#include <gst/gst.h>
#include "video_platform_wrapper.h"

GST_DEBUG_CATEGORY_STATIC (eglgles_platform_wrapper);
#define GST_CAT_DEFAULT eglgles_platform_wrapper

/* XXX: Likely to be removed */
gboolean
platform_wrapper_init (void)
{
  GST_DEBUG_CATEGORY_INIT (eglgles_platform_wrapper,
      "eglglessink-platform", 0,
      "Platform dependent native-window utility routines for EglGles");
  return TRUE;
}

#ifdef USE_EGL_X11
#include <X11/Xlib.h>
#include <X11/Xutil.h>

EGLNativeWindowType
platform_create_native_window_x11 (Display* display, gint x, gint y, gint width, gint height,
                                   EGLint visual_id, gpointer * window_data)
{
  Window w;
  int s;
  X11WindowData *data;
  const gchar *app_name;
  XSizeHints hints = {0};
  hints.flags = PPosition;
  hints.x = x;
  hints.y = y;

  if (display == NULL) {
    GST_ERROR ("No X11 display provided");
    return (EGLNativeWindowType) 0;
  }

  s = DefaultScreen(display);

  // Default values that will be used if no specific visual is requested
  Visual *visual = DefaultVisual(display, s);
  int depth = DefaultDepth(display, s);
  Colormap colormap = DefaultColormap(display, s);
  unsigned long valuemask = 0;
  XSetWindowAttributes attr = {0};

  // Try to use the specific visual if provided
  if (visual_id != 0) {
    XVisualInfo vi_template;
    vi_template.visualid = visual_id;
    int num_visuals;
    XVisualInfo *vi = XGetVisualInfo(display, VisualIDMask, &vi_template, &num_visuals);

    if (vi && num_visuals > 0) {
      GST_DEBUG ("Found matching visual with ID: 0x%lx, depth: %d",
                 (unsigned long)vi->visualid, vi->depth);

      visual = vi->visual;
      depth = vi->depth;

      // Create a colormap for this visual
      colormap = XCreateColormap(display, RootWindow(display, s), visual, AllocNone);

      // Set up window attributes
      attr.colormap = colormap;
      attr.border_pixel = 0;
      attr.background_pixel = 0;
      valuemask = CWColormap | CWBorderPixel | CWBackPixel;

      XFree(vi);
    } else {
      // If a specific visual was requested but not found, we should fail
      GST_ERROR ("Could not find matching visual for ID: 0x%lx",
             (unsigned long)visual_id);
      return (EGLNativeWindowType) 0;  // Return failure instead of falling back
    }
  } else {
    GST_DEBUG ("No specific visual requested, using default visual");
  }

  // Create the window with the selected visual
  GST_DEBUG ("Creating X window with visual %p, depth %d", visual, depth);

  // Create window using the appropriate method based on whether we have custom visual attributes
  if (valuemask || (visual_id == 0)) {
    // Create window with specific visual or default visual when none requested
    w = XCreateWindow(display,
                      RootWindow(display, s),
                      hints.x, hints.y,
                      width, height,
                      0,  // border width
                      depth,
                      InputOutput,
                      visual,
                      valuemask,
                      &attr);
  } else {
    // Don't fallback to simple window - just fail if no specific visual
    GST_ERROR ("No specific visual attributes available, cannot create window");
    return (EGLNativeWindowType) 0;
  }

  /* Prevent X from redrawing the background on ConfigureNotify.
     Otherwise flickering is observed when resizing the window. */
  XSetWindowBackgroundPixmap(display, w, None);

  /* set application name as a title */
  app_name = g_get_application_name();
  if (!app_name)
    app_name = "eglglessink";
  XStoreName(display, w, app_name);

  XSetNormalHints(display, w, &hints);
  XMapWindow(display, w);

  Atom wmDeleteMessage = XInternAtom(display, "WM_DELETE_WINDOW", False);
  if (wmDeleteMessage != None) {
    XSetWMProtocols(display, w, &wmDeleteMessage, 1);
  }

  XFlush(display);

  *window_data = data = g_slice_new0(X11WindowData);
  data->display = display;

  GST_DEBUG ("Created X window: %lu", (unsigned long)w);
  return (EGLNativeWindowType) w;
}

gboolean
platform_destroy_native_window_x11 (EGLNativeDisplayType display,
    EGLNativeWindowType window, gpointer * window_data)
{
  X11WindowData *data = *window_data;

  /* XXX: Should proly catch BadWindow */
  XDestroyWindow (data->display, (Window) window);
  XSync (data->display, FALSE);

  g_slice_free (X11WindowData, data);
  *window_data = NULL;
  return TRUE;
}

void* platform_initialize_display_x11(void)
{
  Display* xdisplay;

  xdisplay = XOpenDisplay(NULL);

  if (!xdisplay) {
    GST_ERROR ("Failed to open X display");
    return NULL;
  }

  return xdisplay;
}

void platform_destroy_display_x11(void* display)
{
  XCloseDisplay((Display*)display);
}
#endif

#if USE_EGL_WAYLAND

WaylandDisplay *wayland_display;
volatile gint instance_count = 0;
volatile gint render_count = 0;

static void presentation_handle_clock_id (void *data, struct wp_presentation *presentation, uint32_t clk_id)
{
  wayland_display->clock_id = clk_id;
};

static struct wp_presentation_listener presentation_listener = {
  presentation_handle_clock_id
};

static void xdg_surface_configure (void *data, struct xdg_surface *xdg_surface, uint32_t serial)
{
  xdg_surface_ack_configure (xdg_surface, serial);
}

static struct xdg_surface_listener xdg_surface_listener = {
  xdg_surface_configure,
};

static void xdg_toplevel_configure (void *data, struct xdg_toplevel *xdg_toplevel,
    int32_t width, int32_t height, struct wl_array *states)
{
  /* Not handling configure events for now, but listener is required */
}

static void xdg_toplevel_close (void *data, struct xdg_toplevel *xdg_toplevel)
{
  /* Not handling close events for now, but listener is required */
}

static struct xdg_toplevel_listener xdg_toplevel_listener = {
  xdg_toplevel_configure,
  xdg_toplevel_close,
};

void global_registry_handler (void *data, struct wl_registry *registry, uint32_t id,
                              const char *interface, uint32_t version);
void global_registry_remover (void *data, struct wl_registry *registry, uint32_t id);

void global_registry_handler (void *data, struct wl_registry *registry, uint32_t id,
                                const char *interface, uint32_t version)
{
  if (strcmp (interface, "wl_compositor") == 0) {
    wayland_display->compositor = wl_registry_bind (registry,
                                    id,
                                    &wl_compositor_interface,
                                    1);
  }
  else if (strcmp (interface, "xdg_wm_base") == 0) {
    wayland_display->xdg_wm_base = wl_registry_bind (registry, id,
                              &xdg_wm_base_interface, 1);
  }
  else if (strcmp (interface, "wl_shell") == 0) {
    wayland_display->shell = wl_registry_bind (registry, id,
                              &wl_shell_interface, 1);
  }
  else if (strcmp (interface, wp_presentation_interface.name) == 0) {
    wayland_display->presentation = wl_registry_bind (registry, id,
            &wp_presentation_interface, 1);
    wp_presentation_add_listener (wayland_display->presentation,
        &presentation_listener, NULL);
  }
  else if (strcmp (interface, "ivi_application") == 0) {
    wayland_display->ivi_application = wl_registry_bind (registry, id,
        &ivi_application_interface, 1);
  }
}

void global_registry_remover (void *data, struct wl_registry *registry, uint32_t id)
{
}

const struct wl_registry_listener registry_listener = {
  global_registry_handler,
  global_registry_remover
};

EGLNativeDisplayType platform_initialize_display_wayland (void)
{
  wayland_display = g_slice_new0 (WaylandDisplay);
  wayland_display->display = wl_display_connect (NULL);
  if (wayland_display->display == NULL) {
    GST_ERROR ("Can't connect to display");
    return NULL;
  }

  wayland_display->registry = wl_display_get_registry (wayland_display->display);

  wl_registry_add_listener (wayland_display->registry, &registry_listener, NULL);

  wl_display_dispatch (wayland_display->display);
  wl_display_roundtrip (wayland_display->display);

  if (wayland_display->compositor == NULL ||
          (wayland_display->xdg_wm_base == NULL && wayland_display->shell == NULL && wayland_display->ivi_application == NULL)) {
    GST_ERROR ("Can't find compositor or shell");
    return NULL;
  }

  return (EGLNativeDisplayType) wayland_display->display;
}

EGLNativeWindowType
platform_create_native_window_wayland (gint x, gint y, gint width, gint height, guint ivisurf_id, gpointer * window_data)
{
  WaylandWindowData *data;
  *window_data = data = g_slice_new0 (WaylandWindowData);

  data->surface = wl_compositor_create_surface (wayland_display->compositor);
  if (data->surface == NULL) {
    GST_ERROR ("Can't create surface");
    return (EGLNativeWindowType) 0;
  }

  if (wayland_display->ivi_application){
    data->ivi_surface = ivi_application_surface_create (wayland_display->ivi_application,
        ivisurf_id, data->surface);
  }
  else if (wayland_display->xdg_wm_base) {
    data->xdg_surface = xdg_wm_base_get_xdg_surface (wayland_display->xdg_wm_base, data->surface);
    xdg_surface_add_listener (data->xdg_surface, &xdg_surface_listener, NULL);
    data->xdg_toplevel = xdg_surface_get_toplevel (data->xdg_surface);
    xdg_toplevel_add_listener (data->xdg_toplevel, &xdg_toplevel_listener, NULL);
    xdg_toplevel_set_title (data->xdg_toplevel, "eglglessink");
    wl_surface_commit (data->surface);
    /* Wait for the configure event before proceeding */
    wl_display_roundtrip (wayland_display->display);
  }
  else if (wayland_display->shell) {
    data->shell_surface = wl_shell_get_shell_surface (wayland_display->shell, data->surface);
    wl_shell_surface_set_toplevel (data->shell_surface);
  }
  else {
    GST_ERROR ("No shell protocol available");
    return (EGLNativeWindowType) 0;
  }

  data->egl_window = wl_egl_window_create (data->surface, width, height);

  g_atomic_int_add(&instance_count, 1);

  return (EGLNativeWindowType) data->egl_window;
}

gboolean platform_destroy_display_wayland (void)
{
  if (g_atomic_int_compare_and_exchange(&instance_count, 0, 0)) {
    if (wayland_display->compositor) {
      wl_compositor_destroy (wayland_display->compositor);
      wayland_display->compositor = NULL;
    }
    if (wayland_display->shell) {
      wayland_display->shell = NULL;
    }
    if (wayland_display->xdg_wm_base) {
      xdg_wm_base_destroy (wayland_display->xdg_wm_base);
      wayland_display->xdg_wm_base = NULL;
    }
    if (wayland_display->presentation) {
      wayland_display->presentation = NULL;
    }
    if (wayland_display->ivi_application) {
      ivi_application_destroy (wayland_display->ivi_application);
      wayland_display->ivi_application = NULL;
    }
    if (wayland_display->registry) {
      wl_registry_destroy (wayland_display->registry);
      wayland_display->registry = NULL;
    }
    if (wayland_display->display) {
      wl_display_flush (wayland_display->display);
      wl_display_disconnect (wayland_display->display);
      wayland_display->display = NULL;
    }

    return TRUE;
  }
  return FALSE;
}

typedef struct {
  GstBuffer *buf;
  struct timespec tv;
} Feedback;


static void
timespec_from_proto(struct timespec *a, uint32_t tv_sec_hi,
    uint32_t tv_sec_lo, uint32_t tv_nsec)
{
  a->tv_sec = ((uint64_t)tv_sec_hi << 32) + tv_sec_lo;
  a->tv_nsec = tv_nsec;
}

static int
timespec_diff_to_usec(const struct timespec *a, const struct timespec *b)
{
  time_t secs = a->tv_sec - b->tv_sec;
  long nsec = a->tv_nsec - b->tv_nsec;

  return secs * 1000000 + nsec / 1000;
}

static void
feedback_sync_output(void *data,
    struct wp_presentation_feedback *presentation_feedback,
    struct wl_output *output)
{
  /* not interested */
}

static void
feedback_presented(void *data,
           struct wp_presentation_feedback *presentation_feedback,
           uint32_t tv_sec_hi,
           uint32_t tv_sec_lo,
           uint32_t tv_nsec,
           uint32_t refresh_nsec,
           uint32_t seq_hi,
           uint32_t seq_lo,
           uint32_t flags)
{
  Feedback *feedback = data;
  GstBuffer *buf = feedback->buf;

  struct timespec present_tv;
  timespec_from_proto (&present_tv, tv_sec_hi, tv_sec_lo, tv_nsec);
  double latency_ms = timespec_diff_to_usec (&present_tv, &feedback->tv) / 1000.0;
  GST_DEBUG ("buffer PTS %lu is flipped, latency %.2f ms", buf->pts, latency_ms);
  g_slice_free(Feedback, feedback);
}

static void
feedback_discarded(void *data,
    struct wp_presentation_feedback *presentation_feedback)
{
  /* not interested */
}

static struct wp_presentation_feedback_listener feedback_listener = {
  feedback_sync_output,
  feedback_presented,
  feedback_discarded
};

gboolean register_presentation_feedback(gpointer * window_data, GstBuffer * buf)
{
  WaylandWindowData *data = *window_data;
  Feedback *feedback = g_slice_new0(Feedback);
  feedback->buf = buf;
  clock_gettime(wayland_display->clock_id, &feedback->tv);
  struct wp_presentation_feedback *presentation_feedback = wp_presentation_feedback (wayland_display->presentation,
      data->surface);
  wp_presentation_feedback_add_listener (presentation_feedback, &feedback_listener, feedback);

  if (render_count < 1) {
      wl_display_flush (wayland_display->display);
  }
  else {
      wl_display_dispatch (wayland_display->display);
      wl_display_roundtrip (wayland_display->display);
  }

  g_atomic_int_add(&render_count, 1);
  return TRUE;
}

gboolean platform_destroy_native_window_wayland (EGLNativeDisplayType display,
    EGLNativeWindowType window, gpointer * window_data)
{
  WaylandWindowData *data = *window_data;

  if (data->egl_window) {
    data->egl_window = NULL;
  }

  if (data->shell_surface) {
    data->shell_surface = NULL;
  }

  if (data->xdg_toplevel) {
    xdg_toplevel_destroy (data->xdg_toplevel);
    data->xdg_toplevel = NULL;
  }

  if (data->xdg_surface) {
    xdg_surface_destroy (data->xdg_surface);
    data->xdg_surface = NULL;
  }

  if (data->surface) {
    data->surface = NULL;
  }

  g_atomic_int_add(&instance_count, -1);

  return TRUE;
}

#endif


#ifdef USE_EGL_MALI_FB
#include <EGL/fbdev_window.h>

EGLNativeWindowType
platform_create_native_window (gint x, gint y, gint width, gint height, gpointer * window_data)
{
  fbdev_window *w = g_slice_new0 (fbdev_window);

  w->width = width;
  w->height = height;

  return (EGLNativeWindowType) w;
}

gboolean
platform_destroy_native_window (EGLNativeDisplayType display,
    EGLNativeWindowType window, gpointer * window_data)
{
  g_slice_free (fbdev_window, ((fbdev_window *) window));

  return TRUE;
}

/* FIXME: Move to gst-libs/gst/egl */
#if 0
#include <mali_egl_image.h>
#include <ump/ump.h>
#include <ump/ump_ref_drv.h>
#include <gst/video/video.h>
static gpointer
eglimage_map (GstMemory * gmem, gsize maxsize, GstMapFlags flags)
{
  GstEGLImageMemory *mem;
  gint i;

  g_return_val_if_fail (strcmp (gmem->allocator->mem_type,
          GST_EGL_IMAGE_MEMORY_NAME) == 0, FALSE);

  mem = GST_EGL_IMAGE_MEMORY (gmem);

  g_mutex_lock (&mem->lock);
  for (i = 0; i < mem->n_textures; i++) {
    if (mem->memory_refcount[i]) {
      /* Only multiple READ maps are allowed */
      if ((mem->memory_flags[i] & GST_MAP_WRITE)) {
        g_mutex_unlock (&mem->lock);
        return NULL;
      }
    }
  }

  if (!mem->mapped_memory_refcount) {
    EGLint attribs[] = {
      MALI_EGL_IMAGE_PLANE, MALI_EGL_IMAGE_PLANE_Y,
      MALI_EGL_IMAGE_ACCESS_MODE, MALI_EGL_IMAGE_ACCESS_READ_ONLY,
      EGL_NONE
    };
    GstVideoInfo info;
    mali_egl_image *mali_egl_image;
    guint8 *plane_memory, *p;
    gint stride, h;
    gint j;

    gst_video_info_set_format (&info, mem->format, mem->width, mem->height);

    mem->mapped_memory = g_malloc (mem->parent.size);

    for (i = 0; i < mem->n_textures; i++) {
      mali_egl_image = mali_egl_image_lock_ptr (mem->image[i]);
      if (!mali_egl_image) {
        g_free (mem->mapped_memory);
        GST_ERROR ("Failed to lock Mali EGL image: 0x%04x",
            mali_egl_image_get_error ());
        g_mutex_unlock (&mem->lock);
        return NULL;
      }
      plane_memory = mali_egl_image_map_buffer (mali_egl_image, attribs);
      if (!plane_memory) {
        mali_egl_image_unlock_ptr (mem->image[i]);
        g_free (mem->mapped_memory);
        GST_ERROR ("Failed to lock Mali map image: 0x%04x",
            mali_egl_image_get_error ());
        g_mutex_unlock (&mem->lock);
        return NULL;
      }

      p = ((guint8 *) mem->mapped_memory) + mem->offset[i];
      stride = mem->stride[i];
      h = GST_VIDEO_INFO_COMP_HEIGHT (&info, i);
      for (j = 0; j < h; j++) {
        memcpy (p, plane_memory, stride);
        p += mem->stride[i];
        plane_memory += mem->stride[i];
      }

      mali_egl_image_unmap_buffer (mem->image[i], attribs);
      mali_egl_image_unlock_ptr (mem->image[i]);
    }
  } else {
    /* Only multiple READ maps are allowed */
    if ((mem->mapped_memory_flags & GST_MAP_WRITE)) {
      g_mutex_unlock (&mem->lock);
      return NULL;
    }
  }
  mem->mapped_memory_refcount++;

  g_mutex_unlock (&mem->lock);

  return mem->mapped_memory;
}

static void
eglimage_unmap (GstMemory * gmem)
{
  GstEGLImageMemory *mem;
  gint i;

  g_return_if_fail (strcmp (gmem->allocator->mem_type,
          GST_EGL_IMAGE_MEMORY_NAME) == 0);

  mem = GST_EGL_IMAGE_MEMORY (gmem);
  g_return_if_fail (mem->mapped_memory);

  g_mutex_lock (&mem->lock);

  mem->mapped_memory_refcount--;
  if (mem->mapped_memory_refcount > 0) {
    g_mutex_unlock (&mem->lock);
    return;
  }

  /* Write back */
  if ((mem->mapped_memory_flags & GST_MAP_WRITE)) {
    EGLint attribs[] = {
      MALI_EGL_IMAGE_PLANE, MALI_EGL_IMAGE_PLANE_Y,
      MALI_EGL_IMAGE_ACCESS_MODE, MALI_EGL_IMAGE_ACCESS_WRITE_ONLY,
      EGL_NONE
    };
    GstVideoInfo info;
    mali_egl_image *mali_egl_image;
    guint8 *plane_memory, *p;
    gint stride, h;
    gint j;

    gst_video_info_set_format (&info, mem->format, mem->width, mem->height);

    for (i = 0; i < mem->n_textures; i++) {
      mali_egl_image = mali_egl_image_lock_ptr (mem->image[i]);
      if (!mali_egl_image) {
        g_free (mem->mapped_memory);
        GST_ERROR ("Failed to lock Mali EGL image: 0x%04x",
            mali_egl_image_get_error ());
        g_mutex_unlock (&mem->lock);
        return;
      }
      plane_memory = mali_egl_image_map_buffer (mali_egl_image, attribs);
      if (!plane_memory) {
        mali_egl_image_unlock_ptr (mem->image[i]);
        g_free (mem->mapped_memory);
        GST_ERROR ("Failed to lock Mali map image: 0x%04x",
            mali_egl_image_get_error ());
        g_mutex_unlock (&mem->lock);
        return;
      }

      p = ((guint8 *) mem->mapped_memory) + mem->offset[i];
      stride = mem->stride[i];
      h = GST_VIDEO_INFO_COMP_HEIGHT (&info, i);
      for (j = 0; j < h; j++) {
        memcpy (plane_memory, p, stride);
        p += mem->stride[i];
        plane_memory += mem->stride[i];
      }

      mali_egl_image_unmap_buffer (mem->image[i], attribs);
      mali_egl_image_unlock_ptr (mem->image[i]);
    }
  }
  g_free (mem->mapped_memory);

  g_mutex_unlock (&mem->lock);
}

static gboolean
eglimage_video_map (GstVideoMeta * meta, guint plane,
    GstMapInfo * info, gpointer * data, gint * stride, GstMapFlags flags)
{
  GstMemory *gmem;
  GstEGLImageMemory *mem;
  GstVideoInfo vinfo;

  if (gst_buffer_n_memory (meta->buffer) != 1)
    return default_map_video (meta, plane, info, data, stride, flags);

  gmem = gst_buffer_peek_memory (meta->buffer, 0);
  if (strcmp (gmem->allocator->mem_type, GST_EGL_IMAGE_MEMORY_NAME) != 0)
    return default_map_video (meta, plane, info, data, stride, flags);

  mem = GST_EGL_IMAGE_MEMORY ((gmem->parent ? gmem->parent : gmem));

  g_mutex_lock (&mem->lock);
  if (mem->format == GST_VIDEO_FORMAT_YV12) {
    if (plane == 1)
      plane = 2;
    else if (plane == 2)
      plane = 1;
  }

  if (mem->mapped_memory_refcount) {
    /* Only multiple READ maps are allowed */
    if ((mem->mapped_memory_flags & GST_MAP_WRITE)) {
      g_mutex_unlock (&mem->lock);
      return FALSE;
    }
  }

  if (!mem->memory_refcount[plane]) {
    EGLint attribs[] = {
      MALI_EGL_IMAGE_PLANE, MALI_EGL_IMAGE_PLANE_Y,
      MALI_EGL_IMAGE_ACCESS_MODE, MALI_EGL_IMAGE_ACCESS_READ_WRITE,
      EGL_NONE
    };

    if ((flags & GST_MAP_READ) && (flags & GST_MAP_WRITE))
      attribs[3] = MALI_EGL_IMAGE_ACCESS_READ_WRITE;
    else if ((flags & GST_MAP_READ))
      attribs[3] = MALI_EGL_IMAGE_ACCESS_READ_ONLY;
    else if ((flags & GST_MAP_WRITE))
      attribs[3] = MALI_EGL_IMAGE_ACCESS_WRITE_ONLY;

    mem->memory_platform_data[plane] =
        mali_egl_image_lock_ptr (mem->image[plane]);
    if (!mem->memory_platform_data[plane]) {
      GST_ERROR ("Failed to lock Mali EGL image: 0x%04x",
          mali_egl_image_get_error ());
      goto map_error;
    }

    mem->memory[plane] =
        mali_egl_image_map_buffer (mem->memory_platform_data[plane], attribs);
    if (!mem->memory[plane])
      goto map_error;

    mem->memory_flags[plane] = flags;
  } else {
    /* Only multiple READ maps are allowed */
    if ((mem->memory_flags[plane] & GST_MAP_WRITE)) {
      g_mutex_unlock (&mem->lock);
      return FALSE;
    }
  }

  mem->memory_refcount[plane]++;
  gst_video_info_set_format (&vinfo, mem->format, mem->width, mem->height);

  *data = mem->memory[plane];
  *stride = mem->stride[plane];

  g_mutex_unlock (&mem->lock);
  return TRUE;

map_error:
  {
    EGLint attribs[] = {
      MALI_EGL_IMAGE_PLANE, MALI_EGL_IMAGE_PLANE_Y,
      EGL_NONE
    };
    GST_ERROR ("Failed to map Mali EGL image: 0x%04x",
        mali_egl_image_get_error ());

    if (mem->memory_platform_data[plane]) {
      mali_egl_image_unmap_buffer (mem->image[plane], attribs);
      mali_egl_image_unlock_ptr (mem->image[plane]);
    }
    mem->memory[plane] = NULL;
    mem->memory_platform_data[plane] = NULL;

    g_mutex_unlock (&mem->lock);

    return FALSE;
  }
}

static gboolean
eglimage_video_unmap (GstVideoMeta * meta, guint plane, GstMapInfo * info)
{
  GstMemory *gmem;
  GstEGLImageMemory *mem;
  EGLint attribs[] = {
    MALI_EGL_IMAGE_PLANE, MALI_EGL_IMAGE_PLANE_Y,
    EGL_NONE
  };

  if (gst_buffer_n_memory (meta->buffer) != 1)
    return default_unmap_video (meta, plane, info);

  gmem = gst_buffer_peek_memory (meta->buffer, 0);
  if (strcmp (gmem->allocator->mem_type, GST_EGL_IMAGE_MEMORY_NAME) != 0)
    return default_unmap_video (meta, plane, info);

  mem = GST_EGL_IMAGE_MEMORY ((gmem->parent ? gmem->parent : gmem));

  g_mutex_lock (&mem->lock);
  if (mem->format == GST_VIDEO_FORMAT_YV12) {
    if (plane == 1)
      plane = 2;
    else if (plane == 2)
      plane = 1;
  }

  if (!mem->memory_refcount[plane]) {
    g_mutex_unlock (&mem->lock);
    g_return_val_if_reached (FALSE);
  }

  mem->memory_refcount[plane]--;
  if (mem->memory_refcount[plane] > 0) {
    g_mutex_unlock (&mem->lock);
    return TRUE;
  }

  /* Unmaps automatically */
  if (mem->memory_platform_data[plane]) {
    mali_egl_image_unmap_buffer (mem->image[plane], attribs);
    mali_egl_image_unlock_ptr (mem->image[plane]);
  }
  mem->memory[plane] = NULL;
  mem->memory_platform_data[plane] = NULL;

  g_mutex_unlock (&mem->lock);

  return TRUE;
}

gboolean
platform_can_map_eglimage (GstMemoryMapFunction * map,
    GstMemoryUnmapFunction * unmap, PlatformMapVideo * video_map,
    PlatformUnmapVideo * video_unmap)
{
  *map = eglimage_map;
  *unmap = eglimage_unmap;
  *video_map = eglimage_video_map;
  *video_unmap = eglimage_video_unmap;
  return TRUE;
}

gboolean
platform_has_custom_eglimage_alloc (void)
{
  return TRUE;
}

gboolean
platform_alloc_eglimage (EGLDisplay display, EGLContext context, GLint format,
    GLint type, gint width, gint height, GLuint tex_id, EGLImageKHR * image,
    gpointer * image_platform_data)
{
  fbdev_pixmap pixmap;

  pixmap.flags = FBDEV_PIXMAP_SUPPORTS_UMP;
  pixmap.width = width;
  pixmap.height = height;

  switch (format) {
    case GL_LUMINANCE:
      g_return_val_if_fail (type == GL_UNSIGNED_BYTE, FALSE);
      pixmap.red_size = 0;
      pixmap.green_size = 0;
      pixmap.blue_size = 0;
      pixmap.alpha_size = 0;
      pixmap.luminance_size = 8;
      break;
    case GL_LUMINANCE_ALPHA:
      g_return_val_if_fail (type == GL_UNSIGNED_BYTE, FALSE);
      pixmap.red_size = 0;
      pixmap.green_size = 0;
      pixmap.blue_size = 0;
      pixmap.alpha_size = 8;
      pixmap.luminance_size = 8;
      break;
    case GL_RGB:
      if (type == GL_UNSIGNED_BYTE) {
        pixmap.red_size = 8;
        pixmap.green_size = 8;
        pixmap.blue_size = 8;
        pixmap.alpha_size = 0;
        pixmap.luminance_size = 0;
      } else if (type == GL_UNSIGNED_SHORT_5_6_5) {
        pixmap.red_size = 5;
        pixmap.green_size = 6;
        pixmap.blue_size = 5;
        pixmap.alpha_size = 0;
        pixmap.luminance_size = 0;
      } else {
        g_return_val_if_reached (FALSE);
      }
      break;
    case GL_RGBA:
      g_return_val_if_fail (type == GL_UNSIGNED_BYTE, FALSE);
      pixmap.red_size = 8;
      pixmap.green_size = 8;
      pixmap.blue_size = 8;
      pixmap.alpha_size = 8;
      pixmap.luminance_size = 0;
      break;
    default:
      g_assert_not_reached ();
      return FALSE;
  }

  pixmap.buffer_size =
      pixmap.red_size + pixmap.green_size + pixmap.blue_size +
      pixmap.alpha_size + pixmap.luminance_size;
  pixmap.bytes_per_pixel = pixmap.buffer_size / 8;
  pixmap.format = 0;

  if (ump_open () != UMP_OK) {
    GST_ERROR ("Failed to open UMP");
    return FALSE;
  }

  pixmap.data =
      ump_ref_drv_allocate (GST_ROUND_UP_4 (pixmap.width) * pixmap.height *
      pixmap.bytes_per_pixel, UMP_REF_DRV_CONSTRAINT_PHYSICALLY_LINEAR);
  if (pixmap.data == UMP_INVALID_MEMORY_HANDLE) {
    GST_ERROR ("Failed to allocate pixmap data via UMP");
    ump_close ();
    return FALSE;
  }

  *image_platform_data = g_slice_dup (fbdev_pixmap, &pixmap);
  *image =
      eglCreateImageKHR (display, EGL_NO_CONTEXT, EGL_NATIVE_PIXMAP_KHR,
      (EGLClientBuffer) * image_platform_data, NULL);
  if (!image) {
    GST_ERROR ("Failed to create EGLImage for pixmap");
    ump_reference_release ((ump_handle) pixmap.data);
    ump_close ();
    g_slice_free (fbdev_pixmap, *image_platform_data);
    return FALSE;
  }

  return TRUE;
}

void
platform_free_eglimage (EGLDisplay display, EGLContext context, GLuint tex_id,
    EGLImageKHR * image, gpointer * image_platform_data)
{
  fbdev_pixmap *pixmap = *image_platform_data;

  eglDestroyImageKHR (display, *image);
  ump_reference_release ((ump_handle) pixmap->data);
  ump_close ();
  g_slice_free (fbdev_pixmap, *image_platform_data);
}
#endif
#endif

#ifdef USE_EGL_RPI
#include <bcm_host.h>
#include <gst/video/gstvideosink.h>

typedef struct
{
  EGL_DISPMANX_WINDOW_T w;
  DISPMANX_DISPLAY_HANDLE_T d;
} RPIWindowData;

EGLNativeWindowType
platform_create_native_window (gint x, gint y, gint width, gint height, gpointer * window_data)
{
  DISPMANX_ELEMENT_HANDLE_T dispman_element;
  DISPMANX_DISPLAY_HANDLE_T dispman_display;
  DISPMANX_UPDATE_HANDLE_T dispman_update;
  RPIWindowData *data;
  VC_RECT_T dst_rect;
  VC_RECT_T src_rect;
  GstVideoRectangle src, dst, res;

  uint32_t dp_height;
  uint32_t dp_width;

  int ret;

  ret = graphics_get_display_size (0, &dp_width, &dp_height);
  if (ret < 0) {
    GST_ERROR ("Can't open display");
    return (EGLNativeWindowType) 0;
  }
  GST_DEBUG ("Got display size: %dx%d\n", dp_width, dp_height);
  GST_DEBUG ("Source size: %dx%d\n", width, height);

  /* Center width*height frame inside dp_width*dp_height */
  src.w = width;
  src.h = height;
  src.x = src.y = 0;
  dst.w = dp_width;
  dst.h = dp_height;
  dst.x = dst.y = 0;
  gst_video_sink_center_rect (src, dst, &res, TRUE);

  dst_rect.x = res.x;
  dst_rect.y = res.y;
  dst_rect.width = res.w;
  dst_rect.height = res.h;

  src_rect.x = 0;
  src_rect.y = 0;
  src_rect.width = width << 16;
  src_rect.height = height << 16;

  dispman_display = vc_dispmanx_display_open (0);
  dispman_update = vc_dispmanx_update_start (0);
  dispman_element = vc_dispmanx_element_add (dispman_update,
      dispman_display, 0, &dst_rect, 0, &src_rect,
      DISPMANX_PROTECTION_NONE, 0, 0, 0);

  *window_data = data = g_slice_new0 (RPIWindowData);
  data->d = dispman_display;
  data->w.element = dispman_element;
  data->w.width = width;
  data->w.height = height;
  vc_dispmanx_update_submit_sync (dispman_update);

  return (EGLNativeWindowType) data;
}

gboolean
platform_destroy_native_window (EGLNativeDisplayType display,
    EGLNativeWindowType window, gpointer * window_data)
{
  DISPMANX_DISPLAY_HANDLE_T dispman_display;
  DISPMANX_UPDATE_HANDLE_T dispman_update;
  RPIWindowData *data = *window_data;

  dispman_display = data->d;
  dispman_update = vc_dispmanx_update_start (0);
  vc_dispmanx_element_remove (dispman_update, data->w.element);
  vc_dispmanx_update_submit_sync (dispman_update);
  vc_dispmanx_display_close (dispman_display);

  g_slice_free (RPIWindowData, data);
  *window_data = NULL;
  return TRUE;
}
#endif

#if !defined(USE_EGL_X11) && !defined(USE_EGL_WAYLAND) && !defined(USE_EGL_MALI_FB) && !defined(USE_EGL_RPI)
/* Dummy functions for creating a native Window */
EGLNativeWindowType
platform_create_native_window (gint x, gint y, gint width, gint height, gpointer * window_data)
{
  GST_ERROR ("Can't create native window");
  return (EGLNativeWindowType) 0;
}

gboolean
platform_destroy_native_window (EGLNativeDisplayType display,
    EGLNativeWindowType window, gpointer * window_data)
{
  GST_ERROR ("Can't destroy native window");
  return TRUE;
}
#endif
