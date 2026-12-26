/*
 * build_id.h - the id of this build: "<yyyymmdd-hhmmss>-<commit>", with "+" after the commit
 * when the build had changes not committed. Made new on every build (build_id.cmake); the ELF of
 * the build is kept under the same id (keep_elf.cmake), so a logged FAULT is looked up in the
 * build that crashed (tools/rp2350pc_fault.sh).
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#ifndef BUILD_ID_H
#define BUILD_ID_H

#define BUILD_ID_BYTES 32u /* room for the id and its end zero */

extern const char g_rp2350pc_build_id[];

#endif
