/**************************************************************************/
/*  audio_driver_wasmcart.cpp                                             */
/**************************************************************************/
/*                    wasmcart platform for Godot Engine                   */
/**************************************************************************/

#include "audio_driver_wasmcart.h"

#include <string.h>

Error AudioDriverWasmcart::init() {
	mix_rate = wc_audio_sample_rate > 0 ? wc_audio_sample_rate : 44100;
	buffer_frames = 1024;

	// Godot's audio_server_process expects int32_t stereo interleaved
	mix_buffer = (int32_t *)memalloc(buffer_frames * 2 * sizeof(int32_t));
	if (!mix_buffer) {
		return ERR_OUT_OF_MEMORY;
	}
	memset(mix_buffer, 0, buffer_frames * 2 * sizeof(int32_t));

	return OK;
}

void AudioDriverWasmcart::finish() {
	if (mix_buffer) {
		memfree(mix_buffer);
		mix_buffer = nullptr;
	}
}

AudioDriverWasmcart::~AudioDriverWasmcart() {
	finish();
}

void AudioDriverWasmcart::pump_audio(float delta_ms) {
	if (!mix_buffer || !wc_audio_ring_ptr || !wc_audio_write_cursor_ptr) {
		return;
	}

	// Calculate how many frames to produce based on delta
	int frames = (int)(mix_rate * delta_ms / 1000.0f);
	if (frames <= 0) {
		frames = mix_rate / 60; // fallback: ~1 frame at 60fps
	}
	if (frames > buffer_frames) {
		frames = buffer_frames;
	}

	// Ask Godot's audio server to mix
	audio_server_process(frames, mix_buffer);

	// Write float32 stereo to wasmcart ring buffer
	uint32_t cap = wc_audio_cap;
	uint32_t cursor = *wc_audio_write_cursor_ptr;
	float *ring = wc_audio_ring_ptr;

	for (int i = 0; i < frames; i++) {
		// Godot internal format: 32-bit int, upper 16 bits are the sample
		float l = (float)(mix_buffer[i * 2 + 0] >> 16) / 32768.0f;
		float r = (float)(mix_buffer[i * 2 + 1] >> 16) / 32768.0f;
		uint32_t pos = ((cursor + i) % cap) * 2;
		ring[pos + 0] = l;
		ring[pos + 1] = r;
	}
	*wc_audio_write_cursor_ptr = cursor + frames;
}
