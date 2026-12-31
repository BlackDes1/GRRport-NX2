/* SPDX-License-Identifier: GPL-2.0-or-later */
/* For the generator on Windows, which has one thread. */
#pragma once
typedef int pthread_mutex_t, pthread_once_t, pthread_key_t, pthread_t, pthread_attr_t;
#define PTHREAD_MUTEX_INITIALIZER 0
#define PTHREAD_ONCE_INIT 0
static inline int pthread_mutex_lock(pthread_mutex_t *m) { (void)m; return 0; }
static inline int pthread_mutex_unlock(pthread_mutex_t *m) { (void)m; return 0; }
static inline int pthread_once(pthread_once_t *o, void (*f)(void)) { if (!*o) { *o = 1; f(); } return 0; }
static inline int pthread_key_create(pthread_key_t *k, void (*f)(void *)) { (void)k; (void)f; return 0; }
static inline int pthread_setspecific(pthread_key_t k, const void *v) { (void)k; (void)v; return 0; }
static inline void *pthread_getspecific(pthread_key_t k) { (void)k; return 0; }
static inline pthread_t pthread_self(void) { return 0; }
static inline int pthread_getname_np(pthread_t t, char *s, unsigned long long n) { (void)t; if (n) *s = 0; return 0; }
static inline int pthread_create(pthread_t *t, const void *a, void *(*f)(void *), void *v) { (void)t; (void)a; (void)f; (void)v; return 1; }
static inline int pthread_detach(pthread_t t) { (void)t; return 0; }
