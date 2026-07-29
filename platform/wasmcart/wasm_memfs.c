/*
 * wasm_memfs.c - Minimal in-memory filesystem for standalone WASM
 *
 * Implements __syscall_openat, __syscall_stat64, __syscall_fstat64, etc.
 * to serve files embedded by emscripten's --embed-file.
 *
 * Files are registered via _emscripten_fs_load_embedded_files() which
 * parses emscripten's embedded file data structure.
 *
 * File descriptors 10+ are used for in-memory files.
 * FD 0-2 remain as stdin/stdout/stderr.
 */

#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <fcntl.h>


/* Maximum files and open file descriptors — Godot may load many resources */
#define MEMFS_MAX_FILES 256
#define MEMFS_MAX_FDS   128
#define MEMFS_FD_BASE   10  /* File descriptors start at 10 */

/* Registered file entry */
typedef struct {
	const char *name;      /* File path (points into WASM memory) */
	const uint8_t *data;   /* File data (points into WASM memory) */
	uint32_t size;         /* File size */
} memfs_file_t;

/* Open file descriptor */
typedef struct {
	int file_idx;     /* Index into memfs_files, or -1 if unused */
	uint32_t offset;  /* Current read position */
} memfs_fd_t;

/* Exported so the host can access file data for WASI fd_read/fd_seek */
memfs_file_t memfs_files[MEMFS_MAX_FILES];
int memfs_file_count = 0;

memfs_fd_t memfs_fds[MEMFS_MAX_FDS];
static int memfs_fds_inited = 0;

/* Export pointers for the host to access */
__attribute__((export_name("memfs_get_files")))
memfs_file_t *memfs_get_files(void) { return memfs_files; }

__attribute__((export_name("memfs_get_fds")))
memfs_fd_t *memfs_get_fds(void) { return memfs_fds; }

__attribute__((export_name("memfs_get_file_count")))
int memfs_get_file_count(void) { return memfs_file_count; }

/* Register a file from C/C++ code (e.g. loaded via wc_load_asset) */
int memfs_register_file(const char *name, const uint8_t *data, uint32_t size) {
	if (memfs_file_count >= MEMFS_MAX_FILES) return -1;
	memfs_files[memfs_file_count].name = name;
	memfs_files[memfs_file_count].data = data;
	memfs_files[memfs_file_count].size = size;
	return memfs_file_count++;
}

static void memfs_init_fds(void) {
	if (!memfs_fds_inited) {
		for (int i = 0; i < MEMFS_MAX_FDS; i++)
			memfs_fds[i].file_idx = -1;
		memfs_fds_inited = 1;
	}
}

/* Find a file by name (try exact, then basename) */
static int memfs_find(const char *path) {
	if (!path) return -1;

	/* Skip leading ./ */
	while (path[0] == '.' && path[1] == '/') path += 2;
	/* Skip leading / */
	while (path[0] == '/') path++;

	for (int i = 0; i < memfs_file_count; i++) {
		const char *fname = memfs_files[i].name;
		/* Skip leading / in registered name too */
		while (fname[0] == '/') fname++;

		if (strcmp(path, fname) == 0)
			return i;
	}

	/* Try basename match */
	const char *basename = strrchr(path, '/');
	if (basename) {
		basename++;
		for (int i = 0; i < memfs_file_count; i++) {
			const char *fname = memfs_files[i].name;
			const char *fbase = strrchr(fname, '/');
			if (fbase) fbase++; else fbase = fname;
			if (strcmp(basename, fbase) == 0)
				return i;
		}
	}

	return -1;
}

/* ---- Emscripten embedded file loading ---- */

/*
 * Emscripten's embedded file data format:
 * Repeated entries of: { char* name, uint32_t len, char* content }
 * Terminated by a null name pointer.
 * All pointers are 32-bit (wasm32).
 */
void _emscripten_fs_load_embedded_files(void *ptr) {
	memfs_init_fds();

	uint32_t *p = (uint32_t *)ptr;

	while (*p != 0) {
		const char *name = (const char *)(uintptr_t)p[0];
		uint32_t len = p[1];
		const uint8_t *content = (const uint8_t *)(uintptr_t)p[2];
		p += 3;

		if (memfs_file_count < MEMFS_MAX_FILES) {
			memfs_files[memfs_file_count].name = name;
			memfs_files[memfs_file_count].data = content;
			memfs_files[memfs_file_count].size = len;
			memfs_file_count++;
		}
	}
}

/* ---- Syscall overrides (weak in emscripten standalone) ---- */

/* stat structure layout for emscripten/wasm32 (struct stat from musl) */
/* We only need to fill st_mode, st_size, and st_blksize */

#define S_IFREG_VAL  0100000
#define S_IFDIR_VAL  0040000

static void fill_stat(void *buf, uint32_t size, int is_dir) {
	/* Zero the entire stat struct (128 bytes should be enough) */
	memset(buf, 0, 128);
	uint32_t *st = (uint32_t *)buf;
	/* Based on musl's stat layout for wasm32:
	 * offset 0: st_dev (8 bytes)
	 * offset 8: st_ino (8 bytes)
	 * offset 16: st_mode (4 bytes)
	 * offset 20: st_nlink (4 bytes)
	 * offset 24: st_uid (4 bytes)
	 * offset 28: st_gid (4 bytes)
	 * offset 32: st_rdev (8 bytes)
	 * offset 40: st_size (8 bytes)
	 * offset 48: st_blksize (4 bytes)
	 * offset 52: st_blocks (8 bytes)
	 */
	st[4] = is_dir ? (S_IFDIR_VAL | 0755) : (S_IFREG_VAL | 0644);  /* st_mode at offset 16 */
	st[5] = 1;        /* st_nlink */
	/* st_size at offset 40 (as 64-bit) */
	uint8_t *b = (uint8_t *)buf;
	*(uint32_t *)(b + 40) = size;
	*(uint32_t *)(b + 44) = 0;  /* high 32 bits */
	*(uint32_t *)(b + 48) = 4096;  /* st_blksize */
}

int __syscall_openat(int dirfd, intptr_t path_ptr, int flags, ...) {
	memfs_init_fds();
	const char *path = (const char *)path_ptr;

	/* Handle special devices */
	if (!strcmp(path, "/dev/stdin")) return 0;
	if (!strcmp(path, "/dev/stdout")) return 1;
	if (!strcmp(path, "/dev/stderr")) return 2;
	if (!strcmp(path, "/dev/null")) return 2; /* redirect /dev/null to stderr */
	if (!strcmp(path, "/dev/urandom") || !strcmp(path, "/dev/random")) {
		/* Not a real device in WASM — use getentropy() instead */
		return -ENOENT;
	}

	int idx = memfs_find(path);
	if (idx < 0) {
		return -ENOENT;
	}

	/* Find free fd slot */
	for (int i = 0; i < MEMFS_MAX_FDS; i++) {
		if (memfs_fds[i].file_idx == -1) {
			memfs_fds[i].file_idx = idx;
			memfs_fds[i].offset = 0;
			return MEMFS_FD_BASE + i;
		}
	}

	return -EMFILE;  /* Too many open files */
}

int __syscall_stat64(intptr_t path_ptr, intptr_t buf_ptr) {
	const char *path = (const char *)path_ptr;

	/* Check if it's a file we have */
	int idx = memfs_find(path);
	if (idx >= 0) {
		fill_stat((void *)buf_ptr, memfs_files[idx].size, 0);
		return 0;
	}

	/* Pretend all directories exist */
	int len = strlen(path);
	if (len > 0 && path[len-1] == '/') {
		fill_stat((void *)buf_ptr, 0, 1);
		return 0;
	}

	/* Common paths that engines check for config/data dirs */
	if (strstr(path, "/.config") || strstr(path, "/userfs") ||
	    strstr(path, "/tmp") || strstr(path, "/dev")) {
		fill_stat((void *)buf_ptr, 0, 1);
		return 0;
	}

	return -ENOENT;
}

int __syscall_lstat64(intptr_t path_ptr, intptr_t buf_ptr) {
	return __syscall_stat64(path_ptr, buf_ptr);
}

int __syscall_newfstatat(int dirfd, intptr_t path_ptr, intptr_t buf_ptr, int flags) {
	return __syscall_stat64(path_ptr, buf_ptr);
}

int __syscall_mkdirat(int dirfd, intptr_t path_ptr, int mode) {
	/* Pretend mkdir always succeeds */
	return 0;
}

int __syscall_fstat64(int fd, intptr_t buf_ptr) {
	if (fd >= MEMFS_FD_BASE && fd < MEMFS_FD_BASE + MEMFS_MAX_FDS) {
		int slot = fd - MEMFS_FD_BASE;
		if (memfs_fds[slot].file_idx >= 0) {
			int idx = memfs_fds[slot].file_idx;
			fill_stat((void *)buf_ptr, memfs_files[idx].size, 0);
			return 0;
		}
	}
	/* For stdin/stdout/stderr */
	if (fd >= 0 && fd <= 2) {
		fill_stat((void *)buf_ptr, 0, 0);
		return 0;
	}
	return -EBADF;
}

/* ---- WASI fd operations ---- */
/* These override the host-provided WASI imports.
 * We handle our in-memory file descriptors here;
 * for stdin/stdout/stderr we return 0 (no-op). */

/* WASI iovec structure */
typedef struct {
	uint32_t buf;
	uint32_t buf_len;
} wasi_iovec_t;

/*
 * WASI fd_read/fd_seek/fd_close overrides.
 *
 * musl's __stdio_read calls __wasi_fd_read directly (WASI import),
 * bypassing any C-level read() override. To handle our in-memory files,
 * we provide __wasi_fd_read, __wasi_fd_seek, __wasi_fd_close as C functions.
 *
 * These become strong symbols that the linker uses instead of WASI imports
 * for internal calls. For stdin/stdout/stderr, we delegate to the actual
 * WASI imports which we declare with different names.
 */

#include <wasi/api.h>
#include <unistd.h>
#include <sys/types.h>

/* Import the real WASI functions under aliased names */
#ifdef __wasm__
__attribute__((import_module("wasi_snapshot_preview1"), import_name("fd_read")))
extern __wasi_errno_t __wasi_fd_read_host(__wasi_fd_t fd, const __wasi_iovec_t *iovs, size_t iovs_len, __wasi_size_t *nread);

__attribute__((import_module("wasi_snapshot_preview1"), import_name("fd_write")))
extern __wasi_errno_t __wasi_fd_write_host(__wasi_fd_t fd, const __wasi_ciovec_t *iovs, size_t iovs_len, __wasi_size_t *nwritten);

__attribute__((import_module("wasi_snapshot_preview1"), import_name("fd_seek")))
extern __wasi_errno_t __wasi_fd_seek_host(__wasi_fd_t fd, __wasi_filedelta_t offset, __wasi_whence_t whence, __wasi_filesize_t *newoffset);

__attribute__((import_module("wasi_snapshot_preview1"), import_name("fd_close")))
extern __wasi_errno_t __wasi_fd_close_host(__wasi_fd_t fd);
#endif

/* Override __wasi_fd_read — musl calls this for buffered I/O */
__wasi_errno_t __wasi_fd_read(__wasi_fd_t fd, const __wasi_iovec_t *iovs, size_t iovs_len, __wasi_size_t *nread) {
	memfs_init_fds();

	if (fd >= MEMFS_FD_BASE && fd < MEMFS_FD_BASE + MEMFS_MAX_FDS) {
		int slot = fd - MEMFS_FD_BASE;
		if (memfs_fds[slot].file_idx < 0) {
			*nread = 0;
			return __WASI_ERRNO_BADF;
		}
		int idx = memfs_fds[slot].file_idx;
		uint32_t total = 0;
		uint32_t offset = memfs_fds[slot].offset;

		for (size_t i = 0; i < iovs_len; i++) {
			uint8_t *dest = iovs[i].buf;
			uint32_t len = iovs[i].buf_len;
			uint32_t avail = memfs_files[idx].size - offset;
			uint32_t to_read = len < avail ? len : avail;

			if (to_read > 0) {
				memcpy(dest, memfs_files[idx].data + offset, to_read);
				offset += to_read;
				total += to_read;
			}
			if (to_read < len) break; /* EOF */
		}

		memfs_fds[slot].offset = offset;
		*nread = total;
		return __WASI_ERRNO_SUCCESS;
	}

#ifdef __wasm__
	return __wasi_fd_read_host(fd, iovs, iovs_len, nread);
#else
	*nread = 0;
	return __WASI_ERRNO_SUCCESS;
#endif
}

/* Override __wasi_fd_seek — musl calls this for fseek */
__wasi_errno_t __wasi_fd_seek(__wasi_fd_t fd, __wasi_filedelta_t offset, __wasi_whence_t whence, __wasi_filesize_t *newoffset) {
	memfs_init_fds();

	if (fd >= MEMFS_FD_BASE && fd < MEMFS_FD_BASE + MEMFS_MAX_FDS) {
		int slot = fd - MEMFS_FD_BASE;
		if (memfs_fds[slot].file_idx < 0) return __WASI_ERRNO_BADF;

		int idx = memfs_fds[slot].file_idx;
		int64_t newpos;

		switch (whence) {
		case __WASI_WHENCE_SET:
			newpos = offset;
			break;
		case __WASI_WHENCE_CUR:
			newpos = (int64_t)memfs_fds[slot].offset + offset;
			break;
		case __WASI_WHENCE_END:
			newpos = (int64_t)memfs_files[idx].size + offset;
			break;
		default:
			return __WASI_ERRNO_INVAL;
		}

		if (newpos < 0) newpos = 0;
		if (newpos > (int64_t)memfs_files[idx].size) newpos = memfs_files[idx].size;

		memfs_fds[slot].offset = (uint32_t)newpos;
		if (newoffset) *newoffset = (uint64_t)newpos;
		return __WASI_ERRNO_SUCCESS;
	}

#ifdef __wasm__
	return __wasi_fd_seek_host(fd, offset, whence, newoffset);
#else
	if (newoffset) *newoffset = 0;
	return __WASI_ERRNO_SUCCESS;
#endif
}

/* Override __wasi_fd_close */
__wasi_errno_t __wasi_fd_close(__wasi_fd_t fd) {
	memfs_init_fds();

	if (fd >= MEMFS_FD_BASE && fd < MEMFS_FD_BASE + MEMFS_MAX_FDS) {
		int slot = fd - MEMFS_FD_BASE;
		memfs_fds[slot].file_idx = -1;
		memfs_fds[slot].offset = 0;
		return __WASI_ERRNO_SUCCESS;
	}

#ifdef __wasm__
	return __wasi_fd_close_host(fd);
#else
	return __WASI_ERRNO_SUCCESS;
#endif
}

/* Override __wasi_fd_write — needed for printf/stdout */
__wasi_errno_t __wasi_fd_write(__wasi_fd_t fd, const __wasi_ciovec_t *iovs, size_t iovs_len, __wasi_size_t *nwritten) {
	/* Pass stdout/stderr through to the host so output is visible */
	if (fd <= 2) {
#ifdef __wasm__
		return __wasi_fd_write_host(fd, iovs, iovs_len, nwritten);
#else
		__wasi_size_t total = 0;
		for (size_t i = 0; i < iovs_len; i++)
			total += iovs[i].buf_len;
		*nwritten = total;
		return __WASI_ERRNO_SUCCESS;
#endif
	}

	/* For memfs fds, writes are no-ops (read-only filesystem) */
	if (fd >= MEMFS_FD_BASE && fd < MEMFS_FD_BASE + MEMFS_MAX_FDS) {
		__wasi_size_t total = 0;
		for (size_t i = 0; i < iovs_len; i++)
			total += iovs[i].buf_len;
		*nwritten = total;
		return __WASI_ERRNO_SUCCESS;
	}

	*nwritten = 0;
	return __WASI_ERRNO_BADF;
}

/* getcwd — return a fixed working directory */
char *getcwd(char *buf, size_t size) {
	const char *cwd = "/";
	if (!buf) {
		/* POSIX says malloc a buffer if buf is NULL */
		buf = (char *)malloc(size > 0 ? size : 2);
		if (!buf) return NULL;
	}
	if (size < 2) {
		errno = ERANGE;
		return NULL;
	}
	buf[0] = '/';
	buf[1] = '\0';
	return buf;
}

int chdir(const char *path) {
	return 0; /* pretend success */
}

/* C-level open/stat/read/write/lseek/close for code that uses them directly.
 * In Emscripten standalone WASM mode, fopen() may go through open() directly
 * to WASI calls, bypassing __syscall_openat. We override open() to catch file
 * opens at the POSIX level. */

#include <fcntl.h>
#include <stdarg.h>

int open(const char *pathname, int flags, ...) {
	memfs_init_fds();

	/* Handle special devices */
	if (!strcmp(pathname, "/dev/stdin")) return 0;
	if (!strcmp(pathname, "/dev/stdout")) return 1;
	if (!strcmp(pathname, "/dev/stderr")) return 2;
	if (!strcmp(pathname, "/dev/null")) return 2;

	int idx = memfs_find(pathname);
	if (idx >= 0) {
		/* Find free fd slot */
		for (int i = 0; i < MEMFS_MAX_FDS; i++) {
			if (memfs_fds[i].file_idx == -1) {
				memfs_fds[i].file_idx = idx;
				memfs_fds[i].offset = 0;
				return MEMFS_FD_BASE + i;
			}
		}
		return -1; /* Too many open files */
	}

	return -1; /* File not found */
}

int stat(const char *pathname, struct stat *statbuf) {
	int idx = memfs_find(pathname);
	if (idx >= 0) {
		memset(statbuf, 0, sizeof(struct stat));
		statbuf->st_mode = S_IFREG | 0644;
		statbuf->st_nlink = 1;
		statbuf->st_size = memfs_files[idx].size;
		statbuf->st_blksize = 4096;
		return 0;
	}

	/* Pretend directories exist for common paths */
	int len = strlen(pathname);
	if (len > 0 && pathname[len-1] == '/') {
		memset(statbuf, 0, sizeof(struct stat));
		statbuf->st_mode = S_IFDIR | 0755;
		statbuf->st_nlink = 2;
		return 0;
	}
	if (strstr(pathname, "/.config") || strstr(pathname, "/userfs") ||
	    strstr(pathname, "/tmp") || strstr(pathname, "/dev")) {
		memset(statbuf, 0, sizeof(struct stat));
		statbuf->st_mode = S_IFDIR | 0755;
		statbuf->st_nlink = 2;
		return 0;
	}

	errno = ENOENT;
	return -1;
}

int lstat(const char *pathname, struct stat *statbuf) {
	return stat(pathname, statbuf);
}

int fstat(int fd, struct stat *statbuf) {
	if (fd >= MEMFS_FD_BASE && fd < MEMFS_FD_BASE + MEMFS_MAX_FDS) {
		int slot = fd - MEMFS_FD_BASE;
		if (memfs_fds[slot].file_idx >= 0) {
			int idx = memfs_fds[slot].file_idx;
			memset(statbuf, 0, sizeof(struct stat));
			statbuf->st_mode = S_IFREG | 0644;
			statbuf->st_nlink = 1;
			statbuf->st_size = memfs_files[idx].size;
			statbuf->st_blksize = 4096;
			return 0;
		}
	}
	if (fd >= 0 && fd <= 2) {
		memset(statbuf, 0, sizeof(struct stat));
		return 0;
	}
	errno = EBADF;
	return -1;
}

ssize_t read(int fd, void *buf, size_t count) {
	memfs_init_fds();

	if (fd >= MEMFS_FD_BASE && fd < MEMFS_FD_BASE + MEMFS_MAX_FDS) {
		int slot = fd - MEMFS_FD_BASE;
		if (memfs_fds[slot].file_idx < 0) return -1;
		int idx = memfs_fds[slot].file_idx;
		uint32_t avail = memfs_files[idx].size - memfs_fds[slot].offset;
		if (count > avail) count = avail;
		if (count > 0) {
			memcpy(buf, memfs_files[idx].data + memfs_fds[slot].offset, count);
			memfs_fds[slot].offset += count;
		}
		return (ssize_t)count;
	}
	return 0;
}

ssize_t write(int fd, const void *buf, size_t count) {
	__wasi_ciovec_t iov;
	iov.buf = (const uint8_t *)buf;
	iov.buf_len = count;
	__wasi_size_t nwritten = 0;
	__wasi_fd_write(fd, &iov, 1, &nwritten);
	return (ssize_t)nwritten;
}

off_t lseek(int fd, off_t offset, int whence) {
	__wasi_filesize_t newoffset = 0;
	__wasi_errno_t ret = __wasi_fd_seek(fd, (__wasi_filedelta_t)offset, whence, &newoffset);
	if (ret != __WASI_ERRNO_SUCCESS) return -1;
	return (off_t)newoffset;
}

int close(int fd) {
	return __wasi_fd_close(fd);
}

/* writev/readv */
ssize_t writev(int fd, const void *iov_ptr, int iovcnt) {
	struct iov_t { void *base; size_t len; };
	const struct iov_t *iov = (const struct iov_t *)iov_ptr;
	ssize_t total = 0;
	for (int i = 0; i < iovcnt; i++) {
		ssize_t ret = write(fd, iov[i].base, iov[i].len);
		if (ret < 0) return ret;
		total += ret;
	}
	return total;
}

ssize_t readv(int fd, const void *iov_ptr, int iovcnt) {
	struct iov_t { void *base; size_t len; };
	const struct iov_t *iov = (const struct iov_t *)iov_ptr;
	ssize_t total = 0;
	for (int i = 0; i < iovcnt; i++) {
		ssize_t ret = read(fd, iov[i].base, iov[i].len);
		if (ret < 0) return (total > 0) ? total : ret;
		total += ret;
		if ((size_t)ret < iov[i].len) break;
	}
	return total;
}

/* access() - check file accessibility */
int access(const char *path, int mode) {
	if (!path) return -1;
	int idx = memfs_find(path);
	if (idx >= 0) return 0;

	int len = strlen(path);
	if (len > 0 && path[len-1] == '/') return 0;
	if (strstr(path, "/.config") || strstr(path, "/userfs") ||
	    strstr(path, "/tmp") || strstr(path, "/dev")) return 0;

	return -1;
}

/* ---- abort() override for debugging ---- */
void abort(void) {
	printf("[memfs] abort() called!\n");
	/* Trigger a WASM unreachable trap so the host sees it */
	__builtin_trap();
}

/* ---- Entropy source for mbedTLS ---- */
/* WASM has no /dev/urandom or getrandom(). We define MBEDTLS_NO_PLATFORM_ENTROPY
 * and MBEDTLS_ENTROPY_HARDWARE_ALT in detect.py, so mbedTLS calls
 * mbedtls_hardware_poll() instead of trying /dev/urandom. */

#ifdef __wasm__
#include <wasi/api.h>
#endif

static uint64_t _entropy_state = 0;

static uint64_t _xorshift64(uint64_t *state) {
	uint64_t x = *state;
	x ^= x << 13;
	x ^= x >> 7;
	x ^= x << 17;
	*state = x;
	return x;
}

static void _entropy_seed(void) {
	if (_entropy_state == 0) {
#ifdef __wasm__
		__wasi_timestamp_t ts = 0;
		__wasi_clock_time_get(__WASI_CLOCKID_MONOTONIC, 1, &ts);
		_entropy_state = (uint64_t)ts;
#endif
		if (_entropy_state == 0) _entropy_state = 0xDEADBEEFCAFE1234ULL;
		for (int i = 0; i < 10; i++) _xorshift64(&_entropy_state);
	}
}

/* mbedTLS ENTROPY_HARDWARE_ALT callback */
int mbedtls_hardware_poll(void *data, unsigned char *output, size_t len, size_t *olen) {
	_entropy_seed();
	for (size_t i = 0; i < len;) {
		uint64_t r = _xorshift64(&_entropy_state);
		size_t chunk = (len - i) < 8 ? (len - i) : 8;
		memcpy(output + i, &r, chunk);
		i += chunk;
	}
	if (olen) *olen = len;
	return 0;
}

/* Also provide getentropy for anything else that needs it */
int getentropy(void *buffer, size_t length) {
	size_t olen;
	return mbedtls_hardware_poll(NULL, (unsigned char *)buffer, length, &olen);
}
