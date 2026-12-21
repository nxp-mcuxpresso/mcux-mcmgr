/*
 * Copyright 2026 NXP
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */
#ifndef MCMGR_PLATFORM_H_
#define MCMGR_PLATFORM_H_

#include <stdint.h>

/* Count of cores in the system */
#define MCMGR_CORECOUNT 4

/* Count of memory regions in the system */
#define MCMGR_MEMREGCOUNT 2

/* Shared memory mailboxes used to exchange 32-bit MCMGR payload data.
 * The event controller/event bus is used only as a doorbell, the payload itself
 * is stored in this shared memory and therefore has to stay accessible from both cores.
 */
#define MCMGR_SHMEM_BASE_ADDR             (0x21080000UL)
#define MCMGR_SHMEM_CORE0_TO_CORE1_OFFSET (0x00000000UL)
#define MCMGR_SHMEM_CORE1_TO_CORE0_OFFSET (0x00000010UL)
#define MCMGR_SHMEM_CORE0_TO_CORE1_ADDR   (MCMGR_SHMEM_BASE_ADDR + MCMGR_SHMEM_CORE0_TO_CORE1_OFFSET)
#define MCMGR_SHMEM_CORE1_TO_CORE0_ADDR   (MCMGR_SHMEM_BASE_ADDR + MCMGR_SHMEM_CORE1_TO_CORE0_OFFSET)

/* MCMGR used EVENT_CTRL line index - used for inter-core doorbell */
#define MCMGR_EVENT_CTRL_LINE_IDX 1U /* kEVENT_CTRL_IN_NSS_CM_SYNC0 / kEVENT_CTRL_OUT_NSS_SYNC0 */

#endif                               /* MCMGR_PLATFORM_H_ */
