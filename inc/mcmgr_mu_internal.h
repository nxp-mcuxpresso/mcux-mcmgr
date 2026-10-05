/*
 * Copyright 2026 NXP
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#ifndef MCMGR_MU_INTERNAL_H
#define MCMGR_MU_INTERNAL_H

#include <stdbool.h>
#include <stdint.h>
#include "fsl_mu.h"
#include "mcmgr.h"

/*!
 * @addtogroup mcmgr_internal
 * @{
 */

/*! @brief Number of forced messages that can wait per MU instance. One per RPMsg-Lite vring is enough. */
#ifndef MCMGR_MU_FORCED_QUEUE_SIZE
#define MCMGR_MU_FORCED_QUEUE_SIZE (2U)
#endif

/*!
 * @brief Send a message through the MCMGR MU channel.
 *
 * The blocking send waits until the peer has read the previous message, then writes.
 * The forced send never waits and never overwrites a message the peer has not read yet:
 * if the TX register is occupied, the message is queued and written from the MU TX empty interrupt.
 * An identical message that is already queued is not queued again.
 *
 * @param[in] base MU instance connected to the target core.
 * @param[in] msg Packed MCMGR message (event type in bits 31..16, event data in bits 15..0).
 * @param[in] forcedWrite false for the blocking send, true for the forced send.
 *
 * @return kStatus_MCMGR_Success on success, kStatus_MCMGR_Error when the blocking send times out
 *         (MCMGR_BUSY_POLL_COUNT) or the forced queue is full.
 */
mcmgr_status_t mcmgr_mu_send(MU_Type *base, uint32_t msg, bool forcedWrite);

/*! @} */

#endif /* MCMGR_MU_INTERNAL_H */
