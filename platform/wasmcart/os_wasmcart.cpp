/**************************************************************************/
/*  os_wasmcart.cpp                                                       */
/**************************************************************************/
/*                    wasmcart platform for Godot Engine                   */
/**************************************************************************/

#include "os_wasmcart.h"
#include <wasi/api.h>

#include "display_server_wasmcart.h"

#include "core/config/project_settings.h"
#include "core/io/ip.h"
#include "drivers/unix/dir_access_unix.h"
#include "drivers/unix/file_access_unix.h"
#include "main/main.h"

#include <stdlib.h>

// Stub IP implementation — no networking on wasmcart
class IPWasmcart : public IP {
	virtual void _resolve_hostname(List<IPAddress> &r_addresses, const String &p_hostname, Type p_type = TYPE_ANY) const override {}
	virtual void get_local_interfaces(HashMap<String, Interface_Info> *r_interfaces) const override {}
public:
	static void register_creator() { IP::_create = []() -> IP * { return memnew(IPWasmcart); }; }
};

// Time struct filled by host before each wc_render() call
typedef struct {
	double time_ms;
	double delta_ms;
	uint32_t frame;
} wc_time_t;
extern wc_time_t time_info;

// Lifecycle

void OS_Wasmcart::initialize() {
	OS_Unix::initialize_core();
	DisplayServerWasmcart::register_wasmcart_driver();
}

void OS_Wasmcart::set_main_loop(MainLoop *p_main_loop) {
	main_loop = p_main_loop;
}

MainLoop *OS_Wasmcart::get_main_loop() const {
	return main_loop;
}

bool OS_Wasmcart::main_loop_iterate() {
	DisplayServer::get_singleton()->process_events();
	return Main::iteration();
}

void OS_Wasmcart::delete_main_loop() {
	if (main_loop) {
		memdelete(main_loop);
	}
	main_loop = nullptr;
}

void OS_Wasmcart::finalize() {
	delete_main_loop();
}

// System info

void OS_Wasmcart::alert(const String &p_alert, const String &p_title) {
	// No-op in wasmcart — no dialog boxes
}

Error OS_Wasmcart::execute(const String &p_path, const List<String> &p_arguments, String *r_pipe, int *r_exitcode, bool read_stderr, Mutex *p_pipe_mutex, bool p_open_console) {
	return ERR_UNAVAILABLE;
}

Dictionary OS_Wasmcart::execute_with_pipe(const String &p_path, const List<String> &p_arguments, bool p_blocking) {
	ERR_FAIL_V_MSG(Dictionary(), "OS::execute_with_pipe is not available on wasmcart.");
}

Error OS_Wasmcart::create_process(const String &p_path, const List<String> &p_arguments, ProcessID *r_child_id, bool p_open_console) {
	return ERR_UNAVAILABLE;
}

Error OS_Wasmcart::kill(const ProcessID &p_pid) {
	return ERR_UNAVAILABLE;
}

int OS_Wasmcart::get_process_id() const {
	return 0;
}

bool OS_Wasmcart::is_process_running(const ProcessID &p_pid) const {
	return false;
}

int OS_Wasmcart::get_process_exit_code(const ProcessID &p_pid) const {
	return -1;
}

int OS_Wasmcart::get_processor_count() const {
	return 1;
}

String OS_Wasmcart::get_unique_id() const {
	return "wasmcart";
}

bool OS_Wasmcart::_check_internal_feature_support(const String &p_feature) {
	if (p_feature == "wasmcart") {
		return true;
	}
	return false;
}

String OS_Wasmcart::get_executable_path() const {
	return OS::get_executable_path();
}

Error OS_Wasmcart::shell_open(const String &p_uri) {
	return ERR_UNAVAILABLE;
}

String OS_Wasmcart::get_name() const {
	return "Wasmcart";
}

// Paths — all in-memory / tmp

String OS_Wasmcart::get_user_data_dir(const String &p_user_dir) const {
	return String("/userfs").path_join(p_user_dir).replace("\\", "/");
}

String OS_Wasmcart::get_cache_path() const {
	return "/tmp/cache";
}

String OS_Wasmcart::get_config_path() const {
	return "/tmp/config";
}

String OS_Wasmcart::get_data_path() const {
	return "/tmp/data";
}

bool OS_Wasmcart::is_userfs_persistent() const {
	return false; // wasmcart save data is separate
}

uint64_t OS_Wasmcart::get_ticks_usec() const {
	// Use host-provided time. If delta is too small (headless mode), simulate 16ms/frame
	// to ensure consistent animation speed regardless of host execution speed.
	double delta = time_info.delta_ms;
	if (delta < 1.0) {
		delta = 16.667; // Simulate ~60fps
	}
	// Use frame-based virtual clock: accumulate deltas
	static double virtual_time_ms = 0.0;
	static uint32_t last_frame = 0;
	if (time_info.frame != last_frame) {
		virtual_time_ms += delta;
		last_frame = time_info.frame;
	}
	return (uint64_t)(virtual_time_ms * 1000.0);
}

void OS_Wasmcart::initialize_joypads() {
	// Joypads handled via wasmcart pad polling in DisplayServerWasmcart
}

OS_Wasmcart *OS_Wasmcart::get_singleton() {
	return static_cast<OS_Wasmcart *>(OS::get_singleton());
}

OS_Wasmcart::OS_Wasmcart() {
	setenv("LANG", "en", true);

	IPWasmcart::register_creator();
	AudioDriverManager::add_driver(&audio_driver);

	Vector<Logger *> loggers;
	loggers.push_back(memnew(StdLogger));
	_set_logger(memnew(CompositeLogger(loggers)));
}


Error OS_Wasmcart::get_entropy(uint8_t *r_buffer, int p_bytes) {
	return __wasi_random_get(r_buffer, p_bytes) == 0 ? OK : FAILED;
}
