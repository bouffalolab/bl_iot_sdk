#include <FreeRTOS.h>
#include <task.h>
#include <timers.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>

#include <vfs.h>
#include <device/vfs_uart.h>
#include <aos/kernel.h>
#include <aos/yloop.h>
#include <event_device.h>
#include <cli.h>

#include <bl_sys.h>
#include <bl_chip.h>
#include <bl_wireless.h>
#include <bl_irq.h>
#include <bl_sec.h>
#include <bl_rtc.h>
#include <bl_uart.h>
#include <bl_gpio.h>
#include <bl_flash.h>
#include <bl_wdt.h>
#include <hal_boot2.h>
#include <hal_board.h>
#include <hal_sys.h>
#include <hosal_uart.h>

#include <easyflash.h>
#include <libfdt.h>
#include <utils_log.h>
#include <blog.h>
#if defined(CONFIG_BLE_ENABLE)
#include "ble_app.h"
#endif


HOSAL_UART_DEV_DECL(uart_stdio, 0, 14, 15, 2000000);


extern uint8_t _heap_start;
extern uint8_t _heap_size; // @suppress("Type cannot be resolved")
extern uint8_t _heap2_start;
extern uint8_t _heap2_size; // @suppress("Type cannot be resolved")
static const HeapRegion_t xHeapRegions[] =
{
    { &_heap_start,  (unsigned int) &_heap_size },
    { &_heap2_start, (unsigned int) &_heap2_size },
    { NULL, 0 } /* Terminates the array. */
};

#if defined(CFG_USE_PSRAM)
extern uint8_t _heap3_start;
extern uint8_t _heap3_size; // @suppress("Type cannot be resolved")
static const HeapRegion_t xHeapRegionsPsram[] =
{
    { &_heap3_start, (unsigned int) &_heap3_size },
    { NULL, 0 } /* Terminates the array. */
};
#endif


#if !defined(CFG_USE_ROM_CODE)
void vApplicationStackOverflowHook(TaskHandle_t xTask, char *pcTaskName )
#else
void user_vApplicationStackOverflowHook(TaskHandle_t xTask, char *pcTaskName )
#endif
{
    puts("Stack Overflow checked\r\n");
    if(pcTaskName){
        printf("Stack name %s\r\n", pcTaskName);
    }
    while (1) {
        /*empty here*/
    }
}

#if !defined(CFG_USE_ROM_CODE)
void vApplicationMallocFailedHook(void)
#else
void user_vApplicationMallocFailedHook(void)
#endif
{
    printf("Memory Allocate Failed. Current left size is %d bytes\r\n",
        xPortGetFreeHeapSize()
    );
#if defined(CFG_USE_PSRAM)
    printf("Current psram left size is %d bytes\r\n",
        xPortGetFreeHeapSizePsram()
    );
#endif
    while (1) {
        /*empty here*/
    }
}

#if !defined(CFG_USE_ROM_CODE)
void vApplicationIdleHook(void)
#else
void user_vApplicationIdleHook(void)
#endif
{
    __asm volatile(
            "   wfi     "
    );
}

#if ( configUSE_TICKLESS_IDLE != 0 )
#if !defined(CFG_USE_ROM_CODE)
void vApplicationSleep( TickType_t xExpectedIdleTime )
#else
void user_vApplicationSleep( TickType_t xExpectedIdleTime )
#endif
{
    /*empty*/
}
#endif

#if ( configUSE_TICK_HOOK != 0 )
#if !defined(CFG_USE_ROM_CODE)
void vApplicationTickHook( void )
#else
void user_vApplicationTickHook( void )
#endif
{
#if defined(CFG_USB_CDC_ENABLE)
    extern void usb_cdc_monitor(void);
    usb_cdc_monitor();
#endif
}
#endif

#if !defined(CFG_USE_ROM_CODE)
void vApplicationGetIdleTaskMemory(StaticTask_t **ppxIdleTaskTCBBuffer, StackType_t **ppxIdleTaskStackBuffer, uint32_t *pulIdleTaskStackSize)
#else
void user_vApplicationGetIdleTaskMemory(StaticTask_t **ppxIdleTaskTCBBuffer, StackType_t **ppxIdleTaskStackBuffer, uint32_t *pulIdleTaskStackSize)
#endif
{
    /* If the buffers to be provided to the Idle task are declared inside this
    function then they must be declared static - otherwise they will be allocated on
    the stack and so not exists after this function exits. */
    static StaticTask_t xIdleTaskTCB;
    static StackType_t uxIdleTaskStack[ configMINIMAL_STACK_SIZE ];

    /* Pass out a pointer to the StaticTask_t structure in which the Idle task's
    state will be stored. */
    *ppxIdleTaskTCBBuffer = &xIdleTaskTCB;

    /* Pass out the array that will be used as the Idle task's stack. */
    *ppxIdleTaskStackBuffer = uxIdleTaskStack;

    /* Pass out the size of the array pointed to by *ppxIdleTaskStackBuffer.
    Note that, as the array is necessarily of type StackType_t,
    configMINIMAL_STACK_SIZE is specified in words, not bytes. */
    *pulIdleTaskStackSize = configMINIMAL_STACK_SIZE;
}

/* configSUPPORT_STATIC_ALLOCATION and configUSE_TIMERS are both set to 1, so the
application must provide an implementation of vApplicationGetTimerTaskMemory()
to provide the memory that is used by the Timer service task. */
#if !defined(CFG_USE_ROM_CODE)
void vApplicationGetTimerTaskMemory(StaticTask_t **ppxTimerTaskTCBBuffer, StackType_t **ppxTimerTaskStackBuffer, uint32_t *pulTimerTaskStackSize)
#else
void user_vApplicationGetTimerTaskMemory(StaticTask_t **ppxTimerTaskTCBBuffer, StackType_t **ppxTimerTaskStackBuffer, uint32_t *pulTimerTaskStackSize)
#endif
{
    /* If the buffers to be provided to the Timer task are declared inside this
    function then they must be declared static - otherwise they will be allocated on
    the stack and so not exists after this function exits. */
    static StaticTask_t xTimerTaskTCB;
    static StackType_t uxTimerTaskStack[ configTIMER_TASK_STACK_DEPTH ];

    /* Pass out a pointer to the StaticTask_t structure in which the Timer
    task's state will be stored. */
    *ppxTimerTaskTCBBuffer = &xTimerTaskTCB;

    /* Pass out the array that will be used as the Timer task's stack. */
    *ppxTimerTaskStackBuffer = uxTimerTaskStack;

    /* Pass out the size of the array pointed to by *ppxTimerTaskStackBuffer.
    Note that, as the array is necessarily of type StackType_t,
    configTIMER_TASK_STACK_DEPTH is specified in words, not bytes. */
    *pulTimerTaskStackSize = configTIMER_TASK_STACK_DEPTH;
}

#if !defined(CFG_USE_ROM_CODE)
void user_vAssertCalled(void) __attribute__ ((weak, alias ("vAssertCalled")));
void vAssertCalled(void)
#else
void user_vAssertCalled(void)
#endif
{
    taskDISABLE_INTERRUPTS();
    printf("vAssertCalled, ra = %p, taskname %s\r\n", 
        (void *)__builtin_return_address(0), pcTaskGetName(NULL));
    while (1) {
        /*empty here*/
    }
}


static void _cli_init()
{
    /*Put CLI which needs to be init here*/
}

static void aos_loop_proc(void *pvParameters)
{
    int fd_console;
    uint32_t fdt = 0, offset = 0;

    vfs_init();
    vfs_device_init();

    /* uart */
    const char *uart_node[] = {
        "uart@4000A000",
        "uart@4000A100",
    };

    if (0 == hal_board_get_dts_addr("uart", &fdt, &offset)) {
        vfs_uart_init(fdt, offset, uart_node, 2);
    }

    aos_loop_init();

    fd_console = aos_open("/dev/ttyS0", 0);
    if (fd_console >= 0) {
        printf("Init CLI with event Driven\r\n");
        aos_cli_init(0);
        aos_poll_read_fd(fd_console, aos_cli_event_cb_read_get(), (void*)0x12345678);
        _cli_init();
    }

#if defined(CONFIG_BLE_ENABLE)
    ble_stack_start();
#endif

#if defined(CFG_USB_CDC_ENABLE)
    extern void usb_cdc_start(int fd_console);
    usb_cdc_start(fd_console);
#endif

    aos_loop_run();

    puts("------------------------------------------\r\n");
    puts("+++++++++Critical Exit From Loop++++++++++\r\n");
    puts("******************************************\r\n");
    vTaskDelete(NULL);
}

static void _dump_boot_info(void)
{
    char chip_feature[40];
#if 0
    const char *banner;

    puts("Booting BL702 Chip...\r\n");

    /*Display Banner*/
    if (0 == bl_chip_banner(&banner)) {
        puts(banner);
    }
    puts("\r\n");
#endif
    /*Chip Feature list*/
    puts("\r\n");
    puts("------------------------------------------------------------\r\n");
    puts("RISC-V Core Feature:");
    bl_chip_info(chip_feature);
    puts(chip_feature);
    puts("\r\n");

    puts("Build Version: ");
    puts(BL_SDK_VER); // @suppress("Symbol is not resolved")
    puts("\r\n");

    puts("Std BSP Driver Version: ");
    puts(BL_SDK_STDDRV_VER); // @suppress("Symbol is not resolved")
    puts("\r\n");

    puts("Std BSP Common Version: ");
    puts(BL_SDK_STDCOM_VER); // @suppress("Symbol is not resolved")
    puts("\r\n");

    puts("RF Version: ");
    puts(BL_SDK_RF_VER); // @suppress("Symbol is not resolved")
    puts("\r\n");

    puts("Build Date: ");
    puts(__DATE__);
    puts("\r\n");
    puts("Build Time: ");
    puts(__TIME__);
    puts("\r\n");
    puts("------------------------------------------------------------\r\n");

}

static void system_init(void)
{
    blog_init();
    bl_irq_init();
    bl_rtc_init();
    hal_boot2_init();

    /* board config is set after system is init*/
    hal_board_cfg(0);
}

static void system_thread_init()
{
    /*nothing here*/
}

void setup_heap()
{
    bl_sys_em_config();

#if defined(CFG_USE_ROM_CODE)
    // Initialize rom data
    struct romapi_freertos_map *romapi_freertos = hal_sys_romapi_get();
    hal_sys_romapi_update(romapi_freertos);
    romapi_freertos->vApplicationGetIdleTaskMemory = user_vApplicationGetIdleTaskMemory;
    romapi_freertos->vApplicationGetTimerTaskMemory = user_vApplicationGetTimerTaskMemory;
    romapi_freertos->vApplicationIdleHook = user_vApplicationIdleHook;
    romapi_freertos->vApplicationMallocFailedHook = user_vApplicationMallocFailedHook;
    romapi_freertos->vApplicationStackOverflowHook = user_vApplicationStackOverflowHook;
    romapi_freertos->vAssertCalled = user_vAssertCalled;
    romapi_freertos->vApplicationTickHook = user_vApplicationTickHook;
    romapi_freertos->vApplicationSleep = user_vApplicationSleep;
#endif

    // Invoked during system boot via start.S
    vPortDefineHeapRegions(xHeapRegions);
}

void bl702_main()
{
    static StackType_t aos_loop_proc_stack[1024];
    static StaticTask_t aos_loop_proc_task;
    static StackType_t proc_cam_stack[512];
    static StaticTask_t proc_cam_task;
    extern void cam_task_entry(void *pvParameters);

    bl_sys_early_init();

    /*Init UART In the first place*/
    hosal_uart_init(&uart_stdio);
    puts("Starting bl702 now....\r\n");

    bl_sys_init();

    _dump_boot_info();

    printf("Heap %u@%p, %u@%p\r\n",
            (unsigned int)&_heap_size, &_heap_start,
            (unsigned int)&_heap2_size, &_heap2_start
    );

#if defined(CFG_USE_PSRAM)
    extern void bl_psram_init(void);
    bl_psram_init();
    vPortDefineHeapRegionsPsram(xHeapRegionsPsram);
    printf("PSRAM Heap %u@%p\r\n",(unsigned int)&_heap3_size, &_heap3_start);
#endif

    system_init();
    system_thread_init();

    puts("[OS] Starting aos_loop_proc task...\r\n");
    xTaskCreateStatic(aos_loop_proc, (char*)"event_loop", sizeof(aos_loop_proc_stack)/4, NULL, 15, aos_loop_proc_stack, &aos_loop_proc_task);
    puts("[OS] Starting cam_task_entry task...\r\n");
    xTaskCreateStatic(cam_task_entry, (char*)"cam", sizeof(proc_cam_stack)/4, NULL, 10, proc_cam_stack, &proc_cam_task);

    puts("[OS] Starting OS Scheduler...\r\n");
    vTaskStartScheduler();
}
