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

#include "media_consumer.h"
#include "data_source.h"

static bool pollBusMessages(GstElement* pipeline)
{
    bool result = true;
    while(result)
    {
        GstBus *bus = gst_pipeline_get_bus (GST_PIPELINE (pipeline));
        LOG(verbose) << "Waiting to get message from Bus...." << endl;
        GstMessage *message = gst_bus_timed_pop_filtered (bus, 2 * GST_SECOND,
                (GstMessageType) (GST_MESSAGE_ERROR | GST_MESSAGE_EOS | GST_MESSAGE_DURATION));
        gst_object_unref (bus);
        if (message != NULL)
        {
            switch (GST_MESSAGE_TYPE(message))
            {
                case GST_MESSAGE_EOS:
                case GST_MESSAGE_ERROR:
                {
                    if (GST_MESSAGE_TYPE(message) == GST_MESSAGE_ERROR)
                    {
                        GError *err = NULL;
                        gchar *dbg_info = NULL;
                        gst_message_parse_error(message, &err, &dbg_info);
                        LOG(error) << "Decoder Pipeline ERR from "
                            << std::string(GST_OBJECT_NAME(message->src)) + ": "
                            <<  std::string(err->message)  << endl;
                        if (dbg_info)
                        {
                            LOG(info) << "Decoder Pipeline ERR DEBUG "
                                << std::string(dbg_info)  << endl;
                        }
                        g_error_free(err);
                        g_free(dbg_info);
                        result = false;
                        break;
                    }
                    else if (GST_MESSAGE_TYPE(message) == GST_MESSAGE_EOS)
                    {
                        LOG(info) << "Decoder Pipeline -> received EOS" << endl;
                        result = false;
                    }
                    break;
                }
                default:
                {
                    gchar *path = gst_object_get_path_string (GST_MESSAGE_SRC (message));
                    LOG(info) << "Decoder Pipeline playing="
                        << " -> received OTHER (" << std::string(GST_MESSAGE_TYPE_NAME(message))
                        << ") from " + std::string(path) << endl;
                    g_free (path);
                    break;
                }
            }
            gst_message_unref (message);
        }
    }
    LOG(verbose) << "Exiting from bus message task...." << endl;
    return result;
}

static GstFlowReturn
on_new_sample_from_sink (GstElement * appsink, DataSource* source)
{
    GstSample *sample = nullptr;
    GstBuffer *gstBuffer = nullptr;
    GstMapInfo map = {0};
    if (source)
    {
        /* Get the sample from appsink */
        sample = gst_app_sink_pull_sample (GST_APP_SINK (appsink));
        if (sample == NULL)
        {
            if (gst_app_sink_is_eos((GstAppSink *)appsink))
            {
                LOG (info) << "EOS Received on app sink element" << endl;
                return GST_FLOW_OK;
            }
            return GST_FLOW_ERROR;
        }
        gstBuffer = gst_sample_get_buffer (sample);
        if (gstBuffer == NULL)
        {
            LOG (warning) << "No more buffers available from app sink element" << endl;
            gst_sample_unref (sample);
            return GST_FLOW_ERROR;
        }
        /* Map the gst buffer */
        if (gst_buffer_map (gstBuffer, &map, GST_MAP_READ) == false)
        {
            LOG (warning) << "Map the gst buffer Failed" << endl;
            gst_sample_unref (sample);
            return GST_FLOW_ERROR;
        }

        std::shared_ptr<NvEncoderVideoConsumer> encoder = source->getEnc();
        if (!encoder)
        {
            LOG(error) << "Encoder is NULL" << endl;
            return GST_FLOW_ERROR;
        }

        EncoderFrameData frame_data;
        frame_data.m_sample       = sample;
        frame_data.m_sourceWidth  = source->m_sourceWidth;
        frame_data.m_sourceHeight = source->m_sourceHeight;
        frame_data.m_targetWidth  = source->m_targetWidth;
        frame_data.m_targetHeight = source->m_targetHeight;
        frame_data.m_fd           = 0;
        frame_data.m_index        = 0;
        encoder->sendFrameToEncoder (frame_data);

        /* Unmap the gst buffer */
        gst_buffer_unmap (gstBuffer, &map);

        /* Unref the sample */
        gst_sample_unref (sample);
    }
    return GST_FLOW_OK;
}

void DataSource::stopPipeline()
{
    if (m_pipeline != NULL)
    {
        LOG(info) << "Sending EOS to gst pipeline " << endl;
        gboolean res = gst_element_send_event(m_pipeline, gst_event_new_eos());
        if(!res)
        {
            LOG(info) << "Error occurred! EOS signal cannot be sent!" << endl;
        }
    }
}

bool DataSource::pipeline()
{
    bool ret = true;
    string caps_string = "";
    GstCaps* filtercaps = nullptr;

    if(gst_is_initialized() == false)
    {
        m_pipeline = NULL;
        gst_init (NULL, NULL);
    }
    GstElement* pipeline      = gst_pipeline_new ("pipeline");
    GstElement* source        = gst_element_factory_make ("nvarguscamerasrc", NULL);
    GstElement* capsFilter    = gst_element_factory_make ("capsfilter", NULL);
    GstElement* sink          = gst_element_factory_make ("appsink", NULL);

#ifdef DEBUG
    g_signal_connect(m_pipeline, "deep-notify", G_CALLBACK(gst_object_default_deep_notify), NULL);
#endif

    if (!pipeline || !source || !capsFilter || !sink)
    {
        LOG(error) << "Not all elements could be created, returning" << endl;
        ret = false;
        goto error;
    }

    caps_string = "video/x-raw(memory:NVMM), format=(string)NV12, width=(int)1920, height=(int)1080";
    filtercaps = gst_caps_from_string (caps_string.c_str());
    g_object_set (G_OBJECT (capsFilter), "caps", filtercaps, NULL);
    gst_caps_unref (filtercaps);
    LOG(info) << "caps_string = " << caps_string << endl;

    gst_bin_add_many (GST_BIN (pipeline), source, capsFilter, sink, NULL);

    /* Link Video Elements */
    if (gst_element_link_many(source, capsFilter, sink, NULL) != TRUE)
    {
        LOG(error) << "Elements could not be linked, source and sink" << endl;
        ret = false;
        goto error;
    }

    g_object_set (G_OBJECT (sink), "emit-signals", TRUE, "sync", TRUE, NULL);

    if(!g_signal_connect (sink, "new-sample", G_CALLBACK (on_new_sample_from_sink), (void*)this))
    {
        LOG(error) << "Error in g_signal_connect of new-sample" << endl;
        goto error;
    }
    m_pipeline = pipeline;

    if (gst_element_set_state (pipeline, GST_STATE_PLAYING) == GST_STATE_CHANGE_FAILURE)
    {
        LOG(error) << "Unable to set the camera to playing state" << endl;
        ret = false;
        goto error;
    }

    LOG(info) << "Wait for 10 secs............" << endl;
    sleep(10);

    GstState  current, pending;
    gst_element_get_state(pipeline, &current, &pending, GST_SECOND * 5);
    if (current == 1)
    {
        LOG(info) << "Current state: NULL (" << current << ")" << endl;
    }
    else if (current == 2)
    {
        LOG(info) << "Current state: READY (" << current << ")" << endl;
    }
    else if (current == 3)
    {
        LOG(info) << "Current state: PAUSED (" << current << ")" << endl;
    }
    else if (current == 4)
    {
        LOG(info) << "Current state: PLAYING (" << current << ")" << endl;
    }
    else
    {
        LOG(info) << "Unknown state: " << current << endl;
    }

    ret = pollBusMessages(pipeline);
    if (!ret)
    {
        LOG(error) << "Error occured in pipeline, exiting" << endl;
        ret = false;
        m_pipeline = NULL;
        goto error;
    }

error:
    if (pipeline)
    {
        gst_element_set_state (pipeline, GST_STATE_NULL);
        gst_element_get_state (pipeline, NULL, NULL, GST_SECOND);
        gst_object_unref (pipeline);
        pipeline = NULL;
    }
    LOG(info) << "Exiting Video data pipeline............" << endl;
    m_pipeline = NULL;
    return ret;
}
