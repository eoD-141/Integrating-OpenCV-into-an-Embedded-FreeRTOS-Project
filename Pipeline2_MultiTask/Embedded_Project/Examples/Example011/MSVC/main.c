#include <windows.h>   /* only for vSimulatorSetup() */
#include <stdio.h>
#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"
#include "semphr.h"
#include "image_bridge.h"

/*
 * ENAU501 - Milestone 1 - Pipeline 2: one task per operation
 * Camera task (priority 2): every 1000 ms captures capture_001.png and sends a
 *   task notification to each of the four processing tasks.
 * Invert, Gray, Blur and Edge tasks (priority 1): each waits for its
 *   notification, reads capture_001.png and saves its own output. They share the CPU.
 * A counting semaphore tells the Camera task when all four have finished, so it
 *   never overwrites capture_001.png while a task may still be reading it.
 */

/* ---------------- Create the Image paths in : Images\\ ---------------- */
#define CAPTURE_PATH     "Images\\capture_001.png"
#define INVERT_PATH      "Images\\invert_001.png"
#define GREYSCALE_PATH   "Images\\greyscale_001.png"
#define BLUR_PATH        "Images\\blur_001.png"
#define EDGE_PATH        "Images\\edge_detection_001.png"

#define CAMERA_PERIOD_MS   1000
#define STACK_SIZE         (configMINIMAL_STACK_SIZE * 4)

/* Task handles: the Camera task needs them to notify the processing tasks. */
TaskHandle_t xInvertHandle;
TaskHandle_t xGrayHandle;
TaskHandle_t xBlurHandle;
TaskHandle_t xEdgeHandle;

/* Counting semaphore: processing tasks -> Camera task, "I am done". */
SemaphoreHandle_t xDoneSem;


/* ---------------- Develop Callback functions ----------------
 * Each callback does ONE job and returns:
 *   0  = success
 *   <0 = error
 */

int CameraCallback(const char* outPath)
{
    int res = cam_capture_and_save(outPath);
    printf(res == 0 ? "Camera Success!\n" : "Camera Failed!\n");
    return res;
}

int InvertCallback(const char* inPath, const char* outPath)
{
    int res = img_invert_process(inPath, outPath);
    printf(res == 0 ? "Invert Success!\n" : "Invert Failed!\n");
    return res;
}

int GrayCallback(const char* inPath, const char* outPath)
{
    int res = img_grayscale_process(inPath, outPath);
    printf(res == 0 ? "Gray Success!\n" : "Gray Failed!\n");
    return res;
}

int BlurCallback(const char* inPath, const char* outPath)
{
    int res = img_blur_process(inPath, outPath);
    printf(res == 0 ? "Blur Success!\n" : "Blur Failed!\n");
    return res;
}

int EdgeCallback(const char* inPath, const char* outPath)
{
    int res = img_edge_process(inPath, outPath);
    printf(res == 0 ? "Edge Success!\n" : "Edge Failed!\n");
    return res;
}


/* ---------------- Camera task ---------------- */
void vCameraTask(void* pvParameters)
{
    TickType_t xLastWakeTime = xTaskGetTickCount();
    unsigned long frame = 0;
    int jobs = 0;       /* how many processing tasks are working on the last picture */
    int i;

    for (;;)
    {
        /* Before taking a new picture, make sure all tasks are done with the old one.
           Normally they finished long ago, so this does not block. */
        for (i = 0; i < jobs; i++)
        {
            xSemaphoreTake(xDoneSem, portMAX_DELAY);
        }
        jobs = 0;

        frame++;
        printf("\n===== Pipeline 2 - frame %lu (tick %lu) =====\n", frame, (unsigned long)xTaskGetTickCount());

        if (CameraCallback(CAPTURE_PATH) == 0)
        {
            /* Wake the four processing tasks. */
            xTaskNotifyGive(xInvertHandle);
            xTaskNotifyGive(xGrayHandle);
            xTaskNotifyGive(xBlurHandle);
            xTaskNotifyGive(xEdgeHandle);
            jobs = 4;
        }

        /* Sleep until 1000 ms after the start of this period; the processing tasks run now. */
        vTaskDelayUntil(&xLastWakeTime, pdMS_TO_TICKS(CAMERA_PERIOD_MS));
    }
}


/* ---------------- Processing tasks ---------------- */
void vInvertTask(void* pvParameters)
{
    for (;;)
    {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);            /* wait for the camera */
        printf("[tick %5lu] Invert task started\n", (unsigned long)xTaskGetTickCount());
        InvertCallback(CAPTURE_PATH, INVERT_PATH);
        printf("[tick %5lu] Invert task finished\n", (unsigned long)xTaskGetTickCount());
        xSemaphoreGive(xDoneSem);                           /* tell the camera */
    }
}

void vGrayTask(void* pvParameters)
{
    for (;;)
    {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        printf("[tick %5lu] Gray task started\n", (unsigned long)xTaskGetTickCount());
        GrayCallback(CAPTURE_PATH, GREYSCALE_PATH);
        printf("[tick %5lu] Gray task finished\n", (unsigned long)xTaskGetTickCount());
        xSemaphoreGive(xDoneSem);
    }
}

void vBlurTask(void* pvParameters)
{
    for (;;)
    {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        printf("[tick %5lu] Blur task started\n", (unsigned long)xTaskGetTickCount());
        BlurCallback(CAPTURE_PATH, BLUR_PATH);
        printf("[tick %5lu] Blur task finished\n", (unsigned long)xTaskGetTickCount());
        xSemaphoreGive(xDoneSem);
    }
}

void vEdgeTask(void* pvParameters)
{
    for (;;)
    {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        printf("[tick %5lu] Edge task started\n", (unsigned long)xTaskGetTickCount());
        EdgeCallback(CAPTURE_PATH, EDGE_PATH);
        printf("[tick %5lu] Edge task finished\n", (unsigned long)xTaskGetTickCount());
        xSemaphoreGive(xDoneSem);
    }
}


/* ---------------- Simulator setup (Windows only) ----------------
 * The FreeRTOS Windows simulator makes its 1 ms tick with Sleep(1). Windows 11
 * can make that much slower to save power, which made Pipeline 2 freeze often
 * in our tests. This asks Windows to keep the 1 ms timer. It is not needed on
 * a real microcontroller, where the tick comes from a hardware timer.
 */
void vSimulatorSetup(void)
{
    PROCESS_POWER_THROTTLING_STATE state = { 0 };
    state.Version     = PROCESS_POWER_THROTTLING_CURRENT_VERSION;
    state.ControlMask = PROCESS_POWER_THROTTLING_IGNORE_TIMER_RESOLUTION;
    state.StateMask   = 0;
    SetProcessInformation(GetCurrentProcess(), ProcessPowerThrottling, &state, sizeof(state));

    /* Print every message immediately (no stdout buffering). */
    setvbuf(stdout, NULL, _IONBF, 0);
}

/* ---------------- main ---------------- */

int main(void)
{
    vSimulatorSetup();

    /* Open the camera once, before the scheduler starts. */
    if (cam_init() != 0)
    {
        printf("Camera init failed - close other apps that use the camera.\n");
        return -1;
    }

    /* Counting semaphore: max 4, starts at 0. */
    xDoneSem = xSemaphoreCreateCounting(4, 0);
    if (xDoneSem == NULL)
    {
        printf("Could not create the semaphore.\n");
        return -1;
    }

    /* The four processing tasks share priority 1; their handles are kept for the Camera task.
       The Camera task has the higher priority (2). */
    if (xTaskCreate(vInvertTask, "Invert", STACK_SIZE, NULL, 1, &xInvertHandle) != pdPASS ||
        xTaskCreate(vGrayTask,   "Gray",   STACK_SIZE, NULL, 1, &xGrayHandle)   != pdPASS ||
        xTaskCreate(vBlurTask,   "Blur",   STACK_SIZE, NULL, 1, &xBlurHandle)   != pdPASS ||
        xTaskCreate(vEdgeTask,   "Edge",   STACK_SIZE, NULL, 1, &xEdgeHandle)   != pdPASS ||
        xTaskCreate(vCameraTask, "Camera", STACK_SIZE, NULL, 2, NULL)           != pdPASS)
    {
        printf("Could not create the tasks.\n");
        return -1;
    }

    printf("Pipeline 2 started.\n");
    vTaskStartScheduler();

    /* Only reached if the scheduler stops. */
    cam_release();
    return 0;
}
