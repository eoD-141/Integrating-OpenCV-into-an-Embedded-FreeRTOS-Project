#include <windows.h>   /* only for vSimulatorSetup() */
#include <stdio.h>
#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"
#include "semphr.h"
#include "image_bridge.h"

/*
 * ENAU501 - Milestone 1 - Pipeline 1: one task, all functions in order
 * Every 1000 ms the task does: Capture -> Invert -> Grayscale -> Blur -> Edge,
 * and every step reads the image saved by the step before it.
 */

/* ---------------- Create the Image paths in : Images\\ ---------------- */
#define CAPTURE_PATH     "Images\\capture_001.png"
#define INVERT_PATH      "Images\\invert_001.png"
#define GREYSCALE_PATH   "Images\\greyscale_001.png"
#define BLUR_PATH        "Images\\blur_001.png"
#define EDGE_PATH        "Images\\edge_detection_001.png"

#define PIPELINE_PERIOD_MS   1000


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


/* ---------------- Pipeline task ----------------
 * Runs the five steps in order. If a step fails, the rest of this cycle is
 * skipped because the next step would have no new input file.
 * vTaskDelayUntil() wakes the task exactly 1000 ms after the start of the
 * previous cycle, so the period stays 1 s no matter how long processing took.
 */
void vPipelineTask(void* pvParameters)
{
    TickType_t xLastWakeTime = xTaskGetTickCount();
    unsigned long cycle = 0;

    for (;;)
    {
        TickType_t start = xTaskGetTickCount();
        cycle++;
        printf("\n===== Pipeline 1 - cycle %lu (tick %lu) =====\n", cycle, (unsigned long)start);

        if (CameraCallback(CAPTURE_PATH) == 0 &&
            InvertCallback(CAPTURE_PATH, INVERT_PATH) == 0 &&
            GrayCallback(INVERT_PATH, GREYSCALE_PATH) == 0 &&
            BlurCallback(GREYSCALE_PATH, BLUR_PATH) == 0 &&
            EdgeCallback(BLUR_PATH, EDGE_PATH) == 0)
        {
            printf("Cycle %lu done in %lu ms\n", cycle, (unsigned long)(xTaskGetTickCount() - start));
        }
        else
        {
            printf("Cycle %lu stopped because a step failed\n", cycle);
        }

        vTaskDelayUntil(&xLastWakeTime, pdMS_TO_TICKS(PIPELINE_PERIOD_MS));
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

    /* Stack: on the Windows simulator a small FreeRTOS stack is enough,
       because each task really runs on its own Windows thread. */
    if (xTaskCreate(vPipelineTask, "Pipeline", configMINIMAL_STACK_SIZE * 4, NULL, 1, NULL) != pdPASS)
    {
        printf("Could not create the task.\n");
        return -1;
    }

    printf("Pipeline 1 started.\n");
    vTaskStartScheduler();

    /* Only reached if the scheduler stops. */
    cam_release();
    return 0;
}
