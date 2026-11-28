#include <windows.h>   /* only for vSimulatorSetup() */
#include <stdio.h>
#include <string.h>
#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"
#include "semphr.h"
#include "image_bridge.h"

/*
 * ENAU501 - Milestone 1 - Pipeline 1: one task per function, run in order
 * Camera -> Invert -> Grayscale -> Blur -> Edge, every 1000 ms.
 * Each task has its own callback. A task gets its input from a queue and puts
 * its output (the frame number and the path of the image it saved) in the next
 * task's queue, so every step reads the image saved by the step before it.
 */

/* ---------------- Create the Image paths in : Images\\ ---------------- */
#define CAPTURE_PATH     "Images\\capture_001.png"
#define INVERT_PATH      "Images\\invert_001.png"
#define GREYSCALE_PATH   "Images\\greyscale_001.png"
#define BLUR_PATH        "Images\\blur_001.png"
#define EDGE_PATH        "Images\\edge_detection_001.png"

#define CAMERA_PERIOD_MS   1000
#define STACK_SIZE         (configMINIMAL_STACK_SIZE * 4)

/* The message passed from task to task through the queues. */
typedef struct
{
    unsigned long frame;      /* frame number (ID)                       */
    TickType_t    startTick;  /* tick when the camera took the picture   */
    char          path[64];   /* image saved by the previous step        */
} ImageMsg;

/* Queues: each task reads from its own queue and writes to the next one. */
QueueHandle_t xInvertQueue;   /* Camera -> Invert */
QueueHandle_t xGrayQueue;     /* Invert -> Gray   */
QueueHandle_t xBlurQueue;     /* Gray   -> Blur   */
QueueHandle_t xEdgeQueue;     /* Blur   -> Edge   */
QueueHandle_t xDoneQueue;     /* end of the chain -> Camera: "this frame is finished" */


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


/* If a step fails, the rest of the chain is skipped and the frame is
   reported as finished, so the Camera task does not wait forever. */
void vStopChain(ImageMsg* msg)
{
    printf("Cycle %lu stopped because a step failed\n", msg->frame);
    xQueueSend(xDoneQueue, msg, portMAX_DELAY);
}


/* ---------------- Camera task ---------------- */
void vCameraTask(void* pvParameters)
{
    TickType_t xLastWakeTime = xTaskGetTickCount();
    unsigned long frame = 0;
    int waiting = 0;      /* 1 while the last frame is still in the chain */
    ImageMsg msg;

    for (;;)
    {
        /* Do not overwrite capture_001.png before the last frame is finished.
           Normally it finished long ago, so this does not block. */
        if (waiting)
        {
            xQueueReceive(xDoneQueue, &msg, portMAX_DELAY);
            waiting = 0;
        }

        frame++;
        printf("\n===== Pipeline 1 - cycle %lu (tick %lu) =====\n", frame, (unsigned long)xTaskGetTickCount());

        msg.frame = frame;
        msg.startTick = xTaskGetTickCount();
        if (CameraCallback(CAPTURE_PATH) == 0)
        {
            strcpy(msg.path, CAPTURE_PATH);
            xQueueSend(xInvertQueue, &msg, portMAX_DELAY);    /* to the Invert task */
            waiting = 1;
        }
        else
        {
            printf("Cycle %lu stopped because a step failed\n", frame);
        }

        /* Sleep until 1000 ms after the start of this period. */
        vTaskDelayUntil(&xLastWakeTime, pdMS_TO_TICKS(CAMERA_PERIOD_MS));
    }
}


/* ---------------- Processing tasks ---------------- */
void vInvertTask(void* pvParameters)
{
    ImageMsg msg;
    for (;;)
    {
        xQueueReceive(xInvertQueue, &msg, portMAX_DELAY);    /* wait for the camera */
        if (InvertCallback(msg.path, INVERT_PATH) == 0)
        {
            strcpy(msg.path, INVERT_PATH);
            xQueueSend(xGrayQueue, &msg, portMAX_DELAY);     /* to the Gray task */
        }
        else
        {
            vStopChain(&msg);
        }
    }
}

void vGrayTask(void* pvParameters)
{
    ImageMsg msg;
    for (;;)
    {
        xQueueReceive(xGrayQueue, &msg, portMAX_DELAY);
        if (GrayCallback(msg.path, GREYSCALE_PATH) == 0)
        {
            strcpy(msg.path, GREYSCALE_PATH);
            xQueueSend(xBlurQueue, &msg, portMAX_DELAY);     /* to the Blur task */
        }
        else
        {
            vStopChain(&msg);
        }
    }
}

void vBlurTask(void* pvParameters)
{
    ImageMsg msg;
    for (;;)
    {
        xQueueReceive(xBlurQueue, &msg, portMAX_DELAY);
        if (BlurCallback(msg.path, BLUR_PATH) == 0)
        {
            strcpy(msg.path, BLUR_PATH);
            xQueueSend(xEdgeQueue, &msg, portMAX_DELAY);     /* to the Edge task */
        }
        else
        {
            vStopChain(&msg);
        }
    }
}

void vEdgeTask(void* pvParameters)
{
    ImageMsg msg;
    for (;;)
    {
        xQueueReceive(xEdgeQueue, &msg, portMAX_DELAY);
        if (EdgeCallback(msg.path, EDGE_PATH) == 0)
        {
            printf("Cycle %lu done in %lu ms\n", msg.frame, (unsigned long)(xTaskGetTickCount() - msg.startTick));
            xQueueSend(xDoneQueue, &msg, portMAX_DELAY);     /* tell the camera */
        }
        else
        {
            vStopChain(&msg);
        }
    }
}


/* ---------------- Simulator setup (Windows only) ----------------
 * The FreeRTOS Windows simulator makes its 1 ms tick with Sleep(1). Windows 11
 * can make that much slower to save power, which made the pipelines freeze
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

    /* One queue per link of the chain; each holds one ImageMsg. */
    xInvertQueue = xQueueCreate(1, sizeof(ImageMsg));
    xGrayQueue   = xQueueCreate(1, sizeof(ImageMsg));
    xBlurQueue   = xQueueCreate(1, sizeof(ImageMsg));
    xEdgeQueue   = xQueueCreate(1, sizeof(ImageMsg));
    xDoneQueue   = xQueueCreate(1, sizeof(ImageMsg));
    if (xInvertQueue == NULL || xGrayQueue == NULL || xBlurQueue == NULL ||
        xEdgeQueue == NULL || xDoneQueue == NULL)
    {
        printf("Could not create the queues.\n");
        return -1;
    }

    /* Camera has the higher priority (2) so it starts every period on time;
       the four processing tasks share priority 1. */
    if (xTaskCreate(vCameraTask, "Camera", STACK_SIZE, NULL, 2, NULL) != pdPASS ||
        xTaskCreate(vInvertTask, "Invert", STACK_SIZE, NULL, 1, NULL) != pdPASS ||
        xTaskCreate(vGrayTask,   "Gray",   STACK_SIZE, NULL, 1, NULL) != pdPASS ||
        xTaskCreate(vBlurTask,   "Blur",   STACK_SIZE, NULL, 1, NULL) != pdPASS ||
        xTaskCreate(vEdgeTask,   "Edge",   STACK_SIZE, NULL, 1, NULL) != pdPASS)
    {
        printf("Could not create the tasks.\n");
        return -1;
    }

    printf("Pipeline 1 started.\n");
    vTaskStartScheduler();

    /* Only reached if the scheduler stops. */
    cam_release();
    return 0;
}
