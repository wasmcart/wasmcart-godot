/**************************************************************************/
/*  audio_driver_wasmcart.h                                               */
/**************************************************************************/
/*                    wasmcart platform for Godot Engine                   */
/**************************************************************************/

#ifndef AUDIO_DRIVER_WASMCART_H
#define AUDIO_DRIVER_WASMCART_H

#include "servers/audio/audio_driver.h"

// Shared with wasmcart_main.cpp
extern float *wc_audio_ring_ptr;
extern uint32_t *wc_audio_write_cursor_ptr;
extern uint32_t wc_audio_cap;
extern uint32_t wc_audio_sample_rate;

class AudioDriverWasmcart : public AudioDriver {
	int mix_rate = 44100;
	int buffer_frames = 1024;
	int32_t *mix_buffer = nullptr;

public:
	virtual const char *get_name() const override { return "wasmcart"; }

	virtual Error init() override;
	virtual void start() override {}
	virtual int get_mix_rate() const override { return mix_rate; }
	virtual SpeakerMode get_speaker_mode() const override { return SPEAKER_MODE_STEREO; }
	virtual void lock() override {} // Single-threaded
	virtual void unlock() override {}
	virtual void finish() override;

	// Called each frame from wc_render() to pump audio
	void pump_audio(float delta_ms);

	AudioDriverWasmcart() {}
	~AudioDriverWasmcart();
};

#endif // AUDIO_DRIVER_WASMCART_H
