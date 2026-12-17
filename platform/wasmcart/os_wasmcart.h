/**************************************************************************/
/*  os_wasmcart.h                                                         */
/**************************************************************************/
/*                    wasmcart platform for Godot Engine                   */
/**************************************************************************/

#ifndef OS_WASMCART_H
#define OS_WASMCART_H

#include "audio_driver_wasmcart.h"
#include "godot_js.h"

#include "core/input/input.h"
#include "core/os/main_loop.h"
#include "drivers/unix/os_unix.h"
#include "servers/audio/audio_server.h"

class OS_Wasmcart : public OS_Unix {
	MainLoop *main_loop = nullptr;
	AudioDriverWasmcart audio_driver;

protected:
	void initialize() override;
	void set_main_loop(MainLoop *p_main_loop) override;
	void delete_main_loop() override;
	void finalize() override;
	bool _check_internal_feature_support(const String &p_feature) override;

public:
	static OS_Wasmcart *get_singleton();

	void initialize_joypads() override;

	MainLoop *get_main_loop() const override;
	bool main_loop_iterate();

	Error execute(const String &p_path, const List<String> &p_arguments, String *r_pipe = nullptr, int *r_exitcode = nullptr, bool read_stderr = false, Mutex *p_pipe_mutex = nullptr, bool p_open_console = false) override;
	Dictionary execute_with_pipe(const String &p_path, const List<String> &p_arguments, bool p_blocking = true) override;
	Error create_process(const String &p_path, const List<String> &p_arguments, ProcessID *r_child_id = nullptr, bool p_open_console = false) override;
	Error kill(const ProcessID &p_pid) override;
	int get_process_id() const override;
	bool is_process_running(const ProcessID &p_pid) const override;
	int get_process_exit_code(const ProcessID &p_pid) const override;
	int get_processor_count() const override;
	String get_unique_id() const override;
	int get_default_thread_pool_size() const override { return 1; }

	String get_executable_path() const override;
	Error shell_open(const String &p_uri) override;
	String get_name() const override;

	Error get_entropy(uint8_t *r_buffer, int p_bytes) override;
	uint64_t get_ticks_usec() const override;
	void add_frame_delay(bool p_can_draw, bool p_wake_for_events) override {}

	void vibrate_handheld(int p_duration_ms, float p_amplitude) override {}

	String get_cache_path() const override;
	String get_config_path() const override;
	String get_data_path() const override;
	String get_user_data_dir(const String &p_user_dir) const override;

	bool is_userfs_persistent() const override;

	void alert(const String &p_alert, const String &p_title = "ALERT!") override;

	AudioDriverWasmcart *get_audio_driver() { return &audio_driver; }

	OS_Wasmcart();
};

#endif // OS_WASMCART_H
