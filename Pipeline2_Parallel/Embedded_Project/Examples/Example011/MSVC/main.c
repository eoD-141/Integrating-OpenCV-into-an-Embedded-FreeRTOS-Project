#include <windows.h>   /* only for vSimulatorSetup() */
#include <stdio.h>
#include <string.h>
#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"
#include "semphr.h"
#include "image_bridge.h"

/*
 * ENAU501 - Milestone 1 - Pipeline 2: one task per operation
 * Camera task (priority 2): every 1000 ms captures capture_001.png and sends a
 *   message (frame number + image path) to the queue of each of the four
 *   processing tasks.
 * Invert, Gray, Blur and Edge tasks (priority 1): each waits on its own queue,
 *   reads the captured image and saves its own output. They share the CPU.
 * When a task is finished it sends a message back through the "done" queue,
 *   so the camera never overwrites capture_001.png while a task may still read it.
 */

/* ---------------- Create the Image paths in : Images\\ ---------------- */
#define CAPTURE_PATH     "Images\\capture_001.png"
#define INVERT_PATH      "Images\\invert_001.png"
#define GREYSCALE_PATH   "Images\\greyscale_001.png"
#define BLUR_PATH        "Images\\blur_001.png"
#define EDGE_PATH        "Images\\edge_detection_001.png"

#define CAMERA_PERIOD_MS   1000
#define STACK_SIZE         (configMINIMAL_STACK_SIZE * 4)

/* The message sent through the queues. */
typedef struct
{
    unsigned long frame;      /* frame number (ID)            */
    char          path[64];   /* image to read / image saved  */
} ImageMsg;

/* Queues */
QueueHandle_t xInvertQueue;   /* Camera -> Invert task */
QueueHandle_t xGrayQueue;     /* Camera -> Gray task   */
QueueHandle_t xBlurQueue;     /* Camera -> Blur task   */
QueueHandle_t xEdgeQueue;     /* Camera -> Edge task   */
QueueHandle_t xDoneQueue;     /* processing tasks -> Camera: "I am done with this frame" */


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
    ImageMsg msg;

    for (;;)
    {
        /* Before taking a new picture, make sure all tasks are done with the old one.
           Normally they finished long ago, so this does not block. */
        for (i = 0; i < jobs; i++)
        {
            xQueueReceive(xDoneQueue, &msg, portMAX_DELAY);
        }
        jobs = 0;

        frame++;
        printf("\n===== Pipeline 2 - frame %lu (tick %lu) =====\n", frame, (unsigned long)xTaskGetTickCount());

        if (CameraCallback(CAPTURE_PATH) == 0)
        {
            /* Send the frame number and the captured image's path to all four tasks. */
            msg.frame = frame;
            strcpy(msg.path, CAPTURE_PATH);
            xQueueSend(xInvertQueue, &msg, portMAX_DELAY);
            xQueueSend(xGrayQueue,   &msg, portMAX_DELAY);
            xQueueSend(xBlurQueue,   &msg, portMAX_DELAY);
            xQueueSend(xEdgeQueue,   &msg, portMAX_DELAY);
            jobs = 4;
        }

        /* Sleep until 1000 ms after the start of this period; the processing tasks run now. */
        vTaskDelayUntil(&xLastWakeTime, pdMS_TO_TICKS(CAMERA_PERIOD_MS));
    }
}


/* ---------------- Processing tasks ---------------- */
void vInvertTask(void* pvParameters)
{
    ImageMsg msg;
    for (;;)
    {
        xQueueReceive(xInvertQueue, &msg, portMAX_DELAY);   /* wait for the camera */
        printf("[tick %5lu] Invert task started\n", (unsigned long)xTaskGetTickCount());
        InvertCallback(msg.path, INVERT_PATH);
        printf("[tick %5lu] Invert task finished\n", (unsigned long)xTaskGetTickCount());
        strcpy(msg.path, INVERT_PATH);
        xQueueSend(xDoneQueue, &msg, portMAX_DELAY);       /* tell the camera */
    }
}

void vGrayTask(void* pvParameters)
{
    ImageMsg msg;
    for (;;)
    {
        xQueueReceive(xGrayQueue, &msg, portMAX_DELAY);
        printf("[tick %5lu] Gray task started\n", (unsigned long)xTaskGetTickCount());
        GrayCallback(msg.path, GREYSCALE_PATH);
        printf("[tick %5lu] Gray task finished\n", (unsigned long)xTaskGetTickCount());
        strcpy(msg.path, GREYSCALE_PATH);
        xQueueSend(xDoneQueue, &msg, portMAX_DELAY);
    }
}

void vBlurTask(void* pvParameters)
{
    ImageMsg msg;
    for (;;)
    {
        xQueueReceive(xBlurQueue, &msg, portMAX_DELAY);
        printf("[tick %5lu] Blur task started\n", (unsigned long)xTaskGetTickCount());
        BlurCallback(msg.path, BLUR_PATH);
        printf("[tick %5lu] Blur task finished\n", (unsigned long)xTaskGetTickCount());
        strcpy(msg.path, BLUR_PATH);
        xQueueSend(xDoneQueue, &msg, portMAX_DELAY);
    }
}

void vEdgeTask(void* pvParameters)
{
    ImageMsg msg;
    for (;;)
    {
        xQueueReceive(xEdgeQueue, &msg, portMAX_DELAY);
        printf("[tick %5lu] Edge task started\n", (unsigned long)xTaskGetTickCount());
        EdgeCallback(msg.path, EDGE_PATH);
        printf("[tick %5lu] Edge task finished\n", (unsigned long)xTaskGetTickCount());
        strcpy(msg.path, EDGE_PATH);
        xQueueSend(xDoneQueue, &msg, portMAX_DELAY);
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

    /* One queue per processing task (1 message each), and the done queue
       (up to 4 messages, one from each task). */
    xInvertQueue = xQueueCreate(1, sizeof(ImageMsg));
    xGrayQueue   = xQueueCreate(1, sizeof(ImageMsg));
    xBlurQueue   = xQueueCreate(1, sizeof(ImageMsg));
    xEdgeQueue   = xQueueCreate(1, sizeof(ImageMsg));
    xDoneQueue   = xQueueCreate(4, sizeof(ImageMsg));
    if (xInvertQueue == NULL || xGrayQueue == NULL || xBlurQueue == NULL ||
        xEdgeQueue == NULL || xDoneQueue == NULL)
    {
        printf("Could not create the queues.\n");
        return -1;
    }

    /* The Camera task has the higher priority (2); the four processing tasks share priority 1. */
    if (xTaskCreate(vCameraTask, "Camera", STACK_SIZE, NULL, 2, NULL) != pdPASS ||
        xTaskCreate(vInvertTask, "Invert", STACK_SIZE, NULL, 1, NULL) != pdPASS ||
        xTaskCreate(vGrayTask,   "Gray",   STACK_SIZE, NULL, 1, NULL) != pdPASS ||
        xTaskCreate(vBlurTask,   "Blur",   STACK_SIZE, NULL, 1, NULL) != pdPASS ||
        xTaskCreate(vEdgeTask,   "Edge",   STACK_SIZE, NULL, 1, NULL) != pdPASS)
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
