/**
 * @file        ws28_version.h
 * @brief       The version of ws28, written by libNIMA from libnima.yml.
 *
 * Change version: in libnima.yml, not this file. libNIMA writes it again on every
 * install, and its editor whenever it saves libnima.yml.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef WS28_VERSION_H
#define WS28_VERSION_H

#define WS28_VERSION_MAJOR      4
#define WS28_VERSION_MINOR      0
#define WS28_VERSION_PATCH      0

/** The version as one number, for #if WS28_VERSION >= WS28_VERSION_OF(1, 2, 0). */
#define WS28_VERSION_OF(major, minor, patch)  ((major) * 65536UL + (minor) * 256UL + (patch))
#define WS28_VERSION            WS28_VERSION_OF(WS28_VERSION_MAJOR, WS28_VERSION_MINOR, WS28_VERSION_PATCH)

/** The version as text, such as "1.2.0", made from the three numbers. */
#define WS28_VERSION_STRING     WS28_VERSION_TEXT(WS28_VERSION_MAJOR) "." \
                                WS28_VERSION_TEXT(WS28_VERSION_MINOR) "." \
                                WS28_VERSION_TEXT(WS28_VERSION_PATCH)
#define WS28_VERSION_TEXT(x)    WS28_VERSION_TEXT_(x)
#define WS28_VERSION_TEXT_(x)   #x

#endif /* WS28_VERSION_H */
