/*
 * SPDX-FileCopyrightText: Copyright (c) 2024 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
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

#include <gst/gst.h>
#include <glib.h>
#include <stdio.h>
#include <math.h>
#include <string.h>
#include <sys/time.h>
#include <errno.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <sys/un.h>
#include <unistd.h>

#define MAX_SOURCE_BINS 32
#define CONFIG_CSI_SOURCE_WIDTH 1920
#define CONFIG_CSI_SOURCE_HEIGHT 1080
#define CONFIG_CSI_SOURCE_FPS_N 30
#define CONFIG_CSI_SOURCE_FPS_D 1

/* NVIDIA Decoder source pad memory feature. This feature signifies that source
 * pads having this capability will push GstBuffers containing cuda buffers. */
#define GST_CAPS_FEATURES_NVMM "memory:NVMM"

typedef struct
{
  gchar *uri;
  gchar *socket_path;
  guint cam_src;
  guint sensor_id;
  guint bus_id;
  GstElement *pipeline;
  void *appCtx;
} NvIpcServerPipeline;

typedef struct
{
  gchar *socket_path[MAX_SOURCE_BINS];
  guint bus_id;
  GstElement *pipeline;
  void *appCtx;
} NvIpcClientPipeline;

typedef struct
{
  GMainLoop *loop;
  NvIpcServerPipeline ipcserver[MAX_SOURCE_BINS];
  NvIpcClientPipeline ipcclient;
  gboolean quit;
} AppCtx;

static gboolean
bus_call (GstBus * bus, GstMessage * msg, gpointer user_data)
{
  GMainLoop *loop = (GMainLoop *) user_data;
  switch (GST_MESSAGE_TYPE (msg)) {
    case GST_MESSAGE_EOS:
      g_print ("End of stream\n");
      g_main_loop_quit (loop);
      break;
    case GST_MESSAGE_WARNING:
    {
      gchar *debug;
      GError *error = NULL;
      gst_message_parse_warning (msg, &error, &debug);
      g_printerr ("WARNING from element %s: %s\n",
          GST_OBJECT_NAME (msg->src), error->message);
      g_free (debug);
      g_printerr ("Warning: %s\n", error->message);
      g_error_free (error);
      break;
    }
    case GST_MESSAGE_ERROR:
    {
      gchar *debug;
      GError *error = NULL;
      gst_message_parse_error (msg, &error, &debug);
      g_printerr ("ERROR from element %s: %s\n",
          GST_OBJECT_NAME (msg->src), error->message);
      if (debug)
        g_printerr ("Error details: %s\n", debug);
      g_free (debug);
      g_error_free (error);
      g_main_loop_quit (loop);
      break;
    }
    case GST_MESSAGE_STATE_CHANGED:{
      GstState oldstate = GST_STATE_NULL, newstate = GST_STATE_NULL;
      gst_message_parse_state_changed (msg, &oldstate, &newstate, NULL);
        switch (newstate) {
          case GST_STATE_PLAYING:
            g_print ("Pipeline running\n");
            break;
          case GST_STATE_PAUSED:
            if (oldstate == GST_STATE_PLAYING) {
              g_print ("Pipeline paused\n");
            }
            break;
          case GST_STATE_READY:
            if (oldstate == GST_STATE_NULL) {
              g_print ("Pipeline ready\n");
            } else {
              g_print ("Pipeline stopped\n");
            }
            break;
          case GST_STATE_NULL:
            g_print ("Pipeline Null\n");
            g_main_loop_quit (loop);
            break;
          default:
            break;
        }
      break;
    }
    default:
      break;
  }
  return TRUE;
}

static void
cb_newpad (GstElement * decodebin, GstPad * decoder_src_pad, gpointer data)
{
  GstCaps *caps = gst_pad_get_current_caps (decoder_src_pad);
  if (!caps) {
    caps = gst_pad_query_caps (decoder_src_pad, NULL);
  }
  const GstStructure *str = gst_caps_get_structure (caps, 0);
  const gchar *name = gst_structure_get_name (str);
  GstElement *source_bin = (GstElement *) data;
  GstCapsFeatures *features = gst_caps_get_features (caps, 0);

  /* Need to check if the pad created by the decodebin is for video and not
   * audio. */
  if (!strncmp (name, "video", 5)) {
    /* Link the decodebin pad only if decodebin has picked nvidia
     * decoder plugin nvdec_*. We do this by checking if the pad caps contain
     * NVMM memory features. */
    if (gst_caps_features_contains (features, GST_CAPS_FEATURES_NVMM)) {
      /* Get the source bin ghost pad */
      GstPad *bin_ghost_pad = gst_element_get_static_pad (source_bin, "src");
      if (!gst_ghost_pad_set_target (GST_GHOST_PAD (bin_ghost_pad),
              decoder_src_pad)) {
        g_printerr ("Failed to link decoder src pad to source bin ghost pad\n");
      }
      gst_object_unref (bin_ghost_pad);
    } else {
      g_printerr ("Error: Decodebin did not pick nvidia decoder plugin.\n");
    }
  }
}

static void
decodebin_child_added (GstChildProxy * child_proxy, GObject * object,
    gchar * name, gpointer user_data)
{
  g_print ("Decodebin child added: %s\n", name);
  if (g_strrstr (name, "decodebin") == name) {
    g_signal_connect (G_OBJECT (object), "child-added",
        G_CALLBACK (decodebin_child_added), user_data);
  }
}

static GstElement *
create_source_bin (guint index, gchar * uri)
{
  GstElement *bin = NULL, *uri_decode_bin = NULL;
  gchar bin_name[16] = { };

  g_snprintf (bin_name, 15, "source-bin-%02d", index);
  /* Create a source GstBin to abstract this bin's content from the rest of the
   * pipeline */
  bin = gst_bin_new (bin_name);

  /* Source element for reading from the uri.
   * We will use decodebin and let it figure out the container format of the
   * stream and the codec and plug the appropriate demux and decode plugins. */
  uri_decode_bin = gst_element_factory_make ("uridecodebin", NULL);

  if (!bin || !uri_decode_bin) {
    g_printerr ("One element in source bin could not be created.\n");
    return NULL;
  }

  /* We set the input uri to the source element */
  g_object_set (G_OBJECT (uri_decode_bin), "uri", uri, NULL);

  /* Connect to the "pad-added" signal of the decodebin which generates a
   * callback once a new pad for raw data has beed created by the decodebin */
  g_signal_connect (G_OBJECT (uri_decode_bin), "pad-added",
      G_CALLBACK (cb_newpad), bin);
  g_signal_connect (G_OBJECT (uri_decode_bin), "child-added",
      G_CALLBACK (decodebin_child_added), bin);

  gst_bin_add (GST_BIN (bin), uri_decode_bin);

  /* We need to create a ghost pad for the source bin which will act as a proxy
   * for the video decoder src pad. The ghost pad will not have a target right
   * now. Once the decode bin creates the video decoder and generates the
   * cb_newpad callback, we will set the ghost pad target to the video decoder
   * src pad. */
  if (!gst_element_add_pad (bin, gst_ghost_pad_new_no_target ("src",
              GST_PAD_SRC))) {
    g_printerr ("Failed to add ghost pad in source bin\n");
    return NULL;
  }

  return bin;
}

static GstElement*
create_csi_source_bin (guint index, guint sensor_id) {
  GstElement *bin = NULL, *src_elem = NULL, *caps_filter = NULL;
  GstPad *source_pad = NULL, *ghost_sourcepad = NULL;
  GstCaps *caps = NULL;
  gchar bin_name[16] = {};

  g_snprintf(bin_name, 15, "source-bin-%02d", index);
  /* Create a source GstBin to abstract this bin's content from the rest of the
   * pipeline */
  bin = gst_bin_new(bin_name);

  src_elem = gst_element_factory_make ("nvarguscamerasrc", "csi_src_elem");

  if (!bin || !src_elem) {
    g_printerr("One element in source bin could not be created.\n");
    return NULL;
  }
  g_object_set (G_OBJECT (src_elem), "sensor-id", sensor_id, NULL);

  caps_filter = gst_element_factory_make("capsfilter", "src_cap_filter");
  if (!caps_filter) {
    g_printerr("Could not create 'src_cap_filter'");
    return NULL;
  }
  caps = gst_caps_new_simple(
                             "video/x-raw", "format", G_TYPE_STRING, "NV12", "width", G_TYPE_INT,
                             CONFIG_CSI_SOURCE_WIDTH, "height", G_TYPE_INT, CONFIG_CSI_SOURCE_HEIGHT,
                             "framerate", GST_TYPE_FRACTION, CONFIG_CSI_SOURCE_FPS_N,
                             CONFIG_CSI_SOURCE_FPS_D, NULL);

  GstCapsFeatures *feature = NULL;
  feature = gst_caps_features_new ("memory:NVMM", NULL);
  gst_caps_set_features (caps, 0, feature);

  g_object_set (G_OBJECT (caps_filter), "caps", caps, NULL);

  gst_bin_add_many (GST_BIN (bin), src_elem, caps_filter, NULL);

  if (!gst_element_link_many (src_elem, caps_filter, NULL)) {
    g_printerr ("Elements could not be linked. Exiting.\n");
    gst_caps_unref (caps);
    return NULL;
  }

  source_pad = gst_element_get_static_pad (caps_filter, "src");
  ghost_sourcepad = gst_ghost_pad_new ("src", source_pad);
  gst_pad_set_active (ghost_sourcepad, TRUE);
  if (!gst_element_add_pad (bin, ghost_sourcepad)) {
    g_printerr ("Failed to add ghost pad in source bin\n");
    gst_caps_unref (caps);
    gst_object_unref (source_pad);
    return NULL;
  }

  gst_caps_unref (caps);
  gst_object_unref (source_pad);

  return bin;
}

static GstElement *
create_ipc_source_bin (NvIpcClientPipeline *ipcclient, guint index, gchar *socket_path)
{
  GstElement *bin = NULL, *nvunixfdsrc = NULL, *capsfilter = NULL, *queue = NULL;
  GstPad *source_pad = NULL, *ghost_sourcepad = NULL;
  gchar bin_name[16] = { };

  ipcclient->socket_path[index] = strdup(socket_path);

  g_snprintf (bin_name, 15, "source-bin-%02d", index);
  /* Create a source GstBin to abstract this bin's content from the rest of the
   * pipeline */
  bin = gst_bin_new (bin_name);

  nvunixfdsrc = gst_element_factory_make ("nvunixfdsrc", NULL);
  capsfilter = gst_element_factory_make ("capsfilter", NULL);
  queue = gst_element_factory_make ("queue", NULL);
  if (!bin || !nvunixfdsrc || !capsfilter || !queue) {
    g_printerr ("One element in source bin could not be created.\n");
    return NULL;
  }

  GstCaps* caps = gst_caps_new_simple ("video/x-raw",
            "format", G_TYPE_STRING, "NV12", NULL);
  GstCapsFeatures *feature = NULL;
  feature = gst_caps_features_new ("memory:NVMM", NULL);
  gst_caps_set_features (caps, 0, feature);
  g_object_set (G_OBJECT (capsfilter), "caps", caps, NULL);
  gst_caps_unref (caps);

  g_object_set (G_OBJECT(nvunixfdsrc), "socket-path", ipcclient->socket_path[index], NULL);
  g_object_set (G_OBJECT(nvunixfdsrc), "buffer-timestamp-copy", TRUE, NULL);

  gst_bin_add_many (GST_BIN (bin), nvunixfdsrc, capsfilter, queue, NULL);

  if (!gst_element_link_many(nvunixfdsrc, capsfilter, queue, NULL)) {
    g_printerr ("Failed to link in source bin\n");
    return NULL;
  }

  source_pad = gst_element_get_static_pad (queue, "src");
  ghost_sourcepad = gst_ghost_pad_new ("src", source_pad);
  gst_pad_set_active (ghost_sourcepad, TRUE);
  if (!gst_element_add_pad (bin, ghost_sourcepad)) {
    g_printerr ("Failed to add ghost pad in source bin\n");
    return NULL;
  }

  gst_object_unref (source_pad);

  return bin;
}

static int
create_client_pipeline (int argc, char *argv[])
{
  AppCtx appCtx;
  GMainLoop *loop = NULL;
  GstElement *pipeline = NULL, *compositor = NULL, *sink = NULL, *fpssink = NULL;
  GstBus *bus = NULL;
  guint bus_watch_id;
  guint i =0, num_sources = 0;
  guint tiler_rows, tiler_columns, tiler_row, tiler_xpos, tiler_ypos,
	tiler_column, tiler_width, tiler_height;
  gboolean PERF_MODE = g_getenv("NV_IPC_TEST_PERF_MODE") &&
      !g_strcmp0(g_getenv("NV_IPC_TEST_PERF_MODE"), "1");

  memset(&appCtx, 0, sizeof(AppCtx));
  appCtx.loop = loop = g_main_loop_new (NULL, FALSE);

  /* Create gstreamer elements */
  pipeline = gst_pipeline_new (NULL);

  compositor = gst_element_factory_make ("nvcompositor", NULL);
  g_object_set (G_OBJECT (compositor), "start-time-selection", 1, NULL);

  if (!pipeline || !compositor) {
    g_printerr ("One element could not be created. Exiting.\n");
    return -1;
  }
  gst_bin_add (GST_BIN (pipeline), compositor);

  num_sources = argc - 2;
  tiler_row = 0;
  tiler_column = 0;
  tiler_rows = (guint) round (sqrt (num_sources));
  tiler_columns = (guint) ceil (1.0 * num_sources / tiler_rows);
  tiler_width = 1920/tiler_columns;
  tiler_height = 1080/tiler_columns;
  g_print("rows %d columns %d width %d height %d\n", tiler_rows, tiler_columns, tiler_width, tiler_height);

  for (i = 0; i < num_sources; i++) {
    GstPad *sinkpad, *srcpad;
    gchar pad_name[16] = { };

    GstElement *source_bin= NULL;
    source_bin = create_ipc_source_bin (&appCtx.ipcclient, i, argv[i + 2]);
    if (!source_bin) {
      g_printerr ("Failed to create source bin. Exiting.\n");
      return -1;
    }
    gst_bin_add (GST_BIN (pipeline), source_bin);

    g_snprintf (pad_name, 15, "sink_%u", i);
    sinkpad = gst_element_request_pad_simple (compositor, pad_name);
    if (!sinkpad) {
      g_printerr ("compositor request sink pad failed. Exiting.\n");
      return -1;
    }

    srcpad = gst_element_get_static_pad (source_bin, "src");
    if (!srcpad) {
      g_printerr ("Failed to get src pad of source bin. Exiting.\n");
      return -1;
    }

    if (gst_pad_link (srcpad, sinkpad) != GST_PAD_LINK_OK) {
      g_printerr ("Failed to link source bin to stream muxer. Exiting.\n");
      return -1;
    }

    tiler_xpos = (tiler_column * tiler_width);
    tiler_ypos = (tiler_row * tiler_height);
    g_print("xpos %d ypos %d width %d height %d\n", tiler_xpos, tiler_ypos, tiler_width, tiler_height);

    if (tiler_column < tiler_columns - 1) {
      tiler_column++;
    } else {
      tiler_row++;
      tiler_column = 0;
    }

    g_object_set (sinkpad, "xpos", tiler_xpos, NULL);
    g_object_set (sinkpad, "ypos", tiler_ypos, NULL);
    g_object_set (sinkpad, "width", tiler_width, NULL);
    g_object_set (sinkpad, "height", tiler_height, NULL);

    gst_object_unref (srcpad);
    gst_object_unref (sinkpad);
  }

  fpssink = gst_element_factory_make ("fpsdisplaysink", NULL);
  if (!fpssink) {
    g_printerr ("One element could not be created. Exiting.\n");
    return -1;
  }

  if (PERF_MODE)
    sink = gst_element_factory_make ("fakesink", NULL);
  else
    sink = gst_element_factory_make ("nv3dsink", NULL);
  if (!sink) {
    g_printerr ("One element could not be created. Exiting.\n");
    return -1;
  }

  g_object_set (G_OBJECT (sink), "sync", FALSE, NULL);
  g_object_set (G_OBJECT (fpssink), "text-overlay", FALSE, "sync", FALSE, "video-sink", sink, NULL);

  /* we add a message handler */
  bus = gst_pipeline_get_bus (GST_PIPELINE (pipeline));
  bus_watch_id = gst_bus_add_watch (bus, bus_call, loop);
  gst_object_unref (bus);

  gst_bin_add_many (GST_BIN (pipeline), fpssink, NULL);

  if (!gst_element_link_many (compositor, fpssink, NULL)) {
    g_printerr ("Elements could not be linked. Exiting.\n");
    return -1;
  }

  if (PERF_MODE)
    g_signal_connect(pipeline, "deep-notify", G_CALLBACK( gst_object_default_deep_notify ), NULL );

  /* Set the pipeline to "playing" state */
  g_print ("Now playing:");
  for (i = 0; i < num_sources; i++) {
    g_print (" %s,", argv[i + 2]);
  }
  g_print ("\n");
  gst_element_set_state (pipeline, GST_STATE_PLAYING);

  /* Wait till pipeline encounters an error or EOS */
  g_print ("Running...\n");
  g_main_loop_run (loop);
  appCtx.quit = TRUE;

  for (i = 0; i < num_sources; i++) {
    g_free(appCtx.ipcclient.socket_path[i]);
  }

  /* Out of the main loop, clean up nicely */
  g_print ("Returned, stopping playback\n");
  gst_element_set_state (pipeline, GST_STATE_NULL);
  g_print ("Deleting pipeline\n");
  gst_object_unref (GST_OBJECT (pipeline));
  g_source_remove (bus_watch_id);
  g_main_loop_unref (loop);

  return 0;
}

static int
create_server_pipeline (int argc, char *argv[])
{
  AppCtx appCtx;
  guint i =0, num_sources = 0;
  GMainLoop *loop = NULL;
  char **arg = argv + 2;
  gboolean PERF_MODE = g_getenv("NV_IPC_TEST_PERF_MODE") &&
      !g_strcmp0(g_getenv("NV_IPC_TEST_PERF_MODE"), "1");

  memset(&appCtx, 0, sizeof(AppCtx));
  appCtx.loop = loop = g_main_loop_new (NULL, FALSE);

  while (*arg) {
    GstElement *pipeline = NULL;
    GstBus *bus = NULL;
    guint bus_watch_id;
    GstElement *source_bin=NULL, *nvunixfdsink= NULL, *fpssink;

    /* Create gstreamer elements */
    appCtx.ipcserver[i].pipeline = pipeline = gst_pipeline_new (NULL);
    if (!pipeline) {
      g_printerr ("Failed to create pipeline. Exiting.\n");
      return -1;
    }

    if (!strcmp(*arg, "-cs")) {
      arg++;
      appCtx.ipcserver[i].cam_src = atoi(*arg++);
      appCtx.ipcserver[i].sensor_id = 0;
      if (!strcmp(*arg, "-sid")) {
        arg++;
        appCtx.ipcserver[i].sensor_id = atoi(*arg++);
      }
      source_bin = create_csi_source_bin (i, appCtx.ipcserver[i].sensor_id);
    } else {
      appCtx.ipcserver[i].uri = strdup(*arg++);
      source_bin = create_source_bin (i, appCtx.ipcserver[i].uri);
    }

    if (!source_bin) {
      g_printerr ("Failed to create source bin. Exiting.\n");
      return -1;
    }
    gst_bin_add (GST_BIN (pipeline), source_bin);

    appCtx.ipcserver[i].socket_path = strdup(*arg++);
    nvunixfdsink = gst_element_factory_make ("nvunixfdsink", NULL);
    if (!nvunixfdsink) {
      g_printerr ("Failed to create nvunixfdsink. Exiting.\n");
      return -1;
    }
    fpssink = gst_element_factory_make ("fpsdisplaysink", NULL);
    if (!fpssink) {
      g_printerr ("Failed to create fpssink. Exiting.\n");
      return -1;
    }
    gst_bin_add (GST_BIN (pipeline), fpssink);

    g_object_set (G_OBJECT (fpssink), "text-overlay", FALSE, "sync", FALSE, "video-sink", nvunixfdsink, NULL);
    g_object_set (G_OBJECT(nvunixfdsink), "sync", FALSE, NULL);
    g_object_set (G_OBJECT(nvunixfdsink), "socket-path", appCtx.ipcserver[i].socket_path, NULL);
    g_object_set (G_OBJECT(nvunixfdsink), "buffer-timestamp-copy", TRUE, NULL);

    /* link the elements together */
    if (!gst_element_link_many (source_bin, fpssink, NULL)) {
      g_printerr ("Elements could not be linked. Exiting.\n");
      return -1;
    }

    /* we add a message handler */
    bus = gst_pipeline_get_bus (GST_PIPELINE (pipeline));
    appCtx.ipcserver[i].bus_id = bus_watch_id = gst_bus_add_watch (bus, bus_call, loop);
    gst_object_unref (bus);

    appCtx.ipcserver[i].appCtx = &appCtx;
    if (PERF_MODE)
      g_signal_connect(pipeline, "deep-notify", G_CALLBACK(gst_object_default_deep_notify), NULL);

    i++;
    num_sources++;
  }

  /* Set the pipeline to "playing" state */
  g_print ("Now playing:");

  for (i = 0; i < num_sources; i++) {
    gst_element_set_state (appCtx.ipcserver[i].pipeline, GST_STATE_PLAYING);
    g_print("server is started path: %s\n", appCtx.ipcserver[i].socket_path);
  }

  /* Wait till pipeline encounters an error or EOS */
  g_print ("Running...\n");
  g_main_loop_run (loop);
  appCtx.quit = TRUE;

  /* Out of the main loop, clean up nicely */
  g_print ("Returned, stopping playback\n");
  g_print ("Deleting pipeline\n");
  for (i = 0; i < num_sources; i++) {
    gst_element_set_state (appCtx.ipcserver[i].pipeline, GST_STATE_NULL);
    gst_object_unref (GST_OBJECT (appCtx.ipcserver[i].pipeline));
    g_source_remove (appCtx.ipcserver[i].bus_id);
    g_print("server is closed path: %s\n", appCtx.ipcserver[i].socket_path);
    if (appCtx.ipcserver[i].uri)
      g_free(appCtx.ipcserver[i].uri);
    if (appCtx.ipcserver[i].socket_path)
      g_free(appCtx.ipcserver[i].socket_path);
  }

  g_main_loop_unref (loop);
  return 0;
}

int
main (int argc, char *argv[])
{
  int ret = 0;

  /* Check input arguments */
  if (argc < 3) {
    g_printerr ("Usage: %s <server> <rtsp_url> <socket_path>\n", argv[0]);
    g_printerr ("OR: %s <server> -cs <camera_source> -sid <sensor_id> <socket_path> \n", argv[0]);
    g_printerr ("OR: %s <client> <socket_path> \n", argv[0]);
    g_printerr ("-cs : camera source to use (0 = CSI)\n");
    g_printerr ("-sid : camera sensor ID value (0, 1, ...)\n");
    return -1;
  }

  /* Standard GStreamer initialization */
  gst_init (&argc, &argv);

  if (strcmp(argv[1], "client") == 0) {
    ret = create_client_pipeline(argc, argv);
  } else {
    ret = create_server_pipeline(argc, argv);
  }

  return ret;
}
