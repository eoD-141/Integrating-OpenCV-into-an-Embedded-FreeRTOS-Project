#include <windows.h>   /* only for vSimulatorSetup() */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"
#include "image_bridge.h"

/*
 * ENAU501 - Milestone 2 - Pipeline 1 with a dynamic order and a random delay
 *
 * Task 1: the user types the order of the four steps (invert, grayscale, blur,
 *         edge). The order travels inside the queue message, so every step
 *         knows which step comes next, and the step priorities are set to
 *         match the order (first step = highest priority).
 * Task 2: the Invert task waits a random 0..90 ms at the end of the task
 *         (after the inversion, before passing the frame on). Before each frame the
 *         Camera task estimates the total time; if it is over 100 ms, Invert
 *         is moved one place earlier (one adjacent swap) and the total is
 *         estimated again, until it fits or Invert is first. The Invert task
 *         then shortens its delay to the time that is left, so the frame
 *         still finishes within 100 ms.
 *
 * As in Milestone 1: one task per callback, and all data between tasks
 * (frame number, image path, order, times) goes through queues.
 */

/* ---------------- Image paths in : Images\\ ---------------- */
#define CAPTURE_PATH     "Images\\capture_001.jpg"
#define INVERT_PATH      "Images\\invert_001.jpg"
#define GREYSCALE_PATH   "Images\\greyscale_001.jpg"
#define BLUR_PATH        "Images\\blur_001.jpg"
#define EDGE_PATH        "Images\\edge_detection_001.jpg"

#define CAMERA_PERIOD_MS   1000
#define DEADLINE_MS        100   /* the four steps must finish within 100 ms */
#define MAX_DELAY_MS       90    /* random Invert delay: 0..90 ms            */
#define SAFETY_MARGIN_MS   33    /* step times change a little every frame   */
#define STACK_SIZE         (configMINIMAL_STACK_SIZE * 4)

/* The four processing steps. These numbers index the arrays below. */
#define NUM_STEPS    4
#define STEP_INVERT  0
#define STEP_GRAY    1
#define STEP_BLUR    2
#define STEP_EDGE    3

const char* stepName[NUM_STEPS] = { "Invert", "Gray", "Blur", "Edge" };

/* Priorities: Camera is highest; the step in position 1 gets 4, position 2
   gets 3, and so on. configMAX_PRIORITIES is 6 in FreeRTOSConfig.h. */
#define CAMERA_PRIORITY      5
#define FIRST_STEP_PRIORITY  4

/* The message passed from task to task through the queues. */
typedef struct
{
    unsigned long frame;               /* frame number (ID)                          */
    int           order[NUM_STEPS];    /* order[i] = step that runs in position i    */
    int           pos;                 /* position of the step that runs next        */
    int           swaps;               /* adjacent swaps made for this frame         */
    int           delayMs;             /* random Invert delay (before the cut)       */
    int           delayUsedMs;         /* Invert delay actually used                 */
    TickType_t    pipeStart;           /* tick when the first step got the frame     */
    TickType_t    estTicks[NUM_STEPS]; /* expected time of each step (last frame)    */
    TickType_t    stepTicks[NUM_STEPS];/* measured time of each step (no delay)      */
    char          path[64];            /* image saved by the previous step           */
} ImageMsg;

/* Queues: one input queue per step, plus the "frame finished" queue. */
QueueHandle_t xStepQueue[NUM_STEPS];
QueueHandle_t xDoneQueue;

/* Task handles of the four steps, used only to change their priorities. */
TaskHandle_t xStepTask[NUM_STEPS];


/* ---------------- Callback functions ----------------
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


/* ---------------- Helper functions ---------------- */

/* Print an order such as "Gray -> Invert -> Blur -> Edge". */
void vPrintOrder(const int order[NUM_STEPS])
{
    int i;
    for (i = 0; i < NUM_STEPS; i++)
    {
        printf("%s%s", stepName[order[i]], (i < NUM_STEPS - 1) ? " -> " : "\n");
    }
}

/* Expected total time of the four steps for this order: the expected time
   of every step, plus the Invert delay. */
int iEstimateTotal(const int order[NUM_STEPS], const TickType_t est[NUM_STEPS], int delayMs)
{
    int i;
    int total = delayMs;
    for (i = 0; i < NUM_STEPS; i++)
    {
        total += (int)est[order[i]];
    }
    return total;
}

/* Give the step in position 1 the highest priority, position 2 the next... */
void vSetStepPriorities(const int order[NUM_STEPS])
{
    int i;
    for (i = 0; i < NUM_STEPS; i++)
    {
        vTaskPrioritySet(xStepTask[order[i]], FIRST_STEP_PRIORITY - i);
    }
}

/* Called by the step that just finished: save its output path and send the
   message to the next step in the order, or to the Camera if it was the last. */
void vPassOn(ImageMsg* msg, const char* outPath);

/* If a step fails, the rest of the chain is skipped and the frame is
   reported as finished, so the Camera task does not wait forever. */
void vStopChain(ImageMsg* msg)
{
    printf("Cycle %lu stopped because a step failed\n", msg->frame);
    msg->pos = -1;                                  /* -1 = frame not completed */
    xQueueSend(xDoneQueue, msg, portMAX_DELAY);
}

/* Print the times of a finished frame and tell the Camera task. */
void vFinishFrame(ImageMsg* msg)
{
    int i, s;
    int total     = (int)(xTaskGetTickCount() - msg->pipeStart);
    int invertMs  = msg->delayUsedMs + (int)msg->stepTicks[STEP_INVERT];
    int remaining = DEADLINE_MS - invertMs;     /* time left for the other steps */
    int sumOther  = 0;

    if (remaining < 0) remaining = 0;           /* Invert alone used all 100 ms */

    for (i = 0; i < NUM_STEPS; i++)
    {
        if (i != STEP_INVERT) sumOther += (int)msg->estTicks[i];
    }

    printf("--- Cycle %lu timing (ms) --- order: ", msg->frame);
    vPrintOrder(msg->order);
    printf("Invert delay: random %d ms, used %d ms (%.3f s), swaps: %d\n",
           msg->delayMs, msg->delayUsedMs, msg->delayUsedMs / 1000.0f, msg->swaps);
    for (i = 0; i < NUM_STEPS; i++)
    {
        s = msg->order[i];
        if (s == STEP_INVERT)
        {
            printf("  %d. %-6s %3d ms (work %d + delay %d)\n", i + 1, stepName[s],
                   invertMs, (int)msg->stepTicks[s], msg->delayUsedMs);
        }
        else
        {
            /* Share of the time left after Invert, in proportion to the
               time this step is expected to need. */
            int budget = (sumOther > 0) ? remaining * (int)msg->estTicks[s] / sumOther : 0;
            printf("  %d. %-6s %3d ms (share of the time left: %d ms)\n", i + 1, stepName[s],
                   (int)msg->stepTicks[s], budget);
        }
    }
    printf("Total pipeline: %d ms, remaining: %d ms -> %s\n", total, DEADLINE_MS - total,
           (total <= DEADLINE_MS) ? "deadline met" : "DEADLINE MISSED");

    xQueueSend(xDoneQueue, msg, portMAX_DELAY);     /* tell the camera */
}

void vPassOn(ImageMsg* msg, const char* outPath)
{
    strcpy(msg->path, outPath);
    msg->pos++;
    if (msg->pos < NUM_STEPS)
    {
        xQueueSend(xStepQueue[msg->order[msg->pos]], msg, portMAX_DELAY);
    }
    else
    {
        vFinishFrame(msg);
    }
}


/* ---------------- Camera task ---------------- */
void vCameraTask(void* pvParameters)
{
    int* userOrder = (int*)pvParameters;      /* order typed by the user */
    TickType_t xLastWakeTime = xTaskGetTickCount();
    TickType_t est[NUM_STEPS] = { 20, 20, 20, 20 };  /* first guess, then measured */
    unsigned long frame = 0;
    int waiting = 0;      /* 1 while the last frame is still in the chain */
    int i, total, tmp;
    int invertPos = 0;    /* position of Invert in this frame's order */
    ImageMsg msg;

    /* Seed the random number generator once, here. With Visual Studio, rand()
       keeps a separate sequence for every thread, and in the Windows
       simulator each FreeRTOS task is its own thread, so seeding in main()
       would not reach this task (it gave the same delays in every run). */
    srand((unsigned int)time(NULL));

    for (;;)
    {
        /* Wait until the last frame is finished, and keep its measured
           step times as the expected times for the next frame. */
        if (waiting)
        {
            xQueueReceive(xDoneQueue, &msg, portMAX_DELAY);
            if (msg.pos == NUM_STEPS)
            {
                for (i = 0; i < NUM_STEPS; i++) est[i] = msg.stepTicks[i];
            }
            waiting = 0;
        }

        frame++;
        printf("\n===== Pipeline 1 - cycle %lu (tick %lu) =====\n", frame, (unsigned long)xTaskGetTickCount());

        /* Start from the user's order every frame. */
        for (i = 0; i < NUM_STEPS; i++)
        {
            msg.order[i] = userOrder[i];
            if (userOrder[i] == STEP_INVERT) invertPos = i;
        }

        /* Random Invert delay: 0..90 ms (0..0.09 s). */
        msg.delayMs = rand() % (MAX_DELAY_MS + 1);

        /* Move Invert one place earlier at a time until the expected total
           fits in the deadline, or Invert is already first. */
        msg.swaps = 0;
        total = iEstimateTotal(msg.order, est, msg.delayMs);
        printf("Delay %d ms, expected total %d ms with order: ", msg.delayMs, total);
        vPrintOrder(msg.order);
        while (total > DEADLINE_MS && invertPos > 0)
        {
            tmp = msg.order[invertPos - 1];
            msg.order[invertPos - 1] = msg.order[invertPos];
            msg.order[invertPos] = tmp;
            invertPos--;
            msg.swaps++;
            total = iEstimateTotal(msg.order, est, msg.delayMs);
            printf("Swap %d: expected total %d ms with order: ", msg.swaps, total);
            vPrintOrder(msg.order);
        }
        if (total > DEADLINE_MS)
        {
            printf("Still over %d ms: the Invert task will shorten its delay.\n", DEADLINE_MS);
        }

        /* Make the priorities follow this frame's order. */
        vSetStepPriorities(msg.order);

        msg.frame = frame;
        msg.pos = 0;
        for (i = 0; i < NUM_STEPS; i++)
        {
            msg.estTicks[i] = est[i];
            msg.stepTicks[i] = 0;
        }

        if (CameraCallback(CAPTURE_PATH) == 0)
        {
            strcpy(msg.path, CAPTURE_PATH);
            msg.pipeStart = xTaskGetTickCount();
            xQueueSend(xStepQueue[msg.order[0]], &msg, portMAX_DELAY);  /* to the first step */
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
    TickType_t start;
    int i, used, later, allowed;

    for (;;)
    {
        xQueueReceive(xStepQueue[STEP_INVERT], &msg, portMAX_DELAY);

        /* 1) Do the inversion first, so its real time is known. */
        start = xTaskGetTickCount();
        if (InvertCallback(msg.path, INVERT_PATH) == 0)
        {
            msg.stepTicks[STEP_INVERT] = xTaskGetTickCount() - start;

            /* 2) Time left for the delay = 100 ms - time already used -
               time the steps after Invert are expected to need - a safety
               margin, because step times change a little every frame. */
            used = (int)(xTaskGetTickCount() - msg.pipeStart);
            later = 0;
            for (i = msg.pos + 1; i < NUM_STEPS; i++) later += (int)msg.estTicks[msg.order[i]];
            allowed = DEADLINE_MS - used - later - SAFETY_MARGIN_MS;
            if (allowed < 0) allowed = 0;

            /* 3) Use the random delay, cut down to the time left. The TA
               allows the delay at the start or at the end of the Invert
               task; it is placed at the end (after the inversion, just
               before the frame is passed on), so the real inversion time
               is known when the time left is worked out. */
            msg.delayUsedMs = msg.delayMs;
            if (msg.delayUsedMs > allowed)
            {
                printf("Invert delay cut from %d ms to %d ms to keep the deadline\n", msg.delayMs, allowed);
                msg.delayUsedMs = allowed;
            }
            vTaskDelay(pdMS_TO_TICKS(msg.delayUsedMs));

            vPassOn(&msg, INVERT_PATH);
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
    TickType_t start;
    for (;;)
    {
        xQueueReceive(xStepQueue[STEP_GRAY], &msg, portMAX_DELAY);
        start = xTaskGetTickCount();
        if (GrayCallback(msg.path, GREYSCALE_PATH) == 0)
        {
            msg.stepTicks[STEP_GRAY] = xTaskGetTickCount() - start;
            vPassOn(&msg, GREYSCALE_PATH);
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
    TickType_t start;
    for (;;)
    {
        xQueueReceive(xStepQueue[STEP_BLUR], &msg, portMAX_DELAY);
        start = xTaskGetTickCount();
        if (BlurCallback(msg.path, BLUR_PATH) == 0)
        {
            msg.stepTicks[STEP_BLUR] = xTaskGetTickCount() - start;
            vPassOn(&msg, BLUR_PATH);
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
    TickType_t start;
    for (;;)
    {
        xQueueReceive(xStepQueue[STEP_EDGE], &msg, portMAX_DELAY);
        start = xTaskGetTickCount();
        if (EdgeCallback(msg.path, EDGE_PATH) == 0)
        {
            msg.stepTicks[STEP_EDGE] = xTaskGetTickCount() - start;
            vPassOn(&msg, EDGE_PATH);
        }
        else
        {
            vStopChain(&msg);
        }
    }
}


/* ---------------- User input ----------------
 * The user types four numbers, for example "2 1 3 4" for
 * Gray -> Invert -> Blur -> Edge. Each number must be used once.
 */
void vReadUserOrder(int order[NUM_STEPS])
{
    int n[NUM_STEPS];
    int used[NUM_STEPS];
    int i, ok, c;

    for (;;)
    {
        printf("Steps: 1 = inversion, 2 = grayscale, 3 = blurring, 4 = edge detection\n");
        printf("Type the order as 4 numbers (example: 2 1 3 4): ");

        if (scanf("%d %d %d %d", &n[0], &n[1], &n[2], &n[3]) == 4)
        {
            ok = 1;
            for (i = 0; i < NUM_STEPS; i++) used[i] = 0;
            for (i = 0; i < NUM_STEPS; i++)
            {
                if (n[i] < 1 || n[i] > NUM_STEPS || used[n[i] - 1]) ok = 0;
                else used[n[i] - 1] = 1;
            }
            if (ok)
            {
                for (i = 0; i < NUM_STEPS; i++) order[i] = n[i] - 1;
                return;
            }
        }
        else if (feof(stdin))
        {
            printf("\nNo input - using 1 2 3 4\n");
            for (i = 0; i < NUM_STEPS; i++) order[i] = i;
            return;
        }

        printf("Invalid order: use each number 1..4 once.\n");
        while ((c = getchar()) != '\n' && c != EOF) { }   /* skip the rest of the line */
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

/* Run the four image steps once before the scheduler starts. The first call
   of each OpenCV function is slow (it loads libraries and builds tables);
   without this, cycle 1 took up to 100 ms in our tests. No task exists yet,
   so no data is shared between tasks here. */
void vWarmUp(void)
{
    printf("Warm-up run of the four steps (not timed):\n");
    if (CameraCallback(CAPTURE_PATH) == 0)
    {
        InvertCallback(CAPTURE_PATH, INVERT_PATH);
        GrayCallback(CAPTURE_PATH, GREYSCALE_PATH);
        BlurCallback(CAPTURE_PATH, BLUR_PATH);
        EdgeCallback(CAPTURE_PATH, EDGE_PATH);
    }
}

/* ---------------- main ---------------- */

int main(void)
{
    static int userOrder[NUM_STEPS];   /* given to the Camera task at creation */
    int i;

    vSimulatorSetup();

    vReadUserOrder(userOrder);
    printf("Order chosen: ");
    vPrintOrder(userOrder);

    /* Open the camera once, before the scheduler starts. */
    if (cam_init() != 0)
    {
        printf("Camera init failed - close other apps that use the camera.\n");
        return -1;
    }
    vWarmUp();

    /* One input queue per step, and the "frame finished" queue; each holds one ImageMsg. */
    for (i = 0; i < NUM_STEPS; i++)
    {
        xStepQueue[i] = xQueueCreate(1, sizeof(ImageMsg));
        if (xStepQueue[i] == NULL)
        {
            printf("Could not create the queues.\n");
            return -1;
        }
    }
    xDoneQueue = xQueueCreate(1, sizeof(ImageMsg));
    if (xDoneQueue == NULL)
    {
        printf("Could not create the queues.\n");
        return -1;
    }

    /* The steps start at priority 1. The Camera task (highest priority, so it
       runs first) sets their priorities before every frame, to follow that
       frame's order. */
    if (xTaskCreate(vCameraTask, "Camera", STACK_SIZE, userOrder, CAMERA_PRIORITY, NULL) != pdPASS ||
        xTaskCreate(vInvertTask, "Invert", STACK_SIZE, NULL, 1, &xStepTask[STEP_INVERT]) != pdPASS ||
        xTaskCreate(vGrayTask,   "Gray",   STACK_SIZE, NULL, 1, &xStepTask[STEP_GRAY])   != pdPASS ||
        xTaskCreate(vBlurTask,   "Blur",   STACK_SIZE, NULL, 1, &xStepTask[STEP_BLUR])   != pdPASS ||
        xTaskCreate(vEdgeTask,   "Edge",   STACK_SIZE, NULL, 1, &xStepTask[STEP_EDGE])   != pdPASS)
    {
        printf("Could not create the tasks.\n");
        return -1;
    }

    printf("Pipeline 1 (Milestone 2) started.\n");
    vTaskStartScheduler();

    /* Only reached if the scheduler stops. */
    cam_release();
    return 0;
}
