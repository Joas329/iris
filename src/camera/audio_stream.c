/*
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Furi Labs
 * Copyright (C) 2026 Joaquin Philco <joaquin@furilabs.com>
 */

#include "camera/audio_stream.h"

#include <gio/gio.h>
#include <pulse/error.h>
#include <string.h>

/* 48 kHz mono AAC */
#define SAMPLE_RATE 48000
#define CHANNELS 1
#define BIT_RATE 96000
#define BLOCK_FRAMES 1024
#define FRAME_BYTES (CHANNELS * sizeof(int16_t))
#define BUFFER_US 100000

#define INPUT_TIMEOUT 100000
#define INPUT_TRIES 10

static int64_t
frames_to_us(int64_t frames)
{
    return frames * G_USEC_PER_SEC / SAMPLE_RATE;
}

static bool
queue(struct audio_stream *audio,
      const uint8_t *data,
      size_t size,
      int64_t pts,
      uint32_t flags)
{
    size_t done = 0;
    int tries = 0;

    do {
        ssize_t index = camera2_codec_dequeue_input_buffer(audio->codec, INPUT_TIMEOUT);
        if (index == CAMERA2_CODEC_INFO_TRY_AGAIN_LATER && ++tries < INPUT_TRIES)
            continue;
        if (index < 0)
            return false;

        size_t room = 0;
        uint8_t *buffer = camera2_codec_get_input_buffer(audio->codec, index, &room);
        size_t n = MIN(room, size - done);
        uint32_t last = 0;

        if (buffer && n)
            memcpy(buffer, data + done, n);
        if (done + n == size)
            last = flags;

        camera2_codec_queue_input_buffer(audio->codec, index, 0, n, pts + frames_to_us(done / FRAME_BYTES), last);
        done += n;
        tries = 0;
    } while (done < size);

    return true;
}

static gpointer
capture(gpointer data)
{
    struct audio_stream *audio = data;
    int16_t block[BLOCK_FRAMES * CHANNELS];
    int64_t start = -1;
    int64_t frames = 0;
    int error;

    if (pa_simple_flush(audio->pulse, &error) < 0)
        g_debug("cannot flush the microphone: %s", pa_strerror(error));

    while (!atomic_load(&audio->ending)) {
        if (pa_simple_read(audio->pulse, block, sizeof(block), &error) < 0) {
            g_warning("cannot read the microphone: %s", pa_strerror(error));
            break;
        }

        if (start < 0) {
            pa_usec_t latency = pa_simple_get_latency(audio->pulse, &error);
            if (latency == (pa_usec_t)-1)
                latency = 0;
            start = g_get_monotonic_time() - (int64_t)latency - frames_to_us(BLOCK_FRAMES);
        }

        if (!queue(audio, (const uint8_t *)block, sizeof(block), start + frames_to_us(frames), 0))
            break;
        frames += BLOCK_FRAMES;
    }

    if (start < 0)
        start = g_get_monotonic_time();
    queue(audio, NULL, 0, start + frames_to_us(frames), CAMERA2_CODEC_BUFFER_FLAG_END_OF_STREAM);
    return NULL;
}

bool
audio_stream_start(struct audio_stream *audio,
                   GError **error)
{
    pa_sample_spec spec = {
        .format = PA_SAMPLE_S16LE,
        .rate = SAMPLE_RATE,
        .channels = CHANNELS,
    };

    pa_buffer_attr attr = {
        .maxlength = (uint32_t)pa_usec_to_bytes(BUFFER_US, &spec),
        .tlength = (uint32_t)-1,
        .prebuf = (uint32_t)-1,
        .minreq = (uint32_t)-1,
        .fragsize = BLOCK_FRAMES * FRAME_BYTES,
    };

    camera2_media_format_t *format = NULL;
    camera2_status_t status;
    int pulse_error;

    memset(audio, 0, sizeof(*audio));

    audio->pulse = pa_simple_new(NULL, "Iris", PA_STREAM_RECORD, NULL, "Video", &spec, NULL, &attr, &pulse_error);

    if (!audio->pulse) {
        g_set_error(error, G_IO_ERROR, G_IO_ERROR_FAILED, "cannot open the microphone: %s", pa_strerror(pulse_error));
        return false;
    }

    status = camera2_media_format_new(&format);
    if (status == CAMERA2_OK) {
        camera2_media_format_set_string(format, CAMERA2_FORMAT_KEY_MIME, CAMERA2_MIME_AUDIO_AAC);
        camera2_media_format_set_int32(format, CAMERA2_FORMAT_KEY_SAMPLE_RATE, SAMPLE_RATE);
        camera2_media_format_set_int32(format, CAMERA2_FORMAT_KEY_CHANNEL_COUNT, CHANNELS);
        camera2_media_format_set_int32(format, CAMERA2_FORMAT_KEY_BIT_RATE, BIT_RATE);
        camera2_media_format_set_int32(format, CAMERA2_FORMAT_KEY_AAC_PROFILE, CAMERA2_AAC_PROFILE_LC);
        status = camera2_codec_new_encoder(CAMERA2_MIME_AUDIO_AAC, &audio->codec);
    }
    if (status == CAMERA2_OK)
        status = camera2_codec_configure(audio->codec, format, NULL, CAMERA2_CODEC_CONFIGURE_FLAG_ENCODE);
    if (status == CAMERA2_OK)
        status = camera2_codec_start(audio->codec);
    camera2_media_format_destroy(format);

    if (status != CAMERA2_OK) {
        g_set_error(error, G_IO_ERROR, G_IO_ERROR_FAILED, "cannot set up the audio encoder: %s", camera2_status_to_string(status));
        camera2_codec_destroy(audio->codec);
        pa_simple_free(audio->pulse);
        memset(audio, 0, sizeof(*audio));
        return false;
    }

    audio->thread = g_thread_new("audio", capture, audio);
    g_debug("audio %d Hz, %d channels, %d kbit/s", SAMPLE_RATE, CHANNELS, BIT_RATE / 1000);
    return true;
}

void
audio_stream_stop(struct audio_stream *audio)
{
    atomic_store(&audio->ending, true);
}

void
audio_stream_finish(struct audio_stream *audio)
{
    if (audio->thread) {
        atomic_store(&audio->ending, true);
        g_thread_join(audio->thread);
    }
    if (audio->codec)
        camera2_codec_stop(audio->codec);
    camera2_codec_destroy(audio->codec);
    if (audio->pulse)
        pa_simple_free(audio->pulse);
    memset(audio, 0, sizeof(*audio));
}
