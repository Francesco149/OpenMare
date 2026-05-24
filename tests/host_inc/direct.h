/*
 * host_inc/direct.h — MSVC-flavoured directory ops, mapped to POSIX
 * for the HOST gcc test build.  See tests/host_inc/windows.h for the
 * shim's overall rationale.
 *
 * test_glcfg.c uses _mkdir / _chdir / _rmdir; POSIX has them under
 * different names + a different first-arg type for mkdir.  The
 * wrappers live in tests/host_compat.c so we don't drop a function
 * body into the header.
 */
#ifndef OPENMARE_HOST_INC_DIRECT_H
#define OPENMARE_HOST_INC_DIRECT_H

#ifdef __cplusplus
extern "C" {
#endif

int _mkdir(const char *path);
int _chdir(const char *path);
int _rmdir(const char *path);

#ifdef __cplusplus
}
#endif

#endif /* OPENMARE_HOST_INC_DIRECT_H */
