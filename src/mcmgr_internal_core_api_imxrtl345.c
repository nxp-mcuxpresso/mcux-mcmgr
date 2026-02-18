/*
 * Copyright 2026 NXP
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include "mcmgr.h"
#include "mcmgr_internal_core_api.h"
#include "fsl_device_registers.h"

/* At start make decision for what core mcmgr is build for at the compile time */
#if (defined(IMXRTL3459AAA_cm55_core0_SERIES))
#include "fsl_event_ctrl.h"
#include "fsl_rpu.h"
#define MCMGR_BUILD_FOR_CORE_0
#elif (defined(IMXRTL3459AAA_cm55_core1_SERIES))
#include "fsl_nss_event.h"
#define MCMGR_BUILD_FOR_CORE_1
#else
#error "Building for not supported platform!"
#endif

#if defined(MCMGR_BUILD_FOR_CORE_0)
/* Resolve the Non-secure register aliases for the peripherals touched by
 * mcmgr_start_core_internal(). The device header only defines the _NS-suffixed
 * names when this image is built with -mcmse (__ARM_FEATURE_CMSE set); in a
 * plain (non-TrustZone) build the un-suffixed names already point at the
 * Non-secure addresses, so fall back to those instead of assuming _NS exists.
 */
#if defined(__ARM_FEATURE_CMSE) && (__ARM_FEATURE_CMSE & 0x2)
#define RTL345_CGU_NS        CGU_NS
#define RTL345_NSS_CGU_NS    NSS__CGU_NS
#define RTL345_NSS_SYSCFG_NS NSS__SYSCFG_NS
#else
#define RTL345_CGU_NS        CGU
#define RTL345_NSS_CGU_NS    NSS__CGU
#define RTL345_NSS_SYSCFG_NS NSS__SYSCFG
#endif
#endif /* MCMGR_BUILD_FOR_CORE_0 */

#if defined(MCMGR_BUILD_FOR_CORE_0)
#define MCMGR_RX_MAILBOX_ADDR (MCMGR_SHMEM_CORE1_TO_CORE0_ADDR)
#define MCMGR_TX_MAILBOX_ADDR (MCMGR_SHMEM_CORE0_TO_CORE1_ADDR)
#elif defined(MCMGR_BUILD_FOR_CORE_1)
#define MCMGR_RX_MAILBOX_ADDR (MCMGR_SHMEM_CORE0_TO_CORE1_ADDR)
#define MCMGR_TX_MAILBOX_ADDR (MCMGR_SHMEM_CORE1_TO_CORE0_ADDR)
#endif

static inline uint32_t MCMGR_ReadMailbox(void)
{
    return *(volatile uint32_t *)MCMGR_RX_MAILBOX_ADDR;
}

static inline void MCMGR_ClearMailbox(void)
{
    *(volatile uint32_t *)MCMGR_RX_MAILBOX_ADDR = 0U;
}

static inline void MCMGR_WriteMailbox(uint32_t data)
{
    *(volatile uint32_t *)MCMGR_TX_MAILBOX_ADDR = data;
}

static inline void MCMGR_DataMemoryBarrier(void)
{
    __DMB();
}

volatile mcmgr_core_context_t s_mcmgrCoresContext[MCMGR_CORECOUNT] = {
    {.state = kMCMGR_ResetCoreState, .startupData = 0},
    {.state = kMCMGR_ResetCoreState, .startupData = 0},
    {.state = kMCMGR_ResetCoreState, .startupData = 0},
    {.state = kMCMGR_ResetCoreState, .startupData = 0}};

/* Initialize structure with informations of all cores */
static const mcmgr_core_info_t s_mcmgrCores[MCMGR_CORECOUNT] = {
    {.coreType = kMCMGR_CoreTypeCortexM55, .coreName = "CPU0"},
    {.coreType = kMCMGR_CoreTypeCortexM55, .coreName = "CPU1"},
    {.coreType = kMCMGR_CoreTypeDSPHifi5, .coreName = "DSP Hifi5"},
    {.coreType = kMCMGR_CoreTypeCoolfluxDSP3, .coreName = "CoolFlux DSP3"}};

const mcmgr_system_info_t g_mcmgrSystem = {
    .coreCount = MCMGR_CORECOUNT, .memRegCount = MCMGR_MEMREGCOUNT, .cores = s_mcmgrCores};

/*!
 * @brief ISR handler
 *
 * This function is called when an event interrupt is triggered from the other core.
 */
static void eventctrl_rx_isr(void)
{
#if defined(MCMGR_BUILD_FOR_CORE_0)
    mcmgr_core_t coreNum = kMCMGR_Core1; /* This is core from which irq arrived. */
#elif defined(MCMGR_BUILD_FOR_CORE_1)
    mcmgr_core_t coreNum = kMCMGR_Core0;
#endif
    uint32_t data;
    uint16_t eventType;
    uint16_t eventData;

    /* Ensure ordering between the received doorbell interrupt and the shared-memory payload read. */
    MCMGR_DataMemoryBarrier();

    /* Read mcmgr data from dedicated shmem */
    data = MCMGR_ReadMailbox();
    MCMGR_ClearMailbox();

    /* Ensure mailbox clear becomes visible before the sender polls it again. */
    MCMGR_DataMemoryBarrier();

    /* Clear the pending IRQ unconditionally. An empty/spurious event still needs its
     * interrupt status cleared, otherwise the IRQ would keep firing even though
     * data == 0. */
#if defined(MCMGR_BUILD_FOR_CORE_0)
    EVENT_CTRL_ClearInterruptStatus(CTRLSS__EVENT_CTRL_0, MCMGR_EVENT_CTRL_LINE_IDX);
    CTRLSS__EVENT_CTRL_0->EVENT_STATUS0 = MCMGR_EVENT_CTRL_LINE_IDX;
#elif defined(MCMGR_BUILD_FOR_CORE_1)
    NSS_EVENT_ClearInterruptStatus(NSS__EVENT_BUS, MCMGR_EVENT_CTRL_LINE_IDX);
    //NSS__EVENT_BUS->EVENT_STATUS0 = MCMGR_EVENT_CTRL_LINE_IDX;
    NSS_EVENT_ClearEventStatus(NSS__EVENT_BUS, MCMGR_EVENT_CTRL_LINE_IDX);
#endif

    /* To be MISRA compliant, return value needs to be checked even it could not never be 0 */
    if (0U != data)
    {
        eventType = (uint16_t)(data >> 16u);
        eventData = (uint16_t)(data & 0x0000FFFFu);

        if (((mcmgr_event_type_t)eventType >= kMCMGR_RemoteCoreUpEvent) &&
            ((mcmgr_event_type_t)eventType < kMCMGR_EventTableLength))
        {
            if (MCMGR_eventTable[(mcmgr_event_type_t)eventType].callback != ((void *)0))
            {
                MCMGR_eventTable[(mcmgr_event_type_t)eventType].callback(
                    coreNum, eventData, MCMGR_eventTable[(mcmgr_event_type_t)eventType].callbackData);
            }
        }
    }
}

static mcmgr_status_t mcmgr_platform_init_internal_early(mcmgr_core_t coreNum)
{
    if ((uint32_t)coreNum < g_mcmgrSystem.coreCount)
    {
        /* no need to initialize EVENT_CTRL */

        /* Trigger core up event here, core is starting! */
#if (defined(MCMGR_BUILD_FOR_CORE_0))
        /* Clear shmem for mcmgr data exchange */
        *(volatile uint32_t *)MCMGR_SHMEM_CORE0_TO_CORE1_ADDR = 0U;
        *(volatile uint32_t *)MCMGR_SHMEM_CORE1_TO_CORE0_ADDR = 0U;
        MCMGR_DataMemoryBarrier();
        return mcmgr_trigger_event_internal(kMCMGR_Core1, kMCMGR_RemoteCoreUpEvent, 0U, false);
#elif defined(MCMGR_BUILD_FOR_CORE_1)
        return mcmgr_trigger_event_internal(kMCMGR_Core0, kMCMGR_RemoteCoreUpEvent, 0U, false);
#endif
    }
    return kStatus_MCMGR_Error;
}

mcmgr_status_t mcmgr_platform_init_internal(mcmgr_core_t coreNum)
{
    mcmgr_status_t status = mcmgr_platform_init_internal_early(coreNum);
    if (status != kStatus_MCMGR_Success)
    {
        return status;
    }

#if defined(MCMGR_BUILD_FOR_CORE_0)
    NVIC_SetPriority(NSS_CM_EVENT0_IRQn, 5);
    /* Enable interrupts for events we'll receive from NSS */
    EVENT_CTRL_EnableInterrupts(CTRLSS__EVENT_CTRL_0,
                                kEVENT_CTRL_INT_NSS_CM_SYNC0); /* use kEVENT_CTRL_IN_NSS_CM_SYNC0 enums */
    NVIC_EnableIRQ(NSS_CM_EVENT0_IRQn);
#elif defined(MCMGR_BUILD_FOR_CORE_1)
    //EVENTBUS_ProgramIrq(0U, 0x18U);
    NSS_EVENT_SetIrqSource(NSS__EVENT_BUS, 0U, kNSS_EVENT_LINE_CSS_SYNC0);
    NVIC_SetPriority(NSS_EVENT0_IRQn, 2);
    //EVENTBUS_EnableIrq(0U);
    NSS_EVENT_EnableInterrupts(NSS__EVENT_BUS, kNSS_EVENT_INT_PROG_IRQ0);
    NVIC_EnableIRQ(NSS_EVENT0_IRQn); /* NSS_VECTOR_TABLE_PROG_IRQ_OFFSET 35 */
    /* NSS core starts as second one and if there is any pending event
     * (css triggers kMCMGR_RemoteCoreUpEvent event) it has to be processed by direct IRQ handler call
     * because the IRQ is not issued automatically in this case.
     */
    eventctrl_rx_isr();
#endif
    return kStatus_MCMGR_Success;
}

mcmgr_status_t mcmgr_start_core_internal(mcmgr_core_t coreNum, void *bootAddress)
{
    if (coreNum != kMCMGR_Core1)
    {
        return kStatus_MCMGR_Error;
    }

#if defined(MCMGR_BUILD_FOR_CORE_0)
    /* cpu1 is "CM55SYS", the Cortex-M55 inside RTL345's separate NSS (Neural/Sensor
     * Subsystem) domain -- not a second CtrlSS-domain core. NSS__CGU/NSS__SYSCFG
     * (0x40800000/0x40800400) live *inside* that NSS power/clock domain, so the
     * top-level (main) CGU's NSS gate must be opened first, before any NSS-internal
     * register is touched.
     *
     * Bind to the RTL345_* shim macros defined above: they resolve to the _NS
     * (Non-secure) register aliases when this image is built with -mcmse
     * (__ARM_FEATURE_CMSE set), and fall back to the plain CGU/NSS__CGU/NSS__SYSCFG
     * names otherwise -- which is what this specific (non-CMSE) build actually uses.
     * This whole body is core0-only, which matches the only caller: core0's main()
     * releasing cpu1.
     *
     * NSS_CLKENSET/NSS_RSTENCLR (and the other NSS_* gate registers) on the
     * top-level CGU are protected by the Register Protection Unit (RPU) -- see
     * RPU_CGU_PROTECTED_REGS() in fsl_rpu_protected_regs.h. A plain store to a
     * protected register is silently dropped (or faults), so every write here
     * goes through RPU_WriteReg(), which unlocks the register first when the RPU
     * requires it and degrades to a plain write otherwise (NSS__CGU/NSS__SYSCFG
     * are not RPU-protected, so those calls are just a safe, uniform plain write).
     */

    /* 1. Open the NSS domain at the top-level CGU. This register is RPU-protected. */
    RPU_WriteReg(&RTL345_CGU_NS->NSS_CLKENSET, 0xFFFFFFFFu);
    RPU_WriteReg(&RTL345_CGU_NS->NSS_RSTENCLR, 0xFFFFFFFFu);
    /* NOTE: RTL345_CGU_NS->NSS_CLKSEL (clock source selection for the NSS domain) is
     * left at its reset default here. Whether it needs an explicit source selected
     * first (mirroring PLATFORM_UTILS_ConfigureCoolFlux()'s CGU->ADSS_CLKSEL
     * pattern) is unconfirmed; revisit if cpu1 fails to come up with this
     * sequence. */

    /* 2. Enable NSS-internal clocks. */
    RPU_WriteReg(&RTL345_NSS_CGU_NS->CLKENSET, 0xFFFFFFFFu);

    /* 3. Hold CM55SYS specifically while releasing every other NSS-internal reset
     *    (RAM/interconnect/CSSEVENT_GEN/etc.), so the memmove/VTOR setup below runs
     *    on a bus that is up but with CM55SYS still not executing. */
    RPU_WriteReg(&RTL345_NSS_CGU_NS->RSTENSET, NSS_CGU_RSTENSET_CM55SYS_MASK);
    RPU_WriteReg(&RTL345_NSS_CGU_NS->RSTENCLR, (uint32_t)(~NSS_CGU_RSTENCLR_CM55SYS_MASK));

    /* 4. Point CM55SYS's non-secure vector table at the boot address the caller
     *    gave us, and release the CPU-local wait-after-reset gate. */
    RPU_WriteReg(&RTL345_NSS_SYSCFG_NS->CM55VTOR, (uint32_t)bootAddress);
    RPU_WriteReg(&RTL345_NSS_SYSCFG_NS->CM55CPUWAIT, 0u);

    /* Ensure the VTOR/CPUWAIT writes are visible before CM55SYS starts fetching. */
    __DMB();

    /* 5. Finally release CM55SYS itself, now that its image/VTOR/CPUWAIT state is
     *    in place. */
    RPU_WriteReg(&RTL345_NSS_CGU_NS->RSTENCLR, NSS_CGU_RSTENCLR_CM55SYS_MASK);

#else
    (void)bootAddress;
#endif /* MCMGR_BUILD_FOR_CORE_0 */

    s_mcmgrCoresContext[coreNum].state = kMCMGR_RunningCoreState;

    return kStatus_MCMGR_Success;
}

mcmgr_status_t mcmgr_get_startup_data_internal(mcmgr_core_t coreNum, uint32_t *startupData)
{
    if (coreNum != kMCMGR_Core1)
    {
        return kStatus_MCMGR_Error;
    }
    if (startupData == ((void *)0))
    {
        return kStatus_MCMGR_Error;
    }

    if (s_mcmgrCoresContext[coreNum].state >= kMCMGR_RunningCoreState)
    {
        *startupData = s_mcmgrCoresContext[coreNum].startupData;
        return kStatus_MCMGR_Success;
    }
    else
    {
        return kStatus_MCMGR_NotReady;
    }
}

mcmgr_status_t mcmgr_stop_core_internal(mcmgr_core_t coreNum)
{
    if (coreNum != kMCMGR_Core1)
    {
        return kStatus_MCMGR_Error;
    }
    return kStatus_MCMGR_NotImplemented;
}

mcmgr_status_t mcmgr_get_core_property_internal(mcmgr_core_t coreNum,
                                                mcmgr_core_property_t property,
                                                void *value,
                                                uint32_t *length)
{
    (void)coreNum;
    (void)property;
    (void)value;
    (void)length;
    return kStatus_MCMGR_NotImplemented;
}

mcmgr_core_t mcmgr_get_current_core_internal(void)
{
#if defined(MCMGR_BUILD_FOR_CORE_0)
    return kMCMGR_Core0;
#elif defined(MCMGR_BUILD_FOR_CORE_1)
    return kMCMGR_Core1;
#endif
}

mcmgr_status_t mcmgr_trigger_event_internal(mcmgr_core_t coreNum,
                                            mcmgr_event_type_t type,
                                            uint16_t eventData,
                                            bool forcedWrite)
{
    /* Can be unused for two core platform. ifdefs are selecting core to trigger. */
    (void)coreNum;

    uint32_t remoteData = (((uint32_t)type) << 16U) | (uint32_t)eventData;

    /* When forcedWrite is false, wait until the mailbox is cleared,
       i.e. until previously sent data is processed. */
    if (false == forcedWrite)
    {
#if defined(MCMGR_BUSY_POLL_COUNT) && (MCMGR_BUSY_POLL_COUNT > 0)
        uint32_t poll_count = MCMGR_BUSY_POLL_COUNT;
#endif
        while (0U != *(volatile uint32_t *)MCMGR_TX_MAILBOX_ADDR)
        {
#if defined(MCMGR_BUSY_POLL_COUNT) && (MCMGR_BUSY_POLL_COUNT > 0)
            if ((--poll_count) == 0u)
            {
                return kStatus_MCMGR_Error;
            }
#endif
        }
    }

    MCMGR_WriteMailbox(remoteData);

    /* Ensure payload write reaches shared memory before the remote core is notified. */
    MCMGR_DataMemoryBarrier();

#if defined(MCMGR_BUILD_FOR_CORE_0)
    EVENT_CTRL_GenerateOutputEvent(CTRLSS__EVENT_CTRL_0, MCMGR_EVENT_CTRL_LINE_IDX);
#elif defined(MCMGR_BUILD_FOR_CORE_1)
    NSS_EVENT_GenerateOutputEvent(NSS__EVENT_BUS, MCMGR_EVENT_CTRL_LINE_IDX);
#endif
    return kStatus_MCMGR_Success;
}

#if defined(MCMGR_BUILD_FOR_CORE_0)
void NSS_CM_EVENT0_DriverIRQHandler(void)
{
    eventctrl_rx_isr();
    SDK_ISR_EXIT_BARRIER;
}
#elif defined(MCMGR_BUILD_FOR_CORE_1)
void NSS_EVENT0_IRQHandler(void)
{
    eventctrl_rx_isr();
}
#endif

#if defined(MCMGR_HANDLE_EXCEPTIONS) && (MCMGR_HANDLE_EXCEPTIONS == 1)
/* This overrides the weak DefaultISR implementation from startup file */
void DefaultISR(void)
{
    mcmgr_core_t target_core = kMCMGR_Core0;
    uint32_t exceptionNumber = __get_IPSR();

    /* Select what core to trigger in case of exception */
#if defined(MCMGR_BUILD_FOR_CORE_0)
    target_core = kMCMGR_Core1;
#elif defined(MCMGR_BUILD_FOR_CORE_1)
    target_core = kMCMGR_Core0;
#endif

    (void)MCMGR_TriggerEvent(target_core, kMCMGR_RemoteExceptionEvent, (uint16_t)exceptionNumber);
    for (;;)
    {
    } /* stop here */
}

void HardFault_Handler(void)
{
    DefaultISR();
}

void NMI_Handler(void)
{
    DefaultISR();
}

void MemManage_Handler(void)
{
    DefaultISR();
}

void BusFault_Handler(void)
{
    DefaultISR();
}

void UsageFault_Handler(void)
{
    DefaultISR();
}

#endif /* MCMGR_HANDLE_EXCEPTIONS */
