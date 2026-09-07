/*
 * Copyright 2016-2025 NXP
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include "unity.h"
#include "fsl_device_registers.h"
#include "fsl_common.h"
//#include "board.h"
#include "mcmgr.h"
#include "app.h"
#include "mcmgr_internal_core_api.h"

/*******************************************************************************
 * Definitions
 ******************************************************************************/
#define TEST_VALUE 0xAAAAAAAA
#define TEST_VALUE_16B 0xBBBB
#define HARDFAULT_TRIGGER_EVENT (5)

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
 * Prototypes
 ******************************************************************************/

/*******************************************************************************
 * Code
 ******************************************************************************/
static volatile int appEvent = 0;
void MCMGR_RemoteApplicationEventHandler(mcmgr_core_t coreNum, uint16_t remoteData, void *context)
{
   int* appEvent = (int*)context;
   *appEvent = remoteData;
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

    /* Backwards-compatible API: should be safe to call but not required. */
    status = MCMGR_EarlyInit();
    TEST_ASSERT(status == kStatus_MCMGR_Success);

   /* Initialize MCMGR before calling its API */
    status = MCMGR_Init();
    TEST_ASSERT(status == kStatus_MCMGR_Success);

    /* Install remote application event */
    status = MCMGR_RegisterEvent(kMCMGR_RemoteApplicationEvent, MCMGR_RemoteApplicationEventHandler, (void*)&appEvent);
    TEST_ASSERT(status == kStatus_MCMGR_Success);

    /* Get the startup data */
    do{
        status = MCMGR_GetStartupData(kMCMGR_Core0, &startupData);
    }while(status != kStatus_MCMGR_Success);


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

void mcmgr_test_bad_args_sec_core()
{
    mcmgr_status_t retVal = kStatus_MCMGR_Success;
    uint32_t startupData;

    /* Testing bad args, to be added into unity */
    retVal = MCMGR_GetStartupData(kMCMGR_Core0, NULL);
    TEST_ASSERT(retVal == kStatus_MCMGR_Error);

    /* Simulate the case when startupData is not ready before the kMCMGR_RunningCoreState state */
    mcmgr_core_state_t temp_mcmgr_core_state = s_mcmgrCoresContext[kMCMGR_Core1].state;
    s_mcmgrCoresContext[kMCMGR_Core1].state = kMCMGR_StartupGettingLowCoreState;
    TEST_ASSERT(kStatus_MCMGR_NotReady == MCMGR_GetStartupData(kMCMGR_Core1, &startupData));
    s_mcmgrCoresContext[kMCMGR_Core1].state = temp_mcmgr_core_state;
}

void run_tests(void *unused)
{
#ifdef __COVERAGESCANNER__
    __coveragescanner_testname("mcmgr_sync_start_test_sec_core");
    __coveragescanner_install("mcmgr_sync_start_test_sec_core.csexe");
#endif /*__COVERAGESCANNER__*/
    RUN_EXAMPLE(mcmgr_test_init_success_sec_core, MAKE_UNITY_NUM(k_unity_mcmgr, 0));
    RUN_EXAMPLE(mcmgr_test_bad_args_sec_core, MAKE_UNITY_NUM(k_unity_mcmgr, 1));
}

int main(void)
{
    int i = 0;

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

    // wait until the primary core notifies hardfault can be triggered
    while(HARDFAULT_TRIGGER_EVENT != appEvent);

    // Now, trigger an exception here! Try to write to flash.
    *((uint32_t*)0xFFFFFFFF) = i;

    while (1)
        ;
}
