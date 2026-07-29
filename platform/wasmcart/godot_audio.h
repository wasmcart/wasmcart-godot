/**************************************************************************/
/*  godot_audio.h                                                         */
/**************************************************************************/
/*  wasmcart platform — stub replacements for godot_audio_* functions     */
/*  The web platform calls these to reach Web Audio API.                  */
/*  wasmcart uses a direct PCM ring buffer instead.                       */
/**************************************************************************/

#ifndef GODOT_AUDIO_H
#define GODOT_AUDIO_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>

// Audio context
static inline int godot_audio_has_worklet() { return 0; }
static inline int godot_audio_has_script_processor() { return 0; }
static inline int godot_audio_init(int p_mix_rate, int p_nb_channels, int p_latency, void (*p_state_change)(int), void (*p_latency_update)(float)) { return 0; }
static inline void godot_audio_resume() {}
static inline int godot_audio_input_start() { return -1; }
static inline void godot_audio_input_stop() {}

// Worklet
static inline int godot_audio_worklet_create(int p_channels) { return 0; }
static inline void godot_audio_worklet_start(float *p_out_buf, int p_out_buf_size, float *p_in_buf, int p_in_buf_size, int *p_state) {}
static inline void godot_audio_worklet_start_no_threads(float *p_out_buf, int p_out_buf_size, void (*p_process_cb)(int, int), void (*p_capture_cb)(int, int)) {}
static inline int godot_audio_worklet_state_add(int *p_state, int p_idx, int p_value) { return 0; }
static inline int godot_audio_worklet_state_get(int *p_state, int p_idx) { return 0; }
static inline int godot_audio_worklet_state_wait(int32_t *p_state, int p_idx, int32_t p_expected, int p_timeout) { return 0; }

// Script processor
static inline int godot_audio_script_create(int p_buffer_size, int p_channels) { return 0; }
static inline void godot_audio_script_start(float *p_out_buf, int p_out_buf_size, void (*p_process_cb)(), void (*p_capture_cb)()) {}

// Sample API
static inline int godot_audio_sample_stream_is_registered(const char *p_stream_object_id) { return 0; }
static inline void godot_audio_sample_register_stream(const char *p_stream_object_id, float *p_frames_buf, int p_frames_total, const char *p_loop_mode, int p_loop_begin, int p_loop_end) {}
static inline void godot_audio_sample_unregister_stream(const char *p_stream_object_id) {}
static inline void godot_audio_sample_start(const char *p_playback_object_id, const char *p_stream_object_id, int p_bus_index, float p_offset, float *p_volume_ptr) {}
static inline void godot_audio_sample_stop(const char *p_playback_object_id) {}
static inline void godot_audio_sample_set_pause(const char *p_playback_object_id, int p_paused) {}
static inline int godot_audio_sample_is_active(const char *p_playback_object_id) { return 0; }
static inline double godot_audio_sample_get_pos(const char *p_playback_object_id) { return 0.0; }
static inline void godot_audio_sample_update_pitch_scale(const char *p_playback_object_id, float p_pitch_scale) {}
static inline void godot_audio_sample_set_volumes_linear(const char *p_playback_object_id, int *p_buses_at, float *p_volumes, int p_count) {}
static inline void godot_audio_sample_bus_set_count(int p_count) {}
static inline void godot_audio_sample_bus_remove(int p_index) {}
static inline void godot_audio_sample_bus_add(int p_at_pos) {}
static inline void godot_audio_sample_bus_move(int p_bus, int p_to_pos) {}
static inline void godot_audio_sample_bus_set_send(int p_bus, int p_send_index) {}
static inline void godot_audio_sample_bus_set_volume_db(int p_bus, float p_volume_db) {}
static inline void godot_audio_sample_bus_set_solo(int p_bus, int p_enable) {}
static inline void godot_audio_sample_bus_set_mute(int p_bus, int p_enable) {}
static inline void godot_audio_sample_set_finished_callback(void (*p_callback)(const char *)) {}

#ifdef __cplusplus
}
#endif

#endif // GODOT_AUDIO_H
