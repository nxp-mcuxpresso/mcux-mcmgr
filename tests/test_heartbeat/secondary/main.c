/*
 * Copyright 2025 NXP
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include "unity.h"
#include "fsl_device_registers.h"
#include "fsl_common.h"
#include "mcmgr.h"
#include "app.h"

/*******************************************************************************
 * Definitions
 ******************************************************************************/
#define TEST_VALUE     0xAAAAAAAA
#define TEST_VALUE_16B 0xBBBB

#define TEST_HEARTBEAT_EVENT_DATA (0xBEAE)

#define TEST_HEARTBEAT_INTERVAL_MS (1000)  /* Send heartbeat every 1 second */
#define TEST_DURATION_MS           (30000) /* Run for 30 seconds */

#if (defined(KW43B43ZC7_NBU_SERIES))
#define SH_MEM_TOTAL_SIZE (6144)
#if defined(__ICCARM__) /* IAR Workbench */
#pragma location = "rpmsg_sh_mem_section"
char rpmsg_lite_base[SH_MEM_TOTAL_SIZE];
#elif defined(__CC_ARM) || defined(__ARMCC_VERSION) /* Keil MDK */
char rpmsg_lite_base[SH_MEM_TOTAL_SIZE] __attribute__((section("rpmsg_sh_mem_section")));
#elif defined(__GNUC__)
char rpmsg_lite_base[SH_MEM_TOTAL_SIZE] __attribute__((section(".noinit.$rpmsg_sh_mem")));
#endif
#endif

/*******************************************************************************
 * Variables
 ******************************************************************************/
static volatile uint32_t g_systickCounter = 0;

/*******************************************************************************
 * Prototypes
 ******************************************************************************/

/*******************************************************************************
 * Code
 ******************************************************************************/
static volatile uint32_t g_heartbeatsSent = 0;
static volatile bool g_testRunning        = true;

/*!
 * @brief SysTick interrupt handler
 */
void SysTick_Handler(void)
{
    g_systickCounter++;
}

/*!
 * @brief Initialize SysTick timer for 1ms tick
 */
static void InitSysTick(void)
{
    /* Configure SysTick to generate interrupt every 1ms */
    if (SysTick_Config(SystemCoreClock / 1000U))
    {
        /* Error: SysTick configuration failed */
        while (1)
            ;
    }
}

/*!
 * @brief Get current time in milliseconds using SysTick
 */
static uint32_t GetCurrentTimeMs(void)
{
    return g_systickCounter;
}

/*!
 * @brief Send heartbeat to primary core
 */
static mcmgr_status_t SendHeartbeat(void)
{
    mcmgr_status_t status;

    status = MCMGR_TriggerEvent(kMCMGR_Core0, kMCMGR_RemoteApplicationEvent, TEST_HEARTBEAT_EVENT_DATA);

    if (status == kStatus_MCMGR_Success)
    {
        g_heartbeatsSent++;
    }
    return status;
}

void setUp(void)
{
}

void tearDown(void)
{
}

void mcmgr_test_init_success_sec_core()
{
    uint32_t startupData;
    mcmgr_status_t status = kStatus_MCMGR_Error;

    /* Initialize SysTick timer */
    InitSysTick();

    /* Backwards-compatible API: should be safe to call but not required. */
    status = MCMGR_EarlyInit();
    TEST_ASSERT(status == kStatus_MCMGR_Success);

    /* Initialize MCMGR before calling its API */
    status = MCMGR_Init();
    TEST_ASSERT(status == kStatus_MCMGR_Success);

    /* Get the startup data */
    do
    {
        status = MCMGR_GetStartupData(kMCMGR_Core0, &startupData);
    } while (status != kStatus_MCMGR_Success);

    // wait here, to make sure it is not a coincidence
    // the master core manages to read the TEST_VALUE.
    int i;
    for (i = 0; i < 10000; i++)
        ;

    // write the test value
#if (defined(KW43B43ZC7_NBU_SERIES))
    /* On KW43, the NBU boots before MCMGR_StartCore is called so startupData received
     * via GetStartupData is 0. Write directly to the shared memory region (rpmsg_lite_base)
     * which maps to TEST_ADDRESS on the primary side. */
    ((volatile uint32_t *)rpmsg_lite_base)[0] = TEST_VALUE;
#else
    ((uint32_t *)startupData)[0] = TEST_VALUE;
#endif

    // Now, start function on master can return
    // pass the TEST_VALUE_16B to the other side in the callback
    status = MCMGR_TriggerEvent(kMCMGR_Core0, kMCMGR_RemoteApplicationEvent, TEST_VALUE_16B);
    TEST_ASSERT(status == kStatus_MCMGR_Success);
}

void mcmgr_test_heartbeat()
{
    mcmgr_status_t status;
    uint32_t testStartTime;
    uint32_t lastHeartbeatTime;
    uint32_t currentTime;

    testStartTime     = GetCurrentTimeMs();
    lastHeartbeatTime = testStartTime;

    /* Send initial heartbeat */
    status = SendHeartbeat();
    TEST_ASSERT(status == kStatus_MCMGR_Success);

    /* Main heartbeat loop */
    while (g_testRunning)
    {
        currentTime = GetCurrentTimeMs();

        /* Check if test duration exceeded */
        if ((currentTime - testStartTime) >= TEST_DURATION_MS)
        {
            /* Test duration completed, stopping heartbeat transmission */
            g_testRunning = false;
            break;
        }

        /* Send heartbeat if interval elapsed */
        if ((currentTime - lastHeartbeatTime) >= TEST_HEARTBEAT_INTERVAL_MS)
        {
            status = SendHeartbeat();
            if (status != kStatus_MCMGR_Success)
            {
                /* Heartbeat transmission failed, stopping test */
                break;
            }
            lastHeartbeatTime = currentTime;
        }

        /* Some work can be done here */
        __asm("nop");
        __asm("nop");
        __asm("nop");

        /* Small delay to prevent busy waiting */
        //SDK_DelayAtLeastUs(10000U, SDK_DEVICE_MAXIMUM_CPU_CLOCK_FREQUENCY);
    }

    /* Test completed successfully if we reach here */
    TEST_ASSERT(g_heartbeatsSent >= (TEST_DURATION_MS / TEST_HEARTBEAT_INTERVAL_MS) - 1);
}

void run_tests(void *unused)
{
    RUN_EXAMPLE(mcmgr_test_init_success_sec_core, MAKE_UNITY_NUM(k_unity_mcmgr, 0));
    RUN_EXAMPLE(mcmgr_test_heartbeat, MAKE_UNITY_NUM(k_unity_mcmgr, 1));
}

int main(void)
{
#if (defined(KW43B43ZC7_NBU_SERIES))
    /* Remote core starts immediately after POR; spin until primary writes the sync
     * barrier value, then clear it to signal readiness. Use volatile accesses to
     * prevent IAR release-optimization from eliding the cross-core handshake. */
    while (*(volatile uint32_t *)rpmsg_lite_base != (uint32_t)TEST_VALUE_16B) {};
    *(volatile uint32_t *)rpmsg_lite_base = 0;
#endif

    BOARD_InitHardware();

    UnityBegin();
    run_tests(NULL);
    UnityEnd();

    while (1)
        ;
}
