/*
 * Copyright 2025-2026 NXP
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

/* MCMGR MU channel index - used for passing startupData */
#define MCMGR_MU_CHANNEL 3

/* Recommended number of distinct RPMsg-Lite doorbells that can wait per MU: up to 4 links per core pair,
   2 vrings each. Overridden by Kconfig MCMGR_MU_RPMSG_DOORBELL_SLOTS. */
#define MCMGR_MU_RPMSG_DOORBELL_SLOTS_DEFAULT (8U)

#endif /* MCMGR_PLATFORM_H_ */
